#include "test_framework.h"
#include "../src/macro_engine.h"

#include <cstdio>
#include <string>
#include <utility>
#include <vector>

struct Event {
    bool down;
    dh::KeyId key;
};

class FakeSink : public dh::IInputSink {
public:
    void keyDown(dh::KeyId key) override { events.push_back({true, key}); }
    void keyUp(dh::KeyId key) override { events.push_back({false, key}); }
    std::vector<Event> take() {
        std::vector<Event> out;
        out.swap(events);
        return out;
    }
    std::vector<Event> events;
};

static std::string keyStr(dh::KeyId key) {
    if (key == dh::kFixedPeriodKey) {
        return ".";
    }
    if (key >= 0x20 && key < 0x7F) {
        return std::string(1, static_cast<char>(key));
    }
    char buf[16];
    std::snprintf(buf, sizeof(buf), "0x%02X", static_cast<unsigned>(key));
    return std::string(buf);
}

static std::string show(const std::vector<Event>& events) {
    std::string out;
    for (const Event& ev : events) {
        if (!out.empty()) {
            out += ' ';
        }
        out += ev.down ? '+' : '-';
        out += keyStr(ev.key);
    }
    return out;
}

TEST(once_fires_dot_then_waits_200_then_key1_then_waits_300_then_key2) {
    FakeSink sink;
    dh::MacroEngine e(sink, dh::Config{});
    e.onKeyDown('C', 0);
    CHECK_EQ(show(sink.take()), std::string("+. -."));
    CHECK(e.isOnceRunning());
    e.tick(199);
    CHECK_EQ(show(sink.take()), std::string(""));
    e.tick(200);
    CHECK_EQ(show(sink.take()), std::string("+6 -6"));
    e.tick(499);
    CHECK_EQ(show(sink.take()), std::string(""));
    e.tick(500);
    CHECK_EQ(show(sink.take()), std::string("+3 -3"));
    CHECK(!e.isOnceRunning());
}

TEST(once_ignores_auto_repeat_until_trigger_released) {
    FakeSink sink;
    dh::MacroEngine e(sink, dh::Config{});
    e.onKeyDown('C', 0);
    e.tick(200);
    e.tick(500);
    sink.take();
    e.onKeyDown('C', 500); // auto-repeat tant que C est tenu
    CHECK_EQ(show(sink.take()), std::string(""));
    CHECK(!e.isOnceRunning());
    e.onKeyUp('C');
    e.onKeyDown('C', 600);
    CHECK_EQ(show(sink.take()), std::string("+. -."));
    CHECK(e.isOnceRunning());
}

TEST(once_ignores_new_press_while_sequence_running_and_retriggers_after) {
    FakeSink sink;
    dh::MacroEngine e(sink, dh::Config{});
    e.onKeyDown('C', 0);
    e.onKeyUp('C');
    e.onKeyDown('C', 100);
    e.onKeyUp('C');
    CHECK_EQ(show(sink.take()), std::string("+. -."));
    e.tick(200);
    CHECK_EQ(show(sink.take()), std::string("+6 -6"));
    e.tick(500);
    CHECK_EQ(show(sink.take()), std::string("+3 -3"));
    e.onKeyDown('C', 500);
    CHECK_EQ(show(sink.take()), std::string("+. -."));
    CHECK(e.isOnceRunning());
}

TEST(once_uses_configured_trigger_and_keys) {
    FakeSink sink;
    dh::Config cfg;
    cfg.triggerOnce = 'V';
    cfg.onceKey1 = '7';
    cfg.onceKey2 = '4';
    dh::MacroEngine e(sink, cfg);
    e.onKeyDown('C', 0);
    CHECK_EQ(show(sink.take()), std::string(""));
    CHECK(!e.isOnceRunning());
    e.onKeyDown('V', 0);
    CHECK_EQ(show(sink.take()), std::string("+. -."));
    e.tick(200);
    CHECK_EQ(show(sink.take()), std::string("+7 -7"));
    e.tick(500);
    CHECK_EQ(show(sink.take()), std::string("+4 -4"));
}

TEST(disabled_engine_ignores_inputs_and_resumes_cleanly) {
    FakeSink sink;
    dh::MacroEngine e(sink, dh::Config{});
    e.setEnabled(false);
    e.onKeyDown('C', 0);
    e.onKeyDown(dh::kMouseX1, 0);
    CHECK_EQ(show(sink.take()), std::string(""));
    e.setEnabled(true); // X1 est encore tenu : ne doit pas démarrer
    CHECK_EQ(show(sink.take()), std::string(""));
    CHECK(!e.isHolding());
    e.onKeyUp(dh::kMouseX1);
    e.onKeyUp('C');
    e.onKeyDown('C', 100);
    CHECK_EQ(show(sink.take()), std::string("+. -."));
}

TEST(release_all_stops_hold_and_cancels_once_without_sticking) {
    FakeSink sink;
    dh::MacroEngine e(sink, dh::Config{});
    e.onKeyDown('C', 0);
    e.tick(200);
    e.onKeyDown(dh::kMouseX1, 250);
    CHECK_EQ(show(sink.take()), std::string("+. -. +6 -6 +S +X"));
    e.releaseAll();
    CHECK_EQ(show(sink.take()), std::string("-X -S"));
    CHECK(!e.isOnceRunning());
    CHECK(!e.isHolding());
    CHECK(e.enabled());
    e.tick(600);
    CHECK_EQ(show(sink.take()), std::string(""));
    e.onKeyUp(dh::kMouseX1);
    CHECK_EQ(show(sink.take()), std::string(""));
    e.setEnabled(false);
    e.onKeyDown(dh::kMouseX1, 500);
    CHECK_EQ(show(sink.take()), std::string(""));
}

TEST(hold_presses_s_then_x_and_releases_x_then_s) {
    FakeSink sink;
    dh::MacroEngine e(sink, dh::Config{});
    e.onKeyDown(dh::kMouseX1, 0);
    CHECK_EQ(show(sink.take()), std::string("+S +X"));
    CHECK(e.isHolding());
    e.onKeyDown(dh::kMouseX1, 100);
    e.tick(1000);
    CHECK_EQ(show(sink.take()), std::string(""));
    e.onKeyUp(dh::kMouseX1);
    CHECK_EQ(show(sink.take()), std::string("-X -S"));
    CHECK(!e.isHolding());
    e.onKeyUp(dh::kMouseX1);
    CHECK_EQ(show(sink.take()), std::string(""));
}

TEST(hold_uses_configured_trigger) {
    FakeSink sink;
    dh::Config cfg;
    cfg.triggerHold = dh::kMouseX2;
    dh::MacroEngine e(sink, cfg);
    e.onKeyDown(dh::kMouseX1, 0);
    CHECK_EQ(show(sink.take()), std::string(""));
    CHECK(!e.isHolding());
    e.onKeyUp(dh::kMouseX1);
    e.onKeyDown(dh::kMouseX2, 10);
    CHECK_EQ(show(sink.take()), std::string("+S +X"));
    e.onKeyUp(dh::kMouseX2);
    CHECK_EQ(show(sink.take()), std::string("-X -S"));
}

TEST(pause_releases_hold_immediately) {
    FakeSink sink;
    dh::MacroEngine e(sink, dh::Config{});
    e.onKeyDown(dh::kMouseX1, 0);
    sink.take();
    e.setEnabled(false);
    CHECK_EQ(show(sink.take()), std::string("-X -S"));
    CHECK(!e.isHolding());
    e.onKeyUp(dh::kMouseX1);
    CHECK_EQ(show(sink.take()), std::string(""));
}

TEST(set_config_while_holding_releases_old_keys_first) {
    FakeSink sink;
    dh::MacroEngine e(sink, dh::Config{});
    e.onKeyDown(dh::kMouseX1, 0);
    sink.take();
    dh::Config cfg;
    cfg.triggerHold = 'G';
    e.setConfig(cfg);
    CHECK_EQ(show(sink.take()), std::string("-X -S"));
    CHECK(!e.isHolding());
    e.onKeyUp(dh::kMouseX1);
    CHECK_EQ(show(sink.take()), std::string(""));
    e.onKeyDown('G', 10);
    CHECK_EQ(show(sink.take()), std::string("+S +X"));
    e.onKeyUp('G');
    CHECK_EQ(show(sink.take()), std::string("-X -S"));
}

TEST(set_config_cancels_running_once) {
    FakeSink sink;
    dh::MacroEngine e(sink, dh::Config{});
    e.onKeyDown('C', 0);
    e.tick(200);
    sink.take();
    dh::Config cfg;
    cfg.onceKey1 = '9';
    e.setConfig(cfg);
    CHECK(!e.isOnceRunning());
    e.tick(600);
    CHECK_EQ(show(sink.take()), std::string(""));
    e.onKeyUp('C');
    e.onKeyDown('C', 500);
    CHECK_EQ(show(sink.take()), std::string("+. -."));
    e.tick(700);
    CHECK_EQ(show(sink.take()), std::string("+9 -9"));
}

TEST(once_and_hold_work_together) {
    FakeSink sink;
    dh::MacroEngine e(sink, dh::Config{});
    e.onKeyDown(dh::kMouseX1, 0);
    e.onKeyDown('C', 10);
    CHECK_EQ(show(sink.take()), std::string("+S +X +. -."));
    e.tick(210);
    CHECK_EQ(show(sink.take()), std::string("+6 -6"));
    e.onKeyUp(dh::kMouseX1);
    CHECK_EQ(show(sink.take()), std::string("-X -S"));
    e.tick(509);
    CHECK_EQ(show(sink.take()), std::string(""));
    e.tick(510);
    CHECK_EQ(show(sink.take()), std::string("+3 -3"));
    CHECK(!e.isOnceRunning());
    CHECK(!e.isHolding());
}
