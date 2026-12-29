#include "macro_core.h"

#include <cstdio>

namespace dh {

bool isKeyboardKey(KeyId key) {
    return key >= 0x08 && key <= 0xFE;
}

bool isMouseKey(KeyId key) {
    return key >= kMouseX1 && key <= kMouseMiddle;
}

bool isValidTriggerKey(KeyId key) {
    return (isKeyboardKey(key) || isMouseKey(key)) && key != kPanicKey;
}

bool isValidOutputKey(KeyId key) {
    return isKeyboardKey(key);
}

bool isOwnUiMouseEvent(bool pressed, bool capturing, bool injected, bool pointOverOwnWindow) {
    if (!pressed) {
        // Un relâchement n'est jamais ignoré : si le curseur termine sur notre
        // fenêtre pendant qu'un bouton souris déclencheur est maintenu, le
        // moteur doit recevoir le relâchement pour émettre X↑ puis S↑.
        return false;
    }
    if (injected) {
        // Build de test : une entrée injectée reste traitée même si le curseur
        // se trouve au-dessus de l'application.
        return false;
    }
    if (capturing) {
        // En capture, le clic sert à choisir la nouvelle touche.
        return false;
    }
    return pointOverOwnWindow;
}

std::wstring keyDisplayName(KeyId key) {
    if ((key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9')) {
        return std::wstring(1, static_cast<wchar_t>(key));
    }
    if (key >= 0x60 && key <= 0x69) {
        return L"Num " + std::to_wstring(key - 0x60);
    }
    if (key >= 0x70 && key <= 0x87) {
        return L"F" + std::to_wstring(key - 0x70 + 1);
    }

    switch (key) {
    case kMouseX1: return L"Souris X1";
    case kMouseX2: return L"Souris X2";
    case kMouseLeft: return L"Clic gauche";
    case kMouseRight: return L"Clic droit";
    case kMouseMiddle: return L"Clic milieu";
    case 0x08: return L"Retour arrière";
    case 0x09: return L"Tab";
    case 0x0D: return L"Entrée";
    case 0x10: return L"Maj";
    case 0x11: return L"Ctrl";
    case 0x12: return L"Alt";
    case 0x13: return L"Pause";
    case 0x14: return L"Verr Maj";
    case kCancelKey: return L"Échap";
    case 0x20: return L"Espace";
    case 0x21: return L"Page ↑";
    case 0x22: return L"Page ↓";
    case kPanicKey: return L"Fin";
    case 0x24: return L"Début";
    case 0x25: return L"←";
    case 0x26: return L"↑";
    case 0x27: return L"→";
    case 0x28: return L"↓";
    case 0x2C: return L"Impr écran";
    case 0x2D: return L"Inser";
    case 0x2E: return L"Suppr";
    case 0x5B:
    case 0x5C: return L"Windows";
    case 0x5D: return L"Menu";
    case 0x6A: return L"Num *";
    case 0x6B: return L"Num +";
    case 0x6D: return L"Num -";
    case 0x6E: return L"Num .";
    case 0x6F: return L"Num /";
    case 0x90: return L"Verr Num";
    case 0x91: return L"Verr Défil";
    case 0xBA: return L";";
    case 0xBB: return L"=";
    case 0xBC: return L",";
    case 0xBD: return L"-";
    case kFixedPeriodKey: return L".";
    case 0xBF: return L"/";
    case 0xC0: return L"²";
    case 0xDB: return L"[";
    case 0xDC: return L"\\";
    case 0xDD: return L"]";
    case 0xDE: return L"^";
    case 0xDF: return L"!";
    default: break;
    }

    wchar_t buf[16];
    std::swprintf(buf, 16, L"VK 0x%02X", static_cast<unsigned>(key));
    return std::wstring(buf);
}

std::string serializeConfig(const Config& cfg) {
    return "trigger_once=" + std::to_string(cfg.triggerOnce) + "\n" +
           "once_key1=" + std::to_string(cfg.onceKey1) + "\n" +
           "once_key2=" + std::to_string(cfg.onceKey2) + "\n" +
           "trigger_hold=" + std::to_string(cfg.triggerHold) + "\n";
}

namespace {

bool isTrimSpace(char c) {
    return c == ' ' || c == '\t' || c == '\r';
}

std::string trim(const std::string& s) {
    size_t begin = 0;
    size_t end = s.size();
    while (begin < end && isTrimSpace(s[begin])) {
        ++begin;
    }
    while (end > begin && isTrimSpace(s[end - 1])) {
        --end;
    }
    return s.substr(begin, end - begin);
}

// Retourne true et la valeur si le texte est un entier décimal non signé <= 65535.
bool parseUnsigned(const std::string& s, unsigned& out) {
    if (s.empty()) {
        return false;
    }
    unsigned value = 0;
    for (char c : s) {
        if (c < '0' || c > '9') {
            return false;
        }
        value = value * 10u + static_cast<unsigned>(c - '0');
        if (value > 65535u) {
            return false;
        }
    }
    out = value;
    return true;
}

} // namespace

Config configFromText(const std::string& text) {
    Config cfg;
    size_t pos = 0;
    while (pos <= text.size()) {
        size_t nl = text.find('\n', pos);
        const std::string rawLine =
            nl == std::string::npos ? text.substr(pos) : text.substr(pos, nl - pos);
        pos = nl == std::string::npos ? text.size() + 1 : nl + 1;

        const std::string line = trim(rawLine);
        if (line.empty()) {
            continue;
        }
        const size_t eq = line.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        const std::string key = trim(line.substr(0, eq));
        const std::string valueText = trim(line.substr(eq + 1));

        unsigned value = 0;
        if (!parseUnsigned(valueText, value)) {
            continue;
        }
        const KeyId keyId = static_cast<KeyId>(value);

        if (key == "trigger_once") {
            if (isValidTriggerKey(keyId)) {
                cfg.triggerOnce = keyId;
            }
        } else if (key == "once_key1") {
            if (isValidOutputKey(keyId)) {
                cfg.onceKey1 = keyId;
            }
        } else if (key == "once_key2") {
            if (isValidOutputKey(keyId)) {
                cfg.onceKey2 = keyId;
            }
        } else if (key == "trigger_hold") {
            if (isValidTriggerKey(keyId)) {
                cfg.triggerHold = keyId;
            }
        }
    }
    return cfg;
}

CaptureResult applyCapturedKey(Config& cfg, CaptureTarget target, KeyId key) {
    switch (target) {
    case CaptureTarget::OnceKey1:
    case CaptureTarget::OnceKey2:
        if (!isKeyboardKey(key)) {
            return CaptureResult::IgnoredNotKeyboard;
        }
        if (target == CaptureTarget::OnceKey1) {
            cfg.onceKey1 = key;
        } else {
            cfg.onceKey2 = key;
        }
        return CaptureResult::Applied;

    case CaptureTarget::TriggerOnce:
    case CaptureTarget::TriggerHold:
        if (key == kPanicKey) {
            return CaptureResult::IgnoredReservedPanic;
        }
        if (!isValidTriggerKey(key)) {
            return CaptureResult::IgnoredNotKeyboard;
        }
        if (target == CaptureTarget::TriggerOnce) {
            if (key == cfg.triggerHold) {
                return CaptureResult::IgnoredDuplicateTrigger;
            }
            cfg.triggerOnce = key;
        } else {
            if (key == cfg.triggerOnce) {
                return CaptureResult::IgnoredDuplicateTrigger;
            }
            cfg.triggerHold = key;
        }
        return CaptureResult::Applied;
    }
    return CaptureResult::IgnoredNotKeyboard;
}

std::vector<OnceStep> buildOnceSteps(const Config& cfg) {
    return {
        {OnceStepKind::Key, kFixedPeriodKey, 0},
        {OnceStepKind::Wait, 0, kOnceWaitBeforeKey1Ms},
        {OnceStepKind::Key, cfg.onceKey1, 0},
        {OnceStepKind::Wait, 0, kOnceWaitBeforeKey2Ms},
        {OnceStepKind::Key, cfg.onceKey2, 0},
    };
}

HoldActions buildHoldActions() {
    HoldActions actions;
    actions.press[0] = kHoldKey1;
    actions.press[1] = kHoldKey2;
    actions.release[0] = kHoldKey2;
    actions.release[1] = kHoldKey1;
    return actions;
}

} // namespace dh
