# Optional parts

The images from the [installation guide](INSTALL.md) contain Apple's system and our kernel. Many functions also need files that cannot be published here because they belong to Samsung, Broadcom, ARM or Apple. You take them from **your own backup**.

There is no single script that installs all of this. The parts were developed one after the other on a running phone. This page lists what each one needs, and says so where a step is not automated.

All commands are run in Git Bash from the working folder (`star`), with `MSYS_NO_PATHCONV=1` set.

| Part | Needs | Automated |
|---|---|---|
| [Adding files](#adding-files-to-the-system-volume) | – | Yes |
| [Cable shell](#cable-shell) | Bash | Yes |
| [Wi-Fi](#wi-fi) | Broadcom firmware from your backup | Partly |
| [Faster drawing on the Mali](#faster-drawing-on-the-mali) | Shared cache from step 4 | Yes |
| [OpenGL ES for apps](#opengl-es-for-apps) | Mali library from your backup, Substrate | Partly |
| [Video playback and recording](#video-playback-and-recording) | libavc sources | Partly |
| [Camera](#camera) | Sensor tables from your backup | No |
| [Bluetooth](#bluetooth) | Broadcom firmware, two patched programs | No |
| [SD card](#sd-card) | – | Partly |
| [Tweaks](#tweaks) | Substrate | Partly |
| [Apple's other services](#apples-other-services) | – | No |

## Adding files to the system volume

Files are attached to our first program as a pack. At the next start they are laid out in the system volume, once. The number must be **higher** than that of any earlier pack.

Put the files into a folder that mirrors the phone, for example `pack/usr/local/share/firmware/…`, then:

```bash
cp logs/$ID/build-log/testroot/sbin/launchd packages/launchd
venv/Scripts/python.exe repo/tools/pack.py packages/launchd pack 1
```

Start TWRP and install it:

```bash
INIT=packages/launchd bash stage1/new_init.sh pack1 check
INIT=packages/launchd bash stage1/new_init.sh pack1 write
```

Debian packages for iOS, such as Cydia and its dependencies, can be installed the same way. Put the `.deb` files into `packages/debs`. `packages/make.py` unpacks them, writes the dpkg database and enables several of Apple's services that a fresh volume leaves out. It uses pack number 616.

```bash
venv/Scripts/python.exe packages/make.py packages/debs logs/$ID/build-log/testroot/sbin/launchd packages/launchd
```

Once the [cable shell](#cable-shell) runs, single files are easier to copy with `phone.py put`.

## Cable shell

Copy `packages/star.cable.shell.plist` to `/System/Library/LaunchDaemons/`. It needs `/bin/bash`, which comes with Cydia's packages. Read the [warning about root access](INSTALL.md#using-the-cable) first.

## Wi-Fi

Extract the firmware from your backup. It ends up in `logs/fw/`:

```bash
venv/Scripts/python.exe -I logs/ext4get.py
```

| File from the backup | Place on the phone |
|---|---|
| `/etc/wifi/bcmdhd_sta.bin` | `/usr/local/share/firmware/bcm4330.bin` |
| `/etc/wifi/nvram_net.txt` | `/usr/local/share/firmware/bcm4330.txt` |

The kernel log then shows the chip starting. Apple's `wifid` also filters out networks by signal strength on a different scale, so on the author's phone one branch in it had to be patched before networks appeared in the list. In `wifid` of build 10B500 this is the `bge` at `0x14bc8`, changed to an unconditional branch. This step has no script.

## Faster drawing on the Mali

These patches change a few pages of the shared cache. Each folder holds the source of one set:

| Set | Effect |
|---|---|
| `fast` | Interface drawing on the Mali, faster fallback code for the CPU |
| `fast_video` | Videos also play in portrait |
| `fast_cam` | Faster colour conversion for the camera picture |
| `space` | Shows the real free space, without the 200 MB that iOS holds back |

Build them in this order:

```bash
for s in fast fast_video fast_cam space; do venv/Scripts/python.exe $s/patch.py; done
```

Then, in TWRP, for each set:

```bash
SET=fast bash stage1/fast_cache.sh check
SET=fast bash stage1/fast_cache.sh write        # "undo" puts the old pages back
```

`fast` needs a kernel from this repository. Undo it before you go back to a much older kernel.

## OpenGL ES for apps

iOS 6 for the 3GS only has a driver for Apple's PowerVR GPU. `gl/` connects OpenGL ES apps to the Mali library from your own phone.

```bash
venv/Scripts/python.exe -I logs/ext4get.py 'libMali\.so$'
venv/Scripts/python.exe -I gl/convert.py logs/fw/lib/libMali.so gl/sc6820i_mali.dylib gl/mali_table.h
venv/Scripts/python.exe gl/build.py eagl shim.c eagl.c pvrtc.c
```

| File | Place on the phone |
|---|---|
| `gl/sc6820i_mali.dylib` | `/usr/lib/sc6820i_mali.dylib` |
| `video/eagl.dylib` | `/Library/MobileSubstrate/DynamicLibraries/sc6820i_gl.dylib` |
| `gl/uikit.plist` | `/Library/MobileSubstrate/DynamicLibraries/sc6820i_gl.plist` |

The layer is active in all third-party apps and in Apple Maps. Each app writes its messages to `Library/Caches/gl.txt` in its own folder. Create the empty file `/private/var/mobile/gl.wait` to switch off the newer, faster way of showing pictures.

The converted library contains ARM's code. **Do not share it.**

## Video playback and recording

iOS 6 expects Apple's video chip. Two plugins built on Android's libavc take its place. Put libavc 1.11.1 into the folder `libavc-1.11.1`, then:

```bash
cd video
../venv/Scripts/python.exe build.py             # decoder
bash make_enc.sh                                # encoder, see below
cd ..
```

- `video/patch_avc.py` applies our changes to libavc's encoder. Run it once before you build the encoder.
- `video/mkdylib.py` turns a finished `.elf` file into an iOS library. `video/make_enc.sh` shows how it is called.
- The plugins belong in `/System/Library/VideoDecoders/H264H4.videodecoder` and `/System/Library/VideoEncoders/H264H4.videoencoder`.

## Camera

The driver reads the register tables of the Hynix Hi255 sensor from `/usr/local/share/firmware/hi255.bin`. They have to be extracted from Samsung's camera library in your backup, which is manual work. The file holds four tables: start-up, 640×480, 1600×1200, and steady frame rate for video. Each table is a 16-bit little-endian count followed by pairs of register and value bytes. `logs/camera_table.py` writes this format.

Saving photos also needs two small changes in the shared cache that select software JPEG encoding, and camera settings for the phone's device model. These steps have no script.

## Bluetooth

The driver provides the serial port and control lines that Apple's `BTServer` and `BlueTool` expect. They need:

- the Broadcom firmware `/bin/bcm4330.hcd` from your backup, placed in `/etc/bluetool` with matching start scripts and loaded at 1,500,000 baud;
- one patched byte in `BTServer`, which otherwise loops forever because this phone's clock runs at a ratio of 1:1;
- one patched byte in the `VirtualAudio` plugin, so that music is sent to the headphones.

These steps have no script.

## SD card

The driver and FAT support are part of the kernel. A small service mounts the card at `/private/var/mobile/Media/SDCARD`:

```bash
bash sdtool/build.sh um
```

| File | Place on the phone |
|---|---|
| `sd/sdcardd.sh` | `/usr/libexec/sdcardd` |
| `sd/com.sc6820i.sdcard.plist` | `/System/Library/LaunchDaemons/` |
| `video/um.dylib` | `/usr/lib/sc6820i_um.dylib` |

A card with file system errors is mounted read-only.

## Tweaks

Substrate tweaks are loaded through `/etc/launchd.conf`:

```
setenv DYLD_INSERT_LIBRARIES /Library/MobileSubstrate/MobileSubstrate.dylib
```

If iOS no longer starts, remove this file.

| Source | Purpose |
|---|---|
| `sdtool/nc.c` | Gives apps `/dev/null` as output. Without it, some apps close immediately |
| `gl/about.c` | Fills in the model name and modem version in *Settings → General → About* |

`gl/about.c` can also show the phone's IMEI, which it reads from a local text file. It only displays the number and does not change anything in the modem.

## Apple's other services

A fresh volume starts only some of Apple's background services. The others are in `/System/Library/LaunchDaemons.apple`. Copy a service's file to `/System/Library/LaunchDaemons` and restart to enable it. If an app closes as soon as it opens, a missing service is a common cause.
