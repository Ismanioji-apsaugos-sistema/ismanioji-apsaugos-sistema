LittleFS image source. Intentionally empty: CardStore seeds itself from
SEED_CARDS in src/config.h and EventLog starts a fresh /log.jsonl. This
directory exists so mklittlefs has something to pack -- an empty but
*formatted* filesystem, which is what the simulator needs (an unformatted
spiffs partition fails to mount: 'Corrupted dir pair at {0x0, 0x1}').
