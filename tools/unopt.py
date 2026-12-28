# unopt.py: long straight tables (run once) without optimisation: the compiler needs 10 minutes for them otherwise
import re,glob
for f in glob.glob('bf/src/recomp/gen/recomp_0*.c'):
    t=open(f,encoding='utf-8').read(); n=0; out=[]; at=0
    if '#pragma optimize' in t: continue
    for m in re.finditer(r'^void (sub_[0-9A-F]+)\(void\)\n\{.*?^\}\n',t,re.M|re.S):
        b=m.group(0)
        if b.count('\n')>1400 and b.count('goto ')<4: out+=[t[at:m.start()],'#pragma optimize("",off)\n',b,'#pragma optimize("",on)\n']; at=m.end(); n+=1
    if n: open(f,'w',encoding='utf-8',newline='\n').write(''.join(out)+t[at:]); print(f[-14:],n)
