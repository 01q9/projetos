# A01 kernel v8 — BUILD REPORT (overclock-unlock)

Samsung Galaxy A01 SM-A015M (a01q), SDM439, LineageOS 22 / Android 15.
Goal: unlock CPU frequency ceilings to the top OPP steps already in
the DT tables. Authorized by Lizi 2026-12-12 18:41 -03:
"Monta, destrava aos degraus ate o teto".
Built on Muse's VM, 2026-12-12 (UTC). **Never tested on a physical A01.**

## Device evidence / where the cap comes from

Measured on device (v7): cpu0 cluster
`960000 1305600 1497600 1708800 1958400 2016000`, scaling_max_freq
capped at 1708800; cpu4 cluster
`768000 998400 1171200 1305600 1459200`, capped at 1171200.
Governor schedutil (set by userspace; config default unchanged).

- DT source `arch/arm64/boot/dts/qcom/sdm439.dtsi`:
  `qcom,cpufreq-table-0` tops at 2016000, `qcom,cpufreq-table-4`
  at 1459200. Speed-bin voltage corners already define these steps
  (e.g. `qcom,speed4-bin-v0-c1`: 1958400000 corner 5,
  2016000000 corner 6; c0: 1459200000 corner 5). The device table
  (no 1804800, has 1958400/2016000) matches the speed4 bin after
  `clk_round_rate` filtering in `qcom-cpufreq.c`.
- `msm_cpufreq_init` sets policy max = table max via
  `cpufreq_table_validate_and_show`, so the kernel starts unlocked;
  the 1708800/1171200 caps are written to `scaling_max_freq` by
  userspace (vendor init/power HAL) after boot. The boot ramdisk
  contains no scaling_max_freq writes.
- Boot DTBs are the original extracted ones (repack keeps them
  byte-identical), so a DT-only change would have no effect; the
  unlock is done in the cpufreq core instead.

## Base — v7, unchanged

- Source: same tree as v5/v6/v7 (`~/workspace/a01-kernel-v2/kernel-src`,
  ifoodplayer/android_kernel_samsung_a01q, lineage-19.1), with v6
  statx + v7 STATX_MNT_ID/UNIQUE patches already applied.
- Config: identical to `config-v7-final` (diff: 0 lines).
  PRONTO_WLAN=y, USER_NS=y, PID_NS=y, SYSVIPC=y, CGROUP_DEVICE=y,
  KPROBES=y, KSU=y, LOCALVERSION="-KernelSU" all kept. Defconfig
  base a01q_open_defconfig lineage, never extracted IKCONFIG.
- Toolchain: Ubuntu clang 14.0.6 (`CC=clang-14`,
  `CROSS_COMPILE=aarch64-linux-gnu-`,
  `GCC_TOOLCHAIN_DIR=.../a01-kernel-v7/toolchain/bin/`).
  Build EXIT=0. Image 41,005,568 bytes, Image.gz 13,448,472 bytes.
- KernelSU-Next version 12851 in build log (pinned v1.1.1).
- No mount_setattr/openat2/clone3/WireGuard (cancelled/deferred;
  the old cancelled v8 attempt is in `cancelled-mount-setattr/`).

## What changed vs v7 — 1 file (patch: overclock-unlock.patch)

`drivers/cpufreq/cpufreq.c`: replaced the generic
`store_one(scaling_max_freq, max)` with a custom
`store_scaling_max_freq` that clamps any sysfs scaling_max_freq
write up to `policy->cpuinfo.max_freq` (the existing table top:
2016000 cpu0 cluster / 1459200 cpu4 cluster) and records that in
`user_policy.max`. Userspace caps below the table top no longer
stick. **No new frequencies or voltages invented** — only existing
OPP steps with existing speed-bin voltage corners become reachable.

Preserved safety paths:
- Thermal cooling still clips `policy->max` independently via the
  CPUFREQ_ADJUST notifier in `drivers/thermal/cpu_cooling.c`.
- Governor (schedutil on device) still scales down when idle;
  scaling_min_freq writes unchanged.
- Side effect, stated plainly: manual scaling_max_freq caps below
  the table top are also ignored while on v8.

## Verification (all passed)

- Version: `Linux version 4.9.227-KernelSU+ (root@htch-runtime)
  (Ubuntu clang version 14.0.6) #8 SMP PREEMPT Sat Dec 12 22:14:54 UTC 2026`
- Config diff vs v7-final: 0 lines. IKCONFIG extracted from built
  Image.gz byte-identical to `config-v8-final`;
  PRONTO_WLAN=y and USER_NS=y present in IKCONFIG.
- System.map: `store_scaling_max_freq` at ffffff8008b3ebc4,
  `sys_statx` present, 85 `ksu_*` symbols.
- Disassembly of `store_scaling_max_freq`: loads user_policy.min
  and cpuinfo.max_freq, stores both into new_policy, calls
  `cpufreq_set_policy`, then writes cpuinfo.max_freq back to
  user_policy.max. The written sysfs value is never parsed.
- Repack: 67,108,864 bytes, header/ramdisk/DTBs byte-identical to
  original except kernel_size (13,448,472), same method as v7.
  Kernel section SHA-256
  `ff9d119b1715ae382a28cc49484355b2703657f251916290419a2d3a0d825cce`.
- TWRP zip: image extracted from it matches the .img SHA-256;
  update-binary backs up boot to `/sdcard/boot-stock-backup.img`
  first if not already there, checks size 67,108,864.
- Build log noise: two `expr: syntax error` lines mid-build,
  identical in v6/v7 logs (pre-existing, build EXIT=0). Registered
  as a GitHub issue per Lizi's instruction.

## Deliverables (in `~/workspace/a01-kernel-v8/`)

- `boot-a01q-userns-v8.img` — 67,108,864 bytes, SHA-256
  `20ec6678ae0f0ad5200d9644a1503a7f8a3bbed57947114652699d14e736535f`
- `a01q-kernel-userns-v8-twrp.zip` — 15,235,105 bytes, SHA-256
  `9a28a788113b9f2eded0429e16b1459d232ac7aec6a71831ca39487ef71ecda6`
  (same image inside)
- `BUILD_REPORT.md` (this file), `overclock-unlock.patch`,
  `build1.log`, `config-v8-final`, `repack.py`, `Image-new`,
  `Image-new.gz`

## Caveats / risks

- **Never tested on a physical A01.** Expected after flashing:
  `scaling_max_freq` reads 2016000 (cpu0) / 1459200 (cpu4) even
  after userspace tries to cap it; schedutil may then use
  1958400/2016000 and 1305600/1459200 under load.
- Higher top steps = more heat, more battery drain, possible
  instability/reboots under sustained load, especially on a 2 GB
  device already under memory pressure. Thermal throttling should
  still engage, but that is unverified on device.
- **Before flashing: TWRP backup of the current v7 boot**
  (named, e.g. boot-v7-bom). The zip's
  `/sdcard/boot-stock-backup.img` is only created if absent and
  may hold an older boot.
- Do NOT patch with Magisk — root is built-in KernelSU-Next;
  manager must match driver 12851 (v1.1.1-era APK).
- Restore via TWRP v7 boot backup if it bootloops or overheats.
- Test order after flash: boot, WiFi, scaling_max_freq both
  clusters, KernelSU Working, USER_NS unshare, then load test
  watching temperature/battery.
