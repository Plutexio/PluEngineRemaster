"""Cross-process lock over ReflectionCache/.

The build and PluWatch both run the reflection generator, and the generator rewrites its lists
(ClassList.txt, EnumList.txt, ProcessedList.txt) without any other synchronisation.
"""

import contextlib
import os
import sys
import time

LOCK_FILE = ".generator.lock"


def acquire_generator_lock(cache_dir: str):
    """Blocks until this process holds the lock. Closing the returned file, or exiting, releases it."""
    os.makedirs(cache_dir, exist_ok=True)
    # Never deleted: a waiter would be left holding a lock on a file nobody else opens.
    handle = open(os.path.join(cache_dir, LOCK_FILE), "a")
    if sys.platform == "win32":
        import msvcrt
        # LK_LOCK gives up after ten seconds, hence the non-blocking call in a loop.
        while True:
            try:
                handle.seek(0)
                msvcrt.locking(handle.fileno(), msvcrt.LK_NBLCK, 1)
                break
            except OSError:
                time.sleep(0.05)
    else:
        import fcntl
        fcntl.flock(handle, fcntl.LOCK_EX)
    return handle


@contextlib.contextmanager
def generator_lock(cache_dir: str):
    handle = acquire_generator_lock(cache_dir)
    try:
        yield
    finally:
        if sys.platform == "win32":
            import msvcrt
            handle.seek(0)
            msvcrt.locking(handle.fileno(), msvcrt.LK_UNLCK, 1)
        handle.close()
