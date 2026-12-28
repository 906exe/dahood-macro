#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include "macro_core.h"
#include "macro_engine.h"

namespace dh {

// Envoie un appui/relâchement clavier via SendInput (scan code + VK).
// Retourne false sans rien envoyer si key n'est pas une touche clavier.
bool sendKeyboardKey(KeyId key, bool down);

// Convertit un message souris (WM_*BUTTON*) en KeyId souris ; 0 si non géré.
// Pour WM_XBUTTONDOWN/UP, wParam doit contenir le bouton dans HIWORD (MAKEWPARAM(0, XBUTTONn)).
KeyId mouseKeyFromHookMessage(UINT msg, WPARAM wParam, bool& pressed);

class SendInputSink final : public IInputSink {
public:
    void keyDown(KeyId key) override;
    void keyUp(KeyId key) override;
};

} // namespace dh
