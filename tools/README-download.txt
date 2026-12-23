NEO 3 LINK DISPLAYPORT DRIVER (beta) - no root needed

YOU NEED
  - Pico Neo 3 Link with its DisplayPort cable, USB debugging on
  - The headset's Wi-Fi and the PC on the same home network (only for touch and body tracking)
  - Windows 10 or 11 with SteamVR (started at least once) and PICO Link installed
  - Google's adb tool. Open the Start menu, type powershell, press Enter and run:
        winget install Google.PlatformTools

INSTALL (once)
  Unpack the whole zip first and close SteamVR.

  1. Connect the headset by USB. Do NOT start DisplayPort mode yet.
     Double-click "1 - Install on headset".
     In the headset choose Allow (USB debugging) if it asks.
     If the installer has already stopped by then, start it again.
     Rooted headset: also choose Grant (Magisk). You get a helper that uses the cable instead of Wi-Fi.

  2. Double-click "2 - Install on PC".

PLAY
  1. Open "Neo 3 Link touch and trackers" on the headset (look under unknown sources).
     You can leave it right away. Open it again after every restart of the headset.
     Rooted headset: you need it only for motion trackers.
  2. Start DisplayPort mode, then start SteamVR.

  IMPORTANT
  - Open our app BEFORE DisplayPort mode starts. If PICO Link on the headset starts it by itself when the
    cable is connected, turn that switch off, or open our app first and plug the cable in afterwards.
    Without the app you still have picture, tracking and buttons, but no touch and no body tracking.
  - Start SteamVR directly. Keep PICO Link on the PC installed but closed: opening it can put its own driver back.
    If that happens, close SteamVR and do step 2 again.
  - 72 or 90 Hz: choose 90 once in PICO Link on the PC, close it and do step 2 again.

BODY TRACKING (PICO Motion Trackers)
  Pair and calibrate them for full body tracking with the button in the app.
  Hips, knees and feet then appear in SteamVR as trackers.

SETTINGS
  %LOCALAPPDATA%\n3ldp\n3ldp.ini   (paste this into the Start menu)
  World moves WITH your head: raise vsyncToPhotonsMs. AGAINST your head: lower it.
  The app says "PC not found yet" while SteamVR runs? Type the address it shows after headsetAddress =

  Faster games: start SteamVR, double-click "Adjust hidden area" and follow the window.
  Games that support it then skip the corners you can't see. Off until you set it.

NO SOUND, OR THROWN OUT OF DISPLAYPORT MODE?
  Restart the headset. PICO's sound system can get stuck after hours of use.

UPDATE FROM AN EARLIER BETA
  Close SteamVR and the mirror window, then do both install steps again.
  Your settings are kept.

REMOVE
  Close SteamVR, then double-click "Uninstall from PC" and "Uninstall from headset".

Full guide and help with problems:
  https://github.com/GmoLargey/pico-neo3-link-displayport

Using this is at your own risk. Not made or supported by PICO or Valve.
