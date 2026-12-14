#!/system/bin/sh
# Swappable: fonts/Regular.ttf and fonts/Bold.ttf are source of truth.
# Replace them in the zip (or in /data/adb/modules/nothing-font-a01/fonts/
# then reinstall) and reboot. This script maps them onto Roboto names.
ui_print "- Nothing Dot Font: mapping fonts/ onto Roboto"
mkdir -p "$MODPATH/system/fonts"
for n in Roboto-Regular Roboto-Medium RobotoCondensed-Regular RobotoFlex-Regular; do
  cp "$MODPATH/fonts/Regular.ttf" "$MODPATH/system/fonts/$n.ttf"
done
for n in Roboto-Bold Roboto-Black RobotoCondensed-Bold; do
  cp "$MODPATH/fonts/Bold.ttf" "$MODPATH/system/fonts/$n.ttf"
done
# Italic names get Regular (dot fonts rarely ship italics; avoids missing glyphs)
for n in Roboto-Italic Roboto-BoldItalic Roboto-MediumItalic; do
  cp "$MODPATH/fonts/Regular.ttf" "$MODPATH/system/fonts/$n.ttf"
done
set_perm_recursive "$MODPATH/system/fonts" 0 0 0755 0644
ui_print "- Done. Reboot. Rollback: disable/remove module in KernelSU/Magisk, reboot."
