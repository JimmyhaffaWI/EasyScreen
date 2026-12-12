"""PlatformIO post-build script: next to firmware.bin, write the two files a release needs.

  <env>-full-0x0.bin   bootloader + partition table + boot_app0 + app merged into one image to flash at address 0x0
                       (the installer page and any USB flasher use this one)
  <env>-update.bin     the app image alone, for Wi-Fi updates (display > Software Update, or the /update page)

Both land in .pio/build/<env>/. The merge uses the build's own flash settings, so it works for every chip and board.
CI collects them (see .github/workflows/release.yml); locally: pio run -e cyd && ls .pio/build/cyd/*.bin
"""
import os
import shutil
import subprocess
import sys

Import("env")  # noqa: F821  (provided by PlatformIO / SCons)


def release_images(source, target, env):
    name = env["PIOENV"]
    build = env.subst("$BUILD_DIR")
    app = str(target[0])
    board = env.BoardConfig()
    mcu = board.get("build.mcu", "esp32")
    images = [(env.subst(off), env.subst(path)) for off, path in env.get("FLASH_EXTRA_IMAGES", [])]
    images.append((env.subst("$ESP32_APP_OFFSET"), app))
    esptool = os.path.join(env.PioPlatform().get_package_dir("tool-esptoolpy") or "", "esptool.py")
    full = os.path.join(build, name + "-full-0x0.bin")
    cmd = [env.subst("$PYTHONEXE"), esptool, "--chip", mcu, "merge_bin", "-o", full,
           "--flash_mode", env.subst("${__get_board_flash_mode(__env__)}"),
           "--flash_freq", env.subst("${__get_board_f_image(__env__)}"),
           "--flash_size", board.get("upload.flash_size", "4MB")]
    for off, path in images:
        cmd += [off, path]
    subprocess.run(cmd, check=True, stdout=subprocess.DEVNULL)
    shutil.copyfile(app, os.path.join(build, name + "-update.bin"))
    print("Release images: %s-full-0x0.bin (%d bytes), %s-update.bin (%d bytes)" % (
        name, os.path.getsize(full), name, os.path.getsize(app)))


env.AddPostAction("$BUILD_DIR/${PROGNAME}.bin", release_images)  # noqa: F821
