"""gl/table.py: makes gl/eagl_table.h, the places of all OpenGL functions in a context's table (gl/slots.json)."""
import json,os
os.chdir(os.path.dirname(os.path.abspath(__file__))); s=json.load(open('slots.json'))
open('eagl_table.h','w').write('static const struct { unsigned short at; const char *name; } gl_places[] = {\n'+''.join('{ %d, "%s" },\n'%(v,k) for k,v in sorted(s.items(),key=lambda x:x[1]))+'};\n')
u={}
for k,v in s.items(): u.setdefault(v,[]).append(k)
print(len(s),'functions,',len(u),'places, shared:',[x for x in u.values() if len(x)>1][:12])
