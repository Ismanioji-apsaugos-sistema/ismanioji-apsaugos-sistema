"""Builds a merged flash image for the Wokwi simulator.

Wokwi's wokwi.toml has exactly one `firmware` key and no way to name a second
binary at a second offset (docs.wokwi.com/vscode/project-config). Handed a
plain PlatformIO `firmware.bin` -- which is the *application only* -- Wokwi
"adds its own bootloader and a default partition table", and that default
table has an `nvs` entry but no `spiffs` one. The result is a boot that looks
fine until CardStore/EventLog call LittleFS.begin():

    E esp_littlefs: partition "spiffs" could not be found
    E esp_littlefs: Failed to initialize LittleFS

So this post-action stitches bootloader + partition table + boot_app0 + app
into one `flash.bin` that carries *our* partition table (default_8MB.csv, which
has a 1.5 MB spiffs), and wokwi.toml points at that file instead.

No filesystem image is merged in: both call sites use LittleFS.begin(true),
so LittleFS formats the partition itself on first boot. The partition only has
to exist.
"""

Import("env")  # noqa: F821 -- injected by PlatformIO's SCons environment

import os


def merge_flash_image(source, target, env):
    build_dir = env.subst("$BUILD_DIR")
    app_path = os.path.join(build_dir, env.subst("${PROGNAME}.bin"))
    out_path = os.path.join(build_dir, "flash.bin")

    # PlatformIO already resolves the bootloader/partition-table/boot_app0
    # offsets for the real upload; reuse them rather than hardcoding any.
    segments = []
    for offset, path in env.get("FLASH_EXTRA_IMAGES", []):
        segments.append((offset, path))
    segments.append((env.subst("$ESP32_APP_OFFSET"), app_path))

    missing = [p for _, p in segments if not os.path.isfile(p)]
    if missing:
        print("merge_flash: skipped, missing %s" % ", ".join(missing))
        return

    segments.sort(key=lambda s: int(str(s[0]), 16))

    args = [
        "--chip", env.subst("$BOARD_MCU"),
        "merge-bin", "-o", out_path,
        "--flash-mode", "dio",
        # From the board config, not hardcoded: Wokwi simulates a 4 MB chip
        # for this board and the merged image's header has to agree.
        "--flash-size", env.BoardConfig().get("upload.flash_size", "4MB"),
    ]
    for offset, path in segments:
        args += [str(offset), path]

    # Use the esptool PlatformIO already drives for the elf2image step
    # ($OBJCOPY on the espressif32 platform) rather than `python -m esptool`:
    # on a Nix dev shell $PYTHONEXE is not the interpreter esptool lives in.
    runners = ['"$OBJCOPY"', '"$PYTHONEXE" -m esptool']

    def run(runner, argv):
        return env.Execute(runner + " " + " ".join('"%s"' % a for a in argv))

    # esptool 5.x renamed the subcommand to `merge-bin`; 4.x only has
    # `merge_bin`. Try the new spelling, fall back to the old one.
    legacy = list(args)
    legacy[legacy.index("merge-bin")] = "merge_bin"
    legacy[legacy.index("--flash-mode")] = "--flash_mode"
    legacy[legacy.index("--flash-size")] = "--flash_size"

    for runner in runners:
        for argv in (args, legacy):
            if run(runner, argv) == 0:
                print("merge_flash: wrote %s (%d bytes)" % (out_path, os.path.getsize(out_path)))
                return

    print("merge_flash: FAILED -- wokwi.toml's flash.bin will be stale or absent")


env.AddPostAction("$BUILD_DIR/${PROGNAME}.bin", merge_flash_image)  # noqa: F821
