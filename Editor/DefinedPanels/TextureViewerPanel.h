//
// Created by Plutex on 5/4/26.
//

#ifndef PLUENGINE_TEXTUREVIEWERPANEL_H
#define PLUENGINE_TEXTUREVIEWERPANEL_H
#include "Panels/EditorPanel.h"
#include "PluBase/PluUUID.h"
#include "PluEngine/Core.h"
#include "PluEngine/PluTypes.h"
#include "PluEngine/Render/RenderTarget.h"
#include "Utils/ImageViewNavigation.h"
#include "TextureViewerPanel.generated.h"


namespace Plu
{
    struct RenderTargetUIInfo;

    PLU_CLASS()
    class TextureViewerPanel : public EditorPanel
    {
        REFLECTION_BODY_TEXTUREVIEWERPANEL()
    private:
        PluUUIDType mRenderTarget = 0;
        bool mShowDepth = false;
        RenderTargetChannel mChannel = RenderTargetChannel::RGB;
        Vec2 mDepthRange = Vec2(0.0f, 1.0f);
        ImageViewNavigation mNavigation;

        void DrawTargetCombo(const DynamicArray<RenderTargetUIInfo>& targets, const RenderTargetUIInfo* current);
        void DrawToolbar(const RenderTargetUIInfo& target);
        void DrawImage(const RenderTargetUIInfo& target);
    public:
        using EditorPanel::EditorPanel;

        void ShowRenderTarget(PluUUIDType renderTarget, bool depth);

        String GetPanelName() override;
        void OnHide() override;
        void OnShow() override;
        void OnUpdate(float deltaTime) override;
    };
}



#endif //PLUENGINE_TEXTUREVIEWERPANEL_H
