"""Puts files behind our first program, which lays them out in the volume at its next start.
Usage: pack.py <program> <folder> <number>   (as a module: write(program, entries, number))
An entry: (kind, path, mode, owner, group, data); kinds: 1 folder, 2 file, 3 link, 4 remove."""
import os, struct, sys

def pad(b): return b + bytes(-len(b) % 4)

def write(program, entries, number):
    p = pad(open(program, 'rb').read())
    if p[-16:-8] == b'STARPACK': p = p[:struct.unpack('<I', p[-8:-4])[0]]       # an older pack goes
    out = [p]
    for kind, path, mode, uid, gid, data in entries:
        name = path.encode()
        assert name.startswith(b'/') and b'/../' not in name and len(name) < 1024 and (kind != 3 or len(data) < 1024)
        out += [struct.pack('<6I', kind, mode, uid, gid, len(data), len(name)), pad(name), pad(data)]
    out += [bytes(24), b'STARPACK', struct.pack('<2I', len(p), number)]
    open(program, 'wb').write(b''.join(out))

if __name__ == '__main__':
    e = []; top = sys.argv[2]
    for d, folders, files in os.walk(top):
        r = '/' + os.path.relpath(d, top).replace(os.sep, '/')
        if r != '/.': e.append((1, r, 0o755, 0, 0, b''))
        for f in files + [x for x in folders if os.path.islink(os.path.join(d, x))]:
            a = os.path.join(d, f); n = (r if r != '/.' else '') + '/' + f
            e.append((3, n, 0o755, 0, 0, os.readlink(a).encode()) if os.path.islink(a) else (2, n, 0o644, 0, 0, open(a, 'rb').read()))
    write(sys.argv[1], e, int(sys.argv[3])); print('pack:', len(e), 'entries')
