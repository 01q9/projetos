#!/usr/bin/env python3
"""
Gera dtbo-neutro-avbnone.img: mesmo corpo dt_table do dtbo-neutro.img
(1652 B, 9 overlays no-op) + vbmeta embutido algorithm=NONE com hash
descriptor sha256 recalculado + footer AVBf, total 8 MiB.

Motivo: o neutro sem footer foi flashado (com v14-oc) e o ABL rejeitou
-> download mode. A forma aqui espelha byte a byte o desenho do boot
v14-oc que este ABL aceita/bootou (footer AVBf 1.0, vbmeta AVB0
algorithm=0/NONE, auth_size=0, flags=0, um hash descriptor sha256 com
salt/digest de 32 B, sem trailer Samsung SignerVer02), adaptando:
partition_name='dtbo', image_size=1652, vbmeta_offset=4096
(align4096 do original, mesma geometria do dtbo stock doador:
original=1793515 -> vbmeta em 1794048=438*4096).
Sem avbtool na VM: construcao manual com struct+hashlib, como os
repack-v13/v14. Nada e flashado; so escreve arquivo na VM.
"""
import hashlib
import struct
from pathlib import Path

BASE = Path.home() / "workspace/a01-kernel-510-gki/degrau7-diagnostico"
NEUTRO = BASE / "dtbo-neutro.img"
OUT = BASE / "dtbo-neutro-avbnone.img"
PARTITION_SIZE = 8388608  # 8 MiB, tamanho do arquivo/particao do doador F
VB_META_OFFSET = 4096     # align4096(1652), geometria do stock


def build_vbmeta(body: bytes) -> bytes:
    # Hash descriptor (tag 2), mesmo layout do stock e do boot aceito:
    # tag u64, num_bytes_following u64, image_size u64, hash_algorithm
    # char[32], partition_name_size u32, salt_size u32, digest_size u32,
    # flags u32, depois nome+salt+digest. Total 200 B, nbf=184.
    salt = hashlib.sha256(body).digest()  # deterministico (repack usa idem)
    digest = hashlib.sha256(salt + body).digest()
    name = b"dtbo"
    # reserved[60] apos flags: nome comeca em desc+132 (idem stock/boot)
    desc = struct.pack(">QQQ32sIIII60s", 2, 184, len(body),
                       b"sha256", len(name), len(salt), len(digest), 0, b"")
    desc += name + salt + digest
    assert len(desc) == 200
    # Aux block: descriptors + pubkey(0) + pubkey_metadata(0),
    # preenchido ate multiplo de 64 (stock: 1232->1280; boot: 416->448).
    aux = desc + b"\0" * ((64 - len(desc) % 64) % 64)
    assert len(aux) == 256
    # Header AvbVBMetaImageHeader (256 B), campos como o boot aceito:
    # major/minor 1.0, auth_size=0 (NONE, sem assinatura), algorithm=0,
    # hash/sig vazios, pubkey_off=desc_size, descriptors em aux+0,
    # rollback_index=0, flags=0, release 'avbtool 1.3.0' (idem boot).
    header = struct.pack(
        ">4sIIQQIQQQQQQQQQQQII48s80s",
        b"AVB0", 1, 0, 0, len(aux), 0,
        0, 0, 0, 0, len(desc), 0, len(desc), 0,
        0, len(desc), 0, 0, 0,
        b"avbtool 1.3.0", b"")
    assert len(header) == 256
    return header + aux  # 512 B


def main():
    neutro = NEUTRO.read_bytes()
    assert len(neutro) == PARTITION_SIZE
    magic, total_size = struct.unpack_from(">II", neutro, 0)
    assert magic == 0xD7B7AB1E and total_size == 1652
    assert not any(neutro[total_size:]), "neutro deveria ser zeros apos o corpo"
    body = neutro[:total_size]

    vbmeta = build_vbmeta(body)
    out = bytearray(PARTITION_SIZE)  # zeros
    out[:len(body)] = body
    out[VB_META_OFFSET:VB_META_OFFSET + len(vbmeta)] = vbmeta
    footer = struct.pack(">4sIIQQQ28s", b"AVBf", 1, 0, len(body),
                         VB_META_OFFSET, len(vbmeta), b"")
    assert len(footer) == 64
    out[-64:] = footer
    OUT.write_bytes(bytes(out))
    print(f"{OUT} {len(out)} B sha256={hashlib.sha256(bytes(out)).hexdigest()}")
    print(f"corpo dt_table {len(body)} B sha256={hashlib.sha256(body).hexdigest()}")
    print(f"vbmeta @{VB_META_OFFSET} {len(vbmeta)} B; footer AVBf nos ultimos 64 B")


if __name__ == "__main__":
    main()
