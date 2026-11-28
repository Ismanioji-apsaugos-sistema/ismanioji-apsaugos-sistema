#include "card_store.h"

#include <LittleFS.h>

#include <cstring>

namespace {

int hexNibble(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

constexpr const char* kUidPath = "/cards.bin";
constexpr const char* kLabelPath = "/card_labels.bin";

}  // namespace

bool parseHexUid(const char* hex, Uid& out) {
    size_t len = strlen(hex);
    if (len == 0 || len % 2 != 0) return false;
    size_t n = len / 2;
    if (n > 7) return false;

    uint8_t bytes[7] = {0};
    for (size_t i = 0; i < n; i++) {
        int hi = hexNibble(hex[i * 2]);
        int lo = hexNibble(hex[i * 2 + 1]);
        if (hi < 0 || lo < 0) return false;
        bytes[i] = (uint8_t)((hi << 4) | lo);
    }

    out.size = (uint8_t)n;
    memset(out.bytes, 0, sizeof(out.bytes));
    memcpy(out.bytes, bytes, n);
    return true;
}

int CardStore::findSlot(const Uid& uid) const {
    if (uid.size == 0) return -1;
    for (int i = 0; i < MAX_CARDS; i++) {
        if (slots_[i].len == uid.size && memcmp(slots_[i].bytes, uid.bytes, uid.size) == 0) {
            return i;
        }
    }
    return -1;
}

int CardStore::findFreeSlot() const {
    for (int i = 0; i < MAX_CARDS; i++) {
        if (slots_[i].len == 0) return i;
    }
    return -1;
}

void CardStore::load() {
    for (auto& s : slots_) s = Slot{};

    File uf = LittleFS.open(kUidPath, "r");
    if (uf) {
        for (int i = 0; i < MAX_CARDS; i++) {
            uint8_t rec[8];
            if (uf.read(rec, sizeof(rec)) != sizeof(rec)) break;
            slots_[i].len = rec[0];
            memcpy(slots_[i].bytes, rec + 1, 7);
        }
        uf.close();
    }

    File lf = LittleFS.open(kLabelPath, "r");
    if (lf) {
        for (int i = 0; i < MAX_CARDS; i++) {
            char rec[16];
            if (lf.read((uint8_t*)rec, sizeof(rec)) != sizeof(rec)) break;
            memcpy(slots_[i].label, rec, sizeof(rec));
            slots_[i].label[sizeof(slots_[i].label) - 1] = '\0';
        }
        lf.close();
    }
}

void CardStore::save() const {
    File uf = LittleFS.open(kUidPath, "w");
    if (uf) {
        for (int i = 0; i < MAX_CARDS; i++) {
            uint8_t rec[8] = {0};
            rec[0] = slots_[i].len;
            memcpy(rec + 1, slots_[i].bytes, 7);
            uf.write(rec, sizeof(rec));
        }
        uf.close();
    }

    File lf = LittleFS.open(kLabelPath, "w");
    if (lf) {
        for (int i = 0; i < MAX_CARDS; i++) {
            char rec[16] = {0};
            strncpy(rec, slots_[i].label, sizeof(rec) - 1);
            lf.write((const uint8_t*)rec, sizeof(rec));
        }
        lf.close();
    }
}

void CardStore::seed() {
    for (const SeedCard& c : SEED_CARDS) {
        Uid uid;
        if (parseHexUid(c.uid, uid)) add(uid, c.label);
    }
}

void CardStore::begin() {
    LittleFS.begin(true);
    bool need_seed = !LittleFS.exists(kUidPath);
    load();
    if (need_seed) seed();
}

bool CardStore::contains(const Uid& uid) const { return findSlot(uid) >= 0; }

bool CardStore::lookup(const Uid& uid, char* label_out, size_t cap) const {
    int slot = findSlot(uid);
    if (slot < 0) return false;
    if (label_out && cap > 0) {
        strncpy(label_out, slots_[slot].label, cap - 1);
        label_out[cap - 1] = '\0';
    }
    return true;
}

bool CardStore::add(const Uid& uid, const char* label) {
    if (uid.size == 0 || uid.size > 7) return false;

    int slot = findSlot(uid);
    if (slot < 0) slot = findFreeSlot();
    if (slot < 0) return false;  // table full

    slots_[slot].len = uid.size;
    memset(slots_[slot].bytes, 0, sizeof(slots_[slot].bytes));
    memcpy(slots_[slot].bytes, uid.bytes, uid.size);
    memset(slots_[slot].label, 0, sizeof(slots_[slot].label));
    if (label) strncpy(slots_[slot].label, label, sizeof(slots_[slot].label) - 1);

    save();
    return true;
}

bool CardStore::remove(const Uid& uid) {
    int slot = findSlot(uid);
    if (slot < 0) return false;
    slots_[slot] = Slot{};
    save();
    return true;
}

std::vector<CardStore::Entry> CardStore::list() const {
    std::vector<Entry> out;
    for (int i = 0; i < MAX_CARDS; i++) {
        if (slots_[i].len == 0) continue;
        Entry e{};
        e.uid.size = slots_[i].len;
        memcpy(e.uid.bytes, slots_[i].bytes, slots_[i].len);
        memcpy(e.label, slots_[i].label, sizeof(e.label));
        out.push_back(e);
    }
    return out;
}
