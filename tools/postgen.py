"""postgen.py: small changes to the converted code after lift.sh.
sub_00372180 asks the graphics chip to flush its write buffer and spins until the bit clears; there is no such buffer here."""
import glob,re
for f in glob.glob('bf/src/recomp/gen/recomp_0*.c'):
    t=open(f,encoding='utf-8',newline='').read()
    n=t.replace('void sub_00265AD0(void)','void sub_00265AD0_original(void)')   # replaced in recomp_manual.c
    for x in ('0006AD00','0006AD90'): n=n.replace(f'void sub_{x}(void)',f'void sub_{x}_original(void)')   # widescreen.c
    if n!=t: t=n; open(f,'w',encoding='utf-8',newline='').write(t); print('renamed',f)
    i=t.find('void sub_00372180(void)\n{') if '\r\n' not in t[:2000] else t.find('void sub_00372180(void)\r\n{')
    if i<0: continue
    j=t.index('\n}',i); body=t[i:j]
    n=re.sub(r'\bMEM32\(eax \+ 0x100410\) = ecx;','(void)ecx; /* postgen: no write buffer to flush */',body)
    n=re.sub(r'if \(TEST_NZ\(_fa, _fb\)\) goto loc_003721A0;[^\n]*','',n)
    if n!=body: open(f,'w',encoding='utf-8',newline='').write(t[:i]+n+t[j:]); print('patched',f)
