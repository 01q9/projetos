#!/usr/bin/env python3
"""Repack A01 kernel v8 boot.img exactly like v1/v2/v3 did:
copy the original header page, change ONLY the kernel_size field,
then kernel (new Image.gz), original ramdisk, original DTBs,
zero-padded to 67,108,864 bytes total. Page size 2048."""
import struct, hashlib

PAGE = 2048
TOTAL = 67108864
ORIG = '/home/hatch/workspace/a01-kernel/boot.img'
V2 = '/home/hatch/workspace/a01-kernel-v2/boot-a01q-userns.img'
NEW_KERNEL = '/home/hatch/workspace/a01-kernel-v2/kernel-src/arch/arm64/boot/Image.gz'
OUT = '/home/hatch/workspace/a01-kernel-v9/boot-a01q-userns-v9-oc.img'

orig = open(ORIG, 'rb').read()
v2 = open(V2, 'rb').read()
newk = open(NEW_KERNEL, 'rb').read()

# Parse original header to get section sizes/offsets
fmt = '<8s10I16s512s32s1024sQQI'
f = struct.unpack(fmt, orig[:struct.calcsize(fmt)])
(magic, ks, ka, rs, ra, ss, sa, ta, ps, hv, osv, name, cmdline, hid, extra, dtbo_sz, dtbo_off, hsz) = f
assert magic == b'ANDROID!' and ps == PAGE and hv == 2, (magic, ps, hv)

def pages(n):
    return (n + PAGE - 1) // PAGE * PAGE

# Sections from the ORIGINAL image (ramdisk + DTBs), verified by hash below
k_off = PAGE
r_off = k_off + pages(ks)
ramdisk = orig[r_off:r_off + rs]
dtb_off = r_off + pages(rs)
dtbs = orig[dtb_off:dtb_off + 608913]  # dtb1 302190 + dtb2 306723
assert len(dtbs) == 608913 and dtbs[:4] == bytes.fromhex('d00dfeed')
assert dtbs[302190:302194] == bytes.fromhex('d00dfeed')
assert hashlib.sha256(ramdisk).hexdigest() == '8f3eba44bd974bf06b4d4b7ac4b38188c28fabebeb747f0fb5faeadf6e0ff25e', 'ramdisk mismatch'
assert dtbs[:302190] == open('/home/hatch/workspace/a01-kernel/dtb1', 'rb').read()
assert dtbs[302190:] == open('/home/hatch/workspace/a01-kernel/dtb2', 'rb').read()

# Header: original header page, only kernel_size changed
header = bytearray(orig[:PAGE])
struct.pack_into('<I', header, 8, len(newk))

img = bytearray()
img += header
img += newk
img += b'\x00' * (pages(len(newk)) - len(newk))
img += ramdisk
img += b'\x00' * (pages(len(ramdisk)) - len(ramdisk))
img += dtbs
assert len(img) <= TOTAL, len(img)
img += b'\x00' * (TOTAL - len(img))
assert len(img) == TOTAL

open(OUT, 'wb').write(img)
print('wrote', OUT, len(img), 'bytes')
print('kernel_size', len(newk), 'sha256', hashlib.sha256(newk).hexdigest())
print('image sha256', hashlib.sha256(img).hexdigest())
