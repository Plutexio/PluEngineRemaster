//
// Created by Plutex on 2026-02-12.
//

#include "PluEngine/Gameplay/GameLocalPlayer.h"

#include "PluEngine/Gameplay/Controller.h"
#include "PluEngine/Gameplay/Scenes/ScenesManager.h"
#include "PluEngine/Gameplay/Scenes/SceneManager.h"
#include "PluEngine/Gameplay/Scenes/SceneWorld.h"

void Plu::GameLocalPlayer::JoinPlayerToWorld()
{
	mScenesManager->GetCurrentWorld()->JoinPlayerLocally(mLocalPlayerIndex);
}

void Plu::GameLocalPlayer::Init(const TUsePointer<SceneManager> &sceneManager, UInt16 id)
{
	mScenesManager = sceneManager;
	mLocalPlayerIndex = id;
}

Plu::TUsePointer<Plu::Controller> Plu::GameLocalPlayer::FindController() const
{
	if (!mScenesManager) return nullptr;
	TUsePointer<SceneWorld> world = mScenesManager->GetCurrentWorld();
	if (!world) return nullptr;
	// The current world may not be the player's: an overlay scene has no controller.
	return world->GetControllerByID(mLocalPlayerIndex);
}

template<typename Update>
void Plu::GameLocalPlayer::ForwardInput(Update&& update)
{
	TUsePointer<Controller> controller = FindController();
	if (!controller) return;
	TUsePointer<Puppet> puppet = controller->GetControllerPuppet();
	update(*controller->GetInputHandler());

	// The callback may have ended the game or possessed another puppet.
	if (!controller || !puppet || !(controller->GetControllerPuppet() == puppet)) return;
	update(*puppet->GetInputHandler());
}

void Plu::GameLocalPlayer::SyncInput(const KeyboardState& keyboard, const MouseState& mouse)
{
	ForwardInput([&](InputHandler& handler) { handler.SyncState(keyboard, mouse); });
}

void Plu::GameLocalPlayer::OnKeyboardKeyUpdate(Key key, ButtonState state)
{
	ForwardInput([&](InputHandler& handler) { handler.UpdateKeyState(key, state); });
}

void Plu::GameLocalPlayer::OnMouseKeyUpdate(MouseButton button, ButtonState state)
{
	ForwardInput([&](InputHandler& handler) { handler.UpdateMouseKeyState(button, state); });
}

void Plu::GameLocalPlayer::OnMouseUpdate(MouseState &newState)
{
	ForwardInput([&](InputHandler& handler) { handler.UpdateMouseState(&newState); });
}
