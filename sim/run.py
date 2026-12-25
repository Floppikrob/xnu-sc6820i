# Runs loader + kernel in QEMU with plain memory, then prints what is on the framebuffer.
import subprocess, sys, time, socket, struct, zlib, os
sys.path.insert(0, 'kernel'); import kdis as k
secs = int(sys.argv[1]) if len(sys.argv) > 1 else 20
q = subprocess.Popen(['qemu-system-arm', '-M', 'vexpress-a15', '-m', '512', '-display', 'none', '-serial', 'null', '-audio', 'none',
  '-S', '-gdb', 'tcp:127.0.0.1:1234', '-monitor', 'unix:mon,server,nowait', '-d', 'int,guest_errors,unimp', '-D', 'qemu.log',
  '-device', 'loader,file=sim/stub.bin,addr=0x80000000,force-raw=on', '-device', 'loader,file=loader/payload.bin,addr=0x84508000,force-raw=on',
  '-device', 'loader,file=disk.bin,addr=0x81600000,force-raw=on', '-device', 'loader,file=data.bin,addr=0x82e00000,force-raw=on',
  '-device', 'loader,addr=0x80000000,cpu-num=0'])
sys.path.insert(0, 'sim'); import gdb; gdb.watch(secs); time.sleep(4)
if q.poll() is not None: sys.exit('qemu ended early')
s = socket.socket(socket.AF_UNIX); s.connect('mon')
def cmd(c):
    s.sendall(c.encode() + b'\n'); time.sleep(1); return s.recv(1 << 20).decode(errors='replace')
for i in range(8): cmd('pmemsave 0x9f200000 1536000 ui%d.bin' % i); time.sleep(1.2)
print(cmd('info registers')); cmd('stop'); cmd('pmemsave 0x9f000000 1536000 fb.bin'); time.sleep(1); 
for n in ('_debug_buf', '_smsg_bufc', '_msgbufc', '_smsg'):
    if n in k.S: cmd('pmemsave 0x%x 32768 %s.mem' % (k.S[n][0] + 0x6000000, n))
cmd('pmemsave 0x81600000 25165824 after.bin'); cmd('pmemsave 0x82e00000 8388608 data_after.bin'); s.sendall(b'quit\n'); q.wait(20)
ch = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d))
def png(src, dst):
    px = struct.unpack('<384000I', open(src, 'rb').read())
    raw = b''.join(b'\0' + b''.join(struct.pack('>I', p & 0xFFFFFF)[1:] for p in px[y*480:y*480+480]) for y in range(800))
    open(dst, 'wb').write(b'\x89PNG\r\n\x1a\n' + ch(b'IHDR', struct.pack('>IIBBBBB', 480, 800, 8, 2, 0, 0, 0)) + ch(b'IDAT', zlib.compress(raw)) + ch(b'IEND', b''))
    return px
px = png('fb.bin', 'screen.png')
for i in range(8): png('ui%d.bin' % i, 'screen-ui%d.png' % i)
f = k.rd(k.S['_iso_font'][0], 4096); G = {}
for c in range(32, 127): G.setdefault(f[c*16:c*16+16], chr(c))
print('---- screen ----')
for r in range(50):
    print(''.join(G.get(bytes(sum(1 << x for x in range(8) if px[(r*16+y)*480+c*8+x] & 0xFFFFFF == 0xFFFFFF) for y in range(16)), '?') for c in range(60)).rstrip())
for n in ('_debug_buf', '_smsg_bufc', '_msgbufc'):
    if os.path.exists(n + '.mem'):
        t = open(n + '.mem', 'rb').read().split(b'\0')[0].decode('latin1'); print('----', n, len(t)); print(t[-9000:])
