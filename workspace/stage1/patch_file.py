# patch_file.py <dir with vh.bin> plan|make : finds sbin/launchd in the phone's iOS volume from pieces of it that were read out.
# usage: patch_file.py head <vh.bin>                      -> prints what to read (catalog extents, 4096-byte blocks)
#        patch_file.py make <vh.bin> <cat.bin> <new file> <out dir>  -> writes node.bin/data.bin and their places
import sys, struct, os
vh = open(sys.argv[2], 'rb').read()[1024:1536]
assert vh[:2] == b'HX', vh[:4]
attr = struct.unpack('>I', vh[4:8])[0]; bs, total = struct.unpack('>2I', vh[40:48])
assert bs == 4096
ext = [struct.unpack('>2I', vh[288 + 8*i:296 + 8*i]) for i in range(8)]; size = struct.unpack('>Q', vh[272:280])[0]
print('UNMOUNTED CLEANLY' if attr & 0x100 else 'NOT CLEAN', 'attributes %x' % attr, 'catalog', size)
if sys.argv[1] == 'head':
    print('EXT', ' '.join('%d:%d' % e for e in ext if e[1])); sys.exit()
cat = open(sys.argv[3], 'rb').read(); ns = struct.unpack('>H', cat[14 + 18:14 + 20])[0]
first = struct.unpack('>I', cat[14 + 10:14 + 14])[0]
def leaves():
    n = first
    while n:
        p = cat[n*ns:n*ns + ns]; fl, bl, kind, h, c = struct.unpack('>IIbBH', p[:12]); assert kind == -1
        for i in range(c):
            o = struct.unpack('>H', p[ns - 2*i - 2:ns - 2*i])[0]; kl, par, nl = struct.unpack('>HIH', p[o:o + 8])
            yield par, p[o + 8:o + 8 + 2*nl].decode('utf-16-be'), n*ns + o + 2 + kl
        n = fl
L = list(leaves()); R = {(p, n): o for p, n, o in L}
count = struct.unpack('>I', cat[14 + 6:14 + 10])[0]; keys = [(p, n.encode('utf-16-be')) for p, n, o in L]
assert len(L) == count and all(a < b for a, b in zip(keys, keys[1:])), ('catalog damaged', len(L), count)
used = {}
for p, n, o in L:                               # every file's blocks inside the volume and used once
    if struct.unpack('>H', cat[o:o+2])[0] == 2:
        for f in (o + 88, o + 168):
            for i in range(8):
                s, c = struct.unpack('>2I', cat[f + 16 + 8*i:f + 24 + 8*i])
                if c: assert s + c <= total and s not in used, (p, n, s, c); used[s] = c
end = 0
for s in sorted(used): assert s >= end, ('blocks used twice', s); end = s + used[s]
print('CATALOG GOOD', count, 'records', len(used), 'pieces')
at = 2; way = os.environ.get('FILE', 'sbin/launchd').split('/')
for folder in way[:-1]:
    o = R[(at, folder)]; assert struct.unpack('>H', cat[o:o+2])[0] == 1; at = struct.unpack('>I', cat[o+8:o+12])[0]
o = R[(at, way[-1])]; assert struct.unpack('>H', cat[o:o+2])[0] == 2
fork = o + 88                                   # data fork: logical size, clump, blocks, extents
logical, clump, blocks = struct.unpack('>QII', cat[fork:fork + 16]); e0 = struct.unpack('>2I', cat[fork + 16:fork + 24])
new = open(sys.argv[4], 'rb').read()
print(way[-1], 'now', logical, 'bytes in', blocks, 'blocks at', e0, 'new', len(new))
assert e0[1] == blocks and len(new)
need = (len(new) + bs - 1) // bs; moved = need > blocks; shrunk = need < blocks
if shrunk: e0 = (e0[0], need); blocks = need            # the rest becomes free when the map is made anew
if moved:                                       # a new place: the first gap that is long enough, by the files and not by the map
    taken = dict(used); taken[0] = 1; taken[total - 1] = 1
    for h in (112, 192, 272, 352, 432):
        for i in range(8):
            s, c = struct.unpack('>2I', vh[h + 16 + 8*i:h + 24 + 8*i])
            if c: taken[s] = c
    at = 0
    for s in sorted(taken):
        if s - at >= need: break
        at = s + taken[s]
    else: raise SystemExit('no room')
    e0 = (at, need); blocks = need
out = sys.argv[5]; os.makedirs(out, exist_ok=True)
open(out + '/data.bin', 'wb').write(new + bytes(blocks * bs - len(new)))
b = bytearray(cat); b[fork:fork + 8] = struct.pack('>Q', len(new)); b[fork + 12:fork + 24] = struct.pack('>3I', blocks, *e0); k = fork // bs * bs
assert (fork + 23) // bs * bs == k; print('MOVED to' if moved or shrunk else 'SAME PLACE', e0)
def place(off):
    n = off // bs
    for s, c in ext:
        if n < c: return s + n
        n -= c
    raise SystemExit('catalog extents')
open(out + '/node.bin', 'wb').write(b[k:k + bs]); open(out + '/node_old.bin', 'wb').write(cat[k:k + bs])
print('WRITE data', e0[0], blocks); print('WRITE node', place(k), 1)
