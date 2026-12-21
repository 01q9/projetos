#!/bin/bash
# ldid-sign.sh — wrapper em volta do ldid para o build no Linux.
#
# Problema: o ldid, ao assinar, cria um arquivo temporário e no final
# chama chown() nele (Commit() em ldid.cpp). Neste container o chown
# falha com EPERM ("Operation not permitted") para arquivos no /home
# (btrfs, user namespace), mas funciona no /tmp (tmpfs). Sem o
# wrapper, o build do Theos morre em "Signing ... ldid: operator():
# Operation not permitted".
#
# Fix: assina uma cópia no /tmp e copia o resultado assinado de volta
# por cima do arquivo original, preservando o modo dele.
#
# Uso: igual ao ldid. O último argumento é o arquivo a assinar
# (o Theos chama: ldid -S <arquivo>).
set -euo pipefail

REAL_LDID="${LDID_REAL:-/usr/local/bin/ldid}"

args=("$@")
file="${args[${#args[@]}-1]}"

if [ ! -f "$file" ]; then
    exec "$REAL_LDID" "$@"
fi

tmp="/tmp/ldid-sign-$$-$(basename "$file")"
trap 'rm -f "$tmp"' EXIT
cp -a "$file" "$tmp"

newargs=()
for ((i = 0; i < ${#args[@]} - 1; i++)); do
    newargs+=("${args[$i]}")
done
newargs+=("$tmp")

"$REAL_LDID" "${newargs[@]}"

# Copia de volta por cima do original (mantém o inode/modo dele).
cat "$tmp" > "$file"
