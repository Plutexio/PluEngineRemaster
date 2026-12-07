//
// Created by Plutex on 11/26/26.
//

#include "PluEngine/Render/GraphicsAPIController.h"

#include "PluEngine/Core/ApplicationInfo.h"
#include "PluEngine/Core/Objects/EngineObjectManager.h"
#include "PluEngine/Gameplay/Scenes/SceneManager.h"

Plu::TOwningPointer<Plu::GraphicsApiController> Plu::GraphicsApiController::CreateApiController(
    const TClassPointer<GraphicsApiController> &controllerClass, ApplicationInfo *appInfo, const TUsePointer<SceneRenderer> &sceneRenderer)
{
    PLU_CORE_ASSERT(!controllerClass.GetRawType()->IsAbstract, "Provide a valid class for GraphicsApiController!")
    TUsePointer<GraphicsApiController> newController = appInfo->AppObjectManager->CreateObject(controllerClass.GetRawType());
    // mAppInfo first: Init() already needs its siblings (the platform, the window).
    newController->mAppInfo = appInfo;
    newController->Init(sceneRenderer);
    return appInfo->AppObjectManager->GetObjectAsOwner<GraphicsApiController>(newController->GetObjectHandle());
}

void Plu::GraphicsApiController::FinishedRenderScenes()
{
    mAppInfo->AppScenesManager->OnViewsRendered();
}

