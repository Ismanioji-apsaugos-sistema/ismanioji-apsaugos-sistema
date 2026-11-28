#include "event_log.h"

#include <LittleFS.h>

#include "config.h"

namespace {

uint32_t parseSeq(const String& line) {
    int idx = line.indexOf("\"seq\":");
    if (idx < 0) return 0;
    return (uint32_t)line.substring(idx + 6).toInt();
}

}  // namespace

void EventLog::begin() {
    LittleFS.begin(true);

    count_ = 0;
    next_seq_ = 0;
    File f = LittleFS.open(kPath, "r");
    if (f) {
        while (f.available()) {
            String line = f.readStringUntil('\n');
            if (line.length() == 0) continue;
            count_++;
            uint32_t seq = parseSeq(line);
            if (seq + 1 > next_seq_) next_seq_ = seq + 1;
        }
        f.close();
    }
}

uint32_t EventLog::append(const char* type, const char* src, const char* detail) {
    uint32_t seq = next_seq_++;
    uint32_t t = millis();

    char line[160];
    snprintf(line, sizeof(line),
             "{\"seq\":%u,\"t\":%u,\"type\":\"%s\",\"source\":\"%s\",\"detail\":\"%s\"}",
             (unsigned)seq, (unsigned)t, type, src, detail);

    File f = LittleFS.open(kPath, "a");
    if (f) {
        f.println(line);
        f.close();
        count_++;
    }

    Serial.printf("[LOG] seq=%u t=%u type=%s src=%s detail=%s\n", (unsigned)seq, (unsigned)t, type, src, detail);

    trimIfNeeded();
    return seq;
}

void EventLog::trimIfNeeded() {
    if (count_ <= MAX_LOG) return;

    // Oldest 100 dropped in one rewrite (spec 08: limits flash wear).
    File in = LittleFS.open(kPath, "r");
    if (!in) return;
    std::vector<String> lines;
    lines.reserve(count_);
    while (in.available()) {
        String line = in.readStringUntil('\n');
        if (line.length() == 0) continue;
        lines.push_back(line);
    }
    in.close();

    size_t drop = lines.size() >= 100 ? 100 : lines.size();

    File out = LittleFS.open(kPath, "w");
    if (!out) return;
    for (size_t i = drop; i < lines.size(); i++) out.println(lines[i]);
    out.close();

    count_ = (uint32_t)(lines.size() - drop);
}

std::vector<String> EventLog::tail(size_t limit, uint32_t before) const {
    std::vector<String> all;
    File f = LittleFS.open(kPath, "r");
    if (f) {
        while (f.available()) {
            String line = f.readStringUntil('\n');
            if (line.length() == 0) continue;
            if (before != 0 && parseSeq(line) >= before) continue;
            all.push_back(line);
        }
        f.close();
    }
    if (all.size() <= limit) return all;
    return std::vector<String>(all.end() - limit, all.end());
}

void EventLog::clear() {
    LittleFS.remove(kPath);
    count_ = 0;
}
