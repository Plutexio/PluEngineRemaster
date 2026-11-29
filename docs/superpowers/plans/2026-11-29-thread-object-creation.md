# Thread Object Creation Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A worker thread can build a tree of owned objects under a `ThreadCreationLock` and hand all of it to another thread with one atomic store.

**Architecture:** A control block points at a `ThreadOwnerToken` instead of storing a thread id. A thread-local slot names the token new blocks take: the thread's immortal default one, or the open lock's. Ending the lock rewrites the token's owner and then runs callbacks, through which `EngineObjectManager` publishes the objects built under it.

**Tech Stack:** C++20, PluSTL, PluBase, PluCore, the PluSTL test runner, ThreadSanitizer.

**Spec:** `docs/superpowers/specs/2026-11-29-thread-object-creation-design.md`

## Global Constraints

- Everything in the repository is in English.
- PluSTL stays header-only and names no engine types; PluBase names no engine types.
- Checks exist only under `!defined(NDEBUG) && !defined(PLU_DISABLE_PTR_THREAD_CHECKS)`. Without them: no TLS access, no token refcounting, `ownerToken` null. `sizeof(ControlBlockBase)` stays 40 on 64-bit in both.
- A null token means "unchecked", never a failure.
- Do not touch the reflection system (`TypeInfo`, `TypeTraits`, `ReflectionBase`) or `VulkanGraphicsController`, and do not move asset loading onto workers.
- `Casts.h`, `TOwningPointer.h`, `TUsePointer.h` are CRLF, every other file here is LF. Keep each file's endings; check with `git diff --stat`.
- The working tree holds the user's changes to `HELPERS.md` and `PluUtils.{h,cpp}`: leave them alone, add only your own hunks.
- Do not commit or push unless the user asks. When asked: PluSTL, then PluBase (commit + push each), then the engine with the pointer bumps.

## Review Focus

1. The worker exits before the target uses or destroys the object: it stays valid and the block frees its token (Task 2 test).
2. A constructor throws under a lock: nothing is published, no slot leaks, the lock still ends (Task 5 test).
3. Another thread creates objects while a slot is reserved but unpublished: the slot is not reused (Task 5 test).
4. A queue reallocates or pops on the worker after the handoff: only moves happen (Task 3 test).
5. A `TUsePointer` outlives both the owner and the lock: the block, then the token, are freed on whichever thread drops last (Task 2 test).

## Files

| File | Responsibility |
|---|---|
| `PluSTL/include/PluSTL/Pointers/ThreadOwnerToken.h` (new) | token, per-thread slot accessor, checks macro |
| `PluSTL/include/PluSTL/Pointers/ThreadObjectCreation.h` (new) | context, lock, `CreateOwningForThread` |
| `PluSTL/include/PluSTL/Pointers/{ControlBlock,TOwningPointer}.h` | token in the block; ownership query, converting move |
| `PluSTL/tests/Test_ThreadObjectCreation.cpp` (new), `tests/CMakeLists.txt` | tests |
| `PluBase/src/ThreadOwnerToken.cpp` (new), `PluBase/CMakeLists.txt` | the one process-wide slot |
| `LibEngine/PluCore/.../Objects/EngineObjectManager.{h,inl,cpp}` | `CreateObjectForThread` |
| `LibEngine/PluCore/include/PluEngine/Core/Events/EventDispatcher.h` | atomic handle counter |
| `Tests/PluCoreTests/Test_CreateObjectForThread.cpp` (new), `Tests/CMakeLists.txt` | manager tests |
| `HELPERS.md`, `MULTITHREADING.md`, `ThreadPool.h`, `PluSTL/README.md` | docs |

**PluSTL test commands** (used by Tasks 1–3):

```bash
cmake --preset PluDebugLinux-Tests && cmake --build --preset PluDebugLinux-Tests
cmake-build-debug-tests/PluSTL/tests/PluSTLTests
cmake --preset PluDebugLinux-Tests-TSan && cmake --build --preset PluDebugLinux-Tests-TSan
cmake-build-debug-tests-tsan/PluSTL/tests/PluSTLTests
```

Pass: the run ends with `0 failed`, and TSan prints no `WARNING: ThreadSanitizer`.

---

### Task 1: Owner token in the control block

**Files:** Create `ThreadOwnerToken.h`, `Test_ThreadObjectCreation.cpp`. Modify `ControlBlock.h`, `TOwningPointer.h`, `tests/CMakeLists.txt`.

**Interfaces — Produces:**

```cpp
// PLU_PTR_THREAD_CHECKS is 1 or 0, from the condition in Global Constraints.
struct ThreadOwnerToken
{
    std::atomic<std::thread::id> Owner;
    std::atomic<int> RefCount{1};
    const bool Immortal;                       // AddRef/Release are no-ops
    ThreadOwnerToken(std::thread::id owner, bool immortal);
    void AddRef();                             // relaxed
    void Release();                            // acq_rel, deletes at 0
    static inline std::atomic<int> sLiveCounted{0};   // checks only: live non-immortal tokens, for tests
};
ThreadOwnerToken*& CurrentThreadOwnerTokenSlot();      // this thread's slot, null until first use
ThreadOwnerToken* AcquireCurrentThreadOwnerToken();    // null without checks; otherwise AddRef'ed
// ControlBlockBase: ThreadOwnerToken* ownerToken (replaces owningThread)
// TOwningPointer<T>: [[nodiscard]] bool IsOwnedByCurrentThread() const;  null pointer or token -> true
```

- [ ] **Step 1: Write the failing tests** (add the file to `tests/CMakeLists.txt`)

```cpp
PLU_TEST(ThreadOwnership_PlainObjectBelongsToItsCreator)
{
    auto p = Plu::CreateOwning<int>(5);
    PLU_CHECK(p.IsOwnedByCurrentThread());
    bool other = true;
    std::thread([&] { other = p.IsOwnedByCurrentThread(); }).join();
    PLU_CHECK_FALSE(other);
}
PLU_TEST(ThreadOwnership_NullPointerIsOwnedAnywhere)   // PLU_CHECK(TOwningPointer<int>().IsOwnedByCurrentThread())
PLU_TEST(ThreadOwnership_PlainObjectsTakeNoCountedToken) // sLiveCounted unchanged by 100 CreateOwning calls
static_assert(sizeof(void*) != 8 || sizeof(Plu::ControlBlockBase) == 40);
```

- [ ] **Step 2: Build; expect a compile error** naming `IsOwnedByCurrentThread`.
- [ ] **Step 3: Write `ThreadOwnerToken.h`.** Default tokens are created on first acquire, `Immortal`, deliberately never freed (LSan may report one per exited thread; say so in a comment). The slot accessor:
  - without `PLUSTL_EXTERNAL_OWNER_TOKEN`: inline, a function-local `thread_local`;
  - with it: declaration only, marked `PLUSTL_OWNER_TOKEN_API`, which on `_WIN32` is `dllexport` when `PLUSTL_OWNER_TOKEN_EXPORTS` is defined and `dllimport` otherwise, and empty elsewhere.
- [ ] **Step 4: Switch `ControlBlockBase` to `ownerToken`.** The constructor acquires, the destructor releases (if not null). `PLU_PTR_ASSERT_OWNER(control)` passes when the control or its token is null or `Owner.load(acquire)` is this thread. Delete copy operations of `ControlBlockBase`. Rewrite the "owner is fixed for life" comment.
- [ ] **Step 5: Add `IsOwnedByCurrentThread`**, run the PluSTL test commands. Expected: pass.

### Task 2: Context, lock, `CreateOwningForThread`

**Files:** Create `ThreadObjectCreation.h`. Test: `Test_ThreadObjectCreation.cpp`.

**Interfaces — Produces:**

```cpp
class ThreadObjectCreationContext            // immutable, shareable between workers
{
public:
    explicit ThreadObjectCreationContext(std::thread::id targetThread);   // empty id asserts
    [[nodiscard]] std::thread::id GetTargetThread() const;
};
class ThreadCreationLock                     // non-copyable, non-movable, no operator new
{
public:
    explicit ThreadCreationLock(const ThreadObjectCreationContext& context);
    ~ThreadCreationLock();                   // Release()
    void Release();                          // idempotent
    void OnRelease(MoveOnlyFunction<void()> callback);   // must not throw; asserts after Release()
    [[nodiscard]] bool IsCurrent() const;    // open and innermost on this thread; true without checks
    static bool IsAnyOpenOnThisThread();     // false without checks
};
template<typename T, typename... Args>
TOwningPointer<T> CreateOwningForThread(ThreadCreationLock& lock, Args&&... args);   // asserts lock.IsCurrent()
```

- [ ] **Step 1: Write the failing tests.** Each runs the worker in a `std::thread` with the test thread as target and checks from both sides with `IsOwnedByCurrentThread`:

```cpp
PLU_TEST(ThreadCreation_WorkerOwnsUntilTheLockEnds)      // inside: worker true; after scope: worker false, target true
PLU_TEST(ThreadCreation_NestedObjectsMoveToo)            // struct Outer { TOwningPointer<int> Inner = CreateOwning<int>(1); };
                                                         // created by plain CreateOwning and by TOwningPointer(new Outer)
PLU_TEST(ThreadCreation_TargetMayCopyAndDestroyAfterJoin)// worker joined first; copy, deref, destroy; sLiveCounted back to start
PLU_TEST(ThreadCreation_ObjectDyingInsideTheLock)        // sLiveCounted back to start
PLU_TEST(ThreadCreation_UsePointerOutlivesOwnerAndLock)  // use pointer dropped last, on the worker; sLiveCounted back to start
PLU_TEST(ThreadCreation_EarlyReleaseIsIdempotent)        // later objects in the scope belong to the worker's default token
PLU_TEST(ThreadCreation_NestedLocksRestoreTheOuterOne)   // inner handed off, outer still the worker's, then handed off
PLU_TEST(ThreadCreation_UnwindingEndsTheLock)            // throw inside; IsAnyOpenOnThisThread() false, object handed off
PLU_TEST(ThreadCreation_CallbacksRunInOrderAfterTheFlip) // callbacks record 1, 2 and see IsOwnedByCurrentThread() == false
PLU_TEST(ThreadCreation_StressManyWorkersOneContext)     // StressThreadCount() workers x 2000 objects, moved through
                                                         // ConcurrentQueue, drained, copied and destroyed by the target;
                                                         // sLiveCounted back to start
```

- [ ] **Step 2: Build; expect a compile error** for the missing header.
- [ ] **Step 3: Implement the header.** With checks the constructor makes a counted token owned by this thread, saves the slot's previous value and installs the token. `Release()`, in this order: restore the slot, store the target in `Owner` (release order), drop the lock's own reference, run the callbacks. LIFO order and same-thread use are asserted. Without checks only the callbacks remain. Keep callbacks in a `Queue`. `IsAnyOpenOnThisThread` is true when the slot holds a non-immortal token.
- [ ] **Step 4: Run the PluSTL test commands.** Expected: pass, TSan clean.
- [ ] **Step 5: Compile the header with `-DNDEBUG`** (`clang++ -std=c++20 -DNDEBUG -fsyntax-only -IPluSTL/include -x c++ PluSTL/include/PluSTL/Pointers/ThreadObjectCreation.h`). Expected: no output apart from a possible `#pragma once in main file`.

### Task 3: Converting move

**Files:** Modify `TOwningPointer.h` (CRLF). Test: `Test_ThreadObjectCreation.cpp`.

**Interfaces — Produces:** `template<typename U> TOwningPointer(TOwningPointer<U>&&) noexcept` and the matching `operator=`, with the `static_assert` of the converting copy. No owner check on the source; assignment releases the old target first.

- [ ] **Step 1: Write the failing tests**

```cpp
PLU_TEST(OwningPointer_ConvertingMoveMigratesTheReference)
{
    auto derived = Plu::CreateOwning<Derived>();
    Plu::TOwningPointer<Base> base = std::move(derived);
    PLU_CHECK_EQ(base.GetOwningCount(), 1);
    PLU_CHECK_FALSE(derived);
}
PLU_TEST(OwningPointer_ConvertingMoveAssignReleasesTheOldTarget)   // the old object's destructor ran once
PLU_TEST(OwningPointer_ConvertingCopyFromLvalueStillCopies)        // count 2, source set
PLU_TEST(OwningPointer_ConvertingMoveWorksAfterTheHandoff)         // on the worker, after the lock; target owns it, count 1
PLU_TEST(OwningPointer_QueueMovesAfterTheHandoff)                  // worker pushes 100 handed-off pointers into Queue<TOwningPointer<Base>>,
                                                                   // growing it, and pops one into an empty variable
```

- [ ] **Step 2: Run; expect** the first test to fail with `actual: 2, expected: 1`. (The handoff tests assert-abort before the fix; add them after Step 3.)
- [ ] **Step 3: Implement, run the PluSTL test commands.** Expected: pass.

### Task 4: One slot per process in PluBase

**Files:** Create `PluBase/src/ThreadOwnerToken.cpp`. Modify `PluBase/CMakeLists.txt`.

**Interfaces — Consumes:** `CurrentThreadOwnerTokenSlot`. **Produces:** its only definition inside the engine.

- [ ] **Step 1:** Define the function over a file-local `thread_local ThreadOwnerToken*`. The target gets PUBLIC `PLUSTL_EXTERNAL_OWNER_TOKEN` and PRIVATE `PLUSTL_OWNER_TOKEN_EXPORTS`. Compiled in every configuration.
- [ ] **Step 2: Build the editor:** `cmake --build --preset PluDebugLinux-Editor`. Expected: links. A failure in an unrelated file is reported to the user, not fixed.
- [ ] **Step 3: Check there is one definition:** `for f in cmake-build-debug-editor/Editor/libPlu*.so; do nm -DC --defined-only $f | grep -q CurrentThreadOwnerTokenSlot && echo $f; done`. Expected: only `libPluBase.so`.

### Task 5: `CreateObjectForThread`

**Files:** Modify `EngineObjectManager.{h,inl,cpp}`, `EventDispatcher.h`, `Tests/CMakeLists.txt`. Create `Tests/PluCoreTests/Test_CreateObjectForThread.cpp`.

**Interfaces — Produces:**

```cpp
template<class T, typename... Args>
TUsePointer<T> CreateObjectForThread(ThreadCreationLock& lock, Args&&... args);
TUsePointer<EngineObject> CreateObjectForThread(ThreadCreationLock& lock, const TypeInfo* Class);
// private, shared by all four create functions
EngineObjectHandle RegisterObject(TOwningPointer<EngineObject> created);
EngineObjectHandle RegisterObjectForThread(ThreadCreationLock& lock, TOwningPointer<EngineObject> created);
UInt32 AcquireSlotUnlocked();                                  // takes a free slot or appends one; it stays null
void InitObjectUnlocked(EngineObject& object, UInt32 slot);    // handle, dispatcher, short-term id
```

- [ ] **Step 1: Add the test target.** In `Tests/CMakeLists.txt`, `if(TARGET PluCore)`: executable `PluCoreTests` (PluSTL's `Main.cpp` plus the new file), `target_link_libraries(... PRIVATE PluCore)`, `add_test`. The test class derives from `EngineObject` and returns a function-local static `TypeInfo`; use no `PLU_*` reflection macros.
- [ ] **Step 2: Write the failing tests**

```cpp
PLU_TEST(CreateObjectForThread_InvisibleUntilTheLockEnds)
// inside: use pointer valid, handle not failed, IsValid(handle) false, GetObjectAsUser null;
// after: IsValid true, the target takes GetObjectAsOwner and destroys it through DestroyObject
PLU_TEST(CreateObjectForThread_ReservedSlotIsNotReused)      // target creates 10 objects meanwhile; all 11 handles differ
PLU_TEST(CreateObjectForThread_DestroyBeforePublishIsANoOp)  // still published afterwards
PLU_TEST(CreateObjectForThread_ThrowingConstructorPublishesNothing) // GetNumberOfObjects unchanged, the lock ends normally
PLU_TEST(CreateObjectForThread_EventDispatcherMovesToo)      // the target subscribes and dispatches after the handoff
PLU_TEST(CreateObjectForThread_StressWorkers)                // StressThreadCount() workers x 200; every handle unique and valid
PLU_TEST(CreateObject_StillWorksOnTheOwningThread)
```

- [ ] **Step 3: Build; expect a compile error** for `CreateObjectForThread`. Command (build-dir flag is restored in Task 6):
  `cmake --preset PluDebugLinux-Editor -DPLU_BUILD_TESTS=ON && cmake --build cmake-build-debug-editor --target PluCoreTests`
- [ ] **Step 4: Implement.** Construct outside the mutex. `RegisterObjectForThread` reserves the slot and initialises the object under `unique_lock`, then registers an `OnRelease` callback that moves the owner into `mObjects[slot]` under `unique_lock` and does nothing else with it. Wrap the owner as `EngineObject*`, as `CreateObject` does today, and get the `TUsePointer<T>` by `DynamicCast` on a use pointer. Plain `CreateObject` (both) asserts `!ThreadCreationLock::IsAnyOpenOnThisThread()` with a message naming `CreateObjectForThread`. A Python type asserts and returns null. `PLU_PROFILE_SCOPE` goes in `RegisterObjectForThread` and in the publishing callback; forward-declare the lock in the header, include it in the `.inl`.
- [ ] **Step 5:** `EventDispatcher::s_NextHandle` becomes `inline static std::atomic<EventHandle>`, incremented with relaxed `fetch_add`.
- [ ] **Step 6: Run** `cmake-build-debug-editor/Tests/PluCoreTests`. Expected: `0 failed`.

### Task 6: Documentation and final verification

**Files:** `HELPERS.md`, `MULTITHREADING.md`, `ThreadPool.h`, `PluSTL/README.md`.

- [ ] **Step 1: Docs, new text in English.** `HELPERS.md`: the pointer contract section (token, converting move, context, lock, both `...ForThread` functions) and the `ParallelFor` row. `MULTITHREADING.md`: pointer affinity and thread pool sections, with the spec's "Rules to document" and the approved usage examples (asset through a queue, `ParallelFor`, `CreateObjectForThread`). `ThreadPool.h`: the comment allows owning pointers under a `ThreadCreationLock` opened in the body. `README.md`: the affinity paragraph and the two new headers.
- [ ] **Step 2: Restore the build dir and build everything:** `cmake --preset PluDebugLinux-Editor -DPLU_BUILD_TESTS=OFF`, then build presets `PluDebugLinux-Editor` and `PluDebugLinux-Tests`. Expected: success.
- [ ] **Step 3: Release compiles without checks:** build `PluCore` in `cmake-build-release-editor` (`cmake --build cmake-build-release-editor --target PluCore`). Expected: success.
- [ ] **Step 4: Run** both PluSTL test binaries, `Python/venv-linux/bin/python PythonTools/LayeringCheck.py`, and start `cmake-build-debug-editor/Editor/PluEditor` for about 20 s. Expected: tests pass, layering unchanged, no new pointer-affinity assert compared with the start before the change (Task 4 Step 2 is a good moment to record it).
- [ ] **Step 5: `git diff --stat`** in the engine, PluSTL and PluBase. Expected: only this plan's files plus the user's earlier changes, and no whole-file line-ending diffs. Report; commit only if asked.
