# Nothing Dot Font — A01 (LineageOS 22)

KernelSU/Magisk systemless font module. Overlays Roboto with a dot-matrix
font in the Nothing NDot style.

**Honest note:** the bundled font is **Doto** (SIL OFL 1.1, Google Fonts),
an open dot-matrix face — not Nothing's proprietary NDot/NType, which is
not freely redistributable. It looks the part; swap in a real NDot ttf if
you have one (below).

## Install
1. KernelSU (or Magisk) app → Modules → Install from storage → this zip.
2. Reboot.

## Swap the font (reusable)
The source of truth is the `fonts/` folder inside the module:
- `fonts/Regular.ttf`
- `fonts/Bold.ttf`

To use another font (e.g. a real NDot/NType ttf):
1. Unzip the module, replace `fonts/Regular.ttf` (and `Bold.ttf`) with
   your ttf files, keeping those exact names.
2. Re-zip the contents (zip root = module.prop, not a parent folder).
3. Install the new zip in KernelSU/Magisk, reboot.
`customize.sh` re-maps `fonts/` onto all Roboto names at install time,
so you never edit `system/fonts/` by hand.

## Rollback (safe)
Disable or remove the module in KernelSU/Magisk and reboot. Systemless:
nothing in /system was modified. If UI is unreadable, boot TWRP and
delete `/data/adb/modules/nothing-font-a01`, then reboot.

## Caveats (untested on device)
- Not tested on the A01 yet.
- Dot font everywhere can hurt readability in small text; that is the point,
  but rollback is one toggle.
- Some apps with bundled fonts won't change. Emoji unchanged.
- Accented Latin (PT-BR) is in Doto; check ç/ã/õ after install.
