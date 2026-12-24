# Shows the logs our kernel keeps behind the iOS volume. Usage: readlog.py <image of the area> <offset of the first place in it> [output folder]
import struct, sys
d = open(sys.argv[1], 'rb').read(); o = int(sys.argv[2]); found = []
for i in range(8):
    h = d[o + i * 0x400000:][:512]
    if h[:8] == b'STARLOG1': found.append((struct.unpack('<3I', h[8:20]), i))
for (seq, n, lost), i in sorted(found):
    t = d[o + i * 0x400000 + 512:][:n].decode('latin1')
    print('==== start %d, place %d, %d bytes, %d lost' % (seq, i, n, lost))
    if len(sys.argv) > 3: open('%s/start%d.txt' % (sys.argv[3], seq), 'w', encoding='utf-8').write(t)
    else: print(t[:12000]); print('.......'); print(t[-30000:] if len(t) > 42000 else t[12000:])
if not found: print('no logs')
