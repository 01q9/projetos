# A01 kernel v6 — BUILD REPORT (statx() backport to 4.9)

Samsung Galaxy A01 SM-A015M (a01q), LineageOS 22 / Android 15.
Goal: give the v5 kernel the `statx()` syscall (Linux 4.11) so Flatpak /
OSTree / glib stop failing with
`statx didn't return all required fields: No data available`.
Built on Muse's VM, 2026-12-11 (UTC). **Never tested on a physical A01.**

## Base — v5, unchanged

- Source: ifoodplayer/android_kernel_samsung_a01q, branch lineage-19.1,
  commit ac651337b (`~/workspace/a01-kernel-v2/kernel-src`, reused in place).
- Config: `~/workspace/a01-kernel-v5/config-v5-final` used exactly as base.
  **Diff v6-final vs v5-final: 0 lines.** No config option changed; statx
  needs no Kconfig option. PRONTO_WLAN=y, USER_NS=y, PID_NS=y, KSU=y,
  KPROBES=y, LOCALVERSION="-KernelSU" all kept.
- Toolchain: unchanged from v4/v5 — Ubuntu clang 14.0.6
  (`CC=clang-14`, `CROSS_COMPILE=aarch64-linux-gnu-`,
  `GCC_TOOLCHAIN_DIR=.../a01-kernel-v6/toolchain/bin/`).
  Build: `BUILD EXIT=0` (build1.log), `LD vmlinux`, `OBJCOPY Image`,
  `GZIP Image.gz`. Image 41,005,568 bytes, Image.gz 13,443,492 bytes.
- v5 files were NOT touched (v5 .img SHA-256 still
  `881c85980af936d5e47bc0bc449721cec6644592b1222566ae8124914d7d7835`).

## What the statx port is — minimal backport, not the full 4.11 one

Reference: Linux 4.11 sources (kernel.org / torvalds/linux v4.11):
`fs/stat.c`, `include/linux/stat.h`, `include/uapi/linux/stat.h`,
`include/uapi/linux/fcntl.h`, `include/uapi/asm-generic/unistd.h`.
Full patch saved as `statx-backport.patch` (10 files, +306/−2).

Done faithfully from 4.11 (byte-identical values/layout):
- `struct statx_timestamp` + `struct statx` + all `STATX_*` masks and
  `STATX_ATTR_*` in `include/uapi/linux/stat.h` (verbatim from 4.11).
- `AT_STATX_SYNC_TYPE 0x6000`, `AT_STATX_SYNC_AS_STAT 0x0000`,
  `AT_STATX_FORCE_SYNC 0x2000`, `AT_STATX_DONT_SYNC 0x4000` in
  `include/uapi/linux/fcntl.h`.
- Syscall numbers from 4.11: **arm64 `__NR_statx = 291`** (the tree already
  had 288–290 taken by the pkey_* backport and 424/434 by pidfd_*, so 291
  was a free slot), **compat (32-bit) `__NR_statx = 397`**.
  `sys_call_table` is generated from `<asm/unistd.h>`, so both entries are
  wired automatically. `sys_statx()` declared in `include/linux/syscalls.h`.
- `cp_statx()` + `SYSCALL_DEFINE5(statx, ...)` in `fs/stat.c`, copied from
  4.11 (same validation: `STATX__RESERVED` → `-EINVAL`, both sync bits →
  `-EINVAL`).

Deliberately NOT the full 4.11 port (this is the "minimal" part):
- 4.11 changes `vfs_getattr()` and every filesystem's `->getattr()` op to
  take `request_mask` + `query_flags`. That churn touches every filesystem
  in the tree and risked WiFi/KSU behaviour, so 4.9 signatures were kept.
  `vfs_statx()` / `vfs_statx_fd()` are new wrappers around the existing
  4.9 `vfs_getattr()`; the sync flags are validated but are a no-op (all
  filesystems here are local, nothing to sync with a server).
- `struct kstat` gained `result_mask`, `attributes`, `attributes_mask`,
  `btime` (appended at the end; 4.9 field order kept). `vfs_getattr_nosec()`
  now memsets the kstat first, exactly like 4.11, so those fields are never
  stack garbage. `generic_fillattr()` sets `STATX_BASIC_STATS`, clears
  `STATX_ATIME` on noatime inodes, sets `STATX_ATTR_AUTOMOUNT`.
- **btime:** 4.9 VFS has no birth time. Real btime is returned where the
  filesystem actually stores it: `ext4_getattr()` now fills
  `stat->btime = EXT4_I(inode)->i_crtime`, and the tree's own f2fs block
  (which was `#if 0`'d because kstat had no btime fields yet) was enabled,
  so f2fs returns its real `i_crtime` plus the APPEND/ENCRYPTED/IMMUTABLE/
  NODUMP attributes. For every other filesystem `vfs_statx()` falls back
  to **btime = ctime and sets `STATX_BTIME`**, so callers that require the
  bit (glib/OSTree fail with ENODATA otherwise) always see a complete
  mask. That fallback value is an approximation, not the real creation
  time — documented here, not hidden.

## Verification (all passed)

- Version string: `Linux version 4.9.227-KernelSU+ (root@htch-runtime)
  (Ubuntu clang version 14.0.6) #6 SMP PREEMPT Fri Dec 11 08:07:17 UTC 2026`
- Final config: PRONTO_WLAN=y, USER_NS=y, PID_NS=y, KSU=y, KPROBES=y,
  LOCALVERSION="-KernelSU". IKCONFIG extracted from the new Image.gz is
  byte-identical to `config-v6-final` (diff 0 lines).
- vmlinux/System.map contain `sys_statx`/`SyS_statx` at
  `ffffff80082545f4`, `vfs_statx`, `vfs_statx_fd`, `cp_statx`.
  Build log prints `-- KernelSU-Next version: 12851`.
  vmlinux still has `create_user_ns`, `unshare_userns`, 85 `ksu_*` symbols.
- Syscall table (kernel is PIE/`CONFIG_RELOCATABLE=y`, so table entries
  are zero in the file and filled by `R_AARCH64_RELATIVE` relocations at
  boot — verified through the relocations, 435 of them into the table):
  `sys_call_table[291]` reloc addend = `0xffffff80082545f4` = `sys_statx`
  (also matches the addends of neighbours 287/pwritev2 and 290/pkey_free
  by the exact address differences).
  `compat_sys_call_table[397]` reloc addend = `sys_statx` too.
- UAPI ABI check: `make headers_install` succeeded, and a test program
  compiled against the exported headers reports
  `sizeof(struct statx)=256`, `sizeof(struct statx_timestamp)=16`, offsets
  mask 0, blksize 4, attributes 8, nlink 16, uid 20, gid 24, mode 28,
  ino 32, size 40, blocks 48, attributes_mask 56, atime 64, btime 80,
  ctime 96, mtime 112, rdev_major 128, dev_major 136 — exactly the 4.11
  layout musl/glibc expect. `STATX_BASIC_STATS=0x7ff`, `STATX_BTIME=0x800`,
  `STATX_ALL=0xfff`.
- No new warnings/errors mentioning statx in build1.log. (The two
  `expr: syntax error` lines are pre-existing — also in v5's log.)
- Repack: 67,108,864 bytes, Android bootimg, page 2048, header v2, name
  `msm8937`. Header byte-identical to the original except `kernel_size`
  (13,443,492). Cmdline byte-identical. Ramdisk byte-identical (SHA-256
  `8f3eba44…`). Both DTBs byte-identical (302,190 + 306,723). Kernel
  section byte-identical to the built Image.gz (SHA-256
  `5913762dcca2f953361dd6c5133fc7ee19d213dc2ed5c6c154c4234da637097b`).
  Trailing padding all zero. Only the kernel section differs from v5.
- TWRP zip: image extracted from it matches the `.img` SHA-256;
  update-binary backs up boot to `/sdcard/boot-stock-backup.img` first if
  not already there, checks size 67,108,864.

## Deliverables (in `~/workspace/a01-kernel-v6/`)

- `boot-a01q-userns-v6.img` — 67,108,864 bytes, SHA-256
  `7c6eda7087cc58e7f731a7d6449a4cfe1b0922384d4be67587fca475f03e0243`
- `a01q-kernel-userns-v6-twrp.zip` — 15,229,705 bytes, SHA-256
  `41db63e2096b15c2145304593e8611038b49e518e36bfa9a756d3abf945d6ae9`
  (same image inside)
- `BUILD_REPORT.md` (this file), `statx-backport.patch`, `build1.log`,
  `config-v6-final`, `repack.py`, `Image-new`, `Image-new.gz`

## Caveats

- **Never tested on a physical A01.** Whether `flatpak install` now passes
  statx is a hypothesis until Lizi tests it on device. Test after booting:
  in the Alpine proot, `flatpak install org.gnome.Calculator` (the command
  that failed before) — it should get past the statx error now. Also
  `unshare --user --map-root-user sh -c 'id'` and WiFi should still work
  exactly as on v5.
- Do NOT patch with Magisk — root is the built-in KernelSU-Next; the
  manager must match driver 12851 (v1.1.1-era APK).
- Flash in TWRP (Install Image > Boot, or the zip, which backs up boot
  first). Restore via TWRP Boot backup or the original
  `~/workspace/a01-kernel/boot.img` if it bootloops.
- Known limitation: btime is real only on ext4/f2fs; on tmpfs/ramfs/
  vfat/sdcardfs it is ctime. If some tool ever needs a true birth time on
  those filesystems, that needs per-filesystem work, not a syscall change.
- The other Flatpak blocker seen before (glib `faccessat doesn't support
  supplied flags`) is separate from statx and is NOT addressed by this
  kernel; if it still appears after flashing v6, that is the next thing
  to look at.
