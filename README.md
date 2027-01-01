<p align="center"><img src="moto-g30-photo.png" width="420" alt="Windows 11 on the Motorola Moto G30"></p>

# Warning
I am not responsible for bricked devices, broken fastboot, wiped IMEIs, dead cpus, any random crashes, exploding batteries, dead cats or dogs, nuclear wars or you getting fired because you forgot to reflash android for the alarm. You will need some common sense and a brain to install this. If you are lacking, don't even try, or else you will end up with a Motorola branded brick.

Make sure to properly backup all of your phone's partitions before this, you WILL NEED THEM!

- Never use another phone's firmware, and never share your dumps or the `firmware` and `out` folders. They contain your IMEI data.
- Never install the original `qcremotefs7180`, `qcfirmware7180` or `qcspi7180` drivers.
- Do not connect the phone to a PC while Windows is running.
- The renamed 6115 driver packages match the drivers on my phone, but have not been installed from this repository yet.

# Status

What works?

| Part | Status | Notes |
|---|---|---|
| Display | ✅ | |
| GPU | ✅ | No GMU, so clocks must be set manually. Tray app for this is included in Releases |
| eMMC | ✅ | All partitions except userdata are read-only if `emmcgpt.sys` is in place in Windows. Still, be really careful with this! |
| microSD | ✅ | Only high-speed mode |
| USB | ✅ | |
| Charging | ✅ | Only tested with a USB-C charger. Power Delivery hub untested |
| Speaker | ✅ | Capped at -24 dB for safety |
| Wi-Fi | ✅ | Link maxed out |
| Mobile data | ✅ | |
| SMS receiving | ✅ | Needs external app, included in Releases |
| Touchscreen | ✅ | Driver not included in this repository |
| Bluetooth | ❌ | |
| Cameras | ❌ | |
| Headphone jack | ❌ | |

# Installation
The scripts are in `drivers/qualcomm-6115`, and the speaker ones in `drivers/g30amp`. Run the phone scripts in 64-bit PowerShell as administrator.

1. Get the original qc7180 drivers, version 200.0.2.0. Any other version is refused.
2. On the PC, run **`get-firmware.ps1 -Dumps <directory>`** (7-Zip required). The directory needs `modem_a.img`, `fsg_a.img`, `persist.img`, `modemst1.img`, `modemst2.img` and `fsc.img` from your own phone.
3. On the PC, run **`build.ps1 -Original <directory>`** (you will need the WDK).
4. Deploy Windows 11 to the phone's eMMC using Mass Storage Mode. This erases Android. You will have to use the userdata partition for this, as Motorola's bootloader refuses a changed GPT, which will soft-brick the phone, so resizing userdata for a dualboot is impossible.
5. Before the first start, still from the PC, prepare the deployed Windows. Without this it cannot find its own partition:
   - Build and test-sign `drivers/emmcgpt`, and copy `emmcgpt.sys` to `Windows\System32\drivers`.
   - In its offline registry, add the `emmcgpt` service (`Type` 1, `Start` 0, `ErrorControl` 1, `ImagePath` `System32\drivers\emmcgpt.sys`).
   - Put `emmcgpt` directly before `partmgr` in `UpperFilters` of the disk class `{4d36e967-e325-11ce-bfc1-08002be10318}`. A wrong entry here stops Windows from starting.
   - Turn on test mode in its boot store: **`bcdedit /store <BCD file> /set {default} testsigning on`**.
6. Start Windows on the phone. Copy the `qualcomm-6115` folder and the original drivers to it, then run **`install.ps1 -Original <directory> -EveryStart`**. This also writes the registry settings.
7. Restart. Run **`start-modem.ps1 -Data`** for cellular.
8. For speakers, build with **`build-g30spk.ps1`** on the PC, then again with **`-Quiet`**. Then run **`start-speaker.ps1`** on the phone.
9. To remove the drivers: **`install.ps1 -Undo`**. This does not remove `emmcgpt`, which Windows needs to start.

# Licences
BSD 2-Clause for this repository only. Qualcomm's drivers and Motorola's firmware are not included.
