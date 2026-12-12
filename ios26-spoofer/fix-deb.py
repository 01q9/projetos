#!/usr/bin/env python3
# fix-deb.py — pós-processamento do .deb do DynamicIsland11 (v1.1.2/v1.2.0).
#
# Por que isto existe:
# - O build no Linux saía com permissões 770/660 (umask 0007 do ambiente),
#   e o .deb carregava essas permissões. No iPhone o Ajustes roda como
#   usuário `mobile`, que não conseguia nem listar o bundle de prefs
#   (Permission denied) — por isso o menu nunca aparecia em Ajustes,
#   mesmo com PreferenceLoader 2.2.8 funcionando para outros tweaks.
# - O Theos (FINALPACKAGE=1) converte os .plist de XML para binário
#   (bplist00) no empacotamento. A v1.1.2 volta todos para XML.
#
# O que o script faz, no .deb já gerado pelo Theos:
#   1. Extrai com dpkg-deb -R para um diretório temporário.
#   2. Diretórios -> 755; binários (.dylib e o executável do bundle) -> 755;
#      scripts DEBIAN -> 755; demais arquivos -> 644.
#   3. Todos os .plist (exceto DEBIAN/control, que não é plist) são
#      reescritos em XML com plistlib.
#   4. Reempacota com dpkg-deb -b no mesmo caminho, sobrescrevendo o .deb.
#
# Uso: python3 fix-deb.py <caminho-do-.deb>
import os
import plistlib
import shutil
import subprocess
import sys
import tempfile


def main():
    if len(sys.argv) != 2:
        print("Uso: fix-deb.py <caminho-do-.deb>", file=sys.stderr)
        return 2
    deb = os.path.abspath(sys.argv[1])
    if not os.path.isfile(deb):
        print(f"ERRO: .deb não encontrado: {deb}", file=sys.stderr)
        return 1

    tmp = tempfile.mkdtemp(prefix="dynamicisland11-fix-")
    try:
        subprocess.run(["dpkg-deb", "-R", deb, tmp], check=True)
        data_dir = tmp  # dpkg-deb -R extrai dados + DEBIAN/ no mesmo dir

        plists_fixed = []
        for root, dirs, files in os.walk(data_dir):
            # Diretórios: 755
            for d in dirs:
                os.chmod(os.path.join(root, d), 0o755)
            for name in files:
                path = os.path.join(root, name)
                rel = os.path.relpath(path, data_dir)
                if rel.startswith("DEBIAN" + os.sep):
                    os.chmod(path, 0o755)
                    continue
                if name.endswith(".plist"):
                    with open(path, "rb") as f:
                        data = plistlib.load(f)
                    with open(path, "wb") as f:
                        plistlib.dump(data, f, fmt=plistlib.FMT_XML)
                    os.chmod(path, 0o644)
                    plists_fixed.append(rel)
                elif name.endswith(".dylib") or (name == "DynamicIsland11" and ".app" in rel):
                    os.chmod(path, 0o755)
                else:
                    os.chmod(path, 0o644)
        # Raiz do pacote: 755
        os.chmod(data_dir, 0o755)

        # Reempacota por cima do .deb original.
        out = deb + ".fixed"
        subprocess.run(
            ["dpkg-deb", "-b", data_dir, out], check=True, capture_output=True, text=True
        )
        os.replace(out, deb)
        print(f"OK: {deb}")
        print(f"plists convertidos para XML ({len(plists_fixed)}):")
        for p in sorted(plists_fixed):
            print(f"  - {p}")
        return 0
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
