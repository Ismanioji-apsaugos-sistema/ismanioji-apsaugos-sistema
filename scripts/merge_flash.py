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

A formatted (but empty) LittleFS image is merged in at the spiffs offset too.
Both call sites pass LittleFS.begin(true), i.e. format-on-fail, but that is not
enough in practice: on a never-written partition the mount fails with

    E esp_littlefs: lfs.c:1383:error: Corrupted dir pair at {0x0, 0x1}
    E esp_littlefs: mount failed, (-84)

and the boot continues with no filesystem. Shipping an already-formatted image
makes the first boot deterministic instead of relying on that recovery path.
"""

Import("env")  # noqa: F821 -- injected by PlatformIO's SCons environment

import csv
import os
import subprocess
import sys


def _spiffs_region():
    """(offset, size) of the `spiffs` data partition, read from the CSV that
    actually gets flashed, so this never drifts from partitions.csv."""
    csv_name = env.BoardConfig().get("build.partitions", "")
    path = os.path.join(env.subst("$PROJECT_DIR"), csv_name)
    if not csv_name.endswith(".csv") or not os.path.isfile(path):
        return None, None
    with open(path) as fh:
        for row in csv.reader(fh):
            cells = [c.strip() for c in row if c.strip()]
            if len(cells) >= 5 and cells[0] == "spiffs":
                return int(cells[3], 16), int(cells[4], 16)
    return None, None


def _fs_image(build_dir):
    """Path to the LittleFS image, asking PlatformIO to build it if needed:
    `buildfs` knows the right block/page geometry and sizes the image from the
    partition table, so we never hand-roll mklittlefs arguments here."""
    img = os.path.join(build_dir, env.subst("$ESP32_FS_IMAGE_NAME") + ".bin")
    app = os.path.join(build_dir, env.subst("${PROGNAME}.bin"))
    fresh = os.path.isfile(img) and (
        not os.path.isfile(app) or os.path.getmtime(img) >= os.path.getmtime(app)
    )
    if fresh:
        return img

    # Guard against re-entering ourselves; `buildfs` does not build the app
    # binary this post-action hangs off, but belt and braces.
    if os.environ.get("MERGE_FLASH_BUILDING_FS"):
        return img if os.path.isfile(img) else None

    data_dir = os.path.join(env.subst("$PROJECT_DIR"), "data")
    if not os.path.isdir(data_dir):
        print("merge_flash: no data/ directory, skipping filesystem image")
        return None

    child = dict(os.environ, MERGE_FLASH_BUILDING_FS="1")
    # Re-enter PlatformIO through the interpreter running this build rather
    # than a bare `pio`: on Windows/macOS installs (pip --user, the VS Code
    # PlatformIO extension) `pio` is usually not on PATH.
    rc = subprocess.call(
        [sys.executable, "-m", "platformio", "run", "-e", env.subst("$PIOENV"),
         "-t", "buildfs", "-s"], env=child,
        cwd=env.subst("$PROJECT_DIR"),
    )
    if rc != 0 or not os.path.isfile(img):
        print("merge_flash: could not build the filesystem image (pio run -t buildfs)")
        return None
    return img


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

    fs_offset, fs_size = _spiffs_region()
    if fs_offset is None:
        print("merge_flash: no `spiffs` row in the partition CSV; LittleFS will not mount")
    else:
        fs_img = _fs_image(build_dir)
        if fs_img:
            actual = os.path.getsize(fs_img)
            if actual > fs_size:
                print("merge_flash: filesystem image %d > partition %d, skipping" % (actual, fs_size))
            else:
                segments.append((hex(fs_offset), fs_img))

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
