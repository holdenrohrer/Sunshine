/**
 * @file src/platform/linux/input/inputtino_xtest_fallback.cpp
 * @brief XTest-based mouse/keyboard fallback for environments where inputtino
 *        cannot create virtual devices (e.g. containers without /dev/uinput).
 *
 * Activated only when inputtino device creation fails. Builds only when
 * SUNSHINE_BUILD_X11 is defined and the X11 server advertises XTest at
 * runtime. All public functions are no-ops otherwise.
 */

#include "inputtino_xtest_fallback.h"

#include <atomic>
#include <mutex>

#include "src/logging.h"

#ifdef SUNSHINE_BUILD_X11
  #include <X11/Xlib.h>
  #include <X11/extensions/XTest.h>
  #include <X11/keysym.h>
#endif

namespace platf::xtest_fallback {

#ifdef SUNSHINE_BUILD_X11

  namespace {
    std::mutex g_mutex;
    Display *g_display = nullptr;
    bool g_xtest_ok = false;
    std::atomic<bool> g_init_attempted {false};

    // Moonlight/Windows VK code → X11 KeySym. Covers the codes appearing in
    // inputtino_keyboard.cpp's key_mappings table. Anything not in this map
    // is dropped with a debug log — matches the legacy XTest fallback's reach.
    const std::pair<uint16_t, KeySym> k_vk_to_keysym[] = {
      {0x08, XK_BackSpace},
      {0x09, XK_Tab},
      {0x0D, XK_Return},
      {0x10, XK_Shift_L},
      {0x11, XK_Control_L},
      {0x14, XK_Caps_Lock},
      {0x1B, XK_Escape},
      {0x20, XK_space},
      {0x21, XK_Page_Up},
      {0x22, XK_Page_Down},
      {0x23, XK_End},
      {0x24, XK_Home},
      {0x25, XK_Left},
      {0x26, XK_Up},
      {0x27, XK_Right},
      {0x28, XK_Down},
      {0x2C, XK_Print},
      {0x2D, XK_Insert},
      {0x2E, XK_Delete},
      {0x30, XK_0}, {0x31, XK_1}, {0x32, XK_2}, {0x33, XK_3}, {0x34, XK_4},
      {0x35, XK_5}, {0x36, XK_6}, {0x37, XK_7}, {0x38, XK_8}, {0x39, XK_9},
      {0x41, XK_a}, {0x42, XK_b}, {0x43, XK_c}, {0x44, XK_d}, {0x45, XK_e},
      {0x46, XK_f}, {0x47, XK_g}, {0x48, XK_h}, {0x49, XK_i}, {0x4A, XK_j},
      {0x4B, XK_k}, {0x4C, XK_l}, {0x4D, XK_m}, {0x4E, XK_n}, {0x4F, XK_o},
      {0x50, XK_p}, {0x51, XK_q}, {0x52, XK_r}, {0x53, XK_s}, {0x54, XK_t},
      {0x55, XK_u}, {0x56, XK_v}, {0x57, XK_w}, {0x58, XK_x}, {0x59, XK_y},
      {0x5A, XK_z},
      {0x5B, XK_Super_L},
      {0x5C, XK_Super_R},
      {0x60, XK_KP_0}, {0x61, XK_KP_1}, {0x62, XK_KP_2}, {0x63, XK_KP_3},
      {0x64, XK_KP_4}, {0x65, XK_KP_5}, {0x66, XK_KP_6}, {0x67, XK_KP_7},
      {0x68, XK_KP_8}, {0x69, XK_KP_9},
      {0x6A, XK_KP_Multiply},
      {0x6B, XK_KP_Add},
      {0x6D, XK_KP_Subtract},
      {0x6E, XK_KP_Decimal},
      {0x6F, XK_KP_Divide},
      {0x70, XK_F1},  {0x71, XK_F2},  {0x72, XK_F3},  {0x73, XK_F4},
      {0x74, XK_F5},  {0x75, XK_F6},  {0x76, XK_F7},  {0x77, XK_F8},
      {0x78, XK_F9},  {0x79, XK_F10}, {0x7A, XK_F11}, {0x7B, XK_F12},
      {0x7C, XK_F13}, {0x7D, XK_F14}, {0x7E, XK_F15}, {0x7F, XK_F16},
      {0x80, XK_F17}, {0x81, XK_F18}, {0x82, XK_F19}, {0x83, XK_F20},
      {0x84, XK_F21}, {0x85, XK_F22}, {0x86, XK_F23}, {0x87, XK_F24},
      {0x90, XK_Num_Lock},
      {0x91, XK_Scroll_Lock},
      {0xA0, XK_Shift_L},
      {0xA1, XK_Shift_R},
      {0xA2, XK_Control_L},
      {0xA3, XK_Control_R},
      {0xA4, XK_Alt_L},
      {0xA5, XK_Alt_R},
      {0xBA, XK_semicolon},
      {0xBB, XK_equal},
      {0xBC, XK_comma},
      {0xBD, XK_minus},
      {0xBE, XK_period},
      {0xBF, XK_slash},
      {0xC0, XK_grave},
      {0xDB, XK_bracketleft},
      {0xDC, XK_backslash},
      {0xDD, XK_bracketright},
      {0xDE, XK_apostrophe},
      // No portable KeySym for ISO Level3 102nd; closest practical mapping.
      {0xE2, XK_backslash},
    };

    KeySym vk_to_keysym(uint16_t vk) {
      for (const auto &[code, sym] : k_vk_to_keysym) {
        if (code == vk) {
          return sym;
        }
      }
      return NoSymbol;
    }

    // X11 button numbering: 1=L, 2=M, 3=R, 4/5=vscroll, 6/7=hscroll, 8/9=back/fwd
    unsigned int sunshine_button_to_x11(int button) {
      switch (button) {
        case 0x01: return 1;  // BUTTON_LEFT
        case 0x02: return 2;  // BUTTON_MIDDLE
        case 0x03: return 3;  // BUTTON_RIGHT
        case 0x04: return 8;  // BUTTON_X1
        case 0x05: return 9;  // BUTTON_X2
        default:   return 0;
      }
    }
  }  // namespace

  bool ensure_initialized() {
    if (g_init_attempted.load(std::memory_order_acquire)) {
      return g_xtest_ok;
    }
    std::lock_guard lock(g_mutex);
    if (g_init_attempted.load(std::memory_order_relaxed)) {
      return g_xtest_ok;
    }

    g_display = XOpenDisplay(nullptr);
    if (!g_display) {
      BOOST_LOG(warning) << "XTest fallback: cannot open X display (DISPLAY env unset?)";
      g_init_attempted.store(true, std::memory_order_release);
      return false;
    }

    int event_base, error_base, major, minor;
    if (!XTestQueryExtension(g_display, &event_base, &error_base, &major, &minor)) {
      BOOST_LOG(warning) << "XTest fallback: XTest extension not available on this X server";
      XCloseDisplay(g_display);
      g_display = nullptr;
      g_init_attempted.store(true, std::memory_order_release);
      return false;
    }

    BOOST_LOG(info) << "XTest fallback: enabled (X server XTest "
                    << major << "." << minor << ")";
    g_xtest_ok = true;
    g_init_attempted.store(true, std::memory_order_release);
    return true;
  }

  bool mouse_available() {
    return g_xtest_ok;
  }

  bool keyboard_available() {
    return g_xtest_ok;
  }

  void mouse_move(int dx, int dy) {
    if (!g_xtest_ok) return;
    std::lock_guard lock(g_mutex);
    XTestFakeRelativeMotionEvent(g_display, dx, dy, CurrentTime);
    XFlush(g_display);
  }

  void mouse_move_abs(float x, float y, int width, int height) {
    if (!g_xtest_ok) return;
    std::lock_guard lock(g_mutex);
    Screen *screen = DefaultScreenOfDisplay(g_display);
    int sw = WidthOfScreen(screen);
    int sh = HeightOfScreen(screen);
    int sx = (width > 0)  ? static_cast<int>(x * sw / width)  : static_cast<int>(x);
    int sy = (height > 0) ? static_cast<int>(y * sh / height) : static_cast<int>(y);
    XTestFakeMotionEvent(g_display, DefaultScreen(g_display), sx, sy, CurrentTime);
    XFlush(g_display);
  }

  void mouse_button(int button, bool release) {
    if (!g_xtest_ok) return;
    unsigned int xbtn = sunshine_button_to_x11(button);
    if (xbtn == 0) {
      BOOST_LOG(warning) << "XTest fallback: unsupported mouse button " << button;
      return;
    }
    std::lock_guard lock(g_mutex);
    XTestFakeButtonEvent(g_display, xbtn, release ? False : True, CurrentTime);
    XFlush(g_display);
  }

  // Sunshine passes "high res" scroll units (120 per notch). Translate to
  // discrete X11 button-4/5 (or 6/7) clicks, capped to avoid runaway loops on
  // pathological input.
  static void emit_scroll_clicks(unsigned int up_btn, unsigned int down_btn, int high_res_distance) {
    if (!g_xtest_ok || high_res_distance == 0) return;
    int clicks = high_res_distance / 120;
    if (clicks == 0) {
      clicks = (high_res_distance > 0) ? 1 : -1;
    }
    unsigned int btn = (clicks > 0) ? up_btn : down_btn;
    int n = std::min(std::abs(clicks), 32);
    std::lock_guard lock(g_mutex);
    for (int i = 0; i < n; ++i) {
      XTestFakeButtonEvent(g_display, btn, True, CurrentTime);
      XTestFakeButtonEvent(g_display, btn, False, CurrentTime);
    }
    XFlush(g_display);
  }

  void mouse_scroll(int high_res_distance) {
    emit_scroll_clicks(4, 5, high_res_distance);
  }

  void mouse_hscroll(int high_res_distance) {
    emit_scroll_clicks(7, 6, high_res_distance);
  }

  void keyboard_key(uint16_t modcode, bool release) {
    if (!g_xtest_ok) return;
    KeySym sym = vk_to_keysym(modcode);
    if (sym == NoSymbol) {
      BOOST_LOG(debug) << "XTest fallback: no KeySym mapping for VK 0x"
                       << std::hex << modcode;
      return;
    }
    std::lock_guard lock(g_mutex);
    KeyCode kc = XKeysymToKeycode(g_display, sym);
    if (kc == 0) {
      BOOST_LOG(debug) << "XTest fallback: KeySym " << sym << " has no KeyCode on this server";
      return;
    }
    XTestFakeKeyEvent(g_display, kc, release ? False : True, CurrentTime);
    XFlush(g_display);
  }

#else  // !SUNSHINE_BUILD_X11

  bool ensure_initialized() { return false; }
  bool mouse_available()    { return false; }
  bool keyboard_available() { return false; }
  void mouse_move(int, int) {}
  void mouse_move_abs(float, float, int, int) {}
  void mouse_button(int, bool) {}
  void mouse_scroll(int) {}
  void mouse_hscroll(int) {}
  void keyboard_key(uint16_t, bool) {}

#endif

}  // namespace platf::xtest_fallback
