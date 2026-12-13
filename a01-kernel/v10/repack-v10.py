#!/usr/bin/env python3
"""v10: same v9 (sem overclock) kernel, packaging fixed vs v1-v9 repacks.

Defects in v1-v9 repack.py: copied original header page changing ONLY
kernel_size, so (a) mkbootimg id field stayed the ORIGINAL image's id,
(b) AVB hash footer + embedded vbmeta of the original were dropped
(zero padding to 64MB instead).

v10: recompute id (SHA1 over kernel,ramdisk,second,dtb each followed by
LE u32 size, per mkbootimg), and append AVB vbmeta hash descriptor +
footer structurally identical to original ROM boot.img (avbtool 1.3.0,
algorithm NONE, hash descriptor partition 'boot', salt=sha256(kernel.gz)
as in original, digest=sha256(salt+image[:original_image_size])).
One variable vs v9: packaging only. Kernel/ramdisk/DTBs byte-identical.
"""
import struct, hashlib

PAGE = 2048
TOTAL = 67108864
ORIG = '/home/hatch/workspace/a01-kernel/boot.img'
V9 = '/home/hatch/workspace/a01-kernel-v9/boot-a01q-userns-v9.img'
OUT = '/home/hatch/workspace/a01-kernel-v10/boot-a01q-userns-v10.img'

orig = open(ORIG, 'rb').read()
v9 = bytearray(open(V9, 'rb').read())
ks, ka, rs, ra, ss, sa, tags, page, ver, osv = struct.unpack_from('<10I', v9, 8)
assert page == PAGE and ver == 2

def pages(n): return (n + PAGE - 1) // PAGE * PAGE
k_off = PAGE
r_off = k_off + pages(ks)
dtb_off = r_off + pages(rs)
dtb_size = struct.unpack_from('<I', v9, 1648)[0]
kernel = bytes(v9[k_off:k_off+ks])
ramdisk = bytes(v9[r_off:r_off+rs])
dtb = bytes(v9[dtb_off:dtb_off+dtb_size])
assert dtb[:4] == bytes.fromhex('d00dfeed')

# (a) recompute mkbootimg id
sha = hashlib.sha1()
for blob in (kernel, ramdisk, b'', dtb):
    sha.update(blob)
    sha.update(struct.pack('<I', len(blob)))
new_id = sha.digest()
old_id = bytes(v9[576:596])
v9[576:608] = new_id + b'\x00' * 12
print('old id', old_id.hex())
print('new id', new_id.hex())

# (b) AVB hash footer like original
orig_footer = orig[-64:]
assert orig_footer[:4] == b'AVBf'
o_major, o_minor, o_imgsz, o_vb_off, o_vb_size = struct.unpack_from('>IIQQQ', orig_footer, 4)
orig_vbmeta = bytearray(orig[o_vb_off:o_vb_off+o_vb_size])
assert orig_vbmeta[:4] == b'AVB0'

# image content ends after DTB, page aligned (original: imgsz page-aligned)
img_size = dtb_off + pages(dtb_size)
vb_off = img_size
vbmeta = bytearray(orig_vbmeta)
# descriptor at aux offset 256: tag8 num_following8 image_size8 alg32
# name_size4 salt_size4 digest_size4 flags4 reserved60 name salt digest
desc = 256
tag, nf, _ = struct.unpack_from('>QQQ', vbmeta, desc)
assert tag == 2
struct.pack_into('>Q', vbmeta, desc + 16, img_size)
salt = hashlib.sha256(kernel).digest()
digest = hashlib.sha256(salt + bytes(v9[:img_size])).digest()
name_off = desc + 132
pn, ssalt, sdig, flags = struct.unpack_from('>IIII', vbmeta, desc + 56)
assert vbmeta[name_off:name_off+pn] == b'boot' and ssalt == 32 and sdig == 32
vbmeta[name_off+pn:name_off+pn+32] = salt
vbmeta[name_off+pn+32:name_off+pn+64] = digest

out = bytearray(v9[:img_size])
out += vbmeta
out += b'\x00' * (TOTAL - 64 - len(out))
footer = struct.pack('>4sIIQQQ', b'AVBf', o_major, o_minor, img_size, vb_off, len(vbmeta)) + b'\x00' * 28
assert len(footer) == 64
out += footer
assert len(out) == TOTAL
open(OUT, 'wb').write(out)
print('wrote', OUT, len(out))
print('image_size', img_size, 'vbmeta_off', vb_off, 'vbmeta_size', len(vbmeta))
print('sha256', hashlib.sha256(out).hexdigest())
