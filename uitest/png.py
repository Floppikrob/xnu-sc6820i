import glob, struct, zlib
ch = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d))
for f in glob.glob('uitest/*.raw'):
    b = open(f, 'rb').read(); a = bytearray(480 * 800 * 3); a[0::3] = b[2::4]; a[1::3] = b[1::4]; a[2::3] = b[0::4]
    raw = b''.join(b'\0' + a[y*1440:y*1440+1440] for y in range(800))
    open(f[:-3] + 'png', 'wb').write(b'\x89PNG\r\n\x1a\n' + ch(b'IHDR', struct.pack('>IIBBBBB', 480, 800, 8, 2, 0, 0, 0)) + ch(b'IDAT', zlib.compress(raw)) + ch(b'IEND', b''))
