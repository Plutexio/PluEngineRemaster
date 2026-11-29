# Creating owned objects on worker threads

## Intent

Assets and graphics API resources (later maybe widgets) are to be built on worker threads and
then handed to the thread that keeps them. Everything else stays in the single-threaded game loop.

Today `ControlBlockBase::owningThread` is fixed when the control block is created, so anything a
worker builds belongs to that worker forever. In Debug, the first copy, `->` or release on another
thread asserts. Building an object on a worker must be possible, and after the build the worker's
ownership must end, for the object **and everything created inside it**.

## Goals

- A worker builds a whole object tree; one operation moves all of it to the target thread.
- Existing loaders and serializers work unchanged inside the scope. They create internals through
  `CreateOwning`, `TOwningPointer(raw)` and `TypeInfo::Construct`.
- Full affinity checking is kept: before the handoff only the worker may use the owning pointers,
  after it only the target.
- No drastic performance cost. Release: no checks, no TLS access, no token refcounting. Debug: an
  object created outside a lock pays one TLS lookup on creation (instead of `get_id`) and one extra
  dereference per check. The handoff itself is O(1) in the number of control blocks.

## Non-goals

- Moving the asset manager's loading onto workers. This change delivers the mechanism only.
- Transferring an arbitrary existing object between threads (the older Release + Take design).
- Making `TUsePointer` dereference safe against concurrent destruction.
- Changing the reflection system.
- Fixing `VulkanGraphicsController` (it creates its swapchain `TextureView`s on a worker and the
  manager destroys the controller on main). It is the obvious first user, but a separate change.
- Destroying GPU resources at the right time (frames in flight).

## Anti-goals

- A slower ordinary `CreateOwning` / `CreateObject` path in Release.
- Weakening the check, so that a worker could touch objects it did not create.

## Approaches

- **A. Shared owner token (chosen by the user).** A control block points at a token that holds the
  owning thread. All blocks created under one lock share a token; the handoff is one atomic store.
  Costs a dereference per check and a refcount on locked blocks, both Debug only.
- **B. Target as owner from the start**, with an exception for the worker while the lock lives.
  Simplest, but the worker could touch every object of the target, and the target an unfinished one.
- **C. The lock records every block** and rewrites their thread ids at the end. Checks stay as
  cheap as today, the handoff is O(n) and every block grows by a list node.

## Design

### Usage

```cpp
ThreadObjectCreationContext ctx(GetMainThreadId());   // target owner; may be shared by workers
TOwningPointer<StaticMesh> mesh;
{
    ThreadCreationLock lock(ctx);                     // this thread owns what it creates here
    mesh = CreateOwningForThread<StaticMesh>(lock);   // user's name and shape
}                                                     // ownership passes to the target
queue.PushBack(std::move(mesh));                      // moves are thread-neutral
```

### PluSTL (`Pointers/`)

- `ThreadOwnerToken`: `std::atomic<std::thread::id> Owner`, an atomic refcount, an `Immortal` flag.
- `ControlBlockBase::owningThread` is replaced by `ThreadOwnerToken* ownerToken`; the block stays
  the same size. In a build without checks it is null. `PLU_PTR_ASSERT_OWNER` treats a null token as
  unchecked, so mixing translation units with and without `NDEBUG` is harmless.
- The `ControlBlockBase` constructor takes the thread's current token. Outside a lock that is the
  thread's own default token: immortal, created on first use, never refcounted, deliberately leaked
  (one per thread). Under a lock it is the lock's token, refcounted, released in `~ControlBlockBase`.
- The current-token slot is thread-local and must be **one per thread in the process**. An inline
  `thread_local` would be duplicated per DLL on Windows, so PluSTL only declares an accessor:
  - by default PluSTL provides an inline implementation, for standalone use and `PluSTLTests`;
  - with `PLUSTL_EXTERNAL_OWNER_TOKEN` defined it only declares the function, with an
    import/export macro taken from the build (`dllimport` for consumers, `dllexport` for its owner).
- `ThreadObjectCreationContext`: immutable, holds the target `std::thread::id`. An empty id asserts.
- `ThreadCreationLock`: non-copyable, non-movable, stack only. The constructor creates a fresh token
  owned by the calling thread and makes it current; the destructor, or an earlier explicit
  `Release()`, restores the previous token, stores the target id in `Owner`, then runs the completion
  callbacks in registration order. Locks nest in LIFO order and end on the thread that started them
  (Debug asserts). It also ends normally during exception unwinding.
- The lock offers `OnRelease(MoveOnlyFunction<void()>)` so a higher layer can publish objects
  without PluSTL naming engine types. Callbacks must not throw.
- `CreateOwningForThread<T>(ThreadCreationLock&, Args&&...)` is `CreateOwning<T>` plus a Debug
  assert that the lock is the calling thread's current one. The ambient token does the work; the
  function makes the intent explicit. Plain `CreateOwning` inside the scope gives the same result.

### Converting move of `TOwningPointer`

`TOwningPointer<Base> b = std::move(derived)` silently copies today: there is no converting move, so
the copy template wins, the strong count goes to 2 and the source stays set (verified). After the
lock ends that copy asserts on the worker, and so does the leftover source when it dies. A converting
move constructor and move assignment are added, with the same relation between the types as the
converting copy, thread-neutral like the existing move: the reference migrates, no count changes,
the source becomes null. Copying from an lvalue keeps its behaviour.

### PluBase

`ThreadAffinity.cpp` (or a new source file) defines the accessor. The target adds
`PLUSTL_EXTERNAL_OWNER_TOKEN` as a PUBLIC definition. It is compiled in every configuration.

### `EngineObjectManager`

- `CreateObjectForThread<T>(ThreadCreationLock&, Args&&...)` and
  `CreateObjectForThread(ThreadCreationLock&, const TypeInfo*)`, both returning `TUsePointer`, so the
  worker can configure the object before it is published.
- Construction happens outside the mutex. A slot is then reserved under `unique_lock`, left null;
  handle, event dispatcher and short-term id are set on the worker. A reserved slot is already
  invalid to every reader, because `IsValidUnlocked` and the iterating readers skip null slots.
- The owning pointer waits in an `OnRelease` callback, which moves it into its slot under
  `unique_lock`. The token is flipped first, so nobody sees an object the worker still owns. The
  callback only moves, it never dereferences or copies an owner.
- Slots reserved but not yet published must not be reused. `DestroyObject` on such a handle finds it
  invalid and does nothing; the object is still published at the end of the lock.
- The manager must outlive every open lock that created objects through it.
- A Python type asserts and returns null (it needs the GIL and the main thread).
- Plain `CreateObject` while a lock is open on the thread asserts in Debug, because it would publish
  an object the worker still owns. The message names `CreateObjectForThread`.
- Shared code between the create paths is factored out instead of copied a third time.

### `EventDispatcher`

`s_NextHandle` becomes atomic (relaxed `fetch_add`), since dispatchers of different objects may now
be subscribed to on different threads. One dispatcher is still used by one thread at a time.

### Rules to document

- `ParallelFor` helpers and queued tasks do not inherit the caller's lock. Each body opens its own.
- Every owning pointer must leave the worker (moved out) or die before the lock ends. One left on the
  worker asserts when destroyed there.
- Statics, `thread_local` caches and `PLU_TIMER_START` entries created inside a lock go to the target
  with everything else. Start and end a manual timer inside the same lock. `PLU_PROFILE_SCOPE` is
  unaffected.
- The queue or slot-map mutex used for the handoff publishes the object's contents.

### Tests

In `PluSTL/tests` (they must run with checks on, and the stress cases under `PLUSTL_TESTS_TSAN`):
ownership before and after the handoff, nested objects created in a constructor, objects that die
before the lock ends, nested locks, early `Release()`, unwinding, surviving `TUsePointer`s, token
lifetime (no leak, no early free), converting moves (counts, null source, use after the handoff),
many workers sharing one context, callback order after the flip.
A wrong-thread use is tested by querying ownership, so no assert has to fire in-process.

Engine side: build the Debug editor and start it. The slot-map behaviour gets a test if
`EngineObjectManager` can be linked into a test target without pulling in the application; otherwise
it is checked by a temporary call in the editor that is removed afterwards.

### Documentation

`HELPERS.md` (pointer contract, thread pool), `MULTITHREADING.md` (pointer affinity, thread pool
section), the `ThreadPool.h` comment that forbids `TOwningPointer` on workers, PluSTL's `README.md`.

## Constraints

- PluSTL stays header-only and names no engine types. PluSTL and PluBase are submodules: commit and
  push there first, then bump the pointers in the engine.
- Some PluSTL files are CRLF; edits keep line endings.
- English in all files; the profiling-timer rule in `CLAUDE.md` applies to the new manager paths.

## Left to the builder

File split inside `Pointers/`, exact names of private members and of the accessor and its export
macro, the query used by tests, how the shared create path is factored.

**Status:** approved by the user on 2026-11-29, including the converting move.

## Calls made while writing (not stated by the user)

Immortal per-thread default token; `OnRelease` callbacks; `TUsePointer` as the return type of
`CreateObjectForThread`; assert on plain `CreateObject` under a lock; mechanism only, with no
`VulkanGraphicsController` or asset-loading change.
