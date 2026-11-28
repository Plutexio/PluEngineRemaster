"""A throwaway engine tree the real reflection generator can run in."""

import os
import shutil
import tempfile

TOOLS_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

FOO_H = """#pragma once
#include "Foo.generated.h"
namespace Plu {
PLU_CLASS()
class PLUA_API Foo : public EngineObject
{
    REFLECTION_BODY_FOO()
public:
    PLU_PROPERTY()
    float Speed = 1.0f;
};
}
"""

KIND_H = """#pragma once
PLU_ENUM(PyNamespace=Plu)
enum class EKind : int
{
    One,
    Two
};
"""


def write(path: str, text: str):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8") as f:
        f.write(text)


def read(path: str) -> str:
    with open(path, encoding="utf-8") as f:
        return f.read()


def make_tree() -> str:
    """Creates the tree and returns its root. The caller removes it."""
    root = tempfile.mkdtemp(prefix="pluwatch-test-")
    os.makedirs(os.path.join(root, "PythonTools"))
    for name in ("ReflectionGeneratorRegex.py", "GeneratorLock.py"):
        source = os.path.join(TOOLS_DIR, name)
        if os.path.exists(source):
            shutil.copy(source, os.path.join(root, "PythonTools", name))
    write(os.path.join(root, "LibEngine", "CMakeLists.txt"),
          'set(PLU_MODULES PluA PluB CACHE INTERNAL "")\n')
    include = os.path.join(root, "LibEngine", "PluA", "include", "PluEngine", "A")
    write(os.path.join(include, "Foo.h"), FOO_H)
    write(os.path.join(include, "Kind.h"), KIND_H)
    os.makedirs(os.path.join(root, "LibEngine", "PluB", "include", "PluEngine", "B"))
    return root
