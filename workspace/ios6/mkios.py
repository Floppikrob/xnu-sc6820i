# Makes ios6/ios.img from Apple's update file and our own first program. Usage: mkios.py <launchd built by us>
import sys, zipfile, re, os
from pathlib import Path
H = Path(__file__).resolve().parent; sys.path.insert(0, str(H.parent/'repo/tools')); import mkhfs; sys.path.insert(0, str(H)); import bom
PRE = 'AssetData/payload/replace/'
KEEP = re.compile(r'(bin|sbin|usr/(bin|sbin|libexec|lib)|private/etc|System/Library/(LaunchDaemons|SystemConfiguration|Sandbox|KerberosPlugins)|usr/share/(icu|zoneinfo|misc|locale))/|'
                  r'System/Library/CoreServices/[^/]+\.plist$|System/Library/Caches/com\.apple\.dyld/dyld_shared_cache_armv7$')
# Left out: what this phone cannot use (Siri data, firmware, other languages, Chinese and Japanese dictionaries and fonts)
DROP = re.compile(r'private/var/mobile/Library/PreinstalledAssets/|usr/standalone/|usr/share/(mecabra|tokenizer)/|System/Library/PrivateFrameworks/(VoiceServices|SportsWorkout|CoreHandwriting|AirPortAssistant)\.framework/.+/|'
                  r'System/Library/(LinguisticData|Carrier Bundles|ScreenReader)/|System/Library/Fonts/Cache/Hiragino|'
                  r'System/Library/TextInput/TextInput_(?!en|ru|emoji|intl)[A-Za-z_]+\.bundle/|(.*/)?(?!en|English|ru\.|Russian|Base)[A-Za-z_-]+\.lproj/')
z = zipfile.ZipFile(H/'ota/ios616_3gs.zip'); v = mkhfs.Volume('StarIOS', int(sys.argv[2]) if len(sys.argv) > 2 else 4); own = Path(sys.argv[1]).read_bytes()
assert own[:4] == b'\xce\xfa\xed\xfe'
n = 0; cache = H/'files/System_Library_Caches_com.apple.dyld_dyld_shared_cache_armv7'
B = bom.read(z.read('AssetData/post.bom')); Z = {i.filename[len(PRE):]: i for i in z.infolist() if i.filename.startswith(PRE)}
def own_it(path, i): v.owner[i] = B[path][2:4]
for path in sorted(B):              # folders and links with Apple's modes and owners; links are not in the archive itself
    t, mode, u, g, size, target = B[path]
    if t == 1 or path in ('', 'dev', '.Trashes') or DROP.match(path + '/x' if t == 2 else path): continue
    if t == 2: own_it(path, v.mkdir(path, mode))
    else: v.link(path, target); own_it(path, v.next - 1)
for i in z.infolist():
    p = i.filename[len(PRE):]
    if not i.filename.startswith(PRE) or DROP.match(p) or p == '': continue
    if p.endswith('/'): continue
    src = p; mode = B[p][1]
    if p == 'sbin/launchd': p = 'sbin/launchd.apple'
    if p.startswith('System/Library/LaunchDaemons/') and p.split('/')[-1] not in ('com.apple.notifyd.plist', 'com.apple.syslogd.plist', 'com.apple.configd.plist', 'com.apple.powerd.plist', 'com.apple.UserEventAgent-System.plist', 'com.apple.mobile.keybagd.plist', 'com.apple.securityd.plist', 'com.apple.mobile.installd.plist', 'com.apple.lsd.plist', 'com.apple.distnoted.xpc.daemon.plist', 'com.apple.xpcd.plist', 'com.apple.mDNSResponder.plist', 'com.apple.mDNSResponderHelper.plist', 'com.apple.tccd.plist', 'com.apple.accountsd.plist', 'com.apple.managedconfiguration.profiled.plist', 'com.apple.MobileFileIntegrity.plist', 'com.apple.mobile.lockdown.plist', 'com.apple.aggregated.plist', 'com.apple.SCHelper-embedded.plist', 'com.apple.backboardd.plist', 'com.apple.SpringBoard.plist', 'com.apple.UIKit.pasteboardd.plist', 'com.apple.mediaserverd.plist', 'com.apple.assetsd.plist', 'com.apple.calaccessd.plist', 'com.apple.mediaremoted.plist', 'com.apple.vibrationmanagerd.plist'): p = p.replace('LaunchDaemons', 'LaunchDaemons.apple')     # started later, a few at a time
    if p in ('usr/libexec/cc_fips_test', 'usr/libexec/FinishRestoreFromBackup', 'private/etc/fstab'): continue   # launchctl halts the phone when the first two fail
    if p.endswith('dyld_shared_cache_armv7'):
        assert cache.stat().st_size == i.file_size; d = (str(cache), i.file_size)
    elif i.file_size > 65536: d = (lambda i=i: z.read(i), i.file_size)
    else: d = z.read(i)
    if p.endswith(('LaunchDaemons/com.apple.backboardd.plist', 'LaunchDaemons/com.apple.SpringBoard.plist')):         # no accelerator: Core Animation draws with the processor
        import plistlib
        q = plistlib.loads(d); q.setdefault('EnvironmentVariables', {}).update(CA_NO_ACCEL='1', CA_ENABLE_OGL='0'); d = plistlib.dumps(q)
    v.add(p, d, mode); own_it(src, v.next - 1); n += 1
v.add('sbin/launchd', own, 0o755)
for d in ('dev', 'private/var/root', 'private/var/db/launchd.db/com.apple.launchd', 'private/var/logs/CrashReporter', 'private/var/keybags', 'private/var/preferences/SystemConfiguration', 'private/var/log/DiagnosticMessages', 'private/var/log/asl', 'private/var/run', 'private/var/tmp'): v.mkdir(d)
v.add('private/etc/motd', b'Hello from the iOS volume\n')
v.add('private/etc/starplus.run', b'/sbin/mount\n@3\n=/sbin/launchd.apple\n')
v.add('private/etc/starplus.service', b'@5\n/bin/launchctl list\n@25\n/bin/launchctl list\n@120\n/bin/launchctl list\n')
# Our drawing program is not started here any more: it held the screen that SpringBoard needs.
if (H/'files/test_write').exists(): v.add('test/write', (H/'files/test_write').read_bytes(), 0o755); v.add('test/old', b'OLD old file\n'); v.add('test/gone', b'to be deleted\n')   # our own write test, optional
size = v.write(H/(sys.argv[3] if len(sys.argv) > 3 else 'ios.img')); print(n, 'files from Apple, volume', size, 'bytes')
