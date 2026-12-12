# A01 kernel v3 — BUILD REPORT (minimal-change rebuild)

Samsung Galaxy A01 SM-A015M (a01q), LineageOS 22 / Android 15.
Goal: fix the WiFi that died on v2, changing as little as possible.
Built on Muse's VM, 2026-12-11 (UTC). Never tested on a physical A01.

## What changed vs v2 — one line only

- `CONFIG_LOCALVERSION=""` → `CONFIG_LOCALVERSION="-KernelSU"`

That is the entire config change. Verified by diff: the IKCONFIG extracted
from the new Image differs from v2's `config-v2-final` on exactly one line
(line 49, LOCALVERSION). No driver, KSU, namespace, or other option changed.

## Why

v2 booted, touch and Bluetooth worked, KernelSU-Next v1.1.1 (12851) worked,
USER_NS=y — but WiFi was dead. v2's config is byte-identical in drivers to
the ifoodplayer release config, so the break is not a driver option.
The one clear difference: the version string. The release kernel reports
`Linux version 4.9.227-KernelSU+`; v2 reported `Linux version 4.9.227+`.
The WiFi driver is a vendor module (WCNSS/pronto, from /vendor/lib/modules)
and with CONFIG_MODVERSIONS=y it checks the kernel version magic — the
missing "-KernelSU" suffix is the prime suspect for it refusing to load.
This v3 sets the suffix so the version string matches the release exactly.

## Source / toolchain (unchanged from v2)

- Tree: ifoodplayer/android_kernel_samsung_a01q, branch lineage-19.1
  (the v2 tree in ~/workspace/a01-kernel-v2/kernel-src, reused in place,
  not re-cloned). Same Makefile -I fixes, same KernelSU-Next v1.1.1
  (build log prints `-- KernelSU-Next version: 12851`). KSU was NOT
  re-pulled; no latest KSU was used.
- Toolchain: aarch64-linux-gnu-gcc 13.3.0. Note: a runtime restart had
  wiped the apt-installed toolchain before this build; it was reinstalled
  with apt-get (update was slow, ~206 kB/s proxy, then install succeeded).
- Config base: ~/workspace/a01-kernel-v2/config-v2-final, exact.

## Deliverables

- `boot-a01q-userns-v3.img` — 67,108,864 bytes, SHA-256
  `7384c467cbcb41b63a91dcf642cdb46c5559ff0dc05bccd3931b0df0c53d394c`
  Flash in TWRP: Install > Install Image > Boot.
- `a01q-kernel-userns-v3-twrp.zip` — 15,354,328 bytes, SHA-256
  `00700dcd32431cf4052834ade4305e85f104a37e91b6b6598e5fe6d83ccc74c3`
  Contains the same image (SHA verified on extraction). Its update-binary
  backs up the current boot to `/sdcard/boot-stock-backup.img` first
  (only if that file does not already exist), checks the image is
  67,108,864 bytes, then flashes. Adapted from v2's zip, image name
  changed to boot-a01q-userns-v3.img.
- `BUILD_REPORT.md` — this file. Also in this folder: `config-v3-final`
  (the .config used), `config-v3-ikconfig` (IKCONFIG from the new Image),
  `config-v2-final` (base), `Image-new` / `Image-new.gz` (built kernel),
  `Image-v2-backup` / `.gz` (v2 kernel, preserved), `repack.py`, `build1.log`.
- v2 files untouched in ~/workspace/a01-kernel-v2/ (boot-a01q-userns.img,
  SHA-256 83771692b234e14bbfef75b2a68649566b33fd6df541fb08d7caaa7f8d5b1040).
  Known-good original boot.img stays at ~/workspace/a01-kernel/boot.img
  (SHA-256 ae262ea01d1dbb73d66d38937b8190b7c5e299413c424930dd48a4d1cfc8bc80).

## Verification (all passed)

- `strings` on the new Image: `Linux version 4.9.227-KernelSU+
  (root@htch-runtime) (gcc version 13.3.0) #3 SMP PREEMPT Fri Dec 11
  00:47:28 UTC 2026` — matches the release string (builder/date/build
  number differ, as expected). The same string was confirmed inside the
  kernel extracted from the repacked boot.img.
- IKCONFIG from the new Image: `CONFIG_LOCALVERSION="-KernelSU"`,
  `CONFIG_USER_NS=y`, `CONFIG_PID_NS=y`, `CONFIG_KPROBES=y`, `CONFIG_KSU=y`;
  diff vs config-v2-final = 1 line (LOCALVERSION only).
- vmlinux/System.map contain `create_user_ns`, `unshare_userns`,
  `userns_may_setgroups`, 84 `ksu_*` symbols.
- Repacked boot.img: 67,108,864 bytes, Android bootimg, page 2048, header
  v2, name `msm8937`. Header is byte-identical to the original except
  `kernel_size` (13,569,712); cmdline byte-identical; `id` field unchanged
  from the original (v1/v2 did the same — the id is copied, not recomputed).
  Kernel section byte-identical to the built Image.gz (SHA-256
  8b328cd449ebb72d2e0790863d1cd14b4bc9d95ed7e41f16982af6339b9dc997).
  Ramdisk byte-identical to the original (SHA-256 8f3eba44…).
  Both DTBs byte-identical to the originals (302,190 + 306,723 bytes).
  Trailing padding all zero. Same layout as the v1 repack, which booted,
  and the v2 repack, which booted.
- TWRP zip: `testzip` clean, image inside matches the .img SHA-256.

## How to flash (only if you accept the risk)

1. In TWRP, back up Boot, and keep the original `boot.img` safe.
2. Flash `a01q-kernel-userns-v3-twrp.zip` in TWRP, or flash
   `boot-a01q-userns-v3.img` via Install > Install Image > Boot.
3. Do NOT patch this image with Magisk. Root comes from the built-in
   KernelSU-Next: install the **KernelSU Next Manager** app matching
   driver version **12851** (the v1.1.x-era manager, e.g.
   KernelSU_Next_v1.1.1_12851-release.apk). A newer manager may not
   recognise this driver version.
4. If it boots, test WiFi first (turn it on and connect), then in Termux
   as root: `unshare --user --map-root-user sh -c 'id'` — it should print
   `uid=0(root)`. Also check `zcat /proc/config.gz | grep CONFIG_USER_NS`
   shows `=y` and `uname -r` shows `4.9.227-KernelSU+`.
5. If it bootloops, or WiFi is still dead: in TWRP restore the Boot
   backup, or flash the original `boot.img` (Install Image > Boot), or
   restore `/sdcard/boot-stock-backup.img`.

## Caveats (honest)

- **Never tested on a physical A01; may bootloop.** The WiFi fix is a
  hypothesis (version-magic match) until Lizi tests it on the phone. If
  WiFi is still dead, the next diagnostic is `dmesg | grep -i wlan` and
  `ls /vendor/lib/modules/` on the phone, and the fallback is forcing
  the module with `insmod -f` or rebuilding with MODVERSIONS off.
- Flatpak userspace untested; only the kernel side is enabled.
- The TWRP zip was never flashed in TWRP.
