# makes the file the driver reads from the tables of Samsung's library (never publish either)
import re,struct
t=open('logs/tables.h').read(); o=b''
for n in 'hi255_init','hi255_vga','hi255_full','hi255_steady':
    p=[(int(a,16),int(b,16)) for a,b in re.findall(r'\{(0x\w+),(0x\w+)\}',re.search(n+r'\[\]\[2\]=\{(.*?)\};',t)[1])]
    assert all(a<256 and b<256 for a,b in p); o+=struct.pack('<H',len(p))+bytes(x for q in p for x in q); print(n,len(p))
open('logs/hi255.bin','wb').write(o); print(len(o))
