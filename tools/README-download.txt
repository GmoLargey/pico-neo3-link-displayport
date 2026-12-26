NEO 3 LINK COMMUNITY DISPLAYPORT DRIVER (beta) by GmoLargey - no root needed

YOU NEED
  - Pico Neo 3 Link with its DisplayPort cable
  - The headset's Wi-Fi and the PC on the same home network (only for touch and body tracking)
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

IMPORTANT
  - Keep PICO Link's automatic start OFF:
      PICO Link on the headset > gear > Auto-Start PICO Link: off
      Question "Start DP Connection": leave "Turn on automatically next time" unticked
    With it on and the cable plugged in, the headset goes black as soon as you switch it on, before you can
    confirm your boundary or open our app. Picture, tracking and buttons work, but these are missing:
      your boundary and floor, hand tracking, body trackers, and touch (touch works on rooted headsets)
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

NEW IN BETA 14
  - The boundary you draw in the headset is used in SteamVR. SteamVR's own Playspace Setup is hidden,
    as you can't see your room there.
  - "Floor height" on the "Tracking" page.
  - You can have your desktop open in the headset when SteamVR starts.
  - No more icon next to the clock. If SteamVR starts by itself, Task Manager shows the program that waits
    for the headset as "Neo 3 Link Auto-Start". It also waits a little longer, until the display is ready,
    and starts SteamVR again if it hangs while starting.

NEW IN BETA 13
  - A more natural view: your eyes sit 38 mm further back in the virtual world, so close things should stay in
    place better when you nod or look around. Everything looks 38 mm further away than before.
    To change it, use "Eye depth" on the "Advanced" page, also while you play. 0 is the view of beta 12.

NEW IN BETA 12
  - New mirror window: a steady picture of your game for the monitor, videos and OBS. It can keep the horizon
    straight, record wide, square or tall with game and microphone sound, take photos and show the frame time.
    Open it on the "Picture" page. Examples are in the guide.
  - The headset picture no longer gets blurry while a program shows the right eye.
  - "Neo 3 Link" tells you when a new version is out.
  - Left and right controller icons in SteamVR are the right way round.
  - The installer no longer stops at its last step when a file is still in use.

NEW IN BETA 11
  - The picture in the headset is steady again. In beta 9 and 10 it trembled slightly while your head was still.

NEW IN BETA 10
  - Move the "Hidden area" slider in SteamVR's settings and a green ring shows the size in the headset.

NEW IN BETA 9
  - Half the picture no longer goes black when SteamVR starts with "Hidden area" switched on.

UPDATE FROM AN EARLIER BETA
  "Neo 3 Link" tells you when a new version is out. You can also press "Check for updates" at the bottom left.
  Download the new zip and unpack it.
  Close SteamVR and the mirror window, start the new "Neo 3 Link" and press Update for the PC.
  From beta 5 or older, press Update for the headset too.
  Your settings are kept.

REMOVE
  Open "Neo 3 Link", go to the "System" page and choose "From this PC" and "From the headset".

PREFER TO INSTALL WITHOUT THE WINDOW?
  The folder "files" has the same steps as separate files to double-click.

Full guide and help with problems:
  https://github.com/GmoLargey/pico-neo3-link-displayport

Support my work: https://ko-fi.com/virtuallyreal or https://github.com/sponsors/GmoLargey

Using this is at your own risk. Not made or supported by PICO or Valve.
