#!/usr/bin/env python3
"""Sobe source/docs do degrau 7 pro 01q9/projetos (a01-kernel/v15-510-gki/).

Uso:
    python3 upload-github.py --dry-run   # so lista + secret scan, SEM rede
    python3 upload-github.py             # upload de verdade (GET + PUT)

Regras (mesmo padrao dos degraus anteriores, ex. degrau6/upload-github.py):
- Fragmento vai pra raiz de a01-kernel/v15-510-gki/, o resto pra degrau7/.
- SEM binarios: so allowlist de extensoes de texto (fragment/md/dts/dtsi/
  py/patch/sha256/txt). Image, boot*.img, *.dtb, *.o etc. nunca entram.
  Unica excecao e 0007-*.patch.gz (patch comprimido, como no degrau6),
  que e descomprimido e escaneado como texto antes.
- Secret scan em TODOS os arquivos ANTES do primeiro PUT: se achar algo,
  aborta sem subir nada e sem imprimir o valor encontrado.
- Nunca deleta nada no repo: so GET (pra pegar sha atual) + PUT contents.
  Arquivo identico ao que ja esta no repo e pulado (blob sha do git).
- Exige o patch 0007-degrau7-*.patch[.gz] (a gerar no fim do build).
  Pra subir antes dele existir: --allow-missing-patch (explicito).
"""
import argparse
import base64
import gzip
import hashlib
import json
import pathlib
import re
import subprocess
import sys
import tempfile

ROOT = pathlib.Path.home() / "workspace/a01-kernel-510-gki"
DEGRAU7 = ROOT / "degrau7"
HELPER = pathlib.Path.home() / "workspace/custom-connectors/custom.github/bin/github_api.py"
BASE = "a01-kernel/v15-510-gki"
MAX_BYTES = 900_000  # limite pratico do PUT contents via helper

# ---------------------------------------------------------------- arquivos
# (local, destino no repo, obrigatorio?)
FIXED = [
    (DEGRAU7 / "a01q-510-degrau7.fragment", f"{BASE}/a01q-510-degrau7.fragment", True),
    (DEGRAU7 / "dts/msm8937.dtsi", f"{BASE}/degrau7/dts/msm8937.dtsi", True),
    (DEGRAU7 / "dts/sdm439.dtsi", f"{BASE}/degrau7/dts/sdm439.dtsi", True),
    (DEGRAU7 / "dts/samsung-a01q.dts", f"{BASE}/degrau7/dts/samsung-a01q.dts", True),
    (DEGRAU7 / "dts/pmi632.dtsi", f"{BASE}/degrau7/dts/pmi632.dtsi", True),
    (DEGRAU7 / "RELATORIO-DEGRAU7-AUDITORIA-PRE-BUILD.md",
     f"{BASE}/degrau7/RELATORIO-DEGRAU7-AUDITORIA-PRE-BUILD.md", True),
    (DEGRAU7 / "PACOTE-1-BOOT-SUPERVISIONADO.md",
     f"{BASE}/degrau7/PACOTE-1-BOOT-SUPERVISIONADO.md", True),
    (DEGRAU7 / "upload-github.py", f"{BASE}/degrau7/upload-github.py", True),
    # opcionais: entram se existirem na hora do upload
    (DEGRAU7 / "RELATORIO-DEGRAU7.md", f"{BASE}/degrau7/RELATORIO-DEGRAU7.md", False),
    (DEGRAU7 / "baseline-fix1.sha256", f"{BASE}/degrau7/baseline-fix1.sha256", False),
    (DEGRAU7 / "integrate-degrau7.py", f"{BASE}/degrau7/integrate-degrau7.py", False),
    (DEGRAU7 / "repack-510-degrau7.py", f"{BASE}/degrau7/repack-510-degrau7.py", False),
]


def collect(allow_missing_patch):
    """Monta a lista final. Retorna (files, problems)."""
    files, problems = [], []
    seen_dest = set()

    def add(local, dest):
        if dest not in seen_dest:
            seen_dest.add(dest)
            files.append((local, dest))

    for local, dest, required in FIXED:
        if local.is_file():
            add(local, dest)
        elif required:
            problems.append(f"obrigatorio ausente: {local}")
        else:
            print(f"opcional ausente, pulando: {local.name}")

    # relatorios extras do degrau7 (RELATORIO-DEGRAU7-*.md alem do pre-build)
    for local in sorted(DEGRAU7.glob("RELATORIO-DEGRAU7*.md")):
        add(local, f"{BASE}/degrau7/{local.name}")

    # fonte completa dos arquivos tocados no degrau7
    for local in sorted((DEGRAU7 / "src").rglob("*")):
        if local.is_file():
            add(local, f"{BASE}/degrau7/src/{local.relative_to(DEGRAU7 / 'src')}")
    # patch do degrau7 (a gerar): 0007-degrau7-*.patch e/ou .patch.gz
    patches = sorted(DEGRAU7.glob("0007-degrau7-*.patch")) + \
        sorted(DEGRAU7.glob("0007-degrau7-*.patch.gz"))
    if not patches:
        msg = "patch 0007-degrau7-*.patch[.gz] ainda nao gerado em degrau7/"
        if allow_missing_patch:
            print(f"AVISO (--allow-missing-patch): {msg}")
        else:
            problems.append(msg + " (ou rode com --allow-missing-patch)")
    for local in patches:
        # patch puro grande demais: sobe so o .gz (padrao do degrau6)
        if local.suffix == ".patch" and local.stat().st_size >= MAX_BYTES:
            gz = local.with_suffix(".patch.gz")
            if gz.is_file():
                print(f"patch puro >= {MAX_BYTES} bytes, subindo so o .gz: {local.name}")
                continue
            problems.append(
                f"{local.name} tem {local.stat().st_size} bytes (>= {MAX_BYTES}) "
                f"e nao ha .patch.gz; gere com: gzip -k {local.name}")
            continue
        add(local, f"{BASE}/degrau7/{local.name}")

    return files, problems


# ------------------------------------------------------------- secret scan
SECRET_PATTERNS = [
    ("github-token", re.compile(r"\b(?:ghp|gho|ghu|ghs|ghr)_[A-Za-z0-9]{20,}\b")),
    ("github-pat", re.compile(r"\bgithub_pat_[A-Za-z0-9_]{20,}\b")),
    ("aws-access-key", re.compile(r"\bAKIA[0-9A-Z]{16}\b")),
    ("private-key", re.compile(r"-----BEGIN (?:[A-Z ]+ )?PRIVATE KEY-----")),
    ("slack-token", re.compile(r"\bxox[baprs]-[A-Za-z0-9-]{10,}\b")),
    ("openai/anthropic-key", re.compile(r"\bsk-(?:ant-|proj-)?[A-Za-z0-9_-]{20,}\b")),
    ("bearer-token", re.compile(r"(?i)\bAuthorization:\s*Bearer\s+[A-Za-z0-9._-]{20,}")),
    ("credential-assignment", re.compile(
        r"(?i)\b(?:password|passwd|secret|api[_-]?key|access[_-]?token|"
        r"private[_-]?key|seed[_-]?phrase|mnemonic)\b\s*[:=]\s*['\"][^'\"]{8,}['\"]")),
]
FORBIDDEN_NAMES = re.compile(
    r"(?i)(^\.env($|\.)|credentials?|secrets?|\.(pem|key|p12|pfx|keystore)$)")
TEXT_SUFFIXES = {".fragment", ".md", ".dts", ".dtsi", ".py", ".patch",
                 ".sha256", ".txt", ".c", ".h"}


def read_text_for_scan(local):
    """Bytes crus + texto decodificado. .patch.gz e descomprimido.
    Levanta ValueError se parecer binario."""
    data = local.read_bytes()
    if local.name.endswith(".patch.gz"):
        try:
            raw = gzip.decompress(data)
        except OSError as e:
            raise ValueError(f"gzip invalido: {e}")
    else:
        if local.suffix not in TEXT_SUFFIXES:
            raise ValueError(f"extensao fora da allowlist de texto: {local.suffix}")
        raw = data
    if b"\0" in raw:
        raise ValueError("contem byte NUL (binario?)")
    return data, raw.decode("utf-8", errors="replace")


def secret_scan(files):
    """Retorna lista de problemas (arquivo + padrao + linha, nunca o valor)."""
    problems = []
    for local, _dest in files:
        if FORBIDDEN_NAMES.search(local.name):
            problems.append(f"{local.name}: nome de arquivo proibido (credencial?)")
            continue
        try:
            data, text = read_text_for_scan(local)
        except ValueError as e:
            problems.append(f"{local.name}: {e}")
            continue
        if len(data) >= MAX_BYTES:
            problems.append(f"{local.name}: {len(data)} bytes >= {MAX_BYTES}")
        for name, pattern in SECRET_PATTERNS:
            for m in pattern.finditer(text):
                line = text.count("\n", 0, m.start()) + 1
                problems.append(f"{local.name}:{line}: possivel segredo ({name})")
    return problems


# ------------------------------------------------------------------ upload
def call(*args):
    out = subprocess.run(["python3", str(HELPER), *args],
                         capture_output=True, text=True, timeout=180)
    return json.loads(out.stdout)


def put(local, dest):
    data = local.read_bytes()
    cur = call("get", f"/repos/01q9/projetos/contents/{dest}")
    payload = {"message": f"a01-kernel v15-510-gki degrau7: {dest.split('/')[-1]}",
               "content": base64.b64encode(data).decode()}
    if cur["status"] == 200:
        blob = b"blob " + str(len(data)).encode() + b"\0" + data
        if hashlib.sha1(blob).hexdigest() == cur["body"]["sha"]:
            print("skip (igual)", dest)
            return
        payload["sha"] = cur["body"]["sha"]
    elif cur["status"] != 404:
        print(f"GET inesperado {cur['status']} em {dest}, abortando sem PUT")
        print(json.dumps(cur)[:500])
        sys.exit(1)
    tmp = None
    try:
        with tempfile.NamedTemporaryFile("w", suffix=".json", delete=False) as f:
            json.dump(payload, f)
            tmp = f.name
        res = call("put-json", f"/repos/01q9/projetos/contents/{dest}", tmp)
    finally:
        if tmp:
            pathlib.Path(tmp).unlink(missing_ok=True)
    print(res["status"], dest)
    if res["status"] not in (200, 201):
        print(json.dumps(res)[:500])
        sys.exit(1)


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--dry-run", action="store_true",
                    help="lista arquivos + secret scan, sem nenhuma chamada de rede")
    ap.add_argument("--allow-missing-patch", action="store_true",
                    help="permite subir antes do patch 0007 existir")
    args = ap.parse_args()

    files, problems = collect(args.allow_missing_patch)
    print(f"--- {len(files)} arquivo(s) candidatos (sem binarios) ---")
    for local, dest in files:
        print(f"{local.stat().st_size:>8}  {local.relative_to(ROOT)}  ->  {dest}")

    problems += secret_scan(files)
    if problems:
        print("\nABORTADO antes de qualquer upload:")
        for p in problems:
            print(" -", p)
        return 2
    print("secret scan: limpo")

    if args.dry_run:
        print("dry-run: nada foi enviado (sem rede). "
              "Pra subir: python3 upload-github.py")
        return 0

    for local, dest in files:
        put(local, dest)
    print("upload ok (nada foi deletado)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
