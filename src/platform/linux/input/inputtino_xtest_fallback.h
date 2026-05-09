/**
 * @file src/platform/linux/input/inputtino_xtest_fallback.h
 * @brief XTest-based input fallback used when inputtino virtual devices cannot
 *        be created (e.g. containers without /dev/uinput access).
 *
 * Restores parity with the legacy input.cpp behavior described in #3569 /
 * PR #2606. Only mouse and keyboard are supported; gamepad/pen/touch have no
 * XTest equivalent and remain unavailable in fallback mode.
 */
#pragma once

#include <cstdint>

namespace platf::xtest_fallback {

  // Lazily opens an X display and probes for the XTest extension. Safe to call
  // repeatedly. Returns true when subsequent calls can deliver input via XTest.
  bool ensure_initialized();

  bool mouse_available();
  bool keyboard_available();

  void mouse_move(int dx, int dy);
  void mouse_move_abs(float x, float y, int width, int height);
  void mouse_button(int button, bool release);
  void mouse_scroll(int high_res_distance);
  void mouse_hscroll(int high_res_distance);

  // modcode is the Moonlight/Windows VK code Sunshine receives from the client.
  void keyboard_key(uint16_t modcode, bool release);

}  // namespace platf::xtest_fallback
