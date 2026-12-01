#include "TestFramework.h"

#include "FakeImGuiBackends.h"
#include "FakeWindow.h"

#include "imgui_internal.h"

#include "PluBase/Log.h"
#include "PluBase/ThreadAffinity.h"
#include "PluEngine/Platform/WindowsManager.h"
#include "PluEngine/Render/ImGui/ImGuiManager.h"

#include <algorithm>

using namespace Plu;
using namespace PluTest;

namespace
{
    using Calls = std::vector<std::string>;

    struct EngineRuntime
    {
        EngineRuntime()
        {
            static const bool initialized = [] {
                Log::Init();
                RegisterMainThread();
                return true;
            }();
            (void)initialized;
        }
    };

    struct ImGuiManagerFixture : EngineRuntime
    {
        Calls Recorded;
        TOwningPointer<FakePlatformBackend> Platform = CreateOwning<FakePlatformBackend>(&Recorded);
        TOwningPointer<FakeRendererBackend> Renderer = CreateOwning<FakeRendererBackend>(&Recorded);
        TOwningPointer<ImGuiManager> Manager = CreateOwning<ImGuiManager>();
        TOwningPointer<FakeWindow> MainWindow = CreateOwning<FakeWindow>(0u, true);
        TOwningPointer<FakeWindow> SecondWindow = CreateOwning<FakeWindow>(1u, true);
        TOwningPointer<FakeWindow> ThirdWindow = CreateOwning<FakeWindow>(2u, true);
        TOwningPointer<FakeWindow> PlainWindow = CreateOwning<FakeWindow>(3u, false);

        ImGuiManagerFixture()
        {
            Manager->Initialize(Platform, Renderer);
        }

        ~ImGuiManagerFixture()
        {
            Manager->Shutdown();
            ImGui::SetCurrentContext(nullptr);
        }

        void CreateMainAndSecond()
        {
            Manager->CreateContextForWindow(MainWindow);
            Manager->CreateContextForWindow(SecondWindow);
        }

        void DrawFrame(const TUsePointer<IWindow>& window)
        {
            PLU_CHECK(Manager->BeginFrame(window));
            Manager->EndFrame(window);
        }

        void DrawFrameThatGrowsAtlas(const TUsePointer<IWindow>& window)
        {
            PLU_CHECK(Manager->BeginFrame(window));
            for (float fontSize = 60.0f; fontSize <= 240.0f; fontSize += 60.0f) {
                ImGui::PushFont(nullptr, fontSize);
                ImGui::TextUnformatted("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789");
                ImGui::PopFont();
            }
            Manager->EndFrame(window);
        }

        size_t CountOf(const std::string& call) const
        {
            return static_cast<size_t>(std::count(Recorded.begin(), Recorded.end(), call));
        }

        size_t LastIndexOf(const std::string& call) const
        {
            const auto found = std::find(Recorded.rbegin(), Recorded.rend(), call);
            return static_cast<size_t>(Recorded.rend() - found);
        }
    };
}

PLU_TEST(ImGuiManager_WindowWithoutInitImGuiGetsNoContext)
{
    ImGuiManagerFixture f;
    f.Manager->CreateContextForWindow(f.MainWindow);
    f.Manager->CreateContextForWindow(f.PlainWindow);
    PLU_CHECK(f.PlainWindow->GetImGuiContext() == nullptr);

    ImGui::SetCurrentContext(f.MainWindow->GetImGuiContext());
    PLU_CHECK_FALSE(f.Manager->BeginFrame(f.PlainWindow));
    PLU_CHECK(ImGui::GetCurrentContext() == f.MainWindow->GetImGuiContext());
}

PLU_TEST(ImGuiManager_ClosingWindowBeginsNoFrame)
{
    ImGuiManagerFixture f;
    f.CreateMainAndSecond();
    ImGui::SetCurrentContext(f.MainWindow->GetImGuiContext());
    f.SecondWindow->SetImGuiContext(nullptr);
    PLU_CHECK_FALSE(f.Manager->BeginFrame(f.SecondWindow));
    PLU_CHECK(ImGui::GetCurrentContext() == f.MainWindow->GetImGuiContext());
}

PLU_TEST(ImGuiManager_SecondWindowSharesAtlas)
{
    ImGuiManagerFixture f;
    f.CreateMainAndSecond();
    ImGuiContext* mainContext = f.MainWindow->GetImGuiContext();
    ImGuiContext* secondContext = f.SecondWindow->GetImGuiContext();
    PLU_CHECK(mainContext != nullptr);
    PLU_CHECK(secondContext != nullptr);
    PLU_CHECK(mainContext->IO.Fonts == secondContext->IO.Fonts);
    PLU_CHECK(secondContext->IO.Fonts->OwnerContext == mainContext);
}

PLU_TEST(ImGuiManager_ContextEnablesDockingWithoutMultiViewport)
{
    ImGuiManagerFixture f;
    f.Manager->CreateContextForWindow(f.MainWindow);
    const ImGuiConfigFlags flags = f.MainWindow->GetImGuiContext()->IO.ConfigFlags;
    PLU_CHECK((flags & ImGuiConfigFlags_DockingEnable) != 0);
    PLU_CHECK((flags & ImGuiConfigFlags_NavEnableKeyboard) != 0);
    PLU_CHECK_FALSE((flags & ImGuiConfigFlags_ViewportsEnable) != 0);
    PLU_CHECK(f.MainWindow->GetImGuiContext()->IO.IniFilename == nullptr);
}

PLU_TEST(ImGuiManager_CreateTwiceKeepsContext)
{
    ImGuiManagerFixture f;
    f.Manager->CreateContextForWindow(f.MainWindow);
    ImGuiContext* firstContext = f.MainWindow->GetImGuiContext();
    const Calls callsAfterFirst = f.Recorded;
    f.Manager->CreateContextForWindow(f.MainWindow);
    PLU_CHECK(f.MainWindow->GetImGuiContext() == firstContext);
    PLU_CHECK(f.Recorded == callsAfterFirst);
}

PLU_TEST(ImGuiManager_CreateKeepsCurrentContext)
{
    ImGuiManagerFixture f;
    f.Manager->CreateContextForWindow(f.MainWindow);
    ImGui::SetCurrentContext(f.MainWindow->GetImGuiContext());
    f.Manager->CreateContextForWindow(f.SecondWindow);
    PLU_CHECK(ImGui::GetCurrentContext() == f.MainWindow->GetImGuiContext());
}

PLU_TEST(ImGuiManager_FailedRendererInitLeavesWindowWithoutContext)
{
    ImGuiManagerFixture f;
    f.Renderer->RefuseInit = true;
    f.Manager->CreateContextForWindow(f.MainWindow);
    PLU_CHECK(f.MainWindow->GetImGuiContext() == nullptr);
    PLU_CHECK_FALSE(f.Manager->BeginFrame(f.MainWindow));
    PLU_CHECK_EQ(f.CountOf("PlatformShutdown"), 1u);
}

PLU_TEST(ImGuiManager_EndFrameSubmitsOnce)
{
    ImGuiManagerFixture f;
    f.Manager->CreateContextForWindow(f.MainWindow);
    f.DrawFrame(f.MainWindow);
    PLU_CHECK_EQ(f.CountOf("Submit 0"), 1u);
    PLU_CHECK(f.Renderer->SubmittedContext == f.MainWindow->GetImGuiContext());
}

PLU_TEST(ImGuiManager_BeginFrameDiscardsOldDrawData)
{
    ImGuiManagerFixture f;
    f.Manager->CreateContextForWindow(f.MainWindow);
    f.DrawFrame(f.MainWindow);
    f.Recorded.clear();
    f.DrawFrame(f.MainWindow);
    PLU_CHECK(f.Recorded == (Calls{"Discard 0", "Submit 0"}));
}

PLU_TEST(ImGuiManager_CloseDiscardsDrawData)
{
    ImGuiManagerFixture f;
    f.CreateMainAndSecond();
    f.DrawFrame(f.MainWindow);
    f.DrawFrame(f.SecondWindow);
    f.Recorded.clear();

    const ImGuiWindowContextOps ops = f.Manager->MakeWindowContextOps();
    ops.RequestTeardown(1);
    PLU_CHECK(f.Recorded == Calls{"Discard 1"});
    PLU_CHECK(ops.IsTornDown(1));

    ops.DestroyForWindow(1);
    PLU_CHECK(f.Recorded == (Calls{"Discard 1", "Shutdown 1", "PlatformShutdown"}));
    PLU_CHECK(f.SecondWindow->GetImGuiContext() == nullptr);
}

PLU_TEST(ImGuiManager_WindowClosedMidFrameEndsWithoutSubmitting)
{
    ImGuiManagerFixture f;
    f.CreateMainAndSecond();
    f.DrawFrame(f.MainWindow);
    PLU_CHECK(f.Manager->BeginFrame(f.SecondWindow));
    f.SecondWindow->SetImGuiContext(nullptr);
    f.Manager->EndFrame(f.SecondWindow);
    PLU_CHECK_EQ(f.CountOf("Submit 1"), 0u);
    f.DrawFrame(f.MainWindow);
    PLU_CHECK_EQ(f.CountOf("Submit 0"), 2u);
}

PLU_TEST(ImGuiManager_MainWindowKeepsDrawingAfterSecondCloses)
{
    ImGuiManagerFixture f;
    f.CreateMainAndSecond();
    f.DrawFrame(f.MainWindow);
    f.DrawFrame(f.SecondWindow);
    f.Manager->DestroyContextForWindow(1);
    f.DrawFrame(f.MainWindow);
    PLU_CHECK_EQ(f.CountOf("Submit 0"), 2u);
}

PLU_TEST(ImGuiManager_ShutdownDestroysMainWindowLast)
{
    ImGuiManagerFixture f;
    f.CreateMainAndSecond();
    f.Manager->CreateContextForWindow(f.ThirdWindow);
    f.DrawFrame(f.MainWindow);
    f.Manager->Shutdown();

    PLU_CHECK_EQ(f.CountOf("Shutdown 0"), 1u);
    PLU_CHECK(f.LastIndexOf("Shutdown 0") > f.LastIndexOf("Shutdown 1"));
    PLU_CHECK(f.LastIndexOf("Shutdown 0") > f.LastIndexOf("Shutdown 2"));
    PLU_CHECK(f.MainWindow->GetImGuiContext() == nullptr);
    PLU_CHECK(f.SecondWindow->GetImGuiContext() == nullptr);
    PLU_CHECK(f.ThirdWindow->GetImGuiContext() == nullptr);
}

PLU_TEST(ImGuiManager_ClosingSecondaryWindowLeavesSharedTexturesToOwner)
{
    ImGuiManagerFixture f;
    f.CreateMainAndSecond();
    f.DrawFrame(f.MainWindow);
    f.DrawFrame(f.SecondWindow);
    f.Manager->DestroyContextForWindow(1);
    PLU_CHECK(f.Renderer->TexturesSeenAtShutdown.empty());
}

PLU_TEST(ImGuiManager_OwnerReleasesTexturesCreatedByOtherWindows)
{
    ImGuiManagerFixture f;
    f.CreateMainAndSecond();
    f.DrawFrame(f.MainWindow);
    const ImFontAtlas* atlas = f.MainWindow->GetImGuiContext()->IO.Fonts;
    const int texturesBefore = atlas->TexList.Size;
    f.DrawFrameThatGrowsAtlas(f.SecondWindow);
    const std::vector<ImTextureData*> atlasTextures(atlas->TexList.begin(), atlas->TexList.end());
    PLU_CHECK(static_cast<int>(atlasTextures.size()) > texturesBefore);

    f.Manager->Shutdown();
    PLU_CHECK(f.Renderer->TexturesSeenAtShutdown == atlasTextures);
}

PLU_TEST(ImGuiManager_ShutdownOutlivesDestroyedWindow)
{
    ImGuiManagerFixture f;
    f.CreateMainAndSecond();
    f.SecondWindow = nullptr;
    f.Manager->Shutdown();
    PLU_CHECK_EQ(f.CountOf("Shutdown 1"), 1u);
}

PLU_TEST(ImGuiManager_DpiChangeRescalesStyle)
{
    ImGuiManagerFixture f;
    f.Manager->CreateContextForWindow(f.MainWindow);
    f.DrawFrame(f.MainWindow);
    const ImGuiStyle atScaleOne = f.MainWindow->GetImGuiContext()->Style;

    f.Platform->DpiScale = 2.0f;
    f.DrawFrame(f.MainWindow);
    const ImGuiStyle& atScaleTwo = f.MainWindow->GetImGuiContext()->Style;
    PLU_CHECK_EQ(atScaleTwo.FontScaleDpi, 2.0f);
    PLU_CHECK_EQ(atScaleTwo.ItemSpacing.x, atScaleOne.ItemSpacing.x * 2.0f);

    f.Platform->DpiScale = 1.0f;
    f.DrawFrame(f.MainWindow);
    PLU_CHECK_EQ(f.MainWindow->GetImGuiContext()->Style.ItemSpacing.x, atScaleOne.ItemSpacing.x);
    PLU_CHECK_EQ(f.MainWindow->GetImGuiContext()->Style.IndentSpacing, atScaleOne.IndentSpacing);
}

PLU_TEST(ImGuiManager_DpiChangeKeepsUserFontSize)
{
    ImGuiManagerFixture f;
    f.Manager->CreateContextForWindow(f.MainWindow);
    f.MainWindow->GetImGuiContext()->Style.FontSizeBase = 27.0f;
    f.MainWindow->GetImGuiContext()->Style.FontScaleMain = 1.25f;
    f.DrawFrame(f.MainWindow);
    f.Platform->DpiScale = 1.5f;
    f.DrawFrame(f.MainWindow);
    PLU_CHECK_EQ(f.MainWindow->GetImGuiContext()->Style.FontSizeBase, 27.0f);
    PLU_CHECK_EQ(f.MainWindow->GetImGuiContext()->Style.FontScaleMain, 1.25f);
}

PLU_TEST(ImGuiManager_SameDpiLeavesStyleAlone)
{
    ImGuiManagerFixture f;
    f.Manager->CreateContextForWindow(f.MainWindow);
    f.MainWindow->GetImGuiContext()->Style.WindowRounding = 42.0f;
    f.DrawFrame(f.MainWindow);
    PLU_CHECK_EQ(f.MainWindow->GetImGuiContext()->Style.WindowRounding, 42.0f);
}

PLU_TEST(ImGuiManager_DestroyUnknownWindowIsIgnored)
{
    ImGuiManagerFixture f;
    f.Manager->CreateContextForWindow(f.MainWindow);
    const Calls callsBefore = f.Recorded;
    f.Manager->DestroyContextForWindow(42);
    PLU_CHECK(f.Recorded == callsBefore);
}

PLU_TEST(ImGuiManager_AttachCreatesContextsForExistingWindows)
{
    ImGuiManagerFixture f;
    TOwningPointer<WindowsManager> windowsManager = CreateOwning<WindowsManager>();
    windowsManager->RegisterWindow(f.MainWindow);
    windowsManager->RegisterWindow(f.PlainWindow);
    f.Manager->AttachToWindowsManager(windowsManager);
    PLU_CHECK(f.MainWindow->GetImGuiContext() != nullptr);
    PLU_CHECK(f.PlainWindow->GetImGuiContext() == nullptr);
}

PLU_TEST(ImGuiManager_AttachRoutesWindowClosing)
{
    ImGuiManagerFixture f;
    TOwningPointer<WindowsManager> windowsManager = CreateOwning<WindowsManager>();
    windowsManager->RegisterWindow(f.MainWindow);
    windowsManager->RegisterWindow(f.SecondWindow);
    f.Manager->AttachToWindowsManager(windowsManager);
    windowsManager->RequestCloseWindow(1);
    PLU_CHECK(f.SecondWindow->GetImGuiContext() == nullptr);
    PLU_CHECK_EQ(f.CountOf("Discard 1"), 1u);
}
