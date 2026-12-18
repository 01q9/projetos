#!/usr/bin/env python3
"""
Gera dtbo-neutro.img: 9 overlays no-op no mesmo formato dt_table do
dtbo stock minerado (degrau1/staging/dtbo/dtbo.img).

- Le model + qcom,board-id de cada overlay stock direto do binario FDT.
- Compila overlays neutros (so a raiz, sem fragment/__fixups__/__symbols__)
  com o dtc da arvore out-degrau7, sem -@.
- Monta header dt_table identico em estrutura ao stock (magic, header/
  entry 32 B, entries_offset 32, page_size 2048, version 0, id/rev/custom
  zerados, overlays contiguos a partir do offset 320) e preenche com
  zeros ate o tamanho do arquivo stock (8 MiB, tamanho da particao do
  doador) para nao deixar resto de AVB/footer stock na particao.
- NAO copia trailer Samsung SignerVer02 nem vbmeta/AVB stock: a
  assinatura stock nao valeria para conteudo novo (ver README).
- Nada e flashado; isto so escreve arquivos na VM.
"""
import hashlib
import struct
import subprocess
import sys
from pathlib import Path

BASE = Path.home() / "workspace/a01-kernel-510-gki"
STOCK = BASE / "degrau1/staging/dtbo/dtbo.img"
DTC = BASE / "out-degrau7/scripts/dtc/dtc"
OUTDIR = BASE / "degrau7-diagnostico"
OVERLAY_DIR = OUTDIR / "overlays-neutros"
OUT = OUTDIR / "dtbo-neutro.img"

DT_TABLE_MAGIC = 0xD7B7AB1E
FDT_MAGIC = 0xD00DFEED


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def parse_dt_table(data: bytes):
    magic, total, hdr, esz, ecnt, eoff, page, ver = struct.unpack(
        ">8I", data[:32])
    assert magic == DT_TABLE_MAGIC, hex(magic)
    entries = []
    for i in range(ecnt):
        size, offset, id_, rev, c0, c1, c2, c3 = struct.unpack(
            ">8I", data[eoff + i * esz:eoff + (i + 1) * esz])
        entries.append(dict(index=i, size=size, offset=offset, id=id_,
                            rev=rev, custom=[c0, c1, c2, c3]))
    header = dict(magic=magic, total_size=total, header_size=hdr,
                  entry_size=esz, entry_count=ecnt, entries_offset=eoff,
                  page_size=page, version=ver)
    return header, entries


def fdt_root_props(fdt: bytes):
    """Parser FDT minimo: propriedades da raiz + nomes de nos de 1o nivel."""
    (magic, totalsize, off_struct, off_strings, off_rsvmap, version,
     last_comp, boot_cpuid, size_strings, size_struct) = struct.unpack(
        ">10I", fdt[:40])
    assert magic == FDT_MAGIC, hex(magic)
    strings = fdt[off_strings:off_strings + size_strings]

    def string_at(off):
        end = strings.index(b"\0", off)
        return strings[off:end].decode()

    props = {}
    children = []
    pos = off_struct
    depth = -1
    while pos < off_struct + size_struct:
        token, = struct.unpack(">I", fdt[pos:pos + 4])
        pos += 4
        if token == 1:  # FDT_BEGIN_NODE
            end = fdt.index(b"\0", pos)
            name = fdt[pos:end].decode()
            pos = (end + 4) & ~3
            depth += 1
            if depth == 1:
                children.append(name)
        elif token == 2:  # FDT_END_NODE
            depth -= 1
        elif token == 3:  # FDT_PROP
            length, nameoff = struct.unpack(">II", fdt[pos:pos + 8])
            pos += 8
            value = fdt[pos:pos + length]
            pos += (length + 3) & ~3
            if depth == 0:
                props[string_at(nameoff)] = value
        elif token == 4:  # FDT_NOP
            pass
        elif token == 9:  # FDT_END
            break
        else:
            raise ValueError(f"token FDT invalido {token} em {pos - 4}")
    return props, children, totalsize


def main():
    stock = STOCK.read_bytes()
    header, entries = parse_dt_table(stock)
    print(f"stock: {STOCK} {len(stock)} B sha256={sha256(stock)}")
    print(f"stock header: {header}")
    assert header["entry_count"] == 9

    OVERLAY_DIR.mkdir(parents=True, exist_ok=True)
    neutrals = []
    for e in entries:
        fdt = stock[e["offset"]:e["offset"] + e["size"]]
        props, children, totalsize = fdt_root_props(fdt)
        model = props["model"].rstrip(b"\0").decode()
        board = struct.unpack(">2I", props["qcom,board-id"])
        print(f"[{e['index']}] stock size={e['size']} offset={e['offset']} "
              f"model={model!r} board-id=<{board[0]:#x} {board[1]:#x}> "
              f"filhos_raiz={len(children)}")
        assert totalsize == e["size"]

        dts = (
            "/dts-v1/;\n\n"
            "/* Overlay neutro (no-op) gerado por gerar-dtbo-neutro.py:\n"
            " * mesma raiz do overlay stock homólogo, sem fragmentos,\n"
            " * sem __fixups__/__symbols__. Nao altera a base. */\n"
            "/ {\n"
            f"\tmodel = \"{model}\";\n"
            f"\tqcom,board-id = <{board[0]:#x} {board[1]:#x}>;\n"
            "};\n"
        )
        dts_path = OVERLAY_DIR / f"overlay-neutro-{e['index']:02d}.dts"
        dtbo_path = OVERLAY_DIR / f"overlay-neutro-{e['index']:02d}.dtbo"
        dts_path.write_text(dts)
        subprocess.run([str(DTC), "-I", "dts", "-O", "dtb",
                        "-o", str(dtbo_path), str(dts_path)],
                       check=True)
        blob = dtbo_path.read_bytes()
        nprops, nchildren, ntotal = fdt_root_props(blob)
        assert nprops["model"].rstrip(b"\0").decode() == model
        assert struct.unpack(">2I", nprops["qcom,board-id"]) == board
        assert nchildren == [], nchildren
        for bad in (b"__fixups__", b"__symbols__", b"__local_fixups__",
                    b"fragment"):
            assert bad not in blob, bad
        assert ntotal == len(blob)
        print(f"    neutro: {len(blob)} B sha256={sha256(blob)}")
        neutrals.append(blob)

    first_offset = header["header_size"] + \
        header["entry_size"] * header["entry_count"]
    offsets = []
    pos = first_offset
    for blob in neutrals:
        offsets.append(pos)
        pos += len(blob)
    total_size = pos

    out = bytearray()
    out += struct.pack(">8I", DT_TABLE_MAGIC, total_size,
                       header["header_size"], header["entry_size"],
                       header["entry_count"], header["entries_offset"],
                       header["page_size"], header["version"])
    for blob, offset in zip(neutrals, offsets):
        out += struct.pack(">8I", len(blob), offset, 0, 0, 0, 0, 0, 0)
    for blob in neutrals:
        out += blob
    assert len(out) == total_size
    # Padding de zeros ate o tamanho do arquivo stock (particao do doador).
    if len(out) < len(stock):
        out += b"\0" * (len(stock) - len(out))
    OUT.write_bytes(bytes(out))

    # Auto-verificacao: re-parse do arquivo gerado.
    data = OUT.read_bytes()
    h2, e2 = parse_dt_table(data)
    print(f"\nneutro: {OUT} {len(data)} B sha256={sha256(data)}")
    print(f"neutro header: {h2}")
    for e in e2:
        fdt = data[e["offset"]:e["offset"] + e["size"]]
        props, children, _ = fdt_root_props(fdt)
        model = props["model"].rstrip(b"\0").decode()
        board = struct.unpack(">2I", props["qcom,board-id"])
        print(f"[{e['index']}] offset={e['offset']} size={e['size']} "
              f"id={e['id']} rev={e['rev']} custom={e['custom']} "
              f"model={model!r} board-id=<{board[0]:#x} {board[1]:#x}> "
              f"filhos={children}")
    tail = data[h2["total_size"]:]
    assert all(b == 0 for b in tail), "padding nao-zero"
    print(f"padding apos total_size: {len(tail)} B, todos zero")
    return 0


if __name__ == "__main__":
    sys.exit(main())
