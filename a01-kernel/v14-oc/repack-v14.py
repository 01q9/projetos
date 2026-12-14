#!/usr/bin/env python3
import struct, hashlib
PAGE=2048; TOTAL=67108864
ORIG='/home/hatch/workspace/a01-kernel-v13-clean-ksu-modern/boot-a01q-v13-clean-ksu-modern.img'
KERN='/home/hatch/workspace/a01-kernel-v14-oc/kernel-src/arch/arm64/boot/Image.gz'
OUT='/home/hatch/workspace/a01-kernel-v14-oc/boot-a01q-v14-oc.img'
orig=open(ORIG,'rb').read(); kernel=open(KERN,'rb').read()
ks,ka,rs,ra,ss,sa,tags,page,ver,osv=struct.unpack_from('<10I',orig,8)
assert page==PAGE and ver==2
def pages(n): return (n+PAGE-1)//PAGE*PAGE
r_off=PAGE+pages(ks); ramdisk=orig[r_off:r_off+rs]
dtb_off=r_off+pages(rs); dtb_size=struct.unpack_from('<I',orig,1648)[0]
dtb=orig[dtb_off:dtb_off+dtb_size]; assert dtb[:4]==bytes.fromhex('d00dfeed')
header=bytearray(orig[:PAGE]); struct.pack_into('<I',header,8,len(kernel))
sha=hashlib.sha1()
for blob in (kernel,ramdisk,b'',dtb):
    sha.update(blob); sha.update(struct.pack('<I',len(blob)))
header[576:608]=sha.digest()+b'\x00'*12
body=bytes(header)+kernel+b'\x00'*(pages(len(kernel))-len(kernel))+ramdisk+b'\x00'*(pages(rs)-rs)+dtb+b'\x00'*(pages(dtb_size)-dtb_size)
img_size=len(body)
orig_footer=orig[-64:]; assert orig_footer[:4]==b'AVBf'
o_major,o_minor,o_imgsz,o_vb_off,o_vb_size=struct.unpack_from('>IIQQQ',orig_footer,4)
vbmeta=bytearray(orig[o_vb_off:o_vb_off+o_vb_size]); assert vbmeta[:4]==b'AVB0'
desc=256; struct.pack_into('>Q',vbmeta,desc+16,img_size)
salt=hashlib.sha256(kernel).digest(); digest=hashlib.sha256(salt+body).digest()
pn,ssalt,sdig,flags=struct.unpack_from('>IIII',vbmeta,desc+56); name_off=desc+132
assert vbmeta[name_off:name_off+pn]==b'boot'
vbmeta[name_off+pn:name_off+pn+32]=salt; vbmeta[name_off+pn+32:name_off+pn+64]=digest
out=bytearray(body)+vbmeta; out+=b'\x00'*(TOTAL-64-len(out))
out+=struct.pack('>4sIIQQQ',b'AVBf',o_major,o_minor,img_size,img_size,len(vbmeta))+b'\x00'*28
assert len(out)==TOTAL
open(OUT,'wb').write(out)
print('kernel',len(kernel),'img_size',img_size,'sha256',hashlib.sha256(out).hexdigest())
