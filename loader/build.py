import re, os, sys, struct, subprocess, hashlib
from pathlib import Path
from capstone import Cs, CS_ARCH_ARM, CS_MODE_ARM
H = Path(__file__).resolve().parent; T = H.parent
SIM = '--sim' in sys.argv
if not (H/'font.h').exists():
  s = (T/'src/android_kernel_samsung_logan2g-master/drivers/video/console/font_8x16.c').read_text(errors='replace')
  b = re.findall(r'^\s*(0x[0-9a-fA-F]{2}),', s, re.M); assert len(b) == 4096, len(b)
  (H/'font.h').write_text('static const u8 font[4096]={' + ','.join(b) + '};\n')
k = (T/'kernel/mach_kernel.sys').read_bytes(); st = (T/'kernel/mach_kernel').read_bytes()
def parse(d):
    segs = []; o = 28; sy = {}; pc = None
    assert struct.unpack_from('<I', d)[0] == 0xFEEDFACE
    for _ in range(struct.unpack_from('<I', d, 16)[0]):
        c, l = struct.unpack_from('<2I', d, o)
        if c == 1: segs.append((d[o+8:o+24].rstrip(b'\0').decode(),) + struct.unpack_from('<4I', d, o+24))
        if c == 5: pc = struct.unpack_from('<I', d, o+76)[0]
        if c == 2:
            so, n, to, _ = struct.unpack_from('<4I', d, o+8)
            for i in range(n):
                x, t, _, _, v = struct.unpack_from('<IBBhI', d, so+12*i)
                if not t & 0xE0: e = d.index(b'\0', to+x); sy[d[to+x:e].decode('latin1')] = v
        o += l
    return segs, sy, pc
full, sym, pc = parse(k); segs, _, pc2 = parse(st)
assert pc == pc2 == sym['__start'] and [x[1] for x in full] == [x[1] for x in segs]
use = [x for x in segs if x[2]]; blob = bytearray(); rows = []
for n, va, vs, fo, fs in use:
    assert fs <= vs; rows.append('{0x%xu,0x%xu,0x%xu,0x%xu}' % (va, vs, len(blob), fs)); blob += st[fo:fo+fs] + bytes(-fs % 16)
end = max((va+vs+4095) & ~4095 for _, va, vs, _, _ in use)
(H/'kernel.bin').write_bytes(blob)
(H/'kernel.h').write_text('static const struct {u32 va, vsize, off, fsize;} seg[] = {%s};\n#define NSEG %du\n#define KERNEL_END 0x%xu\n#define ENTRY 0x%xu\n#define VECTORS 0x%xu\n#define SECTION_OFFSET 0x%xu\n' % (','.join(rows), len(rows), end, pc, sym['_ExceptionVectorsBase'], sym['_sectionOffset']))
# RAM disk: total pages, stored pages, page numbers, then the stored (non-zero) 4 KB pages
v = (T/'kernel/rootfs.img').read_bytes(); assert len(v) % 4096 == 0 and v[1024:1026] == b'H+'
pg = [i for i in range(len(v) // 4096) if any(v[i*4096:i*4096+4096])]
rd = struct.pack('<2I', len(v) // 4096, len(pg)) + struct.pack('<%dI' % len(pg), *pg) + b''.join(v[i*4096:i*4096+4096] for i in pg)
(H/'rootfs.bin').write_bytes(rd)
env = dict(os.environ, ZIG_GLOBAL_CACHE_DIR=str(T/'zigcache'), ZIG_LOCAL_CACHE_DIR=str(T/'zigcache'))
subprocess.run([sys.executable, '-m', 'ziglang', 'cc', '-target', 'arm-freestanding-eabi', '-mcpu=cortex_a5-neon-vfp4-vfp3-vfp2',
  '-O2', '-Wall', '-Wextra', '-ffreestanding', '-fno-builtin', '-fno-sanitize=undefined', '-fno-stack-protector', '-fno-pic', '-mno-unaligned-access',
  '-nostdlib', '-static', '-Wl,-T,link.ld', '-Wl,--build-id=none', '-DKERNEL_ID=0x'+hashlib.md5(blob + rd).hexdigest()[:8], *(['-DSIM'] if SIM else []), 'start.S', 'main.c', '-o', 'loader.elf'], cwd=H, env=env, check=True)
e = (H/'loader.elf').read_bytes()
entry, phoff = struct.unpack('<II', e[24:32]); phn = struct.unpack('<H', e[44:46])[0]; B = 0xC4508000; img = bytearray()
for i in range(phn):
    t, off, va, _, fs, ms, fl, _ = struct.unpack('<8I', e[phoff+32*i:phoff+32*i+32])
    if t != 1 or not ms or va < B: 
        if t == 1 and ms: print('note: skipped segment', hex(va), ms)
        continue
    print('segment %x file %x mem %x flags %x' % (va, fs, ms, fl))
    img += bytes(max(0, va - B + ms - len(img))); img[va-B:va-B+fs] = e[off:off+fs]
assert img.count(bytes(blob)) == 1, 'the kernel in the image is not the current one'
assert img.count(rd) == 1, 'the RAM disk in the image is not the current one'
assert entry == B and img[:4] == bytes.fromhex('0dc0a0e1')
und = [x for x in Cs(CS_ARCH_ARM, CS_MODE_ARM).disasm(bytes(img[:img.index(bytes(blob[:64]))]), B) if re.match(r'v(ldr|str|mov|dup|ld|st|add|push|pop)|[su]div', x.mnemonic)]
print('fpu/div instructions', len(und)); assert not und
if '-d' in sys.argv:
    for x in Cs(CS_ARCH_ARM, CS_MODE_ARM).disasm(bytes(img[:0x140]), B): print('%x %s %s' % (x.address, x.mnemonic, x.op_str))
if SIM: (H/'payload.bin').write_bytes(img); print('sim payload', len(img)); sys.exit()
o = (T/'backup/recovery.img').read_bytes(); d = bytearray(o)
ks, _, rs, _, ss, _, _, ps = struct.unpack('<8I', d[8:40]); up = lambda n: (n+ps-1)//ps*ps
def ident(b):
    h = hashlib.sha1(); p = ps
    for n in (ks, rs, ss): h.update(b[p:p+n]); h.update(struct.pack('<I', n)); p += up(n)
    return h.digest()
assert ident(o) == o[576:596] and len(img) < ks
d[ps:ps+len(img)] = img; d[576:596] = ident(d); (H/'recovery_xnu.img').write_bytes(d)
print('payload', len(img), 'image', len(d), 'md5', hashlib.md5(d).hexdigest())
