# Neo 3 Link DisplayPort driver

**Working touch controls and steadier tracking for the Pico Neo 3 Link over its DisplayPort cable.**

PICO no longer updates the Neo 3 Link. In DisplayPort mode its software never passes the controllers' touch sensors to SteamVR, and the world shakes when you move your head quickly. This is a new SteamVR driver, plus a small app for the headset, that fixes both. **No root needed.** The picture still goes straight to the headset's panel, with no streaming or compression.

> **This is a beta.** It has been used on very few headsets and one PC so far (see [Tested with](#tested-with)). Please [report](../../issues) what works and what doesn't.

**[⬇ Download](../../releases)** · [What you need](#what-you-need) · [Install](#install) · [Something wrong?](#something-wrong) · [Remove it](#remove-it)

## What gets better

| | With PICO Link | With this driver |
|---|---|---|
| **Touch** on sticks, A/B/X/Y, triggers and thumb rests | missing | works in games |
| **Full body tracking** with PICO Motion Trackers | missing | hips, knees and feet as SteamVR trackers |
| **Quick head movements** | the world shakes along | much steadier |
| **Controllers in the SteamVR void** | drawn about 1.5 cm too far back | match the real ones |
| **Mirror on your monitor** | squeezed | extra mirror window with the right shape and always the full field of view |

## What you need

- [ ] **Pico Neo 3 Link** with its **DisplayPort cable**
- [ ] The headset and the PC on the **same home network**. The picture goes through the cable; only touch and body tracking use Wi-Fi.
- [ ] **USB debugging** turned on in the headset's developer settings
- [ ] **Windows 10 or 11** (64-bit) with **SteamVR**, started at least once
- [ ] **PICO Link** installed on the PC. Keep it installed: its controller models, icons and lens profile are copied from there, because they belong to PICO and can't be included here.
- [ ] Google's **adb** tool. To get it, open the Start menu, type `powershell`, press Enter and run:

  ```powershell
  winget install Google.PlatformTools
  ```

For body tracking you also need **PICO Motion Trackers**. A rooted headset gets [a bit more](#rooted-headsets), but you don't need root.

## Install

**First:** download the zip from [Releases](../../releases), right-click it and choose **Extract All**. Close SteamVR.

### Step 1: the headset

1. Connect the headset to the PC by USB, but **don't start DisplayPort mode yet**.
2. Double-click **`1 - Install on headset`**.
3. Put the headset on. If it asks, choose **Allow** for USB debugging. If the installer has already stopped by then, just start it again.
4. Wait for **"Headset finished"**.

### Step 2: the PC

1. Double-click **`2 - Install on PC`**.
2. Wait for **"PC finished"**.

### Step 3: play

1. On the headset, open **Neo 3 Link touch and trackers**. It may be under unknown sources in the app library. You can leave it right away: it goes on in the background.
2. Start DisplayPort mode as you always did, then start SteamVR.

You install only once, but **open the app again after every restart of the headset**.

### Good habits

- **Open our app before DisplayPort mode starts.** PICO Link on the headset has a switch that starts DisplayPort mode by itself when the cable is connected. The headset then goes black and you can't open anything. Turn that switch off, or open our app first and plug the cable in afterwards. Already black? Unplug the cable, open the app and plug it in again.
- **Forgot the app?** You still have picture, head tracking, controllers, buttons and vibration through our driver. Only touch and body tracking are missing.
- **Start SteamVR directly**, not through PICO Link on the PC. PICO Link has to stay installed, but keep it closed: opening it can put its own driver back into SteamVR. You don't have to disable anything in SteamVR, because step 2 already takes PICO Link's driver out of its list.
- **72 or 90 Hz** is still chosen in PICO Link on the PC. Set it once, close PICO Link and run step 2 again. Our driver expects 90 Hz. For 72 Hz, also set `displayFrequency = 72` in `n3ldp.ini`.
- **Don't use PICO Connect or Virtual Desktop at the same time.**
- **Turn USB debugging off again** after installing, if you don't need it for anything else.

### Body tracking

1. Pair your PICO Motion Trackers with the headset and strap them on.
2. In the app, press **Pair or calibrate the trackers** and calibrate for full body tracking.
3. Start DisplayPort mode and SteamVR. Hips, knees and feet appear as trackers, already set to the right body parts.

In `n3ldp.ini` you can switch body parts on and off, chest and elbows too.

Windows may show a blue "Windows protected your PC" window, because these files aren't signed. You can read all the [source code](src) here before you choose **More info > Run anyway**.

## Is it working?

- The app shows which buttons you're touching, whether it found your PC and whether body tracking works.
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
| The app says **PC not found yet** | It needs DisplayPort mode and SteamVR running. Check that the headset's Wi-Fi and the PC are on the same network, not a guest network. If it still isn't found, type the address the app shows into `n3ldp.ini`, for example `headsetAddress = 192.168.1.50`, and restart SteamVR. |
| No sound or microphone, or the headset drops out of DisplayPort mode by itself | Restart the headset. PICO's sound system can get stuck after hours of use. When it crashes, it can end DisplayPort mode too. |
| Trackers are missing or frozen | Open the app and check that they're connected and calibrated. |
| The headset shows your Windows desktop **turned sideways**, or SteamVR says **error 306** | Close SteamVR and run `2 - Install on PC` again. |
| It worked, and then touch or tracking went back to how it was | Opening PICO Link can put its own driver back. Close SteamVR and run `2 - Install on PC` again. Your settings are kept. |
| No touch at all, but the picture is fine | Open the app on the headset. It has to be opened again after every restart. |
| A **thumb stays down** in games | The controller's thumb rest sensor is stuck. Take the battery out for 10 seconds and put it back. The driver also ignores a stuck sensor once you've used the stick. |
| Black or odd corners in a game | The hidden area is set too small. Start `Adjust hidden area` and push the right stick up, or set `hiddenAreaSize = 0`. |
| SteamVR's own mirror looks squeezed | A driver can't fix that window. Use `Open mirror window` instead. Click it for the other eye, double-click for full screen. OBS can record it with **Window Capture**. |

Still stuck? Open an [issue](../../issues) with the lines containing `n3ldp:` from `C:\Program Files (x86)\Steam\logs\vrserver.txt`. That log also contains your Windows user name and folder names, so please copy only those lines.

## Rooted headsets

If your headset is rooted with [Magisk](https://github.com/topjohnwu/Magisk), step 1 also installs a helper. Choose **Grant** when Magisk asks. It has these advantages:

- Touch goes through the cable, so it doesn't depend on Wi-Fi.
- Head and controller positions are read more precisely. Without root the driver uses PICO's own data, and the improvement may be smaller.
- It starts by itself with the headset. You need the app only for motion trackers.

This guide doesn't cover rooting. Rooting is at your own risk and can go wrong.

## Remove it

1. Close SteamVR and double-click **`Uninstall from PC`**. PICO Link's driver is put back.
2. Connect the headset by USB, not in DisplayPort mode, and double-click **`Uninstall from headset`**.

## Good to know

**What the installers change**
- *Headset:* installs one app. On rooted headsets it also adds one Magisk module, `/data/adb/modules/n3ldp`. PICO's system files are not changed.
- *PC:* adds the folder `%LOCALAPPDATA%\n3ldp`, puts the driver in SteamVR's driver list in place of PICO Link's, and adds the headset's panel to SteamVR's direct mode list. PICO Link's own files are not changed. Copies of the old SteamVR settings are kept in that folder. SteamVR remembers which body part each tracker is.

**What goes over your network**
- Only while the headset is in DisplayPort mode and SteamVR runs, the app sends touch, button and stick states, the head's position and body tracking to your PC. Nothing goes to the internet. It isn't encrypted, so use it only on a network you trust.

**Known limits**
- Slight warping of the picture has been reported and isn't explained yet.
- Rumble from SteamVR's laser pointer can feel weak, more so in the right hand.
- A controller can jump when the headset's cameras lose sight of it. That comes from the headset's own tracking.
- The Neo 3 Pro and PICO's Business Streaming are not supported.

### Tested with
Pico Neo 3 Link, system 5.13.7.0, rooted with Magisk, two PICO Motion Trackers · PICO Link 1.2.9.1 · Windows 11 · NVIDIA RTX 3080 Ti · Beat Saber, Half-Life: Alyx and VRChat

Touch **without root** has only been tested with a simulated headset so far. If you try it on a real one, please [tell us](https://github.com/GmoLargey/pico-neo3-link-displayport/issues) how it goes.

## Extras

- **SteamVR menu binding:** in `extras`, with instructions. Holding the PICO button recentres the view, and holding the menu button takes a screenshot.
- **Render resolution:** `renderScale` in `n3ldp.ini`. 1.5 (the default) renders 2748x2880 per eye. Lower it to 1.3 for more speed, or raise it if your graphics card can take it. Restart SteamVR after changing it.
- **Blue fringes at the edges:** in `C:\Program Files (x86)\PICO Link\driver\bin\win64\distortion.ini`, try `CHROMATIC_ABERRATION_3=0.0`. Keep a copy of the file first.
- **3D prints for the Neo 3 Link:** [slim DisplayPort cable clip](https://www.printables.com/model/316562-pico-neo-3-link-slim-dp-cable-clip-for-headstrap) · [headphone adapters](https://www.printables.com/model/549472-pico-neo-3-link-headphone-adapters-koss-or-mobi-mo) · [counterweight and battery mount](https://www.printables.com/model/282932-pico-neo-3-link-counterweight-and-bobo-battery-mou) · [light leak and speaker fix](https://www.printables.com/model/316458-pico-neo-3-link-light-leakage-and-speaker-muffle-f)

## For developers

| Folder | What's in it |
|---|---|
| `src/driver` | the SteamVR driver (C++) |
| `src/app` | the headset app (Java and C) |
| `src/headset` | the helper for rooted headsets (C) |
| `src/common` | the packet formats they share |
| `src/mirror` | the mirror window and the hidden area window |
| `package` | what's in the download |

`tools/build.sh` builds the PC part and the helper from Git Bash, `tools/build_app.sh` the app, with Visual Studio 2022, Android Studio and the Android NDK. Set your paths in `tools/env.sh`.

How it works: PICO's headset service drops the touch sensors before they reach the PC. An ordinary app may read them, and the trackers' body data, through PICO's own client libraries, but may not use the cable, so the app sends them over Wi-Fi. The driver finds the app on the network and lines its positions up with the ones from the cable. With root, the helper reads the touch sensors, together with time-stamped head and controller poses, through PICO's own client libraries and sends them over the same USB link. The driver matches the headset's clock to the PC's, predicts quick movements from the last 60 ms and hands the result to SteamVR, which draws straight to the panel in direct mode.

## Thanks and licence

Thanks to **Niko** for finding the menu button mistake in PICO's controller profile, and to the PicoXR community for years of tinkering.

[GPL-3.0](LICENSE). Parts by others are listed in [THIRD-PARTY.txt](THIRD-PARTY.txt). Not made or supported by PICO or Valve. Use at your own risk.
