# Shows the logs our kernel keeps behind the iOS volume. Usage: readlog.py <image of the area> <offset of the first place in it> [output folder]
import struct, sys, zlib
def png(dst, raw):          # 320x480, 16 bits a pixel
    px = struct.unpack('<153600H', raw)
    rows = b''.join(b'\0' + b''.join(bytes(((p >> 11) * 255 // 31, (p >> 5 & 63) * 255 // 63, (p & 31) * 255 // 31)) for p in px[y * 320:y * 320 + 320]) for y in range(480))
    c = lambda t, b: struct.pack('>I', len(b)) + t + b + struct.pack('>I', zlib.crc32(t + b))
    open(dst, 'wb').write(b'\x89PNG\r\n\x1a\n' + c(b'IHDR', struct.pack('>IIBBBBB', 320, 480, 8, 2, 0, 0, 0)) + c(b'IDAT', zlib.compress(rows)) + c(b'IEND', b''))
d = open(sys.argv[1], 'rb').read(); o = int(sys.argv[2]); found = []
for i in range(8):
    h = d[o + i * 0x400000:][:512]
    if h[:8] == b'STARLOG1': found.append((struct.unpack('<3I', h[8:20]), i))
for (seq, n, lost), i in sorted(found):
    t = d[o + i * 0x400000 + 512:][:n].decode('latin1')
    print('==== start %d, place %d, %d bytes, %d lost' % (seq, i, n, lost))
    shown = struct.unpack('<8I', d[o + i * 0x400000 + 32:][:32]); print('pictures:', *shown)
    for k in range(8):
        if shown[k] and seq == max(found)[0][0]: png('%s/pic%d.png' % (sys.argv[3] if len(sys.argv) > 3 else 'logs', k), d[o + i * 0x400000 + (8192 - 4800 + 600 * k) * 512:][:307200])
    if len(sys.argv) > 3: open('%s/start%d.txt' % (sys.argv[3], seq), 'w', encoding='utf-8').write(t)
    else: print(t if len(t) < 400000 else t[:200000] + '\n....... CUT\n' + t[-200000:])
if not found: print('no logs')
