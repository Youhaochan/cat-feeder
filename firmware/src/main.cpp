#include <Arduino.h>
#include <Preferences.h>
#include <time.h>
#include "encoder.h"
#include "motor.h"
#include "pins.h"
#include "feed_schedule.h"
#include "lan_control.h"
#include "motor_settings.h"

namespace {
Motor motor;
Encoder encoder;
FeedSession session;
FeedSchedule schedule;
FeedHistory history;
Preferences storage;
bool motorReady = false;
bool encoderReady = false;
bool storageReady = false;
bool historySaved = true;
bool clockReady = false;
bool stoppedThisLoop = false;
bool feedForward = false;
uint8_t feedTurns = FeedSession::kDefaultTurns;
uint32_t feedStartedAt = 0;
uint32_t checkedMinute = 0;
const char* lastResult = "idle";

// PWM占空比0～255用于调速；峰值限流由DRV8871的ILIM电阻设置。
using MotorSettings::kDutyMax;
using MotorSettings::kDutyMin;
using MotorSettings::kDutyStep;
uint8_t duty = 180;
// 按钮消抖时间。
constexpr uint32_t kDebounceMs = 30;

// 按钮消抖状态：内部上拉，未按下为高电平，按下为低电平。
bool lastRawButton = HIGH;
bool stableButton = HIGH;
uint32_t lastButtonChangeAt = 0;

bool buttonHeld() { return stableButton == LOW || digitalRead(BUTTON_PIN) == LOW; }


uint32_t clockTime() {
    const time_t now = time(nullptr);
    constexpr time_t kEarliestTime = 1704067200; // 2024-01-01 UTC
    return now >= kEarliestTime ? static_cast<uint32_t>(now) : 0;
}

void loadFeedingState() {
    storageReady = storage.begin("catfeeder", false);
    if (!storageReady) {
        historySaved = false;
        Serial.println("Feeding storage unavailable");
        return;
    }
    const uint8_t savedTurns = storage.getUChar("feed-turns", FeedSession::kDefaultTurns);
    if (FeedSession::validTurns(savedTurns)) feedTurns = savedTurns;
    feedForward = storage.getBool("feed-forward", false);
    const auto legacy = FeedSchedule::fromLegacy(storage.getUInt("schedule", FeedSchedule::kDefaultMinute));
    schedule.settings = legacy;
    if (storage.isKey("schedule-v2")) {
        FeedSchedule::Settings saved;
        if (storage.getBytes("schedule-v2", &saved, sizeof(saved)) == sizeof(saved) && saved.valid()) {
            schedule.settings = saved;
        } else {
            schedule.settings.enabled = false;
            Serial.println("Could not read feeding schedule");
        }
    }
    const uint32_t legacyDay = storage.getUInt("schedule-day", 0);
    const uint64_t legacySlot = legacyDay ? FeedSchedule::slot(legacyDay, legacy.minutes[0]) : 0;
    schedule.lastHandledSlot = storage.getULong64("schedule-slot", legacySlot);
    if (storage.isKey("history-v3")) {
        historySaved = storage.getBytes("history-v3", &history, sizeof(history)) == sizeof(history);
    } else if (storage.isKey("history-v2")) {
        EncoderFeedHistoryV2 oldHistory{};
        historySaved = storage.getBytes("history-v2", &oldHistory, sizeof(oldHistory)) == sizeof(oldHistory);
        if (historySaved) history = oldHistory.upgrade();
    } else if (storage.isKey("history-v1")) {
        TimedFeedHistory oldHistory{};
        historySaved = storage.getBytes("history-v1", &oldHistory, sizeof(oldHistory)) == sizeof(oldHistory);
        if (historySaved) history = oldHistory.upgrade();
    }
    if (!historySaved) {
        history = FeedHistory{};
        Serial.println("Could not read feeding history");
    }
}

void printHelp() {
    Serial.println("\nESP32-S3-CAM + DRV8871 (GPIO1 IN1 / GPIO42 IN2 / GPIO14 button)");
    Serial.println("Firmware: CatFeeder LAN+CAM v4 encoder + daily schedule");
    Serial.println("button : hold to run, release to stop; press during a feed to stop");
    Serial.println("t : toggle start/stop (for testing without the button)");
    Serial.println("s : stop immediately");
    Serial.println("k : increase PWM duty by 16 (max 255)");
    Serial.println("l : decrease PWM duty by 16 (min 32)");
    Serial.println("h : show this help");
    Serial.println("w : show Wi-Fi status and phone URL");
    Serial.println("Boot state: STOPPED, hold the button to run.");
    Serial.printf("Target: %u output turns per feed, %lu counts per turn\n",
                  static_cast<unsigned>(feedTurns), static_cast<unsigned long>(FeedSession::kCountsPerTurn));
    Serial.printf("PWM duty: %u / 255\n", static_cast<unsigned>(duty));
}

void startMotor(FeedSource source) {
    if (session.active()) { lastResult = "motor_busy"; return; }
    bool direction = feedForward;
    if (!encoderReady || !encoder.rebase()) { lastResult = "encoder_fault"; return; }
    feedStartedAt = clockTime();
    if (!motor.start(direction, duty)) { lastResult = "motor_unavailable"; return; }
    session.start(millis(), source, direction, feedTurns);
    lastResult = "feed_started";
    Serial.printf("RUNNING: %s, target=%lu counts\n", direction ? "FORWARD" : "REVERSE",
                  static_cast<unsigned long>(session.targetCounts()));
}

void stopMotor(FeedOutcome outcome = FeedOutcome::Stopped) {
    motor.stop();
    const uint32_t stoppedAt = millis();
    if (outcome != FeedOutcome::Completed) {
        stoppedThisLoop = true;
        LanControl::cancelPending();
    }
    if (!session.active()) return;
    history.add({feedStartedAt, session.elapsed(stoppedAt), session.counts(), session.source(), outcome,
                 session.reversals(), session.stalls()});
    session.stop();
    historySaved = storageReady && storage.putBytes("history-v3", &history, sizeof(history)) == sizeof(history);
    if (!historySaved) Serial.println("Could not save feeding history");
    switch (outcome) {
    case FeedOutcome::Stopped: lastResult = "stop_requested"; break;
    case FeedOutcome::Completed: lastResult = "turns_completed"; break;
    case FeedOutcome::Stalled: lastResult = "stall_failed"; break;
    case FeedOutcome::Timeout: lastResult = "feed_timeout"; break;
    case FeedOutcome::EncoderFault: lastResult = "encoder_fault"; break;
    case FeedOutcome::MotorFault: lastResult = "motor_unavailable"; break;
    }
    Serial.printf("STOPPED: %s, counts=%lu, stalls=%u, reversals=%u\n", lastResult,
                  static_cast<unsigned long>(session.counts()), static_cast<unsigned>(session.stalls()),
                  static_cast<unsigned>(session.reversals()));
}

void updateFeeding() {
    if (!session.active()) return;
    int32_t delta;
    if (!encoder.readDelta(delta)) {
        stopMotor(FeedOutcome::EncoderFault);
        return;
    }
    switch (session.update(millis(), delta)) {
    case FeedSession::Step::Continue: break;
    case FeedSession::Step::PauseForReverse:
        motor.stop();
        lastResult = "stall_reversing";
        break;
    case FeedSession::Step::Reverse: {
        const bool nextDirection = !session.forward();
        // Publish the new direction to NVS only while both bridge outputs are off.
        if (storageReady && storage.putBool("feed-forward", nextDirection) != sizeof(bool))
            Serial.println("Could not save feeding direction");
        if (!encoder.rebase()) {
            stopMotor(FeedOutcome::EncoderFault);
        } else if (!motor.start(nextDirection, duty)) {
            stopMotor(FeedOutcome::MotorFault);
        } else {
            feedForward = nextDirection;
            session.resumed(millis());
            lastResult = "feed_reversed";
        }
        break;
    }
    case FeedSession::Step::Complete: stopMotor(FeedOutcome::Completed); break;
    case FeedSession::Step::Stalled: stopMotor(FeedOutcome::Stalled); break;
    case FeedSession::Step::Timeout: stopMotor(FeedOutcome::Timeout); break;
    case FeedSession::Step::EncoderFault: stopMotor(FeedOutcome::EncoderFault); break;
    }
}

void handlePanel() {
    const bool raw = digitalRead(BUTTON_PIN);
    const uint32_t now = millis();

    if (raw != lastRawButton) {
        lastRawButton = raw;
        lastButtonChangeAt = now;
    }
    if (now - lastButtonChangeAt < kDebounceMs || raw == stableButton) {
        return;
    }

    stableButton = raw;
    if (stableButton == LOW) {
        Serial.println("[button] PRESSED");
        if (session.active()) {
            stopMotor();
        } else {
            startMotor(FeedSource::Button);
        }
    } else {
        Serial.println("[button] RELEASED");
        if (session.source() == FeedSource::Button) stopMotor();
    }
}

void handleCommand(char command) {
    switch (command) {
    case 't':
        if (session.active()) stopMotor();
        else if (!buttonHeld()) startMotor(FeedSource::Serial);
        break;
    case 's':
        stopMotor();
        break;
    case 'k':
    case 'l': {
        int next = static_cast<int>(duty) +
                   (command == 'k' ? kDutyStep : -kDutyStep);
        if (next > kDutyMax) next = kDutyMax;
        if (next < kDutyMin) next = kDutyMin;
        duty = static_cast<uint8_t>(next);
        motor.setDuty(duty);
        Serial.printf("PWM duty: %u / 255\n", static_cast<unsigned>(duty));
        break;
    }
    case 'h':
    case '?':
        printHelp();
        LanControl::printStatus();
        break;
    case 'w':
        LanControl::printStatus();
        break;
    case '\r':
    case '\n':
    case ' ':
    case '\t':
        break;
    default:
        Serial.println("Unknown command. Send h for help.");
        break;
    }
}

void checkSchedule() {
    const time_t now = clockTime();
    clockReady = now != 0;
    if (!clockReady || !schedule.settings.enabled || now / 60 == checkedMinute) return;
    checkedMinute = now / 60;
    constexpr time_t kBeijingOffset = 8 * 3600;
    const time_t localTime = now + kBeijingOffset;
    tm local{};
    if (!gmtime_r(&localTime, &local)) return;
    const uint32_t day = (local.tm_year + 1900) * 10000 + (local.tm_mon + 1) * 100 + local.tm_mday;
    if (!schedule.takeDue(day, local.tm_hour * 60 + local.tm_min)) return;
    if (stoppedThisLoop || session.active() || buttonHeld() || !motorReady || !encoderReady) {
        lastResult = "schedule_skipped";
        return;
    }
    // Claim this local minute before powering the motor so a reboot cannot repeat it.
    if (!storageReady || storage.putULong64("schedule-slot", schedule.lastHandledSlot) != sizeof(schedule.lastHandledSlot)) {
        lastResult = "schedule_save_failed";
        return;
    }
    if (!buttonHeld()) startMotor(FeedSource::Scheduled);
}

void handleLanCommand(const LanControl::Command& command) {
    switch (command.type) {
    case LanControl::CommandType::Feed:
        if (buttonHeld()) lastResult = "button_held";
        else startMotor(FeedSource::Web);
        break;
    case LanControl::CommandType::SetDuty:
        duty = static_cast<uint8_t>(command.value);
        motor.setDuty(duty);
        lastResult = "duty_set";
        Serial.printf("WEB PWM duty: %u / 255\n", static_cast<unsigned>(duty));
        break;
    case LanControl::CommandType::SetSchedule:
        if (session.active() || buttonHeld()) {
            lastResult = "motor_busy";
        } else if (command.value && schedule.settings.count > 1) {
            lastResult = "schedule_conflict";
        } else if (!storageReady || storage.putBytes("schedule-v2", &command.schedule, sizeof(command.schedule)) != sizeof(command.schedule)) {
            lastResult = "schedule_save_failed";
        } else {
            schedule.settings = command.schedule;
            checkedMinute = 0;
            lastResult = "schedule_set";
        }
        break;
    case LanControl::CommandType::SetTurns:
        if (session.active() || buttonHeld()) {
            lastResult = "motor_busy";
        } else if (!FeedSession::validTurns(command.value) || !storageReady ||
                   storage.putUChar("feed-turns", static_cast<uint8_t>(command.value)) != sizeof(feedTurns)) {
            lastResult = "turns_save_failed";
        } else {
            feedTurns = static_cast<uint8_t>(command.value);
            lastResult = "turns_set";
        }
        break;
    }
}
}

void setup() {
    pinMode(BUTTON_PIN, INPUT_PULLUP);
    // 以当前按钮电平作为初始状态，避免上电时被误判成一次按下。
    lastRawButton = digitalRead(BUTTON_PIN);
    stableButton = lastRawButton;
    lastButtonChangeAt = millis();

    // 先让电机保持停止，再打开串口；不等待电脑连接串口。
    motorReady = motor.begin();
    encoderReady = encoder.begin();
    Serial.begin(115200);
    loadFeedingState();
    printHelp();
    if (!motorReady) {
        Serial.println("ERROR: PWM initialization failed; motor remains disabled.");
    }
    if (!encoderReady) Serial.println("ERROR: Encoder initialization failed; feeding disabled.");
    LanControl::begin();
}

void loop() {
    stoppedThisLoop = false;
    handlePanel();

    // 投喂期间每轮至多处理一条串口命令，避免长时间推迟编码器采样。
    const uint8_t serialLimit = session.active() ? 1 : 16;
    for (uint8_t count = 0; count < serialLimit && Serial.available() > 0; ++count) {
        handleCommand(static_cast<char>(Serial.read()));
        if (session.active()) break;
    }

    const uint32_t now = millis();
    LanControl::update({motorReady, encoderReady, session.active(), session.recovering(), session.active() ? session.forward() : feedForward,
                        buttonHeld(), duty, feedTurns, session.reversals(), session.stalls(), session.counts(),
                        session.remainingSafetyMs(now), now, lastResult, clockReady, storageReady, historySaved,
                        schedule.settings, history});
    const auto stop = LanControl::takeStopRequest();
    if (stop == LanControl::StopRequest::User ||
        (stop == LanControl::StopRequest::Disconnected && session.active() && session.source() != FeedSource::Scheduled)) {
        stopMotor();
    } else if (!stoppedThisLoop) {
        LanControl::Command command;
        if (LanControl::takeCommand(command)) handleLanCommand(command);
    }
    updateFeeding();
    checkSchedule();
    delay(1);
}
