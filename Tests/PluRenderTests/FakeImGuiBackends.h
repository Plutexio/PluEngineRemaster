#ifndef PLU_TESTS_FAKEIMGUIBACKENDS_H
#define PLU_TESTS_FAKEIMGUIBACKENDS_H

#include "imgui.h"

#include "PluEngine/Platform/ImGuiPlatformBackend.h"
#include "PluEngine/Platform/Window.h"
#include "PluEngine/Render/ImGui/ImGuiRendererBackend.h"

#include <string>
#include <vector>

namespace PluTest
{
    class FakePlatformBackend final : public Plu::IImGuiPlatformBackend
    {
    public:
        explicit FakePlatformBackend(std::vector<std::string>* calls) : mCalls(calls) {}

        void InitForWindow(const Plu::TUsePointer<Plu::IWindow>&) override {}

        void NewFrame() override
        {
            ImGui::GetIO().DisplaySize = ImVec2(100.0f, 100.0f);
            ImGui::GetIO().DeltaTime = 1.0f / 60.0f;
        }

        void Shutdown() override { mCalls->push_back("PlatformShutdown"); }

        float GetDpiScale(const Plu::TUsePointer<Plu::IWindow>&) override { return DpiScale; }

        float DpiScale = 1.0f;

    private:
        std::vector<std::string>* mCalls;
    };

    class FakeRendererBackend final : public Plu::IImGuiRendererBackend
    {
    public:
        explicit FakeRendererBackend(std::vector<std::string>* calls) : mCalls(calls) {}

        bool InitForWindow(const Plu::TUsePointer<Plu::IWindow>& window) override
        {
            if (RefuseInit) return false;
            Record("Init", window->GetWindowID());
            ImGui::GetIO().BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
            return true;
        }

        void NewFrame() override {}

        void SubmitDrawData(UInt32 windowID, ImGuiContext* context) override
        {
            Record("Submit", windowID);
            SubmittedContext = context;
            for (ImTextureData* texture : *ImGui::GetDrawData()->Textures) {
                if (texture->Status == ImTextureStatus_WantCreate) texture->SetTexID(1);
                if (texture->Status != ImTextureStatus_WantDestroy) texture->SetStatus(ImTextureStatus_OK);
            }
        }

        void DiscardDrawData(UInt32 windowID) override { Record("Discard", windowID); }

        void ShutdownForWindow(UInt32 windowID) override
        {
            Record("Shutdown", windowID);
            TexturesSeenAtShutdown.clear();
            for (ImTextureData* texture : ImGui::GetPlatformIO().Textures) TexturesSeenAtShutdown.push_back(texture);
            for (ImTextureData* texture : ImGui::GetPlatformIO().Textures) {
                if (texture->RefCount != 1) continue;
                texture->SetTexID(ImTextureID_Invalid);
                texture->SetStatus(ImTextureStatus_Destroyed);
            }
            ImGui::GetIO().BackendFlags &= ~ImGuiBackendFlags_RendererHasTextures;
        }

        bool RefuseInit = false;
        ImGuiContext* SubmittedContext = nullptr;
        std::vector<ImTextureData*> TexturesSeenAtShutdown;

    private:
        void Record(const char* call, UInt32 windowID)
        {
            mCalls->push_back(std::string(call) + " " + std::to_string(windowID));
        }

        std::vector<std::string>* mCalls;
    };
}

#endif
