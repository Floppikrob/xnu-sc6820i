#!/bin/bash
# Makes rootfs.img, a raw HFS+ volume with our own first program. Usage: build.sh <output> (macOS)
set -e
cd "$(dirname "$0")"; OUT=$1; T=$(mktemp -d); R=$T/root
mkdir -p "$R"/{sbin,dev,etc,tmp,var}
CLANG=$(xcrun -sdk iphoneos -find clang)
"$CLANG" -arch armv7 -marm -miphoneos-version-min=6.0 -Os -Wall -ffreestanding -fno-builtin -fno-stack-protector \
    -static -nostdlib -Wl,-ld_classic -Wl,-e,_start -o "$R/sbin/launchd" init.c
# The test volume for the simulator: our own programs only.
K=$PWD/../ktest; Q="$(dirname "$OUT")/testroot"; rm -rf "$Q"; mkdir -p "$Q"/{sbin,dev,etc,tmp,test,usr/lib}
F="-arch armv7 -marm -miphoneos-version-min=6.0 -Os -Wall -Wno-unused-function -ffreestanding -fno-builtin -fno-stack-protector -nostdlib -Wl,-ld_classic"
"$CLANG" $F -static -Wl,-e,_start -o "$Q/test/basic" "$K/basic.c"
"$CLANG" $F -static -Wl,-e,_start -o "$Q/test/write" "$K/write.c"
for t in launch pid1; do "$CLANG" $F -static -Wl,-e,_start -o "$Q/test/$t" "$K/$t.c"; done
echo "OLD old file" > "$Q/test/old"; echo "to be deleted" > "$Q/test/gone"
"$CLANG" $F -Wl,-dylinker -Wl,-dylinker_install_name,/usr/lib/dyld -Wl,-e,_start -Wl,-image_base,0x2fe00000 -o "$Q/usr/lib/dyld" "$K/dyld.c"
# The SDK has no armv7 libSystem any more: link against an empty one of our own.
cat > "$T/libSystem.tbd" <<'E'
--- !tapi-tbd-v3
archs:           [ armv7 ]
platform:        ios
install-name:    /usr/lib/libSystem.B.dylib
current-version: 1
compatibility-version: 1
exports:
  - archs:       [ armv7 ]
    symbols:     [ dyld_stub_binder ]
...
E
"$CLANG" $F -L"$T" -lSystem -o "$Q/test/dyn" "$K/dyn.c"
# Signed the way iOS 6 programs are, so that the kernel's signature code runs too.
for f in "$Q/usr/lib/dyld" "$Q/test/dyn"; do codesign -f -s - --digest-algorithm=sha1 "$f" && codesign -dv "$f" 2>&1 | grep -E 'CodeDirectory|Signature'; done
printf '<?xml version="1.0" encoding="UTF-8"?>\n<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">\n<plist version="1.0">\n<dict>\n\t<key>starplus.test</key>\n\t<true/>\n</dict>\n</plist>\n' > "$T/ent.plist"
codesign -f -s - --digest-algorithm=sha1 --entitlements "$T/ent.plist" "$Q/test/launch"
for f in "$Q/test/basic" "$Q/usr/lib/dyld" "$Q/test/dyn"; do file "$f"; otool -l "$f" | grep -E 'cmd LC|entryoff|  pc|r15'; done
cp "$R/sbin/launchd" "$Q/sbin/launchd"
# A small pack behind it, as a test of the unpacking: folders, files of odd lengths, links.
mkdir -p "$T/pack/private/var/db" "$T/pack/test/pack/sub"; printf 12345 > "$T/pack/test/pack/five"; : > "$T/pack/test/pack/sub/empty"
head -c 200001 /dev/urandom > "$T/pack/test/pack/large"; ln -s sub/empty "$T/pack/test/pack/link"
python3 ../tools/pack.py "$Q/sbin/launchd" "$T/pack" 1
echo "Hello from the test volume" > "$Q/etc/motd"
# What the second volume is to take over.
mkdir -p "$Q/private/var/mobile/Library/deep/er"; printf 'kept' > "$Q/private/var/mobile/Library/deep/er/file"; ln -s deep/er "$Q/private/var/mobile/Library/link"
head -c 150001 /dev/zero | tr '\0' 'V' > "$Q/private/var/mobile/large"; for i in $(seq 1 90); do echo $i > "$Q/private/var/mobile/Library/a file with a longer name $i"; done
printf '/test/basic\n/test/dyn hello\n/no/such/program\n/test/write\n/test/launch\n@3\n=/test/pid1\n' > "$Q/etc/starplus.run"
printf '@2\n' > "$Q/etc/starplus.service"
python3 -c "import struct,sys; sys.stdout.buffer.write(b''.join(struct.pack('<I', i * 2654435761 & 0xffffffff) + bytes([i >> 12 & 255]) * 4092 for i in range(0, 1 << 20, 4096)) + b'Z' * 100)" > "$Q/test/big"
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
