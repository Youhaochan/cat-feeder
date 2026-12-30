#include "feed_session.h"
#include "feed_schedule.h"
#include "feed_history.h"
#include <assert.h>
#include <initializer_list>
#include <stdio.h>

int main() {
    using Step = FeedSession::Step;
    constexpr uint32_t oneTurn = FeedSession::kCountsPerTurn;
    FeedSession session;
    assert(!session.active() && session.remainingSafetyMs(42) == 0);
    assert(!session.start(0, FeedSource::Web, false, 0));
    assert(!session.start(0, FeedSource::Web, false, FeedSession::kMaxTurns + 1));
    const FeedSource sources[] = {FeedSource::Button, FeedSource::Serial, FeedSource::Web, FeedSource::Scheduled};
    for (auto source : sources) {
        assert(session.start(0, source, false, 3));
        assert(session.source() == source && session.targetCounts() == 66000);
        assert(!session.start(50, FeedSource::Web, true, 1));
        // A 16-bit counter wraps twice before the 66,000-count target.
        int16_t raw = 0;
        for (uint32_t counts = 1000; counts <= session.targetCounts(); counts += 1000) {
            const int16_t next = -static_cast<int16_t>(counts % Encoder::kCounterLimit);
            const auto expected = counts == session.targetCounts() ? Step::Complete : Step::Continue;
            assert(session.update(counts / 10, Encoder::countDelta(raw, next)) == expected);
            assert(session.counts() == counts);
            raw = next;
        }
        session.stop();
        assert(!session.active() && session.source() == FeedSource::None);
    }
    assert(Encoder::countDelta(29999, 0) == 1 && Encoder::countDelta(-29999, 0) == -1);
    assert(Encoder::countDelta(29990, 12) == 22 && Encoder::countDelta(-29990, -12) == -22);
    assert(Encoder::countDelta(15, -15) == -30);

    assert(session.start(0, FeedSource::Scheduled, false, 3));
    assert(session.update(100, oneTurn / 2) == Step::Continue);
    assert(session.update(200, oneTurn / 2) == Step::Continue && session.counts() == oneTurn);
    for (uint32_t now = 300; now < 1200; now += 100)
        assert(session.update(now, 0) == Step::Continue);
    assert(session.update(1200, 0) == Step::PauseForReverse && session.recovering());
    assert(!session.forward() && session.reversals() == 0 && session.stalls() == 1);
    assert(session.update(1350, 0) == Step::Continue);
    assert(session.update(1500, 0) == Step::Reverse);
    session.resumed(1500);
    assert(session.forward() && session.reversals() == 1 && session.stalls() == 1 && session.counts() == oneTurn);
    assert(session.update(1600, -static_cast<int32_t>(oneTurn / 2)) == Step::Continue);
    // Backlash in the opposite direction reduces net travel for this leg.
    assert(session.update(1700, 50) == Step::Continue && session.counts() == oneTurn * 3 / 2 - 50);
    for (uint32_t now = 1800; now < 2600; now += 100)
        assert(session.update(now, 0) == Step::Continue);
    assert(session.update(2600, 0) == Step::PauseForReverse);
    assert(session.update(2750, 0) == Step::Continue);
    assert(session.update(2900, 0) == Step::Reverse);
    session.resumed(2900);
    assert(!session.forward() && session.reversals() == 2 && session.stalls() == 2);
    for (uint32_t now = 3000; now <= 3200; now += 100)
        assert(session.update(now, oneTurn / 2) == Step::Continue);
    assert(session.update(3300, 50) == Step::Complete && session.counts() == 3 * oneTurn);
    session.stop();

    assert(session.start(0, FeedSource::Web, true, 1));
    uint32_t now = 0;
    for (uint8_t flips = 0; flips < FeedSession::kMaxReversals; ++flips) {
        for (uint8_t i = 0; i < 9; ++i) assert(session.update(now += 100, 0) == Step::Continue);
        assert(session.update(now += 100, 0) == Step::PauseForReverse);
        assert(session.update(now += 150, 0) == Step::Continue);
        assert(session.update(now += 150, 0) == Step::Reverse);
        session.resumed(now);
    }
    for (uint8_t i = 0; i < 9; ++i) assert(session.update(now += 100, 0) == Step::Continue);
    assert(session.update(now += 100, 0) == Step::Stalled && session.counts() == 0);
    assert(session.reversals() == FeedSession::kMaxReversals && session.stalls() == FeedSession::kMaxReversals + 1);
    session.stop();

    assert(session.start(0, FeedSource::Web, false, 1));
    for (uint32_t now = 100; now < FeedSession::kStallMs; now += 100)
        assert(session.update(now, 0) == Step::Continue);
    assert(session.update(FeedSession::kStallMs, 0) == Step::PauseForReverse);
    session.stop();
    assert(session.stalls() == 1 && session.reversals() == 0);

    assert(session.start(UINT32_MAX - 49, FeedSource::Serial, false, 1));
    assert(session.update(50, 20) == Step::Continue && session.elapsed(50) == 100);
    assert(session.update(301, 20) == Step::EncoderFault);
    session.stop();
    assert(session.start(0, FeedSource::Serial, false, 1));
    for (uint32_t now = 100; now < FeedSession::kSafetyMsPerTurn; now += 100)
        assert(session.update(now, 20) == Step::Continue);
    assert(session.update(FeedSession::kSafetyMsPerTurn, 20) == Step::Timeout);
    session.stop();

    FeedSchedule schedule;
    schedule.settings = FeedSchedule::fromLegacy(480);
    assert(schedule.settings.valid() && schedule.settings.count == 1 && !schedule.settings.enabled);
    assert(!schedule.takeDue(20261124, 480));
    schedule.settings = FeedSchedule::fromLegacy(1440 + 480);
    assert(schedule.settings.valid() && schedule.settings.count == 1 && schedule.settings.enabled);
    assert(schedule.settings.addMinute(1080) && schedule.settings.addMinute(0));
    assert(!schedule.settings.addMinute(480));
    assert(!schedule.takeDue(0, 480));
    assert(schedule.takeDue(20261124, 0));
    assert(!schedule.takeDue(20261124, 479) && !schedule.takeDue(20261124, 481));
    assert(schedule.takeDue(20261124, 480) && !schedule.takeDue(20261124, 480));
    assert(!schedule.takeDue(20261123, 480));
    FeedSchedule rebooted;
    rebooted.lastHandledSlot = schedule.lastHandledSlot;
    rebooted.settings = schedule.settings;
    assert(!rebooted.takeDue(20261124, 480));
    assert(rebooted.takeDue(20261124, 1080));
    assert(!rebooted.takeDue(20261124, 480) && !rebooted.takeDue(20261124, 1080));
    assert(rebooted.takeDue(20261125, 0) && rebooted.takeDue(20261125, 480));

    FeedSchedule::Settings settings;
    assert(FeedSchedule::parseMinutes("1080-0-1439-485", settings));
    assert(settings.valid() && settings.count == 4);
    assert(settings.minutes[0] == 0 && settings.minutes[1] == 485 && settings.minutes[3] == 1439);
    assert(!FeedSchedule::parseMinutes("1440", settings));
    assert(!FeedSchedule::parseMinutes("485", settings));
    settings = {};
    assert(FeedSchedule::parseMinutes("0-1-2-3-4-5-6-7", settings) && settings.count == FeedSchedule::kMaxTimes);
    assert(!settings.addMinute(8));
    for (const char* malformed : {"0-1-2-3-4-5-6-7-8", "0--1", "-1", "1-", "1%2C2", "3.1", "1-1"}) {
        settings = {};
        assert(!FeedSchedule::parseMinutes(malformed, settings));
    }
    settings = {};
    assert(FeedSchedule::parseMinutes("", settings) && settings.valid());
    settings.enabled = true;
    assert(!settings.valid());

    TimedFeedHistory oldHistory{};
    for (uint32_t i = 1; i <= 27; ++i) {
        oldHistory.records[(i - 1) % FeedHistory::kCapacity] = {i, 10000, FeedSource::Scheduled, i != 27};
    }
    oldHistory.total = 27;
    FeedHistory history = oldHistory.upgrade();
    assert(history.total == 27 && history.size() == 20);
    assert(history.newest(0).time == 27 && history.newest(0).outcome == FeedOutcome::Stopped);
    assert(history.newest(19).time == 8 && history.newest(19).outcome == FeedOutcome::Completed);
    assert(history.newest(0).counts == FeedRecord::kUnknownCounts);
    assert(history.newest(0).stalls == FeedRecord::kUnknownStalls && history.totalStalls == 0);
    history.add({0, 1200, 22000, FeedSource::Button, FeedOutcome::Stalled, 3, 4});
    assert(history.total == 28 && history.newest(0).time == 0 && history.newest(0).reversals == 3);
    assert(history.newest(0).counts == 22000 && history.newest(0).outcome == FeedOutcome::Stalled);
    assert(history.newest(0).stalls == 4 && history.totalStalls == 4);
    for (uint8_t i = 0; i < FeedHistory::kCapacity; ++i)
        history.add({i + 100U, 1200, 22000, FeedSource::Scheduled, FeedOutcome::Completed, 0, 0});
    assert(history.totalStalls == 4 && history.newest(19).stalls == 0);

    EncoderFeedHistoryV2 oldEncoderHistory{};
    oldEncoderHistory.total = 1;
    oldEncoderHistory.records[0] = {10, 1200, 22000, FeedSource::Button, FeedOutcome::Stalled, 3};
    const auto migrated = oldEncoderHistory.upgrade();
    assert(migrated.total == 1 && migrated.newest(0).counts == 22000 && migrated.newest(0).reversals == 3);
    assert(migrated.newest(0).stalls == FeedRecord::kUnknownStalls && migrated.totalStalls == 0);
    puts("PASS: encoder wrap, fixed turns, stall/reversal, safety timer, schedules and history migration");
}
