# A01 kernel rebuild — USER_NS for Flatpak

**Status: BUILT and verified on this VM. NEVER tested on a physical A01.
Do NOT flash without a backup of the original boot.img.**

## Deliverables

- [boot-userns.img](sandbox://workspace/a01-kernel/boot-userns.img) — 67,108,864 bytes,
  SHA-256 `7e2bc3b37a40734e4cae77c7f9478242204bad92dd026ced6854b38573ee129d`
  Flash via TWRP: Install > Install Image > select `boot-userns.img` > Boot.
- [a01-kernel-userns-twrp.zip](sandbox://workspace/a01-kernel/a01-kernel-userns-twrp.zip) — 15 MB,
  flashable zip with the same image. Its update-binary backs up the current
  boot partition to `/sdcard/boot-stock-backup.img` (only if not already
  there) and then writes the new image to the boot partition.
  The zip was NOT tested in TWRP — the .img path is the primary deliverable.
- Original, verified boot.img: [boot.img](sandbox://workspace/a01-kernel/boot.img)
  (64 MB, SHA-256 `ae262ea01d1dbb73d66d38937b8190b7c5e299413c424930dd48a4d1cfc8bc80`).
  Keep this as the restore image.

## Device / original kernel

- Samsung Galaxy A01 SM-A015M (a01q, msm8937 / Snapdragon 439),
  LineageOS 22 unofficial, Android 15.
- Original kernel: Linux 4.9.227-g412227179, built by peridot@ServerHive
  with clang 16.0.2. Gzip kernel 13,046,537 bytes, decompressed Image
  38,892,032 bytes. Bootimg: page 2048, name `msm8937`, header v2,
  cmdline includes `androidboot.selinux=permissive`.
- Extracted config ([config-extracted](sandbox://workspace/a01-kernel/config-extracted))
  confirmed the blocker: `# CONFIG_USER_NS is not set`,
  `# CONFIG_PID_NS is not set`.

## Source used (NOT the exact a01q source — read this)

- Repo: `https://github.com/Neternels/android_kernel_xiaomi_msm8937`,
  branch `11.0`, commit `9bd1c5886084369e33e9a28b62f291ec2fcd5e81`
  ("defconfig: nethunterize the kernel").
- Version 4.9.227 — exact sublevel match with the original kernel.
- This is a **Xiaomi msm8937 tree (santoni)**, not the Samsung a01q source.
  No exact source for commit `g412227179` was found in web search.
  The tree was used because it is the closest 4.9.227 msm8937 tree available.

## Config changes (base = extracted original config)

Enabled for Flatpak / bubblewrap:

- `CONFIG_USER_NS=y` (was not set — the actual blocker)
- `CONFIG_PID_NS=y` (was not set)
- `CONFIG_SYSVIPC=y` + `CONFIG_IPC_NS=y` (IPC_NS needs SYSVIPC; both were off)

Everything else was left as in the original config, except:

- `CONFIG_BTFM_SLIM` / `CONFIG_BTFM_SLIM_WCN3990` disabled — the tree's
  `drivers/bluetooth/btfm_slim.c` includes `<btfm_slim.h>` which the tree
  cannot resolve; nothing else selects it, and the A01 BT stack does not
  use it. Bluetooth itself was not disabled.
- 95 Samsung-specific options were dropped by `make olddefconfig` because
  their Kconfigs do not exist in this Xiaomi tree. The important ones:
  `CONFIG_MACH_A01Q_EUR_OPEN`, `CONFIG_SEC_A01Q_PROJECT`,
  `CONFIG_TOUCHSCREEN_FTS_1695`, `CONFIG_TOUCHSCREEN_GX`,
  `CONFIG_TOUCHSCREEN_NT36xxx_HOSTDL_SPI`, the Goodix `CONFIG_GTP_*`
  options, `CONFIG_SENSORS_A96T346`, `CONFIG_SEC_NFC*`,
  `CONFIG_SDFAT_FS`, `CONFIG_USB_G_ANDROID` / Samsung USB composite,
  `CONFIG_SEC_*` debug options. **Consequence: touchscreen, sensors, NFC
  and exFAT may not work with this kernel.** The original Samsung DTBs
  are reused, but the drivers for those devices are not in this tree
  (generic Goodix/FocalTech drivers are present, whether they bind to
  the A01 hardware is untested).

## Tree fixes applied (Makefile -I flags, no code changes)

The Xiaomi tree is missing include paths that its own drivers need
(each failure was hit in turn during the build):

- `drivers/gpu/msm/Makefile`: added `-Idrivers/gpu/msm`
  (kgsl_trace.h / adreno_trace.h)
- `drivers/media/platform/msm/camera_v2/common/Makefile`: added
  `-Idrivers/media/platform/msm/camera_v2/common` (msm_camera_tz_util.h)
- `drivers/media/platform/msm/camera_v2/isp/Makefile`: added
  `-Idrivers/media/platform/msm/camera_v2/isp` (msm_isp.h)
- `drivers/media/platform/msm/camera_v2/sensor/io/Makefile`: added
  `-Idrivers/media/platform/msm/camera_v2/sensor/io` (msm_camera_i2c.h)
- `drivers/platform/msm/ipa/ipa_v2/Makefile`: added
  `-Idrivers/platform/msm/ipa/ipa_v2` (ipa_trace.h)
- `drivers/platform/msm/ipa/ipa_clients/Makefile`: added
  `-Idrivers/platform/msm/ipa/ipa_clients` (rndis_ipa_trace.h)
- `drivers/usb/gadget/Makefile`: added `-I$(srctree)/drivers/usb/gadget`
  (function/u_ncm.h)
- `kernel/Makefile`: the tree hardcodes the embedded config blob to
  `arch/arm64/configs/santoni_treble_defconfig`, so `/proc/config.gz`
  would have shown the wrong (santoni) config. Changed to
  `$(KCONFIG_CONFIG)` (upstream behaviour) so the embedded config is
  the real one. This also exposed that the first successful build
  really did have USER_NS compiled in (symbols `create_user_ns`,
  `unshare_userns` present in vmlinux) even though its IKCONFIG blob
  still said otherwise.

## Toolchain

- `aarch64-linux-gnu-gcc` 13.3.0 (Ubuntu 24.04). Original kernel used
  clang 16.0.2; clang 18 is present on the VM but gcc 13 was used.
- Build command:
  `make ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- -j4 Image.gz`
- Build history: 8 attempts. Failures were, in order: missing
  `btfm_slim.h`, missing `kgsl_trace.h`, missing `msm_camera_tz_util.h`,
  missing `msm_isp.h` / `ipa_trace.h` / `rndis_ipa_trace.h`, missing
  `msm_camera_i2c.h`, missing `function/u_ncm.h` — all fixed as above.
  A runtime restart mid-build wiped the apt-installed toolchain; it was
  reinstalled from the local apt cache with `dpkg -i
  /var/cache/apt/archives/*.deb` (the system `apt-get update` was stuck
  for a long time holding the apt lock).

## Verification (on this VM only)

- New kernel: `Linux version 4.9.227 (root@htch-runtime) (gcc version
  13.3.0 (Ubuntu 13.3.0-6ubuntu2~24.04.1) ) #2 SMP PREEMPT Thu Dec 10
  21:40:07 UTC 2026`
- Image.gz 13,337,762 bytes; decompressed Image 37,736,960 bytes.
- Embedded IKCONFIG (after the kernel/Makefile fix):
  `CONFIG_USER_NS=y`, `CONFIG_PID_NS=y`, `CONFIG_IPC_NS=y`,
  `CONFIG_SYSVIPC=y`, `CONFIG_LOCALVERSION=""`.
- vmlinux contains `create_user_ns`, `unshare_userns`,
  `userns_may_setgroups`.
- Repacked boot.img: header v2, page 2048, name `msm8937`, same cmdline
  as original, kernel_size 13,337,762, ramdisk byte-identical to the
  original (SHA-256 checked), original DTBs reused at their new offsets
  (DTB1 302,190 bytes, DTB2 306,723 bytes, both magic `d00dfeed`),
  total size 67,108,864 bytes. `file` reports: Android bootimg, kernel,
  ramdisk, page size 2048.

## NOT verified

- Never booted on a physical A01. It may bootloop, lose touchscreen,
  camera, sensors, NFC, exFAT, or Bluetooth.
- Flatpak / bubblewrap was never run on it. The kernel side is ready;
  the userspace side (Alpine chroot, Flatpak, display) is untested.
- The TWRP zip was never flashed in TWRP.

## How to flash / restore (TWRP)

1. In TWRP, back up Boot (and keep the original `boot.img` from this
   folder somewhere safe — it is the only known-good restore).
2. Flash `boot-userns.img` via Install > Install Image > Boot,
   or flash `a01-kernel-userns-twrp.zip` (it also backs up the current
   boot to `/sdcard/boot-stock-backup.img` first).
3. Reboot to system.
4. Test in Termux (as root):
   `unshare --user --map-root-user sh -c 'id'`
   It should print `uid=0(root)` instead of
   `unshare: unshare failed: Invalid argument`.
   Then test Flatpak in the Alpine chroot.
5. If bootloop / no touch / no display: reboot to TWRP and restore
   the original boot.img (Install Image > Boot), or restore the
   `/sdcard/boot-stock-backup.img` made by the zip.
