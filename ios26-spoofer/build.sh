#!/bin/bash
# iOS26Spoofer v2.0.2 — build.sh (mesmo esquema do DynamicIsland11)
set -euo pipefail
cd "$(dirname "$0")"
umask 0022
export THEOS="${THEOS:-$HOME/theos}"
echo "THEOS=$THEOS"
ls "$THEOS/sdks" 2>/dev/null || echo "AVISO: nenhum SDK em \$THEOS/sdks"
chmod +x layout/DEBIAN/postinst layout/DEBIAN/postrm 2>/dev/null || true
make clean || true
export LDID_REAL="${LDID_REAL:-$PWD/.build-tools/ldid-2.1.5-procursus8/ldid}"
# LD_LIBRARY_PATH do stub libplist fica só dentro do ldid-sign.sh:
# exportado global, ele quebra o plistutil do empacotamento.
make package FINALPACKAGE=1 TARGET_CODESIGN="$PWD/.build-tools/ldid-sign.sh"
DEB="packages/com.lizi.ios26spoofer_2.0.2_iphoneos-arm64.deb"
if [ -f "$DEB" ]; then
    python3 fix-deb.py "$DEB"
fi
echo ""
echo "Pacotes gerados:"
ls -lh packages/
