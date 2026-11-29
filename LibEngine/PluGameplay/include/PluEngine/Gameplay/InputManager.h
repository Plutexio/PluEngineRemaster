//
// Created by Plutex on 2026-02-18.
//

#ifndef PLUENGINE_INPUTMANAGER_H
#define PLUENGINE_INPUTMANAGER_H
#include "PluEngine/Core.h"
#include "PluEngine/Core/Objects/EngineObject.h"
#include "InputManager.generated.h"
#include "PluEngine/Platform/PlatformInputBackend.h"

namespace Plu
{
	class IWindow;
	class GameClient;
	class GameLocalPlayer;

	PLU_CLASS()
	class PLUGAMEPLAY_API InputManager final : public EngineObject
	{
		REFLECTION_BODY_INPUTMANAGER()
	private:
		TUsePointer<PlatformInputBackend> mInputBackend;

		TUsePointer<GameClient> mGameClient;
		// Changes with every game, so a delivery in progress can tell that its game is gone.
		UInt32 mGameGeneration = 0;

		// What the game was told, kept apart from the device state: while input is withheld from
		// the game, it must see everything released even though the devices say otherwise.
		KeyboardState mGameKeyboard{};
		ButtonState mGameMouseButtons[static_cast<int>(MouseButton::Count)] = {};
		MouseState mLastSentMouse{};
		// The controller the state above was sent to.
		EngineObjectHandle mInputTarget{};

		void SetGameClient(const TUsePointer<GameClient>& gameClient);
		[[nodiscard]] TUsePointer<GameLocalPlayer> GetLocalPlayer() const;
		void SyncNewInputTarget();
		void SendInputToGame(bool deliver);
	public:
		InputManager();
		~InputManager() override;

		[[nodiscard]] bool IsKeyDown(Key key) const;

		void Init(const TUsePointer<GameClient> &gameClient, TUsePointer<IWindow> &window);
		// Stops sending input to the game. Call when the game client goes away.
		void ClearGameClient();
		void Shutdown();

		// Collects input from the backend and sends what changed to the game. Call every frame,
		// focused or not: losing focus releases everything that was held.
		void Update(bool hasFocus);
		void EndFrame();

		TUsePointer<PlatformInputBackend> GetInputBackend();

		// False withholds input from the game; the backend state stays readable.
		bool NotifyGameAboutInput = true;
	};
}

#endif //PLUENGINE_INPUTMANAGER_H
