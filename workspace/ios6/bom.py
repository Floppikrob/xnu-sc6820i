# Reads Apple's BOM (list of files): path -> (type 1 file 2 folder 3 link, mode, user, group, size, link target)
import struct
def read(d):
    assert d[:8] == b'BOMStore'
    _, _, ix, _, va, _ = struct.unpack('>6I', d[8:32])
    n = struct.unpack('>I', d[ix:ix+4])[0]
    blk = lambda i: (lambda a, l: d[a:a+l])(*struct.unpack('>II', d[ix+4+8*i:ix+12+8*i]))
    names = {}; o = va+4
    for _ in range(struct.unpack('>I', d[va:va+4])[0]):
        i, l = struct.unpack('>IB', d[o:o+5]); names[d[o+5:o+5+l]] = i; o += 5+l
    b = struct.unpack('>I', blk(names[b'Paths'])[8:12])[0]
    while True:
        p = blk(b); leaf, cnt, fwd, back = struct.unpack('>HHII', p[:12])
        if leaf: break
        b = struct.unpack('>I', p[12:16])[0]
    ent, out = {}, {}
    while True:
        for k in range(cnt):
            a, f = struct.unpack('>II', p[12+8*k:20+8*k])
            i, info = struct.unpack('>II', blk(a)[:8]); q = blk(f); par = struct.unpack('>I', q[:4])[0]; nm = q[4:].split(b'\0')[0].decode()
            r = blk(info); t = r[0]; mode, u, g, mt, sz = struct.unpack('>HIIII', r[4:22]); ll = struct.unpack('>I', r[27:31])[0] if len(r) >= 31 else 0
            ent[i] = (par, nm, (t, mode & 0o7777, u, g, sz, r[31:31+ll].split(b'\0')[0].decode() if t == 3 else ''))
        if not fwd: break
        p = blk(fwd); leaf, cnt, fwd, back = struct.unpack('>HHII', p[:12])
    path = {0: ''}
    def full(i):
        if i not in path: par, nm, _ = ent[i]; path[i] = (full(par)+'/'+nm).lstrip('/')
        return path[i]
    for i, (_, _, v) in ent.items():
        f = full(i); f = '' if f == '.' else f[2:] if f.startswith('./') else f; out[f] = v
    return out
