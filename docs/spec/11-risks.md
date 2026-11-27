## 11. Risks and open items

1. **Web server on free Wokwi:** the docs say HTTP servers on the simulated ESP32 need the Private Gateway (paid), but the VS Code extension bundles one and its docs list no plan condition. The pricing page contradicts this. Step 1 is a smoke test of a minimal HTTP server + `[[net.forward]]`. Fallback: host-side web UI over RFC2217 serial (`rfc2217ServerPort = 4000` is already set).
2. **VS Code extension license:** a free 30-day personal license, free for open-source projects, with a purchase needed for commercial use. A university project published openly should qualify, but check the terms.
3. **Custom chip API is in beta.** The chip must be built to WASM, and the `controls` JSON schema must be read from the Wokwi docs, not guessed. If the chip fights back, fall back to HC-SR04 (`-DRANGE_SENSOR_HCSR04`) and keep going.
4. **Unverified:** `diagram.json` pin labels, and the Wokwi CLI install path inside the flake. See `flake.nix` comments.
