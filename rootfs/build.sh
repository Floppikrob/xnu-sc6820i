#!/bin/bash
# Makes rootfs.img, a raw HFS+ volume with our own first program. Usage: build.sh <output> (macOS)
set -e
cd "$(dirname "$0")"; OUT=$1; T=$(mktemp -d); R=$T/root
mkdir -p "$R"/{sbin,dev,etc,tmp,var}
CLANG=$(xcrun -sdk iphoneos -find clang)
"$CLANG" -arch armv7 -marm -miphoneos-version-min=6.0 -Os -Wall -ffreestanding -fno-builtin -fno-stack-protector \
    -static -nostdlib -Wl,-ld_classic -Wl,-e,_start -o "$R/sbin/launchd" init.c
file "$R/sbin/launchd"; otool -l "$R/sbin/launchd" | grep -E 'cmd LC|segname|vmaddr|  pc|r15' | sort | uniq -c
echo "Hello from the RAM disk" > "$R/etc/motd"
chmod 755 "$R/sbin/launchd"
for i in 1 2 3 4 5; do
    hdiutil create -quiet -ov -size 2m -fs HFS+ -volname StarRoot -srcfolder "$R" -format UDRO "$T/r.dmg" && break
    echo "hdiutil failed, try $i"; sleep 3
done
hdiutil convert -quiet -ov "$T/r.dmg" -format UDTO -o "$T/raw"
hdiutil imageinfo "$T/r.dmg" | grep -E 'partition-(name|start|length|hint)|Format:' || true
# Keep only the volume itself: its header is 1024 bytes in and starts with "H+" and version 4.
python3 - "$T/raw.cdr" "$OUT" <<'P'
import struct, sys
d = open(sys.argv[1], 'rb').read()
s = next(o for o in range(0, len(d) - 1536, 512) if d[o+1024:o+1028] == b'H+\0\4')
bs, total = struct.unpack('>2I', d[s+1024+40:s+1024+48])
v = d[s:s+bs*total]; v += bytes(-len(v) % 4096)
print('volume at', s, 'block', bs, 'blocks', total, 'file', len(d), 'pages in use', sum(any(v[i:i+4096]) for i in range(0, len(v), 4096)))
open(sys.argv[2], 'wb').write(v)
P
