#include "event_log.h"

#include <LittleFS.h>

#include "config.h"

namespace {

uint32_t parseSeq(const String& line) {
    int idx = line.indexOf("\"seq\":");
    if (idx < 0) return 0;
    return (uint32_t)line.substring(idx + 6).toInt();
}

// Escapes '"'/'\' and drops every C0 control byte (plus DEL) so `s` can sit
// inside a JSON string without breaking the line, injecting a forged extra
// JSONL record, or producing a string RFC 8259 forbids (U+0000-U+001F must
// be escaped; dropping them is simpler and loses nothing we log).
void escapeJson(const char* s, char* out, size_t out_size) {
    size_t w = 0;
    for (size_t r = 0; s[r] != '\0' && w + 1 < out_size; r++) {
        char c = s[r];
        if ((unsigned char)c < 0x20 || (unsigned char)c == 0x7F) continue;
        if (c == '"' || c == '\\') {
            if (w + 2 >= out_size) break;
            out[w++] = '\\';
        }
        out[w++] = c;
    }
    out[w] = '\0';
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

    char esc_type[48], esc_src[16], esc_detail[96];
    escapeJson(type, esc_type, sizeof(esc_type));
    escapeJson(src, esc_src, sizeof(esc_src));
    escapeJson(detail, esc_detail, sizeof(esc_detail));

    // Must hold the worst case, or snprintf truncates mid-string and writes a
    // line with no closing quote/brace (tail() hands raw lines to the web API,
    // which would then emit invalid JSON): 47 bytes of literal template + 10
    // digits of seq + 10 of t + 47 + 15 + 95 of escaped fields = 224.
    char line[256];
    snprintf(line, sizeof(line),
             "{\"seq\":%u,\"t\":%u,\"type\":\"%s\",\"source\":\"%s\",\"detail\":\"%s\"}",
             (unsigned)seq, (unsigned)t, esc_type, esc_src, esc_detail);

    File f = LittleFS.open(kPath, "a");
    if (f) {
        f.println(line);
        f.close();
        count_++;
    }

    // Escaped copies, not the raw pointers: serial is what every wait-serial
    // step and manual-test row asserts on, so a '\n' in `detail` must not be
    // able to forge a second line there either. No format change (spec 16) --
    // no current caller passes a character escapeJson() alters.
    Serial.printf("[LOG] seq=%u t=%u type=%s src=%s detail=%s\r\n", (unsigned)seq, (unsigned)t, esc_type, esc_src,
                  esc_detail);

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
