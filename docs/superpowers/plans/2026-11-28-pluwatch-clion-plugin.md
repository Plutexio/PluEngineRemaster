# PluWatch + CLion Reload Plugin Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Saving a new, changed or deleted reflected class regenerates reflection and reloads CLion once, with no clicking.

**Architecture:** `PluWatch.py` runs in a terminal, notices changes and calls `ReflectionSync`, which prunes stale output, runs the generator and writes a reload token when the set of files CMake globs has changed. A small CLion plugin polls that token and runs CLion's own reload action.

**Tech Stack:** Python 3.14 stdlib (`unittest`); Kotlin 2.4.0, IntelliJ Platform Gradle Plugin 2.19.0, Gradle 9.8.2, JDK 25 (CLion's bundled JBR).

**Spec:** `docs/superpowers/specs/2026-11-28-pluwatch-clion-plugin-design.md`

## Global Constraints

- Everything in the repository is in English, including log messages and notifications.
- Python is stdlib-only and works on Linux and Windows. No new entries in `Python/requirements.txt`.
- Request file: `ReflectionCache/.pluwatch/reload-request`. State: `ReflectionCache/.pluwatch/state.json`. Lock: `ReflectionCache/.generator.lock`.
- Poll intervals: PluWatch 1 s, plugin 500 ms. Reload action ID: `CMake.ReloadCMakeProject`.
- The plugin has no dependency on the CMake plugin's classes and no knowledge of modules, macros or cache layout. Target build: 263 (class files need JDK 25).
- The only change to `ReflectionGeneratorRegex.py` is taking the lock around `__main__`. `TypeInfo`, `TypeTraits`, `ReflectionBase` are off limits.
- Never delete `.ninja_deps` / `.ninja_log`; never run `cmake`.
- The working tree holds the user's staged and unstaged engine work: do not touch it. Do not commit unless the user asks; then commit only this plan's paths with `git commit -- <paths>`.
- Run Python with `Python/venv-linux/bin/python`.

## Review Focus

1. `rm -rf ReflectionCache` while PluWatch runs: it must resync by itself (Task 5 test).
2. A header that keeps existing but loses its last `PLU_` macro: its generated files must go (Task 4 test).
3. A new binding chunk changes `BindingsLayout.cmake` mid-run: the chunks of the new layout must exist before the reload is requested (Task 4 test).
4. The generator fails on a half-typed header: no reload, no busy loop of failing runs, recovery on the next save (Task 5 test).
5. The plugin reads the request file while it is missing, empty or being replaced: no reload, no exception (Task 2 test).

## Files

| File | Responsibility |
|---|---|
| `Tools/ClionPlugin/` (Gradle project) | the plugin |
| `.../ReloadTrigger.kt` | runs the CLion action, reports the outcome |
| `.../RequestHandler.kt` | token logic, no IDE types, unit-tested |
| `.../PluWatchStartup.kt` | per-project polling coroutine and notification |
| `PythonTools/GeneratorLock.py` | cross-process lock |
| `PythonTools/ReflectionSync.py` | prune, generate, fingerprint, request |
| `PythonTools/PluWatch.py` | CLI and polling loop only |
| `PythonTools/Tests/` | Python tests |

Kotlin sources are in `Tools/ClionPlugin/src/main/kotlin/com/plutex/pluwatch/`, tests in the matching `src/test/kotlin` path.

---

### Task 1: Plugin skeleton and the reload gate

**Files:** Create `Tools/ClionPlugin/{settings.gradle.kts,build.gradle.kts,gradle.properties,.gitignore}`, the Gradle 9.8.2 wrapper, `src/main/resources/META-INF/plugin.xml`, `ReloadTrigger.kt`, `PluWatchStartup.kt`.

**Interfaces:**
- Produces: `enum class ReloadOutcome { Accepted, Rejected, MissingAction }` and `suspend fun triggerReload(project: Project): ReloadOutcome`.

- [ ] **Step 1: Gradle project.** Plugin ID `com.plutex.pluwatch`, name `PluWatch Reload`, version `0.1.0`, `since-build` 263, `until-build` `263.*`, `<depends>com.intellij.modules.platform</depends>`. CLion comes from `local(...)` with the path in the Gradle property `clionPath`, default `~/.local/share/JetBrains/Toolbox/apps/clion`. `gradle.properties` sets `kotlin.stdlib.default.dependency=false`. The build runs on JDK 25: `JAVA_HOME=<clionPath>/jbr`.
- [ ] **Step 2: Implement `triggerReload`.** On the UI thread: `FileDocumentManager.saveAllDocuments()`, then `ActionManager.getAction("CMake.ReloadCMakeProject")` (null gives `MissingAction`), then `ActionManager.tryToExecute(action, null, <project frame component>, "PluWatch", true)`. Callback done gives `Accepted`, rejected gives `Rejected`.
- [ ] **Step 3: Temporary trigger.** `PluWatchStartup` (a `ProjectActivity`) returns immediately unless `<project root>/PythonTools/PluWatch.py` exists; otherwise every 500 ms it calls `triggerReload` when the content of the request file differs from the previous poll, and logs the outcome to `idea.log`.
- [ ] **Step 4: Build.** Run `JAVA_HOME=~/.local/share/JetBrains/Toolbox/apps/clion/jbr ./gradlew buildPlugin` in `Tools/ClionPlugin`. Expected: `BUILD SUCCESSFUL` and one zip in `build/distributions/`.
- [ ] **Step 5: GATE, with the user.** The user installs the zip (Settings, Plugins, Install Plugin from Disk) and restarts CLion. Then `mkdir -p ReflectionCache/.pluwatch && date +%s%N > ReflectionCache/.pluwatch/reload-request`. Expected: CLion reloads CMake and `idea.log` shows `Accepted`. Next, with the user's agreement, add a throwaway reflected header to `PluCore`, run the generator with `-bp LibEngine`, write a new token: one reload makes the class resolve, with no second reload. Remove the header and its generated files afterwards. **If either check fails, stop and report. Do not switch to internal API.**

---

### Task 2: Token handling

**Files:** Create `RequestHandler.kt`, `RequestHandlerTest.kt`. Modify `PluWatchStartup.kt`.

**Interfaces:**
- Consumes: `ReloadOutcome`, `triggerReload` from Task 1.
- Produces: `class RequestHandler(private val readToken: () -> String?, private var handled: String?, private val saveHandled: (String) -> Unit, private val reload: suspend () -> ReloadOutcome)` with `suspend fun poll(): PollResult`; `enum class PollResult { Idle, Reloaded, Retry, Stop }`; `fun readRequestToken(path: Path): String?`.

- [ ] **Step 1: Failing tests** (JUnit, in-memory lambdas):
  - `newTokenReloadsOnceAndIsSaved`: first `poll()` is `Reloaded`, second is `Idle`, reload count 1, saved token equals the token.
  - `handledTokenIsIdle`: `handled` equal to the token gives `Idle`, reload count 0.
  - `rejectedTokenIsRetried`: outcomes `Rejected`, `Accepted` give `Retry`, `Reloaded`; nothing is saved after the first.
  - `missingActionStops`: `MissingAction` gives `Stop` and saves nothing.
  - `missingOrEmptyFileIsIdle`: `readRequestToken` returns null for a missing file, an empty file, whitespace and a directory; `poll()` is `Idle`.
- [ ] **Step 2:** Run `./gradlew test`. Expected: compilation failure, `RequestHandler` unresolved.
- [ ] **Step 3: Implement.** Tokens are trimmed. `readRequestToken` maps every `IOException` to null.
- [ ] **Step 4:** Run `./gradlew test`. Expected: all pass.
- [ ] **Step 5: Wire up.** Replace the temporary trigger: the handled token lives in `PropertiesComponent.getInstance(project)` under `pluwatch.handledToken`; file reads on `Dispatchers.IO`. On `Stop`, show one error notification, `PluWatch: this CLion has no CMake reload action (CMake.ReloadCMakeProject). Automatic reload is off.`, and end the coroutine. Rebuild the zip.

---

### Task 3: Generator lock

**Files:** Create `PythonTools/GeneratorLock.py`, `PythonTools/Tests/test_generator_lock.py`. Modify the `__main__` block of `PythonTools/ReflectionGeneratorRegex.py`.

**Interfaces:**
- Produces: `generator_lock(cache_dir: str)`, a context manager that creates `cache_dir` if needed and blocks until it holds `<cache_dir>/.generator.lock`.

- [ ] **Step 1: Failing tests**, using child processes:
  - `test_second_holder_waits`: a child holds the lock for 0.5 s; the parent's acquisition takes at least 0.4 s.
  - `test_released_when_holder_is_killed`: kill a child holding the lock; the parent acquires within 2 s.
  - `test_generator_waits_for_lock`: while the lock of a fixture tree is held, the generator started in that tree is still running after 0.5 s; after release it exits 0.
- [ ] **Step 2:** Run `Python/venv-linux/bin/python -m unittest discover -s PythonTools/Tests -v`. Expected: import error for `GeneratorLock`.
- [ ] **Step 3: Implement.** `fcntl.flock(LOCK_EX)` on POSIX; on Windows `msvcrt.locking(LK_NBLCK, 1)` retried every 50 ms, because `LK_LOCK` gives up after 10 s. The lock file is never deleted.
- [ ] **Step 4: Generator.** Wrap the whole `__main__` body in `with generator_lock(OutputDir):`. No other change.
- [ ] **Step 5:** Run the tests again, all pass. Check that output did not change: run the generator `-bFp ALL` in two scratch copies of the repository's sources, one with the old script and one with the new, and `diff -r` the two `ReflectionCache` directories after replacing the copies' root paths. Expected: no difference besides `ProcessedList.txt` and `.generator.lock`.

---

### Task 4: ReflectionSync

**Files:** Create `PythonTools/ReflectionSync.py`, `PythonTools/Tests/fixture.py`, `PythonTools/Tests/test_reflection_sync.py`.

**Interfaces:**
- Consumes: `generator_lock` from Task 3.
- Produces: `class SyncResult(Enum)`: `UNCHANGED`, `RELOAD_REQUESTED`, `GENERATOR_FAILED`; `sync(root: str, target: str, log=print) -> SyncResult` with `target` `"editor"` or `"runtime"`; `cache_dir(root) -> str`; `watch_dirs(root, target) -> list[str]` (`LibEngine` plus `Editor` or `Runtime`).
- `fixture.py` produces `make_tree() -> str`: a temporary root with copies of the generator and the lock, `LibEngine/CMakeLists.txt` containing `set(PLU_MODULES PluA PluB CACHE INTERNAL "")`, `PluA/include/PluEngine/A/Foo.h` (a `PLU_CLASS` with one `PLU_PROPERTY`) and `Kind.h` (`PLU_ENUM(PyNamespace=Plu)` `EKind`). This shape is known to work with the real generator, which exports no bindings for it.

- [ ] **Step 1: Failing tests**, each starting from a first `sync` unless stated:
  - `test_first_sync_requests_reload`: `RELOAD_REQUESTED`, non-empty request file, `Foo.generated.cpp` exists.
  - `test_second_sync_is_unchanged`: `UNCHANGED`, request token unchanged.
  - `test_new_property_regenerates_without_reload`: `UNCHANGED`, the property name is in `Foo.generated.cpp`.
  - `test_new_cpp_requests_reload`: `PluA/src/X.cpp` gives `RELOAD_REQUESTED` with a different token.
  - `test_deleted_class`: `Foo.generated.*` gone; no `Foo` in `ClassList.txt`, `ProcessedList.txt` or `InitPluAReflection.cpp`.
  - `test_deleted_enum_header`: `Kind.generated.*` gone; no `EKind` in `EnumList.txt` or `InitPluAReflection.cpp`.
  - `test_moved_between_modules`: `Foo.generated.cpp` only in `PluB`, `Foo` only in `PluB/ClassList.txt`.
  - `test_moved_within_module`: the `ClassList.txt` path is the new one and `Foo` appears once.
  - `test_header_without_macros_is_pruned`: rewrite `Foo.h` as a plain class; same assertions as `test_deleted_class`.
  - `test_generator_failure_writes_nothing`: generator replaced by `sys.exit(1)`, new `.cpp` added: `GENERATOR_FAILED`, request and state unchanged; generator restored: `RELOAD_REQUESTED`.
  - `test_layout_change_runs_generator_again`: stub generator that appends to a counter file and, on its first run only, rewrites `BindingsLayout.cmake`; two runs are recorded and the request is written after the second.
  - `test_targets_have_separate_fingerprints`: sync `editor`, then `runtime`, then `editor`: the last is `UNCHANGED`.
- [ ] **Step 2:** Run the suite. Expected: import error for `ReflectionSync`.
- [ ] **Step 3: Implement `sync`.**
  - *Reflected header:* a `.h`, not `*generated.h`, containing any of the generator's trigger substrings `PLU_CLASS`, `PLU_STRUCT`, `PLU_INTERFACE`, `PLU_FUNCTION`, `PLU_ENUM`. A plain substring test, like the generator's `REFLECTION_TRIGGER_MACROS`.
  - *Prune*, under the lock, per project (each `LibEngine/*` module and the target directory): read `Register_Reflection_(\w+)` from orphaned `.generated.cpp` files before deleting them, and remove those names from `EnumList.txt`. Remove `ClassList.txt` lines whose header path (4th ` - ` field) is not a reflected header of that project, and `ProcessedList.txt` keys without a reflected header of that name. Write only files that change. A cache directory of a module that no longer exists is pruned as if it had no headers.
  - *Generate*, lock released: `sys.executable ReflectionGeneratorRegex.py -bqp LibEngine`, then `-bqp Editor` or `-bqp Runtime` if that directory exists. If `BindingsLayout.cmake` changed, run both once more. Print the generator's output only on failure.
  - *Fingerprint:* as in the spec, stored under the target's name in `state.json`. A missing or unreadable state counts as changed.
  - *Request:* `uuid.uuid4().hex`, temp file plus `os.replace`; then the state, the same way.
- [ ] **Step 4:** Run the suite. Expected: all pass.

---

### Task 5: PluWatch loop

**Files:** Rewrite `PythonTools/PluWatch.py`. Create `PythonTools/Tests/test_pluwatch.py`.

**Interfaces:**
- Consumes: `sync`, `SyncResult`, `watch_dirs`, `cache_dir` from Task 4.
- Produces: `class Watcher(root, target, sync_fn=sync)` with `start()` (initial sync) and `tick()` (one poll, returns `SyncResult | None`); `main(argv=None) -> int`.

- [ ] **Step 1: Failing tests** with a recording `sync_fn`:
  - `test_start_syncs`: one call.
  - `test_change_syncs_after_quiet_tick`: edit a header; first `tick()` returns None, second syncs; a third does not.
  - `test_continuous_edits_postpone_sync`: a header edited before each of three ticks gives no call; the next quiet tick gives one.
  - `test_cpp_edit_does_not_sync` and `test_cpp_add_and_delete_sync`.
  - `test_failed_sync_waits_for_next_change`: `GENERATOR_FAILED` followed by quiet ticks gives no further calls; the next header edit does.
  - `test_deleted_cache_resyncs`: removing `ReflectionCache` triggers one sync after a quiet tick, even if `sync_fn` does not recreate it.
  - `test_sync_mode_exit_codes`: `main(["--editor", "--sync"])` returns 0 for `UNCHANGED` and `RELOAD_REQUESTED`, 1 for `GENERATOR_FAILED`.
- [ ] **Step 2:** Run the suite. Expected: failures, `Watcher` missing.
- [ ] **Step 3: Implement.** Keep the target prompt, the coloured timestamped log and `--interval`. Remove `--preset`, `--build-type`, all CMake and Ninja code and the old prune code. Watched extensions stay `SOURCE_EXTS`. Changed paths are logged relative to the root. Ctrl+C exits with 0.
- [ ] **Step 4:** Run the suite. Expected: all pass.

---

### Task 6: Documentation and end-to-end pass

**Files:** Modify `CLAUDE.md` (section "Reflection Code Generation").

- [ ] **Step 1:** Document: start `Python/venv-linux/bin/python PythonTools/PluWatch.py --editor` in a terminal and leave it running; build and install the plugin from `Tools/ClionPlugin`; `--sync` for a single pass; PluWatch prunes, so `rm -rf ReflectionCache` is needed only when PluWatch is not used; the generator takes `ReflectionCache/.generator.lock`.
- [ ] **Step 2: End to end in CLion, with the user**, PluWatch running and the final zip installed. New reflected class: one reload, class resolves. New `PLU_PROPERTY`: regenerated, no reload. Class moved between modules: one reload. Class deleted: one reload. Plain `.cpp` added: one reload. CLion closed, class added, CLion opened: the class resolves. All test files are removed afterwards.
- [ ] **Step 3:** Run the Python suite and `./gradlew test` one last time, all pass, and `python3 PythonTools/LayeringCheck.py` as before the change. Report what the user's working tree contains besides this plan's files: it must be exactly what was there at the start.
