# iOS 6 on the Samsung Galaxy Star Plus (GT-S7262)

This project boots **iOS 6.1.6** on a Samsung Galaxy Star Plus, a 2013 Android phone. It is not an emulator or a theme. A loader written for this phone starts Apple's open-source XNU kernel, ported to the phone's Spreadtrum SC6820i chip with new drivers. The kernel then runs Apple's own iOS programs from the phone's flash memory; only a few of them needed small patches.

| | |
|---|---|
| **Phone** | Samsung GT-S7262, board `logan2g` |
| **Chip** | Spreadtrum SC6820i: one Cortex-A5 core at 1 GHz, Mali-400 GPU |
| **Memory** | 512 MB RAM (400 MB for iOS), 4 GB flash |
| **Screen** | 480×800; iOS draws 320×480 and the picture is stretched to the whole panel |
| **Kernel** | [darwin-on-arm/xnu](https://github.com/darwin-on-arm/xnu) plus the patches in this repository |
| **System** | iOS 6.1.6 (10B500), the iPhone 3GS build |

> [!WARNING]
> This is an experiment on real hardware. Installing it **erases Android and everything stored on the phone**, and a mistake can leave you with a phone that does not start. It has been installed on exactly one phone. The phone **cannot make calls or use mobile data** under iOS. Do not use a phone you need.

> [!IMPORTANT]
> There is nothing here to download and flash. The repository contains no iOS files, no Samsung firmware and no ready-made images. You build everything yourself from Apple's update file and from a backup of your own phone.

## What works

Last updated: 28 December 2026, build 112.

| Part | Status | Notes |
|---|---|---|
| Boot, home screen, Settings, Apple's apps | ✅ Works | Setup completes; the system lives in flash, not in a RAM disk |
| Screen and brightness | ✅ Works | Full panel |
| Touch | ✅ Works | The driver reports two fingers; pinch gestures have not been tested properly |
| Interface graphics on the Mali-400 | ✅ Works | About 60 fps measured when turning home screen pages |
| OpenGL ES in apps | 🟡 Works, slow | Apple Maps, Google and Cut the Rope draw correctly. Before build 112: about 19 fps in Maps, 30–38 fps in the game |
| Loudspeaker, music, ringtones | ✅ Works | |
| Microphone | ✅ Works | |
| Wi-Fi | ✅ Works | WPA/WPA2. After a failed attempt to join, it may need to be switched off and on |
| Bluetooth audio | ✅ Works | Music on wireless headphones. No headset microphone |
| Video playback (H.264) | 🟡 Works | Decoded by the CPU, so long or high-resolution videos stutter |
| Camera: photos | 🟡 Works | 640×480 |
| Camera: video with sound | 🟡 Works | About 10–15 fps |
| Tilt sensor, screen rotation | ✅ Works | |
| SD card | ✅ Works | FAT only, no exFAT. Removing the card while iOS runs has not been tested |
| USB | ✅ Works | The computer sees an iPhone 3GS. Music import works, and there is a root shell over the cable |
| Cydia and Substrate tweaks | ✅ Works | |
| Third-party apps | 🟡 Many work | They must support iOS 6 and armv7 |
| Battery level | ✅ Works | |
| Charging | 🟡 Limited | There is no charger driver yet. Charge in TWRP if the battery runs low |
| Power off from iOS | 🧪 Untested | New in build 111 |
| Headphone jack | 🧪 Untested | There is code for it in the sound driver |
| GPS | ❌ Not yet | Planned |
| Apple ID, iMessage, App Store sign-in | ❌ Not working | The device is not activated with Apple |
| Calls, SMS, mobile data | ❌ Not planned | The modem runs as a second system on the same processor |

## Installation

The scripts are written for **Windows with Git Bash**. In short:

1. Install TWRP on the phone and back up its partitions.
2. Fork this repository and let GitHub Actions build the kernel.
3. Download Apple's iOS 6.1.6 update file for the iPhone 3GS.
4. Build the two images: the kernel and the iOS volume.
5. Write them to the phone, then create an empty data volume.
6. Add the optional parts, such as Wi-Fi firmware, OpenGL and video.

**➡️ [Full installation guide](docs/INSTALL.md)**, including how to go back to Android<br>
**➡️ [Optional parts](docs/COMPONENTS.md)**: what Wi-Fi, Bluetooth, camera, video, OpenGL and the SD card need

Steps 2 to 4 were repeated in an empty folder with build 112. They produced the same kernel image, byte for byte, that runs on the phone. The writing steps have only ever been used on the author's phone.

## How it works

```
Samsung's boot loader        untouched
  └─ loader/                 sits in the KERNEL partition, sets up memory and screen
      └─ XNU                 Apple's kernel + patches/, with drivers for this phone
          └─ rootfs/init.c   first program: moves /var to the data partition, lays out added files
              └─ launchd     Apple's own, and from here on it is iOS
```

- **Drivers** for flash, screen, GPU, touch, sound, Wi-Fi, Bluetooth, camera, USB, sensors and SD card are part of `patches/0005-ram-disk-boot.patch`. Each one offers iOS the same interface as the iPhone's own driver.
- **Drawing:** iOS 6 for the 3GS expects a PowerVR GPU. Interface drawing is redirected to the Mali by a small patch to the shared cache. OpenGL ES apps go through a layer in `workspace/gl/` that connects iOS to the phone's own Mali library.
- **Partitions:** only KERNEL (p5), `system` (p9) and `userdata` (p12) are written. The boot loader, EFS, modem and recovery stay as they are, so TWRP is always there as a way back.

## Repository layout

| Folder | Contents |
|---|---|
| `patches/` | All changes to XNU, applied in name order |
| `loader/` | The loader that starts XNU |
| `rootfs/` | The first program that runs, before Apple's launchd |
| `workspace/` | Everything for building the images, writing them to the phone, and the user-space parts |
| `tools/` | HFS+ volume builder, log reader, music import, and `phone.py` (shell and file transfer over the cable) |
| `sim/`, `ktest/` | Tests that run in QEMU on GitHub, never on the phone |
| `hwtest/`, `emmctest/`, `ext4test/`, `touchtest/`, `uitest/` | Early bare-metal tests and driver tests |
| `docs/` | Installation guide and optional parts |

## Known problems

- iOS returns to TWRP by itself after a while. This is a development feature, and [you can postpone it](docs/INSTALL.md#keep-ios-running).
- With many apps open the phone can run out of memory.
- Maps and 3D games are slower than on a real iPhone.
- The system volume has little free space, because it has to fit into Android's old `system` partition.

## Credits and licences

- [darwin-on-arm](https://github.com/darwin-on-arm/xnu), for the ARM port of XNU that this work is based on.
- Apple's XNU and msdosfs sources, under the Apple Public Source License. The patches to those files are under the same licence.
- [Lima](https://gitlab.freedesktop.org/lima) (MIT), for its description of the Mali-400.
- Samsung's published GPL kernel sources for the GT-S7262, used as documentation for the hardware.
- [libavc](https://android.googlesource.com/platform/external/libavc/) from the Android Open Source Project (Apache 2.0), which the video plugins are built on.

This project is not connected to or endorsed by Apple or Samsung. iOS, iPhone and Galaxy are trademarks of their owners. Please do not open pull requests or issues that contain firmware, partition dumps or Apple's files.
