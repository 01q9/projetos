# A01 kernel v7 — BUILD REPORT (statx MNT_ID / MNT_ID_UNIQUE)

Samsung Galaxy A01 SM-A015M (a01q), LineageOS 22 / Android 15.
Goal: extend v6's statx() so Flatpak/OSTree stop failing with
`statx didn't return all required fields: No data available`.
Built on Muse's VM, 2026-12-11 (UTC). **Never tested on a physical A01.**

## Why — device evidence

On v6 (boots, WiFi works) statx syscall 291 returned mask 0xfff in
Termux and inside the Alpine proot, including AT_EMPTY_PATH, yet
`flatpak install org.gnome.Calculator` still failed with the error
above. strace on device showed the failing call:

```
statx(22, "", AT_STATX_SYNC_AS_STAT|AT_SYMLINK_NOFOLLOW|AT_EMPTY_PATH,
      STATX_TYPE|STATX_INO|STATX_MNT_ID|STATX_MNT_ID_UNIQUE,
      {stx_mask=STATX_ALL (=0xfff), ...}) = 0
```

OSTree requires STATX_MNT_ID (0x1000, Linux 5.8) and
STATX_MNT_ID_UNIQUE (0x4000, Linux 6.8), which the 4.11-based v6
statx did not return.

## Base — v6, unchanged

- Source: same tree as v5/v6 (`~/workspace/a01-kernel-v2/kernel-src`,
  ifoodplayer/android_kernel_samsung_a01q, lineage-19.1, ac651337b),
  reused in place with the v6 statx backport already applied.
- Config: `config-v6-final` exactly. **Diff config-v7-final vs
  config-v6-final: 0 lines.** PRONTO_WLAN=y, USER_NS=y, PID_NS=y,
  KSU=y, KPROBES=y, LOCALVERSION="-KernelSU" all kept.
- Toolchain: Ubuntu clang 14.0.6, same as v4/v5/v6
  (`CC=clang-14`, `CROSS_COMPILE=aarch64-linux-gnu-`,
  `GCC_TOOLCHAIN_DIR=.../a01-kernel-v7/toolchain/bin/`).
  Build: `BUILD EXIT=0` (build1.log). Image 41,005,568 bytes,
  Image.gz 13,443,814 bytes.
- v5/v6 files NOT touched (v6 .img SHA-256 still
  `7c6eda7087cc58e7f731a7d6449a4cfe1b0922384d4be67587fca475f03e0243`,
  v5 still `881c8598…`).

## What changed vs v6 — 3 files (patch: statx-mnt-id.patch)

- `include/uapi/linux/stat.h`: `__spare2[14]` replaced by the modern
  layout — `__u64 stx_mnt_id` at offset 0x90 (144), then
  `stx_dio_mem_align` (152), `stx_dio_offset_align` (156),
  `__spare3[12]` (160). Added `STATX_MNT_ID 0x00001000U` and
  `STATX_MNT_ID_UNIQUE 0x00004000U`. STATX_ALL stays 0xfff, as on
  modern kernels. No DIOALIGN/SUBVOL/WRITE_ATOMIC bits are returned
  (strace showed only MNT_ID + MNT_ID_UNIQUE are required); the dio
  fields are present in the layout but zero, mask bit unset.
- `include/linux/stat.h`: `u64 mnt_id` appended to `struct kstat`.
- `fs/stat.c`: includes `mount.h`; `vfs_statx()` captures
  `real_mount(path.mnt)->mnt_id` before `path_put()` and sets both
  mask bits; `vfs_statx_fd()` does the same from `f.file->f_path.mnt`;
  `cp_statx()` copies it to `tmp.stx_mnt_id`. All v6 behaviour
  (btime fallback etc.) unchanged.

### Offsets — verified, not guessed

Both bits describe the **same** `stx_mnt_id` field; there is no
separate mnt_id_unique field. STATX_MNT_ID_UNIQUE only changes the
value returned there to the never-reused 64-bit mount ID (man7
statx(2): "Want unique stx_mnt_id (since Linux 6.8)"; host modern
`/usr/include/linux/stat.h` has the same single field and both bits).
Offset check, test program compiled against (a) the host modern
header and (b) this tree's `headers_install` output — identical:

```
sizeof=256 mnt_id_off=144 dio_mem_off=152 dio_off_off=156
mask_off=0 btime_off=80 dev_major_off=136
MNT_ID=0x1000 UNIQUE=0x4000 ALL=0xfff BASIC=0x7ff BTIME=0x800
```

Struct size stays 256; all earlier fields unchanged.

### Mount ID value — real ID, unique value approximated

- Classic request (no UNIQUE bit): returns the real
  `struct mount.mnt_id` — distinct per live mount, stable while
  mounted, matches the first field in `/proc/self/mountinfo`.
- UNIQUE requested: returns that same ID offset by 2^32, the range
  modern kernels reserve for unique mount IDs, so the value is
  recognisably a unique ID and still distinct/stable per live mount.
- Approximation, stated plainly: 4.9 allocates mnt_id from an IDA
  and reuses it after umount (`fs/namespace.c`), so the "unique"
  value can be reused after umount+remount, unlike a true 6.8 unique
  ID. Same-mount comparisons — what OSTree does for hardlink
  eligibility — are exact. It is not a constant: different mounts
  get different values.

## Verification (all passed)

- Version string: `Linux version 4.9.227-KernelSU+ (root@htch-runtime)
  (Ubuntu clang version 14.0.6) #7 SMP PREEMPT Fri Dec 11 16:17:33 UTC 2026`
- Config diff vs v6-final: 0 lines. IKCONFIG extracted from the new
  Image.gz is byte-identical to `config-v7-final`.
  PRONTO_WLAN/USER_NS/KSU present in IKCONFIG.
- System.map: `sys_statx`/`SyS_statx` at `ffffff8008254620`,
  `vfs_statx`, `vfs_statx_fd`, `cp_statx`, `create_user_ns`,
  `unshare_userns`, 85 `ksu_*` symbols. Build log prints
  `-- KernelSU-Next version: 12851`. No statx warnings/errors.
- Syscall table (PIE kernel, entries filled by R_AARCH64_RELATIVE
  relocations): `sys_call_table[291]` and `compat_sys_call_table[397]`
  reloc addends both equal `0xffffff8008254620` = `sys_statx`.
- Mask logic in the built code: disassembly of `vfs_statx` contains
  `mov w9, #0x5000` (STATX_MNT_ID|STATX_MNT_ID_UNIQUE) ORed into
  result_mask, so a request like OSTree's now returns mask
  0xfff|0x5000 = 0x5fff, covering both required bits.
- Repack: 67,108,864 bytes, Android bootimg, page 2048, header v2,
  name `msm8937`. Header byte-identical to the original except
  `kernel_size` (13,443,814). Cmdline byte-identical. Ramdisk
  byte-identical (SHA-256 `8f3eba44…`). Both DTBs byte-identical
  (608,913 bytes total). Kernel section byte-identical to the built
  Image.gz (SHA-256
  `0ae14f5ea5faef010737df7118c44f451f1e6f5f0e78df4f92b016da7301ecad`).
  Trailing padding all zero.
- TWRP zip: image extracted from it matches the `.img` SHA-256;
  update-binary backs up boot to `/sdcard/boot-stock-backup.img`
  first if not already there, checks size 67,108,864.

## Deliverables (in `~/workspace/a01-kernel-v7/`)

- `boot-a01q-userns-v7.img` — 67,108,864 bytes, SHA-256
  `63f37de54cafa820df4c583ed0ee7e0daf401934cc34a3a28c2e739909f66f22`
- `a01q-kernel-userns-v7-twrp.zip` — 15,229,969 bytes, SHA-256
  `105b2c1d9dbe9cfc24c082a3f068ff917a944ce25a05448ebdfdc5e6a8e80734`
  (same image inside)
- `BUILD_REPORT.md` (this file), `statx-mnt-id.patch`, `build1.log`,
  `config-v7-final`, `repack.py`, `Image-new`, `Image-new.gz`

## Caveats

- **Never tested on a physical A01.** Whether `flatpak install` now
  passes is a hypothesis until Lizi tests it on device: flash in
  TWRP (backup the v6 boot separately first — the zip only creates
  `/sdcard/boot-stock-backup.img` if it does not already exist),
  check WiFi, `unshare --user --map-root-user sh -c 'id'` → uid=0,
  `bwrap --version` = 0.12.0 in Alpine (do NOT `apk upgrade`), then
  `flatpak install --user -y flathub org.gnome.Calculator`.
  Expected statx mask now: 0x5fff.
- Do NOT patch with Magisk — root is the built-in KernelSU-Next;
  the manager must match driver 12851 (v1.1.1-era APK).
- Restore via TWRP Boot backup or the original
  `~/workspace/a01-kernel/boot.img` if it bootloops.
- Known approximations carried over: btime is real only on
  ext4/f2fs (ctime elsewhere); the unique mount ID can be reused
  after umount+remount (see above). The glib
  `faccessat doesn't support supplied flags` warnings are separate
  and not addressed by this kernel.
