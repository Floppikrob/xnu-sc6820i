# Usage: check_disk.py <disk before> <disk after> <ios.img after> <blocks of ios.img, one list>
import struct, sys
a, b, v = (open(p, 'rb').read() for p in sys.argv[1:4]); mine = {int(x) for x in open(sys.argv[4]).read().split()}
assert len(a) == len(b)
diff = [i for i in range(0, len(a) // 4096) if a[i*4096:i*4096+4096] != b[i*4096:i*4096+4096]]
out = [i for i in diff if i not in mine]
print('disk blocks changed:', len(diff), 'outside the iOS volume:', len(out), out[:5])
want = [struct.pack('<1024I', *(0x11112222 ^ (n * 1024 + i) * 2654435761 & 0xffffffff for i in range(1024))) for n in range(75)]
have = {v[i:i+4096] for i in range(0, len(v), 4096)}
print('pages of the new file on the disk:', sum(w in have for w in want), 'of 75; old file changed:', b'NEW old file' in v)
sys.exit(not (diff and not out and all(w in have for w in want) and b'NEW old file' in v))
