#pragma once

#include <Arduino.h>
#include <vector>

#include "config.h"
#include "nfc_reader.h"  // Uid

// Parses an upper/lower-case hex UID string (e.g. "01020304") into a Uid.
// Returns false if the string is empty, odd-length, not hex, or longer than
// 7 bytes (docs/spec/06-cards.md caps the stored UID at 7 bytes).
bool parseHexUid(const char* hex, Uid& out);

// Allow-list, persisted on LittleFS (docs/spec/06-cards.md): a binary file
// of MAX_CARDS 8-byte slots (1 length byte + up to 7 UID bytes) holds the
// UIDs, exactly matching the spec's "8 bytes/entry" sizing. Labels don't fit
// in that layout, so they live in a second fixed-width file, one 16-byte
// slot per UID slot at the same index (PROGRESS.md Decisions: the spec
// leaves this choice to the agent).
//
// The whole table (<= 256 * 24 bytes) is kept in RAM and the two files are
// rewritten in full on every add()/remove(); LittleFS files opened via the
// Arduino core only support "r"/"w"/"a" (no in-place "r+"), so partial
// updates aren't available. Card changes are rare compared to log appends,
// so the flash wear this costs doesn't matter here.
class CardStore {
  public:
    void begin();

    bool contains(const Uid& uid) const;
    // Fills `label_out` (NUL-terminated, truncated to `cap`) if `uid` is
    // known. Returns false and leaves `label_out` untouched otherwise.
    bool lookup(const Uid& uid, char* label_out, size_t cap) const;

    // Adds `uid` with `label`, or relabels it if already present. False only
    // when the table is full and `uid` is new.
    bool add(const Uid& uid, const char* label);
    bool remove(const Uid& uid);

    struct Entry {
        Uid uid;
        char label[16];
    };
    std::vector<Entry> list() const;

  private:
    struct Slot {
        uint8_t len = 0;  // 0 = empty slot
        uint8_t bytes[7] = {};
        char label[16] = {};
    };
    Slot slots_[MAX_CARDS];

    int findSlot(const Uid& uid) const;
    int findFreeSlot() const;
    void load();
    void save() const;
    void seed();
};
