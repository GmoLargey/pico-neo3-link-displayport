# Neo 3 Link on Linux (experimental)

The Community DisplayPort driver for the Pico Neo 3 Link, by GmoLargey, for SteamVR on Linux. PICO Link isn't needed.

> ## 🐉 Here be dragons
> **This has run once on my Steam Deck, and that's it.** That one session went well: SteamOS 3.9, SteamVR and Beat Saber at 90 Hz, with tracking, buttons and vibration.
>
> A second try, at 72 Hz with SteamVR's smoothing switched on, distorted the picture badly. The download has fixes for that, but they haven't been on a real Deck yet. Expect problems, and please [report](https://github.com/GmoLargey/pico-neo3-link-displayport/issues) what happens on yours.

**[⬇ Download the Linux preview](https://github.com/GmoLargey/pico-neo3-link-displayport/releases/tag/linux-preview2)**

## What you need

- A 64 bit PC or Steam Deck with **AMD** graphics. Intel is untried. NVIDIA's own driver probably can't mark the display as a headset.
- A Wayland desktop that lends displays to VR, such as KDE Plasma, and glibc 2.38 or newer (Ubuntu 24.04, SteamOS 3.9)
- **SteamVR**, started once and closed again, and `python3`
- The headset's cable with both plugs, DisplayPort and USB
- For touch: the headset app from the [Windows download](https://github.com/GmoLargey/pico-neo3-link-displayport/releases/tag/v1.0.0-beta.5), see "Without USB debugging" there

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

Change settings in SteamVR under **Settings > Neo 3 Link**, or in `~/.local/share/n3ldp/n3ldp.ini`. `renderScale` is the resolution: 0.8 suits a Steam Deck, 1.5 a gaming PC.

## Known limits

- The window, mirror and hidden area tools are for Windows only.
- The controllers look like Quest 2 controllers, because PICO's models can't be included.
- Change the refresh rate only with `start.sh`. If you changed it another way and the picture stays black, restart the computer.

## Something wrong?

- **STOPPED:** the reason is on the same line.
- **Anything else:** open an issue and attach the `logs` folder. Your user name, Steam ID and the headset's serial number are taken out of the SteamVR logs, but look through them first.
