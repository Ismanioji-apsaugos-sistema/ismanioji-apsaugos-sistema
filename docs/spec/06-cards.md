## 6. NFC cards

- UID (4 or 7 bytes) is compared against an allow-list.
- **Storage:** a compact binary file in LittleFS (1 length byte + up to 7 UID bytes, 8 bytes/entry), so 1000 cards is about 8 KB. Capacity cap: 256 cards **[default]**.
- **Seed:** a hardcoded list in `config.h` is loaded on first boot, so the demo works out of the box. The Wokwi UI offers several cards, so seed 2 UIDs and leave others "unknown".
- **Enrol / remove via web UI** (needs PIN, because you said "if possible"): the UI has an "Add card" button that puts the device in a 15 s learn mode, and the next tap is added. Cards can be removed from the list.
- **Anti-replay / cloning** is out of scope: UID-only auth is weak and cloneable. Mention this in the report.
