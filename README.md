![DisplayPort PCVR, rebuilt: Pico Neo 3 Link community driver by GmoLargey](docs/banner.jpg)

# Neo 3 Link Community DisplayPort driver

**A new SteamVR driver for the Pico Neo 3 Link over its DisplayPort cable.** It adds the touch controls PICO's software leaves out, steadier tracking, controllers that sit where you hold them, and full body tracking. No root needed, and the picture is still sent straight to the headset's panel, not streamed.

> **This is a beta**, used on very few headsets so far. Please [report](../../issues) what works and what doesn't.

**[⬇ Download](../../releases/tag/v1.0.0-beta.13)** · [Install](#install) · [Play](#play) · [Mirror window](#mirror-window) · [Settings](#settings) · [Something wrong?](#something-wrong)

| | With PICO Link | With this driver |
|---|---|---|
| **Touch** on sticks, buttons, triggers and thumb rests | missing | works in games |
| **Full body tracking** with PICO Motion Trackers | missing | SteamVR trackers |
| **Quick head movements** | the world shakes along | much steadier |
| **Controllers in SteamVR and games** | drawn too far forward | where you hold them |
| **Your thumb in games** | does not follow your touch | on the stick, button or thumb rest you touch |
| **Refresh rate and resolution** | PICO Link, files to edit | in one window |

**New in beta 13:** a more natural view. Your eyes sit 38 mm further back in the virtual world, so close things should stay in place better when you nod, and there is a slider to adjust it. New since beta 12: the [mirror window](#mirror-window), a steady picture for videos and OBS. [All changes](../../releases/tag/v1.0.0-beta.13)

## What you need

- **Pico Neo 3 Link** with its DisplayPort cable, on the same home network as your PC
- **Windows 10 or 11** with **SteamVR**, started at least once. You don't need PICO Link on the PC and can uninstall it. On a Steam Deck or another Linux PC, see the experimental [Linux version](linux/README.md). 🐉 Here be dragons: it has run once on my Steam Deck

## Install

1. Download the zip from [Releases](../../releases/tag/v1.0.0-beta.13), right-click it and choose **Extract All**.
2. Close SteamVR and open **Neo 3 Link** in the unpacked folder. If Windows warns about an unknown app, choose **More info > Run anyway**.
3. **This PC:** press **Install**.
4. **Headset:** turn on USB debugging in the headset, connect it by USB without starting DisplayPort mode, and press **Install**. Choose **Allow** in the headset if it asks.

![The Neo 3 Link window](docs/window.png)

**Without USB debugging:** download `Neo3Link-headset-app-….apk` from [Releases](../../releases/tag/v1.0.0-beta.13) in the headset's browser. Then open **File Manager** in the headset, choose **APKs** and press **Install**.

## Play

1. In the headset, open **Neo 3 Link touch and trackers**. Do this again after every restart of the headset.
2. Plug in the DisplayPort cable, press **Start DisplayPort mode** and choose **Turn On**. The headset goes black.
3. Press **Start SteamVR** in the window on your PC, or switch on that it starts by itself.

While SteamVR runs, the same place has **Restart SteamVR** and **Exit SteamVR**. Both also close the game.

To leave DisplayPort mode, press the top button on the right side of the headset.

**Turn off PICO Link's automatic start in the headset**, or it goes black before you can open the app: **PICO Link > gear > Auto-Start PICO Link**. Also leave **Turn on automatically next time** unticked.

**Body tracking:** pair your Motion Trackers, press **Set up trackers** in the app and calibrate. Then start DisplayPort mode.

![The app on the headset](docs/headset-app.png)

## Mirror window

Shows your game on the monitor without the shaking of your head. On the **Picture** page of the PC window, press **Open** next to **Mirror window**. The picture in your headset isn't changed.

![The same head movement, as the game draws it and in the mirror window](docs/mirror-steady.webp)

*The same head movement twice, recorded with the mirror in a test scene with a simulated head: left as the game draws it, right with Steady at 100% and Straight horizon on.*

| You want to | Set |
|---|---|
| Record a video for YouTube | **Wide**, Steady 50 to 100%, then **Record** (1920 x 1080, 60 fps) |
| Make a Short, Reel or TikTok | **Tall**, then **Record** (1080 x 1920) |
| Stream with OBS | add a **Window Capture** and pick **Neo 3 Link mirror** |
| Keep the picture level when you tilt your head | **Straight horizon**. It shows a little less at the sides |
| Make it calmer in fast games | **View** at 80 or less: more spare picture to steady with |
| Be heard over the game | lower **Game volume**, or raise **Mic volume** up to 200% |
| Check the frame time without a display in the headset | **Frame time** |
| Let others watch on the monitor | double-click the picture for full screen |

![The mirror window and its controls](docs/mirror-window.jpg)

![Wide, square and tall](docs/mirror-shapes.jpg)

**Keys:** **R** records, **P** takes a photo, **F11** is full screen, and a right-click hides the controls. Videos and photos are in **Videos > Neo 3 Link**. Recording uses a little graphics card time.

## Settings

The window on your PC has a page for each area. Most settings work at once, also while you play.

**Picture**
- **Sharpness and colour** (Windows only): sharpening, brightness, contrast, saturation and vibrance. They use a little graphics card time once you move one.
- **Hidden area:** stops games drawing the edges you can't see through the lenses. Start a game first and press **Adjust**. Press **Save and close** when it looks right, then restart the game. You can also use the slider in SteamVR's **Settings > Neo 3 Link**: a green ring shows the size while you move it.
- **Mirror window:** a steady picture of your game on the monitor. [See what it can do](#mirror-window).

**Tracking**
- **Use the PICO controllers:** switch this off to play with other controllers, and restart SteamVR once. Line up the two tracking systems first, for example with OpenVR Space Calibrator.
- **Hand tracking (experimental):** switch it on, open the headset app and put the controllers down. Games such as VRChat get every finger. For games that only know controllers, switch on **Hands act as controllers**: pinch is the trigger, a fist is the grip, there is no thumbstick.
- **Hand gestures:** turn your right palm to your face and pinch for SteamVR's menu. Here you can choose what each pinch does: menu, recentre, screenshot, mute the microphone or nothing.
- **Body trackers:** hips, feet, knees, chest and elbows.

**System**
- **OpenXR runtime:** has to be SteamVR, or many games won't find this headset. If another program changed it, **Use SteamVR** sets it back.
- **Settings file and Reset to defaults:** a reset keeps your old values in a file next to it.
- **Tell me about new versions:** the window asks GitHub when it opens, and the helper next to the clock once a day. **Check for updates** at the bottom left asks right away. You download and install a new version yourself.
- **Remove the driver,** from the PC or the headset.

**Advanced**
- **Controller movement:** smoothing, sensitivity and fast lead.
- **Picture timing:** experimental, the default is 14 ms.
- **Eye depth:** how far your eyes are behind the point the headset tracks. The default is 38 mm. Nod at something close, such as a controller on your knee: with the right value it stays still. 0 gives the view of beta 12 and older.
- **Resolution:** what SteamVR calls 100%. The default is 1.5, and few PCs can run games above 2.0. In SteamVR, set **Render Resolution** to **Custom** and 100%, not **Auto**.
- **Refresh rate:** 72 or 90 Hz. The headset leaves DisplayPort mode to change it, so start that again.

**In the headset:** SteamVR's **Settings > Neo 3 Link** has most of these too, plus sound, vibration strength and length, and stick dead zone. Picture timing, eye depth and resolution only show there with SteamVR's advanced settings on.

**Buttons:** in SteamVR's menus, hold the **PICO button** to recentre and the **menu button** to take a screenshot. On rooted headsets, the headset's own PICO and select buttons work too.

![Choosing what hand gestures do](docs/gestures.png)

![Adjusting the hidden area](docs/hidden-area.png)

## Something wrong?

| What you see | What to do |
|---|---|
| The headset stays black | Start SteamVR, or press the top button on the right side of the headset to go back. |
| No touch, but the picture is fine | Open the app in the headset again. Headset and PC have to be on the same network. |
| No sound, or it drops out of DisplayPort mode | Restart the headset. |
| Trackers are missing or frozen | Check in the app that they are connected and calibrated. |
| Touch or tracking went back to how it was | PICO Link is still on your PC and put its own driver back. Uninstall it, or close it, then close SteamVR and press **Repair**. |
| Windows uses the headset as a second monitor | Start SteamVR once. It takes the headset off the desktop again. |
| It stays a monitor, or SteamVR says error 306 | Close SteamVR and press **Install again** under "This PC". |
| A recording shakes more than the picture in the headset | A game's own window shows what the game drew, and the headset corrects it once more. Record with the **Mirror window** instead: it takes the shaking out. Your headset's picture stays the same. |
| Hands or lasers shake while the controllers vibrate | In SteamVR's **Settings > Neo 3 Link**, make **Vibration length** shorter. |
| Hands sit wrong in games where you set your own offsets with PICO Link | Set those offsets back in the game, or put `gameGrip = 1` in the settings file. |
| A thumb stays down in games | Take the controller's battery out for 10 seconds. |
| A game doesn't start in the headset | Check **OpenXR runtime** on the **System** page. |
| The picture or controllers feel wrong after changing settings | Press **Reset to defaults**. |
| SteamVR's **Field of View** slider for a game does nothing | That is a fault in SteamVR, with every headset. This driver works around it while it runs. |
| Half of the right eye and the whole left eye are black | This happened up to beta 8 with **Hidden area** on. Install the newest version, or move the slider to the right and restart SteamVR. |
| Black corners in a game | On the **Picture** page press **Adjust** next to **Hidden area** and move the slider to the right. |

Still stuck? Open an [issue](../../issues) with the lines containing `n3ldp:` from `C:\Program Files (x86)\Steam\logs\vrserver.txt`. The rest of that file contains your Windows user name.

**Remove it:** close SteamVR and on the **System** page choose **From this PC** and **From the headset**. PICO Link's driver is put back if PICO Link is installed.

## Good to know

- **Rooted headset (Magisk):** the installer adds a helper that sends touch through the cable instead of Wi-Fi. Choose **Grant** when Magisk asks.
- **Privacy:** while you play, the app sends touch, button, hand and position data to your PC over your home network. It isn't encrypted, and none of it goes to the internet. The PC window only asks GitHub for the list of versions, and you can switch that off on the **System** page.
- **Not supported:** the Neo 3 Pro and PICO's Business Streaming. AMD graphics cards are untested.
- **Tested with:** one rooted headset (system 5.13.7.0) and one without root, 72 and 90 Hz, Windows 11 and an RTX 3080 Ti.
- **Source:** everything is in [`src`](src) and built with the scripts in [`tools`](tools). Publishing your own version? Put your name in `Author` in [`src/window/headset.cs`](src/window/headset.cs), so people can see who made it.

**Like it?** You can support my work on [Ko-fi](https://ko-fi.com/virtuallyreal) or [GitHub Sponsors](https://github.com/sponsors/GmoLargey).

Thanks to **Niko** for the menu button fix, and to the PicoXR community.

[GPL-3.0](LICENSE), except the [parts by others](THIRD-PARTY.txt). Not made or supported by PICO or Valve. Use at your own risk.
