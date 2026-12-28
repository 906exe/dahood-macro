#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "macro_core.h"

namespace dh {

class IInputSink {
public:
    virtual ~IInputSink() = default;
    virtual void keyDown(KeyId key) = 0;
    virtual void keyUp(KeyId key) = 0;
};

// Machine à états déterministe, sans thread ni Win32 : l'horloge et le puits
// d'entrée sont injectés, ce qui rend le comportement testable au tour près.
class MacroEngine {
public:
    MacroEngine(IInputSink& sink, const Config& cfg);

    const Config& config() const;
    void setConfig(const Config& cfg); // releaseAll() puis adopte cfg + rebuild steps

    bool enabled() const;
    void setEnabled(bool enabled); // false => releaseAll()

    void onKeyDown(KeyId key, uint64_t nowMs);
    void onKeyUp(KeyId key);
    void tick(uint64_t nowMs);
    void releaseAll(); // stoppe once + hold, remet les fronts à zéro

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
