#!/usr/bin/env python3
"""Isolation A: stock ROM kernel+ramdisk+DTBs repacked with v10 script logic.
If output is byte-identical to original, packaging script is proven to
reproduce stock structure; v10 failure then isolates to kernel content."""
import struct, hashlib
PAGE=2048; TOTAL=67108864
ORIG='/home/hatch/workspace/a01-kernel/boot.img'
OUT='/home/hatch/workspace/a01-kernel-v10-isolation/boot-stock-repacked-isolation.img'
orig=open(ORIG,'rb').read(); img=bytearray(orig)
ks,ka,rs,ra,ss,sa,tags,page,ver,osv=struct.unpack_from('<10I',img,8)
assert page==PAGE and ver==2
def pages(n): return (n+PAGE-1)//PAGE*PAGE
k_off=PAGE; r_off=k_off+pages(ks); dtb_off=r_off+pages(rs)
dtb_size=struct.unpack_from('<I',img,1648)[0]
kernel=bytes(img[k_off:k_off+ks]); ramdisk=bytes(img[r_off:r_off+rs]); dtb=bytes(img[dtb_off:dtb_off+dtb_size])
sha=hashlib.sha1()
for blob in (kernel,ramdisk,b'',dtb):
    sha.update(blob); sha.update(struct.pack('<I',len(blob)))
print('orig id',bytes(img[576:596]).hex()); print('recomputed id',sha.digest().hex())
img[576:608]=sha.digest()+b'\x00'*12
footer=orig[-64:]; assert footer[:4]==b'AVBf'
o_major,o_minor,o_imgsz,o_vb_off,o_vb_size=struct.unpack_from('>IIQQQ',footer,4)
vbmeta=bytearray(orig[o_vb_off:o_vb_off+o_vb_size])
img_size=dtb_off+pages(dtb_size); vb_off=img_size
desc=256; struct.pack_into('>Q',vbmeta,desc+16,img_size)
salt=hashlib.sha256(kernel).digest(); digest=hashlib.sha256(salt+bytes(img[:img_size])).digest()
pn,ssalt,sdig,flags=struct.unpack_from('>IIII',vbmeta,desc+56); name_off=desc+132
vbmeta[name_off+pn:name_off+pn+32]=salt; vbmeta[name_off+pn+32:name_off+pn+64]=digest
out=bytearray(img[:img_size]); out+=vbmeta; out+=b'\x00'*(TOTAL-64-len(out))
out+=struct.pack('>4sIIQQQ',b'AVBf',o_major,o_minor,img_size,vb_off,len(vbmeta))+b'\x00'*28
assert len(out)==TOTAL
open(OUT,'wb').write(out)
print('identical_to_original',bytes(out)==orig)
print('sha256',hashlib.sha256(out).hexdigest()); print('orig_sha256',hashlib.sha256(orig).hexdigest())
