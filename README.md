# Neo 3 Link Community DisplayPort driver

**A new SteamVR driver for the Pico Neo 3 Link over its DisplayPort cable.** It adds the touch controls PICO's software leaves out, steadier head tracking and full body tracking. No root needed, and the picture is still sent straight to the headset's panel, not streamed.

> **This is a beta**, used on very few headsets so far. Please [report](../../issues) what works and what doesn't.

**[⬇ Download](../../releases/tag/v1.0.0-beta.8)** · [Install](#install) · [Play](#play) · [Settings](#settings) · [Something wrong?](#something-wrong)

| | With PICO Link | With this driver |
|---|---|---|
| **Touch** on sticks, buttons, triggers and thumb rests | missing | works in games |
| **Full body tracking** with PICO Motion Trackers | missing | SteamVR trackers |
| **Quick head movements** | the world shakes along | much steadier |
| **Refresh rate and resolution** | PICO Link, files to edit | in one window |

## What you need

- **Pico Neo 3 Link** with its DisplayPort cable, on the same home network as your PC
- **Windows 10 or 11** with **SteamVR**, started at least once. You don't need PICO Link on the PC and can uninstall it. On a Steam Deck or another Linux PC, see the experimental [Linux version](linux/README.md). 🐉 Here be dragons: it has run once on my Steam Deck

## Install

1. Download the zip from [Releases](../../releases/tag/v1.0.0-beta.8), right-click it and choose **Extract All**.
2. Close SteamVR and open **Neo 3 Link** in the unpacked folder. If Windows warns about an unknown app, choose **More info > Run anyway**.
3. **This PC:** press **Install**.
4. **Headset:** turn on USB debugging in the headset, connect it by USB without starting DisplayPort mode, and press **Install**. Choose **Allow** in the headset if it asks.

![The Neo 3 Link window](docs/window.png)

**Without USB debugging:** download `Neo3Link-headset-app-….apk` from [Releases](../../releases/tag/v1.0.0-beta.8) in the headset's browser. Then open **File Manager** in the headset, choose **APKs** and press **Install**.

## Play

1. In the headset, open **Neo 3 Link touch and trackers**. Do this again after every restart of the headset.
2. Plug in the DisplayPort cable, press **Start DisplayPort mode** and choose **Turn On**. The headset goes black.
3. Press **Start SteamVR** in the window on your PC, or switch on that it starts by itself.

While SteamVR runs, the same place has **Restart SteamVR** and **Exit SteamVR**. Both also close the game.

To leave DisplayPort mode, press the top button on the right side of the headset.

**Turn off PICO Link's automatic start in the headset**, or it goes black before you can open the app: **PICO Link > gear > Auto-Start PICO Link**. Also leave **Turn on automatically next time** unticked.

**Body tracking:** pair your Motion Trackers, press **Set up trackers** in the app and calibrate. Then start DisplayPort mode.

![The app on the headset](docs/headset-app.png)

## Settings

The window has one page for each area: **Home**, **Picture**, **Tracking**, **System** and **Advanced**.

- **Body trackers:** switch hips, feet, knees, chest and elbows on or off.
- **In the headset:** open SteamVR's **Settings** and choose **Neo 3 Link**. It has sound, vibration, stick dead zone, body trackers and hidden area. With SteamVR's advanced settings on, it also has picture timing and render resolution override. The mark on a slider is the default.
- **Other controllers:** switch **PICO controllers** off and restart SteamVR once, so it also loads the drivers of your other controllers. Lining up the two tracking systems is up to you, for example with OpenVR Space Calibrator. Do that while the PICO controllers are still on.
- **Hand tracking (experimental):** switch it on, open the headset app and put the controllers down. Games get real hands with every finger, as VRChat uses them. For games that only know controllers choose "Hands act as controllers": pinch is the trigger, a fist is the grip, there is no thumbstick.
- **Hand gestures:** turn your right palm to your face and pinch for SteamVR's menu. If that gets in the way in a game, press **Hand gestures** on the **Tracking** page: SteamVR's menu, recentre, screenshot, mute the microphone or nothing, for each hand, with the index or middle finger. You can also choose which gesture clicks in SteamVR's menu.
- **Picture adjustments (Windows only):** sharpening, brightness, contrast, saturation and vibrance. The sliders work while you play. They use a little graphics card time once you move one.
- **Controller tracking:** smoothing, sensitivity and lead for fast movements. In the PC window they are on the **Advanced** page.
- **Headset buttons (rooted headsets only):** press the PICO button for SteamVR's dashboard, hold it to recentre. The select button clicks where you look. Change both in SteamVR under **Settings > Controllers > Manage controller bindings**. The top button still leaves DisplayPort mode.
- **Sound:** SteamVR switches to the headset's speakers and microphone by itself. To use other devices, choose them in SteamVR under **Settings > Audio**.
- **Hidden area:** stops games drawing the corners you can't see through the lenses. Start a game first, because it doesn't show in the empty SteamVR void. The window shows how much you save. Press **Save and close** when it looks right, then restart the game.
- **OpenXR runtime:** has to be SteamVR, or many games won't find this headset. Virtual Desktop and others can change it. If they did, the window shows it and **Use SteamVR** sets it back.
- **Reset to defaults:** puts every setting back. Your old values are kept in a file next to them.
- **Mirror window:** the full view with the right shape, also for recording in OBS.
- **Advanced page:**
  - *Render resolution override:* raises the resolution that SteamVR calls 100%, and shows it per eye. The default is 1.5. It goes up to 4.0, but few PCs can run games above 2.0. In SteamVR, set **Render Resolution** to **Custom** and 100%, not **Auto**, which raises it further.
  - *Refresh rate:* 72 or 90 Hz. The headset leaves DisplayPort mode to change it, so start that again.
  - *Picture timing:* experimental, the default is 14 ms.

In SteamVR's menus, hold the **PICO button** to recentre and the **menu button** to take a screenshot.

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
| A thumb stays down in games | Take the controller's battery out for 10 seconds. |
| A game doesn't start in the headset | Check **OpenXR runtime** on the **System** page. |
| The picture or controllers feel wrong after changing settings | Press **Reset to defaults**. |
| SteamVR's **Field of View** slider for a game does nothing | That is a fault in SteamVR, with every headset. This driver works around it while it runs. |
| Black corners in a game | On the **Picture** page press **Adjust** next to **Hidden area** and move the slider to the right. |

Still stuck? Open an [issue](../../issues) with the lines containing `n3ldp:` from `C:\Program Files (x86)\Steam\logs\vrserver.txt`. The rest of that file contains your Windows user name.

**Remove it:** close SteamVR and on the **System** page choose **From this PC** and **From the headset**. PICO Link's driver is put back if PICO Link is installed.

## Good to know

- **Rooted headset (Magisk):** the installer adds a helper that sends touch through the cable instead of Wi-Fi. Choose **Grant** when Magisk asks.
- **Privacy:** while you play, the app sends touch, button, hand and position data to your PC over your home network. It isn't encrypted, and nothing goes to the internet.
- **Not supported:** the Neo 3 Pro and PICO's Business Streaming. AMD graphics cards are untested.
- **Tested with:** one rooted headset (system 5.13.7.0) and one without root, 72 and 90 Hz, Windows 11 and an RTX 3080 Ti.
- **Source:** everything is in [`src`](src) and built with the scripts in [`tools`](tools). Publishing your own version? Put your name in `Author` in [`src/window/headset.cs`](src/window/headset.cs), so people can see who made it.

Thanks to **Niko** for the menu button fix, and to the PicoXR community.

[GPL-3.0](LICENSE), except the [parts by others](THIRD-PARTY.txt). Not made or supported by PICO or Valve. Use at your own risk.
