#pragma once
#include "feed_session.h"

struct FeedRecord {
    static constexpr uint32_t kUnknownCounts = UINT32_MAX;
    static constexpr uint8_t kUnknownStalls = UINT8_MAX;
    uint32_t time; // Unix seconds, or zero before the device clock is synchronized.
    uint32_t durationMs;
    uint32_t counts;
    FeedSource source;
    FeedOutcome outcome;
    uint8_t reversals;
    uint8_t stalls;
};

struct FeedHistory {
    static constexpr uint8_t kCapacity = 20;
    uint32_t total = 0;
    uint32_t totalStalls = 0;
    FeedRecord records[kCapacity]{};

    void add(const FeedRecord& record) {
        records[total % kCapacity] = record;
        if (record.stalls != FeedRecord::kUnknownStalls) totalStalls += record.stalls;
        ++total;
    }
    uint8_t size() const { return total < kCapacity ? total : kCapacity; }
    const FeedRecord& newest(uint8_t index) const {
        return records[(total - 1 - index) % kCapacity];
    }
};

// Encoder history before stall detections and actual reversals were counted separately.
struct EncoderFeedHistoryV2 {
    struct Record {
        uint32_t time;
        uint32_t durationMs;
        uint32_t counts;
        FeedSource source;
        FeedOutcome outcome;
        uint8_t reversals;
    };
    uint32_t total;
    Record records[FeedHistory::kCapacity];

    FeedHistory upgrade() const {
        FeedHistory history;
        history.total = total;
        for (uint8_t i = 0; i < history.size(); ++i) {
            const auto& record = records[i];
            history.records[i] = {record.time, record.durationMs, record.counts, record.source, record.outcome,
                                  record.reversals, FeedRecord::kUnknownStalls};
        }
        return history;
    }
};

// Exact layout of the original timed-feeding history saved in NVS.
struct TimedFeedHistory {
    struct Record {
        uint32_t time;
        uint32_t durationMs;
        FeedSource source;
        bool completed;
    };
    uint32_t total;
    Record records[FeedHistory::kCapacity];

    FeedHistory upgrade() const {
        FeedHistory history;
        history.total = total;
        for (uint8_t i = 0; i < history.size(); ++i) {
            const auto& record = records[i];
            history.records[i] = {record.time, record.durationMs, FeedRecord::kUnknownCounts, record.source,
                                  record.completed ? FeedOutcome::Completed : FeedOutcome::Stopped, 0,
                                  FeedRecord::kUnknownStalls};
        }
        return history;
    }
};
