"""Brings ReflectionCache/ in line with the sources on disk and asks CLion to reload when needed.

One sync:
  1. prunes what the generator leaves behind for headers that are gone or lost their macros,
  2. runs the reflection generator,
  3. compares the set of files CMake globs with the previous sync and, if it differs, writes a new
     token to ReflectionCache/.pluwatch/reload-request. The CLion plugin (Tools/ClionPlugin) polls
     that file and reloads the CMake project.

After step 2 it also writes a token to ReflectionCache/.pluwatch/generated, on which the plugin makes
CLion read the generated code from disk.

Everything is derived from the disk, so changes made while nobody was watching are caught too.
"""

import enum
import glob
import hashlib
import json
import os
import re
import subprocess
import sys
import uuid

from GeneratorLock import generator_lock

# Substrings, not whole words: the generator picks headers the same way (REFLECTION_TRIGGER_MACROS).
TRIGGER_MACROS = ("PLU_CLASS", "PLU_STRUCT", "PLU_INTERFACE", "PLU_FUNCTION", "PLU_ENUM")

# What the generator emits code for, matched the way it matches: comments are not skipped, because
# disagreeing with it would delete and regenerate the same files on every sync.
TYPE_MACRO_RE = re.compile(r"PLU_(?:CLASS|STRUCT|INTERFACE|ENUM)\s*\((.*?)\)")

TARGET_DIRS = {"editor": "Editor", "runtime": "Runtime"}
REGISTER_RE = re.compile(r"Register_Reflection_(\w+)")


class SyncResult(enum.Enum):
    UNCHANGED = "unchanged"
    RELOAD_REQUESTED = "reload requested"
    GENERATOR_FAILED = "generator failed"


def cache_dir(root: str) -> str:
    return os.path.join(root, "ReflectionCache")


def watch_dirs(root: str, target: str) -> list:
    return [os.path.join(root, "LibEngine"), os.path.join(root, TARGET_DIRS[target])]


def sync(root: str, target: str, log=print) -> SyncResult:
    with generator_lock(cache_dir(root)):
        _prune(root, target, log)

    layout_before = _read(_layout_path(root))
    if not _generate(root, target, log):
        return SyncResult.GENERATOR_FAILED
    if _read(_layout_path(root)) != layout_before:
        # The run that changes the layout still fills the old one; CMake will ask for the new one.
        if not _generate(root, target, log):
            return SyncResult.GENERATOR_FAILED

    # Before the reload request, so that CLion has read the new code when it reloads. After every sync,
    # because a new class in an existing header changes the code but not the set of files.
    _write_atomic(os.path.join(cache_dir(root), ".pluwatch", "generated"), uuid.uuid4().hex)

    fingerprint = _fingerprint(root, target)
    state_path = os.path.join(cache_dir(root), ".pluwatch", "state.json")
    state = _read_state(state_path)
    if state.get(target) == fingerprint:
        return SyncResult.UNCHANGED

    # The request first: interrupted in between, the next sync asks again instead of never.
    _write_atomic(os.path.join(cache_dir(root), ".pluwatch", "reload-request"), uuid.uuid4().hex)
    state[target] = fingerprint
    _write_atomic(state_path, json.dumps(state))
    return SyncResult.RELOAD_REQUESTED


# --- pruning ----------------------------------------------------------------

def _engine_modules(root: str) -> list:
    return sorted(
        os.path.basename(path) for path in glob.glob(os.path.join(root, "LibEngine", "*"))
        if os.path.isdir(path)
    )


def _project_sources(root: str, target: str) -> dict:
    """Project name -> source directory, for everything this target's cache is made of."""
    projects = {name: os.path.join(root, "LibEngine", name) for name in _engine_modules(root)}
    projects[TARGET_DIRS[target]] = os.path.join(root, TARGET_DIRS[target])
    # A module that was removed or renamed keeps its cache directory; it has no headers any more.
    for path in glob.glob(os.path.join(cache_dir(root), "*")):
        name = os.path.basename(path)
        if os.path.isdir(path) and name != "Bindings" and name not in TARGET_DIRS.values():
            projects.setdefault(name, os.path.join(root, "LibEngine", name))
    return projects


def _scan_headers(source_dir: str) -> tuple:
    """(headers the generator scans, headers it emits code for), as sets of normalised paths.

    Raises OSError when a file or directory is there but cannot be read: taking it for a deleted one
    would throw away its generated code.
    """
    def on_error(error: OSError):
        if not isinstance(error, FileNotFoundError):
            raise error

    scanned, emitted = set(), set()
    for directory, _, names in os.walk(source_dir, onerror=on_error):
        for name in names:
            if not name.endswith(".h") or name.endswith("generated.h"):
                continue
            path = os.path.normpath(os.path.join(directory, name))
            try:
                with open(path, encoding="utf-8", errors="ignore") as f:
                    text = f.read()
            except FileNotFoundError:
                continue
            if any(macro in text for macro in TRIGGER_MACROS):
                scanned.add(path)
            if any(_is_reflected(match.group(1)) for match in TYPE_MACRO_RE.finditer(text)):
                emitted.add(path)
    return scanned, emitted


def _is_reflected(macro_params: str) -> bool:
    return "NoReflection" not in [param.strip() for param in macro_params.split(",")]


def _prune(root: str, target: str, log):
    for project, source_dir in _project_sources(root, target).items():
        project_cache = os.path.join(cache_dir(root), project)
        if os.path.isdir(project_cache):
            _prune_project(root, project_cache, *_scan_headers(source_dir), log)
    _clear_empty_init(root, TARGET_DIRS[target])


def _prune_project(root: str, project_cache: str, scanned: set, emitted: set, log):
    stems = {os.path.splitext(os.path.basename(path))[0] for path in emitted}
    orphans = [path for path in sorted(glob.glob(os.path.join(project_cache, "*.generated.*")))
               if os.path.basename(path).split(".generated.")[0] not in stems]

    # EnumList.txt has no paths, so the orphans are the only record of which enums they held. They go
    # last: a prune that is interrupted before that starts over with the same knowledge.
    orphaned_types = set()
    for path in orphans:
        if path.endswith(".cpp"):
            orphaned_types.update(REGISTER_RE.findall(_read(path) or ""))
    if orphaned_types:
        _filter_lines(os.path.join(project_cache, "EnumList.txt"),
                      lambda line: line.strip() not in orphaned_types)

    def header_is_reflected(line: str) -> bool:
        # A line with fields missing was cut short; the generator takes it for a listed class and
        # would never write the full one.
        fields = line.split(" - ")
        return len(fields) >= 4 and os.path.normpath(fields[3]) in emitted

    _filter_lines(os.path.join(project_cache, "ClassList.txt"), header_is_reflected)
    _prune_processed_list(os.path.join(project_cache, "ProcessedList.txt"),
                          {os.path.basename(path) for path in scanned})

    for path in orphans:
        os.remove(path)
        log(f"removed stale {os.path.relpath(path, root)}")


def _clear_empty_init(root: str, project: str):
    """The generator does not rewrite Init<Project>Reflection.cpp once the project has no types left,
    so it would go on calling them. The function itself stays: the application may call it."""
    project_cache = os.path.join(cache_dir(root), project)
    lists = (_read(os.path.join(project_cache, name)) for name in ("ClassList.txt", "EnumList.txt"))
    if not any((text or "").strip() for text in lists):
        _filter_lines(os.path.join(project_cache, f"Init{project}Reflection.cpp"),
                      lambda line: not REGISTER_RE.search(line))


def _filter_lines(path: str, keep):
    text = _read(path)
    if text is None:
        return
    lines = text.splitlines(keepends=True)
    kept = [line for line in lines if keep(line)]
    if kept != lines:
        _write_atomic(path, "".join(kept))


def _prune_processed_list(path: str, header_names: set):
    try:
        processed = json.loads(_read(path) or "{}")
    except ValueError:
        return  # the generator ignores an unreadable list and rewrites it
    if not isinstance(processed, dict):
        return
    kept = {name: mtime for name, mtime in processed.items() if name in header_names}
    if kept != processed:
        _write_atomic(path, json.dumps(kept, indent=2))


# --- generating -------------------------------------------------------------

def _generate(root: str, target: str, log) -> bool:
    for project in ("LibEngine", TARGET_DIRS[target]):
        if not os.path.isdir(os.path.join(root, project)):
            continue
        run = subprocess.run(
            [sys.executable, os.path.join(root, "PythonTools", "ReflectionGeneratorRegex.py"), "-bqp", project],
            cwd=root, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
            encoding="utf-8", errors="replace", env={**os.environ, "PYTHONIOENCODING": "utf-8"},
        )
        if run.returncode != 0:
            log(f"reflection generator failed for {project} (exit code {run.returncode}):\n{run.stdout}")
            return False
    return True


# --- fingerprint ------------------------------------------------------------

def _layout_path(root: str) -> str:
    return os.path.join(cache_dir(root), "BindingsLayout.cmake")


def _fingerprint(root: str, target: str) -> str:
    patterns = [
        "LibEngine/*/src/**/*.cpp", "LibEngine/*/src/**/*.h",
        "LibEngine/*/include/**/*.h", "LibEngine/*/include/**/*.inl",
    ]
    for project in _engine_modules(root) + [TARGET_DIRS[target]]:
        patterns.append(f"ReflectionCache/{project}/*.cpp")
    files = sorted(
        path.replace(os.sep, "/")
        for pattern in patterns
        for path in glob.glob(pattern, root_dir=root, recursive=True)
    )
    digest = hashlib.sha256("\n".join(files).encode(errors="surrogateescape"))
    digest.update(b"\0" + (_read(_layout_path(root)) or "").encode())
    return digest.hexdigest()


# --- files ------------------------------------------------------------------

def _read(path: str):
    """The file's text, or None when it cannot be read."""
    try:
        with open(path, encoding="utf-8", errors="ignore") as f:
            return f.read()
    except OSError:
        return None


def _read_state(path: str) -> dict:
    try:
        state = json.loads(_read(path) or "{}")
    except ValueError:
        return {}
    return state if isinstance(state, dict) else {}


def _write_atomic(path: str, text: str):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    temporary = f"{path}.{os.getpid()}.tmp"
    with open(temporary, "w", encoding="utf-8") as f:
        f.write(text)
    os.replace(temporary, path)
