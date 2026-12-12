#!/bin/sh
# lipo-fix.sh — wrapper do lipo para o build no Linux.
#
# Problema: o ld64.lld do LLVM 18 (Ubuntu) escreve cpusubtype 0 no
# cabeçalho Mach-O mesmo quando o .o de entrada é arm64e (subtype 2)
# e o link recebe -arch arm64e. O ld64 da Apple escreveria 2.
# Com subtype 0 nas duas fatias, o lipo recusa o merge:
#   "have the same architecture arm64 and therefore cannot be in
#    the same universal binary"
#
# Fix: antes de chamar o lipo de verdade, este script corrige os
# 4 bytes do cpusubtype (offset 8 do mach_header_64) das fatias
# arm64e para 2 (CPU_SUBTYPE_ARM64E). É exatamente o valor que o
# ld64 da Apple escreveria — o resto do binário já foi compilado
# com -arch arm64e, então nada mais muda. A assinatura (ldid) é
# feita depois do merge, então cobre o cabeçalho corrigido.
set -eu

REAL_LIPO="${LIPO_REAL:-}"
if [ -z "$REAL_LIPO" ]; then
    if [ -x /usr/bin/llvm-lipo-18 ]; then
        REAL_LIPO=/usr/bin/llvm-lipo-18
    elif command -v llvm-lipo >/dev/null 2>&1; then
        REAL_LIPO=$(command -v llvm-lipo)
    else
        REAL_LIPO=lipo
    fi
fi

# Varre os argumentos: "-arch arm64e <arquivo>" -> corrige o arquivo.
prev=""
prev2=""
for arg in "$@"; do
    if [ "$prev" = "-arch" ] && [ "$arg" = "arm64e" ]; then
        : # o próximo argumento é o arquivo da fatia arm64e
    elif [ "$prev2" = "-arch" ] && [ "$prev" = "arm64e" ]; then
        python3 - "$arg" <<'PYEOF'
import struct, sys
path = sys.argv[1]
with open(path, 'r+b') as f:
    magic = f.read(4)
    if magic == b'\xcf\xfa\xed\xfe':  # MH_MAGIC_64, little-endian
        f.seek(8)
        f.write(struct.pack('<I', 2))  # CPU_SUBTYPE_ARM64E
PYEOF
    fi
    prev2="$prev"
    prev="$arg"
done

exec "$REAL_LIPO" "$@"
