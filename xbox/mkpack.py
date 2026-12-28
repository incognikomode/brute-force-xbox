"""mkpack.py <disc folder> <out.pak> [only files that start with this]: the files the game needs, in one file (game data: own console only)"""
import os,struct,sys
src,out=sys.argv[1:3]; ONLY=sys.argv[3] if len(sys.argv)>3 else ''; SKIP=() if ONLY else ('data/ml-sounds/','data/movies-pal/','fx/','Mech/','cdxmedia/','videos/','UDATA/','TDATA/','Images/','demos.xbe','downloader.xbe','update.xbe','dashupdate.xbe','default_analysis.json','default_xdk_symbols.json')
L=[]
for r,_,fs in os.walk(src):
    for f in fs:
        p=os.path.join(r,f); n=os.path.relpath(p,src).replace('\\','/')
        if n.startswith(ONLY) and not (SKIP and n.startswith(SKIP)): L.append((n,p,os.path.getsize(p)))
L.sort(key=lambda x:(x[0].startswith('data/movies/'),x[0].lower())); idx=sum(20+len(n.encode()) for n,_,_ in L); at=(16+idx+65535)//65536*65536; t=b''
for n,p,s in L: e=n.encode(); t+=struct.pack('<QQI',s,at,len(e))+e; at=(at+s+4095)//4096*4096
with open(out,'wb') as o:
    o.write(b'BFPK1\0\0\0'+struct.pack('<II',len(L),len(t))+t); q=0
    for n,p,s in L:
        a,=struct.unpack_from('<Q',t,q+8); q+=20+len(n.encode()); o.seek(a)
        with open(p,'rb') as f:
            while c:=f.read(1<<22): o.write(c)
print(len(L),'files',os.path.getsize(out)/1e6,'MB')
