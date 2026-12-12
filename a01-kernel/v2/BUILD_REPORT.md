# A01 kernel v2 — BUILD REPORT

Samsung Galaxy A01 SM-A015M (a01q), LineageOS 22 / Android 15.
Goal: kernel with user namespaces enabled so Flatpak / bubblewrap can work,
built from the exact a01q open-source kernel, with root from built-in
KernelSU-Next (no Magisk patching — patching the v1 kernel with Magisk
bootlooped the phone).

Date built: 2026-12-10 (UTC). Built on Muse's VM, never tested on a
physical A01. It may bootloop. Read the caveats at the end before flashing.

## Deliverables

- `boot-a01q-userns.img` — 67,108,864 bytes, SHA-256
  `83771692b234e14bbfef75b2a68649566b33fd6df541fb08d7caaa7f8d5b1040`
  Flash in TWRP: Install > Install Image > Boot.
- `a01q-kernel-userns-twrp.zip` — 15,357,337 bytes, SHA-256
  `db16824e2d365ae3e0b4389de21b165ed085856af64c8a029a49bd94cadaabcc`
  Contains the same image. Its update-binary first backs up the current
  boot partition to `/sdcard/boot-stock-backup.img` (only if that file does
  not already exist), then writes the new image. Verified: the image
  extracted from the zip has the same SHA-256 as `boot-a01q-userns.img`.
- `BUILD_REPORT.md` — this file.
- Also in this folder: `config-v2-final` (the .config used),
  `config-release`, `Image-new`, `build*.log`.

The known-good original boot.img is NOT in this folder; it stays at
`~/workspace/a01-kernel/boot.img`
(SHA-256 `ae262ea01d1dbb73d66d38937b8190b7c5e299413c424930dd48a4d1cfc8bc80`).
Keep it safe — it is the restore image if this kernel bootloops.

## Source

- Kernel tree: https://github.com/ifoodplayer/android_kernel_samsung_a01q
  Branch `lineage-19.1`, commit
  `ac651337be4d493f059339c3163546ccc20d5fa2`
  ("a01q: defconfig: build-in all drivers"). This is the exact a01q tree,
  not the Xiaomi msm8937 tree used for v1.
- Release used as reference: v1.0.0-KernelSU
  (https://github.com/ifoodplayer/android_kernel_samsung_a01q/releases/tag/v1.0.0-KernelSU).
  Its boot.img was downloaded and inspected: kernel 4.9.227-KernelSU+,
  built with clang 10.0.6, 2026-02-17. Its two DTBs are byte-identical to
  the DTBs in Lizi's original LineageOS boot.img.
- KernelSU-Next: tag **v1.1.1**, commit
  `0d6bdc63` ("New Crowdin updates (#806)", 2025-09-22), integrated with
  the project's own `kernel/setup.sh`. Build log prints
  `-- KernelSU-Next version: 12851` — exactly the version in the release
  notes (10000 + 2651 git commits + 200).

### Why v1.1.1 and not the latest KernelSU-Next

The first attempt used the latest KernelSU-Next (v3.4.2). It does not
compile on kernel 4.9 (`syscall_fn_t` undefined on arm64 4.9). The
legacy branch (v3.4.0-legacy) also failed: it includes headers that
only exist from 4.11/4.14 on, uses `kvmalloc` (only from 4.12), and
calls `kernel_write`/`kernel_read` with the new signatures. Patching
those files kept cascading, so the build was pinned to v1.1.1 — the
exact version the release shipped. v1.1.1 is 4.9-era code (kprobe
hooks) and compiled cleanly. No v3.x code remains in this build.

## Config base

Base config = IKCONFIG extracted from the ifoodplayer release boot.img
(`config-release`). It is **byte-identical** (diff: 0 lines) to the config
extracted from Lizi's original LineageOS boot.img
(`~/workspace/a01-kernel/config-extracted`). So the release kernel was
built from this same config, and this build keeps it — including all
Samsung/a01q drivers. Nothing Samsung-specific was dropped (unlike v1,
which lost ~95 Samsung options): `CONFIG_SEC_A01Q_PROJECT=y`,
`CONFIG_MACH_A01Q_EUR_OPEN=y`, `CONFIG_TOUCHSCREEN_FTS_1695=y`,
`CONFIG_TOUCHSCREEN_GX=y`, `CONFIG_TOUCHSCREEN_NT36xxx_HOSTDL_SPI=y`,
`CONFIG_SEC_NFC=y`, `CONFIG_SDFAT_FS=y` are all still enabled.
The tree's own `a01q_open_defconfig` was NOT used (it differs from the
release config in 42 lines).

## Config changes (vs. the release/original config)

Only these, plus their automatic dependencies:

- `CONFIG_USER_NS=y` (was not set — the Flatpak blocker)
- `CONFIG_PID_NS=y` (was not set)
- `CONFIG_SYSVIPC=y` (was not set; pulls in `CONFIG_IPC_NS=y`,
  `CONFIG_SYSVIPC_SYSCTL=y`, `CONFIG_SYSVIPC_COMPAT=y`)
- `CONFIG_CGROUP_DEVICE=y` (was not set)
- `CONFIG_KPROBES=y` (was not set — KernelSU needs it; the release
  kernel had it off, which is why its KernelSU printed
  "KPROBES is disabled, KernelSU may not work". Also pulls in
  `CONFIG_KRETPROBES=y`, `CONFIG_PROBE_EVENTS=y`, `CONFIG_KPROBE_EVENT=y`)
- `CONFIG_KSU=y`, `CONFIG_KSU_KPROBES_HOOK=y`,
  `CONFIG_KSU_LSM_SECURITY_HOOKS=y` (KernelSU-Next, as shipped by the
  tree; `CONFIG_KSU_DEBUG=n`, `CONFIG_KSU_ALLOWLIST_WORKAROUND=n`)

Already enabled in the base config and kept:
`CONFIG_NAMESPACES=y`, `CONFIG_UTS_NS=y`, `CONFIG_NET_NS=y`,
`CONFIG_CGROUPS=y`, `CONFIG_SECCOMP=y`, `CONFIG_SECCOMP_FILTER=y`,
`CONFIG_OVERLAY_FS=y`, `CONFIG_TMPFS_POSIX_ACL=y`, `CONFIG_EXT4_FS=y`,
`CONFIG_IKCONFIG=y`, `CONFIG_IKCONFIG_PROC=y`.
`CONFIG_DEVPTS_MULTIPLE_INSTANCES` and `CONFIG_USER_NS_UNPRIVILEGED`
do not exist in kernel 4.9, so they could not be set.

## Toolchain and build

- `aarch64-linux-gnu-gcc` 13.3.0 (Ubuntu 24.04), `ARCH=arm64`,
  `make -j4 Image.gz`. (A runtime restart mid-build wiped the apt
  toolchain; it was reinstalled from the local apt cache.)
- Final successful build: build12 (after a `make clean`) + build13
  (relink only, for the IKCONFIG fix). Both exit 0.

## Build fixes (minimal, recorded)

All are Makefile `-I` include-path additions, except where noted:

1. `drivers/bluetooth/Makefile`: `-Idrivers/bluetooth`
   (`btfm_slim.c` includes `<btfm_slim.h>`).
2. `drivers/gpu/msm/Makefile`: `-Idrivers/gpu/msm`
   (`kgsl_trace.h` for the tracepoint header).
3. `drivers/input/input_booster.c`: `int is_ib_init_succeed()` →
   `int is_ib_init_succeed(void)` (gcc 13 `-Werror=strict-prototypes`).
4. `drivers/media/platform/msm/camera_v2/common/Makefile`:
   `-Idrivers/media/platform/msm/camera_v2/common`
   (`msm_camera_tz_util.h`).
5. `drivers/media/platform/msm/camera_v2/isp/Makefile`:
   `-Idrivers/media/platform/msm/camera_v2/isp`
   (`trace/events/msm_cam.h` includes `"msm_isp.h"`).
6. `drivers/media/platform/msm/camera_v2/sensor/io/Makefile`:
   `-Idrivers/media/platform/msm/camera_v2/sensor/io`
   (`sensor/msm_sensor.h` includes `"msm_camera_i2c.h"`).
7. `drivers/platform/msm/ipa/ipa_v2/Makefile`:
   `-Idrivers/platform/msm/ipa/ipa_v2` (`ipa_trace.h`).
8. `drivers/platform/msm/ipa/ipa_clients/Makefile`:
   `-Idrivers/platform/msm/ipa/ipa_clients` (`rndis_ipa_trace.h`).
9. `drivers/usb/gadget/Makefile`:
   `-I$(srctree)/drivers/usb/gadget` (`<function/u_ncm.h>`).
10. `kernel/Makefile`: the embedded IKCONFIG blob was hardcoded to
    `arch/arm64/configs/samsung/a01q_eur_open_defconfig`, so
    `/proc/config.gz` showed the stock config even though the build
    used `.config` (same trap as v1). Changed to `$(KCONFIG_CONFIG)`.
11. `CONFIG_KSU_ALLOWLIST_WORKAROUND=n` set explicitly in `.config`
    and resolved with non-interactive `make olddefconfig` (the
    legacy-branch build had aborted on an interactive prompt for it).

No other source code was changed. No Samsung drivers were disabled.

## Verification (all checked on the VM, before delivery)

- Built `Image.gz`: 13,569,073 bytes; decompressed Image: 40,772,096 bytes.
- Kernel version string in the new Image:
  `Linux version 4.9.227+ (root@htch-runtime) (gcc version 13.3.0
  (Ubuntu 13.3.0-6ubuntu2~24.04.1) ) #2 SMP PREEMPT Thu Dec 10 23:48:41
  UTC 2026`.
- IKCONFIG extracted from the new Image (`config-new`) is identical to
  the build `.config` (diff: 0 lines): `CONFIG_USER_NS=y`,
  `CONFIG_PID_NS=y`, `CONFIG_IPC_NS=y`, `CONFIG_SYSVIPC=y`,
  `CONFIG_CGROUP_DEVICE=y`, `CONFIG_KPROBES=y`, `CONFIG_KSU=y`,
  `CONFIG_KSU_KPROBES_HOOK=y`.
- `vmlinux`/`System.map` contain `create_user_ns`, `unshare_userns`,
  `userns_may_setgroups`, and 84 `ksu_*` symbols
  (`ksu_handle_execveat`, `ksu_set_app_profile`, ...). The Image
  contains 172 `KernelSU` strings.
- Repacked `boot-a01q-userns.img`: 67,108,864 bytes (same size as the
  original), Android bootimg, page 2048, header version 2, name
  `msm8937`, cmdline byte-identical to the original (no
  `buildvariant=` suffix), header identical to the original except
  `kernel_size`. Ramdisk byte-identical to the original (SHA-256
  `8f3eba44bd974bf06b4d4b7ac4b38188c28fabebeb747f0fb5faeadf6e0ff25e`).
  Both DTBs byte-identical to the originals (302,190 + 306,723 bytes).
  Kernel inside the image is byte-identical to the built `Image.gz`.
  Trailing padding is all zero. Same layout as the v1 repack, which booted.
- TWRP zip: image extracted from it matches the `.img` SHA-256;
  update-binary backs up boot to `/sdcard/boot-stock-backup.img`
  first (if not already there) and checks the image size (67,108,864)
  before flashing.

## How to flash (only if you accept the risk)

1. In TWRP, back up Boot, and keep the original `boot.img` safe
   (the zip also backs up boot to `/sdcard/boot-stock-backup.img`).
2. Flash `a01q-kernel-userns-twrp.zip` in TWRP, or flash
   `boot-a01q-userns.img` via Install > Install Image > Boot.
3. Do NOT patch this image with Magisk. Root comes from the built-in
   KernelSU-Next: install the **KernelSU Next Manager** app matching
   driver version **12851** (the v1.1.x-era manager). A newer manager
   may not recognise this driver version.
4. If it boots, test in Termux as root:
   `unshare --user --map-root-user sh -c 'id'` — it should print
   `uid=0(root)` instead of `unshare failed: Invalid argument`.
   Also check `zcat /proc/config.gz | grep CONFIG_USER_NS` shows `=y`.
5. If it bootloops, or touch/display do not work: in TWRP restore the
   Boot backup, or flash the original `boot.img` (Install Image >
   Boot), or restore `/sdcard/boot-stock-backup.img`.

## Caveats (honest)

- Never booted or tested on a physical A01. It may bootloop, like v1
  did after Magisk patching (this time there is no Magisk involved,
  but the risk remains: different toolchain — gcc 13.3.0 vs the
  release's clang 10.0.6 — and a rebuilt KernelSU-Next).
- The v1 kernel (Xiaomi tree) booted; this v2 uses the correct a01q
  tree and the release's own config, so the odds are better — but
  that is not a guarantee. Touch, camera, sensors, NFC, exFAT should
  work (Samsung drivers kept), but none was tested on hardware.
- KernelSU-Next v1.1.1 is old (Sep 2025). It is the version the
  release shipped, which is why it was chosen over v3.x, which does
  not compile on kernel 4.9. Use the matching old manager app
  (version 12851); do not expect the latest manager to work.
- Flatpak / bubblewrap in userspace was never tested — only the kernel
  side (namespaces, cgroups, seccomp, overlayfs) is enabled. The
  Alpine chroot may still fail for dbus / graphical-session reasons
  even with `USER_NS` enabled.
- If it boots but KernelSU does not appear in the manager, the most
  likely cause is a manager/driver version mismatch (it must be the
  12851-era KernelSU Next Manager).
