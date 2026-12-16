#!/usr/bin/env python3
"""Empacota boot.img experimental do kernel 5.10 (degrau 1) pro Galaxy A01.

Reutiliza EXATAMENTE o metodo provado do repack-v13.py / repack-v14.py
(python puro, struct + hashlib; sem mkbootimg, sem avbtool):

  - Doador padrao: boot-a01q-v14-oc.img (o boot.img stock original,
    ~/workspace/a01-kernel/boot.img, nao existe mais na VM; o v14 carrega
    ramdisk/DTB/cmdline originais, identicos aos do v13).
  - Header v2 (page 2048, name=msm8937): copia a primeira pagina do doador
    inteira (cmdline, extra_cmdline, enderecos, os_version, dtb_addr
    herdados) e remenda kernel_size (offset 8), dtb_size (offset 1648,
    so muda com --dtb) e o id (offset 576, SHA1 inclui o DTB escolhido).
  - Corpo: header + kernel + ramdisk do doador + DTB (do doador, ou o
    externo de --dtb no degrau 1), cada blob
    com padding de zeros ate multiplo da page. second_size e
    recovery_dtbo_size sao 0 no doador (verificado; se nao forem, aborta
    em vez de descartar em silencio como os scripts antigos fariam).
  - id: SHA1 sobre kernel, ramdisk, second vazio e DTB, cada um seguido
    do tamanho em u32 little-endian (igual ao v13/v14; recovery_dtbo nao
    entra, como no metodo original -- nao "consertar", e uma variavel so).
  - AVB: copia o vbmeta do doador (nao assinado, algorithm=NONE), remenda
    o hash descriptor "boot" em offset fixo 256 (asserts garantem que o
    layout e o mesmo do doador conhecido): image_size = tamanho do corpo,
    salt = sha256(kernel), digest = sha256(salt + corpo). Footer AVBf de
    64 bytes no fim, imagem final com exatamente 64 MiB (zeros no meio).

Novidade degrau 1 vs degrau 0: --dtb DTB externo novo (1 FDT ou varios
FDTs concatenados, como o stock de 2 FDTs; validacao estrita de magic
d00dfeed + totalsize consumindo o arquivo exato, sem lixo/padding no fim).
Sem --dtb, comportamento identico ao degrau 0 (DTB do doador). O AVB nao
muda de metodo: digest = sha256(salt + corpo) cobre o DTB novo porque o
corpo o inclui; salt continua sha256(kernel) (metodo provado v13/v14).

Novidade vs v13/v14 (so embalagem, nao muda o formato):
  - Aceita Image arm64 crua OU Image.gz. Os v13/v14 embutiam Image.gz
    (gzip, magic 1f8b) e o ABL bootou assim; Image crua e gzipada aqui
    (mtime=0, deterministico) pra manter o mesmo formato provado.
    Use --no-gzip pra embutir a Image crua como esta (nao provado no ABL).
  - Validacoes que falham alto (exit != 0, sem escrever saida parcial):
    kernel inexistente/vazio/sem magic arm64, doador errado, estouro dos
    64 MiB da particao boot, saida ja existente sem --force.
  - Auto-verificacao em memoria antes de escrever: header v2, footer,
    digest AVB e id recalculados conferem com o que foi gravado.

RISCO / ESTADO: degrau 0. O DTB stock (bindings downstream 4.9) NAO casa
com um kernel 5.10 mainline/ACK -- o esperado e NAO bootar (logo/fastboot).
Isto e artefato de empacotamento, nao kernel testado. Flash PROIBIDO sem
backup TWRP novo (o do SD foi formatado em 2026-12-14), bateria >50% e
ordem explicita da Lizi. Rollback: TWRP restore so do boot v13/v14.

Uso:
  repack-510-degrau1.py IMAGE[.gz] [--dtb DTB_NOVO.dtb] [--donor BOOT.img]
                [--out SAIDA.img] [--dry-run] [--no-gzip] [--force]
  repack-510-degrau1.py --dry-run [--dtb DTB_NOVO.dtb]
                # so valida doador/DTB e mostra o orcamento
"""

import argparse
import gzip
import hashlib
import io
import os
import struct
import sys

PAGE = 2048
TOTAL = 67108864  # 64 MiB, tamanho da particao boot / imagem final v13/v14
ARM64_MAGIC = b"ARM\x64"  # offset 56 da Image arm64 (0x644d5241)
DEFAULT_DONOR = "/home/hatch/workspace/a01-kernel-v14-oc/boot-a01q-v14-oc.img"
DEFAULT_OUT = os.path.join(
    os.path.dirname(os.path.abspath(__file__)),
    "boot-a01q-v15-510-gki-degrau1.img",
)


def fail(msg):
    print(f"ERRO: {msg}", file=sys.stderr)
    sys.exit(1)


def pages(n):
    return (n + PAGE - 1) // PAGE * PAGE


def parse_donor(path):
    if not os.path.isfile(path):
        fail(f"doador nao existe: {path}")
    orig = open(path, "rb").read()
    if len(orig) != TOTAL:
        fail(f"doador com {len(orig)} bytes, esperado {TOTAL} (64 MiB): {path}")
    if orig[:8] != b"ANDROID!":
        fail(f"doador sem magic ANDROID!: {path}")
    (ks, ka, rs, ra, ss, sa, tags, page, ver, osv) = struct.unpack_from(
        "<10I", orig, 8
    )
    if page != PAGE or ver != 2:
        fail(f"doador page={page} header_version={ver}, esperado page=2048 v2")
    name = orig[48:64].split(b"\x00")[0]
    if name != b"msm8937":
        fail(f"doador name={name!r}, esperado b'msm8937' (doador errado?)")
    if ss != 0:
        fail(f"doador second_size={ss} != 0; metodo v13/v14 nao carrega second")
    rdtbo_size, _rdtbo_off, header_size, dtb_size, _dtb_addr = struct.unpack_from(
        "<IQIIQ", orig, 1632
    )
    if rdtbo_size != 0:
        fail(
            f"doador recovery_dtbo_size={rdtbo_size} != 0; "
            "metodo v13/v14 nao carrega recovery_dtbo"
        )
    if header_size != 1660:
        fail(f"doador header_size={header_size}, esperado 1660 (v2)")

    r_off = PAGE + pages(ks)
    ramdisk = orig[r_off : r_off + rs]
    dtb_off = r_off + pages(rs)
    dtb = orig[dtb_off : dtb_off + dtb_size]
    if len(ramdisk) != rs or len(dtb) != dtb_size:
        fail("ramdisk/DTB do doador truncados (offsets fora da imagem)")
    if ramdisk[:2] != b"\x1f\x8b":
        fail("ramdisk do doador nao e gzip (magic 1f8b esperado)")
    if dtb[:4] != bytes.fromhex("d00dfeed"):
        fail("DTB do doador sem magic d00dfeed")

    footer = orig[-64:]
    if footer[:4] != b"AVBf":
        fail("doador sem footer AVBf nos ultimos 64 bytes")
    o_major, o_minor, _o_imgsz, o_vb_off, o_vb_size = struct.unpack_from(
        ">IIQQQ", footer, 4
    )
    vbmeta = orig[o_vb_off : o_vb_off + o_vb_size]
    if len(vbmeta) != o_vb_size or vbmeta[:4] != b"AVB0":
        fail("vbmeta do doador invalido/truncado")
    auth_size, _aux_size = struct.unpack_from(">QQ", vbmeta, 12)
    (algorithm,) = struct.unpack_from(">I", vbmeta, 28)
    desc_off, _desc_size = struct.unpack_from(">QQ", vbmeta, 96)
    if algorithm != 0 or auth_size != 0:
        fail(
            f"vbmeta do doador assinado (algorithm={algorithm}, "
            f"auth_size={auth_size}); remendar descriptor invalidaria a "
            "assinatura -- metodo v13/v14 pressupoe vbmeta nao assinado"
        )
    if desc_off != 0:
        fail(f"vbmeta descriptors_offset={desc_off} != 0; layout != doador conhecido")
    # Hash descriptor fixo em 256, como no repack-v13/v14.
    desc = 256
    tag, _num_bytes = struct.unpack_from(">QQ", vbmeta, desc)
    if tag != 2:
        fail(f"descriptor em 256 com tag={tag}, esperado 2 (hash descriptor)")
    hash_algo = vbmeta[desc + 24 : desc + 56].split(b"\x00")[0]
    pn, salt_len, digest_len, _flags = struct.unpack_from(">IIII", vbmeta, desc + 56)
    name_off = desc + 132
    if hash_algo != b"sha256" or salt_len != 32 or digest_len != 32:
        fail(
            f"hash descriptor inesperado: algo={hash_algo!r} "
            f"salt_len={salt_len} digest_len={digest_len}"
        )
    if vbmeta[name_off : name_off + pn] != b"boot":
        fail("hash descriptor nao e da particao 'boot'")

    return {
        "raw": orig,
        "kernel_size": ks,
        "ramdisk": ramdisk,
        "dtb": dtb,
        "cmdline": orig[64:576].split(b"\x00")[0].decode(errors="replace"),
        "vbmeta": vbmeta,
        "footer_major": o_major,
        "footer_minor": o_minor,
    }


def load_kernel(path, no_gzip):
    if not path:
        fail("nenhuma Image informada (uso: repack-510.py IMAGE[.gz])")
    if not os.path.isfile(path):
        fail(f"Image nao existe: {path}")
    data = open(path, "rb").read()
    if not data:
        fail(f"Image vazia: {path}")
    if data[:2] == b"\x1f\x8b":  # Image.gz, formato embutido no v13/v14
        try:
            head = gzip.GzipFile(fileobj=io.BytesIO(data)).read(64)
        except Exception as exc:  # gzip truncado/corrompido
            fail(f"Image.gz nao descomprime: {path} ({exc})")
        if len(head) < 60 or head[56:60] != ARM64_MAGIC:
            fail(f"gzip nao contem Image arm64 (magic ARM\\x64 ausente): {path}")
        return data, f"Image.gz como esta ({len(data)} bytes)"
    if len(data) >= 60 and data[56:60] == ARM64_MAGIC:  # Image crua
        if no_gzip:
            return data, f"Image crua embutida sem gzip ({len(data)} bytes, --no-gzip)"
        buf = io.BytesIO()
        with gzip.GzipFile(filename="", mode="wb", fileobj=buf,
                           compresslevel=9, mtime=0) as gz:
            gz.write(data)
        blob = buf.getvalue()
        return blob, (
            f"Image crua ({len(data)} bytes) gzipada p/ {len(blob)} bytes "
            "(formato provado do v13/v14)"
        )
    fail(f"arquivo nao e Image arm64 nem Image.gz (magic nao confere): {path}")


def load_dtb(path):
    """Le DTB externo: 1 FDT ou FDTs concatenados (stock = 2), exato."""
    if not os.path.isfile(path):
        fail(f"DTB nao existe: {path}")
    data = open(path, "rb").read()
    if not data:
        fail(f"DTB vazio: {path}")
    off, count = 0, 0
    while off < len(data):
        if len(data) - off < 40:
            fail(f"DTB {path}: {len(data) - off} bytes sobrando apos "
                 f"{count} FDT(s) (lixo/padding no fim? dtb_size tem que "
                 "ser exato)")
        magic, total = struct.unpack_from(">II", data, off)
        if magic != 0xD00DFEED:
            fail(f"DTB {path}: magic {magic:#010x} no offset {off}, "
                 "esperado d00dfeed")
        if total < 40 or off + total > len(data):
            fail(f"DTB {path}: FDT #{count} totalsize={total} invalido "
                 f"(restam {len(data) - off} bytes)")
        off += total
        count += 1
    return data, count


def build(donor, kernel, dtb=None):
    orig = donor["raw"]
    ramdisk = donor["ramdisk"]
    dtb = donor["dtb"] if dtb is None else dtb

    header = bytearray(orig[:PAGE])  # herda cmdline/enderecos/name/dtb_*
    struct.pack_into("<I", header, 8, len(kernel))
    struct.pack_into("<I", header, 1648, len(dtb))  # dtb_size (v2)
    sha = hashlib.sha1()
    for blob in (kernel, ramdisk, b"", dtb):
        sha.update(blob)
        sha.update(struct.pack("<I", len(blob)))
    header[576:608] = sha.digest() + b"\x00" * 12

    body = (
        bytes(header)
        + kernel + b"\x00" * (pages(len(kernel)) - len(kernel))
        + ramdisk + b"\x00" * (pages(len(ramdisk)) - len(ramdisk))
        + dtb + b"\x00" * (pages(len(dtb)) - len(dtb))
    )
    img_size = len(body)

    vbmeta = bytearray(donor["vbmeta"])
    desc = 256
    struct.pack_into(">Q", vbmeta, desc + 16, img_size)
    salt = hashlib.sha256(kernel).digest()
    digest = hashlib.sha256(salt + body).digest()
    (pn,) = struct.unpack_from(">I", vbmeta, desc + 56)
    name_off = desc + 132
    vbmeta[name_off + pn : name_off + pn + 32] = salt
    vbmeta[name_off + pn + 32 : name_off + pn + 64] = digest

    if img_size + len(vbmeta) + 64 > TOTAL:
        fail(
            f"estoura a particao boot: corpo {img_size} + vbmeta "
            f"{len(vbmeta)} + footer 64 = {img_size + len(vbmeta) + 64} "
            f"> {TOTAL} (64 MiB). Kernel embutido: {len(kernel)} bytes; "
            f"maximo p/ este doador: "
            f"{TOTAL - 64 - len(vbmeta) - PAGE - pages(len(ramdisk)) - pages(len(dtb))} "
            "bytes (com padding de page)."
        )
    out = bytearray(body) + vbmeta
    out += b"\x00" * (TOTAL - 64 - len(out))
    out += struct.pack(
        ">4sIIQQQ", b"AVBf", donor["footer_major"], donor["footer_minor"],
        img_size, img_size, len(vbmeta),
    ) + b"\x00" * 28
    if len(out) != TOTAL:
        fail(f"tamanho final {len(out)} != {TOTAL}")
    return bytes(out), img_size


def self_verify(out, donor, kernel, img_size, dtb=None):
    """Reparseia a saida em memoria; qualquer divergencia aborta sem gravar."""
    dtb = donor["dtb"] if dtb is None else dtb
    if out[:8] != b"ANDROID!" or len(out) != TOTAL:
        fail("auto-verificacao: magic/tamanho final errados")
    ks, _ka, rs, _ra, _ss, _sa, _tags, page, ver, _osv = struct.unpack_from(
        "<10I", out, 8
    )
    if page != PAGE or ver != 2 or ks != len(kernel) or rs != len(donor["ramdisk"]):
        fail("auto-verificacao: header v2/kernel_size/ramdisk_size errados")
    if out[48:64].split(b"\x00")[0] != b"msm8937":
        fail("auto-verificacao: name != msm8937")
    if out[64:576] != donor["raw"][64:576]:
        fail("auto-verificacao: cmdline diverge do doador")
    (out_dtb_size,) = struct.unpack_from("<I", out, 1648)
    dtb_off = PAGE + pages(len(kernel)) + pages(len(donor["ramdisk"]))
    if out_dtb_size != len(dtb) or out[dtb_off : dtb_off + len(dtb)] != dtb:
        fail("auto-verificacao: dtb_size/blob do DTB nao confere")
    sha = hashlib.sha1()
    for blob in (kernel, donor["ramdisk"], b"", dtb):
        sha.update(blob)
        sha.update(struct.pack("<I", len(blob)))
    if out[576:596] != sha.digest():
        fail("auto-verificacao: id do header nao confere")
    footer = out[-64:]
    if footer[:4] != b"AVBf":
        fail("auto-verificacao: footer sem AVBf")
    _maj, _min, f_imgsz, f_vb_off, f_vb_size = struct.unpack_from(
        ">IIQQQ", footer, 4
    )
    if f_imgsz != img_size or f_vb_off != img_size:
        fail("auto-verificacao: footer image_size/vbmeta_offset errados")
    vbmeta = out[f_vb_off : f_vb_off + f_vb_size]
    if vbmeta[:4] != b"AVB0":
        fail("auto-verificacao: vbmeta sem AVB0")
    desc = 256
    (d_imgsz,) = struct.unpack_from(">Q", vbmeta, desc + 16)
    (pn,) = struct.unpack_from(">I", vbmeta, desc + 56)
    name_off = desc + 132
    salt = vbmeta[name_off + pn : name_off + pn + 32]
    digest = vbmeta[name_off + pn + 32 : name_off + pn + 64]
    if d_imgsz != img_size:
        fail("auto-verificacao: image_size do descriptor errado")
    if salt != hashlib.sha256(kernel).digest():
        fail("auto-verificacao: salt AVB nao confere")
    if digest != hashlib.sha256(salt + out[:img_size]).digest():
        fail("auto-verificacao: digest AVB nao confere")


def main(argv=None):
    ap = argparse.ArgumentParser(
        description="boot.img 5.10 degrau 1 pro A01 (metodo repack v13/v14). "
                    "Esperado NAO bootar; flash proibido sem backup novo + ordem da Lizi."
    )
    ap.add_argument("image", nargs="?", help="Image arm64 crua ou Image.gz nova")
    ap.add_argument("--dtb", default=None,
                    help="DTB externo novo (1 FDT ou FDTs concatenados); "
                         "sem ele, usa o DTB stock do doador (degrau 0)")
    ap.add_argument("--donor", default=DEFAULT_DONOR,
                    help=f"boot.img doador de ramdisk/DTB/cmdline (padrao: {DEFAULT_DONOR})")
    ap.add_argument("--out", default=DEFAULT_OUT,
                    help=f"saida (padrao: {DEFAULT_OUT})")
    ap.add_argument("--dry-run", action="store_true",
                    help="valida doador/Image e mostra tamanhos, sem escrever nada")
    ap.add_argument("--no-gzip", action="store_true",
                    help="embute Image crua sem gzipar (nao provado no ABL)")
    ap.add_argument("--force", action="store_true",
                    help="sobrescreve a saida se ja existir")
    args = ap.parse_args(argv)

    donor = parse_donor(args.donor)
    if args.dtb:
        dtb, dtb_count = load_dtb(args.dtb)
        dtb_src = f"{args.dtb} ({dtb_count} FDT(s) concatenado(s))"
    else:
        dtb, dtb_src = donor["dtb"], "doador (stock, sem --dtb)"
    max_kernel = (
        TOTAL - 64 - len(donor["vbmeta"]) - PAGE
        - pages(len(donor["ramdisk"])) - pages(len(dtb))
    )
    print(f"doador: {args.donor}")
    print(f"  ramdisk {len(donor['ramdisk'])} B sha256 "
          f"{hashlib.sha256(donor['ramdisk']).hexdigest()}")
    print(f"  dtb     {len(dtb)} B sha256 "
          f"{hashlib.sha256(dtb).hexdigest()} [{dtb_src}]")
    print(f"  cmdline: {donor['cmdline']}")
    print(f"  orcamento: kernel embutido max {max_kernel} B "
          f"({max_kernel / 1048576:.2f} MiB) p/ caber em 64 MiB")

    if args.dry_run and not args.image:
        print("dry-run sem Image: doador/DTB OK, nada escrito.")
        return 0

    kernel, how = load_kernel(args.image, args.no_gzip)
    print(f"kernel: {args.image} -> {how}")
    if pages(len(kernel)) > max_kernel:
        fail(
            f"kernel embutido {len(kernel)} B (padded {pages(len(kernel))}) "
            f"estoura o orcamento de {max_kernel} B da particao boot (64 MiB)"
        )

    out, img_size = build(donor, kernel, dtb)
    self_verify(out, donor, kernel, img_size, dtb)
    print(f"corpo (header+kernel+ramdisk+dtb): {img_size} B; "
          f"imagem final: {len(out)} B (64 MiB)")
    print(f"sha256: {hashlib.sha256(out).hexdigest()}")

    if args.dry_run:
        print("dry-run: empacotamento validado em memoria, nada escrito.")
        return 0
    if os.path.exists(args.out) and not args.force:
        fail(f"saida ja existe (use --force p/ sobrescrever): {args.out}")
    tmp = args.out + ".tmp"
    with open(tmp, "wb") as fh:
        fh.write(out)
    os.replace(tmp, args.out)
    print(f"escrito: {args.out}")
    print("LEMBRETE: degrau 1, nao testado no aparelho. Flash proibido sem "
          "backup TWRP novo, bateria >50% e ordem explicita da Lizi. "
          "Rollback: TWRP restore so boot v13/v14.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
