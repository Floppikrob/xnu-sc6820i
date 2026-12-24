# Minimal GDB remote client: stops at the kernel's first abort or panic and prints a symbolised backtrace.
import socket, struct, time, bisect, sys
sys.path.insert(0, 'kernel'); import kdis as k
A = sorted((v[0], n) for n, v in k.S.items() if 0x80001000 <= v[0] < 0x8058b000)
def nm(a):
    i = bisect.bisect_right(A, (a & ~1, '~')) - 1
    return '%s+0x%x' % (A[i][1], (a & ~1) - A[i][0]) if i >= 0 and 0x80001000 <= a < 0x8058b000 else '?'
class G:
    def __init__(s, port=1234):
        for _ in range(50):
            try: s.s = socket.create_connection(('127.0.0.1', port)); break
            except OSError: time.sleep(.1)
        s.b = b''
    def recv(s, t):
        s.s.settimeout(t)
        while True:
            i = s.b.find(b'$'); j = s.b.find(b'#', i + 1)
            if i >= 0 and j >= 0 and len(s.b) >= j + 3:
                r = s.b[i+1:j]; s.b = s.b[j+3:]; s.s.sendall(b'+'); return r.decode('latin1')
            s.b += s.s.recv(65536)
    def cmd(s, c, t=10):
        s.s.sendall(b'$' + c.encode() + b'#%02x' % (sum(c.encode()) & 255)); return s.recv(t)
    def regs(s): return struct.unpack('<16I', bytes.fromhex(s.cmd('g')[:128]))
    def mem(s, a, n):
        r = s.cmd('m%x,%x' % (a, n)); return bytes.fromhex(r) if not r.startswith('E') else None
    def w(s, a): m = s.mem(a, 4); return struct.unpack('<I', m)[0] if m else 0
    def str(s, a):
        m = s.mem(a, 256) if a else None; return m.split(b'\0')[0].decode('latin1') if m else ''
    def bt(s, fp):
        for _ in range(24):
            if not 0x80000000 <= fp < 0xFFFF0000: break
            print('   %08x %s' % (s.w(fp + 4), nm(s.w(fp + 4)))); n = s.w(fp)
            if n <= fp: break
            fp = n
def watch(secs):
    g = G(); g.cmd('?')
    for n in ('_sleh_abort', '_sleh_undef', '_panic', '_panic_context'):
        if n in k.S: g.cmd('Z0,%x,%d' % (k.S[n][0], 2 if k.S[n][1] else 4))
    end = time.time() + secs; hits = 0
    while hits < 3:
        try: g.cmd('c', max(1, end - time.time()))
        except (socket.timeout, TimeoutError): print('no more stops'); break
        r = g.regs(); hits += 1; f = nm(r[15]); print('== stop at', f, 'called from', nm(r[14]))
        if 'sleh_abort' in f or 'sleh_undef' in f:
            c = struct.unpack('<20I', g.mem(r[0], 80)); print('   saved state', ' '.join('%08x' % x for x in c))
            for x in c:
                if nm(x) != '?': print('   %08x %s' % (x, nm(x)))
        else: print('   message:', g.str(r[0] if f.startswith('_panic+') else r[2]))
        g.bt(r[7])
        if 'panic' in f: break
        g.cmd('z0,%x,%d' % (k.S['_sleh_abort'][0], 2)); 
    g.s.sendall(b'$D#44')
