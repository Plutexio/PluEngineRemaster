project(PluTests)

# The container tests themselves live in the PluSTL submodule (PluSTL/tests, target
# PluSTLTests) and are enabled from the root CMakeLists through PLUSTL_BUILD_TESTS. This
# directory holds the engine-side tests that reuse its runner.

add_executable(PluEngineTests
        ${CMAKE_SOURCE_DIR}/PluSTL/tests/Main.cpp
        PluSTLTests/Test_GlmHash.cpp
        EditorTests/Test_ImageViewNavigation.cpp
)

target_include_directories(PluEngineTests PRIVATE
        ${CMAKE_SOURCE_DIR}/PluSTL/tests       # TestFramework.h
        ${CMAKE_SOURCE_DIR}/Editor             # header-only editor utilities
        # Test_GlmHash.cpp covers PluBase/GlmHash.h — the DefaultHash
        # specializations for Vec2/3/4, Quaternion and Matrix4. That header depends on
        # glm and PluSTL only, both header-only, so covering it here costs no engine
        # dependency: nothing below links or builds any PluEngine or PluBase target.
        ${CMAKE_SOURCE_DIR}/ThirdParty/glm
        ${CMAKE_SOURCE_DIR}/PluBase/include)

target_link_libraries(PluEngineTests PRIVATE PluSTL::PluSTL)

if(PLU_TESTS_TSAN)
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(PluEngineTests PRIVATE -fsanitize=thread -g -O1 -fno-omit-frame-pointer)
        target_link_options(PluEngineTests PRIVATE -fsanitize=thread)
    endif()
endif()

add_test(NAME PluEngineTests COMMAND PluEngineTests)

# Tests that need PluCore. Only in a configuration that builds the engine (a tests-only configure
# has no such target).
if(TARGET PluCore)
    add_executable(PluCoreTests
            ${CMAKE_SOURCE_DIR}/PluSTL/tests/Main.cpp
            PluCoreTests/Test_CreateObjectForThread.cpp
            PluCoreTests/Test_PluUUID.cpp
            PluCoreTests/Test_JsonStrings.cpp
            PluCoreTests/Test_BoundingBoxFitCamera.cpp
    )

    target_include_directories(PluCoreTests PRIVATE ${CMAKE_SOURCE_DIR}/PluSTL/tests)
    # PluPlatform defines PluImGuiTLS, which PluCore uses through imgui and does not define itself.
    target_link_libraries(PluCoreTests PRIVATE PluCore PluPlatform)

    add_test(NAME PluCoreTests COMMAND PluCoreTests)
endif()

if(TARGET PluRender)
    add_executable(PluRenderTests
            ${CMAKE_SOURCE_DIR}/PluSTL/tests/Main.cpp
            PluRenderTests/Test_ImGuiManager.cpp
            PluRenderTests/Test_VulkanImGuiRendererBackend.cpp
            PluRenderTests/Test_SceneRenderer.cpp
    )

    target_include_directories(PluRenderTests PRIVATE
            ${CMAKE_SOURCE_DIR}/PluSTL/tests
            PluRenderTests)
    target_link_libraries(PluRenderTests PRIVATE PluRender)

    add_test(NAME PluRenderTests COMMAND PluRenderTests)
endif()
