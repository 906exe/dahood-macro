#include "test_framework.h"
#include "../src/macro_core.h"

TEST(config_defaults) {
    dh::Config cfg;
    CHECK_EQ(cfg.triggerOnce, (dh::KeyId)'C');
    CHECK_EQ(cfg.onceKey1, (dh::KeyId)'6');
    CHECK_EQ(cfg.onceKey2, (dh::KeyId)'3');
    CHECK_EQ(cfg.triggerHold, dh::kMouseX1);
    CHECK(cfg == dh::Config{});
    dh::Config other = cfg;
    other.onceKey1 = '7';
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

TEST(own_ui_mouse_down_is_ignored_only_outside_capture) {
    CHECK(dh::isOwnUiMouseEvent(true, false, false, true));
    CHECK(!dh::isOwnUiMouseEvent(true, false, false, false));
    CHECK(!dh::isOwnUiMouseEvent(true, true, false, true));
}

TEST(own_ui_mouse_up_is_never_ignored) {
    // Régression : un relâchement au-dessus de notre fenêtre doit toujours
    // atteindre le moteur, sinon S/X restent maintenues.
    CHECK(!dh::isOwnUiMouseEvent(false, false, false, true));
    CHECK(!dh::isOwnUiMouseEvent(false, true, false, true));
}

TEST(injected_mouse_events_bypass_own_window_filter) {
    // Build de test : le curseur peut être au-dessus de l'app pendant l'injection.
    CHECK(!dh::isOwnUiMouseEvent(true, false, true, true));
    CHECK(!dh::isOwnUiMouseEvent(false, false, true, true));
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
    cfg.triggerOnce = 'V';
    cfg.onceKey1 = '7';
    cfg.onceKey2 = '4';
    cfg.triggerHold = dh::kMouseX2;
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

TEST(once_steps_default_sequence) {
    const auto steps = dh::buildOnceSteps(dh::Config{});
    const std::vector<dh::OnceStep> expected = {
        {dh::OnceStepKind::Key, dh::kFixedPeriodKey, 0},
        {dh::OnceStepKind::Wait, 0, dh::kOnceWaitBeforeKey1Ms},
        {dh::OnceStepKind::Key, (dh::KeyId)'6', 0},
        {dh::OnceStepKind::Wait, 0, dh::kOnceWaitBeforeKey2Ms},
        {dh::OnceStepKind::Key, (dh::KeyId)'3', 0},
    };
    CHECK(steps == expected);
    CHECK_EQ((unsigned)dh::kFixedPeriodKey, 0xBEu);
    CHECK_EQ(dh::kOnceWaitBeforeKey1Ms, 200);
    CHECK_EQ(dh::kOnceWaitBeforeKey2Ms, 300);
}

TEST(once_steps_use_configured_keys) {
    dh::Config cfg;
    cfg.onceKey1 = 'A';
    cfg.onceKey2 = 0x20;
    const auto steps = dh::buildOnceSteps(cfg);
    CHECK_EQ(steps.size(), (size_t)5);
    CHECK_EQ(steps[2].key, (dh::KeyId)'A');
    CHECK_EQ(steps[4].key, (dh::KeyId)0x20);
    CHECK_EQ(steps[0].key, dh::kFixedPeriodKey);
    CHECK_EQ(steps[1].waitMs, 200);
    CHECK_EQ(steps[3].waitMs, 300);
}

TEST(hold_actions_press_s_then_x_and_release_x_then_s) {
    const dh::HoldActions hold = dh::buildHoldActions();
    CHECK_EQ(hold.press[0], (dh::KeyId)'S');
    CHECK_EQ(hold.press[1], (dh::KeyId)'X');
    CHECK_EQ(hold.release[0], (dh::KeyId)'X');
    CHECK_EQ(hold.release[1], (dh::KeyId)'S');
}
