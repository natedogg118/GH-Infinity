# pic0dds.py <3840x2160 png> <pic0.dds>: the home screen's background as the PS5 takes it: BC7, one level, a DX10 header.
import struct,sys,etcpak,numpy as np
from PIL import Image
im=Image.open(sys.argv[1]).convert('RGBA'); w,h=im.size; assert (w,h)==(3840,2160)
raw=im.tobytes(); d=None
for order in('RGBA','BGRA'):
    src=np.frombuffer(raw,np.uint8).reshape(h,w,4); s=src if order=='RGBA' else src[...,[2,1,0,3]]
    c=etcpak.compress_bc7(s.tobytes(),w,h,etcpak.BC7CompressBlockParams())
    head=b'DDS '+struct.pack('<7I',124,0xA1007,h,w,w*h,0,1)+bytes(44)+struct.pack('<2I4s5I',32,4,b'DX10',0,0,0,0,0)+struct.pack('<5I',0x1000,0,0,0,0)+struct.pack('<5I',98,3,0,1,0)
    open(sys.argv[2],'wb').write(head+c)
    o=np.asarray(Image.open(sys.argv[2]).convert('RGBA'))
    e=np.sqrt(((o[...,:3].astype(float)-src[...,:3])**2).mean()); print(order,len(head+c),'bytes, error',round(e,2),'of 255, alpha',o[...,3].min())
    if e<8: break
else: sys.exit('no match')
