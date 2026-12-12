# A01 kernel v4 — BUILD REPORT (clang rebuild)

Samsung Galaxy A01 SM-A015M (a01q), LineageOS 22 / Android 15.
Goal: fix the WiFi that died on the gcc-built v2/v3 kernels, by rebuilding
with clang like the ifoodplayer release kernel.
Built on Muse's VM, 2026-12-11 (UTC). Never tested on a physical A01.

## What changed vs v3 — config: nothing. Toolchain: gcc -> clang.

- **Config diff vs v3-final: 0 lines.** The v3 config
  (`config-v3-final`: USER_NS=y, PID_NS=y, KSU=y, KPROBES=y,
  LOCALVERSION="-KernelSU") was used exactly. Verified: IKCONFIG extracted
  from the new Image is byte-identical to `config-v3-final` (diff 0 lines),
  and `make olddefconfig` changed nothing.
- **Toolchain: Ubuntu clang 14.0.6** (`CC=clang-14`,
  `CROSS_COMPILE=aarch64-linux-gnu-`, GNU binutils 2.42 for as/ld).
  The release kernel was built with clang 10.0.6 for Android NDK; that exact
  NDK toolchain was not available on the VM and downloading a ~1 GB NDK over
  the slow proxy was not worth it, so clang 14 was used — the closest clang
  available in the Ubuntu repos (clang 18 was also installed and was tested:
  its integrated assembler fails on the same vDSO macro as clang 14, so 14
  was kept). The version string therefore says
  `(Ubuntu clang version 14.0.6)` instead of `(clang version 10.0.6)`.

## Build-system fixes (tree Makefile only, no kernel code/config change)

The v2/v3 tree already had backported clang support, but two lines in the
top-level `Makefile` blocked a clang build on this VM. Net diff for v4 is
one deleted line (the `-no-integrated-as` line was first removed, then
restored — see below):

1. Deleted `KBUILD_CFLAGS += -Wno-undefined-optimized`. Clang 14 does not
   know that warning, and the tree also adds `-Werror=unknown-warning-option`,
   so this one flag made every later `cc-option` test fail — including the
   `CONFIG_CC_STACKPROTECTOR_STRONG` check, which was the first visible
   error. It is only a warning-suppression flag; removing it changes no
   generated code.
2. Kept `-no-integrated-as` (GNU assembler) and fixed the assembler lookup
   instead of using clang's integrated assembler. Clang's integrated
   assembler (both 14 and 18) cannot assemble the 4.9 vDSO file
   `arch/arm64/kernel/vdso/gettimeofday.S` — it rejects the GNU-as keyword
   macro call `clock_gettime_return, shift=1` ("too many positional
   arguments"). The tree computes clang's `--prefix` from the directory of
   `aarch64-linux-gnu-elfedit`, which on Ubuntu is `/usr/bin` — where plain
   `as` is the x86_64 host assembler, which fails with
   `unrecognized option '-EL'`. Fix: `~/workspace/a01-kernel-v4/toolchain/`
   holds symlinks named `as`, `ld`, etc. pointing at the aarch64 cross
   tools, plus a `lib/gcc/aarch64-linux-gnu/13` symlink so clang finds
   libgcc; the build passes
   `GCC_TOOLCHAIN_DIR=.../toolchain/bin/` on the make command line, so
   clang gets `--prefix=<that dir>` and `--gcc-toolchain=<parent>`.
   (A first attempt that prepended the dir to PATH broke host tools instead:
   the `gcc` symlink shadowed host gcc and `usr/gen_init_cpio` came out as
   an ARM binary. That symlink was removed; PATH is no longer touched.)

## Build history

- Builds 1–4: failed fast at the compiler check (`-fstack-protector-strong
  not supported`) — diagnosed as the `-Wno-undefined-optimized` + 
  `-Werror=unknown-warning-option` interaction above.
- Build 5: passed the check, failed in the vDSO assembly (integrated
  assembler vs keyword macros) — led to fix 2.
- Build 6: failed at `usr/gen_init_cpio: Exec format error` — the PATH
  shadowing issue above.
- Build 7: compiled 288 files, then a runtime restart killed the VM and
  wiped the apt-installed toolchain (clang, cross gcc, bc, bison, flex)
  again. Toolchain was reinstalled from the local apt cache
  (`dpkg -i /var/cache/apt/archives/*.deb`, plus the missing deps
  binutils-common 2.42-4ubuntu2.11, libobjc-13-dev,
  linux-libc-dev-arm64-cross); `bc` was missing on resume and reinstalled.
  Build 7b/7c resumed incrementally from the surviving object files and
  finished: `BUILD EXIT=0`, `LD vmlinux`, `OBJCOPY Image`, `GZIP Image.gz`.
- KernelSU-Next was NOT re-pulled: build log prints
  `-- KernelSU-Next version: 12851` (v1.1.1, same as v2/v3).

## Source / toolchain

- Tree: ifoodplayer/android_kernel_samsung_a01q, branch lineage-19.1
  (the v2 tree in ~/workspace/a01-kernel-v2/kernel-src, reused in place,
  not re-cloned). Same Makefile `-I` fixes and same KernelSU-Next v1.1.1
  as v2/v3.
- Toolchain: Ubuntu clang 14.0.6, aarch64-linux-gnu-gcc 13.3.0 (only used
  by clang as the GCC toolchain for libgcc), GNU binutils 2.42.
  Build command: `make ARCH=arm64 CC=clang-14
  CROSS_COMPILE=aarch64-linux-gnu-
  GCC_TOOLCHAIN_DIR=~/workspace/a01-kernel-v4/toolchain/bin/ -j4 Image.gz`
- Config base: ~/workspace/a01-kernel-v3/config-v3-final, exact.

## Deliverables

- `boot-a01q-userns-v4.img` — 67,108,864 bytes, SHA-256
  `c79ff539c5315455130c01ef867945851dc5292618e66fb0f8dd79916a3ad566`
  Flash in TWRP: Install > Install Image > Boot.
- `a01q-kernel-userns-v4-twrp.zip` — 13,859,653 bytes, SHA-256
  `7a3eb3551f746f9f96aa6c61b4b1583a93a15e9c5a7d9bf82f8e899782c5fa86`
  Contains the same image (SHA verified on extraction). Its update-binary
  backs up the current boot to `/sdcard/boot-stock-backup.img` first
  (only if that file does not already exist), checks the image is
  67,108,864 bytes, then flashes. Adapted from v3's zip, image name
  changed to boot-a01q-userns-v4.img.
- `BUILD_REPORT.md` — this file. Also in this folder: `config-v4-base`
  (v3 config, the base), `config-v4-final` (the .config used),
  `config-v4-ikconfig` (IKCONFIG from the new Image),
  `Image-new` / `Image-new.gz` (built kernel), `repack.py`, `toolchain/`
  (symlink dir used for the clang build), build logs `build1.log` …
  `build7c.log` (the successful run).
- v2/v3 files untouched. Known-good original boot.img stays at
  ~/workspace/a01-kernel/boot.img
  (SHA-256 ae262ea01d1dbb73d66d38937b8190b7c5e299413c424930dd48a4d1cfc8bc80).

## Verification (all passed)

- `strings` on the new Image: `Linux version 4.9.227-KernelSU+
  (root@htch-runtime) (Ubuntu clang version 14.0.6) #4 SMP PREEMPT Fri Dec
  11 03:40:13 UTC 2026` — version `4.9.227-KernelSU+` matches the release
  string; only the compiler string differs (clang 14 vs the release's
  clang 10.0.6). Same string confirmed inside the kernel extracted from
  the repacked boot.img.
- IKCONFIG from the new Image: `CONFIG_LOCALVERSION="-KernelSU"`,
  `CONFIG_USER_NS=y`, `CONFIG_PID_NS=y`, `CONFIG_KPROBES=y`, `CONFIG_KSU=y`;
  diff vs config-v3-final = 0 lines.
- vmlinux contains `create_user_ns`, `unshare_userns`,
  `userns_may_setgroups`, 85 `ksu_*` symbols; build log prints
  KernelSU-Next version 12851.
- Repacked boot.img: 67,108,864 bytes, Android bootimg, page 2048, header
  v2, name `msm8937`. Header byte-identical to the original except
  `kernel_size` (12,065,520); cmdline byte-identical; `id` field unchanged
  from the original. Kernel section byte-identical to the built Image.gz
  (SHA-256 67ee70e479aba412982de0a0fedf30f19f5df2700278ba2f6f2cfaca32334cef).
  Ramdisk byte-identical to original (SHA-256 8f3eba44…).
  Both DTBs byte-identical to the originals (302,190 + 306,723 bytes).
  Trailing padding all zero. Same layout as the v1/v2/v3 repacks, all of
  which booted.
- TWRP zip: `testzip` clean, image inside matches the .img SHA-256.

## How to flash (only if you accept the risk)

1. In TWRP, back up Boot, and keep the original `boot.img` safe.
2. Flash `a01q-kernel-userns-v4-twrp.zip` in TWRP, or flash
   `boot-a01q-userns-v4.img` via Install > Install Image > Boot.
3. Do NOT patch this image with Magisk. Root comes from the built-in
   KernelSU-Next: install the **KernelSU Next Manager** app matching
   driver version **12851** (the v1.1.x-era manager, e.g.
   KernelSU_Next_v1.1.1_12851-release.apk). A newer manager may not
   recognise this driver version.
4. If it boots, test WiFi FIRST (turn it on and connect), then in Termux
   as root: `unshare --user --map-root-user sh -c 'id'` — it should print
   `uid=0(root)`. Also check `zcat /proc/config.gz | grep CONFIG_USER_NS`
   shows `=y` and `uname -r` shows `4.9.227-KernelSU+`.
5. If it bootloops, or WiFi is still dead: in TWRP restore the Boot
   backup, or flash the original `boot.img` (Install Image > Boot), or
   restore `/sdcard/boot-stock-backup.img`. If WiFi is still dead on this
   clang build, the cause is not the toolchain — the next diagnostic is
   `dmesg | grep -i -E 'wcnss|cnss|pronto'` on the phone and comparing it
   with the same output on the release kernel.

## Caveats (honest)

- **Never tested on a physical A01; may bootloop.** The clang fix for WiFi
  is a hypothesis (the release kernel that has working WiFi was built with
  clang, while v2/v3 were built with gcc) until Lizi tests it on the phone.
  What the device logs showed on v3 — driver loads the NV file but
  `cnss-daemon Failed to get WLAN MAC address`, `no space available for
  smd frame`, no `wlan0` interface — could also come from a WCNSS driver
  code difference in this tree, which a toolchain change would not fix.
- Flatpak userspace untested; only the kernel side is enabled.
- The TWRP zip was never flashed in TWRP.
