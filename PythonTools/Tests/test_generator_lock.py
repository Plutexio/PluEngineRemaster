import os
import shutil
import subprocess
import sys
import tempfile
import time
import unittest

import fixture

sys.path.insert(0, fixture.TOOLS_DIR)

import GeneratorLock

# Holds the lock of argv[1] for argv[2] seconds and says so once it has it.
HOLDER = """
import sys, time
sys.path.insert(0, sys.argv[3])
from GeneratorLock import generator_lock
with generator_lock(sys.argv[1]):
    print("held", flush=True)
    time.sleep(float(sys.argv[2]))
"""


def start_holder(cache_dir: str, seconds: float) -> subprocess.Popen:
    holder = subprocess.Popen(
        [sys.executable, "-c", HOLDER, cache_dir, str(seconds), fixture.TOOLS_DIR],
        stdout=subprocess.PIPE, text=True,
    )
    assert holder.stdout.readline().strip() == "held"
    return holder


class GeneratorLockTest(unittest.TestCase):
    def setUp(self):
        self.cache = os.path.join(tempfile.mkdtemp(prefix="pluwatch-lock-"), "ReflectionCache")
        self.addCleanup(shutil.rmtree, os.path.dirname(self.cache), ignore_errors=True)

    def start(self, seconds: float) -> subprocess.Popen:
        holder = start_holder(self.cache, seconds)
        self.addCleanup(holder.stdout.close)
        self.addCleanup(holder.wait)
        self.addCleanup(holder.kill)
        return holder

    def test_second_holder_waits(self):
        self.start(0.5)
        begin = time.monotonic()
        with GeneratorLock.generator_lock(self.cache):
            waited = time.monotonic() - begin
        self.assertGreaterEqual(waited, 0.4)

    def test_released_when_holder_is_killed(self):
        holder = self.start(60)
        holder.kill()
        begin = time.monotonic()
        with GeneratorLock.generator_lock(self.cache):
            self.assertLess(time.monotonic() - begin, 2)

    def test_can_be_taken_again(self):
        for _ in range(2):
            with GeneratorLock.generator_lock(self.cache):
                self.assertTrue(os.path.exists(os.path.join(self.cache, ".generator.lock")))

    def test_generator_waits_for_lock(self):
        root = fixture.make_tree()
        self.addCleanup(shutil.rmtree, root, ignore_errors=True)
        with GeneratorLock.generator_lock(os.path.join(root, "ReflectionCache")):
            generator = subprocess.Popen(
                [sys.executable, os.path.join(root, "PythonTools", "ReflectionGeneratorRegex.py"),
                 "-bqp", "LibEngine"],
                stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
            )
            time.sleep(0.5)
            self.assertIsNone(generator.poll())
        self.assertEqual(generator.wait(timeout=10), 0)


if __name__ == "__main__":
    unittest.main()
