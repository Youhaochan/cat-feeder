#pragma once
#include <stdint.h>
#include "encoder.h"

enum class FeedSource : uint8_t { None, Button, Serial, Web, Scheduled };
enum class FeedOutcome : uint8_t { Stopped, Completed, Stalled, Timeout, EncoderFault, MotorFault };

class FeedSession {
public:
    enum class Step { Continue, PauseForReverse, Reverse, Complete, Stalled, Timeout, EncoderFault };

    // 11 Hall cycles per motor revolution, 4 edges per cycle, 500:1 reduction.
    // Replace with the measured counts per output revolution after calibration.
    static constexpr uint32_t kCountsPerTurn = 11 * 4 * 500;
    static constexpr uint8_t kDefaultTurns = 3;
    static constexpr uint8_t kMaxTurns = 10;
    static constexpr uint8_t kMaxReversals = 3;
    static constexpr uint32_t kStallMs = 1000;
    static constexpr uint32_t kReversePauseMs = 300;
    static constexpr uint32_t kSafetyMsPerTurn = 60000;

    static bool validTurns(uint32_t turns) { return turns >= 1 && turns <= kMaxTurns; }

    bool start(uint32_t now, FeedSource source, bool forward, uint8_t turns) {
        if (active() || source == FeedSource::None || !validTurns(turns)) return false;
        *this = FeedSession{};
        source_ = source;
        forward_ = forward;
        targetCounts_ = turns * kCountsPerTurn;
        safetyMs_ = turns * kSafetyMsPerTurn;
        started_ = lastSampleAt_ = lastProgressAt_ = now;
        return true;
    }

    Step update(uint32_t now, int32_t delta) {
        if (!active()) return Step::Continue;
        if (now - lastSampleAt_ > Encoder::kMaxSampleGapMs) return Step::EncoderFault;
        lastSampleAt_ = now;
        legPosition_ += delta;
        if (!forwardCountSign_ && (legPosition_ >= kProgressCounts || legPosition_ <= -kProgressCounts)) {
            const int8_t sign = legPosition_ > 0 ? 1 : -1;
            forwardCountSign_ = forward_ ? sign : -sign;
        }
        if (counts() >= targetCounts_) return Step::Complete;
        if (elapsed(now) >= safetyMs_) return Step::Timeout;
        if (recovering_) {
            return now - pausedAt_ >= kReversePauseMs ? Step::Reverse : Step::Continue;
        }

        // Require continued net progress so back-and-forth vibration cannot reset the timer.
        const int32_t progress = legProgress();
        if (progress >= progressMark_ + kProgressCounts) {
            progressMark_ = progress;
            lastProgressAt_ = now;
        }
        if (now - lastProgressAt_ < kStallMs) return Step::Continue;
        ++stalls_;
        if (reversals_ >= kMaxReversals) return Step::Stalled;
        recovering_ = true;
        pausedAt_ = now;
        return Step::PauseForReverse;
    }

    // Called once the other direction is physically started, after the pause.
    void resumed(uint32_t now) {
        priorCounts_ = counts();
        legPosition_ = progressMark_ = 0;
        forward_ = !forward_;
        ++reversals_;
        recovering_ = false;
        lastSampleAt_ = lastProgressAt_ = now;
    }

    void stop() { source_ = FeedSource::None; }
    bool active() const { return source_ != FeedSource::None; }
    bool recovering() const { return active() && recovering_; }
    bool forward() const { return forward_; }
    FeedSource source() const { return source_; }
    uint8_t reversals() const { return reversals_; }
    uint8_t stalls() const { return stalls_; }
    uint32_t counts() const { return priorCounts_ + static_cast<uint32_t>(legProgress()); }
    uint32_t targetCounts() const { return targetCounts_; }
    uint32_t elapsed(uint32_t now) const { return now - started_; }
    uint32_t remainingSafetyMs(uint32_t now) const {
        return active() && elapsed(now) < safetyMs_ ? safetyMs_ - elapsed(now) : 0;
    }

private:
    int32_t legProgress() const {
        const int32_t position = legPosition_ * (forward_ ? forwardCountSign_ : -forwardCountSign_);
        return position > 0 ? position : 0;
    }

    static constexpr int32_t kProgressCounts = 16;
    uint32_t started_ = 0;
    uint32_t lastSampleAt_ = 0;
    uint32_t lastProgressAt_ = 0;
    uint32_t pausedAt_ = 0;
    uint32_t safetyMs_ = 0;
    uint32_t targetCounts_ = 0;
    uint32_t priorCounts_ = 0;
    int32_t legPosition_ = 0;
    int32_t progressMark_ = 0;
    int8_t forwardCountSign_ = 0;
    FeedSource source_ = FeedSource::None;
    bool forward_ = false;
    bool recovering_ = false;
    uint8_t reversals_ = 0;
    uint8_t stalls_ = 0;
};
