#include "web_api.h"

#include <ArduinoJson.h>
#include <esp_random.h>
#include <mbedtls/sha256.h>

#include <cstring>

#include "card_store.h"
#include "config.h"
#include "web_ui.h"

namespace {

// Escapes `"`/`\` for embedding `src` in a hand-built JSON string; drops
// `\n`/`\r` outright rather than escaping them, since nothing downstream
// expects a multi-line JSON string value. Truncates if `dst` is too small.
void jsonEscape(char* dst, size_t dst_len, const char* src) {
    size_t di = 0;
    for (size_t si = 0; src[si] != '\0' && di + 2 < dst_len; si++) {
        char c = src[si];
        if (c == '"' || c == '\\') {
            if (di + 3 >= dst_len) break;
            dst[di++] = '\\';
            dst[di++] = c;
        } else if (c == '\n' || c == '\r') {
            continue;
        } else {
            dst[di++] = c;
        }
    }
    dst[di] = '\0';
}

bool constantTimeEqual(const uint8_t* a, const uint8_t* b, size_t len) {
    uint8_t diff = 0;
    for (size_t i = 0; i < len; i++) diff |= (uint8_t)(a[i] ^ b[i]);
    return diff == 0;
}

// 1-15 printable ASCII bytes, excluding chars that are unsafe either inside
// a hand-built JSON string or in T07's HTML (`<`,`>`,`&`,`"`).
bool isValidLabel(const char* label) {
    size_t len = strlen(label);
    if (len == 0 || len > 15) return false;
    for (size_t i = 0; i < len; i++) {
        char c = label[i];
        if (c < 0x20 || c > 0x7E) return false;
        if (c == '<' || c == '>' || c == '&' || c == '"') return false;
    }
    return true;
}

const char* stateStr(State s) {
    switch (s) {
        case State::Disarmed: return "disarmed";
        case State::ExitDelay: return "exit_delay";
        case State::Armed: return "armed";
        case State::EntryDelay: return "entry_delay";
        case State::Alarm: return "alarm";
    }
    return "disarmed";
}

}  // namespace

void WebApi::begin(CardStore* cards, EventLog* log, SemaphoreHandle_t io_mutex, const char* ip) {
    cards_ = cards;
    log_ = log;
    io_mutex_ = io_mutex;
    strncpy(ip_, ip, sizeof(ip_) - 1);

    status_mutex_ = xSemaphoreCreateMutex();
    pin_mutex_ = xSemaphoreCreateMutex();
    cmd_queue_ = xQueueCreate(8, sizeof(WebCommand));

    ensurePin();
    setupRoutes();

    events_.authorizeConnect([this](AsyncWebServerRequest*) { return events_.count() < 4; });
    server_.addHandler(&events_);

    server_.begin();
}

void WebApi::setStatus(const WebStatus& status) {
    if (xSemaphoreTake(status_mutex_, portMAX_DELAY) == pdTRUE) {
        status_ = status;
        xSemaphoreGive(status_mutex_);
    }
}

bool WebApi::nextCommand(WebCommand& out) {
    return cmd_queue_ != nullptr && xQueueReceive(cmd_queue_, &out, 0) == pdTRUE;
}

bool WebApi::takeTuning(Tuning& out) {
    bool changed = false;
    if (xSemaphoreTake(status_mutex_, portMAX_DELAY) == pdTRUE) {
        if (tuning_dirty_) {
            out = config_;
            tuning_dirty_ = false;
            changed = true;
        }
        xSemaphoreGive(status_mutex_);
    }
    return changed;
}

WebApi::PinResult WebApi::tryPin(const char* pin, const char* src, const char* detail) {
    uint32_t now = millis();
    bool locked = false;
    bool ok = false;
    bool now_locked_out = false;

    if (xSemaphoreTake(pin_mutex_, portMAX_DELAY) == pdTRUE) {
        if (lockout_until_ms_ != 0) {
            if ((int32_t)(now - lockout_until_ms_) < 0) {
                locked = true;
            } else {
                lockout_until_ms_ = 0;  // expired; drop the stale deadline so it can't wrap back into effect
            }
        }
        if (!locked) {
            ok = checkPin(pin);
            if (ok) {
                pin_fails_ = 0;
            } else {
                pin_fails_++;
                if (pin_fails_ >= PIN_MAX_FAILS) {
                    lockout_until_ms_ = now + (uint32_t)PIN_LOCKOUT_S * 1000;
                    pin_fails_ = 0;
                    now_locked_out = true;
                }
            }
        }
        xSemaphoreGive(pin_mutex_);
    }

    if (locked) return PinResult::LockedOut;
    if (ok) return PinResult::Ok;

    // Logged outside the critical section: logAndPush() takes `io_mutex_`.
    logAndPush("pin_fail", src, detail);
    if (now_locked_out) {
        logAndPush("pin_lockout", src, detail);
        return PinResult::LockedOut;
    }
    return PinResult::BadPin;
}

void WebApi::tick(uint32_t now_ms) {
    if (now_ms - last_sse_status_ms_ < 1000) return;
    last_sse_status_ms_ = now_ms;
    if (events_.count() > 0) events_.send(buildStatusJson().c_str(), "status");
}

void WebApi::notifyLog(uint32_t seq, uint32_t t_ms, const char* type, const char* src, const char* detail) {
    if (events_.count() == 0) return;
    char esc[48];
    jsonEscape(esc, sizeof(esc), detail);
    char buf[160];
    snprintf(buf, sizeof(buf), "{\"seq\":%u,\"t\":%u,\"type\":\"%s\",\"source\":\"%s\",\"detail\":\"%s\"}",
             (unsigned)seq, (unsigned)t_ms, type, src, esc);
    events_.send(buf, "log");
}

void WebApi::logAndPush(const char* type, const char* src, const char* detail) {
    uint32_t seq = 0;
    if (log_ != nullptr && xSemaphoreTake(io_mutex_, portMAX_DELAY) == pdTRUE) {
        seq = log_->append(type, src, detail);
        xSemaphoreGive(io_mutex_);
    }
    notifyLog(seq, millis(), type, src, detail);
}

State WebApi::cachedState() {
    WebStatus s;
    if (xSemaphoreTake(status_mutex_, portMAX_DELAY) == pdTRUE) {
        s = status_;
        xSemaphoreGive(status_mutex_);
    }
    return s.state;
}

bool WebApi::cachedSensorOk() {
    bool ok = true;
    if (xSemaphoreTake(status_mutex_, portMAX_DELAY) == pdTRUE) {
        ok = status_.sensor_ok;
        xSemaphoreGive(status_mutex_);
    }
    return ok;
}

String WebApi::buildStatusJson() {
    WebStatus s;
    if (xSemaphoreTake(status_mutex_, portMAX_DELAY) == pdTRUE) {
        s = status_;
        xSemaphoreGive(status_mutex_);
    }

    char buf[256];
    snprintf(buf, sizeof(buf),
             "{\"state\":\"%s\",\"remaining_ms\":%u,\"distance_cm\":%u,\"baseline_cm\":%u,"
             "\"uptime_ms\":%u,\"ip\":\"%s\",\"learn_mode\":%s,\"sensor_ok\":%s,\"cards\":%u}",
             stateStr(s.state), (unsigned)s.remaining_ms, (unsigned)s.distance_cm, (unsigned)s.baseline_cm,
             (unsigned)millis(), ip_, s.learn_mode ? "true" : "false", s.sensor_ok ? "true" : "false",
             (unsigned)s.cards);
    return String(buf);
}

void WebApi::sendStatus(AsyncWebServerRequest* req) {
    req->send(200, "application/json", buildStatusJson());
}

void WebApi::sendConfig(AsyncWebServerRequest* req) {
    Tuning c;
    if (xSemaphoreTake(status_mutex_, portMAX_DELAY) == pdTRUE) {
        c = config_;
        xSemaphoreGive(status_mutex_);
    }
    char buf[160];
    snprintf(buf, sizeof(buf),
             "{\"exit_delay_s\":%u,\"entry_delay_s\":%u,\"trip_min_cm\":%u,\"trip_pct\":%u,\"trip_samples\":%u}",
             c.exit_delay_s, c.entry_delay_s, c.trip_min_cm, c.trip_pct, c.trip_samples);
    req->send(200, "application/json", buf);
}

void WebApi::sendError(AsyncWebServerRequest* req, int code, const char* err, const char* msg) {
    char body[192];
    snprintf(body, sizeof(body), "{\"error\":\"%s\",\"message\":\"%s\"}", err, msg);
    req->send(code, "application/json", body);
}

bool WebApi::checkToken(AsyncWebServerRequest* req) {
    if (!req->hasHeader("X-Token")) return false;
    String tok = req->header("X-Token");
    if (tok.length() != 32) return false;
    uint32_t now = millis();
    for (auto& t : tokens_) {
        if (t.value[0] != '\0' && (int32_t)(now - t.expires_ms) < 0 &&
            constantTimeEqual((const uint8_t*)tok.c_str(), (const uint8_t*)t.value, 32)) {
            return true;
        }
    }
    return false;
}

bool WebApi::checkBodySize(AsyncWebServerRequest* req, size_t max_len) {
    if (req->contentLength() > max_len) {
        sendError(req, 400, "bad_request", "body too large");
        return false;
    }
    return true;
}

String WebApi::newToken(uint32_t now_ms) {
    uint8_t buf[16];
    esp_fill_random(buf, sizeof(buf));
    char hex[33];
    for (int i = 0; i < 16; i++) snprintf(hex + i * 2, 3, "%02x", buf[i]);

    Token& slot = tokens_[next_token_slot_];
    strncpy(slot.value, hex, sizeof(slot.value) - 1);
    slot.expires_ms = now_ms + (uint32_t)TOKEN_TTL_S * 1000;
    next_token_slot_ = (uint8_t)((next_token_slot_ + 1) % 4);

    return String(hex);
}

void WebApi::writePinLocked(const char* pin) {
    uint8_t salt[16];
    esp_fill_random(salt, sizeof(salt));

    uint8_t buf[16 + 8];
    size_t pin_len = strlen(pin);
    if (pin_len > 8) pin_len = 8;
    memcpy(buf, salt, sizeof(salt));
    memcpy(buf + sizeof(salt), pin, pin_len);

    uint8_t hash[32];
    mbedtls_sha256(buf, sizeof(salt) + pin_len, hash, 0);

    prefs_.putBytes("pin_salt", salt, sizeof(salt));
    prefs_.putBytes("pin_hash", hash, sizeof(hash));
}

void WebApi::ensurePin() {
    prefs_.begin("alarm", false);
    if (!prefs_.isKey("pin_hash")) writePinLocked(PIN_DEFAULT);
    prefs_.end();
}

void WebApi::setPin(const char* pin) {
    // Under `pin_mutex_` because `checkPin()` (via tryPin(), now reachable
    // from loop()'s serial unlock as well as AsyncTCP's /api/login) drives
    // begin()/end() on this same `prefs_` handle from the other task.
    if (xSemaphoreTake(pin_mutex_, portMAX_DELAY) != pdTRUE) return;
    prefs_.begin("alarm", false);
    writePinLocked(pin);
    prefs_.end();
    xSemaphoreGive(pin_mutex_);
}

bool WebApi::checkPin(const char* pin) {
    uint8_t salt[16];
    uint8_t stored_hash[32];

    prefs_.begin("alarm", true);
    size_t got_salt = prefs_.getBytes("pin_salt", salt, sizeof(salt));
    size_t got_hash = prefs_.getBytes("pin_hash", stored_hash, sizeof(stored_hash));
    prefs_.end();
    if (got_salt != sizeof(salt) || got_hash != sizeof(stored_hash)) return false;

    size_t pin_len = strlen(pin);
    if (pin_len > 8) return false;

    uint8_t buf[16 + 8];
    memcpy(buf, salt, sizeof(salt));
    memcpy(buf + sizeof(salt), pin, pin_len);

    uint8_t computed[32];
    mbedtls_sha256(buf, sizeof(salt) + pin_len, computed, 0);

    return constantTimeEqual(computed, stored_hash, sizeof(stored_hash));
}

void WebApi::setupRoutes() {
    server_.onNotFound(
        [this](AsyncWebServerRequest* req) { sendError(req, 404, "not_found", "no such route"); });

    server_.on("/", HTTP_GET, [](AsyncWebServerRequest* req) {
        req->send(200, "text/html", WEB_UI_HTML);
    });

    server_.on("/api/status", HTTP_GET, [this](AsyncWebServerRequest* req) { sendStatus(req); });

    server_.on("/api/arm", HTTP_POST, [this](AsyncWebServerRequest* req) {
        if (cachedState() != State::Disarmed) {
            sendError(req, 409, "bad_state", "not disarmed");
            return;
        }
        // Spec 14: arming with a faulty range sensor is refused up front.
        if (!cachedSensorOk()) {
            sendError(req, 409, "sensor_fault", "range sensor not reporting");
            return;
        }
        WebCommand cmd;
        cmd.kind = Input::Arm;
        if (xQueueSend(cmd_queue_, &cmd, 0) != pdTRUE) {
            sendError(req, 503, "busy", "command queue full");
            return;
        }
        sendStatus(req);
    });

    server_.on("/api/disarm", HTTP_POST, [this](AsyncWebServerRequest* req) {
        if (!checkToken(req)) {
            sendError(req, 401, "unauthorized", "missing or invalid token");
            return;
        }
        if (cachedState() == State::Disarmed) {
            sendError(req, 409, "bad_state", "already disarmed");
            return;
        }
        WebCommand cmd;
        cmd.kind = Input::Disarm;
        if (xQueueSend(cmd_queue_, &cmd, 0) != pdTRUE) {
            sendError(req, 503, "busy", "command queue full");
            return;
        }
        sendStatus(req);
    });

    server_.on("/api/login", HTTP_POST, [this](AsyncWebServerRequest* req, JsonVariant& json) {
                 if (!checkBodySize(req, 1024)) return;

                 uint32_t now = millis();
                 const char* pin = json["pin"] | "";
                 if (pin[0] == '\0' || strlen(pin) > 8) {
                     sendError(req, 400, "bad_request", "pin required");
                     return;
                 }

                 switch (tryPin(pin, "web")) {
                     case PinResult::LockedOut:
                         sendError(req, 423, "locked_out", "too many failed attempts");
                         return;
                     case PinResult::BadPin:
                         sendError(req, 401, "bad_pin", "wrong pin");
                         return;
                     case PinResult::Ok:
                         break;
                 }

                 String token = newToken(now);
                 char buf[80];
                 snprintf(buf, sizeof(buf), "{\"token\":\"%s\",\"expires_s\":%d}", token.c_str(), TOKEN_TTL_S);
                 req->send(200, "application/json", buf);
               })
        .setMaxContentLength(1024);

    server_.on("/api/log", HTTP_GET, [this](AsyncWebServerRequest* req) {
        size_t limit = 50;
        uint32_t before = 0;
        if (req->hasParam("limit")) limit = (size_t)req->getParam("limit")->value().toInt();
        if (req->hasParam("before")) before = (uint32_t)req->getParam("before")->value().toInt();
        if (limit == 0 || limit > 100) limit = 50;

        std::vector<String> lines;
        uint32_t total = 0;
        if (log_ != nullptr) {
            if (xSemaphoreTake(io_mutex_, pdMS_TO_TICKS(50)) != pdTRUE) {
                sendError(req, 503, "busy", "storage busy");
                return;
            }
            lines = log_->tail(limit, before);
            total = log_->count();
            xSemaphoreGive(io_mutex_);
        }

        String body = "{\"entries\":[";
        // tail() is oldest-first; spec wants newest-first.
        for (int i = (int)lines.size() - 1; i >= 0; i--) {
            body += lines[i];
            if (i > 0) body += ",";
        }
        body += "],\"total\":";
        body += String(total);
        body += "}";
        req->send(200, "application/json", body);
    });

    server_.on("/api/log/clear", HTTP_POST, [this](AsyncWebServerRequest* req) {
        if (!checkToken(req)) {
            sendError(req, 401, "unauthorized", "missing or invalid token");
            return;
        }
        if (log_ != nullptr) {
            if (xSemaphoreTake(io_mutex_, pdMS_TO_TICKS(50)) != pdTRUE) {
                sendError(req, 503, "busy", "storage busy");
                return;
            }
            log_->clear();
            xSemaphoreGive(io_mutex_);
        }
        req->send(200, "application/json", "{\"total\":0}");
    });

    server_.on("/api/cards", HTTP_GET, [this](AsyncWebServerRequest* req) {
        if (!checkToken(req)) {
            sendError(req, 401, "unauthorized", "missing or invalid token");
            return;
        }
        String body = "{\"cards\":[";
        if (cards_ != nullptr) {
            if (xSemaphoreTake(io_mutex_, pdMS_TO_TICKS(50)) != pdTRUE) {
                sendError(req, 503, "busy", "storage busy");
                return;
            }
            auto list = cards_->list();
            for (size_t i = 0; i < list.size(); i++) {
                char hex[21];
                list[i].uid.toHex(hex);
                char esc_label[40];
                jsonEscape(esc_label, sizeof(esc_label), list[i].label);
                if (i > 0) body += ",";
                body += "{\"uid\":\"";
                body += hex;
                body += "\",\"label\":\"";
                body += esc_label;
                body += "\"}";
            }
            xSemaphoreGive(io_mutex_);
        }
        body += "]}";
        req->send(200, "application/json", body);
    });

    server_.on("/api/cards/learn", HTTP_POST, [this](AsyncWebServerRequest* req, JsonVariant& json) {
                 if (!checkToken(req)) {
                     sendError(req, 401, "unauthorized", "missing or invalid token");
                     return;
                 }
                 if (!checkBodySize(req, 1024)) return;
                 if (cachedState() != State::Disarmed) {
                     sendError(req, 409, "bad_state", "learn mode needs disarmed");
                     return;
                 }

                 const char* label = json["label"] | "";
                 if (label[0] == '\0') {
                     sendError(req, 400, "bad_request", "label required");
                     return;
                 }
                 if (!isValidLabel(label)) {
                     sendError(req, 400, "bad_request", "label must be 1-15 printable chars");
                     return;
                 }

                 WebCommand cmd;
                 cmd.kind = Input::Learn;
                 strncpy(cmd.label, label, sizeof(cmd.label) - 1);
                 if (xQueueSend(cmd_queue_, &cmd, 0) != pdTRUE) {
                     sendError(req, 503, "busy", "command queue full");
                     return;
                 }
                 sendStatus(req);
               })
        .setMaxContentLength(1024);

    server_.on(AsyncURIMatcher::prefix("/api/cards/"), HTTP_DELETE, [this](AsyncWebServerRequest* req) {
        if (!checkToken(req)) {
            sendError(req, 401, "unauthorized", "missing or invalid token");
            return;
        }
        String uid_hex = req->url().substring(strlen("/api/cards/"));
        Uid uid;
        if (uid_hex.length() == 0 || !parseHexUid(uid_hex.c_str(), uid)) {
            sendError(req, 400, "bad_request", "bad uid");
            return;
        }

        bool ok = false;
        uint16_t remaining = 0;
        if (cards_ != nullptr) {
            if (xSemaphoreTake(io_mutex_, pdMS_TO_TICKS(50)) != pdTRUE) {
                sendError(req, 503, "busy", "storage busy");
                return;
            }
            ok = cards_->remove(uid);
            remaining = (uint16_t)cards_->list().size();
            xSemaphoreGive(io_mutex_);
        }
        if (!ok) {
            sendError(req, 404, "not_found", "no such card");
            return;
        }
        logAndPush("card_removed", "web", uid_hex.c_str());

        char buf[32];
        snprintf(buf, sizeof(buf), "{\"cards\":%u}", (unsigned)remaining);
        req->send(200, "application/json", buf);
    });

    server_.on("/api/config", HTTP_GET, [this](AsyncWebServerRequest* req) {
        if (!checkToken(req)) {
            sendError(req, 401, "unauthorized", "missing or invalid token");
            return;
        }
        sendConfig(req);
    });

    server_.on("/api/config", HTTP_POST, [this](AsyncWebServerRequest* req, JsonVariant& json) {
                 if (!checkToken(req)) {
                     sendError(req, 401, "unauthorized", "missing or invalid token");
                     return;
                 }
                 if (!checkBodySize(req, 1024)) return;

                 Tuning next;
                 if (xSemaphoreTake(status_mutex_, portMAX_DELAY) == pdTRUE) {
                     next = config_;
                     xSemaphoreGive(status_mutex_);
                 }
                 // `changed` drives the log line and nothing else; only the
                 // five delay/trip fields need pushing into the state machine,
                 // so a new_pin-only POST must not raise `tuning_changed`.
                 bool changed = false;
                 bool tuning_changed = false;

                 if (json.containsKey("exit_delay_s")) {
                     int v = json["exit_delay_s"] | -1;
                     if (v < 5 || v > 120) {
                         sendError(req, 400, "bad_request", "exit_delay_s out of range");
                         return;
                     }
                     next.exit_delay_s = (uint16_t)v;
                     changed = true;
                     tuning_changed = true;
                 }
                 if (json.containsKey("entry_delay_s")) {
                     int v = json["entry_delay_s"] | -1;
                     if (v < 1 || v > 60) {
                         sendError(req, 400, "bad_request", "entry_delay_s out of range");
                         return;
                     }
                     next.entry_delay_s = (uint16_t)v;
                     changed = true;
                     tuning_changed = true;
                 }
                 if (json.containsKey("trip_min_cm")) {
                     int v = json["trip_min_cm"] | -1;
                     if (v < 1 || v > 500) {
                         sendError(req, 400, "bad_request", "trip_min_cm out of range");
                         return;
                     }
                     next.trip_min_cm = (uint16_t)v;
                     changed = true;
                     tuning_changed = true;
                 }
                 if (json.containsKey("trip_pct")) {
                     int v = json["trip_pct"] | -1;
                     if (v < 1 || v > 100) {
                         sendError(req, 400, "bad_request", "trip_pct out of range");
                         return;
                     }
                     next.trip_pct = (uint8_t)v;
                     changed = true;
                     tuning_changed = true;
                 }
                 if (json.containsKey("trip_samples")) {
                     int v = json["trip_samples"] | -1;
                     if (v < 1 || v > 20) {
                         sendError(req, 400, "bad_request", "trip_samples out of range");
                         return;
                     }
                     next.trip_samples = (uint8_t)v;
                     changed = true;
                     tuning_changed = true;
                 }
                 if (json.containsKey("new_pin")) {
                     const char* new_pin = json["new_pin"] | "";
                     size_t len = strlen(new_pin);
                     if (len < 4 || len > 8) {
                         sendError(req, 400, "bad_request", "new_pin must be 4-8 digits");
                         return;
                     }
                     for (size_t i = 0; i < len; i++) {
                         if (new_pin[i] < '0' || new_pin[i] > '9') {
                             sendError(req, 400, "bad_request", "new_pin must be digits");
                             return;
                         }
                     }
                     setPin(new_pin);  // never logged
                     memset(tokens_, 0, sizeof(tokens_));
                     next_token_slot_ = 0;
                     changed = true;
                 }

                 if (changed) {
                     if (xSemaphoreTake(status_mutex_, portMAX_DELAY) == pdTRUE) {
                         config_ = next;
                         if (tuning_changed) tuning_dirty_ = true;
                         xSemaphoreGive(status_mutex_);
                     }
                     logAndPush("config_changed", "web", "");
                 }
                 sendConfig(req);
               })
        .setMaxContentLength(1024);
}
