# TungSign

**Sign documents on your Palm.** TungSign turns a Palm OS 5 handheld into a signature pad for your Windows PC:
sign with the stylus, press **Send**, and the PC saves a smooth, transparent PNG and puts it on the clipboard,
ready to paste into Word, a PDF editor or an image.

<table><tr><td align="center"><img src="docs/sign.jpg" width="140" alt="Sign"><br><sub>Sign</sub></td><td align="center"><img src="docs/send.jpg" width="140" alt="Send"><br><sub>Send</sub></td><td align="center"><img src="docs/saved.jpg" width="140" alt="Saved on the PC"><br><sub>Saved on the PC</sub></td><td align="center"><img src="docs/pen.jpg" width="140" alt="Pen"><br><sub>Pen</sub></td><td align="center"><img src="docs/landscape.jpg" width="140" alt="Landscape"><br><sub>Landscape</sub></td></tr></table>

* Pen width (fine / medium / bold), blue or black ink, optional signature line
* Undo, Clear; 5-way: left = undo, center = send
* Smoothing on the PC (spline through the pen points, speed-dependent width)
* Portrait and landscape (rotate button)
* Assign TungSign to a hardware button for one-press signing

`config.json`: `folder` (where PNGs go, default `Pictures\TungSign`), `clipboard` (`true`/`false`), `bt_port`.

## What you need

* A **high-density Palm OS 5** handheld. Developed and tested on a **Tungsten T3**
  (portrait, landscape and the slider are supported); other 320x320 / 320x480 Palm OS 5 devices should work.
* The **USB cradle or HotSync cable**.
* **Windows 10 or 11** (64-bit).

## Install

### 1. The Palm app
Copy `TungSign.prc` to the Palm (SD card -> `PALM\Launcher`, then copy it to the handheld with the
Launcher's *Copy* menu, or install it with HotSync **before** step 2).

### 2. The USB driver (once per PC)
Palm OS 5 handhelds use the Palm USB protocol; TungSign.exe talks to it through **WinUSB**.
1. Start TungSign on the Palm and put it in the cradle, so Windows sees the device (USB ID `0830:xxxx`).
2. Run [Zadig](https://zadig.akeo.ie/), *Options -> List All Devices*, pick the Palm handheld,
   choose **WinUSB** and press *Replace Driver* / *Install Driver*.

Note: with WinUSB the Palm Desktop HotSync conduit no longer sees the handheld over USB.
To go back, uninstall the device in Device Manager (tick *delete the driver*) and reinstall Palm Desktop.

### 3. The Windows program
Run `TungSign.exe` (from the Releases page, or build it - see below). It sits in the tray:
right-click for the status, the log, the settings file and **Start with Windows**.
Start TungSign on the Palm and it connects within a couple of seconds.

`TungSign.exe --console` runs without the tray and prints the log.

## Files on the PC
* Settings: `%APPDATA%\TungSign\config.json` (tray menu -> *Settings*)
* Log: `%LOCALAPPDATA%\TungSign\tungsign.log`

## Build from source

**Palm app** (Linux or WSL): needs [prc-tools-remix](https://github.com/jichu4n/prc-tools-remix),
`pilrc` and the Palm OS SDK 5r4 (`palm-os-sdk`).
```
cd palm
make SDK=/path/to/palm-os-sdk/sdk-5r4/include
```
The fonts and icons in `palm/` are pre-rendered 4-bit bitmaps (`font_*.dat`, `*_assets.h`).

**Windows program** (Python 3.9+):
```
cd pc
pip install -r requirements.txt
python tungsign.py --console        # run from source
build_exe.bat                       # -> pc\dist\TungSign.exe
```

## How it works
The Palm app opens the cradle's USB port with the Serial Manager, using its creator code (`PCsg`)
as the port's function, so the PC program finds its own app among the Palm's USB ports
(`GetExtConnectionInfo`) and claims it with libusb. Packets are `A5 5A <type> <body>`;
see the top of `pc/tungsign.py` and `pc/palmlink.py`. The Palm draws everything itself into a 16-bit offscreen
window and copies it to the screen.

Sister projects: [**TungStat**](https://github.com/Master0fOrion/TungStat) (PC monitor), [**TungSign**](https://github.com/Master0fOrion/TungSign) (signature pad), [**HotTap**](https://github.com/Master0fOrion/HotTap) (macro pad).
Each runs on its own; they can be installed side by side.

## License
MIT - see `LICENSE`. Palm, Tungsten and HotSync are trademarks of their respective owners;
this project is not affiliated with them. `slider_armlet.dat` is built from palmOne's SDK sample code.
