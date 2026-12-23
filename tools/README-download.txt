NEO 3 LINK DISPLAYPORT DRIVER (beta)

YOU NEED
  - Pico Neo 3 Link with its DisplayPort cable, rooted with Magisk, USB debugging on
  - Windows 10 or 11 with SteamVR (started at least once) and PICO Link installed
  - Google's adb tool. Open the Start menu, type powershell, press Enter and run:
        winget install Google.PlatformTools

INSTALL
  Unpack the whole zip first and close SteamVR.

  1. Connect the headset by USB. Do NOT start DisplayPort mode yet.
     Double-click "1 - Install on headset".
     In the headset choose Allow (USB debugging) and Grant (Magisk) if it asks.
     If the installer has already stopped by then, start it again.

  2. Double-click "2 - Install on PC".

  3. Start DisplayPort mode on the headset, then start SteamVR. Done.

SETTINGS
  %LOCALAPPDATA%\n3ldp\n3ldp.ini   (paste this into the Start menu)
  World moves WITH your head: raise vsyncToPhotonsMs. AGAINST your head: lower it.

  Faster games: start SteamVR, double-click "Adjust hidden area" and follow the window.
  Games that support it then skip the corners you can't see. Off until you set it.

UPDATE FROM AN EARLIER BETA
  Close SteamVR and the mirror window, then double-click "2 - Install on PC".
  Your settings are kept.

REMOVE
  Close SteamVR, then double-click "Uninstall from PC" and "Uninstall from headset".

Full guide and help with problems:
  https://github.com/GmoLargey/pico-neo3-link-displayport

Rooting and using this is at your own risk. Not made or supported by PICO or Valve.
