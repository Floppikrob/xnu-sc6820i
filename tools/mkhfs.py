# Writes an HFSX volume (case-sensitive, no journal) without a Mac. Used as a module:
#   v = Volume('StarRoot'); v.add('sbin/launchd', data, 0o755); v.link('etc', 'private/etc'); v.write('out.img')
# File data is bytes, or (path, size) to copy a large file from disk, or (function, size) to read it when it is written.
import struct, sys, os, unicodedata

BS, NODE, NOW = 4096, 8192, 3500000000      # block size, B-tree node size, a fixed date (seconds from 1904)
FIRST_ID = 16


class Volume:
    def __init__(self, name, free_mb=1, blocks=0, nodes=0, mark=b'StarPlus'):
        self.name, self.free = name, free_mb * 256
        self.next = FIRST_ID
        self.blocks, self.nodes, self.mark = blocks, nodes, mark    # a fixed size; the least size of the catalog
        self.dirs = {'': 2}                 # path -> id
        self.items = []                     # (parent id, name, id, mode, data or None for a folder, special)
        self.root_mode = 0o755
        self.owner = {}                     # id -> (user, group); root when not listed

    def _name(self, n):
        n = unicodedata.normalize('NFD', n)
        assert 0 < len(n.encode('utf-16-be')) // 2 <= 255, n
        return n

    def mkdir(self, path, mode=0o755):
        path = path.strip('/')
        if path in self.dirs:
            return self.dirs[path]
        parent, _, name = path.rpartition('/')
        pid = self.mkdir(parent)
        self.dirs[path] = i = self.next
        self.next += 1
        self.items.append((pid, self._name(name), i, 0o40000 | mode, None))
        return i

    def add(self, path, data, mode=0o644):
        parent, _, name = path.strip('/').rpartition('/')
        pid = self.mkdir(parent)
        self.items.append((pid, self._name(name), self.next, 0o100000 | mode, data))
        self.next += 1

    def link(self, path, target):
        parent, _, name = path.strip('/').rpartition('/')
        pid = self.mkdir(parent)
        self.items.append((pid, self._name(name), self.next, 0o120777, target.encode()))
        self.next += 1

    @staticmethod
    def size(data):
        return data[1] if isinstance(data, tuple) else len(data)

    @staticmethod
    def fork(size, start):
        n = (size + BS - 1) // BS
        return struct.pack('>QII', size, 0, n) + struct.pack('>II', start if n else 0, n) + bytes(56)

    @staticmethod
    def key(parent, name=''):
        u = name.encode('utf-16-be')
        return struct.pack('>HIH', 6 + len(u), parent, len(u) // 2) + u

    @staticmethod
    def node(kind, height, recs, size, flink=0, blink=0):
        b = bytearray(size)
        struct.pack_into('>IIbBHH', b, 0, flink, blink, kind, height, len(recs), 0)
        o = 14
        for i, r in enumerate(recs):
            b[o:o + len(r)] = r
            struct.pack_into('>H', b, size - 2 * (i + 1), o)
            o += len(r)
        struct.pack_into('>H', b, size - 2 * (len(recs) + 1), o)
        assert o + 2 * (len(recs) + 1) <= size
        return bytes(b)

    def tree(self, recs, size, maxkey, compare, attrs, min_nodes=1):
        """recs: sorted (key, data). Returns the file."""
        nodes, level, height, depth_nodes = {}, recs, 0, None
        nxt, leaf_first, leaf_last, root = 1, 0, 0, 0
        while level:
            groups, cur, used = [], [], 14 + 2
            for k, d in level:
                r = k + d
                assert not len(r) & 1
                if used + len(r) + 2 > size:
                    groups.append(cur)
                    cur, used = [], 16
                cur.append((k, r))
                used += len(r) + 2
            groups.append(cur)
            height += 1
            ids = list(range(nxt, nxt + len(groups)))
            nxt += len(groups)
            for j, g in enumerate(groups):
                nodes[ids[j]] = self.node(-1 if height == 1 else 0, height, [r for _, r in g], size,
                                          ids[j + 1] if j + 1 < len(ids) else 0, ids[j - 1] if j else 0)
            if height == 1:
                leaf_first, leaf_last = ids[0], ids[-1]
            if len(groups) == 1:
                root = ids[0]
                break
            level = [(g[0][0], struct.pack('>I', i)) for g, i in zip(groups, ids)]
        per = BS // size if size < BS else 1
        total = max(nxt, min_nodes)
        total += -total % per
        maplen = size - 256
        assert total <= maplen * 8
        hdr = struct.pack('>HIIIIHHIIHIBBI', height, root, len(recs), leaf_first, leaf_last, size, maxkey, total,
                          total - nxt, 0, max(size, BS), 0, compare, attrs) + bytes(64)
        bits = bytearray(maplen)
        for i in range(nxt):
            bits[i >> 3] |= 0x80 >> (i & 7)
        nodes[0] = self.node(1, 0, [hdr, bytes(128), bytes(bits)], size)
        return b''.join(nodes.get(i, bytes(size)) for i in range(total))

    def catalog(self, where):
        date = struct.pack('>IIIII', NOW, NOW, NOW, NOW, 0)
        kids, subs, recs = {}, {}, []
        for pid, name, i, mode, data in self.items:
            kids[pid] = kids.get(pid, 0) + 1
            subs[pid] = subs.get(pid, 0) + (data is None)

        def bsd(i, mode, special=0):
            return struct.pack('>IIBBHI', *self.owner.get(i, (0, 0)), 0, 0, mode, special)
        for pid, name, i, mode, data in [(1, self.name, 2, 0o40000 | self.root_mode, None)] + self.items:
            t = name.encode('utf-16-be')
            thread = struct.pack('>HHIH', 3 if data is None else 4, 0, pid, len(t) // 2) + t
            if data is None:
                r = struct.pack('>HHII', 1, 0x10, kids.get(i, 0), i) + date + bsd(i, mode) + bytes(32) + \
                    struct.pack('>II', 0, subs.get(i, 0))
                assert len(r) == 88
            else:
                info = b'slnkrhap' + bytes(8) if mode & 0o170000 == 0o120000 else bytes(16)
                r = struct.pack('>HHII', 2, 2, 0, i) + date + bsd(i, mode, 1) + info + bytes(16) + bytes(8) + \
                    self.fork(self.size(data), where.get(i, 0)) + bytes(80)
                assert len(r) == 248
            recs.append(((pid, t), self.key(pid, name), r))
            recs.append(((i, b''), self.key(i), thread))
        recs.sort(key=lambda r: r[0])
        for a, b in zip(recs, recs[1:]):
            assert a[0] != b[0], ('two items with one name', a[0])
        return self.tree([r[1:] for r in recs], NODE, 516, 0xBC, 6, max(self.nodes, len(recs) // 16 + 8))

    def write(self, out):
        blocks = lambda n: (n + BS - 1) // BS
        ext = self.tree([], 4096, 10, 0, 2, 4)
        cat_n = blocks(len(self.catalog({})))
        data_n = sum(blocks(self.size(d)) for *_, d in self.items if d is not None)
        total = 2 + blocks(len(ext)) + cat_n + data_n + self.free
        total += blocks((total + 7) // 8 + 64)
        total += -total % 8
        if self.blocks:
            assert total <= self.blocks
            total = self.blocks
        bm_n = blocks((total + 7) // 8)
        pos = 1
        bm_at, pos = pos, pos + bm_n
        ext_at, pos = pos, pos + blocks(len(ext))
        cat_at, pos = pos, pos + cat_n
        where = {}
        for _, _, i, _, d in self.items:
            if d is not None and self.size(d):
                where[i], pos = pos, pos + blocks(self.size(d))
        cat = self.catalog(where)
        assert blocks(len(cat)) == cat_n and pos < total
        bm = bytearray(bm_n * BS)
        bm[:pos // 8] = b'\xff' * (pos // 8)
        for b in list(range(pos // 8 * 8, pos)) + [total - 1]:
            bm[b >> 3] |= 0x80 >> (b & 7)
        for b in range(total, bm_n * BS * 8):
            pass                                        # bits past the end stay clear
        files = sum(d is not None for *_, d in self.items)
        vh = struct.pack('>2sHI4sI', b'HX', 5, 0x100, b'10.0', 0) + struct.pack('>IIII', NOW, NOW, 0, NOW) + \
            struct.pack('>IIIII', files, len(self.items) - files, BS, total, total - pos - 1) + \
            struct.pack('>IIIIIQ', pos, 65536, 65536, self.next, 1, 1) + bytes(24) + self.mark + \
            self.fork(bm_n * BS, bm_at) + self.fork(len(ext), ext_at) + self.fork(len(cat), cat_at) + bytes(160)
        assert len(vh) == 512
        with open(out, 'wb') as f:
            f.write(bytes(1024) + vh + bytes(BS - 1536))
            f.write(bm); f.write(ext); f.write(cat)
            for _, _, i, _, d in self.items:
                if i not in where:
                    continue
                assert f.tell() == where[i] * BS
                if isinstance(d, tuple) and callable(d[0]):
                    c = d[0]()
                    assert len(c) == d[1]
                    f.write(c)
                elif isinstance(d, tuple):
                    left = d[1]
                    with open(d[0], 'rb') as s:
                        while left:
                            c = s.read(min(left, 1 << 20))
                            assert c
                            f.write(c)
                            left -= len(c)
                else:
                    f.write(d)
                f.write(bytes(-self.size(d) % BS))
            if self.blocks:                             # what is used, and the last block for itself: the rest does not matter
                with open(out + '.end', 'wb') as e:
                    e.write(bytes(BS - 1024) + vh + bytes(512))
                return total * BS
            f.write(bytes(total * BS - f.tell() - 1024) + vh + bytes(512))
            assert f.tell() == total * BS
        return total * BS


def from_dir(v, root):
    """Adds a folder tree; the execute bit is taken from the file system."""
    for base, dirs, files in os.walk(root):
        rel = os.path.relpath(base, root).replace(os.sep, '/')
        rel = '' if rel == '.' else rel + '/'
        for d in sorted(dirs):
            p = os.path.join(base, d)
            v.link(rel + d, os.readlink(p)) if os.path.islink(p) else v.mkdir(rel + d)
        for n in sorted(files):
            p = os.path.join(base, n)
            if os.path.islink(p):
                v.link(rel + n, os.readlink(p))
            else:
                v.add(rel + n, open(p, 'rb').read(), 0o755 if os.access(p, os.X_OK) else 0o644)


if __name__ == '__main__':
    v = Volume('StarRoot')
    from_dir(v, sys.argv[1])
    print('volume of', v.write(sys.argv[2]), 'bytes,', len(v.items), 'items')
