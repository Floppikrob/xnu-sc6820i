import re, os, sys, struct, subprocess, hashlib
from pathlib import Path
from capstone import Cs, CS_ARCH_ARM, CS_MODE_ARM
H = Path(__file__).resolve().parent; T = H.parent
s = (T/'src/android_kernel_samsung_logan2g-master/drivers/video/console/font_8x16.c').read_text(errors='replace')
b = re.findall(r'^\s*(0x[0-9a-fA-F]{2}),', s, re.M); assert len(b) == 4096, len(b)
(H/'font.h').write_text('static const u8 font[4096]={' + ','.join(b) + '};\n')
env = dict(os.environ, ZIG_GLOBAL_CACHE_DIR=str(T/'zigcache'), ZIG_LOCAL_CACHE_DIR=str(T/'zigcache'))
subprocess.run([sys.executable, '-m', 'ziglang', 'cc', '-target', 'arm-freestanding-eabi', '-mcpu=cortex_a5-neon-vfp4-vfp3-vfp2',
  '-O2', '-Wall', '-Wextra', '-ffreestanding', '-fno-builtin', '-fno-sanitize=undefined', '-fno-stack-protector', '-fno-pic', '-mno-unaligned-access',
  '-nostdlib', '-static', '-Wl,-T,link.ld', '-Wl,--build-id=none', 'start.S', 'main.c', '-o', 'stage4.elf'], cwd=H, env=env, check=True)
e = (H/'stage4.elf').read_bytes()
entry, phoff = struct.unpack('<II', e[24:32]); phn = struct.unpack('<H', e[44:46])[0]; B = 0xC4508000; img = bytearray()
for i in range(phn):
    t, off, va, _, fs, ms, fl, _ = struct.unpack('<8I', e[phoff+32*i:phoff+32*i+32])
    if t != 1 or not ms or va < B: 
        if t == 1 and ms: print('note: skipped segment', hex(va), ms)
        continue
    print('segment %x file %x mem %x flags %x' % (va, fs, ms, fl))
    img += bytes(max(0, va - B + ms - len(img))); img[va-B:va-B+fs] = e[off:off+fs]
assert entry == B and img[:4] == bytes.fromhex('0dc0a0e1')
und = [x for x in Cs(CS_ARCH_ARM, CS_MODE_ARM).disasm(bytes(img), B) if re.match(r'v(ldr|str|mov|dup|ld|st|add|push|pop)|[su]div', x.mnemonic)]
print('fpu/div instructions', len(und)); assert not und
if '-d' in sys.argv:
    for x in Cs(CS_ARCH_ARM, CS_MODE_ARM).disasm(bytes(img[:0x140]), B): print('%x %s %s' % (x.address, x.mnemonic, x.op_str))
o = (T/'backup/recovery.img').read_bytes(); d = bytearray(o)
ks, _, rs, _, ss, _, _, ps = struct.unpack('<8I', d[8:40]); up = lambda n: (n+ps-1)//ps*ps
def ident(b):
    h = hashlib.sha1(); p = ps
    for n in (ks, rs, ss): h.update(b[p:p+n]); h.update(struct.pack('<I', n)); p += up(n)
    return h.digest()
assert ident(o) == o[576:596] and len(img) < ks
d[ps:ps+len(img)] = img; d[576:596] = ident(d); (H/'recovery_stage4.img').write_bytes(d)
print('payload', len(img), 'image', len(d), 'md5', hashlib.md5(d).hexdigest())
