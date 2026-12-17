from PIL import Image
order=open('order.txt').read().split()
N=len(order); S=44
creator={'home':'Khom','date':'date','address':'addr','todo':'todo','memo':'memo','today':'Ktdy','clock':'Kclk','calc':'Kclc','expense':'Kexp',
'reader':'Kbks','shelf':'Kshf','highlights':'Khlt','wiki':'Kwik','knowledge':'Kknw','news':'Knws','mail':'Kmal','phone':'Kphn',
'mastodon':'Kmst','claude':'KClu','deck':'NCdk','ncsync':'NCsy','synergy':'SnrG','ride':'Krid','departures':'Kdep','travel':'Ktrv',
'monitor':'Kbtm','body':'Kbdy','emergency':'Kemg','music':'Kmpd','system':'Ksys','accounts':'Kacc','homectl':'Khct','lock':'Klck',
'graffiti':'Kgrf','unicode':'lang','intro':'Kint','t2048':'T48k','freecell':'KfcL','mahjong':'KmjH','nonogram':'KngR',
'lightsout':'LtOt','fourrow':'F4Rw','mainhattan':'FfmW'}
extra={'memo':['Knpd']}
def level(l):   # luminance 0 black .. 255 white -> 0 bg, 1 light, 2 dark, 3 black
    return 0 if l>232 else 1 if l>150 else 2 if l>70 else 3
sets=[]
prev=Image.new('L',(8*S*3,6*S*3),255)
for si,v in enumerate('abc'):
    im=Image.open('sheet_%s.png'%v).convert('L')
    out=[]
    for i in range(N):
        cx,cy=(i%8)*176,(i//8)*176
        c=im.crop((cx,cy,cx+176,cy+176)).resize((S,S),Image.BOX)
        px=list(c.getdata()); lv=[level(p) for p in px]
        out.append(lv)
    sets.append(out)
# preview sheet: 3 rows of sets, 1:1 and 3x
for si in range(3):
    pv=Image.new('L',(8*S*2,6*S*2),255)
    for i in range(N):
        t=Image.new('L',(S,S)); t.putdata([[255,200,110,0][x] for x in sets[si][i]])
        pv.paste(t.resize((S*2,S*2),Image.NEAREST),((i%8)*S*2,(i//8)*S*2))
    pv.save('q_%s.png'%'abc'[si])
def pack(lv):
    b=bytearray()
    for k in range(0,len(lv),4):
        a=lv[k:k+4]; b.append(a[0]<<6|a[1]<<4|a[2]<<2|a[3])
    return b
h=['// iconsets.h: the icon styles of Home (made by tools/iconset/pack.py from the design page, do not edit).',
 '// 44 x 44 pixels, 2 bits each: 0 background, 1 light gray, 2 dark gray, 3 black. Styles: Line, Tile, Two-tone.',
 '#ifndef ICONSETS_H','#define ICONSETS_H','#define ISET_N %d'%N,'#define ISET_SIZE %d'%S,
 'static const struct { const char *name; unsigned long creator[2]; } isetInfo[ISET_N] = {']
def cc(s): return "'%s'"%s if s else '0'
for k in order:
    ex=extra.get(k,[])
    h.append('  { "%s", { %s, %s } },'%(k,("'%s'"%creator[k]),("'%s'"%ex[0]) if ex else '0'))
h.append('};')
h.append('static const unsigned char isetData[3][ISET_N][%d] = {'%(S*S//4))
for si in range(3):
    h.append(' {')
    for i in range(N):
        h.append('  {'+','.join(str(x) for x in pack(sets[si][i]))+'},')
    h.append(' },')
h.append('};'); h.append('#endif')
open('iconsets.h','w').write('\n'.join(h)+'\n')
print(len(open('iconsets.h').read()))
