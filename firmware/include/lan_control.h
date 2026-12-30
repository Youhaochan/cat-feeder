#pragma once
#include <stdint.h>
#include "feed_history.h"
#include "feed_schedule.h"

namespace LanControl {
enum class CommandType : uint8_t { Feed, SetDuty, SetSchedule, SetTurns };
enum class StopRequest : uint8_t { None, User, Disconnected };
struct Command {
    CommandType type;
    uint32_t value; // PWM, turns, or nonzero for legacy single-time requests.
    uint32_t receivedAt;
    uint32_t connectionGeneration;
    FeedSchedule::Settings schedule;
};
struct Status {
    bool motorReady;
    bool encoderReady;
    bool running;
    bool recovering;
    bool forward;
    bool buttonHeld;
    uint8_t duty;
    uint8_t feedTurns;
    uint8_t reversals;
    uint8_t stalls;
    uint32_t feedCounts;
    uint32_t remainingMs;
    uint32_t uptimeMs;
    const char* lastResult; // Static string literals only.
    bool clockReady;
    bool storageReady;
    bool historySaved;
    FeedSchedule::Settings schedule;
    FeedHistory history;
};

void begin();
// Safe to call from the serial command handler; never prints passwords.
void printStatus();
// Called only by Arduino loop. HTTP tasks enqueue; never touch the motor.
void update(const Status& status);
bool takeCommand(Command& command);
// Stop takes priority and drops pending commands.
StopRequest takeStopRequest();
void cancelPending();
}
