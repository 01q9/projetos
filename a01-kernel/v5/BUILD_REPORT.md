# A01 kernel v5 — BUILD REPORT (built from the source defconfig)

Samsung Galaxy A01 SM-A015M (a01q), LineageOS 22 / Android 15.
Goal: fix the WiFi that died on the v2/v3/v4 kernels, by building from the
tree's own defconfig instead of the config extracted from a boot.img.
Built on Muse's VM, 2026-12-11 (UTC). Never tested on a physical A01.

## What changed vs v4 — config base, not the toolchain

- **Base config: `arch/arm64/configs/a01q_open_defconfig`, used directly**
  (`make ARCH=arm64 a01q_open_defconfig`). v2/v3/v4 instead used the
  IKCONFIG extracted from a boot.img as base. That extracted config has
  `# CONFIG_PRONTO_WLAN is not set`; the source defconfig has
  `CONFIG_PRONTO_WLAN=y`. PRONTO is the WCNSS WiFi firmware path, and on
  v2/v3/v4 the driver loaded the NV file, then failed with
  `no space available for smd frame` / `Failed to get WLAN MAC address`
  and created no wlan0 interface. PRONTO off is the prime suspect.
- **Toolchain: unchanged from v4** — Ubuntu clang 14.0.6
  (`CC=clang-14`, `CROSS_COMPILE=aarch64-linux-gnu-`,
  `GCC_TOOLCHAIN_DIR=.../toolchain/bin/`), same GNU-as workaround as v4.
  The release kernel used clang 10.0.6 NDK; clang 14 was the closest
  available on the VM.

## Config changes (vs. the defconfig)

Only these, plus their automatic dependencies (full diff in
`config-v5-defconfig` vs `config-v5-final`, 135 lines, mostly
olddefconfig normalization — reordering, dropped obsolete options,
watchdog section collapsing):

- `CONFIG_USER_NS=y` (was not set — the Flatpak blocker)
- `CONFIG_PID_NS=y` (was not set)
- `CONFIG_SYSVIPC=y` (was not set; pulls in `CONFIG_IPC_NS=y`,
  `CONFIG_SYSVIPC_SYSCTL=y`, `CONFIG_SYSVIPC_COMPAT=y`)
- `CONFIG_CGROUP_DEVICE=y` (was not set)
- `CONFIG_KPROBES=y` (was not set; pulls in `CONFIG_KRETPROBES=y`,
  `CONFIG_KPROBE_EVENT=y`, `CONFIG_PROBE_EVENTS=y`, `CONFIG_BPF_EVENTS=y`)
- `CONFIG_LOCALVERSION="-KernelSU"` (was `""`)
- `CONFIG_LOCALVERSION_AUTO` turned **off** (was `y` in the defconfig).
  Required: with it on, `scripts/setlocalversion` produces
  `4.9.227-KernelSU-gac651337b-dirty` (no annotated tags in the tree),
  not the release-matching `4.9.227-KernelSU+`. v2–v4 also had it off.
- KernelSU-Next: **not a change** — the tree's `drivers/kernelsu/Kconfig`
  defaults `CONFIG_KSU` to `y`, so the defconfig build already has
  `CONFIG_KSU=y`, `CONFIG_KSU_LSM_SECURITY_HOOKS=y`,
  `CONFIG_KSU_DEBUG=n`, `CONFIG_KSU_ALLOWLIST_WORKAROUND=n`; enabling
  `CONFIG_KPROBES` also turns on `CONFIG_KSU_KPROBES_HOOK=y` (default y).
  KSU was NOT re-pulled: build log prints
  `-- KernelSU-Next version: 12851` (v1.1.1, same as v2–v4).

Kept from the defconfig and verified: `CONFIG_PRONTO_WLAN=y`,
`CONFIG_PRIMA_WLAN_LFR=y`, `CONFIG_PRIMA_WLAN_LFR_MBB=y`,
`CONFIG_WLAN_FEATURE_SAE=y`, `CONFIG_QCOM_TDLS=y`,
`CONFIG_WLAN_FEATURE_11W=y`, `CONFIG_ENABLE_LINUX_REG=y`,
`CONFIG_WCNSS_CORE=y`, `CONFIG_WCNSS_CORE_PRONTO=y`,
`CONFIG_WCNSS_MEM_PRE_ALLOC=y`, `CONFIG_SEC_A01Q_PROJECT=y`,
`CONFIG_MACH_A01Q_EUR_OPEN=y`.

Note: the defconfig differs from the v4 (extracted-config) config in
other small ways too (e.g. `CONFIG_WATCHDOG=n` vs v4's `y`,
`CONFIG_MSM_RDBG=y` vs v4's `m`, `CONFIG_EFIVAR_FS`/`CONFIG_BRIDGE_NETFILTER`
`y` vs `m`, TCP congestion `y` vs `m`) — those are the defconfig's own
values, kept as-is.

## Source / toolchain

- Tree: ifoodplayer/android_kernel_samsung_a01q, branch lineage-19.1,
  commit ac651337b (the v2 tree in `~/workspace/a01-kernel-v2/kernel-src`,
  reused in place, not re-cloned). Same Makefile `-I` fixes and same
  KernelSU-Next v1.1.1 as v2–v4. No new build-system fixes were needed.
- Build: one clean run, `BUILD EXIT=0` (build1.log). `LD vmlinux`,
  `OBJCOPY Image`, `GZIP Image.gz`. Image 40,772,096+ bytes class,
  Image.gz 13,443,381 bytes.

## Verification (all passed)

- Version string: `Linux version 4.9.227-KernelSU+ (root@htch-runtime)
  (Ubuntu clang version 14.0.6) #5 SMP PREEMPT Fri Dec 11 06:04:18 UTC 2026`
  — matches the release kernel's `4.9.227-KernelSU+`.
- Final config: `PRONTO_WLAN=y`, `USER_NS=y`, `PID_NS=y`, `KSU=y`,
  `KPROBES=y`, `LOCALVERSION="-KernelSU"`. IKCONFIG extracted from the
  new Image is byte-identical to `config-v5-final` (diff 0 lines).
- vmlinux has `create_user_ns`, `unshare_userns`,
  `userns_may_setgroups`, 85 `ksu_*` symbols.
- Repack: 67,108,864 bytes, Android bootimg, page 2048, header v2, name
  `msm8937`. Header byte-identical to the original except `kernel_size`
  (13,443,381). Cmdline byte-identical. Kernel section byte-identical to
  the built Image.gz (SHA-256
  `af386714b51d1b5b6c9bc5505299b867256bf85f91453221df429d2acf90c361`).
  Ramdisk byte-identical (SHA-256 `8f3eba44…`). Both DTBs byte-identical
  (302,190 + 306,723). Trailing padding all zero.
- TWRP zip: image extracted from it matches the `.img` SHA-256;
  update-binary backs up boot to `/sdcard/boot-stock-backup.img`
  first if not already there, checks size 67,108,864.

## Deliverables (in `~/workspace/a01-kernel-v5/`)

- `boot-a01q-userns-v5.img` — 67,108,864 bytes, SHA-256
  `881c85980af936d5e47bc0bc449721cec6644592b1222566ae8124914d7d7835`
- `a01q-kernel-userns-v5-twrp.zip` — 15,231,527 bytes, SHA-256
  `b9232a499f7c21851bd2b88d7e87747fc0a30291ec6134be03cb31cd3187acd8`
  (same image inside)
- `BUILD_REPORT.md` (this file)

## Caveats

- **Never tested on a physical A01.** The PRONTO_WLAN fix is a
  hypothesis until Lizi tests WiFi: if `ip a` now shows wlan0 and WiFi
  connects, it was PRONTO. If WiFi is still dead, the cause is elsewhere
  (e.g. a WCNSS driver code difference between this tree and the release
  build, or a DTB difference) and the next step is comparing dmesg on the
  release kernel vs v5.
- Do NOT patch with Magisk — root is the built-in KernelSU-Next; the
  manager must match driver 12851 (v1.1.1-era APK,
  `KernelSU_Next_v1.1.1_12851-release.apk`).
- Flash in TWRP (Install Image > Boot, or the zip, which backs up boot
  first). Restore via TWRP Boot backup or the original
  `~/workspace/a01-kernel/boot.img` if it bootloops.
- Test after booting: `ip a | grep wlan` (wlan0 should exist),
  then `unshare --user --map-root-user sh -c 'id'` in Termux as root
  (expect `uid=0(root)`).
