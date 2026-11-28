import os
import shutil
import sys
import unittest
from unittest import mock

import fixture
from fixture import read, write

sys.path.insert(0, fixture.TOOLS_DIR)

import ReflectionSync
from ReflectionSync import SyncResult, sync


def quiet(*_):
    pass


class SyncTest(unittest.TestCase):
    def setUp(self):
        self.root = fixture.make_tree()
        self.addCleanup(shutil.rmtree, self.root, ignore_errors=True)
        self.include = self.path("LibEngine/PluA/include/PluEngine/A")
        self.request = self.cache(".pluwatch/reload-request")
        self.state = self.cache(".pluwatch/state.json")
        self.generated = self.cache(".pluwatch/generated")

    def path(self, relative: str) -> str:
        return os.path.join(self.root, *relative.split("/"))

    def cache(self, relative: str) -> str:
        return self.path("ReflectionCache/" + relative)

    def sync(self, target: str = "editor") -> SyncResult:
        return sync(self.root, target, log=quiet)

    def replace_generator(self, text: str) -> str:
        generator = self.path("PythonTools/ReflectionGeneratorRegex.py")
        original = read(generator)
        write(generator, text)
        return original

    def assert_foo_gone(self, module: str = "PluA"):
        for name in ("Foo.generated.h", "Foo.generated.cpp"):
            self.assertFalse(os.path.exists(self.cache(f"{module}/{name}")), name)
        self.assertNotIn("Foo", read(self.cache(f"{module}/ClassList.txt")))
        self.assertNotIn("Foo", read(self.cache(f"{module}/ProcessedList.txt")))
        self.assertNotIn("Foo", read(self.cache(f"{module}/Init{module}Reflection.cpp")))


class FirstSyncTest(SyncTest):
    def test_first_sync_requests_reload(self):
        self.assertEqual(self.sync(), SyncResult.RELOAD_REQUESTED)
        self.assertTrue(read(self.request).strip())
        self.assertTrue(os.path.exists(self.cache("PluA/Foo.generated.cpp")))


class NextSyncTest(SyncTest):
    def setUp(self):
        super().setUp()
        self.assertEqual(self.sync(), SyncResult.RELOAD_REQUESTED)
        self.first_token = read(self.request)

    def test_second_sync_is_unchanged(self):
        self.assertEqual(self.sync(), SyncResult.UNCHANGED)
        self.assertEqual(read(self.request), self.first_token)

    def test_new_property_regenerates_without_reload(self):
        foo = os.path.join(self.include, "Foo.h")
        write(foo, read(foo).replace("float Speed = 1.0f;",
                                     "float Speed = 1.0f;\n    PLU_PROPERTY()\n    float Altitude = 2.0f;"))
        self.assertEqual(self.sync(), SyncResult.UNCHANGED)
        self.assertIn("Altitude", read(self.cache("PluA/Foo.generated.cpp")))

    def test_sync_without_reload_still_announces_generated_code(self):
        announced = read(self.generated)
        foo = os.path.join(self.include, "Foo.h")
        bar = fixture.FOO_H.replace('#include "Foo.generated.h"\n', "").replace("Foo", "Bar").replace("FOO", "BAR")
        write(foo, read(foo) + bar)
        self.assertEqual(self.sync(), SyncResult.UNCHANGED)
        self.assertIn("REFLECTION_BODY_BAR", read(self.cache("PluA/Foo.generated.h")))
        self.assertNotEqual(read(self.generated), announced)
        self.assertEqual(read(self.request), self.first_token)

    def test_failed_sync_announces_nothing(self):
        announced = read(self.generated)
        self.replace_generator("import sys\nsys.exit(1)\n")
        self.assertEqual(self.sync(), SyncResult.GENERATOR_FAILED)
        self.assertEqual(read(self.generated), announced)

    def test_generated_code_is_announced_before_the_reload(self):
        written = []
        real = ReflectionSync._write_atomic

        def record(path, text):
            written.append(os.path.basename(path))
            real(path, text)

        write(self.path("LibEngine/PluA/src/X.cpp"), "")
        with mock.patch.object(ReflectionSync, "_write_atomic", record):
            self.sync()
        self.assertEqual(written, ["generated", "reload-request", "state.json"])

    def test_new_cpp_requests_reload(self):
        write(self.path("LibEngine/PluA/src/X.cpp"), "")
        self.assertEqual(self.sync(), SyncResult.RELOAD_REQUESTED)
        self.assertNotEqual(read(self.request), self.first_token)

    def test_deleted_class(self):
        os.remove(os.path.join(self.include, "Foo.h"))
        self.assertEqual(self.sync(), SyncResult.RELOAD_REQUESTED)
        self.assert_foo_gone()

    def test_deleted_enum_header(self):
        os.remove(os.path.join(self.include, "Kind.h"))
        self.assertEqual(self.sync(), SyncResult.RELOAD_REQUESTED)
        self.assertFalse(os.path.exists(self.cache("PluA/Kind.generated.h")))
        self.assertFalse(os.path.exists(self.cache("PluA/Kind.generated.cpp")))
        self.assertNotIn("EKind", read(self.cache("PluA/EnumList.txt")))
        self.assertNotIn("EKind", read(self.cache("PluA/InitPluAReflection.cpp")))

    def test_moved_between_modules(self):
        target = self.path("LibEngine/PluB/include/PluEngine/B/Foo.h")
        os.rename(os.path.join(self.include, "Foo.h"), target)
        self.assertEqual(self.sync(), SyncResult.RELOAD_REQUESTED)
        self.assert_foo_gone("PluA")
        self.assertTrue(os.path.exists(self.cache("PluB/Foo.generated.cpp")))
        self.assertIn(target, read(self.cache("PluB/ClassList.txt")))

    def test_moved_within_module(self):
        target = os.path.join(self.include, "Sub", "Foo.h")
        os.makedirs(os.path.dirname(target))
        os.rename(os.path.join(self.include, "Foo.h"), target)
        self.sync()
        lines = [l for l in read(self.cache("PluA/ClassList.txt")).splitlines() if l.startswith("Foo - ")]
        self.assertEqual(len(lines), 1)
        self.assertIn(target, lines[0])

    def test_header_without_macros_is_pruned(self):
        write(os.path.join(self.include, "Foo.h"), "#pragma once\nclass Foo {};\n")
        self.assertEqual(self.sync(), SyncResult.RELOAD_REQUESTED)
        self.assert_foo_gone()

    def test_removed_module_is_pruned(self):
        shutil.rmtree(self.path("LibEngine/PluA"))
        write(self.path("LibEngine/CMakeLists.txt"), 'set(PLU_MODULES PluB CACHE INTERNAL "")\n')
        self.sync()
        self.assertFalse(os.path.exists(self.cache("PluA/Foo.generated.cpp")))

    def test_other_target_is_not_pruned(self):
        write(self.cache("Runtime/Game.generated.cpp"), "")
        self.sync("editor")
        self.assertTrue(os.path.exists(self.cache("Runtime/Game.generated.cpp")))

    def test_generator_failure_writes_nothing(self):
        state = read(self.state)
        original = self.replace_generator("import sys\nsys.exit(1)\n")
        write(self.path("LibEngine/PluA/src/X.cpp"), "")
        self.assertEqual(self.sync(), SyncResult.GENERATOR_FAILED)
        self.assertEqual(read(self.request), self.first_token)
        self.assertEqual(read(self.state), state)
        write(self.path("PythonTools/ReflectionGeneratorRegex.py"), original)
        self.assertEqual(self.sync(), SyncResult.RELOAD_REQUESTED)

    def test_layout_change_runs_generator_again(self):
        os.remove(self.request)
        self.replace_generator(
            "import os\n"
            "root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))\n"
            "cache = os.path.join(root, 'ReflectionCache')\n"
            "requested = os.path.exists(os.path.join(cache, '.pluwatch', 'reload-request'))\n"
            "open(os.path.join(root, 'runs.txt'), 'a').write(f'{requested}\\n')\n"
            "layout = os.path.join(cache, 'BindingsLayout.cmake')\n"
            "if not os.path.exists(layout):\n"
            "    open(layout, 'w').write('new')\n"
        )
        self.assertEqual(self.sync(), SyncResult.RELOAD_REQUESTED)
        self.assertEqual(read(self.path("runs.txt")).split(), ["False", "False"])
        self.assertTrue(os.path.exists(self.request))

    def test_targets_have_separate_fingerprints(self):
        self.assertEqual(self.sync("runtime"), SyncResult.RELOAD_REQUESTED)
        self.assertEqual(self.sync("editor"), SyncResult.UNCHANGED)

    def test_unreadable_state_counts_as_changed(self):
        write(self.state, "{broken")
        self.assertEqual(self.sync(), SyncResult.RELOAD_REQUESTED)

    def test_unchanged_sync_rewrites_no_source(self):
        generated = self.cache("PluA/Foo.generated.cpp")
        before = os.stat(generated).st_mtime_ns
        self.sync()
        self.assertEqual(os.stat(generated).st_mtime_ns, before)

    def test_interrupted_prune_does_not_lose_enum_names(self):
        os.remove(os.path.join(self.include, "Kind.h"))
        remove = os.remove

        def locked(path):
            if path.endswith("Kind.generated.h"):
                raise PermissionError(13, "in use", path)
            remove(path)

        with mock.patch.object(ReflectionSync.os, "remove", locked), self.assertRaises(PermissionError):
            self.sync()
        self.sync()
        self.assertNotIn("EKind", read(self.cache("PluA/EnumList.txt")))
        self.assertNotIn("EKind", read(self.cache("PluA/InitPluAReflection.cpp")))
        self.assertFalse(os.path.exists(self.cache("PluA/Kind.generated.h")))

    @unittest.skipIf(sys.platform == "win32" or os.geteuid() == 0, "needs enforced file permissions")
    def test_unreadable_source_is_not_a_deleted_one(self):
        for path in (os.path.join(self.include, "Foo.h"), self.include):
            mode = os.stat(path).st_mode
            os.chmod(path, 0)
            try:
                with self.assertRaises(PermissionError):
                    self.sync()
            finally:
                os.chmod(path, mode)
            self.assertTrue(os.path.exists(self.cache("PluA/Foo.generated.cpp")))
            self.assertIn("Foo", read(self.cache("PluA/ClassList.txt")))

    def test_trigger_words_without_a_reflected_type_do_not_keep_generated_code(self):
        foo = os.path.join(self.include, "Foo.h")
        reflected = read(foo)
        for text in (
            "#pragma once\nPLU_FUNCTION()\nvoid Free();\n",
            "#pragma once\nclass Foo\n{\npublic:\n    PLU_FUNCTION()\n    void Bar();\n};\n",
            "#pragma once\n// Not a PLU_CLASS any more.\nclass Foo {};\n",
            reflected.replace("PLU_CLASS()", "PLU_CLASS(PyExport, NoReflection)"),
        ):
            with self.subTest(text=text):
                write(foo, reflected)
                self.sync()
                write(foo, text)
                self.assertEqual(self.sync(), SyncResult.RELOAD_REQUESTED)
                for name in ("Foo.generated.h", "Foo.generated.cpp"):
                    self.assertFalse(os.path.exists(self.cache("PluA/" + name)), name)
                self.assertNotIn("Foo", read(self.cache("PluA/ClassList.txt")))
                self.assertNotIn("Foo", read(self.cache("PluA/InitPluAReflection.cpp")))
                self.assertEqual(self.sync(), SyncResult.UNCHANGED)

    def test_commented_out_macro_does_not_flip_on_every_sync(self):
        # The generator does not skip comments, so pruning must not either.
        foo = os.path.join(self.include, "Foo.h")
        write(foo, read(foo).replace("PLU_CLASS()", "// PLU_CLASS()"))
        self.sync()
        existed = os.path.exists(self.cache("PluA/Foo.generated.cpp"))
        self.assertEqual(self.sync(), SyncResult.UNCHANGED)
        self.assertEqual(os.path.exists(self.cache("PluA/Foo.generated.cpp")), existed)

    def test_truncated_class_list_line_is_repaired(self):
        write(self.cache("PluA/ClassList.txt"), "Foo - ['Engi")
        self.sync()
        lines = read(self.cache("PluA/ClassList.txt")).splitlines()
        self.assertEqual([len(line.split(" - ")) for line in lines], [5])

    def test_processed_list_that_is_not_an_object(self):
        write(self.cache("PluA/ProcessedList.txt"), "[1]")
        with mock.patch.object(ReflectionSync, "_generate", return_value=True):
            self.assertEqual(self.sync(), SyncResult.UNCHANGED)

    @unittest.skipIf(sys.platform == "win32", "Windows file names are always valid Unicode")
    def test_file_name_that_is_not_utf8(self):
        directory = os.fsencode(self.path("LibEngine/PluA/src"))
        os.makedirs(directory, exist_ok=True)
        open(os.path.join(directory, b"bad\xff.cpp"), "w").close()
        self.assertEqual(self.sync(), SyncResult.RELOAD_REQUESTED)


class LastClassOfTargetTest(SyncTest):
    def test_init_file_stops_calling_it(self):
        header = self.path("Runtime/Game.h")
        write(header, fixture.FOO_H.replace("Foo", "Game").replace("FOO", "GAME").replace("PLUA_API ", ""))
        self.sync("runtime")
        init = self.cache("Runtime/InitRuntimeReflection.cpp")
        self.assertIn("Register_Reflection_Game", read(init))
        os.remove(header)
        self.assertEqual(self.sync("runtime"), SyncResult.RELOAD_REQUESTED)
        self.assertNotIn("Register_Reflection_Game", read(init))
        # The application may call the function, so it has to stay.
        self.assertIn("void InitRuntimeReflection()", read(init))


if __name__ == "__main__":
    unittest.main()
