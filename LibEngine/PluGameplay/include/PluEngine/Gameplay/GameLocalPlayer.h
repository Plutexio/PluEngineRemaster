//
// Created by Plutex on 2026-02-12.
//

#ifndef PLUENGINE_GAMELOCALPLAYER_H
#define PLUENGINE_GAMELOCALPLAYER_H
#include "PluEngine/Core.h"
#include "PluEngine/Core/Objects/EngineObject.h"
#include "GameLocalPlayer.generated.h"
#include "PluEngine/Core/InputInfo.h"

namespace Plu
{
	class CameraComponent;
	PLU_CLASS()
	class PLUGAMEPLAY_API GameLocalPlayer : public EngineObject
	{
		REFLECTION_BODY_GAMELOCALPLAYER()
	private:
		TUsePointer<SceneManager> mScenesManager;
		UInt16 mLocalPlayerIndex = 0;

		// Runs `update` on the input handlers of the controller and then of its puppet.
		template<typename Update>
		void ForwardInput(Update&& update);
	public:
		GameLocalPlayer() = default;
		~GameLocalPlayer() override = default;

		void JoinPlayerToWorld();

		void Init(const TUsePointer<SceneManager> &sceneManager, UInt16 id);
		// Null while the current world has no controller for this player.
		[[nodiscard]] TUsePointer<class Controller> FindController() const;

		// Brings handlers that have missed earlier input up to date; runs no actions.
		void SyncInput(const KeyboardState& keyboard, const MouseState& mouse);
		void OnKeyboardKeyUpdate(Key key, ButtonState state);
		void OnMouseKeyUpdate(MouseButton button, ButtonState state);
		void OnMouseUpdate(MouseState& newState);
	};
}

#endif //PLUENGINE_GAMELOCALPLAYER_H
