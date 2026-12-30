# Neo 3 Link on Linux (experimental)

The Community DisplayPort driver for the Pico Neo 3 Link, by GmoLargey, for SteamVR on Linux. PICO Link isn't needed.

> ## 🐉 Here be dragons
> **This has only run on my Steam Deck so far** (SteamOS 3.9, 90 Hz). Picture, tracking, buttons, vibration, settings and boundary work.
>
> **Known issue:** the world may start to wobble when you move your head, mostly after starting a game. **Restart SteamVR** and it's gone, see below. Expect problems, and please [report](https://github.com/GmoLargey/pico-neo3-link-displayport/issues) what happens on yours.

**[⬇ Download the Linux preview](https://github.com/GmoLargey/pico-neo3-link-displayport/releases/tag/linux-preview17)**

## What you need

- A 64 bit PC or Steam Deck with **AMD** graphics. Intel is untried. NVIDIA's own driver probably can't mark the display as a headset.
- A Wayland desktop that lends displays to VR, such as KDE Plasma, and glibc 2.38 or newer (Ubuntu 24.04, SteamOS 3.9)
- **SteamVR**, started once and closed again, and `python3`
- The headset's cable with both plugs, DisplayPort and USB
- On a Steam Deck, a DisplayPort adapter or dock **with its own power connected**. Without it, my headset kept losing the picture when a game started.
- For touch without root, hand tracking and Motion Trackers: the headset app from the [Windows download](https://github.com/GmoLargey/pico-neo3-link-displayport/releases/tag/v1.0.0-beta.27), see "Without USB debugging" there

## Start

1. Unpack the download.
2. On a Steam Deck, switch to **Desktop Mode**. If you never set a password, type `passwd` in Konsole first.
3. Connect the headset, start its DisplayPort mode and close SteamVR.
4. Open a terminal in the unpacked folder and type:

```
bash start.sh
```

It asks for your password, because only an administrator can mark the display as a VR headset. The mark is gone after a restart, so start SteamVR this way every time. When you're done, close SteamVR and press Enter in the terminal.

| Command | What it does |
|---|---|
| `bash start.sh 72` | Switches the headset to 72 Hz, `90` switches back. Then start DisplayPort mode again. The headset remembers it, also on other PCs. |
| `bash start.sh smooth` | Starts with SteamVR's smoothing of late frames. **It distorted the picture on the Steam Deck.** |
| `bash start.sh remove` | Takes everything away and puts SteamVR's settings back. |

**Updating?** Run `bash start.sh` in the new folder. Your settings are kept, and controller positions you never changed move to the new ones.

Change settings in SteamVR under **Settings > Neo 3 Link**, or in `~/.local/share/n3ldp/n3ldp.ini`. `renderScale` is the resolution: 0.8 suits a Steam Deck, 1.5 a gaming PC.

**Night mode, frame limit and prism correction** are in SteamVR's own settings, see the [main guide](https://github.com/GmoLargey/pico-neo3-link-displayport#settings). They work on Windows and are untried on Linux.

**On a Steam Deck,** SteamVR itself already takes more than half of the graphics chip's time for each frame. If games stutter, lower `renderScale` first, then try 72 Hz. The script also picks SteamVR's old still background and a sparse boundary grid, unless you've chosen others.

## Known issue: the world wobbles when you move your head

SteamVR for Linux gives up its exact picture timing after a few late pictures in a row, and only a restart brings it back. It mostly happens while SteamVR or a game is starting, and the terminal tells you when it does.

- **To fix it, restart SteamVR.** Changing settings back doesn't help.
- **Changed the hidden area?** Restart all of SteamVR, not only the game.

## Known limits

- For Windows only: the settings window, mirror window, sharpness and colours, the green ring for the hidden area, automatic sound and automatic start.
- **The USB camera view** is only in the Windows version for now.
- **Fit my hands** has no button here. For a game that draws its hands in the wrong place, set `fitHands = 1` in `n3ldp.ini` while it runs. Hold grip and the drawn hand stops, move your hand into it and let go. Set it back to `0` when it feels right.
- Your boundary from the headset is passed on at every start, not saved in SteamVR.
- Leave SteamVR's **Use Legacy Reprojection Mode** off. On Windows it freezes games until SteamVR is restarted.
- Change the refresh rate only with `start.sh`. If you changed it another way and the picture stays black, restart the computer.

## Something wrong?

- **STOPPED:** the reason is on the same line.
- **The picture goes and the headset shows a DisplayPort error:** it no longer sees the DisplayPort signal. Give the adapter or dock its own power, push in both plugs, or try another adapter. Then plug the cable in again and start DisplayPort mode.
- **Anything else:** open an issue and attach the `logs` folder. Your user name, Steam ID and the headset's serial number are taken out of the SteamVR logs, but look through them first.
