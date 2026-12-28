# Checks Apple's update file and takes the shared cache out of it. Usage: extract.py   (needs ios6/ota/ios616_3gs.zip)
import shutil, zipfile
from pathlib import Path
H = Path(__file__).resolve().parent; P = 'AssetData/payload/replace/'
z = zipfile.ZipFile(H/'ota/ios616_3gs.zip')
assert b'10B500' in z.read(P + 'System/Library/CoreServices/SystemVersion.plist'), 'not iOS 6.1.6 (10B500)'
n = P + 'System/Library/Caches/com.apple.dyld/dyld_shared_cache_armv7'; t = H/'files/System_Library_Caches_com.apple.dyld_dyld_shared_cache_armv7'
t.parent.mkdir(exist_ok=True)
with z.open(n) as a, open(t, 'wb') as b: shutil.copyfileobj(a, b, 1 << 20)
assert t.stat().st_size == z.getinfo(n).file_size; print('shared cache', t.stat().st_size, 'bytes')
