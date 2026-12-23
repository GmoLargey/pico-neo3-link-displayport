# Neo 3 Link DisplayPort driver

**Working touch controls and steadier tracking for the Pico Neo 3 Link over its DisplayPort cable.**

PICO no longer updates the Neo 3 Link. In DisplayPort mode its software never passes the controllers' touch sensors to SteamVR, and the world shakes when you move your head quickly. This is a new SteamVR driver, plus a small helper for the headset, that fixes both. The picture still goes straight to the headset's panel, with no streaming or compression.

> **This is a beta.** It has been used on one headset and one PC so far (see [Tested with](#tested-with)). Please [report](../../issues) what works and what doesn't.

**[⬇ Download](../../releases)** · [What you need](#what-you-need) · [Install](#install) · [Something wrong?](#something-wrong) · [Remove it](#remove-it)

## What gets better

| | With PICO Link | With this driver |
|---|---|---|
| **Touch** on sticks, A/B/X/Y, triggers and thumb rests | missing | works in games |
| **Quick head movements** | the world shakes along | much steadier |
| **Controllers in the SteamVR void** | drawn about 1.5 cm too far back | match the real ones |
| **Mirror on your monitor** | squeezed | extra mirror window with the right shape |

## What you need

- [ ] **Pico Neo 3 Link** with its **DisplayPort cable**
- [ ] The headset **rooted with [Magisk](https://github.com/topjohnwu/Magisk)**. Not rooted? See [below](#my-headset-is-not-rooted).
- [ ] **USB debugging** turned on in the headset's developer settings
- [ ] **Windows 10 or 11** (64-bit) with **SteamVR**, started at least once
- [ ] **PICO Link** installed on the PC. Keep it installed: its controller models, icons and lens profile are copied from there, because they belong to PICO and can't be included here.
- [ ] Google's **adb** tool. To get it, open the Start menu, type `powershell`, press Enter and run:

  ```powershell
  winget install Google.PlatformTools
  ```

This guide doesn't cover rooting. Rooting is at your own risk and can go wrong.

## Install

**First:** download the zip from [Releases](../../releases), right-click it and choose **Extract All**. Close SteamVR.

### Step 1: the headset

1. Connect the headset to the PC by USB, but **don't start DisplayPort mode yet**.
2. Double-click **`1 - Install on headset`**.
3. Put the headset on. If it asks, choose **Allow** for USB debugging and **Grant** for Magisk. If the installer has already stopped by then, just start it again.
4. Wait for **"Headset finished"**.

### Step 2: the PC

1. Double-click **`2 - Install on PC`**.
2. Wait for **"PC finished"**.

### Step 3: play

Start DisplayPort mode on the headset as you always did, then start SteamVR. You only need to install once: the helper starts by itself with the headset.

Windows may show a blue "Windows protected your PC" window, because these files aren't signed. You can read all the [source code](src) here before you choose **More info > Run anyway**.

## Is it working?

- Rest a finger on a button or the thumb rest without pressing. Hands in games like Half-Life: Alyx should follow.
- Shake your head quickly. The world should stay put.

If the world still moves with your head, tune one number. Open this file with Notepad (paste the line into the Start menu):

```
%LOCALAPPDATA%\n3ldp\n3ldp.ini
```

- The world moves **with** your head: make `vsyncToPhotonsMs` higher.
- The world moves **against** your head: make it lower.

Change it by 1 at a time and save. It takes effect about a second later, with SteamVR still running. All other settings are explained in the same file.

**Tuning inside VR:** set `tuneWithControllers = 1`. Then hold both grips and push the right stick up or down, 1 ms per push. Set it back to 0 afterwards, because games see those inputs too.

### Faster games: skip the corners you can't see

Games draw the corners of the picture even if you can't see them through the lenses. You can tell them not to:

1. Start SteamVR and double-click **`Adjust hidden area`**.
2. Put the headset on. Hold both grips and push the right stick **down** until you just see a green ring.
3. Push it **up** until the ring is gone, also when you look around with your eyes. It saves by itself.
4. Close the window and restart your game. Compare frame times only after that, because drawing the ring takes graphics time itself.

This helps only in games that support it. It's off until you set it. In SteamVR, set the resolution to **Custom**: on **Auto**, SteamVR may use the gain for a higher resolution instead of a higher frame rate.

## Something wrong?

| What you see | What to do |
|---|---|
| Installer: "No headset found" | Leave DisplayPort mode and use a normal USB connection. Check that USB debugging is on. |
| Installer: "No root access" | Open Magisk on the headset, go to **Superuser** and allow **Shell**. |
| The headset shows your Windows desktop **turned sideways**, or SteamVR says **error 306** | Close SteamVR and run `2 - Install on PC` again. |
| It worked, and then touch or tracking went back to how it was | Opening PICO Link can put its own driver back. Close SteamVR and run `2 - Install on PC` again. Your settings are kept. |
| No touch at all, but the picture is fine | The helper isn't running. Restart the headset, then try step 1 again. |
| A **thumb stays down** in games | The controller's thumb rest sensor is stuck. Take the battery out for 10 seconds and put it back. The driver also ignores a stuck sensor once you've used the stick. |
| Black or odd corners in a game | The hidden area is set too small. Start `Adjust hidden area` and push the right stick up, or set `hiddenAreaSize = 0`. |
| SteamVR's own mirror looks squeezed | A driver can't fix that window. Use `Open mirror window` instead. |

Still stuck? Open an [issue](../../issues) with the lines containing `n3ldp:` from `C:\Program Files (x86)\Steam\logs\vrserver.txt`. That log also contains your Windows user name and folder names, so please copy only those lines.

## My headset is not rooted

You can skip step 1 and install only the PC part. The driver then uses PICO's own tracking data. You **won't get touch**, and the head and controller improvements may be smaller. Nobody has tried this on a headset that isn't rooted yet, so please tell us how it goes.

## Remove it

1. Close SteamVR and double-click **`Uninstall from PC`**. PICO Link's driver is put back.
2. Connect the headset by USB, not in DisplayPort mode, and double-click **`Uninstall from headset`**.

## Good to know

**What the installers change**
- *Headset:* adds one Magisk module, `/data/adb/modules/n3ldp`. PICO's system files are not changed.
- *PC:* adds the folder `%LOCALAPPDATA%\n3ldp`, puts the driver in SteamVR's driver list in place of PICO Link's, and adds the headset's panel to SteamVR's direct mode list. PICO Link's own files are not changed. Copies of the old SteamVR settings are kept in that folder.

**Known limits**
- Slight warping of the picture has been reported and isn't explained yet.
- Rumble from SteamVR's laser pointer can feel weak, more so in the right hand.
- A controller can jump when the headset's cameras lose sight of it. That comes from the headset's own tracking.
- The Neo 3 Pro and PICO's Business Streaming are not supported.

### Tested with
Pico Neo 3 Link, system 5.13.7.0, rooted with Magisk · PICO Link 1.2.9.1 · Windows 11 · NVIDIA RTX 3080 Ti · Beat Saber and Half-Life: Alyx

## Extras

- **SteamVR menu binding:** in `extras`, with instructions. Holding the PICO button recentres the view, and holding the menu button takes a screenshot.
- **Render resolution:** `renderScale` in `n3ldp.ini`. 1.5 (the default) renders 2748x2880 per eye. Lower it to 1.3 for more speed, or raise it if your graphics card can take it. Restart SteamVR after changing it.
- **Blue fringes at the edges:** in `C:\Program Files (x86)\PICO Link\driver\bin\win64\distortion.ini`, try `CHROMATIC_ABERRATION_3=0.0`. Keep a copy of the file first.
- **3D prints for the Neo 3 Link:** [slim DisplayPort cable clip](https://www.printables.com/model/316562-pico-neo-3-link-slim-dp-cable-clip-for-headstrap) · [headphone adapters](https://www.printables.com/model/549472-pico-neo-3-link-headphone-adapters-koss-or-mobi-mo) · [counterweight and battery mount](https://www.printables.com/model/282932-pico-neo-3-link-counterweight-and-bobo-battery-mou) · [light leak and speaker fix](https://www.printables.com/model/316458-pico-neo-3-link-light-leakage-and-speaker-muffle-f)

## For developers

| Folder | What's in it |
|---|---|
| `src/driver` | the SteamVR driver (C++) |
| `src/headset` | the headset helper (C) |
| `src/common` | the packet format both share |
| `src/mirror` | the mirror window and the hidden area window |
| `package` | what's in the download |

`tools/build.sh` builds everything from Git Bash, with Visual Studio 2022 and the Android NDK. Set your paths in `tools/env.sh`.

How it works: PICO's headset service drops the touch sensors before they reach the PC. The helper reads them, together with time-stamped head and controller poses, through PICO's own client libraries and sends them over the same USB link. The driver matches the headset's clock to the PC's, predicts quick movements from the last 60 ms and hands the result to SteamVR, which draws straight to the panel in direct mode.

## Thanks and licence

Thanks to **Niko** for finding the menu button mistake in PICO's controller profile, and to the PicoXR community for years of tinkering.

[GPL-3.0](LICENSE). Parts by others are listed in [THIRD-PARTY.txt](THIRD-PARTY.txt). Not made or supported by PICO or Valve. Use at your own risk.
