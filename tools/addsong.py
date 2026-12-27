"""Puts songs of one's own into the music library of an iOS 6 (its database, version 1140117).

  addsong.py LIBRARY FOLDER SONG.mp3 ...

LIBRARY is a copy of MediaLibrary.sqlitedb (with its -wal beside it, if there was one); it is changed
and left as one file. The songs are copied into FOLDER under the names the library expects, to be
put into iTunes_Control/Music/F00. No program may have the library open when it is put back.
"""
import os, random, shutil, sqlite3, struct, sys, time

RATES = {3: (44100, 48000, 32000), 2: (22050, 24000, 16000), 0: (11025, 12000, 8000)}
BITS = {1: (0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320), 2: (0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160)}

def text(b):
    if not b: return ''
    c = ('latin-1', 'utf-16', 'utf-16-be', 'utf-8')[b[0]] if b[0] < 4 else 'latin-1'
    t = b[1:]
    if b[0] == 0:                                   # many programs write their own code page here
        try: return t.decode('utf-8').strip('\0 ')
        except UnicodeDecodeError: return t.decode('cp1251', 'replace').strip('\0 ')
    return t.decode(c, 'replace').strip('\0 ')

def mp3(path):
    d = open(path, 'rb').read(); at = 0; tags = {}
    if d[:3] == b'ID3':
        size = d[6] << 21 | d[7] << 14 | d[8] << 7 | d[9]; at = 10 + size; p = 10
        while p + 10 < at and d[p:p + 1].isalnum() and d[3] > 2:
            n = struct.unpack('>I', d[p + 4:p + 8])[0] if d[3] == 3 else d[p + 4] << 21 | d[p + 5] << 14 | d[p + 6] << 7 | d[p + 7]
            if d[p:p + 1] == b'T' and d[p:p + 4] != b'TXXX': tags[d[p:p + 4].decode('latin-1')] = text(d[p + 10:p + 10 + n])
            p += 10 + n
    while at + 4 < len(d):                          # the first of two frames in a row
        def frame(i):
            h = struct.unpack('>I', d[i:i + 4])[0] if i + 4 <= len(d) else 0
            v, layer, br, sr = h >> 19 & 3, h >> 17 & 3, h >> 12 & 15, h >> 10 & 3
            if h >> 21 != 0x7FF or v == 1 or layer != 1 or br in (0, 15) or sr == 3: return None
            rate, bits = RATES[v][sr], BITS[1 if v == 3 else 2][br]; per = 1152 if v == 3 else 576
            return per * 125 * bits // rate + (h >> 9 & 1), rate, bits, per, v, h >> 6 & 3
        f = frame(at)
        if f and frame(at + f[0]): break
        at += 1
    else: raise SystemExit(path + ': no MP3 in it')
    size, rate, bits, per, v, mode = f
    side = at + 4 + ((17 if mode == 3 else 32) if v == 3 else (9 if mode == 3 else 17))
    if d[side:side + 4] in (b'Xing', b'Info') and d[side + 7] & 1: frames = struct.unpack('>I', d[side + 8:side + 12])[0]; ms = frames * per * 1000 // rate; bits = len(d) * 8 // max(ms, 1)
    else: ms = (len(d) - at) * 8 // bits
    return tags, ms, rate, bits, len(d)

def main(library, folder, songs):
    c = sqlite3.connect(library)
    if c.execute('pragma user_version').fetchone()[0] != 1140117: raise SystemExit('another version of the library')
    now = int(time.time()) - 978307200; os.makedirs(folder, exist_ok=True)
    pid = lambda: random.getrandbits(62) + 1
    def order(name):
        """Where a name stands among all others; the library sorts by these numbers."""
        key = name.casefold().encode()
        r = c.execute('select name_order from sort_map where name=?', (name,)).fetchone()
        if r: return r[0]
        below = c.execute('select max(name_order) from sort_map where sort_key<=?', (key,)).fetchone()[0] or 0
        above = c.execute('select min(name_order) from sort_map where name_order>?', (below,)).fetchone()[0] or below + (1 << 42)
        o = (below + above) // 2
        c.execute('insert into sort_map (name,name_order,name_section,sort_key) values (?,?,0,?)', (name, o, key)); return o
    def named(table, column, name, extra=()):
        r = c.execute(f'select {column}_pid from {table} where {column}=?', (name,)).fetchone()
        if r: return r[0]
        p = pid(); more = dict(extra)
        c.execute(f'insert into {table} ({column}_pid,{column},grouping_key{"".join("," + k for k in more)}) values (?,?,?{",?" * len(more)})', (p, name, name.casefold().encode(), *more.values()))
        return p
    c.execute("insert or ignore into base_location values (3840,'iTunes_Control/Music/F00')")
    c.execute("insert or ignore into location_kind values (1,'MPEG audio file')")
    for s in songs:
        tags, ms, rate, bits, size = mp3(s)
        title = tags.get('TIT2') or os.path.splitext(os.path.basename(s))[0]
        if c.execute('select 1 from item_extra where title=? and file_size=?', (title, size)).fetchone(): print('there already:', title); continue
        artist, album = tags.get('TPE1', ''), tags.get('TALB', ''); band = tags.get('TPE2') or artist
        i = pid(); name = ''.join(random.choice('ABCDEFGHIJKLMNOPQRSTUVWXYZ') for _ in range(4)) + '.mp3'
        a = named('item_artist', 'item_artist', artist, {'representative_item_pid': i}); b = named('album_artist', 'album_artist', band, {'representative_item_pid': i})
        al = named('album', 'album', album, {'album_artist_pid': b, 'representative_item_pid': i})
        o = [order(x) if x else 0 for x in (title, artist, album, band)]
        c.execute('insert into item (item_pid,media_type,title_order,item_artist_pid,item_artist_order,album_pid,album_order,album_artist_pid,album_artist_order,location_kind_id,base_location_id) values (?,8,?,?,?,?,?,?,?,1,3840)',
                  (i, o[0], a, o[1], al, o[2], b, o[3]))
        c.execute('insert into item_extra (item_pid,title,location_type,location,extension,date_created,file_size,file_type,media_kind,date_modified,total_time_ms,audio_format,sample_rate,duration,bit_rate) values (?,?,?,?,?,?,?,?,1,?,?,301,?,?,?)',
                  (i, title, 0x46494C45, name, 0x4D503320, now, size, 0x4D503320, now, float(ms), float(rate), ms * rate // 1000, bits))
        c.execute('insert into item_stats (item_pid) values (?)', (i,))
        c.execute('insert into item_search (item_pid,search_title,search_album,search_artist,search_album_artist) values (?,?,?,?,?)', (i, o[0], o[2], o[1], o[3]))
        n = (c.execute('select max(revision) from entity_revision').fetchone()[0] or 0) + 1
        c.execute('insert into entity_revision (revision,entity_pid,class) values (?,?,0)', (n, i))
        shutil.copyfile(s, os.path.join(folder, name)); print(f'{name}: {title} / {artist or "-"} / {album or "-"}, {ms // 60000}:{ms // 1000 % 60:02d}, {rate} Hz, {bits} kbit/s, {size} bytes')
    c.commit(); c.execute('pragma wal_checkpoint(TRUNCATE)'); print('check:', c.execute('pragma integrity_check').fetchone()[0]); c.close()

if __name__ == '__main__':
    if len(sys.argv) < 4: raise SystemExit(__doc__)
    main(sys.argv[1], sys.argv[2], sys.argv[3:])
