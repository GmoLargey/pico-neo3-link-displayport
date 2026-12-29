NEO 3 LINK COMMUNITY DISPLAYPORT DRIVER (beta) by GmoLargey - no root needed

YOU NEED
  - Pico Neo 3 Link with its DisplayPort cable
  - The headset's Wi-Fi and the PC on the same home network (only for touch, hands and Motion Trackers)
  - Windows 10 or 11 with SteamVR (started at least once). You don't need PICO Link on the PC.

INSTALL (once)
  1. Unpack the whole zip first. Close SteamVR and PICO Link.
  2. Double-click "Neo 3 Link".
     Windows warns because the file is not signed: More info > Run anyway.
  3. This PC: press Install.
  4. Headset: connect it by USB, do NOT start DisplayPort mode yet, and press Install.
     In the headset choose Allow (USB debugging) if it asks. Rooted headset: also choose Grant (Magisk).
     No USB debugging? Press "Install it yourself", copy the file to the headset, then open File Manager
     in the headset, choose APKs and press Install.
  Afterwards "Neo 3 Link" is on the desktop and in the Start menu, and you can delete this folder.

PLAY
  1. On the headset open "Neo 3 Link touch and trackers" (look under unknown sources).
     Do this again after every restart of the headset.
  2. Plug in the DisplayPort cable, press "Start DisplayPort mode" in the app and choose "Turn On".
  3. Press "Start SteamVR" in the window on the PC, or switch on that it starts by itself.
     If the headset stays black, press "Restart SteamVR".
  The window on the PC can stay closed: everything works with just SteamVR and the app on the headset.
  Back to the headset's own menus: press the top button on the right side of the headset.

MOTION TRACKERS
  Choose in the app on the headset what they are for, before you start DisplayPort mode:
    Body:     full body tracking. Press "Set up" and calibrate first.
    Objects:  each one becomes a tracker in SteamVR, for things you hold or move.
              Agree to Object Tracking when PICO's app asks. The headset's cameras have to see them.
  Old Motion Tracker DK (only with Body): UNTESTED. Needs PICO's Bluetooth service com.pvr.btperipheral,
  which is not on the latest firmware (5.13.7). The app tells you whether your headset has it.

IMPORTANT
  - Keep PICO Link's automatic start OFF:
      PICO Link on the headset > gear > Auto-Start PICO Link: off
      Question "Start DP Connection": leave "Turn on automatically next time" unticked
    With it on and the cable plugged in, the headset goes black as soon as you switch it on, before you can
    confirm your boundary or open our app. Picture, tracking and buttons work, but these are missing:
      your boundary and floor, hand tracking, Motion Trackers, and touch (touch works on rooted headsets)
    To get them, you don't have to close SteamVR:
      1. Press the top button on the right side of the headset.
      2. Confirm or draw your boundary.
      3. Open "Neo 3 Link touch and trackers" and press "Start DisplayPort mode".
    The picture can flash and show coloured static for a moment before it's back: just wait.
    If it stays black, press "Restart SteamVR" on the PC.
  - You can uninstall PICO Link from the PC. If you keep it, leave it closed:
    opening it can put its own driver back.
    The window then shows "Repair".
  - 72 or 90 Hz: choose it in the window on the "Advanced" page, with the DisplayPort cable plugged in and
    SteamVR closed. The headset goes back to its own menus: start DisplayPort mode again, then SteamVR.

NO SOUND, OR THROWN OUT OF DISPLAYPORT MODE?
  Restart the headset. PICO's sound system can get stuck after hours of use.

YOUR BOUNDARY
  Draw it in the headset's own system before you start DisplayPort mode. SteamVR takes it over, floor included.
  The floor can be raised or lowered in "Neo 3 Link" on the "Tracking" page, also while you play.

NEW IN BETA 24
  - New "Games" page in the "Neo 3 Link" window, for games with missing or misplaced hands:
      Do it for me:  shows an older game an HTC Vive. Restart the game to apply.
      Fit my hands:  hold grip in the game and the drawn hand stops. Move your hand into it and let go.
      Both have an Undo and only change the game you chose. You can also report the game on GitHub there.
  - Foosball VR and Sneaky Bears are set up by themselves.
  The headset app is the same as in beta 21.

  What was new in earlier versions: https://github.com/GmoLargey/pico-neo3-link-displayport/releases

UPDATE FROM AN EARLIER BETA
  From beta 16 on: "Neo 3 Link" tells you when a new version is out. Press "Update now" and it does the rest.
  If SteamVR is open, it asks before closing it. You can also press "Check for updates" at the bottom left.
  From beta 15 or older: unpack this zip, close SteamVR and the mirror window, start the new "Neo 3 Link"
  and press Update for the PC.
  Then update the headset too: connect it by USB and press Update.
  Your settings are kept.

REMOVE
  Open "Neo 3 Link", go to the "System" page and choose "From this PC" and "From the headset".

PREFER TO INSTALL WITHOUT THE WINDOW?
  The folder "files" has the same steps as separate files to double-click.

Full guide and help with problems:
  https://github.com/GmoLargey/pico-neo3-link-displayport

Support my work: https://ko-fi.com/virtuallyreal or https://github.com/sponsors/GmoLargey

Using this is at your own risk. Not made or supported by PICO or Valve.
