PHASE 1200   /   THEA1200 + Pandory1200 Desktop
================================================

1. Unzip the download on your computer. Drag the single Phase1200 folder
   to the root of your USB drive, next to the existing Pandory folder.
   Keep the folder name. If Phase1200 exists, back it up and merge files.
   Never replace the entire folder when updating. Keep your songs and Samples.
2. Eject safely. Connect an optional USB MIDI synth, insert the stick in
   THEA1200 and start Pandory Desktop (Linux) from Media Access.
3. In the desktop file manager open the USB drive, open Phase1200 and
   double-click PHASE 1200. The file may appear as PHASE 1200.desktop.
   Choose Launch if prompted. If the launcher opens as text or is blocked,
   run this in the Pandory Desktop terminal

       sh /run/media/usb/Phase1200/Start.sh

Press Space for First Light. Try F3, Jungle Pads, Enter, then Space.
Press F2 to record slices from Z S X D C V G B H N J M Q 2 W 3.
F4 saves a named project on the stick. Ctrl+T takes a snapshot.
See Controls.txt for import, MIDI and editing. Ctrl+Q opens Exit.
Shut down THEA1200 fully before removing the USB stick.

This is an independent Linux app. It needs a working Pandory1200 Desktop
with X11, SDL2, ALSA and the USB mounted at /run/media/usb. No changes
to Pandory or the Media Access menu are required. If audio fails, check
phase1200.log in this folder. The external synth needs its own audio output.

https://github.com/JasonByers85/phase1200
