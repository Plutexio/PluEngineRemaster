//
// Created by Plutex on 2026-02-18.
//

#include "PluEngine/Gameplay/InputManager.h"

#include <algorithm>

#include "PluEngine/Gameplay/Controller.h"
#include "PluEngine/Gameplay/GameClient.h"
#include "PluEngine/Gameplay/GameLocalPlayer.h"

#include "PluEngine/Core/Objects/EngineObjectManager.h"
#include "PluEngine/Core/Reflection/ReflectionBase.h"
#include "PluEngine/Platform/InputBackendFactory.h"

Plu::InputManager::InputManager()
{
	mInputBackend = InputBackendFactory::Create(TypeRegistry::GetInstance()->GetObjectManager());
}

Plu::InputManager::~InputManager()
{
	// During engine shutdown the object manager is already going away and frees the backend itself.
	const TUsePointer<EngineObjectManager> objectManager = TypeRegistry::GetInstance()->GetObjectManager();
	if (mInputBackend && objectManager) objectManager->DestroyObject(mInputBackend->GetObjectHandle());
}

bool Plu::InputManager::IsKeyDown(Key key) const {
	return mInputBackend->GetKeyboard().IsDown(key);
}

void Plu::InputManager::Init(const TUsePointer<GameClient> &gameClient, TUsePointer<IWindow> &window)
{
	SetGameClient(gameClient);
	mInputBackend->SetWindow(window);
	// A previous game may have ended with its input still withheld (F8 in PIE).
	NotifyGameAboutInput = true;
}

void Plu::InputManager::ClearGameClient()
{
	SetGameClient(nullptr);
}

void Plu::InputManager::SetGameClient(const TUsePointer<GameClient>& gameClient)
{
	mGameClient = gameClient;
	++mGameGeneration;
	mGameKeyboard = {};
	mLastSentMouse = {};
	mInputTarget = {};
	for (ButtonState& state : mGameMouseButtons) state = ButtonState::Released;
}

Plu::TUsePointer<Plu::GameLocalPlayer> Plu::InputManager::GetLocalPlayer() const
{
	if (!mGameClient) return nullptr;
	return mGameClient->GetLocalPlayerByID(0);
}

void Plu::InputManager::Update(bool hasFocus)
{
	mInputBackend->Update(hasFocus);
	SyncNewInputTarget();
	SendInputToGame(hasFocus && NotifyGameAboutInput);
}

void Plu::InputManager::EndFrame()
{
	mInputBackend->EndFrame();
}

void Plu::InputManager::SyncNewInputTarget()
{
	TUsePointer<GameLocalPlayer> player = GetLocalPlayer();
	TUsePointer<Controller> controller = player ? player->FindController() : TUsePointer<Controller>();
	const EngineObjectHandle target = controller ? controller->GetObjectHandle() : EngineObjectHandle{};
	if (target == mInputTarget) return;
	mInputTarget = target;

	// A new world brings a new controller, which has not seen the keys held since before it. They
	// are synced rather than pressed again: the press already had its effect in the old world.
	if (controller) player->SyncInput(mGameKeyboard, mLastSentMouse);
}

void Plu::InputManager::SendInputToGame(bool deliver)
{
	// The player is looked up for every event and the generation checked after it: what the game
	// does in response may take the player, or the whole game, away.
	const UInt32 generation = mGameGeneration;

	for (int k = 0; k < static_cast<int>(Key::Count); ++k) {
		TUsePointer<GameLocalPlayer> player = GetLocalPlayer();
		if (!player) return;
		const Key key = static_cast<Key>(k);
		ButtonState& state = mGameKeyboard.keys[k];
		const ButtonState before = state;
		PlatformInputBackend::TickState(state, deliver && mInputBackend->GetKeyboard().IsDown(key));
		if (before == state) continue;
		player->OnKeyboardKeyUpdate(key, state);
		if (generation != mGameGeneration) return;
	}

	for (int b = 0; b < static_cast<int>(MouseButton::Count); ++b) {
		TUsePointer<GameLocalPlayer> player = GetLocalPlayer();
		if (!player) return;
		const MouseButton button = static_cast<MouseButton>(b);
		ButtonState& state = mGameMouseButtons[b];
		const ButtonState before = state;
		PlatformInputBackend::TickState(state, deliver && mInputBackend->GetMouse().IsDown(button));
		if (before == state) continue;
		player->OnMouseKeyUpdate(button, state);
		if (generation != mGameGeneration) return;
	}

	MouseState mouse = deliver ? mInputBackend->GetMouse() : mLastSentMouse;
	if (!deliver) {
		mouse.deltaX = mouse.deltaY = 0.0f;
		mouse.scrollX = mouse.scrollY = 0.0f;
	}
	std::copy(std::begin(mGameMouseButtons), std::end(mGameMouseButtons), std::begin(mouse.buttons));

	// Compared with the last state the game got, not with the previous frame: scroll is added
	// before Update() and cleared in EndFrame(), so neither change is visible within a frame.
	const bool moved = mouse.deltaX != 0.0f || mouse.deltaY != 0.0f;
	if (!moved && mouse == mLastSentMouse) return;

	TUsePointer<GameLocalPlayer> player = GetLocalPlayer();
	if (!player) return;
	mLastSentMouse = mouse;
	player->OnMouseUpdate(mouse);
}

void Plu::InputManager::Shutdown()
{
	if (mInputBackend) mInputBackend->Shutdown();
}

Plu::TUsePointer<Plu::PlatformInputBackend> Plu::InputManager::GetInputBackend()
{
	return mInputBackend;
}
