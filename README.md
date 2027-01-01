<p align="center"><img src="moto-g30-photo.png" width="420" alt="Windows 11 on the Motorola Moto G30"></p>

# Warning
I am not responsible for bricked devices, broken fastboot, wiped IMEIs, dead cpus, any random crashes, exploding batteries, dead cats or dogs, nuclear wars or you getting fired because you forgot to reflash android for the alarm. You will need some common sense and a brain to install this. If you are lacking, don't even try, or else you will end up with a Motorola branded brick.

Make sure to properly backup all of your phone's partitions before this, you WILL NEED THEM! And if you delete a partition you're not supposed to and you don't have a backup, YOU CAN LOSE MODEM, WIFI AND CELLULAR FUNCTIONALITY COMPLETELY!

- DO NOT USE ANOTHER PHONE'S FIRMWARE, and NEVER share your MODEMST1.img and MODEMST2.img partitions or the `firmware` and `out` folders. THEY CONTAIN YOUR IMEI!!!!!.

# Status

What works?

| Part | Status | Notes |
|---|---|---|
| Display | ✅ | |
| GPU | ✅ | No GMU, so clocks must be set manually. Tray app for this is included in Releases |
| eMMC | ✅ | All partitions except userdata are read-only if `emmcgpt.sys` is in Windows. Still, be really careful with this, if the driver ever fails and you format the wrong partition, you can brick the phone! |
| microSD | ✅ | Limited to high-speed mode |
| USB | ✅ | |
| Charging | ✅ | Only tested with USB-C charger, charging from a PC untested, Power Delivery hub also untested |
| Speaker | ✅ | Capped at -24 dB for safety |
| Wi-Fi | ✅ | Link maxed out at around 400Mbps |
| Mobile data | ✅ | |
| SMS receiving | ✅ | Needs external app, included in Releases |
| Touchscreen | ✅ | |
| Bluetooth | ❌ | |
| Cameras | ❌ | |
| Headphone jack | ❌ | |

# Installation
Scripts are in `drivers/qualcomm-6115`, and the speaker ones are in `drivers/g30amp`. Run the scripts in PowerShell as admin.

1. Get the original qc7180 drivers, strictly version 200.0.2.0. DO NOT INSTALL THESE AS-IS, THEY WON'T WORK AND THEY MIGHT BE DANGEROUS!
2. On the PC, run **`get-firmware.ps1 -Dumps <directory>`** (7-Zip required). The directory needs `modem_a.img`, `fsg_a.img`, `persist.img`, `modemst1.img`, `modemst2.img`, `super.img` and `fsc.img` from your own phone. If you do not know how to pull these partitions from the phone, the easiest way is using TWRP and adb, directly to your PC. I strongly recommend dumping every partition, not just these ones, and keeping them safe if anything does go wrong.
3. On the PC, run **`build.ps1 -Original <directory>`** (you will need WDK).
4. Deploy Windows 11 to the phone's eMMC using Mass Storage Mode. THIS WILL ERASE ANDROID. You will have to use the entire userdata partition for this, as the bootloader refuses a changed GPT, which soft-bricks the phone, so resizing userdata for a dualboot is impossible.

   For this, you will also need to format userdata as NTFS. You can do this any way you want, but UEFI should expose it in a way you can format it through diskpart, using the format command. **DO NOT USE CLEAN NOR CONVERT COMMANDS! THEY CAN HARD BRICK YOUR PHONE!** After formatting it, if Windows shows up the drive as a normal removable media under the name of "Qualcomm MMC Storage USB Device", deploy your Windows ISO's install.wim onto that drive using DISM. MAKE SURE YOU USE AN ARM64 IMAGE OF WINDOWS! ONLY 23H2 AND LOWER IS SUPPORTED! THE SNAPDRAGON 662'S CORES LACK ARMv8.1 INSTRUCTIONS THAT 24H2 NEEDS! (You can download an ISO through UUPDump.)

   After deploying, use bcdboot to create boot files within the same partition, assuming your eMMC letter is X; `bcdboot X:\Windows /s X: /f UEFI /nofirmwaresync`, then `bcdedit /store X:\EFI\Microsoft\Boot\BCD /set "{bootmgr}" device boot`, `bcdedit /store X:\EFI\Microsoft\Boot\BCD /set "{default}" device boot`, `bcdedit /store X:\EFI\Microsoft\Boot\BCD /set "{default}" osdevice boot`.
5. Before the first start, still from the PC, prepare the deployed Windows, or else it cannot find its own partition, since userdata has a unique partition type Windows can't recognize:
   - Build and test-sign `drivers/emmcgpt`, and copy `emmcgpt.sys` to `Windows\System32\drivers`.
   - In its offline registry, add the `emmcgpt` service (`Type` 1, `Start` 0, `ErrorControl` 1, `ImagePath` `System32\drivers\emmcgpt.sys`).
   - Put `emmcgpt` directly before `partmgr` in `UpperFilters` of the disk class `{4d36e967-e325-11ce-bfc1-08002be10318}`. A wrong entry here stops Windows from starting.
   - Turn on test mode in its boot store: **`bcdedit /store <BCD file> /set "{default}" testsigning on`**.
6. Start Windows on the phone. Copy the `qualcomm-6115` folder and the original drivers to it, then run **`install.ps1 -Original <directory> -EveryStart`**. This also writes the registry settings.
7. On the PC, in `drivers/nt36525`, run `get-touch-firmware.ps1 -Super <path to super.img>`.
8. On the PC, run `build-nt36525.ps1`. It will build the touch and SPI drivers.
9. Copy the `nt36525` folder to the phone and run `install-touch.ps1` as administrator.
10. Restart. Run **`start-modem.ps1 -Data`** for cellular.
11. For speakers, build with **`build-g30spk.ps1`** on the PC, then again with **`-Quiet`**. Then run **`start-speaker.ps1`** on the phone.
12. To remove touch, run `install-touch.ps1 -Undo` before `install.ps1 -Undo`.
13. To remove the drivers: **`install.ps1 -Undo`**. This does not remove `emmcgpt`, which Windows needs to start.

# Licences
BSD 2-Clause, except `drivers/nt36525`, which is MIT and based on [nt36675_win](https://github.com/woa-miatoll/nt36675_win)
