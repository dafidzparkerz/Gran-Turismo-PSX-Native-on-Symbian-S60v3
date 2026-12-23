# mips.py: the game's assembly files as C. code(text): MIPS leaf routines; data(text): ASMPSX tables as assembler text for clang
import re
def code(t):
    t=re.sub(r'/\*.*?\*/','',t,flags=re.S);equ={};syms=set();L=[]
    for l in t.split('\n'):
        l=re.sub(r'#.*','',l).strip()
        if not l:continue
        m=re.match(r'\.equ\s+(\w+),\s*(\w+)',l)
        if m:equ[m.group(1)]=m.group(2);continue
        if l.startswith('.globl'):name=l.split()[1];continue
        m=re.match(r'([.\w]+):$',l)
        if m:L.append(('L',m.group(1)));continue
        if l[0]=='.':continue
        p=l.split(None,1);L.append((p[0],[x.strip() for x in p[1].split(',')] if len(p)>1 else []))
    def R(x):return '0' if x=='$0' else 'r'+x[1:]
    def lab(x):return x.replace('.','_')
    def I(x):
        m=re.match(r'%(hi|lo)\((\w+)\)$',x)
        if m:syms.add(m.group(2));return '(unsigned)%s'%m.group(2) if m.group(1)=='hi' else '0'
        return x
    def A(x):
        m=re.match(r'(.*)\((\$\d+)\)$',x);return R(m.group(2))+' + '+I(m.group(1))
    def one(o,a):                                   # a plain instruction
        S={'addu':'+','add':'+','subu':'-','sub':'-','and':'&','or':'|','xor':'^'};SI={'addiu':'+','addi':'+','andi':'&','ori':'|','xori':'^'}
        if o=='nop':return ''
        if a and a[0]=='$0' and o not in('sb','sh','sw','ctc2','mtc2','div','mult','multu'):return ''
        if o in S:return '%s = %s %s %s;'%(R(a[0]),R(a[1]),S[o],R(a[2]))
        if o in SI:return '%s = %s %s %s;'%(R(a[0]),R(a[1]),SI[o],I(a[2]))
        if o=='nor':return '%s = ~(%s | %s);'%(R(a[0]),R(a[1]),R(a[2]))
        if o=='lui':return '%s = %s;'%(R(a[0]),I(a[1]) if '%' in a[1] else '(unsigned)%s << 16'%a[1])
        if o in('sll','srl','sra','sllv','srlv','srav'):return '%s = (%s)%s %s (%s & 31);'%(R(a[0]),'int' if o[:3]=='sra' else 'unsigned',R(a[1]),'<<' if o[:3]=='sll' else '>>',R(a[2]) if o[-1]=='v' else a[2])
        if o in('slt','slti'):return '%s = (int)%s < (int)%s;'%(R(a[0]),R(a[1]),R(a[2]) if o=='slt' else a[2])
        if o in('sltu','sltiu'):return '%s = %s < (unsigned)%s;'%(R(a[0]),R(a[1]),R(a[2]) if o=='sltu' else a[2])
        T={'lb':'signed char','lbu':'unsigned char','lh':'short','lhu':'unsigned short','lw':'unsigned','sb':'char','sh':'short','sw':'unsigned'}
        if o in T:return ('%s = *(%s *)(%s);'%(R(a[0]),T[o],A(a[1]))) if o[0]=='l' else '*(%s *)(%s) = %s;'%(T[o],A(a[1]),R(a[0]))
        if o in('lwl','lwr'):return '%s = mips_%s(%s, (char *)(%s));'%(R(a[0]),o,R(a[0]),A(a[1]))
        if o in('swl','swr'):return 'mips_%s(%s, (char *)(%s));'%(o,R(a[0]),A(a[1]))
        if o in('mult','multu'):return 'mips_%s(%s, %s);'%(o,R(a[0]),R(a[1]))
        if o=='div':return 'mips_div(%s, %s);'%(R(a[-2]),R(a[-1]))
        if o in('mflo','mfhi'):return '%s = mips_%s;'%(R(a[0]),o[2:])
        if o=='c2':return 'GTE_CMD(0x%07x);'%int(equ.get(a[0],a[0]),16)
        if o=='mtc2':return 'GTE_D%s(%s);'%(a[1][1:],R(a[0]))
        if o=='ctc2':return 'GTE_C(%s, %s);'%(a[1][1:],R(a[0]))
        if o=='mfc2':return '%s = GTE_RD%s();'%(R(a[0]),a[1][1:])
        if o=='cfc2':return '%s = GTE_RC(%s);'%(R(a[0]),a[1][1:])
        if o=='lwc2':return 'GTE_D%s(*(unsigned *)(%s));'%(a[0][1:],A(a[1]))
        if o=='swc2':return '*(unsigned *)(%s) = GTE_RD%s();'%(A(a[1]),a[0][1:])
        raise SystemExit('mips.py: '+o)
    def cond(o,a):
        if o in('j','b'):return '1',a[0]
        if o in('beq','bne'):return '%s %s %s'%(R(a[0]),'==' if o=='beq' else '!=',R(a[1])),a[2]
        return '(int)%s %s 0'%(R(a[0]),{'bltz':'<','bgez':'>=','blez':'<=','bgtz':'>'}[o]),a[1]
    out=[];i=0
    while i<len(L):
        o,a=L[i]
        if o=='L':
            if a!=name:out.append(lab(a)+':;')
        elif o=='jr':out.append(one(*L[i+1])+' return r2;');i+=1
        elif o in('j','b','beq','bne','bltz','bgez','blez','bgtz'):
            c,to=cond(o,a);d=L[i+1]
            # the next instruction runs before the jump, but the condition is from before it
            if d[0]=='L':raise SystemExit('label in a delay slot')
            out.append('{ int c_ = %s; %s if (c_) goto %s; }'%(c,one(*d),lab(to)));i+=1
        else:
            s=one(o,a)
            if s:out.append(s)
        i+=1
    b='\n\t'.join(out);regs=sorted(set(int(x) for x in re.findall(r'\br(\d+)\b',b)));arg=[4,5,6,7]
    return ''.join('extern char %s[];\n'%s for s in sorted(syms))+('int %s(unsigned r4, unsigned r5, unsigned r6, unsigned r7) {\n\t%s\n\t%s\n\treturn r2; }\n'%(name,' '.join('unsigned r%d%s;'%(r,' = (unsigned)(stk_ + 16)' if r==29 else ' = 0') for r in regs+([2] if 2 not in regs else []) if r not in arg),b)).replace('{\n\t','{\n\tchar stk_[64] __attribute__((aligned(8)));\n\t',1)
def data(t):
    D={'VERSION_US'};out=[];st=[]
    for l in t.split('\n'):
        l=re.sub(r';.*','',l).strip()
        if not l:continue
        m=re.match(r'(if|elseif)\s+def\((\w+)\)',l)
        if m:
            v=m.group(2) in D
            if m.group(1)=='if':st.append([v,v])
            else:st[-1][0]=v and not st[-1][1];st[-1][1]|=v
            continue
        if l=='else':st[-1][0]=not st[-1][1];continue
        if l=='endif':
            st.pop();continue
        if l.startswith('xref'):continue
        if not all(x[0] for x in st) or re.match(r'(opt|section)\b',l):continue
        m=re.match(r'(\w+):(.*)$',l)
        if m:out.append('.balign 1\n%s:'%m.group(1));l=m.group(2).strip()
        if not l:continue
        p=l.split(None,1);h=lambda x:re.sub(r'\$([0-9a-fA-F]+)',r'0x\1',x)
        if p[0]=='xdef':out.append('.globl '+p[1])
        elif p[0]=='include':out.append('.incbin "build/gen/%s"'%p[1].strip('"').replace('.inc','.bin'))
        elif p[0] in('dw','dh','db'):out.append('.%s %s'%({'dw':'long','dh':'short','db':'byte'}[p[0]],h(p[1])))
        elif p[0] in('cnop','even'):out.append('.balign 4' if p[0]=='cnop' else '.balign 2')
        elif p[0] in('ds','dsb','dcb'):raise SystemExit('data '+l)
        else:raise SystemExit('data '+l)
    return '__asm__(".data\\n.balign 16\\n"\n'+'\n'.join('"%s\\n"'%x.replace('"','\\"').replace('\n','\\n') for x in out)+'\n".text\\n");\n'
