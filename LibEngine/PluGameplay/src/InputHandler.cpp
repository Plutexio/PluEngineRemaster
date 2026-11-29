//
// Created by Plutex on 2026-02-27.
//

#include "PluEngine/Gameplay/InputHandler.h"

namespace
{
	// By value on purpose: an action may rebind itself or destroy its handler while it runs.
	void RunAction(std::function<void()> action, const char* kind)
	{
		try {
			action();
		} catch (const std::exception& e) {
			PLU_CORE_ERROR("Error while calling {} action. {}", kind, e.what());
		} catch (...) {
			PLU_CORE_ERROR("Unknown error while calling {} action.", kind);
		}
	}
}

Plu::InputHandler::~InputHandler()
{
	mHoldActions.Clear();
	mPressedActions.Clear();
	mReleasedActions.Clear();
	mMouseReleaseActions.Clear();
	mMousePressActions.Clear();
	mKeyboard.Clear();
}

void Plu::InputHandler::TickHandler()
{
	// Collected first: an action may change the key states (e.g. by possessing another puppet).
	DynamicArray<std::function<void()>> actions;
	for (const auto& key : mKeyboard) {
		if (key.second != ButtonState::Held) continue;
		if (const std::function<void()>* action = mHoldActions.Find(key.first)) actions.PushBack(*action);
	}
	for (const std::function<void()>& action : actions) {
		RunAction(action, "key hold");
	}
}

void Plu::InputHandler::UpdateKeyState(Key key, ButtonState state)
{
	mKeyboard[key] = state;
	if (state == ButtonState::Pressed) {
		if (const std::function<void()>* action = mPressedActions.Find(key)) RunAction(*action, "key press");
	} else if (state == ButtonState::JustReleased) {
		if (const std::function<void()>* action = mReleasedActions.Find(key)) RunAction(*action, "key release");
	}
}

void Plu::InputHandler::UpdateMouseState(MouseState *mouseState)
{
	mMouseState = *mouseState;
}

void Plu::InputHandler::UpdateMouseKeyState(MouseButton button, ButtonState state)
{
	if (state == ButtonState::Pressed) {
		if (const std::function<void()>* action = mMousePressActions.Find(button)) RunAction(*action, "mouse press");
	} else if (state == ButtonState::JustReleased) {
		if (const std::function<void()>* action = mMouseReleaseActions.Find(button)) RunAction(*action, "mouse release");
	}
}

void Plu::InputHandler::SyncState(const KeyboardState& keyboard, const MouseState& mouse)
{
	mKeyboard.Clear();
	for (int k = 0; k < static_cast<int>(Key::Count); ++k) {
		if (keyboard.keys[k] != ButtonState::Released) mKeyboard[static_cast<Key>(k)] = keyboard.keys[k];
	}
	mMouseState = mouse;
}

void Plu::InputHandler::ResetState()
{
	mKeyboard.Clear();
	mMouseState = {};
}

void Plu::InputHandler::AddActionOnPress(Key key, std::function<void()> callback)
{
	mPressedActions[key] = callback;
}

void Plu::InputHandler::AddActionOnRelease(Key key, std::function<void()> callback)
{
	mReleasedActions[key] = callback;
}

void Plu::InputHandler::AddActionOnHold(Key key, std::function<void()> callback)
{
	mHoldActions[key] = callback;
}

void Plu::InputHandler::AddActionOnMouseRelease(MouseButton button, std::function<void()> callback)
{
	mMouseReleaseActions[button] = callback;
}

void Plu::InputHandler::AddActionOnMousePress(MouseButton button, std::function<void()> callback)
{
	mMousePressActions[button] = callback;
}

float Plu::InputHandler::GetMouseDeltaX() const
{
	return mMouseState.deltaX;
}

float Plu::InputHandler::GetMouseDeltaY() const
{
	return mMouseState.deltaY;
}

float Plu::InputHandler::GetMouseScrollWheelDelta() const
{
	return mMouseState.scrollY;
}

float Plu::InputHandler::GetMouseScrollHorizontalWheelDelta() const
{
	return mMouseState.scrollX;
}
