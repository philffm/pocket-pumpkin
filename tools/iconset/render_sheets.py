import re,sys
src=open('index.html').read()
g=re.search(r'const G=\{(.*?)\n\};',src,re.S).group(1)
G=dict(re.findall(r"^(\w+):'(.*)',?$",g,re.M))
order=[k for k in re.findall(r"\['(\w+)','[^']+'\]",src[src.index('const GROUPS'):src.index('const NAME')])]
assert all(k in G for k in order),[k for k in order if k not in G]
open('order.txt','w').write(' '.join(order))
css='''body{margin:0;background:#fff}.grid{display:grid;grid-template-columns:repeat(8,176px)}
.ic{width:176px;height:176px;display:block;box-sizing:border-box}
svg{fill:none;stroke-linecap:round;stroke-linejoin:round;width:100%;height:100%;display:block}
.th{--bg:#fff;--ink:#000;--g:#b0b0b0}'''
var={'a':'.set-a svg{stroke:#000;stroke-width:2.4}.set-a .a{display:none}.set-a .d{fill:#000;stroke:none}',
'b':'.set-b .ic{background:#000;border-radius:23%;padding:8%}.set-b svg{stroke:#fff;stroke-width:2.8}.set-b .a{display:none}.set-b .d{fill:#fff;stroke:none}',
'c':'.set-c svg{stroke:#000;stroke-width:3.2}.set-c .a{fill:#b0b0b0;stroke:none}.set-c .d{fill:#000;stroke:none}'}
for v in 'abc':
    cells=''.join('<span class="ic"><svg viewBox="0 0 48 48">%s</svg></span>'%G[k] for k in order)
    open('sheet_%s.html'%v,'w').write('<!doctype html><meta charset=utf-8><style>%s%s</style><body class="set-%s"><div class="grid">%s</div>'%(css,var[v],v,cells))
print(len(order))
