#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace dh {

// Code clavier = code virtuel Windows (0x08..0xFE).
// Boutons souris synthétiques = 0x0100..0x0104.
using KeyId = uint16_t;

constexpr KeyId kMouseX1 = 0x0100;
constexpr KeyId kMouseX2 = 0x0101;
constexpr KeyId kMouseLeft = 0x0102;
constexpr KeyId kMouseRight = 0x0103;
constexpr KeyId kMouseMiddle = 0x0104;

// Constantes de comportement (non modifiables dans l'interface).
constexpr KeyId kFixedPeriodKey = 0xBE; // touche « . » (OEMPeriod)
constexpr int kOnceWaitBeforeKey1Ms = 200; // attente entre « . » et la 1re touche
constexpr int kOnceWaitBeforeKey2Ms = 300; // attente entre la 1re et la 2e touche
constexpr KeyId kHoldKey1 = 'S';
constexpr KeyId kHoldKey2 = 'X';
constexpr KeyId kPanicKey = 0x23;  // Fin
constexpr KeyId kCancelKey = 0x1B; // Échap

struct Config {
    KeyId triggerOnce = 'C';
    KeyId onceKey1 = '6';
    KeyId onceKey2 = '3';
    KeyId triggerHold = kMouseX1;
};

inline bool operator==(const Config& a, const Config& b) {
    return a.triggerOnce == b.triggerOnce && a.onceKey1 == b.onceKey1 &&
           a.onceKey2 == b.onceKey2 && a.triggerHold == b.triggerHold;
}

inline bool operator!=(const Config& a, const Config& b) {
    return !(a == b);
}

bool isKeyboardKey(KeyId key);
bool isMouseKey(KeyId key);
bool isValidTriggerKey(KeyId key);
bool isValidOutputKey(KeyId key);

// Décision du hook souris : true si l'événement est un clic sur notre propre
// interface à ignorer. Seuls les appuis réels hors capture peuvent l'être.
bool isOwnUiMouseEvent(bool pressed, bool capturing, bool injected, bool pointOverOwnWindow);

std::wstring keyDisplayName(KeyId key);

std::string serializeConfig(const Config& cfg);
Config configFromText(const std::string& text);

enum class CaptureTarget { TriggerOnce, OnceKey1, OnceKey2, TriggerHold };
enum class CaptureResult {
    Applied,
    IgnoredNotKeyboard,
    IgnoredReservedPanic,
    IgnoredDuplicateTrigger,
};

// Applique une touche capturée à la cible. En cas de refus, cfg est inchangé.
CaptureResult applyCapturedKey(Config& cfg, CaptureTarget target, KeyId key);

enum class OnceStepKind { Key, Wait };

struct OnceStep {
    OnceStepKind kind;
    KeyId key;
    int waitMs;
};

inline bool operator==(const OnceStep& a, const OnceStep& b) {
    return a.kind == b.kind && a.key == b.key && a.waitMs == b.waitMs;
}

inline bool operator!=(const OnceStep& a, const OnceStep& b) {
    return !(a == b);
}

// Séquence de la macro 1 : . → 200 ms → onceKey1 → 300 ms → onceKey2.
std::vector<OnceStep> buildOnceSteps(const Config& cfg);

struct HoldActions {
    KeyId press[2];
    KeyId release[2];
};

// S↓ puis X↓ à l'appui ; X↑ puis S↑ au relâchement.
HoldActions buildHoldActions();

} // namespace dh
