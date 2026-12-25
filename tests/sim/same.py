# Names of functions defined in both programs (and the shared headers): pair.cpp gives the sign's their own names.
import re,sys
def names(*files):
    n=set()
    for f in files:
        for m in re.finditer(r'^(?:static |inline )*(?:const )?[A-Za-z_][\w:]*(?:<[^>]*>)?[ *&]+(\w+)\(',open(f,encoding='utf-8',errors='replace').read(),re.M): n.add(m.group(1))
    return n
def untangle(f):   # some arduino-cli versions put their declarations just inside the first function: move them in front of it
    L=open(f,encoding='utf-8',errors='replace').read().split('\n')
    for i in range(1,len(L)-1):
        if L[i].startswith('#line') and re.match(r'^[\w ].*\);$',L[i+1]):
            j=i
            while j+1<len(L) and L[j].startswith('#line') and re.match(r'^[\w ].*\);$',L[j+1]): j+=2
            if L[i-1].rstrip().endswith('{') and not L[i-1].startswith(('extern','namespace')): L[i-1:j]=L[i:j]+[L[i-1]]; open(f,'w').write('\n'.join(L))
            return
meter,sign,out=sys.argv[1].split(','),sys.argv[2].split(','),sys.argv[3]
untangle(sign[0]);
both=(names(*meter)&names(*sign))-{'if','while','for','return','sizeof','main'}
open(out,'w').write(''.join('#define %s sgn_%s\n'%(x,x) for x in sorted(both) if x not in ('setup','loop')))
print(len(both),'shared names')
