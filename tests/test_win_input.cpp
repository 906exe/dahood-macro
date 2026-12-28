#include "test_framework.h"
#include "../src/win_input.h"

TEST(mouse_hook_messages_map_to_bindable_mouse_keys) {
    bool pressed = false;
    CHECK(dh::mouseKeyFromHookMessage(WM_LBUTTONDOWN, 0, pressed) == dh::kMouseLeft);
    CHECK(pressed);
    CHECK(dh::mouseKeyFromHookMessage(WM_LBUTTONUP, 0, pressed) == dh::kMouseLeft);
    CHECK(!pressed);
    CHECK(dh::mouseKeyFromHookMessage(WM_RBUTTONDOWN, 0, pressed) == dh::kMouseRight);
    CHECK(pressed);
    CHECK(dh::mouseKeyFromHookMessage(WM_RBUTTONUP, 0, pressed) == dh::kMouseRight);
    CHECK(!pressed);
    CHECK(dh::mouseKeyFromHookMessage(WM_MBUTTONDOWN, 0, pressed) == dh::kMouseMiddle);
    CHECK(pressed);
    CHECK(dh::mouseKeyFromHookMessage(WM_MBUTTONUP, 0, pressed) == dh::kMouseMiddle);
    CHECK(!pressed);
    CHECK(dh::mouseKeyFromHookMessage(WM_XBUTTONDOWN, MAKEWPARAM(0, XBUTTON1), pressed) == dh::kMouseX1);
    CHECK(pressed);
    CHECK(dh::mouseKeyFromHookMessage(WM_XBUTTONUP, MAKEWPARAM(0, XBUTTON1), pressed) == dh::kMouseX1);
    CHECK(!pressed);
    CHECK(dh::mouseKeyFromHookMessage(WM_XBUTTONDOWN, MAKEWPARAM(0, XBUTTON2), pressed) == dh::kMouseX2);
    CHECK(pressed);
    CHECK(dh::mouseKeyFromHookMessage(WM_XBUTTONUP, MAKEWPARAM(0, XBUTTON2), pressed) == dh::kMouseX2);
    CHECK(!pressed);
}

TEST(unknown_mouse_messages_are_ignored) {
    bool pressed = true;
    CHECK_EQ(dh::mouseKeyFromHookMessage(WM_MOUSEMOVE, 0, pressed), (dh::KeyId)0);
    CHECK_EQ(dh::mouseKeyFromHookMessage(WM_XBUTTONDOWN, MAKEWPARAM(0, 9), pressed), (dh::KeyId)0);
    CHECK_EQ(dh::mouseKeyFromHookMessage(WM_MOUSEWHEEL, 0, pressed), (dh::KeyId)0);
}

TEST(send_keyboard_key_rejects_non_keyboard_ids_without_sending) {
    CHECK(!dh::sendKeyboardKey(dh::kMouseX1, true));
    CHECK(!dh::sendKeyboardKey(0, true));
}
