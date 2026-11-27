{
  description = "Local Wokwi dev environment: ESP32-S3 NFC security system (PlatformIO + Wokwi CLI)";

  inputs.nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";

  outputs = { self, nixpkgs }:
    let
      systems = [ "x86_64-linux" "aarch64-linux" "x86_64-darwin" "aarch64-darwin" ];
      forAll = f: nixpkgs.lib.genAttrs systems (system: f nixpkgs.legacyPackages.${system});
    in
    {
      devShells = forAll (pkgs:
        let
          python = pkgs.python3.withPackages (ps: [
            ps.pyserial # RFC2217 serial bridge / tests
            ps.requests # REST API tests against the simulated device
            ps.pytest
          ]);

          # Wokwi CLI is a prebuilt binary that is not (reliably) in nixpkgs, and
          # pinning a release hash here would break on every upstream release.
          # `wokwi-install` downloads the official release into .wokwi/bin;
          # `wokwi-cli` runs it (inside an FHS env on Linux so NixOS can execute it).
          wokwiHome = ''"''${WOKWI_HOME:-$PWD/.wokwi}"'';

          wokwi-install = pkgs.writeShellScriptBin "wokwi-install" ''
            set -euo pipefail
            dest=${wokwiHome}
            mkdir -p "$dest/bin"
            echo "Installing Wokwi CLI into $dest/bin ..."
            # The official installer honours this variable; if it does not, the
            # fallback message below tells you where to put the binary by hand.
            export WOKWI_CLI_INSTALL_DIR="$dest/bin"
            mkdir -p "$dest/home"
            ${pkgs.curl}/bin/curl -fsSL https://wokwi.com/ci/install.sh | HOME="$dest/home" sh || true
            found=$(find "$dest" "$HOME/.wokwi" -name wokwi-cli -type f 2>/dev/null | head -n1 || true)
            if [ -z "$found" ]; then
              echo "Installer did not leave a binary. Download wokwi-cli from"
              echo "https://github.com/wokwi/wokwi-cli/releases, then:"
              echo "  install -m755 wokwi-cli $dest/bin/wokwi-cli.real"
              exit 1
            fi
            install -m755 "$found" "$dest/bin/wokwi-cli.real"
            echo "Done: $dest/bin/wokwi-cli.real"
          '';

          wokwi-cli =
            if pkgs.stdenv.isLinux then
              pkgs.buildFHSEnv {
                name = "wokwi-cli";
                targetPkgs = p: [ p.zlib p.openssl p.stdenv.cc.cc.lib p.curl ];
                runScript = pkgs.writeShellScript "run-wokwi-cli" ''
                  exec ${wokwiHome}/bin/wokwi-cli.real "$@"
                '';
              }
            else
              pkgs.writeShellScriptBin "wokwi-cli" ''
                exec ${wokwiHome}/bin/wokwi-cli.real "$@"
              '';
        in
        {
          default = pkgs.mkShell {
            name = "wokwi-alarm";
            packages = [
              pkgs.platformio # FHS-wrapped, so it can fetch its own toolchains
              pkgs.git
              pkgs.curl
              pkgs.jq
              pkgs.dasel # edit/validate wokwi.toml & diagram.json from scripts
              python
              wokwi-install
              wokwi-cli
            ];

            shellHook = ''
              export PLATFORMIO_CORE_DIR="$PWD/.platformio"
              export WOKWI_HOME="$PWD/.wokwi"
              export PATH="$WOKWI_HOME/bin:$PATH"

              echo "Wokwi alarm dev shell"
              echo "  build:      pio run                    (-> .pio/build/esp32-s3/firmware.{bin,elf})"
              echo "  simulate:   VS Code: F1 > 'Wokwi: Start Simulator'   |   wokwi-cli ."
              if [ ! -x "$WOKWI_HOME/bin/wokwi-cli.real" ]; then
                echo "  first run:  wokwi-install            (downloads the Wokwi CLI)"
              fi
              if [ -z "''${WOKWI_CLI_TOKEN:-}" ]; then
                echo "  CLI token:  export WOKWI_CLI_TOKEN=wok_...   (https://wokwi.com/dashboard/ci)"
              fi
              echo "  VS Code:    install the 'Wokwi Simulator' extension, then F1 > 'Wokwi: Request a new License'"
            '';
          };
        });
    };
}
