# DaHood Macro Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Un logiciel Windows natif « DaHood Macro » (un `.exe` portable, UI sombre en français) avec deux macros configurables pour Da Hood : une macro « once » (déclencheur `C` modifiable, tape `.`, attend 200 ms, tape `6` modifiable, attend 200 ms, tape `3` modifiable) et une macro « hold » (bouton `XButton1` modifiable, maintient `S` + `X` tant qu'il est tenu).

**Architecture:** Le cœur (modèle de touches, config, construction des séquences, machine à états `MacroEngine` avec horloge et puits d'entrée injectés) est du C++17 pur, testé unitairement. Une couche Win32 (`win_input` + `app_win32`) branche les hooks clavier/souris bas niveau sur le moteur, envoie les touches via `SendInput` et dessine l'interface en GDI. Un build de test (`-DDH_TEST_ALLOW_INJECTED`) et un logger clavier permettent un smoke test de bout en bout.

**Tech Stack:** C++17, Win32 (hooks bas niveau, `SendInput`, GDI, DWM), MinGW-w64 g++ 16.2 (x86_64-ucrt-posix-seh), `mingw32-make`, PowerShell pour le smoke test. Aucune dépendance externe.

**Spec:** `docs/superpowers/specs/2026-12-28-dahood-macro-design.md`

## Global Constraints

- Windows 10/11 x64 uniquement ; C++17 ; MinGW-w64 g++ 16.2 ; liaison statique (`-static -static-libgcc -static-libstdc++`) ; aucun runtime externe, aucun réseau.
- Défauts : `triggerOnce='C'` (67), `onceKey1='6'` (54), `onceKey2='3'` (51), `triggerHold=kMouseX1` (256).
- Fixes : `.` = `0xBE`, attente = `200` ms, hold = `S` puis `X` (`S↓ X↓`, puis `X↑ S↑`), panique = `Fin` `0x23`, annulation capture = `Échap` `0x1B`.
- Boutons souris synthétiques : `kMouseX1=0x100`, `kMouseX2=0x101`, `kMouseLeft=0x102`, `kMouseRight=0x103`, `kMouseMiddle=0x104`.
- Les touches de déclenchement ne sont jamais bloquées (`CallNextHookEx` toujours appelé) ; les événements injectés sont ignorés par les hooks (sauf build `-DDH_TEST_ALLOW_INJECTED`).
- UI en français, sombre, client 640 × 620 px logiques mis à l'échelle DPI ; une seule instance ; config dans `dahood_macro.ini` à côté de l'exe.
- Flags de compilation communs : `-std=c++17 -O2 -Wall -Wextra -finput-charset=UTF-8 -DUNICODE -D_UNICODE`. App en plus : `-municode -mwindows -static -static-libgcc -static-libstdc++ -luser32 -lgdi32`. Tests/logger : `-static -static-libgcc -static-libstdc++` (+ `-luser32` quand `win_input.cpp` ou les hooks sont liés).

## Review Focus

- **Auto-repeat / touche maintenue** : la macro once ne part qu'une fois par appui physique (même si la séquence est finie avant le relâchement) ; la macro hold ne double jamais `S↓ X↓`. Testé dans Task 4 (`once_ignores_auto_repeat_until_trigger_released`, `hold_presses_s_then_x_and_releases_x_then_s`).
- **Touches coincées** : `X↑ S↑` sont émis exactement une fois sur relâchement, pause, panique, changement de config, entrée en capture ou fermeture. Testé dans Task 4 (`release_all_stops_hold_and_cancels_once_without_sticking`, `set_config_while_holding_releases_old_keys_first`, `set_config_cancels_running_once`) et Task 6 (WM_DESTROY).
- **Séquence en cours** : un appui pendant la séquence est ignoré ; pause/panique l'annule ; un nouvel appui après la fin ou l'annulation repart proprement. Testé dans Task 4 (`once_ignores_new_press_while_sequence_running_and_retriggers_after`, `disabled_engine_ignores_inputs_and_resumes_cleanly`).
- **Capture de touche** : `Échap` annule ; souris acceptée seulement pour les déclencheurs, clavier seulement pour `6`/`3` ; `Fin` et doublon de déclencheur refusés sans modifier la config ; les événements injectés ne capturent jamais. Logique pure testée dans Task 1 (`apply_captured_key_*`), branchement UI+hooks en Task 6 et smoke test Task 7.
- **Config corrompue / absente** : fichier absent, ligne inconnue, valeur hors plage ou non numérique → défauts sans crash, et les valeurs valides persistent après sauvegarde. Testé dans Task 1 (`config_from_text_ignores_invalid_and_unknown_lines`) et Task 3 (`config_file_*`).

---

### Task 1: Projet, harnais de test et modèle de config (`macro_core`)

**Files:**
- Create: `.gitignore`, `src/macro_core.h`, `src/macro_core.cpp`, `tests/test_framework.h`, `tests/test_main.cpp`, `tests/test_core.cpp`

**Interfaces:**
- Consumes: rien.
- Produces (namespace `dh`, dans `src/macro_core.h`) :
  - `using KeyId = uint16_t;`
  - `constexpr KeyId kMouseX1=0x0100, kMouseX2=0x0101, kMouseLeft=0x0102, kMouseRight=0x0103, kMouseMiddle=0x0104;`
  - `constexpr KeyId kFixedPeriodKey=0xBE; constexpr int kOnceWaitMs=200; constexpr KeyId kHoldKey1='S', kHoldKey2='X', kPanicKey=0x23, kCancelKey=0x1B;`
  - `struct Config { KeyId triggerOnce='C'; KeyId onceKey1='6'; KeyId onceKey2='3'; KeyId triggerHold=kMouseX1; };` + `inline bool operator==(const Config&, const Config&)` et `!=`.
  - `bool isKeyboardKey(KeyId)` → `key >= 0x08 && key <= 0xFE` ; `bool isMouseKey(KeyId)` → `0x100..0x104` ; `bool isValidTriggerKey(KeyId)` → `(isKeyboardKey || isMouseKey) && key != kPanicKey` ; `bool isValidOutputKey(KeyId)` → `isKeyboardKey(key)`.
  - `std::wstring keyDisplayName(KeyId key);`
  - `std::string serializeConfig(const Config&);` et `Config configFromText(const std::string& text);`
  - `enum class CaptureTarget { TriggerOnce, OnceKey1, OnceKey2, TriggerHold };`
  - `enum class CaptureResult { Applied, IgnoredNotKeyboard, IgnoredReservedPanic, IgnoredDuplicateTrigger };`
  - `CaptureResult applyCapturedKey(Config& cfg, CaptureTarget target, KeyId key);`

- [ ] **Step 1: Initialiser le dépôt et ignorer les artefacts**

Dans `C:\Users\906br\Desktop\DaHood Macro` : `git init`. Créer `.gitignore` :

```gitignore
*.exe
*.o
*.ini
tests/*.log
tests/*.png
```

- [ ] **Step 2: Écrire le harnais de test et les tests de config (qui échouent)**

`tests/test_framework.h` : namespace `testfw` avec `Case{name, fn}`, `cases()`, `failures()`, `Reg`, `fail(file, line, msg)` ; macros `TEST(name)` (enregistre une fonction `static void name()`), `CHECK(expr)`, `CHECK_EQ(a, b)` qui imprime `got X vs Y` via `ostringstream`. `tests/test_main.cpp` : itère `cases()`, affiche `[ OK ]`/`[FAIL] nom`, résumé `N passed, M failed`, retourne `failed == 0 ? 0 : 1`.

`tests/test_core.cpp` (inclut `"test_framework.h"` et `"../src/macro_core.h"`) :

```cpp
TEST(config_defaults) {
    dh::Config cfg;
    CHECK_EQ(cfg.triggerOnce, (dh::KeyId)'C');
    CHECK_EQ(cfg.onceKey1, (dh::KeyId)'6');
    CHECK_EQ(cfg.onceKey2, (dh::KeyId)'3');
    CHECK_EQ(cfg.triggerHold, dh::kMouseX1);
    CHECK(cfg == dh::Config{});
    dh::Config other = cfg; other.onceKey1 = '7';
    CHECK(cfg != other);
}

TEST(key_validation) {
    CHECK(dh::isKeyboardKey('C'));
    CHECK(dh::isKeyboardKey(0x08));
    CHECK(dh::isKeyboardKey(0xFE));
    CHECK(!dh::isKeyboardKey(0x07));
    CHECK(!dh::isKeyboardKey(dh::kMouseX1));
    CHECK(dh::isMouseKey(dh::kMouseX1));
    CHECK(dh::isMouseKey(dh::kMouseMiddle));
    CHECK(!dh::isMouseKey('C'));
    CHECK(dh::isValidTriggerKey('C'));
    CHECK(dh::isValidTriggerKey(dh::kMouseX2));
    CHECK(!dh::isValidTriggerKey(dh::kPanicKey));
    CHECK(!dh::isValidTriggerKey(0));
    CHECK(dh::isValidOutputKey('6'));
    CHECK(!dh::isValidOutputKey(dh::kMouseX1));
}

TEST(key_display_names_in_french) {
    CHECK(dh::keyDisplayName('C') == L"C");
    CHECK(dh::keyDisplayName('6') == L"6");
    CHECK(dh::keyDisplayName(dh::kMouseX1) == L"Souris X1");
    CHECK(dh::keyDisplayName(dh::kMouseX2) == L"Souris X2");
    CHECK(dh::keyDisplayName(dh::kMouseLeft) == L"Clic gauche");
    CHECK(dh::keyDisplayName(dh::kMouseRight) == L"Clic droit");
    CHECK(dh::keyDisplayName(dh::kMouseMiddle) == L"Clic milieu");
    CHECK(dh::keyDisplayName(0xBE) == L".");
    CHECK(dh::keyDisplayName(0x20) == L"Espace");
    CHECK(dh::keyDisplayName(0x0D) == L"Entrée");
    CHECK(dh::keyDisplayName(dh::kPanicKey) == L"Fin");
    CHECK(dh::keyDisplayName(0x70) == L"F1");
    CHECK(dh::keyDisplayName(0x61) == L"Num 1");
    CHECK(dh::keyDisplayName(0xE8) == L"VK 0xE8");
}

TEST(config_serialize_and_parse_round_trip) {
    dh::Config cfg;
    cfg.triggerOnce = 'V'; cfg.onceKey1 = '7'; cfg.onceKey2 = '4'; cfg.triggerHold = dh::kMouseX2;
    const std::string text = dh::serializeConfig(cfg);
    CHECK(text == "trigger_once=86\nonce_key1=55\nonce_key2=52\ntrigger_hold=257\n");
    CHECK(dh::configFromText(text) == cfg);
}

TEST(config_from_text_partial_crlf_and_whitespace) {
    const std::string text = "trigger_once=86\r\nonce_key1=55\r\n  once_key2 = 52  \r\n";
    const dh::Config cfg = dh::configFromText(text);
    CHECK_EQ(cfg.triggerOnce, (dh::KeyId)'V');
    CHECK_EQ(cfg.onceKey1, (dh::KeyId)'7');
    CHECK_EQ(cfg.onceKey2, (dh::KeyId)'4');
    CHECK_EQ(cfg.triggerHold, dh::kMouseX1);
}

TEST(config_from_text_ignores_invalid_and_unknown_lines) {
    const std::string text =
        "trigger_once=35\n"    // Fin réservée
        "once_key1=256\n"      // souris interdite en sortie
        "once_key2=0\n"
        "trigger_hold=999\n"
        "inconnu=12\n"
        "once_key1=abc\n"
        "once_key2=-5\n"
        "trigger_once=9999\n";
    CHECK(dh::configFromText(text) == dh::Config{});
    CHECK(dh::configFromText("") == dh::Config{});
    CHECK_EQ(dh::configFromText("trigger_once=256\n").triggerOnce, dh::kMouseX1);
    const dh::Config mixed = dh::configFromText("trigger_once=86\nonce_key1=0\n");
    CHECK_EQ(mixed.triggerOnce, (dh::KeyId)'V');
    CHECK_EQ(mixed.onceKey1, (dh::KeyId)'6');
}

TEST(apply_captured_key_accepts_valid_changes) {
    dh::Config cfg;
    CHECK(dh::applyCapturedKey(cfg, dh::CaptureTarget::TriggerOnce, 'G') == dh::CaptureResult::Applied);
    CHECK_EQ(cfg.triggerOnce, (dh::KeyId)'G');
    CHECK(dh::applyCapturedKey(cfg, dh::CaptureTarget::OnceKey1, '7') == dh::CaptureResult::Applied);
    CHECK_EQ(cfg.onceKey1, (dh::KeyId)'7');
    CHECK(dh::applyCapturedKey(cfg, dh::CaptureTarget::OnceKey2, 0x08) == dh::CaptureResult::Applied);
    CHECK_EQ(cfg.onceKey2, (dh::KeyId)0x08);
    CHECK(dh::applyCapturedKey(cfg, dh::CaptureTarget::TriggerHold, dh::kMouseX2) == dh::CaptureResult::Applied);
    CHECK_EQ(cfg.triggerHold, dh::kMouseX2);
    CHECK(dh::applyCapturedKey(cfg, dh::CaptureTarget::TriggerHold, dh::kMouseLeft) == dh::CaptureResult::Applied);
    CHECK_EQ(cfg.triggerHold, dh::kMouseLeft);
}

TEST(apply_captured_key_rejects_invalid_changes) {
    dh::Config cfg;
    const dh::Config before = cfg;
    CHECK(dh::applyCapturedKey(cfg, dh::CaptureTarget::OnceKey1, dh::kMouseX1) == dh::CaptureResult::IgnoredNotKeyboard);
    CHECK(dh::applyCapturedKey(cfg, dh::CaptureTarget::OnceKey2, dh::kMouseX1) == dh::CaptureResult::IgnoredNotKeyboard);
    CHECK(dh::applyCapturedKey(cfg, dh::CaptureTarget::TriggerOnce, dh::kPanicKey) == dh::CaptureResult::IgnoredReservedPanic);
    CHECK(dh::applyCapturedKey(cfg, dh::CaptureTarget::TriggerHold, dh::kPanicKey) == dh::CaptureResult::IgnoredReservedPanic);
    CHECK(dh::applyCapturedKey(cfg, dh::CaptureTarget::TriggerOnce, dh::kMouseX1) == dh::CaptureResult::IgnoredDuplicateTrigger);
    CHECK(dh::applyCapturedKey(cfg, dh::CaptureTarget::TriggerHold, 'C') == dh::CaptureResult::IgnoredDuplicateTrigger);
    CHECK(dh::applyCapturedKey(cfg, dh::CaptureTarget::TriggerOnce, 0) == dh::CaptureResult::IgnoredNotKeyboard);
    CHECK(cfg == before);
}
```

- [ ] **Step 3: Lancer les tests pour vérifier l'échec**

Run: `g++ -std=c++17 -O2 -Wall -Wextra -finput-charset=UTF-8 -o tests\run_tests.exe tests\test_main.cpp tests\test_core.cpp src\macro_core.cpp`
Expected: échec de compilation (`macro_core.h` absent).

- [ ] **Step 4: Implémenter `src/macro_core.h` et `src/macro_core.cpp`**

Règles :
- `keyDisplayName` : lettres/digits → le caractère ; souris → `Souris X1`, `Souris X2`, `Clic gauche`, `Clic droit`, `Clic milieu` ; table FR pour `0x08 Retour arrière`, `0x09 Tab`, `0x0D Entrée`, `0x10 Maj`, `0x11 Ctrl`, `0x12 Alt`, `0x13 Pause`, `0x14 Verr Maj`, `0x1B Échap`, `0x20 Espace`, `0x21 Page ↑`, `0x22 Page ↓`, `0x23 Fin`, `0x24 Début`, `0x25 ←`, `0x26 ↑`, `0x27 →`, `0x28 ↓`, `0x2C Impr écran`, `0x2D Inser`, `0x2E Suppr`, `0x5B/0x5C Windows`, `0x5D Menu`, `0x6A Num *`, `0x6B Num +`, `0x6D Num -`, `0x6E Num .`, `0x6F Num /`, `0x90 Verr Num`, `0x91 Verr Défil`, `0xBA ;`, `0xBB =`, `0xBC ,`, `0xBD -`, `0xBE .`, `0xBF /`, `0xC0 ²`, `0xDB [`, `0xDC \`, `0xDD ]`, `0xDE ^`, `0xDF !` ; `0x60..0x69` → `Num 0`..`Num 9` ; `0x70..0x87` → `F1`..`F24` ; sinon `VK 0x%02X` (majuscules).
- `serializeConfig` : exactement `trigger_once=<d>\nonce_key1=<d>\nonce_key2=<d>\ntrigger_hold=<d>\n`.
- `configFromText` : partir de `Config{}` ; découper par `\n` ; trim espaces/tabs/`\r` autour de la ligne et de la clé/valeur ; ignorer ligne vide, sans `=`, clé inconnue ; valeur = uniquement chiffres décimaux (pas de signe), ≤ 65535 ; appliquer `once_key1/2` seulement si `isValidOutputKey`, `trigger_once/trigger_hold` seulement si `isValidTriggerKey` ; sinon laisser la valeur par défaut.
- `applyCapturedKey` : pour `OnceKey1/OnceKey2` : si `!isKeyboardKey(key)` → `IgnoredNotKeyboard`, sinon appliquer. Pour `TriggerOnce/TriggerHold` : si `key == kPanicKey` → `IgnoredReservedPanic` ; si `!isValidTriggerKey(key)` → `IgnoredNotKeyboard` ; si `key` égale l'autre déclencheur (`triggerHold` pour `TriggerOnce`, `triggerOnce` pour `TriggerHold`) → `IgnoredDuplicateTrigger` ; sinon appliquer. En cas de refus, `cfg` inchangé.

- [ ] **Step 5: Relancer les tests**

Run: `g++ -std=c++17 -O2 -Wall -Wextra -finput-charset=UTF-8 -o tests\run_tests.exe tests\test_main.cpp tests\test_core.cpp src\macro_core.cpp` puis `.\tests\run_tests.exe`
Expected: `8 passed, 0 failed` (aucun warning).

- [ ] **Step 6: Commit**

```powershell
git add .gitignore src\macro_core.h src\macro_core.cpp tests\test_framework.h tests\test_main.cpp tests\test_core.cpp
git commit -m "feat: core key model, config validation and capture rules"
```

---

### Task 2: Séquences once et actions hold

**Files:**
- Modify: `src/macro_core.h`, `src/macro_core.cpp`, `tests/test_core.cpp`

**Interfaces:**
- Consumes: `Config`, `KeyId`, constantes de Task 1.
- Produces:
  - `enum class OnceStepKind { Key, Wait };`
  - `struct OnceStep { OnceStepKind kind; KeyId key; int waitMs; };` avec `operator==`/`!=` inline.
  - `std::vector<OnceStep> buildOnceSteps(const Config& cfg);`
  - `struct HoldActions { KeyId press[2]; KeyId release[2]; };`
  - `HoldActions buildHoldActions();`

- [ ] **Step 1: Ajouter les tests (échouent)**

Dans `tests/test_core.cpp` :

```cpp
TEST(once_steps_default_sequence) {
    const auto steps = dh::buildOnceSteps(dh::Config{});
    const std::vector<dh::OnceStep> expected = {
        {dh::OnceStepKind::Key, dh::kFixedPeriodKey, 0},
        {dh::OnceStepKind::Wait, 0, dh::kOnceWaitMs},
        {dh::OnceStepKind::Key, (dh::KeyId)'6', 0},
        {dh::OnceStepKind::Wait, 0, dh::kOnceWaitMs},
        {dh::OnceStepKind::Key, (dh::KeyId)'3', 0},
    };
    CHECK(steps == expected);
    CHECK_EQ((unsigned)dh::kFixedPeriodKey, 0xBEu);
    CHECK_EQ(dh::kOnceWaitMs, 200);
}

TEST(once_steps_use_configured_keys) {
    dh::Config cfg;
    cfg.onceKey1 = 'A'; cfg.onceKey2 = 0x20;
    const auto steps = dh::buildOnceSteps(cfg);
    CHECK_EQ(steps.size(), (size_t)5);
    CHECK_EQ(steps[2].key, (dh::KeyId)'A');
    CHECK_EQ(steps[4].key, (dh::KeyId)0x20);
    CHECK_EQ(steps[0].key, dh::kFixedPeriodKey);
    CHECK_EQ(steps[1].waitMs, 200);
    CHECK_EQ(steps[3].waitMs, 200);
}

TEST(hold_actions_press_s_then_x_and_release_x_then_s) {
    const dh::HoldActions hold = dh::buildHoldActions();
    CHECK_EQ(hold.press[0], (dh::KeyId)'S');
    CHECK_EQ(hold.press[1], (dh::KeyId)'X');
    CHECK_EQ(hold.release[0], (dh::KeyId)'X');
    CHECK_EQ(hold.release[1], (dh::KeyId)'S');
}
```

Run: `g++ -std=c++17 -O2 -Wall -Wextra -finput-charset=UTF-8 -o tests\run_tests.exe tests\test_main.cpp tests\test_core.cpp src\macro_core.cpp`
Expected: échec de compilation (types/fonctions absents).

- [ ] **Step 2: Implémenter dans `macro_core.h/.cpp`**

`buildOnceSteps` retourne exactement 5 pas : `{Key, kFixedPeriodKey, 0}`, `{Wait, 0, kOnceWaitMs}`, `{Key, cfg.onceKey1, 0}`, `{Wait, 0, kOnceWaitMs}`, `{Key, cfg.onceKey2, 0}`. `buildHoldActions` retourne `press = {kHoldKey1, kHoldKey2}`, `release = {kHoldKey2, kHoldKey1}`.

- [ ] **Step 3: Relancer les tests**

Run: compiler (même commande) puis `.\tests\run_tests.exe`
Expected: `11 passed, 0 failed`.

- [ ] **Step 4: Commit**

```powershell
git add src\macro_core.h src\macro_core.cpp tests\test_core.cpp
git commit -m "feat: build once sequence and hold actions"
```

---

### Task 3: Fichier de configuration (`config_io`)

**Files:**
- Create: `src/config_io.h`, `src/config_io.cpp`, `tests/test_config_io.cpp`

**Interfaces:**
- Consumes: `Config`, `serializeConfig`, `configFromText`.
- Produces:
  - `Config loadConfigFile(const std::filesystem::path& path);`
  - `bool saveConfigFile(const std::filesystem::path& path, const Config& cfg);`

- [ ] **Step 1: Écrire les tests (échouent)**

`tests/test_config_io.cpp` :

```cpp
#include "test_framework.h"
#include "../src/config_io.h"
#include <filesystem>
#include <fstream>

static std::filesystem::path tempDir() {
    auto dir = std::filesystem::temp_directory_path() / "dahood_macro_tests";
    std::filesystem::create_directories(dir);
    return dir;
}

TEST(config_file_missing_returns_defaults) {
    auto path = tempDir() / "does_not_exist.ini";
    std::filesystem::remove(path);
    CHECK(dh::loadConfigFile(path) == dh::Config{});
}

TEST(config_file_round_trip_and_persistence) {
    auto path = tempDir() / "round_trip.ini";
    dh::Config cfg;
    cfg.triggerOnce = 'G'; cfg.onceKey1 = '8'; cfg.onceKey2 = '1'; cfg.triggerHold = dh::kMouseX2;
    CHECK(dh::saveConfigFile(path, cfg));
    CHECK(std::filesystem::exists(path));
    CHECK(dh::loadConfigFile(path) == cfg);
    std::filesystem::remove(path);
}

TEST(config_file_reads_valid_text) {
    auto path = tempDir() / "valid.ini";
    { std::ofstream out(path, std::ios::binary); out << "trigger_once=71\nonce_key1=55\nonce_key2=52\ntrigger_hold=258\n"; }
    const dh::Config cfg = dh::loadConfigFile(path);
    CHECK_EQ(cfg.triggerOnce, (dh::KeyId)'G');
    CHECK_EQ(cfg.onceKey1, (dh::KeyId)'7');
    CHECK_EQ(cfg.onceKey2, (dh::KeyId)'4');
    CHECK_EQ(cfg.triggerHold, dh::kMouseLeft);
    std::filesystem::remove(path);
}

TEST(config_file_corrupt_falls_back_to_defaults) {
    auto path = tempDir() / "corrupt.ini";
    { std::ofstream out(path, std::ios::binary); out << "bonjour\ntrigger_once=999\nonce_key1=\n"; }
    CHECK(dh::loadConfigFile(path) == dh::Config{});
    std::filesystem::remove(path);
}
```

Run: `g++ -std=c++17 -O2 -Wall -Wextra -finput-charset=UTF-8 -o tests\run_tests.exe tests\test_main.cpp tests\test_core.cpp tests\test_config_io.cpp src\macro_core.cpp src\config_io.cpp`
Expected: échec de compilation (`config_io.h` absent).

- [ ] **Step 2: Implémenter `config_io.h/.cpp`**

`loadConfigFile` : ouvrir en binaire (`std::ifstream(path, std::ios::binary)`), si échec → `Config{}` ; lire tout le contenu ; retourner `configFromText(contenu)`. `saveConfigFile` : écrire `serializeConfig(cfg)` en binaire et tronqué, retourner `out.good()`.

- [ ] **Step 3: Relancer les tests**

Run: compiler (même commande) puis `.\tests\run_tests.exe`
Expected: `15 passed, 0 failed`.

- [ ] **Step 4: Commit**

```powershell
git add src\config_io.h src\config_io.cpp tests\test_config_io.cpp
git commit -m "feat: persistent ini config file"
```

---

### Task 4: `MacroEngine` (once + hold)

**Files:**
- Create: `src/macro_engine.h`, `src/macro_engine.cpp`, `tests/test_engine.cpp`

**Interfaces:**
- Consumes: `Config`, `KeyId`, `OnceStep`, `buildOnceSteps`, `kHoldKey1`, `kHoldKey2`, constantes de Task 1/2.
- Produces:

```cpp
namespace dh {

class IInputSink {
public:
    virtual ~IInputSink() = default;
    virtual void keyDown(KeyId key) = 0;
    virtual void keyUp(KeyId key) = 0;
};

class MacroEngine {
public:
    MacroEngine(IInputSink& sink, const Config& cfg);
    const Config& config() const;
    void setConfig(const Config& cfg);      // releaseAll() puis adopte cfg + rebuild steps
    bool enabled() const;
    void setEnabled(bool enabled);          // false => releaseAll()
    void onKeyDown(KeyId key, uint64_t nowMs);
    void onKeyUp(KeyId key);
    void tick(uint64_t nowMs);
    void releaseAll();                      // stoppe once + hold, remet les fronts à zéro
    bool isOnceRunning() const;
    bool isHolding() const;
private:
    IInputSink& sink_;
    Config cfg_;
    std::vector<OnceStep> steps_;
    bool enabled_ = true;
    bool onceHeld_ = false;
    bool holdHeld_ = false;
    bool onceActive_ = false;
    bool holdActive_ = false;
    size_t onceIndex_ = 0;
    uint64_t onceWakeAt_ = 0;
    void advanceOnce(uint64_t nowMs);
    void stopHold();
};

} // namespace dh
```

- [ ] **Step 1: Écrire les tests (échouent)**

`tests/test_engine.cpp` : helpers `Event{bool down; KeyId key;}`, `FakeSink : IInputSink` qui empile les événements, `keyStr(KeyId)` (`kFixedPeriodKey` → `.`, caractère imprimable ASCII `0x20..0x7E`, sinon `0x%02X`), `show(events)` qui produit par ex. `"+. -. +6 -6 +3 -3"`. Tests :

```cpp
TEST(once_fires_dot_then_waits_200_then_key1_then_waits_200_then_key2) {
    FakeSink sink; dh::MacroEngine e(sink, dh::Config{});
    e.onKeyDown('C', 0);
    CHECK_EQ(show(sink.take()), std::string("+. -."));
    CHECK(e.isOnceRunning());
    e.tick(199); CHECK_EQ(show(sink.take()), std::string(""));
    e.tick(200); CHECK_EQ(show(sink.take()), std::string("+6 -6"));
    e.tick(399); CHECK_EQ(show(sink.take()), std::string(""));
    e.tick(400); CHECK_EQ(show(sink.take()), std::string("+3 -3"));
    CHECK(!e.isOnceRunning());
}

TEST(once_ignores_auto_repeat_until_trigger_released) {
    FakeSink sink; dh::MacroEngine e(sink, dh::Config{});
    e.onKeyDown('C', 0); e.tick(200); e.tick(400); sink.take();
    e.onKeyDown('C', 500);                       // auto-repeat tant que C est tenu
    CHECK_EQ(show(sink.take()), std::string("")); CHECK(!e.isOnceRunning());
    e.onKeyUp('C');
    e.onKeyDown('C', 600);
    CHECK_EQ(show(sink.take()), std::string("+. -.")); CHECK(e.isOnceRunning());
}

TEST(once_ignores_new_press_while_sequence_running_and_retriggers_after) {
    FakeSink sink; dh::MacroEngine e(sink, dh::Config{});
    e.onKeyDown('C', 0); e.onKeyUp('C');
    e.onKeyDown('C', 100); e.onKeyUp('C');
    CHECK_EQ(show(sink.take()), std::string("+. -."));
    e.tick(200); CHECK_EQ(show(sink.take()), std::string("+6 -6"));
    e.tick(400); CHECK_EQ(show(sink.take()), std::string("+3 -3"));
    e.onKeyDown('C', 500);
    CHECK_EQ(show(sink.take()), std::string("+. -."));
    CHECK(e.isOnceRunning());
}

TEST(once_uses_configured_trigger_and_keys) {
    FakeSink sink; dh::Config cfg; cfg.triggerOnce = 'V'; cfg.onceKey1 = '7'; cfg.onceKey2 = '4';
    dh::MacroEngine e(sink, cfg);
    e.onKeyDown('C', 0); CHECK_EQ(show(sink.take()), std::string("")); CHECK(!e.isOnceRunning());
    e.onKeyDown('V', 0); CHECK_EQ(show(sink.take()), std::string("+. -."));
    e.tick(200); CHECK_EQ(show(sink.take()), std::string("+7 -7"));
    e.tick(400); CHECK_EQ(show(sink.take()), std::string("+4 -4"));
}

TEST(disabled_engine_ignores_inputs_and_resumes_cleanly) {
    FakeSink sink; dh::MacroEngine e(sink, dh::Config{});
    e.setEnabled(false);
    e.onKeyDown('C', 0); e.onKeyDown(dh::kMouseX1, 0);
    CHECK_EQ(show(sink.take()), std::string(""));
    e.setEnabled(true);                           // X1 est encore tenu : ne doit pas démarrer
    CHECK_EQ(show(sink.take()), std::string("")); CHECK(!e.isHolding());
    e.onKeyUp(dh::kMouseX1); e.onKeyUp('C');
    e.onKeyDown('C', 100);
    CHECK_EQ(show(sink.take()), std::string("+. -."));
}

TEST(release_all_stops_hold_and_cancels_once_without_sticking) {
    FakeSink sink; dh::MacroEngine e(sink, dh::Config{});
    e.onKeyDown('C', 0); e.tick(200);
    e.onKeyDown(dh::kMouseX1, 250);
    CHECK_EQ(show(sink.take()), std::string("+. -. +6 -6 +S +X"));
    e.releaseAll();
    CHECK_EQ(show(sink.take()), std::string("-X -S"));
    CHECK(!e.isOnceRunning()); CHECK(!e.isHolding()); CHECK(e.enabled());
    e.tick(400); CHECK_EQ(show(sink.take()), std::string(""));
    e.onKeyUp(dh::kMouseX1);
    CHECK_EQ(show(sink.take()), std::string(""));
    e.setEnabled(false);
    e.onKeyDown(dh::kMouseX1, 500); CHECK_EQ(show(sink.take()), std::string(""));
}

TEST(hold_presses_s_then_x_and_releases_x_then_s) {
    FakeSink sink; dh::MacroEngine e(sink, dh::Config{});
    e.onKeyDown(dh::kMouseX1, 0); CHECK_EQ(show(sink.take()), std::string("+S +X")); CHECK(e.isHolding());
    e.onKeyDown(dh::kMouseX1, 100); e.tick(1000);
    CHECK_EQ(show(sink.take()), std::string(""));
    e.onKeyUp(dh::kMouseX1); CHECK_EQ(show(sink.take()), std::string("-X -S")); CHECK(!e.isHolding());
    e.onKeyUp(dh::kMouseX1); CHECK_EQ(show(sink.take()), std::string(""));
}

TEST(hold_uses_configured_trigger) {
    FakeSink sink; dh::Config cfg; cfg.triggerHold = dh::kMouseX2;
    dh::MacroEngine e(sink, cfg);
    e.onKeyDown(dh::kMouseX1, 0); CHECK_EQ(show(sink.take()), std::string("")); CHECK(!e.isHolding());
    e.onKeyUp(dh::kMouseX1);
    e.onKeyDown(dh::kMouseX2, 10); CHECK_EQ(show(sink.take()), std::string("+S +X"));
    e.onKeyUp(dh::kMouseX2); CHECK_EQ(show(sink.take()), std::string("-X -S"));
}

TEST(pause_releases_hold_immediately) {
    FakeSink sink; dh::MacroEngine e(sink, dh::Config{});
    e.onKeyDown(dh::kMouseX1, 0); sink.take();
    e.setEnabled(false); CHECK_EQ(show(sink.take()), std::string("-X -S")); CHECK(!e.isHolding());
    e.onKeyUp(dh::kMouseX1); CHECK_EQ(show(sink.take()), std::string(""));
}

TEST(set_config_while_holding_releases_old_keys_first) {
    FakeSink sink; dh::MacroEngine e(sink, dh::Config{});
    e.onKeyDown(dh::kMouseX1, 0); sink.take();
    dh::Config cfg; cfg.triggerHold = 'G';
    e.setConfig(cfg);
    CHECK_EQ(show(sink.take()), std::string("-X -S")); CHECK(!e.isHolding());
    e.onKeyUp(dh::kMouseX1); CHECK_EQ(show(sink.take()), std::string(""));
    e.onKeyDown('G', 10); CHECK_EQ(show(sink.take()), std::string("+S +X"));
    e.onKeyUp('G'); CHECK_EQ(show(sink.take()), std::string("-X -S"));
}

TEST(set_config_cancels_running_once) {
    FakeSink sink; dh::MacroEngine e(sink, dh::Config{});
    e.onKeyDown('C', 0); e.tick(200); sink.take();
    dh::Config cfg; cfg.onceKey1 = '9';
    e.setConfig(cfg);
    CHECK(!e.isOnceRunning());
    e.tick(400); CHECK_EQ(show(sink.take()), std::string(""));
    e.onKeyUp('C'); e.onKeyDown('C', 500);
    CHECK_EQ(show(sink.take()), std::string("+. -."));
    e.tick(700); CHECK_EQ(show(sink.take()), std::string("+9 -9"));
}

TEST(once_and_hold_work_together) {
    FakeSink sink; dh::MacroEngine e(sink, dh::Config{});
    e.onKeyDown(dh::kMouseX1, 0);
    e.onKeyDown('C', 10);
    CHECK_EQ(show(sink.take()), std::string("+S +X +. -."));
    e.tick(210); CHECK_EQ(show(sink.take()), std::string("+6 -6"));
    e.onKeyUp(dh::kMouseX1); CHECK_EQ(show(sink.take()), std::string("-X -S"));
    e.tick(410); CHECK_EQ(show(sink.take()), std::string("+3 -3"));
    CHECK(!e.isOnceRunning()); CHECK(!e.isHolding());
}
```

Run: `g++ -std=c++17 -O2 -Wall -Wextra -finput-charset=UTF-8 -o tests\run_tests.exe tests\test_main.cpp tests\test_engine.cpp src\macro_core.cpp src\macro_engine.cpp`
Expected: échec de compilation (en-têtes absents).

- [ ] **Step 2: Implémenter `macro_engine.h/.cpp`**

Règles précises :
- `onKeyDown(key, now)` : si `key == cfg_.triggerOnce` et `!onceHeld_` : `onceHeld_ = true` ; si `enabled_ && !onceActive_` : `onceActive_ = true; onceIndex_ = 0; onceWakeAt_ = now; advanceOnce(now);`. Puis, indépendamment, si `key == cfg_.triggerHold` et `!holdHeld_` : `holdHeld_ = true` ; si `enabled_ && !holdActive_` : `holdActive_ = true; sink_.keyDown(kHoldKey1); sink_.keyDown(kHoldKey2);`. Les flags `onceHeld_`/`holdHeld_` se mettent à jour même désactivé (suivi des fronts).
- `onKeyUp(key)` : si `key == cfg_.triggerOnce` : `onceHeld_ = false` ; si `key == cfg_.triggerHold` : `holdHeld_ = false; stopHold();`.
- `stopHold()` : si `!holdActive_` ne fait rien ; sinon `holdActive_ = false; sink_.keyUp(kHoldKey2); sink_.keyUp(kHoldKey1);`.
- `tick(now)` : si `onceActive_ && now >= onceWakeAt_` → `advanceOnce(now)`.
- `advanceOnce(now)` : boucle tant que `onceActive_` : si `onceIndex_ >= steps_.size()` → `onceActive_ = false; onceIndex_ = 0; return;`. Si l'étape est `Wait` → `onceWakeAt_ = now + (uint64_t)step.waitMs; ++onceIndex_; return;`. Si `Key` → `sink_.keyDown(step.key); sink_.keyUp(step.key); ++onceIndex_;` puis continue.
- `releaseAll()` : `stopHold(); onceActive_ = false; onceIndex_ = 0; onceWakeAt_ = 0; onceHeld_ = false; holdHeld_ = false;`.
- `setEnabled(false)` → `releaseAll()` puis `enabled_ = false` ; `setEnabled(true)` → `enabled_ = true`. `setConfig(cfg)` → `releaseAll(); cfg_ = cfg; steps_ = buildOnceSteps(cfg_);`. `releaseAll()` ne change pas `enabled_`.

- [ ] **Step 3: Relancer les tests**

Run: compiler (même commande) puis `.\tests\run_tests.exe`
Expected: `12 passed, 0 failed` (uniquement les tests engine, sans `test_core.cpp`/`test_config_io.cpp` dans cette commande).

- [ ] **Step 4: Commit**

```powershell
git add src\macro_engine.h src\macro_engine.cpp tests\test_engine.cpp
git commit -m "feat: deterministic macro engine for once and hold"
```

---

### Task 5: Adaptateur d'entrée Win32 (`win_input`)

**Files:**
- Create: `src/win_input.h`, `src/win_input.cpp`, `tests/test_win_input.cpp`

**Interfaces:**
- Consumes: `KeyId`, `isKeyboardKey`, `IInputSink`.
- Produces (namespace `dh`) :
  - `bool sendKeyboardKey(KeyId key, bool down);`
  - `KeyId mouseKeyFromHookMessage(UINT msg, WPARAM wParam, bool& pressed);`
  - `class SendInputSink final : public IInputSink { public: void keyDown(KeyId key) override; void keyUp(KeyId key) override; };`

- [ ] **Step 1: Écrire les tests (échouent)**

`tests/test_win_input.cpp` :

```cpp
#include "test_framework.h"
#include "../src/win_input.h"

TEST(mouse_hook_messages_map_to_bindable_mouse_keys) {
    bool pressed = false;
    CHECK(dh::mouseKeyFromHookMessage(WM_LBUTTONDOWN, 0, pressed) == dh::kMouseLeft); CHECK(pressed);
    CHECK(dh::mouseKeyFromHookMessage(WM_LBUTTONUP, 0, pressed) == dh::kMouseLeft); CHECK(!pressed);
    CHECK(dh::mouseKeyFromHookMessage(WM_RBUTTONDOWN, 0, pressed) == dh::kMouseRight); CHECK(pressed);
    CHECK(dh::mouseKeyFromHookMessage(WM_RBUTTONUP, 0, pressed) == dh::kMouseRight); CHECK(!pressed);
    CHECK(dh::mouseKeyFromHookMessage(WM_MBUTTONDOWN, 0, pressed) == dh::kMouseMiddle); CHECK(pressed);
    CHECK(dh::mouseKeyFromHookMessage(WM_MBUTTONUP, 0, pressed) == dh::kMouseMiddle); CHECK(!pressed);
    CHECK(dh::mouseKeyFromHookMessage(WM_XBUTTONDOWN, MAKEWPARAM(0, XBUTTON1), pressed) == dh::kMouseX1); CHECK(pressed);
    CHECK(dh::mouseKeyFromHookMessage(WM_XBUTTONUP, MAKEWPARAM(0, XBUTTON1), pressed) == dh::kMouseX1); CHECK(!pressed);
    CHECK(dh::mouseKeyFromHookMessage(WM_XBUTTONDOWN, MAKEWPARAM(0, XBUTTON2), pressed) == dh::kMouseX2); CHECK(pressed);
    CHECK(dh::mouseKeyFromHookMessage(WM_XBUTTONUP, MAKEWPARAM(0, XBUTTON2), pressed) == dh::kMouseX2); CHECK(!pressed);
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
```

Run: `g++ -std=c++17 -O2 -Wall -Wextra -finput-charset=UTF-8 -DUNICODE -D_UNICODE -o tests\run_tests.exe tests\test_main.cpp tests\test_win_input.cpp src\macro_core.cpp src\win_input.cpp -luser32`
Expected: échec de compilation (`win_input.h` absent).

- [ ] **Step 2: Implémenter `win_input.h/.cpp`**

- `mouseKeyFromHookMessage` : `pressed = false` par défaut ; `WM_LBUTTONDOWN/UP` → `kMouseLeft`, `WM_RBUTTON...` → `kMouseRight`, `WM_MBUTTON...` → `kMouseMiddle` (`pressed = true` pour `...DOWN`) ; `WM_XBUTTONDOWN/UP` : `HIWORD(wParam) == XBUTTON1` → `kMouseX1`, `== XBUTTON2` → `kMouseX2`, sinon 0 ; autres messages → 0.
- `sendKeyboardKey(key, down)` : si `!isKeyboardKey(key)` → `false` (aucun `SendInput`). Sinon construire un `INPUT` : `type = INPUT_KEYBOARD`, `ki.wVk = 0`, `ki.wScan = (WORD)MapVirtualKeyW(key, MAPVK_VK_TO_VSC)`, `ki.dwFlags = KEYEVENTF_SCANCODE | (down ? 0 : KEYEVENTF_KEYUP) | (isExtendedKey(key) ? KEYEVENTF_EXTENDEDKEY : 0)` ; `SendInput(1, &in, sizeof(in)) == 1`. `isExtendedKey` (helper statique) : `VK_INSERT, VK_DELETE, VK_HOME, VK_END, VK_PRIOR, VK_NEXT, VK_LEFT, VK_UP, VK_RIGHT, VK_DOWN, VK_NUMLOCK, VK_DIVIDE, VK_RCONTROL, VK_RMENU, VK_LWIN, VK_RWIN, VK_APPS, VK_SNAPSHOT`.
- `SendInputSink::keyDown` → `sendKeyboardKey(key, true)` ; `keyUp` → `sendKeyboardKey(key, false)`.

- [ ] **Step 3: Relancer les tests**

Run: compiler (même commande) puis `.\tests\run_tests.exe`
Expected: `3 passed, 0 failed` (uniquement `test_engine`/`test_win_input` si compilés ensemble : voir Task 8 pour la cible complète).

- [ ] **Step 4: Commit**

```powershell
git add src\win_input.h src\win_input.cpp tests\test_win_input.cpp
git commit -m "feat: SendInput sink and mouse message mapping"
```

---

### Task 6: Application Win32 (fenêtre, hooks, capture, UI GDI)

**Files:**
- Create: `src/app_win32.cpp`

**Interfaces:**
- Consumes: tout `macro_core`, `macro_engine`, `config_io`, `win_input`.
- Produces: exécutable `DaHoodMacro.exe` (point d'entrée `wWinMain`).

**Structure interne de `app_win32.cpp` :**

1. **`shouldIgnoreInjected(bool injected)`** : retourne `injected` SAUF si `DH_TEST_ALLOW_INJECTED` est défini (build de test), où elle retourne toujours `false`.
2. **`struct App`** (global `static App* g_app`) : `SendInputSink sink; Config config; MacroEngine engine{sink, config};` (ordre des membres : sink, config, engine), `std::filesystem::path configPath; HWND hwnd; HHOOK kbHook, mouseHook; bool capturing = false; CaptureTarget captureTarget; HitId hovered; std::wstring transientStatus; int dpi = 96; HFONT` (title, cardTitle, label, body, chip, small, pill); `RECT` de hit-test (`hitToggle, hitTriggerOnce, hitOnceKey1, hitOnceKey2, hitTriggerHold`); `bool lastOnce=false, lastHold=false;`.
3. **Layout logique (base 640 × 620, `S(v) = MulDiv(v, dpi, 96)`)** :
   - Fond `#0E1116` ; cartes `#171C24` bord `#27303C` arrondi 16 ; puces `#202732` bord `#35404E` arrondi 10 ; accent `#E5484D` ; texte `#F2F4F7` ; atténué `#8B95A5` ; vert `#3FD17C` ; orange `#F5A524`.
   - Titre « DAHOOD » (Bahnschrift bold 40, accent) à x=28, y=20..64 ; « MACRO » (Bahnschrift 40, gris clair) à la suite ; « v1.0 » (small, atténué) à la suite.
   - Pastille d'état (hit `hitToggle`) : `{428, 24, 612, 60}`. Active : fond `#163023`, bord `#2B6E4A`, point vert, texte « MACROS ACTIVES » `#B7F5D1`. En pause : fond `#3A2416`, bord `#7A4A22`, point orange, texte « MACROS EN PAUSE » `#FFD9A8`. Police 12 semi-bold, centrée.
   - Carte 1 : `{24, 84, 616, 330}`. Titre « MACRO 1 · DAHOOD » (Bahnschrift semi-bold 19) à (48, 102) ; badge « UNE FOIS À L'APPUI » `{416, 102, 592, 128}` (fond `#3A1D22`, texte `#FF8A8E`, 11 semi-bold centré). Label « DÉCLENCHEUR » (11 semi-bold atténué) à (48, 146). Puce déclencheur `hitTriggerOnce` `{48, 168, 248, 212}` (texte `keyDisplayName(triggerOnce)`, centré, 15 semi-bold) ; aide à (264, 178..202) « Clique pour changer la touche » (small atténué). Label « SÉQUENCE » à (48, 226). Rangée y 246..290 : puce fixe `.` `{48, 246, 108, 290}` (atténuée, non cliquable) ; zone `{114, 246, 196, 290}` avec texte centré « → 200 ms » ; puce `hitOnceKey1` `{198, 246, 266, 290}` ; zone `{272, 246, 354, 290}` « → 200 ms » ; puce `hitOnceKey2` `{356, 246, 424, 290}`. Aide à (48, 300) (12px) : « Touches 6 et 3 modifiables en cliquant dessus ».
   - Carte 2 : `{24, 346, 616, 554}`. Titre « MACRO 2 · RUN DAHOOD » à (48, 364) ; badge « TANT QUE MAINTENU » `{416, 364, 592, 390}`. Label « ACTIVATION » à (48, 408). Puce `hitTriggerHold` `{48, 430, 248, 474}` ; aide à (264, 440..464) « Clique pour changer le bouton ». Rangée fixe y 490..524 : puce `S` `{48, 490, 104, 524}`, « + » centré `{104, 490, 128, 524}`, puce `X` `{128, 490, 184, 524}`, texte atténué à partir de x=196 « maintenus tant que le bouton est enfoncé ». Aide à (48, 528) : « Seul le bouton d'activation est modifiable ».
   - Pied : statut à `{28, 570, 612, 596}` (13px ; couleur orange en capture, verte si once/hold actif, atténuée sinon) ; à droite, quand `!capturing`, « Fin = tout arrêter » (small atténué, aligné à droite).
   - Puce en survol ou cible de capture : bordure accent (et texte accent si capture). Curseur main sur `hitToggle` et puces cliquables. Double buffer GDI (`CreateCompatibleDC`/`BitBlt`), `WM_ERASEBKGND` → 1. Polices créées en `WM_CREATE` avec `dpi = GetDeviceCaps(GetDC(hwnd), LOGPIXELSX)`, libérées en `WM_DESTROY`.

4. **Fenêtre** : `SetProcessDPIAware()` ; client `S(640) × S(620)` via `AdjustWindowRectEx` ; style `WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX` ; centrée dans `SPI_GETWORKAREA` ; titre « DaHood Macro » ; icône `IDI_APPLICATION` ; `DwmSetWindowAttribute(hwnd, 20, &dark, sizeof(dark))` via `LoadLibraryW(L"dwmapi.dll")`+`GetProcAddress` (échec ignoré). Mutex `L"DaHoodMacro_SingleInstance"` : si `ERROR_ALREADY_EXISTS`, `MessageBoxW(nullptr, L"DaHood Macro est déjà lancé.", L"DaHood Macro", MB_ICONINFORMATION)` et quitter.

5. **Cycle de vie** : `configPath = dossier de l'exe (GetModuleFileNameW) / L"dahood_macro.ini"` ; `WM_CREATE` : charger config, `engine.setConfig(config)`, créer polices, calculer layout, installer `WH_KEYBOARD_LL` + `WH_MOUSE_LL` (`SetWindowsHookExW(..., GetModuleHandleW(nullptr), 0)`) ; en cas d'échec d'un hook : `MessageBoxW` d'erreur, nettoyage, retour -1. `SetTimer(hwnd, 1, 10, nullptr)` en `WM_CREATE`. `WM_TIMER` : `engine.tick(GetTickCount64())` ; si `isOnceRunning()` ou `isHolding()` changent → invalider, et si l'un devient vrai effacer `transientStatus`. `WM_CLOSE` → `DestroyWindow`. `WM_DESTROY` : `KillTimer`, `engine.releaseAll()` (relâche S/X), `UnhookWindowsHookEx` des deux hooks, libérer polices, `PostQuitMessage(0)`.

6. **Hooks** :
   - `keyboardHookProc` : si `nCode == HC_ACTION` et `!shouldIgnoreInjected(kb->flags & LLKHF_INJECTED)` : `WM_KEYDOWN`/`WM_SYSKEYDOWN` → `g_app->handleKeyboard(kb->vkCode, true)` ; `WM_KEYUP`/`WM_SYSKEYUP` → `handleKeyboard(kb->vkCode, false)`. Toujours `CallNextHookEx`.
   - `mouseHookProc` : si `nCode == HC_ACTION` et `!shouldIgnoreInjected(ms->flags & LLMHF_INJECTED)` : pour `WM_XBUTTONDOWN/UP`, passer `MAKEWPARAM(0, HIWORD(ms->mouseData))` comme `wParam` à `mouseKeyFromHookMessage` (le bouton X est dans `mouseData` en hook bas niveau) ; pour les autres, passer `wParam`. Si la touche mappée != 0 : ignorer si `!capturing` et que le pointeur est sur notre fenêtre (`WindowFromPoint(ms->pt)` → `GetWindowThreadProcessId` == pid courant) ; sinon `handleMouse(key, pressed)`. Toujours `CallNextHookEx`.
   - `handleKeyboard(vk, down)` : si `capturing` : si `down` et `vk == kCancelKey` → annuler capture (`transientStatus = L"Modification annulée."`, `capturing = false`, invalider) ; sinon si `down` → `finishCapture(vk)`. Si pas capture : si `down && vk == kPanicKey` → `engine.setEnabled(false); transientStatus = L"Tout est arrêté."; invalider` ; sinon `down ? engine.onKeyDown(vk, GetTickCount64()) : engine.onKeyUp(vk)`.
   - `handleMouse(key, pressed)` : si `capturing` : si `!pressed` ignorer ; si cible `TriggerOnce`/`TriggerHold` → `finishCapture(key)` ; sinon `transientStatus = L"Touche clavier requise pour cette case."` (rester en capture) ; invalider. Si pas capture : `pressed ? engine.onKeyDown(key, GetTickCount64()) : engine.onKeyUp(key)`.
   - `beginCapture(target)` : `engine.releaseAll(); capturing = true; captureTarget = target; transientStatus.clear(); invalider`.
   - `finishCapture(key)` : copie `Config next = config` ; `CaptureResult r = applyCapturedKey(next, captureTarget, key)`. Si `Applied` : `capturing = false; config = next; engine.setConfig(config); saveConfigFile(configPath, config); transientStatus = L"Touche enregistrée."`. Si `IgnoredNotKeyboard` : garder la capture, `transientStatus = L"Touche clavier requise pour cette case."`. Si `IgnoredReservedPanic` : `capturing = false; transientStatus = L"La touche Fin est réservée (panique)."`. Si `IgnoredDuplicateTrigger` : `capturing = false; transientStatus = L"Déjà utilisée par l'autre macro."`. Invalider dans tous les cas.

7. **Souris / clics UI** : `WM_MOUSEMOVE` : hit-test → `hovered`, `TrackMouseEvent(TME_LEAVE)`, curseur `IDC_HAND` si cliquable, invalider si changement. `WM_MOUSELEAVE` : `hovered = None`, invalider. `WM_LBUTTONDOWN` : `SetFocus(hwnd)` ; selon le hit : `ToggleEnabled` → `engine.setEnabled(!engine.enabled()); transientStatus.clear(); invalider` ; sinon `beginCapture(...)`. `hitTest(x, y)` compare les coordonnées (converties en logiques via `MulDiv(x, 96, dpi)` ou rectangles scalés) aux rects stockés.
   - Statut affiché (priorité) : capture → consigne contextuelle (« Appuie sur une touche ou un bouton de souris… (Échap pour annuler) » pour les déclencheurs, « Appuie sur une touche du clavier… (Échap pour annuler) » pour `6`/`3`) ; sinon `!engine.enabled()` → « Macros en pause — clique sur la pastille pour réactiver. » ; sinon `engine.isOnceRunning()` → « Macro 1 en cours… » ; sinon `engine.isHolding()` → « S + X maintenus » ; sinon `transientStatus` non vide → lui ; sinon « Prêt. ».

- [ ] **Step 1: Écrire `src/app_win32.cpp`** selon la structure ci-dessus (GDI, aucun contrôle enfant).

- [ ] **Step 2: Compiler l'exécutable**

Run:
```
g++ -std=c++17 -O2 -Wall -Wextra -finput-charset=UTF-8 -DUNICODE -D_UNICODE -municode -mwindows -static -static-libgcc -static-libstdc++ -o DaHoodMacro.exe src\macro_core.cpp src\macro_engine.cpp src\config_io.cpp src\win_input.cpp src\app_win32.cpp -luser32 -lgdi32
```
Expected: 0 erreur, 0 warning, `DaHoodMacro.exe` créé.

- [ ] **Step 3: Vérifier visuellement l'UI**

Lancer `.\DaHoodMacro.exe`, attendre ~1 s, capturer la fenêtre (rectangle via `GetWindowRect` + `System.Drawing.Graphics.CopyFromScreen`) dans `tests\ui_check.png`, lire l'image, fermer l'app. Vérifier : titre, textes français, puces `C`, `.`, `6`, `3`, `Souris X1`, `S` + `X`, pied de page, aucun texte tronqué/chevauché. Ajuster les coordonnées si besoin puis recompiler.

- [ ] **Step 4: Commit**

```powershell
git add src\app_win32.cpp
git commit -m "feat: Win32 app with hooks, capture and dark GDI UI"
```

---

### Task 7: Smoke test de bout en bout

**Files:**
- Create: `tests/key_logger.cpp`, `tests/smoke_test.ps1`

**Interfaces:**
- Consumes: sources de l'app (recompilées avec `-DDH_TEST_ALLOW_INJECTED`).
- Produces: `tests\key_logger.exe`, `tests\DaHoodMacroTest.exe`, `tests\smoke_keys.log`, `tests\smoke_ui.png` (artefacts ignorés par git).

- [ ] **Step 1: Écrire `tests/key_logger.cpp`**

`key_logger.exe <duration_ms> <log_path>` : installe `WH_KEYBOARD_LL` (thread principal) ; dans le hook, pour chaque événement (injecté ou non), écrire et flusher `t=<GetTickCount64()-start> <DOWN|UP> 0x%02X\n` (vkCode sur 2 chiffres hex majuscules) ; boucle `PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)` + `Sleep(1)` jusqu'à la durée écoulée ; `UnhookWindowsHookEx` ; retour 0. Hook toujours `CallNextHookEx`.

- [ ] **Step 2: Écrire `tests/smoke_test.ps1`**

Étapes du script (PowerShell 5.1+, `$ErrorActionPreference = 'Stop'`) :
1. `$root = Split-Path -Parent $PSScriptRoot` ; `$src = @('macro_core','macro_engine','config_io','win_input','app_win32') | ForEach-Object { "$root\src\$_.cpp" }`.
2. Compiler `tests\DaHoodMacroTest.exe` : `g++ -std=c++17 -O2 -Wall -Wextra -finput-charset=UTF-8 -DUNICODE -D_UNICODE -DDH_TEST_ALLOW_INJECTED -municode -mwindows -static -static-libgcc -static-libstdc++ -o "$PSScriptRoot\DaHoodMacroTest.exe" @src -luser32 -lgdi32` ; vérifier `$LASTEXITCODE -eq 0`.
3. Compiler `tests\key_logger.exe` : `g++ -std=c++17 -O2 -Wall -Wextra -DUNICODE -D_UNICODE -static -static-libgcc -static-libstdc++ -o "$PSScriptRoot\key_logger.exe" "$PSScriptRoot\key_logger.cpp" -luser32`.
4. Supprimer `tests\smoke_keys.log`, `tests\dahood_macro.ini`, `tests\smoke_ui.png`.
5. Démarrer `key_logger.exe` avec `8000 "$PSScriptRoot\smoke_keys.log"` (caché) ; attendre 300 ms.
6. Démarrer `DaHoodMacroTest.exe` ; attendre que `MainWindowHandle` soit non nul (boucle ≤ 5 s, `$app.Refresh()`) ; attendre 500 ms.
7. `Add-Type` C# : P/Invoke `SendInput`, `SetForegroundWindow`, `GetWindowRect`, `SetCursorPos` ; helpers `KeyTap(ushort vk)` (down+up), `XButton1(bool down)` (`MOUSEEVENTF_XDOWN=0x0080` / `MOUSEEVENTF_XUP=0x0100` avec `mouseData=XBUTTON1=1`), `KeyTap` via `KEYBDINPUT{wVk=vk, wScan=0, dwFlags=down?0:KEYEVENTF_KEYUP}`. `Add-Type -AssemblyName System.Windows.Forms,System.Drawing`.
8. `SetCursorPos(20, 20)` (hors de la fenêtre de l'app) ; `SetForegroundWindow($app.MainWindowHandle)` ; attendre 200 ms.
9. `KeyTap(0x43)` (C) ; attendre 700 ms ; `XButton1($true)` ; attendre 350 ms ; `XButton1($false)` ; attendre 400 ms.
10. Capturer la fenêtre de l'app dans `tests\smoke_ui.png` (`GetWindowRect` + `CopyFromScreen`), fermer l'app (`CloseMainWindow()`, attendre ≤ 3 s, sinon `Kill()`), arrêter le logger (`Stop-Process -Force` si encore vivant), attendre 200 ms.
11. Lire `smoke_keys.log` ; parser les lignes `^t=(\d+) (DOWN|UP) 0x([0-9A-F]{2})$` ; garder les touches `{0x43 C, 0xBE ., 0x36 6, 0x33 3, 0x53 S, 0x58 X}` ; comparer la séquence exacte `C↓ C↑ .↓ .↑ 6↓ 6↑ 3↓ 3↑ S↓ X↓ X↑ S↑` ; vérifier `t(6↓) - t(.↓)` ∈ [150, 500] ms, `t(3↓) - t(6↓)` ∈ [150, 500] ms, `t(S↑)`… durée hold `t(X↑) - t(S↓)` ≥ 300 ms. Afficher `SMOKE TEST: PASS` (exit 0) ou `SMOKE TEST: FAIL` + détail du journal (exit 1). Enfin supprimer `tests\smoke_keys.log` et `tests\DaHoodMacroTest.exe` (pas `smoke_ui.png`).

- [ ] **Step 3: Lancer le smoke test**

Run: `powershell -NoProfile -ExecutionPolicy Bypass -File tests\smoke_test.ps1`
Expected: `SMOKE TEST: PASS`. En cas d'échec, corriger le hook/engine (pas le test) et relancer.

- [ ] **Step 4: Vérifier la capture `tests\smoke_ui.png`** (UI normale, pastille active) puis commit :

```powershell
git add tests\key_logger.cpp tests\smoke_test.ps1
git commit -m "test: end-to-end smoke test with injected input"
```

---

### Task 8: Scripts de build, README, build final et vérifications

**Files:**
- Create: `Makefile`, `build.bat`, `README.md`

- [ ] **Step 1: Écrire `Makefile`**

Cibles : `all` (défaut → `DaHoodMacro.exe`), `tests/run_tests.exe` (tous les tests : `test_main.cpp test_core.cpp test_config_io.cpp test_win_input.cpp test_engine.cpp` + `macro_core.cpp macro_engine.cpp config_io.cpp win_input.cpp`, lie `-luser32`), `tests/key_logger.exe`, `tests/DaHoodMacroTest.exe` (mêmes sources que l'app avec `-DDH_TEST_ALLOW_INJECTED`), `test` (dépend de `tests/run_tests.exe`, exécute `tests\run_tests.exe`), `smoke` (dépend de `tests/key_logger.exe`, exécute `powershell -NoProfile -ExecutionPolicy Bypass -File tests\smoke_test.ps1`), `clean` (supprime `*.exe`, `tests/*.exe`, `tests/*.log`, `tests/*.png`). Utiliser `CXX := g++` et les flags des Global Constraints. Compiler les sources de l'app avec `-municode -mwindows -static -static-libgcc -static-libstdc++ -luser32 -lgdi32`.

- [ ] **Step 2: Écrire `build.bat`**

```bat
@echo off
setlocal
cd /d "%~dp0"
where g++ >nul 2>nul || (echo g++ introuvable dans le PATH. & exit /b 1)
g++ -std=c++17 -O2 -Wall -Wextra -finput-charset=UTF-8 -DUNICODE -D_UNICODE -municode -mwindows -static -static-libgcc -static-libstdc++ -o "DaHoodMacro.exe" src\macro_core.cpp src\macro_engine.cpp src\config_io.cpp src\win_input.cpp src\app_win32.cpp -luser32 -lgdi32
if errorlevel 1 (echo Echec de la compilation. & if /i not "%~1"=="--no-pause" pause & exit /b 1)
echo OK : DaHoodMacro.exe
if /i not "%~1"=="--no-pause" pause
```

- [ ] **Step 3: Écrire `README.md`** (français, concis)

Contenu : présentation (logiciel maison dédié Da Hood, remplace TGMacro pour ces deux macros) ; lancement (`DaHoodMacro.exe`, aucune installation) ; Macro 1 (déclencheur `C`, `.` → 200 ms → `6` → 200 ms → `3`, touches modifiables en cliquant sur les puces) ; Macro 2 (`Souris X1` maintenu → `S` + `X` maintenus, seul le bouton d'activation change) ; capture (cliquer une puce, appuyer sur la touche/bouton, `Échap` annule) ; pause/panique (`Fin` met en pause et relâche tout, clic sur la pastille pour reprendre) ; config `dahood_macro.ini` ; build/tests (`build.bat`, `mingw32-make`, `mingw32-make test`, `powershell -NoProfile -ExecutionPolicy Bypass -File tests\smoke_test.ps1`) ; note conditions d'utilisation Roblox.

- [ ] **Step 4: Vérifier build, tests et smoke**

Run:
```
.\build.bat --no-pause
.\tests\run_tests.exe   (via mingw32-make test si disponible)
powershell -NoProfile -ExecutionPolicy Bypass -File tests\smoke_test.ps1
```
Expected: build OK, tous les tests unitaires `passed`, `SMOKE TEST: PASS`.

- [ ] **Step 5: Commit final et vérification de l'arborescence**

```powershell
git add Makefile build.bat README.md
git commit -m "chore: build scripts, readme and final verification"
git status --short
```
Expected: `git status` propre (hors artefacts ignorés) ; `DaHoodMacro.exe` présent à la racine du projet.

---

## Self-Review

- **Couverture spec** : macro once (Tasks 1, 2, 4, 6, 7), macro hold (Tasks 1, 2, 4, 6, 7), capture + refus (Tasks 1, 6, 7), panique/pause (Tasks 4, 6), config persistante (Tasks 3, 6), UI sombre FR + DPI + instance unique + titre sombre (Task 6), hooks + filtrage injecté (Tasks 5, 6, 7), scripts/README (Task 8). Aucun trou.
- **Cohérence des types** : `CaptureTarget`/`CaptureResult`/`applyCapturedKey`, `OnceStep`/`buildOnceSteps`, `HoldActions`/`buildHoldActions`, `loadConfigFile`/`saveConfigFile`, `MacroEngine`/`IInputSink`, `sendKeyboardKey`/`mouseKeyFromHookMessage`/`SendInputSink` sont définis une fois et référencés à l'identique dans les tâches suivantes.
- **Review Focus** : chaque ligne renvoie à un test ou à une étape de vérification nommée.
