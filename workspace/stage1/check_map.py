# check_map.py <vh.bin> <cat.bin> <map.bin> [ext.bin] [out dir]: compares the map of used blocks with what the files say; with an out dir writes the right one
import sys, struct, os
raw = open(sys.argv[1], 'rb').read(); vh = raw[1024:1536]; cat = open(sys.argv[2], 'rb').read(); mp = bytearray(open(sys.argv[3], 'rb').read())
bs, total, free = struct.unpack('>3I', vh[40:52]); nextid = struct.unpack('>I', vh[64:68])[0]; files, folders = struct.unpack('>2I', vh[32:40])
forks = {n: [struct.unpack('>2I', vh[o + 16 + 8*i:o + 24 + 8*i]) for i in range(8)] for n, o in (('map', 112), ('overflow', 192), ('catalog', 272), ('attributes', 352), ('startup', 432))}
for n, e in forks.items(): print(n, [x for x in e if x[1]])
own = [None] * total
def take(who, s, c):
    for b in range(s, s + c):
        if own[b]: print('TWICE', b, own[b], who)
        own[b] = who
take('header', 0, (1536 + bs - 1) // bs); take('header2', (total * bs - 1024) // bs, 1)
for n, e in forks.items():
    for s, c in e:
        if c: take(n, s, c)
def leaves(t):
    ns = struct.unpack('>H', t[32:34])[0]; n = struct.unpack('>I', t[24:28])[0]
    while n:
        p = t[n*ns:n*ns + ns]; fl, bl, kind, h, c = struct.unpack('>IIbBH', p[:12])
        for i in range(c):
            o = struct.unpack('>H', p[ns - 2*i - 2:ns - 2*i])[0]; kl = struct.unpack('>H', p[o:o + 2])[0]; yield p[o + 2:o + 2 + kl], p[o + 2 + kl:]
        n = fl
if len(sys.argv) > 4 and os.path.getsize(sys.argv[4]):
    k = 0
    for key, r in leaves(open(sys.argv[4], 'rb').read()):
        fid = struct.unpack('>I', key[2:6])[0]; k += 1
        for i in range(8):
            s, c = struct.unpack('>2I', r[8*i:8*i + 8])
            if c: take('overflow of %d' % fid, s, c)
    print('overflow records', k)
nf = nd = 0; top = 0
for key, r in leaves(cat):
    t = struct.unpack('>H', r[:2])[0]
    if t == 1: nd += 1
    if t in (1, 2): top = max(top, struct.unpack('>I', r[8:12])[0])
    if t != 2: continue
    nf += 1; par, nl = struct.unpack('>IH', key[:6]); name = '%d/%s' % (par, key[6:6 + 2*nl].decode('utf-16-be'))
    for f in (88, 168):
        logical, clump, blocks = struct.unpack('>QII', r[f:f + 16]); n = 0
        for i in range(8):
            s, c = struct.unpack('>2I', r[f + 16 + 8*i:f + 24 + 8*i])
            if c: take(name, s, c); n += c
        if n != blocks: print('pieces', name, n, 'of', blocks)
good = bytearray(len(mp)); lost = []; stale = 0
for b in range(total):
    if own[b]: good[b >> 3] |= 0x80 >> (b & 7)
    m = mp[b >> 3] >> (7 - (b & 7)) & 1
    if own[b] and not m: lost.append((b, own[b]))
    if m and not own[b]: stale += 1
gfree = sum(o is None for o in own)
print('files', files, nf, 'folders', folders, nd - 1, 'next id', nextid, 'highest', top, 'free', free, 'really', gfree)
print('USED BUT MARKED FREE', len(lost), sorted({w for b, w in lost})[:40]); print('FREE BUT MARKED USED', stale)
if len(sys.argv) > 5:
    d = sys.argv[5]; v = bytearray(vh); v[32:40] = struct.pack('>2I', nf, nd - 1); v[48:52] = struct.pack('>I', gfree); v[64:68] = struct.pack('>I', max(nextid, top + 1))
    a = struct.unpack('>I', v[4:8])[0]; a = (a | 0x100) & ~0x800; v[4:8] = struct.pack('>I', a)
    open(d + '/map_new.bin', 'wb').write(good); n = bytearray(raw); n[1024:1536] = v; open(d + '/vh_new.bin', 'wb').write(n); print('NEW MAP WRITTEN')
