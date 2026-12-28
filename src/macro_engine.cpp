#include "macro_engine.h"

namespace dh {

MacroEngine::MacroEngine(IInputSink& sink, const Config& cfg)
    : sink_(sink), cfg_(cfg), steps_(buildOnceSteps(cfg)) {}

const Config& MacroEngine::config() const {
    return cfg_;
}

void MacroEngine::setConfig(const Config& cfg) {
    releaseAll();
    cfg_ = cfg;
    steps_ = buildOnceSteps(cfg_);
}

bool MacroEngine::enabled() const {
    return enabled_;
}

void MacroEngine::setEnabled(bool enabled) {
    if (!enabled) {
        releaseAll();
    }
    enabled_ = enabled;
}

void MacroEngine::onKeyDown(KeyId key, uint64_t nowMs) {
    // Les fronts sont suivis même désactivé, pour qu'une touche maintenue
    // pendant la pause ne déclenche rien à la reprise.
    if (key == cfg_.triggerOnce && !onceHeld_) {
        onceHeld_ = true;
        if (enabled_ && !onceActive_) {
            onceActive_ = true;
            onceIndex_ = 0;
            onceWakeAt_ = nowMs;
            advanceOnce(nowMs);
        }
    }
    if (key == cfg_.triggerHold && !holdHeld_) {
        holdHeld_ = true;
        if (enabled_ && !holdActive_) {
            holdActive_ = true;
            sink_.keyDown(kHoldKey1);
            sink_.keyDown(kHoldKey2);
        }
    }
}

void MacroEngine::onKeyUp(KeyId key) {
    if (key == cfg_.triggerOnce) {
        onceHeld_ = false;
    }
    if (key == cfg_.triggerHold) {
        holdHeld_ = false;
        stopHold();
    }
}

void MacroEngine::tick(uint64_t nowMs) {
    if (onceActive_ && nowMs >= onceWakeAt_) {
        advanceOnce(nowMs);
    }
}

void MacroEngine::releaseAll() {
    stopHold();
    onceActive_ = false;
    onceIndex_ = 0;
    onceWakeAt_ = 0;
    onceHeld_ = false;
    holdHeld_ = false;
}

bool MacroEngine::isOnceRunning() const {
    return onceActive_;
}

bool MacroEngine::isHolding() const {
    return holdActive_;
}

void MacroEngine::advanceOnce(uint64_t nowMs) {
    while (onceActive_) {
        if (onceIndex_ >= steps_.size()) {
            onceActive_ = false;
            onceIndex_ = 0;
            return;
        }
        const OnceStep& step = steps_[onceIndex_];
        if (step.kind == OnceStepKind::Wait) {
            onceWakeAt_ = nowMs + static_cast<uint64_t>(step.waitMs);
            ++onceIndex_;
            return;
        }
        sink_.keyDown(step.key);
        sink_.keyUp(step.key);
        ++onceIndex_;
    }
}

void MacroEngine::stopHold() {
    if (!holdActive_) {
        return;
    }
    holdActive_ = false;
    sink_.keyUp(kHoldKey2);
    sink_.keyUp(kHoldKey1);
}

} // namespace dh
