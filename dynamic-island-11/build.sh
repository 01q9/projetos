#!/bin/bash
# DynamicIsland11 v1.2.0 — build.sh
# Compila o tweak + o app de configuracoes com Theos (rootless,
# Dopamine 3.0) e gera o .deb em ./packages/
#
# Pre-requisitos (macOS ou Linux):
#   - Theos clonado em $THEOS (ex.: export THEOS=~/theos)
#   - Um iOS SDK em $THEOS/sdks (ex.: iPhoneOS16.5.sdk ou mais novo)
#   - clang/llvm, make, perl, ldid, dpkg-deb
#
# Uso:
#   export THEOS=~/theos
#   ./build.sh
set -euo pipefail
cd "$(dirname "$0")"

# v1.1.2/v1.2.0 — o build no Linux saía com umask 0007 e os arquivos do .deb
# ficavam 770/660, ilegíveis para o usuário `mobile` que roda o
# Ajustes/SpringBoard. umask 0022 aqui + o after-stage no Makefile +
# o fix-deb.py no final garantem 755/644 no pacote.
umask 0022

if [ -z "${THEOS:-}" ]; then
    if [ -d "$HOME/theos" ]; then
        export THEOS="$HOME/theos"
    elif [ -d "/opt/theos" ]; then
        export THEOS="/opt/theos"
    else
        echo "ERRO: defina THEOS (ex.: export THEOS=~/theos)" >&2
        exit 1
    fi
fi

echo "THEOS=$THEOS"
ls "$THEOS/sdks" 2>/dev/null || echo "AVISO: nenhum SDK em \$THEOS/sdks"

chmod +x layout/DEBIAN/postinst layout/DEBIAN/postrm 2>/dev/null || true
make clean || true
# v1.1.2 — ldid direto falha aqui com "Operation not permitted": o
# Commit() dele faz chown() no temporário, e o user namespace do
# container rejeita isso no /home (btrfs). O wrapper assina uma
# cópia no /tmp (tmpfs, onde funciona) e copia de volta.
make package FINALPACKAGE=1 TARGET_CODESIGN="$PWD/.build-tools/ldid-sign.sh"

# Pós-processamento v1.1.2/v1.2.0: corrige as permissões no .deb (755/644) e
# volta todos os .plist para XML — o Theos os converte para binário
# (bplist00) no internal-package. Sem isto o app/tweak não aparece para o usuário mobile.
DEB="packages/com.lizi.dynamicisland11_1.2.0_iphoneos-arm64.deb"
if [ -f "$DEB" ]; then
    python3 fix-deb.py "$DEB"
fi

echo ""
echo "Pacotes gerados:"
ls -lh packages/
