"""Talks to the phone over its cable, by usbmux, through an interface of its own
beside Apple's (see bsd/dev/sc6820i_usb_core.h). Needs neither iTunes nor a driver; nor does it disturb iTunes.

  phone.py wait [seconds]           until the phone is there
  phone.py echo PORT BYTES          sends bytes to a port that returns them
  phone.py forward LOCAL PORT       a port of this computer (127.0.0.1 only) leads to one of the phone
  phone.py sh COMMAND               runs it on the phone as root
  phone.py get THERE HERE           a file of the phone
  phone.py put HERE THERE           a file for the phone
  phone.py ask KEY ...              what lockdownd says, e.g. UniqueDeviceID
"""
import ctypes as C, struct, sys, time, threading, socket, queue
from ctypes import wintypes as W

class GUID(C.Structure):
    _fields_ = [('a', C.c_uint32), ('b', C.c_uint16), ('c', C.c_uint16), ('d', C.c_ubyte * 8)]
OURS = GUID(0x7f2b6c1e, 0x3a54, 0x4d0b, (C.c_ubyte * 8)(0x9c, 0x57, 0x72, 0x62, 0x00, 0x53, 0x47, 0x4c))
k32 = C.WinDLL('kernel32', use_last_error=True); cfg = C.WinDLL('cfgmgr32'); usb = C.WinDLL('winusb', use_last_error=True)
k32.CreateFileW.restype = W.HANDLE; k32.CreateFileW.argtypes = [W.LPCWSTR, W.DWORD, W.DWORD, C.c_void_p, W.DWORD, W.DWORD, W.HANDLE]
k32.CloseHandle.argtypes = [W.HANDLE]
usb.WinUsb_Initialize.argtypes = [W.HANDLE, C.POINTER(C.c_void_p)]
for f in (usb.WinUsb_ReadPipe, usb.WinUsb_WritePipe): f.argtypes = [C.c_void_p, C.c_ubyte, C.c_void_p, C.c_ulong, C.POINTER(C.c_ulong), C.c_void_p]
usb.WinUsb_SetPipePolicy.argtypes = [C.c_void_p, C.c_ubyte, C.c_ulong, C.c_ulong, C.c_void_p]
usb.WinUsb_Free.argtypes = [C.c_void_p]

def find():
    n = C.c_ulong()
    if cfg.CM_Get_Device_Interface_List_SizeW(C.byref(n), C.byref(OURS), None, 0) or n.value < 2: return []
    b = C.create_unicode_buffer(n.value)
    if cfg.CM_Get_Device_Interface_ListW(C.byref(OURS), None, b, n, 0): return []
    return [x for x in b[:].split('\0') if 'pid_1294' in x.lower()]

class Conn:
    def __init__(s, mux, port, mine): s.mux, s.port, s.mine = mux, port, mine; s.seq = s.ack = s.acked = 0; s.win = 0; s.up = threading.Event(); s.dead = False; s.q = queue.Queue(); s.cv = threading.Condition(); s.unread = 0
    def send(s, data):
        i = 0
        while i < len(data):
            with s.cv:
                while not s.dead and s.win - ((s.seq - s.acked) & 0xFFFFFFFF) <= 0:
                    if not s.cv.wait(10): raise IOError('the phone does not take more')
                if s.dead: raise IOError('closed by the phone')
                n = min(len(data) - i, 0x8000, s.win - ((s.seq - s.acked) & 0xFFFFFFFF))
                s.mux.tcp(s, 16, data[i:i + n]); s.seq = (s.seq + n) & 0xFFFFFFFF
            i += n
    def recv(s, timeout=10):
        """Some bytes, or b'' at the end."""
        d = s.q.get(timeout=timeout)
        with s.cv: s.unread -= len(d); s.mux.tcp(s, 16, b'') if d and not s.dead else None
        if not d: s.q.put(b'')
        return d
    def close(s):
        with s.cv:
            if not s.dead: s.dead = True; s.mux.tcp(s, 4, b''); s.q.put(b'')
        s.mux.conns.pop((s.port, s.mine), None)

class AppleConn:
    """A port of the phone, reached through Apple's service on this computer."""
    def __init__(s, sock): s.sock = sock
    def send(s, data): s.sock.sendall(data)
    def recv(s, timeout=10):
        s.sock.settimeout(timeout)
        try: return s.sock.recv(0x10000)
        except socket.timeout: raise queue.Empty()
        except ConnectionError: return b''
    def close(s): s.sock.close()

class AppleMux:
    """When Windows has put another driver on our own interface, Apple's service still carries the same ports."""
    v = 'by Apple\'s service'
    def ask(s, **what):
        import plistlib
        c = socket.create_connection(('127.0.0.1', 27015), 5); b = plistlib.dumps(dict(what, ClientVersionString='phone.py', ProgName='phone.py', kLibUSBMuxVersion=3))
        c.sendall(struct.pack('<4I', 16 + len(b), 1, 8, 1) + b); h = b''
        while len(h) < 16 or len(h) < struct.unpack('<I', h[:4])[0]:
            d = c.recv(16 - len(h) if len(h) < 16 else struct.unpack('<I', h[:4])[0] - len(h))
            if not d: raise IOError('Apple\'s service hung up')
            h += d
        return c, plistlib.loads(h[16:])
    def __init__(s):
        c, r = s.ask(MessageType='ListDevices'); c.close()
        s.ids = [d['DeviceID'] for d in r.get('DeviceList', []) if d['Properties'].get('ConnectionType') == 'USB' and d['Properties'].get('ProductID') == 0x1294]
        if not s.ids: raise IOError('no iPhone 3GS on the cable')
    def connect(s, port, timeout=8):
        c, r = s.ask(MessageType='Connect', DeviceID=s.ids[0], PortNumber=socket.htons(port))
        if r.get('Number'): c.close(); raise IOError('port %d is closed' % port)
        return AppleConn(c)
    def close(s): pass

def Phone(wait=20):
    end = time.time() + wait
    while True:
        if find(): return Mux(max(1, end - time.time()))
        try: return AppleMux()
        except OSError:
            if time.time() > end: raise IOError('no iPhone 3GS on the cable')
        time.sleep(.5)

class Mux:
    def __init__(s, wait=20, log=print):
        end = time.time() + wait; s.log = log
        while not (p := find()):
            if time.time() > end: raise IOError('no iPhone 3GS on the cable')
            time.sleep(.3)
        while True:
            s.h = k32.CreateFileW(p[0], 0xC0000000, 3, None, 3, 0x40000080, None)
            if s.h not in (None, W.HANDLE(-1).value): break
            if time.time() > end: raise C.WinError(C.get_last_error())
            time.sleep(.3)
        s.u = C.c_void_p()
        if not usb.WinUsb_Initialize(s.h, C.byref(s.u)): raise C.WinError(C.get_last_error())
        t = C.c_ulong(5000); usb.WinUsb_SetPipePolicy(s.u, 0x03, 3, 4, C.byref(t))
        one = C.c_ubyte(1); usb.WinUsb_SetPipePolicy(s.u, 0x03, 1, 1, C.byref(one))        # an empty packet ends full ones
        s.v = 0; s.tx = 0; s.rx = 0; s.conns = {}; s.lock = threading.Lock(); s.hi = threading.Event(); s.stop = False; s.next = int(time.time()) % 20000 + 20000
        threading.Thread(target=s.reader, daemon=True).start()
        s.write(struct.pack('>IIIII', 0, 20, 2, 0, 0))
        if not s.hi.wait(5): raise IOError('the phone does not answer the greeting')
        if s.v >= 2: s.packet(2, b'\x07')
    def write(s, b):
        n = C.c_ulong()
        if not usb.WinUsb_WritePipe(s.u, 0x03, b, len(b), C.byref(n), None): raise C.WinError(C.get_last_error())
    def packet(s, proto, body):
        with s.lock:
            if s.v >= 2:
                if proto == 2: s.tx, s.rx = 0, 0xFFFF
                b = struct.pack('>IIIHH', proto, 16 + len(body), 0xFEEDFACE, s.tx, s.rx) + body; s.tx = (s.tx + 1) & 0xFFFF
            else: b = struct.pack('>II', proto, 8 + len(body)) + body
            s.write(b)
    def tcp(s, c, flags, data):
        room = max(0, 0x20000 - c.unread)
        s.packet(6, struct.pack('>HHIIBBHHH', c.mine, c.port, c.seq, c.ack, 5 << 4, flags, room >> 8, 0, 0) + data)
    def reader(s):
        b = C.create_string_buffer(0x10000); n = C.c_ulong(); have = b''
        while not s.stop:
            if not usb.WinUsb_ReadPipe(s.u, 0x86, b, len(b), C.byref(n), None):
                if not s.stop: s.log('the cable: %s' % C.WinError(C.get_last_error()))
                break
            have += b.raw[:n.value]
            while len(have) >= 8:
                proto, size = struct.unpack('>II', have[:8])
                if len(have) < size: break
                p, have = have[:size], have[size:]
                if proto == 0: s.v = struct.unpack('>I', p[8:12])[0]; s.hi.set(); continue
                if s.v >= 2: s.rx = struct.unpack('>H', p[12:14])[0]
                if proto == 6: s.segment(p[16 if s.v >= 2 else 8:])
        for c in list(s.conns.values()): c.dead = True; c.up.set(); c.q.put(b'')
    def segment(s, t):
        port, mine, seq, ack, off, flags, win = struct.unpack('>HHIIBBH', t[:16]); c = s.conns.get((port, mine)); d = t[(off >> 4) * 4:]
        if not c: return
        with c.cv:
            if flags & 4: c.dead = True; c.q.put(b'')
            else:
                c.acked = ack; c.win = win << 8
                if flags & 2: c.seq = 1; c.ack = (seq + 1) & 0xFFFFFFFF; s.tcp(c, 16, b'')
                elif d: c.ack = (c.ack + len(d)) & 0xFFFFFFFF; c.unread += len(d); c.q.put(d)
            c.cv.notify_all()
        c.up.set()
    def connect(s, port, timeout=8):
        s.next += 1; c = Conn(s, port, s.next); s.conns[(port, c.mine)] = c; s.tcp(c, 2, b'')
        if not c.up.wait(timeout): raise IOError('port %d does not answer' % port)
        if c.dead: raise IOError('port %d is closed' % port)
        return c
    def close(s): s.stop = True; usb.WinUsb_Free(s.u); k32.CloseHandle(s.h)

def quote(t): return "'" + t.replace("'", "'\\''") + "'"

def shell(m, command, data=b'', timeout=60):
    """What the command writes, and how it ended. Data follows the command on its input."""
    import os
    mark = os.urandom(8).hex(); c = m.connect(2222)
    c.send(('{ %s\n}; printf "\\n%s %%d\\n" $?; exit\n' % (command, mark)).encode() + data); out = b''
    while True:
        i = out.find(('\n%s ' % mark).encode())
        if i >= 0 and out.endswith(b'\n') and len(out) > i + 18: break
        try: d = c.recv(timeout)
        except queue.Empty: raise IOError('no answer in %d s, so far: %r' % (timeout, out[-300:]))
        if not d: raise IOError('the shell ended early: %r' % out[-300:])
        out += d
    c.close(); return out[:i], int(out[i + 18:])

def lockdown(m, *keys):
    import plistlib
    c = m.connect(62078); r = {}; have = b''
    for k in (None,) + keys:
        q = {'Label': 'phone.py', 'Request': 'GetValue', 'Key': k} if k else {'Label': 'phone.py', 'Request': 'QueryType'}
        b = plistlib.dumps(q); c.send(struct.pack('>I', len(b)) + b)
        while len(have) < 4 or len(have) < 4 + struct.unpack('>I', have[:4])[0]:
            d = c.recv()
            if not d: raise IOError('lockdownd hung up')
            have += d
        n = 4 + struct.unpack('>I', have[:4])[0]; a = plistlib.loads(have[4:n]); have = have[n:]
        r[k or 'Type'] = a.get('Type') if not k else a.get('Value', a.get('Error'))
    c.close(); return r

if __name__ == '__main__':
    a = sys.argv[1:] or ['wait']
    m = Phone(float(a[1]) if a[0] == 'wait' and len(a) > 1 else 20); print('connected, usbmux', m.v)
    if a[0] == 'echo':
        import os
        for port in (9, int(a[1])):
            try: c = m.connect(port); print('port', port, 'open')
            except IOError as e: print(e); continue
            for size in (5, 512 - 36, 1000, int(a[2])):
                d = os.urandom(size); got = b''; t = time.time(); threading.Thread(target=c.send, args=(d,), daemon=True).start()
                while len(got) < size:
                    x = c.recv()
                    if not x: break
                    got += x
                t = time.time() - t; print(size, 'bytes', 'SAME' if got == d else 'DIFFERENT (%d)' % len(got), '%.3f s, %d KB/s each way' % (t, size / 1024 / max(t, 1e-6)))
            c.close()
    if a[0] == 'sh':
        o, e = shell(m, ' '.join(a[1:])); sys.stdout.buffer.write(o + b'\n'); sys.exit(e)
    if a[0] == 'get':
        o, e = shell(m, 'cat ' + quote(a[1]), timeout=120); sys.exit(o.decode(errors='replace')) if e else open(a[2], 'wb').write(o); print(len(o), 'bytes')
    if a[0] == 'put':
        d = open(a[1], 'rb').read(); o, e = shell(m, 'head -c %d > %s && wc -c < %s' % (len(d), quote(a[2]), quote(a[2])), d, 300); print(o.decode().strip(), 'of', len(d), 'bytes, result', e); sys.exit(e)
    if a[0] == 'ask': print(lockdown(m, *(a[1:] or ['DeviceName', 'ProductType', 'ProductVersion', 'UniqueDeviceID', 'SerialNumber', 'ActivationState'])))
    if a[0] == 'forward':
        l = socket.socket(); l.bind(('127.0.0.1', int(a[1]))); l.listen(8); print('listening')
        def up(k, c):
            try:
                while (d := k.recv(32768)): c.send(d)
            except (OSError, IOError): pass
            c.close()
        def down(k, c):
            try:
                while (d := c.recv(None)): k.sendall(d)
            except OSError: pass
            k.close()
        while True:
            k, _ = l.accept()
            try: c = m.connect(int(a[2]))
            except IOError as e: print(e); k.close(); continue
            for f in (up, down): threading.Thread(target=f, args=(k, c), daemon=True).start()
