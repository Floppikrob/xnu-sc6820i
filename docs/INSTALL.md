# Installation guide

Read the whole page before you start. Installing **erases Android and all data on the phone**.

- [What you need](#what-you-need)
- [1. Back up the phone](#1-back-up-the-phone)
- [2. Set up the working folder](#2-set-up-the-working-folder)
- [3. Build the kernel](#3-build-the-kernel)
- [4. Build the images](#4-build-the-images)
- [5. Write iOS to the phone](#5-write-ios-to-the-phone)
- [6. Create the data volume](#6-create-the-data-volume)
- [7. First start](#7-first-start)
- [Keep iOS running](#keep-ios-running)
- [Using the cable](#using-the-cable)
- [Updating the kernel](#updating-the-kernel)
- [Going back to Android](#going-back-to-android)
- [If something goes wrong](#if-something-goes-wrong)

## What you need

**Phone**

- A Samsung **GT-S7262**. No other model will work, not even similar ones such as the GT-S7260 or GT-S7270. The scripts check the partition sizes and stop if they differ.
- TWRP for the GT-S7262 in the RECOVERY partition, with root access over adb.
- A battery charged to at least 50 %.
- A copy of everything on the phone that you want to keep.

**Computer**

- Windows with [Git for Windows](https://git-scm.com) (Git Bash), Python 3.12, [GitHub CLI](https://cli.github.com) and adb.
- About 6 GB of free disk space.
- [Odin](https://en.wikipedia.org/wiki/Odin_(firmware_flashing_software)) and Samsung's stock firmware for your phone, as a safety net.
- A GitHub account. The kernel is built on GitHub's macOS machines, so you do not need a Mac.

Run all commands in **Git Bash**. First set these for the session, with your own values:

```bash
export MSYS_NO_PATHCONV=1                  # keeps Git Bash from changing paths on the phone
export ADB=/c/path/to/adb.exe              # not needed if adb is in your PATH
export PYTHON=/c/path/to/python.exe        # not needed if "python" starts Python 3
export GH_REPO=yourname/xnu-sc6820i        # your fork
```

## 1. Back up the phone

Start TWRP: with the phone off, hold **Volume Up + Home + Power**. If you have to install TWRP first, do that now.

Copy the three partitions to the computer:

```bash
mkdir -p star/backup && cd star
adb pull /dev/block/mmcblk0p5 backup/kernel.img      # KERNEL, 10 MB
adb pull /dev/block/mmcblk0p6 backup/recovery.img    # RECOVERY (TWRP), 10 MB
adb shell umount /system
adb pull /dev/block/mmcblk0p9 backup/system.img      # system, 898 MB
```

`umount` may report that `/system` is not mounted. That is fine.

Check that the copies are good. The sums from the phone and from the computer must match:

```bash
adb shell busybox md5sum /dev/block/mmcblk0p5 /dev/block/mmcblk0p6 /dev/block/mmcblk0p9
md5sum backup/*.img
gzip -1 -k backup/system.img
```

Keep these files. They are your way back to Android, and later steps refuse to run without them. **Never publish them.**

> [!CAUTION]
> Never write to the boot loader, EFS or modem partitions. Nothing in this project does. EFS holds data that belongs to your phone only and cannot be downloaded again.

## 2. Set up the working folder

Fork this repository on GitHub, then clone your fork into a folder named exactly `repo`:

```bash
git clone https://github.com/$GH_REPO repo
bash repo/workspace/setup.sh
```

The script copies the tools next to `repo`, creates a Python environment and prepares an empty data volume. It ends with `READY in …`. All further commands are run from this folder (`star`).

## 3. Build the kernel

In your fork on GitHub, open the **Actions** tab once and allow workflows. Then start a build:

```bash
gh workflow run build.yml -R $GH_REPO
gh run list -R $GH_REPO -w build.yml -L 1      # shows the run's number
```

When it has finished, download the result. A build usually takes 2 to 15 minutes.

```bash
ID=12345678901                                 # the run's number
gh run download $ID -R $GH_REPO -n build-log -D logs/$ID/build-log
cp logs/$ID/build-log/xnu-src/BUILD/obj/RELEASE_ARM_SC6820I/mach_kernel{,.sys} kernel/
cp logs/$ID/build-log/rootfs.img kernel/
```

Optional but recommended: test the kernel in the simulator, which also runs on GitHub. The log should contain `ALL CHECKS PASSED`, `ALL WRITE CHECKS PASSED`, `ALL LAUNCHD CHECKS PASSED` and `FSCK OK`.

```bash
gh workflow run sim.yml -R $GH_REPO -f run=$ID -f seconds=60 -f raw=2
```

## 4. Build the images

Download the full iOS 6.1.6 update for the iPhone 3GS from Apple's server (794,163,327 bytes) and check it:

```bash
curl -L -o ios6/ota/ios616_3gs.zip "http://appldnld.apple.com/iOS6.1/091-3486.20140221.Poy65/com_apple_MobileAsset_SoftwareUpdate/903b149c839c0650fd072d47c52599a52cbdd292.zip"
sha1sum ios6/ota/ios616_3gs.zip                # 3fcaaa72e8a5b6fc877835bf204321daa63378c9
```

Extract the shared cache and build both images:

```bash
venv/Scripts/python.exe -I ios6/extract.py
bash stage1/build_images.sh $ID
```

The end of the output should look like this:

```
same as Apple 10052 links 39 folders 2722 free MB 170
VOLUME OK
IMAGES READY kernel … volume …
```

You now have `loader/ios_kernel.img` and `ios6/ios_system.img`. Nothing has been written to the phone yet.

## 5. Write iOS to the phone

> [!WARNING]
> This step removes Android from the phone.

Start TWRP and connect the cable. First run the check, which writes nothing:

```bash
bash stage1/swap_system.sh check               # must end with: CHECK OK, nothing written
```

Then write iOS:

```bash
bash stage1/swap_system.sh ios                 # must end with: ALL VERIFIED OK
```

The script writes the `system` partition, reads it back and compares it. Only if that matches does it write the kernel. If it stops with an error, TWRP is still there. Do not restart the phone; solve the problem first.

## 6. Create the data volume

> [!WARNING]
> This step erases `userdata`: apps, photos and everything else in the phone's internal storage.

Stay in TWRP and do this after step 5, because step 5 uses the old data partition for temporary files.

```bash
bash stage1/data_volume.sh check               # must end with: CHECK OK, nothing written
bash stage1/data_volume.sh write               # must end with: DATA VOLUME WRITTEN
```

## 7. First start

```bash
adb reboot
```

You will see kernel text, then the Apple logo, then the iOS setup screen. The first start takes several minutes because iOS creates its databases. Later starts are faster.

A freshly built system has a screen, touch and Apple's basic apps. Wi-Fi, Bluetooth, camera, video and OpenGL need further files, most of which come from your own backup. They are described in [Optional parts](COMPONENTS.md).

## Keep iOS running

The kernel still behaves like a development build. After about 7 minutes it ends iOS and restarts into TWRP so that logs can be read. While you are using the phone it adds a minute at a time, up to 25 times.

To keep iOS running longer, set the number of seconds from the root shell after each start:

```bash
venv/Scripts/python.exe repo/tools/phone.py sh "sysctl -w kern.stay=36000"     # 10 hours
venv/Scripts/python.exe repo/tools/phone.py sh "sysctl -w kern.stay=1"         # end now and go to TWRP
```

## Using the cable

Under iOS the phone identifies itself as an iPhone 3GS. `phone.py` uses a separate channel on the same cable:

```bash
P="venv/Scripts/python.exe repo/tools/phone.py"
$P wait                                        # until the phone answers
$P sh "uptime"                                 # run a command as root
$P put local.file /private/var/tmp/file        # copy to the phone
$P get /private/var/tmp/file local.file        # copy from the phone
```

`sh`, `put` and `get` need the shell service `star.cable.shell` and Bash on the phone. See [Adding files](COMPONENTS.md#adding-files-to-the-system-volume).

> [!CAUTION]
> This gives **root access without a password** to any computer the phone is connected to. Do not install the service on a phone with private data.

## Updating the kernel

You do not have to write the iOS volume again. Build a new kernel as in step 3, start TWRP, and run:

```bash
bash stage1/again.sh 2 $ID                     # 2 = any new number, used for the log folder
```

This writes only the KERNEL partition, starts iOS, waits until the phone is back in TWRP and saves the log in `logs/phone/`.

To change the kernel itself, edit the patches in your fork or work on an unpacked source tree with `mkpatch.sh`. It expects the original tree with patches 0001–0004 in `xnu/base4` and your version in `xnu/work`.

## Going back to Android

In both cases Android starts with an empty data partition.

**With Odin (recommended):** write Samsung's stock firmware for your phone in download mode (**Volume Down + Home + Power**).

**From your backup:** `swap_system.sh android` writes your saved `system` and KERNEL back. This way is **untested**. It needs a data partition that TWRP can mount, so first use *Wipe → Format Data* in TWRP, then run:

```bash
bash stage1/swap_system.sh android
```

## If something goes wrong

| Problem | What to do |
|---|---|
| The phone hangs or restarts | Take the battery out for a moment, then start TWRP with **Volume Up + Home + Power** |
| You want to know why it stopped | In TWRP, run `bash stage1/get_log.sh`. The kernel's log is saved as `logs/phone/start1.txt` |
| A script prints `STOP: …` | Nothing further was written. The text names the check that failed |
| `not in TWRP` | Start TWRP and check that `adb devices` lists the phone |
| `phone.py` cannot find the phone | Wait up to 90 seconds after the start, or plug the cable in again |
| Neither iOS nor TWRP starts | Use Odin with the stock firmware in download mode |
| The battery is low | Charge in TWRP. The kernel has no charger driver yet |

The log can contain network names and messages from your apps. Look through it before you share it.
