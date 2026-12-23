"""Assemble stage1.S, print the disassembly, build the recovery test image."""
import sys, re, struct, hashlib
from pathlib import Path
from keystone import Ks, KS_ARCH_ARM, KS_MODE_ARM
from capstone import Cs, CS_ARCH_ARM, CS_MODE_ARM
H = Path(__file__).parent
src = re.sub(r'@.*', '', (H/(sys.argv[1]+'.S')).read_text())
src = '\n'.join(l for l in src.splitlines() if not re.match(r'\s*\.(arm|text|globl)', l))
code = bytes(Ks(KS_ARCH_ARM, KS_MODE_ARM).asm(src, 0xC4508000)[0])
dis = list(Cs(CS_ARCH_ARM, CS_MODE_ARM).disasm(code, 0xC4508000))
for i in dis: print('%x: %s  %-7s %s' % (i.address, i.bytes[::-1].hex(), i.mnemonic, i.op_str))
n = len([l for l in src.splitlines() if re.sub(r'^\s*\w+:', '', l).strip()])
print('source instructions', n, 'assembled', len(dis)); assert n == len(dis) == len(code)//4

orig = (H.parent/'backup/recovery.img').read_bytes(); d = bytearray(orig)
ks, _, rs, _, ss, _, _, ps = struct.unpack('<8I', d[8:40])
up = lambda x: (x + ps - 1)//ps*ps
def ident(b):
    h = hashlib.sha1(); o = ps
    for x in (ks, rs, ss): h.update(b[o:o+x]); h.update(struct.pack('<I', x)); o += up(x)
    return h.digest()
match = ident(orig) == orig[576:596]; print('original header SHA1 valid:', match)
print('recovery entry', [hex(x) for x in struct.unpack('<8I', orig[ps:ps+32])])
d[ps:ps+len(code)] = code
if match: d[576:596] = ident(d)
(H/('recovery_'+sys.argv[1]+'.img')).write_bytes(d)
print('size', len(d), 'md5', hashlib.md5(d).hexdigest())
diff = [i for i in range(len(d)) if d[i] != orig[i]]
print('changed bytes', len(diff), 'range', hex(diff[0]), hex(diff[-1]))
assert len(d) == len(orig) and all(576 <= i < 596 or ps <= i < ps+len(code) for i in diff)
