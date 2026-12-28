#include "win_input.h"

namespace dh {
namespace {

bool isExtendedKey(KeyId key) {
    switch (key) {
    case VK_INSERT:
    case VK_DELETE:
    case VK_HOME:
    case VK_END:
    case VK_PRIOR:
    case VK_NEXT:
    case VK_LEFT:
    case VK_UP:
    case VK_RIGHT:
    case VK_DOWN:
    case VK_NUMLOCK:
    case VK_DIVIDE:
    case VK_RCONTROL:
    case VK_RMENU:
    case VK_LWIN:
    case VK_RWIN:
    case VK_APPS:
    case VK_SNAPSHOT:
        return true;
    default:
        return false;
    }
}

} // namespace

bool sendKeyboardKey(KeyId key, bool down) {
    if (!isKeyboardKey(key)) {
        return false;
    }

    INPUT input{};
    input.type = INPUT_KEYBOARD;

    const UINT scan = MapVirtualKeyW(static_cast<UINT>(key), MAPVK_VK_TO_VSC);
    if (scan == 0) {
        // Touche sans scan code traduisible : repli sur le code virtuel.
        input.ki.wVk = static_cast<WORD>(key);
        input.ki.dwFlags = down ? 0u : KEYEVENTF_KEYUP;
    } else {
        input.ki.wVk = 0;
        input.ki.wScan = static_cast<WORD>(scan);
        input.ki.dwFlags = KEYEVENTF_SCANCODE |
                           (down ? 0u : KEYEVENTF_KEYUP) |
                           (isExtendedKey(key) ? KEYEVENTF_EXTENDEDKEY : 0u);
    }

    return SendInput(1, &input, sizeof(input)) == 1;
}

KeyId mouseKeyFromHookMessage(UINT msg, WPARAM wParam, bool& pressed) {
    pressed = false;
    switch (msg) {
    case WM_LBUTTONDOWN:
        pressed = true;
        return kMouseLeft;
    case WM_LBUTTONUP:
        return kMouseLeft;
    case WM_RBUTTONDOWN:
        pressed = true;
        return kMouseRight;
    case WM_RBUTTONUP:
        return kMouseRight;
    case WM_MBUTTONDOWN:
        pressed = true;
        return kMouseMiddle;
    case WM_MBUTTONUP:
        return kMouseMiddle;
    case WM_XBUTTONDOWN:
    case WM_XBUTTONUP: {
        const WORD button = HIWORD(wParam);
        KeyId key = 0;
        if (button == XBUTTON1) {
            key = kMouseX1;
        } else if (button == XBUTTON2) {
            key = kMouseX2;
        }
        if (key != 0) {
            pressed = (msg == WM_XBUTTONDOWN);
        }
        return key;
    }
    default:
        return 0;
    }
}

void SendInputSink::keyDown(KeyId key) {
    sendKeyboardKey(key, true);
}

void SendInputSink::keyUp(KeyId key) {
    sendKeyboardKey(key, false);
}

} // namespace dh
