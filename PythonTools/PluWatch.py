#!/usr/bin/env python3
"""PluWatch - keeps reflection and CLion in step with the sources while you work.

Leave it running in a terminal. It polls the engine sources and, when headers change or source files
come and go, runs a sync (ReflectionSync.py): stale generated code is pruned, the reflection generator
runs, and if the set of files CMake globs has changed, CLion is asked to reload the CMake project. The
reload itself is done by the CLion plugin in Tools/ClionPlugin.

A sync waits until the files have been quiet for one poll, so saving several files or checking out a
branch is one sync.

Dependency-free (stdlib only): polls mtimes instead of using inotify, which keeps it identical on
Linux and Windows.

Usage (run with the build venv's python from the project root):
    Python/venv-linux/bin/python PythonTools/PluWatch.py --editor
    Python/venv-linux/bin/python PythonTools/PluWatch.py --runtime
    Python/venv-linux/bin/python PythonTools/PluWatch.py              # asks
    Python/venv-linux/bin/python PythonTools/PluWatch.py --editor --sync   # one pass, then exit

See CLAUDE.md ("Reflection Code Generation") for the generator contract.
"""

import argparse
import os
import sys
import time

from ReflectionSync import SyncResult, cache_dir, sync, watch_dirs

PROJECT_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# Source extensions relevant to CMake globs (add/remove -> reload).
SOURCE_EXTS = {".cpp", ".cc", ".cxx", ".h", ".hpp", ".hh", ".inl"}
# Header extensions whose content can carry PLU_ reflection macros.
HEADER_EXTS = {".h", ".hpp", ".hh", ".inl"}

# Directory names to never descend into.
IGNORED_DIR_NAMES = {".git", ".idea", "__pycache__"}

# How many quiet polls in a row repeat a sync that hit an I/O error, e.g. a file another program held.
OS_ERROR_RETRIES = 5

# --- pretty logging ---------------------------------------------------------

_USE_COLOR = sys.stdout.isatty() and not sys.platform.startswith("win")


def _c(code: str, text: str) -> str:
    return f"\033[{code}m{text}\033[0m" if _USE_COLOR else text


def log(kind: str, msg: str):
    stamp = time.strftime("%H:%M:%S")
    colors = {"info": "36", "gen": "35", "warn": "31", "ok": "32"}
    line = f"{_c('90', stamp)} {_c(colors.get(kind, '0'), f'[{kind}]')} {msg}"
    # The generator prints Polish text, which a redirected Windows console cannot encode.
    encoding = sys.stdout.encoding or "utf-8"
    print(line.encode(encoding, errors="replace").decode(encoding), flush=True)


def log_result(result: SyncResult):
    if result is SyncResult.RELOAD_REQUESTED:
        log("ok", "reflection up to date, file set changed - CLion reload requested")
    elif result is SyncResult.UNCHANGED:
        log("ok", "reflection up to date, no reload needed")
    else:
        log("warn", "sync failed")


# --- watching ---------------------------------------------------------------

def _is_header(path: str) -> bool:
    return os.path.splitext(path)[1].lower() in HEADER_EXTS


class Watcher:
    def __init__(self, root: str, target: str, sync_fn=sync):
        self.root = root
        self.target = target
        self.sync_fn = sync_fn
        self._snapshot = {}
        self._cache_markers = set()
        self._pending = False
        self._retries_left = 0

    def start(self) -> SyncResult:
        """Catches up with whatever changed while nobody was watching."""
        self._snapshot = self._take_snapshot()
        self._cache_markers = self._take_cache_markers()
        self._retries_left = OS_ERROR_RETRIES
        return self._sync()

    def tick(self):
        """One poll. Returns the result of a sync, or None when there was none to do yet."""
        if self._poll_changes():
            self._pending = True
            self._retries_left = OS_ERROR_RETRIES
            return None  # wait for a quiet poll
        return self._sync() if self._pending else None

    def _sync(self) -> SyncResult:
        self._pending = False
        try:
            result = self.sync_fn(self.root, self.target, log=lambda msg: log("gen", msg))
        except OSError as e:  # e.g. a file that vanished or is held open; not a reason to stop watching
            log("warn", str(e))
            result = SyncResult.GENERATOR_FAILED
            self._pending = self._retries_left > 0
            self._retries_left -= 1
        # Added to, not replaced: what vanished during the sync has to be missed at the next poll.
        self._cache_markers |= self._take_cache_markers()
        log_result(result)
        return result

    def _take_snapshot(self) -> dict:
        """Source file path -> mtime, for every watched file."""
        snapshot = {}
        for directory in watch_dirs(self.root, self.target):
            for dirpath, dirnames, filenames in os.walk(directory):
                dirnames[:] = [d for d in dirnames if d not in IGNORED_DIR_NAMES]
                for name in filenames:
                    if os.path.splitext(name)[1].lower() not in SOURCE_EXTS:
                        continue
                    path = os.path.join(dirpath, name)
                    try:
                        snapshot[path] = os.stat(path).st_mtime_ns
                    except OSError:
                        pass
        return snapshot

    def _take_cache_markers(self) -> set:
        """What proves the cache is the one the last sync left: the project directories the generator
        owns and the state file only a sync writes."""
        cache = cache_dir(self.root)
        try:
            markers = {entry.name for entry in os.scandir(cache)
                       if entry.is_dir() and not entry.name.startswith(".")}
        except OSError:
            return set()
        markers.add("ReflectionCache")
        if os.path.exists(os.path.join(cache, ".pluwatch", "state.json")):
            markers.add("state.json")
        return markers

    def _poll_changes(self) -> bool:
        """Whether something a sync cares about changed since the previous poll."""
        previous, self._snapshot = self._snapshot, self._take_snapshot()
        added = self._snapshot.keys() - previous.keys()
        removed = previous.keys() - self._snapshot.keys()
        # The content of a .cpp feeds neither the generator nor CMake's file lists.
        modified = {path for path in self._snapshot.keys() & previous.keys()
                    if _is_header(path) and self._snapshot[path] != previous[path]}
        for sign, paths in (("+", added), ("-", removed), ("~", modified)):
            for path in sorted(paths):
                log("info", f"{sign} {os.path.relpath(path, self.root)}")

        markers = self._take_cache_markers()
        cache_lost = bool(self._cache_markers - markers)
        self._cache_markers = markers
        if cache_lost:
            log("info", "ReflectionCache was deleted or is incomplete")
        return bool(added or removed or modified or cache_lost)


# --- command line -----------------------------------------------------------

def ask_target() -> str:
    while True:
        ans = input("Watch which target? [E]ditor / [R]untime: ").strip().lower()
        if ans in ("e", "editor"):
            return "editor"
        if ans in ("r", "runtime"):
            return "runtime"
        print("  please answer 'e' or 'r'")


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description="PluEngine reflection watcher")
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--editor", action="store_const", dest="target", const="editor")
    group.add_argument("--runtime", action="store_const", dest="target", const="runtime")
    parser.add_argument("--sync", action="store_true", help="do one pass and exit")
    parser.add_argument("--interval", type=float, default=1.0,
                        help="poll interval in seconds (default 1.0)")
    args = parser.parse_args(argv)
    target = args.target or ask_target()

    if args.sync:
        result = sync(PROJECT_ROOT, target, log=lambda msg: log("gen", msg))
        log_result(result)
        return 1 if result is SyncResult.GENERATOR_FAILED else 0

    for directory in watch_dirs(PROJECT_ROOT, target):
        log("info", f"watching {os.path.relpath(directory, PROJECT_ROOT)}")
    log("info", f"polling every {args.interval}s - Ctrl+C to stop")
    watcher = Watcher(PROJECT_ROOT, target)
    try:
        watcher.start()
        while True:
            time.sleep(args.interval)
            watcher.tick()
    except KeyboardInterrupt:
        print()
        log("info", "stopped")
    return 0


if __name__ == "__main__":
    sys.exit(main())
