"""Minimal binary FBX reader: returns the version and the raw node tree."""
import struct,zlib,numpy as np
def parse(path):
    b=open(path,'rb').read(); assert b[:18]==b'Kaydara FBX Binary'; ver=struct.unpack_from('<I',b,23)[0]; big=ver>=7500
    def prop(o):
        t=chr(b[o]);o+=1
        if t in 'YCIFDL':
            f={'Y':'<h','C':'<?','I':'<i','F':'<f','D':'<d','L':'<q'}[t];return struct.unpack_from(f,b,o)[0],o+struct.calcsize(f)
        if t in 'SR':
            n=struct.unpack_from('<I',b,o)[0];return b[o+4:o+4+n],o+4+n
        n,enc,cl=struct.unpack_from('<III',b,o);o+=12;d=b[o:o+cl]
        if enc:d=zlib.decompress(d)
        return np.frombuffer(d,{'f':'<f4','d':'<f8','l':'<i8','i':'<i4','b':'u1'}[t],n),o+cl
    def node(o):
        end,np_,_=struct.unpack_from('<QQQ' if big else '<III',b,o);o+=24 if big else 12
        nl=b[o];name=b[o+1:o+1+nl].decode();o+=1+nl
        if end==0:return None,o
        ps=[]
        for _ in range(np_):p,o=prop(o);ps.append(p)
        ch=[]
        while o<end:
            c,o=node(o)
            if c is None:break
            ch.append(c)
        return (name,ps,ch),end
    o=27;out=[]
    while o<len(b):
        n,o=node(o)
        if n is None:break
        out.append(n)
    return ver,out
def kid(n,name):return [c for c in n[2] if c[0]==name]
