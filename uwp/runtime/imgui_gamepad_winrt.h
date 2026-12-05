#pragma once
#include <windows.h>
#include <xinput.h>
#include <imgui.h>
#include <algorithm>

namespace rex::ui {
// Update before NewFrame, including releases after focus loss or disconnection.
inline void UpdateUwpDialogGamepad(ImGuiIO& io, bool focused) {
  WORD buttons = 0;
  float left = 0, right = 0, up = 0, down = 0;
  bool connected = false;
  auto axis = [](int value) {
    return std::clamp(float(value - XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE) /
        float(32767 - XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE), 0.0f, 1.0f);
  };
  if (focused) {
    for (DWORD index = 0; index < XUSER_MAX_COUNT; ++index) {
      XINPUT_STATE state{};
      if (XInputGetState(index, &state) != ERROR_SUCCESS) continue;
      connected = true;
      const auto& pad = state.Gamepad;
      buttons |= pad.wButtons;
      left = std::max(left, axis(-int(pad.sThumbLX)));
      right = std::max(right, axis(int(pad.sThumbLX)));
      up = std::max(up, axis(int(pad.sThumbLY)));
      down = std::max(down, axis(-int(pad.sThumbLY)));
    }
  }
  io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
  if (connected) io.BackendFlags |= ImGuiBackendFlags_HasGamepad;
  else io.BackendFlags &= ~ImGuiBackendFlags_HasGamepad;
  struct Binding { ImGuiKey key; WORD mask; };
  constexpr Binding bindings[] = {
    {ImGuiKey_GamepadStart, XINPUT_GAMEPAD_START},
    {ImGuiKey_GamepadBack, XINPUT_GAMEPAD_BACK},
    {ImGuiKey_GamepadFaceDown, XINPUT_GAMEPAD_A},
    {ImGuiKey_GamepadFaceRight, XINPUT_GAMEPAD_B},
    {ImGuiKey_GamepadFaceLeft, XINPUT_GAMEPAD_X},
    {ImGuiKey_GamepadFaceUp, XINPUT_GAMEPAD_Y},
    {ImGuiKey_GamepadDpadLeft, XINPUT_GAMEPAD_DPAD_LEFT},
    {ImGuiKey_GamepadDpadRight, XINPUT_GAMEPAD_DPAD_RIGHT},
    {ImGuiKey_GamepadDpadUp, XINPUT_GAMEPAD_DPAD_UP},
    {ImGuiKey_GamepadDpadDown, XINPUT_GAMEPAD_DPAD_DOWN},
    {ImGuiKey_GamepadL1, XINPUT_GAMEPAD_LEFT_SHOULDER},
    {ImGuiKey_GamepadR1, XINPUT_GAMEPAD_RIGHT_SHOULDER},
  };
  for (const auto& binding : bindings)
    io.AddKeyEvent(binding.key, (buttons & binding.mask) != 0);
  io.AddKeyAnalogEvent(ImGuiKey_GamepadLStickLeft, left > 0.1f, left);
  io.AddKeyAnalogEvent(ImGuiKey_GamepadLStickRight, right > 0.1f, right);
  io.AddKeyAnalogEvent(ImGuiKey_GamepadLStickUp, up > 0.1f, up);
  io.AddKeyAnalogEvent(ImGuiKey_GamepadLStickDown, down > 0.1f, down);
}
}  // namespace rex::ui
