![DisplayPort PCVR, rebuilt: Pico Neo 3 Link community driver by GmoLargey](docs/banner.jpg)

# Neo 3 Link Community DisplayPort driver

**A new SteamVR driver for the Pico Neo 3 Link over its DisplayPort cable.** No root needed, no PICO Link on the PC, and the picture still goes straight to the headset's panel, not streamed. It adds touch, body and object trackers, experimental hand tracking, your boundary and a USB camera view to SteamVR.

**[⬇ Download beta 27](../../releases/tag/v1.0.0-beta.27)** · [Install](#install) · [Play](#play) · [Mirror window](#mirror-window) · [Camera](#see-your-room-with-a-usb-camera) · [Settings](#settings) · [Something wrong?](#something-wrong)

| | With PICO Link | With this driver |
|---|---|---|
| **Touch** on sticks, buttons, triggers and thumb rests | missing | works in games |
| **PICO Motion Trackers** on your body or on objects | missing | SteamVR trackers |
| **Quick head movements** | the world shakes along | much steadier |
| **Controllers and thumbs in games** | out of place | where you hold and touch |

> **This is a beta**, used on very few headsets so far. Please [report](../../issues) what works and what doesn't.

## Install

You need a **Pico Neo 3 Link** with its DisplayPort cable, **Windows 10 or 11** with **SteamVR**, and the headset on the same home network as the PC.

1. Download the [zip](../../releases/tag/v1.0.0-beta.27), right-click it and choose **Extract All**.
2. Close SteamVR and open **Neo 3 Link** in the unpacked folder. If Windows warns about an unknown app, choose **More info > Run anyway**.
3. **This PC:** press **Install**.
4. **Headset:** turn on USB debugging, connect it by USB without starting DisplayPort mode, and press **Install**.

**No USB debugging?** Download `Neo3Link-headset-app-….apk` from the same page in the headset's browser, then install it in **File Manager > APKs**.

**Updates:** when a new version is out, press **Update now** in the window. It downloads and installs it, and keeps your settings. If SteamVR is open, it asks before closing it. Beta 15 and older can't do that yet: download the zip once more and press **Update** under "This PC".

![The Neo 3 Link window](docs/window.png)

## Play

1. **Boundary:** confirm or draw it in the headset. SteamVR takes it over, floor included.
2. **Headset app:** open **Neo 3 Link touch and trackers**, again after every restart of the headset.
3. **DisplayPort mode:** plug in the cable, press **Start DisplayPort mode** in the app and choose **Turn On**. The headset goes black.
4. **SteamVR:** start it. If the headset stays black, press **Restart SteamVR** in the PC window.

To leave DisplayPort mode, press the top button on the right side of the headset.

**Motion Trackers:** choose in the app what they're for, before step 3:

| Choice | What SteamVR gets |
|---|---|
| **Body** | Full body tracking. Press **Set up** and calibrate first. |
| **Objects** | One tracker for each Motion Tracker, for example on a racket or a chair. Agree to Object Tracking when PICO's app asks. The headset's cameras have to see the trackers. |

<img src="docs/headset-app.png" width="480" alt="The headset app with Objects chosen">

*Old Motion Tracker DK:* with **Body** you can also choose **Old DK trackers**. This is **untested** and needs PICO's Bluetooth service `com.pvr.btperipheral`, which isn't on the latest firmware (5.13.7). The app tells you whether your headset has it.

**What has to be running?** Only SteamVR and the headset app. The PC window is for installing, settings and restarting SteamVR, and can stay closed. You can also let it start SteamVR for you: a small program, **Neo 3 Link Auto-Start** in Task Manager, then waits for the headset.

### Went straight to a black screen?

That is PICO Link's automatic start in the headset. With the cable plugged in, it goes into DisplayPort mode at power-on, before you can confirm your boundary or open our app. **Turn it off:** **PICO Link > gear > Auto-Start PICO Link**, and leave **Turn on automatically next time** unticked.

| | Straight to black | Boundary confirmed and app opened first |
|---|---|---|
| Picture, tracking, buttons | ✅ | ✅ |
| Your boundary and floor | ❌ the last ones, maybe in the wrong place | ✅ |
| Hand tracking, gestures, Motion Trackers | ❌ | ✅ |
| Touch | only on rooted headsets | ✅ |

**Already in there?** SteamVR can stay open:

1. Press the top button on the right side of the headset.
2. Confirm your boundary. The headset doesn't ask if you've switched it off in the developer settings.
3. Open the app and press **Start DisplayPort mode**. Flashes and coloured static are normal until the picture is back.

## Mirror window

Shows and records your game without the shaking of your head. The picture in your headset isn't changed. Open it on the **Picture** page of the PC window.

![The same head movement, as the game draws it and in the mirror window](docs/mirror-steady.webp)

*The same simulated head movement twice: left as the game draws it, right with Steady at 100% and Straight horizon on.*

| You want to | Set |
|---|---|
| Record for YouTube | **Wide**, Steady 50 to 100%, **Record** |
| Make a Short, Reel or TikTok | **Tall**, **Record** |
| Stream with OBS | a **Window Capture** of **Neo 3 Link mirror** |
| Keep the picture level | **Straight horizon** |
| Be heard over the game | **Game volume** down or **Mic volume** up |

![The mirror window and its controls](docs/mirror-window.jpg)

**R** records, **P** takes a photo, **F11** is full screen, a right-click hides the controls. Files are in **Videos > Neo 3 Link**.

## See your room with a USB camera

There's no passthrough in DisplayPort mode. A USB webcam on the front of the headset can show your room in SteamVR's **Room View** instead.

1. Fix the webcam to the front of the headset, looking straight ahead, and plug it into the PC.
2. Choose it on the **Camera** page of the PC window. The first time, restart SteamVR.
3. In the headset open SteamVR's menu and press **Room View**.

| On the Camera page | What it does |
|---|---|
| **Rotate**, **Flip left and right** | For a camera that's mounted sideways or upside down |
| **Camera angle** | Things look too small: more. Too big: less. Most webcams need 60 to 85°, wide-angle ones 90° or more. |
| **Stretch to fill Room View** | Fills your whole view by stretching the edges. Keep it off for [Alpha Views XR](https://github.com/GmoLargey/Alpha-Views-XR), or its cut-outs show the wrong place. |

**Black edges after a change?** Restart SteamVR to fit the picture.

One camera gives a flat picture that sees less than your eyes do, so **be careful when you walk around**. The camera is only on while SteamVR or a program shows its picture, and the pictures stay on your PC. Tested with a Logitech C922. Windows only for now.

## Settings

In the PC window, and most of them also in SteamVR under **Settings > Neo 3 Link**. Most work while you play.

| Page | What's there |
|---|---|
| **Home** | Start SteamVR with DisplayPort mode, show your desktop when SteamVR starts |
| **Picture** | Sharpness and colour, colour fringes, mirror window, and **Hidden area**, which stops games drawing edges you can't see (on at 115) |
| **Tracking** | Hand tracking and what each gesture does, body trackers, floor height, other controllers instead of PICO's |
| **Camera** | [Your room](#see-your-room-with-a-usb-camera) through a USB webcam |
| **Games** | Help for games with no hands, hands in the wrong place, or that don't start: show one a Vive, move its hands to yours, report it |
| **System** | OpenXR runtime (has to be SteamVR), a lighter SteamVR environment, updates, reset, remove |
| **Advanced** | Controller movement, picture timing, eye depth, resolution, 72 or 90 Hz |

**Hand tracking:** switch it on once, then put the controllers down. For games that only know controllers, switch on **Hands act as controllers**. Turn your right palm to your face and pinch for SteamVR's menu.

**Night mode, frame limit and prism correction** are in SteamVR's own settings. Set **Advanced Settings** to **Show** first:

| Option | Where |
|---|---|
| **Night mode** dims the picture | **General** |
| **Frame limit** holds a heavy game at a steady lower rate | **Video > Per-Application Video Settings**, choose the game, **Throttling Behavior > Limit** |
| **Prism correction** shifts each eye's picture for people with double vision | **General > Accessibility**. Only use the values from your prescription, then restart SteamVR. |

**Lower-spec PC?** Switch on **System > Optimise SteamVR environment**: no SteamVR Home, a plain picture background, a boundary with fewer lines. Also set **Resolution** on the **Advanced** page to 1.0.

**Resolution:** set SteamVR's **Render Resolution** to **Custom** and 100%, not **Auto**.

## Something wrong?

| What you see | What to do |
|---|---|
| The headset stays black | Press **Restart SteamVR** in the PC window. The second start usually works. |
| No boundary, touch, hands or trackers | [Confirm the boundary and open the app](#went-straight-to-a-black-screen). Headset and PC have to be on the same network. |
| No sound, or it drops out of DisplayPort mode | Restart the headset. |
| Windows uses the headset as a monitor, or SteamVR says error 306 | Start SteamVR once. If that doesn't help, close it and press **Install again** under "This PC". |
| Touch or tracking went back to how it was | PICO Link on the PC put its own driver back. Uninstall it or close it, close SteamVR and press **Repair**. |
| A game doesn't start in the headset | Check **OpenXR runtime** on the **System** page. |
| A game freezes and others won't start | Leave SteamVR's **Use Legacy Reprojection Mode** off, and restart SteamVR. |
| Red or blue edges around bright things | **Picture > Colour fringes**. You see the change at once. |
| Black corners in a game | **Picture** page: open **Hidden area** and move the slider to the right. The far right switches it off. |
| **Hidden area** changes nothing | Restart the game. The empty SteamVR void never shows it, and some games ignore it. |
| A tracker on an object stays where it was | The cameras don't see it. Look at it, with its PICO side towards you. |
| No picture from the USB camera | Check that it's plugged into the PC and chosen on the **Camera** page, and that no other program is using it. The driver looks for it again every 3 seconds. |
| Hands shake while the controllers vibrate | Make **Vibration length** shorter in SteamVR's **Settings > Neo 3 Link**. |
| A thumb stays down in games | Take the controller's battery out for 10 seconds. |
| Hands sit wrong in one game | Reset hand offsets you set there for PICO Link or an earlier beta. To keep offsets made with PICO Link, put `gameGrip = 1` in `%LOCALAPPDATA%\n3ldp\n3ldp.ini`. |
| A game has no hands, puts your head in the ceiling, or doesn't start | It may only know the HTC Vive. On the **Games** page of the PC window press **Do it for me**: SteamVR then pretends you have one, for that game only. Restart the game to apply, and SteamVR too if nothing changes. **Undo** puts it back. For newer games, **Show me how** has pictures. If it helps, press **Report on GitHub** there, so the next version can do it for everyone. |
| Sneaky Bears or Foosball VR still has no hands | The driver sets these games up by itself, but a layout you saved earlier comes first. Choose the default again in SteamVR's controller bindings for the game, or press **Do it for me**. |
| A game draws its hands in the wrong place | Start the game, then press **Fit my hands** on the **Games** page. In the game hold grip: the drawn hand stops. Move your hand into it and let go. Repeat until it feels right, then press **Done**. It counts for this game only, and **Undo** takes it back. |
| The sticks do nothing in one game | Its own layout for Touch controllers may be faulty. In SteamVR's controller bindings for the game choose the one for **Index**. The driver sets up Aircar by itself. If you chose a layout there before, choose the default again. |
| The cockpit is not straight in Aircar | Look straight ahead and hold **A** for half a second. Too high or too low? Restart the game, sit the way you'll fly and press **A** on the title screen. |
| Controllers point too high in one game | Some games skip a correction for Touch controllers in SteamVR. The driver adds it for Lucky's Tale. For another game, add its folder and program name to `oculusHoldGames` in `%LOCALAPPDATA%\n3ldp\n3ldp.ini`, with a `\|` in between, and restart the game. |
| A game shows no Oculus Touch in its controller bindings | Choose **Index**, for example in The 7th Guest VR. Your hands sit the same. |
| The world moves a little when you turn your head | **Advanced > Picture timing**. Moves with your head: more. Against it: less. Usual values: 11.5 ms at 90 Hz, 14 ms at 72 Hz. |
| It feels wrong after changing settings | Press **Reset to defaults**. |

Still stuck? Open an [issue](../../issues) with the lines containing `n3ldp:` from `C:\Program Files (x86)\Steam\logs\vrserver.txt`. The rest of that file contains your Windows user name.

## Good to know

- **Rooted headset:** choose **Grant** when Magisk asks. Touch then goes through the cable instead of Wi-Fi.
- **Privacy:** the app sends touch, button, hand and position data to your PC over your home network, unencrypted. Nothing goes to the internet, except that the PC window asks GitHub for new versions, and downloads one when you press **Update now**. You can switch the asking off.
- **Tested with:** one rooted headset and one without root, Windows 11, RTX 3080 Ti. AMD cards are untested. The Neo 3 Pro and Business Streaming aren't supported. The driver has loaded on one Neo 3 Pro, [with quirks](../../issues/6).
- **Linux:** there's an experimental [Linux version](linux/README.md). 🐉 Here be dragons: it has only run on my Steam Deck.
- **Source:** [`src`](src), built with the scripts in [`tools`](tools) and formatted with clang-format (`tools/format.sh`). Publishing your own version? Put your name in `Author` in [`src/window/headset.cs`](src/window/headset.cs).

**Like it?** You can support my work on [Ko-fi](https://ko-fi.com/virtuallyreal) or [GitHub Sponsors](https://github.com/sponsors/GmoLargey).

Thanks to **Niko** for the menu button fix, and to the PicoXR community.

[GPL-3.0](LICENSE), except the [parts by others](THIRD-PARTY.txt). Not made or supported by PICO or Valve. Use at your own risk.
