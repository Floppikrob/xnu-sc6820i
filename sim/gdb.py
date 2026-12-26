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
WAITS = ('_assert_wait_deadline', '_assert_wait_timeout', '_IOSleep', '_delay_for_interval', '_IOKitInitializeTime', '_bsd_autoconf', '_IOFindBSDRoot', '_vfs_mountroot', '_load_init_program', '_unix_syscall',
  '_clock_initialize_calendar', '_ubc_init', '_vfsinit', '_mbinit', '_socketinit', '_domaininit', '_setconf', '_IOKitBSDInit', '_delay',
  '__ZN9IOService23syncNotificationHandlerEPvS0_PS_P10IONotifier', '__ZN9IOService14doServiceMatchEm', '__ZN15_IOConfigThread12configThreadEv')
def watch(secs):
    """Report aborts and panics, then the last timed waits (QEMU has no SC6820i timer, so those never end)."""
    g = G(); g.cmd('?'); bp = {}
    for n in ('_sleh_abort', '_sleh_undef', '_panic', '_panic_context', '_SC6820i_halt_restart') + WAITS:
        if n in k.S: bp[k.S[n][0]] = (n, 2 if k.S[n][1] else 4); g.cmd('Z0,%x,%d' % (k.S[n][0], bp[k.S[n][0]][1]))
        else: print('no symbol', n)
    end = time.time() + secs; bad = 0; seen = {}; stacks = {}; hits = {}
    while bad < 3 and time.time() < end:
        try: g.cmd('c', max(1, end - time.time()))
        except (socket.timeout, TimeoutError):
            print('no more stops, looking where it is')
            break
        r = g.regs(); f, size = bp.get(r[15], ('?', 2))
        if f == '_SC6820i_halt_restart': print('== the system restarts: all is done'); g.cmd('z0,%x,%d' % (r[15], size)); break
        if f in ('_IOKitInitializeTime', '__ZN9IOService14doServiceMatchEm'): stacks[f + ' %x' % (r[13] >> 14)] = r[13]
        if f in WAITS:
            key = (f, r[14], r[7]); seen[key] = seen.get(key, 0) + 1
            if seen[key] == 1 and len(seen) < 60 and f not in ('__ZN15_IOConfigThread12configThreadEv',): print('-- ', f, 'args %x %x %x %x' % r[:4]); print('   %08x %s' % (r[14], nm(r[14]))); g.bt(r[7])
        elif 'sleh' in f:      # page faults are normal once programs run, so these do not end the trace
            c = struct.unpack('<20I', g.mem(r[0], 80))
            if hits.get(f, 0) < 15: print('-- %s pc %08x %s lr %08x cpsr %x fsr %x far %x' % (f, c[15], nm(c[15]), c[14], c[16], c[17], c[18]))
        else:
            bad += 1; print('== stop at', f, 'called from', nm(r[14]))
            print('   message:', g.str(r[0] if f == '_panic' else r[2]))
            g.bt(r[7])
            if 'panic' in f: break
        g.cmd('z0,%x,%d' % (r[15], size))
        hits[f] = hits.get(f, 0) + 1
        if hits[f] < (15 if 'sleh' in f else 12): g.cmd('s'); g.cmd('Z0,%x,%d' % (r[15], size))
    if bad == 0:
        g.s.sendall(b'\x03')
        try: print('stop reply', g.recv(3))
        except (socket.timeout, TimeoutError): print('already stopped')
        r = g.regs(); print('pc', nm(r[15]), 'lr', nm(r[14]), 'sp %x' % r[13]); g.bt(r[7])
        for _ in range(3):
            g.s.sendall(b'$c#63'); time.sleep(.7); g.s.sendall(b'\x03')
            try: g.recv(3)
            except (socket.timeout, TimeoutError): pass
            r = g.regs(); print('again: pc', nm(r[15]), 'lr', nm(r[14]), 'r0-r12', ' '.join('%x' % x for x in r[:13])); g.bt(r[7])
        for name, sp in stacks.items():
            print('stack of', name, '%x' % sp); m = g.mem(sp - 0x300, 0x300) or b''; w = struct.unpack('<%dI' % (len(m) // 4), m)
            for i, x in enumerate(w):
                if x & 1 and nm(x) != '?' and 0 < i: print('   %x: %08x %s' % (sp - 0x300 + i * 4, x, nm(x)))
    for f, l, _ in seen: print('  ', f, 'from', nm(l), seen[(f, l, _)])
    print('wait counts:', [(f, nm(l), n) for (f, l, _), n in seen.items()])
    g.s.sendall(b'$D#44')
