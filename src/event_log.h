#pragma once

#include <Arduino.h>
#include <vector>

// JSONL ring log on LittleFS (docs/spec/08-event-log.md): /log.jsonl, one
// JSON object per line, capped at MAX_LOG entries. Every append() also
// echoes the [LOG] serial line from docs/spec/16-serial.md so wait-serial
// can assert on it without reading the file back.
//
// Never pass a PIN or token as `detail` — nothing in this class redacts it.
class EventLog {
  public:
    void begin();

    // type/src/detail are copied; src should be one of card/web/sensor/system
    // (docs/spec/08-event-log.md). Returns the assigned seq.
    //
    // All three are escaped for JSON ('"'/'\' escaped, control bytes dropped)
    // and then clamped: type to 47 chars, src to 15, detail to 95. Longer
    // values are truncated, never allowed to overflow the line buffer.
    uint32_t append(const char* type, const char* src, const char* detail);

    // Up to `limit` most recent entries with seq < before (0 = no filter),
    // oldest first. Raw JSONL lines, for debug inspection only.
    std::vector<String> tail(size_t limit, uint32_t before = 0) const;

    void clear();

    uint32_t count() const { return count_; }

  private:
    static constexpr const char* kPath = "/log.jsonl";

    uint32_t next_seq_ = 0;
    uint32_t count_ = 0;

    void trimIfNeeded();
};
