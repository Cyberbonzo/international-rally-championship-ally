"""4.81 only. Hook the physics commit and read-only view builder."""
import re,sys
from pathlib import Path
root=Path(sys.argv[1]) if len(sys.argv)>1 else Path(__file__).parent/'gen'
a=root/'code_015.c'
b=root/'code_025.c'
x,y=a.read_text(),b.read_text()
if 'irc_motion_tick();' in x and 'irc_motion_scene();' in y:
 print('Motion hooks already installed')
 sys.exit()
assert x.count('/* 0041AE7D:')==1 and y.count('/* 0043D08A:')==1
x=x.replace('/* 0041AE7D:', 'extern void irc_motion_tick(void); irc_motion_tick();\n/* 0041AE7D:')
y=y.replace('/* 0043D08A:', 'extern void irc_motion_scene(void); irc_motion_scene();\n/* 0043D08A:')
start=y.index('/* 0043D22C:')
end=y.index('/* 0043D8CD:',start)
fields={0x110,0x114,0x118,0x11c,0x120,0x164,0x168,0x16c,0x174,0x178,0x17c,0x180,0x1bc,0x1d0,0x1d4}
found=set()
def sub(m):
 v=int(m[1],16)
 if v not in fields:return m[0]
 found.add(v)
 return f'irc_motion_read(edi,0x{v:x}u)'
view=re.sub(r'RD32\(\(uint32_t\)\(edi \+ 0x([0-9A-F]+)u\)\)',sub,y[start:end])
assert found==fields,fields-found
y=y[:start]+view+y[end:]
y=y.replace('#include "lifted.h"','#include "lifted.h"\nextern uint32_t irc_motion_read(uint32_t,unsigned);',1)
print('Camera and vehicle reads',view.count('irc_motion_read('))
a.write_text(x)
b.write_text(y)
