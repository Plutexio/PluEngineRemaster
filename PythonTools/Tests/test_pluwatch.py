import io
import os
import shutil
import subprocess
import sys
import unittest
from unittest import mock

import fixture
from fixture import write

sys.path.insert(0, fixture.TOOLS_DIR)

import PluWatch
from ReflectionSync import SyncResult, cache_dir


class WatcherTest(unittest.TestCase):
    def setUp(self):
        self.root = fixture.make_tree()
        self.addCleanup(shutil.rmtree, self.root, ignore_errors=True)
        os.makedirs(cache_dir(self.root))
        self.header = os.path.join(self.root, "LibEngine", "PluA", "include", "PluEngine", "A", "Foo.h")
        self.source = os.path.join(self.root, "LibEngine", "PluA", "src", "Foo.cpp")
        write(self.source, "")
        self.result = SyncResult.UNCHANGED
        self.calls = 0
        self.clock = 1_000_000_000
        patcher = mock.patch.object(PluWatch, "log")
        patcher.start()
        self.addCleanup(patcher.stop)
        self.watcher = PluWatch.Watcher(self.root, "editor", sync_fn=self.fake_sync)
        self.watcher.start()
        self.calls = 0

    def fake_sync(self, root, target, log=None):
        self.assertEqual((root, target), (self.root, "editor"))
        self.calls += 1
        return self.result

    def edit(self, path: str):
        # An explicit mtime: two edits within the filesystem's timestamp granularity must differ.
        self.clock += 10_000_000_000
        os.utime(path, ns=(self.clock, self.clock))

    def ticks(self, count: int) -> list:
        return [self.watcher.tick() for _ in range(count)]

    def test_start_syncs(self):
        self.watcher.start()
        self.assertEqual(self.calls, 1)

    def test_nothing_changed_does_not_sync(self):
        self.assertEqual(self.ticks(3), [None, None, None])

    def test_change_syncs_after_quiet_tick(self):
        self.edit(self.header)
        self.assertEqual(self.ticks(3), [None, SyncResult.UNCHANGED, None])
        self.assertEqual(self.calls, 1)

    def test_continuous_edits_postpone_sync(self):
        for _ in range(3):
            self.edit(self.header)
            self.watcher.tick()
        self.assertEqual(self.calls, 0)
        self.ticks(2)
        self.assertEqual(self.calls, 1)

    def test_cpp_edit_does_not_sync(self):
        self.edit(self.source)
        self.ticks(3)
        self.assertEqual(self.calls, 0)

    def test_cpp_add_and_delete_sync(self):
        added = os.path.join(os.path.dirname(self.source), "New.cpp")
        write(added, "")
        self.ticks(2)
        self.assertEqual(self.calls, 1)
        os.remove(added)
        self.ticks(2)
        self.assertEqual(self.calls, 2)

    def test_unrelated_file_does_not_sync(self):
        write(os.path.join(self.root, "LibEngine", "PluA", "notes.txt"), "")
        self.ticks(3)
        self.assertEqual(self.calls, 0)

    def test_edit_during_sync_is_not_lost(self):
        self.edit(self.header)
        self.watcher.tick()
        original = self.watcher.sync_fn

        def edit_while_syncing(*args, **kwargs):
            self.edit(self.header)
            return original(*args, **kwargs)

        self.watcher.sync_fn = edit_while_syncing
        self.watcher.tick()
        self.watcher.sync_fn = original
        self.ticks(2)
        self.assertEqual(self.calls, 2)

    def test_failed_sync_waits_for_next_change(self):
        self.result = SyncResult.GENERATOR_FAILED
        self.edit(self.header)
        self.ticks(5)
        self.assertEqual(self.calls, 1)
        self.edit(self.header)
        self.ticks(2)
        self.assertEqual(self.calls, 2)

    def test_os_error_does_not_end_the_watch(self):
        self.watcher.sync_fn = mock.Mock(side_effect=PermissionError("locked"))
        self.edit(self.header)
        self.assertEqual(self.ticks(2), [None, SyncResult.GENERATOR_FAILED])

    def test_os_error_is_retried(self):
        self.watcher.sync_fn = mock.Mock(side_effect=[PermissionError("locked"), SyncResult.UNCHANGED])
        self.edit(self.header)
        self.assertEqual(self.ticks(4), [None, SyncResult.GENERATOR_FAILED, SyncResult.UNCHANGED, None])

    def test_os_error_on_start_is_retried(self):
        self.watcher.sync_fn = mock.Mock(side_effect=[PermissionError("locked"), SyncResult.UNCHANGED])
        self.watcher.start()
        self.assertEqual(self.ticks(2), [SyncResult.UNCHANGED, None])

    def test_os_error_retries_are_bounded(self):
        self.watcher.sync_fn = mock.Mock(side_effect=PermissionError("locked"))
        self.edit(self.header)
        self.ticks(30)
        self.assertEqual(self.watcher.sync_fn.call_count, 1 + PluWatch.OS_ERROR_RETRIES)
        self.edit(self.header)
        self.ticks(30)
        self.assertEqual(self.watcher.sync_fn.call_count, 2 * (1 + PluWatch.OS_ERROR_RETRIES))

    def test_deleted_cache_resyncs(self):
        shutil.rmtree(cache_dir(self.root))
        self.ticks(5)
        self.assertEqual(self.calls, 1)


class CacheLossTest(unittest.TestCase):
    """Cache deletions around the real sync, whose result decides what counts as lost."""

    def setUp(self):
        self.root = fixture.make_tree()
        self.addCleanup(shutil.rmtree, self.root, ignore_errors=True)
        patcher = mock.patch.object(PluWatch, "log")
        patcher.start()
        self.addCleanup(patcher.stop)
        self.generated = os.path.join(cache_dir(self.root), "PluA", "Foo.generated.cpp")
        self.watcher = PluWatch.Watcher(self.root, "editor")
        self.watcher.start()

    def wipe(self):
        shutil.rmtree(cache_dir(self.root))

    def assert_recovers_and_settles(self):
        for _ in range(4):
            self.watcher.tick()
        self.assertTrue(os.path.exists(self.generated))
        self.assertTrue(os.path.exists(os.path.join(cache_dir(self.root), ".pluwatch", "state.json")))
        self.assertEqual([self.watcher.tick() for _ in range(3)], [None, None, None])

    def test_deleted(self):
        self.wipe()
        self.assert_recovers_and_settles()

    def test_deleted_and_recreated_between_polls(self):
        self.wipe()
        subprocess.run([sys.executable, os.path.join(self.root, "PythonTools", "ReflectionGeneratorRegex.py"),
                        "-bqp", "LibEngine"], check=True, stdout=subprocess.DEVNULL)
        self.assert_recovers_and_settles()

    def test_contents_deleted_but_not_hidden_files(self):
        for name in os.listdir(cache_dir(self.root)):
            if not name.startswith("."):
                shutil.rmtree(os.path.join(cache_dir(self.root), name))
        self.assert_recovers_and_settles()

    def test_deleted_during_a_sync(self):
        real = self.watcher.sync_fn

        def wiped(*args, **kwargs):
            real(*args, **kwargs)
            self.wipe()
            return SyncResult.GENERATOR_FAILED

        self.watcher.sync_fn = wiped
        self.watcher.start()
        self.watcher.sync_fn = real
        self.assert_recovers_and_settles()


class LogTest(unittest.TestCase):
    def test_text_the_console_cannot_encode(self):
        raw = io.BytesIO()
        console = io.TextIOWrapper(raw, encoding="ascii")
        with mock.patch.object(PluWatch.sys, "stdout", console):
            PluWatch.log("gen", "nie uda\u0142o si\u0119")
            console.flush()
        self.assertIn(b"nie uda", raw.getvalue())


class MainTest(unittest.TestCase):
    def run_sync(self, result: SyncResult) -> int:
        with mock.patch.object(PluWatch, "sync", return_value=result), mock.patch.object(PluWatch, "log"):
            return PluWatch.main(["--editor", "--sync"])

    def test_sync_mode_exit_codes(self):
        self.assertEqual(self.run_sync(SyncResult.UNCHANGED), 0)
        self.assertEqual(self.run_sync(SyncResult.RELOAD_REQUESTED), 0)
        self.assertEqual(self.run_sync(SyncResult.GENERATOR_FAILED), 1)

    def test_ctrl_c_exits_cleanly(self):
        with mock.patch.object(PluWatch, "Watcher"), mock.patch.object(PluWatch, "log"), \
                mock.patch.object(PluWatch.time, "sleep", side_effect=KeyboardInterrupt), \
                mock.patch("builtins.print"):
            self.assertEqual(PluWatch.main(["--runtime"]), 0)


if __name__ == "__main__":
    unittest.main()
