#pragma once

// Shared touch wake gesture state machine for all PDA OS profiles.
// Kept independent of LVGL, display drivers and board-specific touch APIs.
#include <stdint.h>

namespace pda {
namespace common {

class TouchWakeGate
{
  public:
    static constexpr uint32_t kMinTapMs = 35;
    static constexpr uint32_t kMaxTapMs = 250;
    static constexpr uint32_t kQuietMs = 300;
    static constexpr uint32_t kReleaseMs = 40;
    static constexpr int32_t kMaxMovePx = 14;

    void reset(void) { state = State::Idle; }

    // Returns true exactly once after a stable release of a short single tap.
    // Multi-touch, long press and excessive movement reject the whole gesture.
    bool sample(uint32_t now, uint8_t fingers, int32_t x = 0, int32_t y = 0)
    {
        if (state == State::Waking)
            return false;
        if (state == State::Rejected) {
            if (fingers == 0) {
                state = State::Quiet;
                quietFrom = now;
            }
            return false;
        }
        if (state == State::Quiet) {
            if (fingers) {
                quietFrom = now;
                return false;
            }
            if (now - quietFrom < kQuietMs)
                return false;
            state = State::Idle;
        }
        if (state == State::ReleasePending) {
            if (fingers) {
                state = State::Rejected;
                return false;
            }
            if (now - releaseFrom >= kReleaseMs) {
                state = State::Waking;
                return true;
            }
            return false;
        }
        if (fingers > 1) {
            state = State::Rejected;
            return false;
        }
        if (state == State::Idle) {
            if (fingers == 1) {
                state = State::Candidate;
                start = now;
                startX = x;
                startY = y;
            }
            return false;
        }
        if (fingers == 1) {
            const int32_t dx = x > startX ? x - startX : startX - x;
            const int32_t dy = y > startY ? y - startY : startY - y;
            if (now - start > kMaxTapMs || dx > kMaxMovePx || dy > kMaxMovePx)
                state = State::Rejected;
            return false;
        }
        const uint32_t elapsed = now - start;
        if (elapsed >= kMinTapMs && elapsed <= kMaxTapMs) {
            state = State::ReleasePending;
            releaseFrom = now;
            return false;
        }
        state = State::Quiet;
        quietFrom = now;
        return false;
    }

  private:
    enum class State : uint8_t { Idle, Candidate, ReleasePending, Rejected, Quiet, Waking };
    State state = State::Idle;
    uint32_t start = 0;
    uint32_t quietFrom = 0;
    uint32_t releaseFrom = 0;
    int32_t startX = 0;
    int32_t startY = 0;
};

} // namespace common
} // namespace pda
