# PHASE 1200

A sample and MIDI tracker for **THEA1200 running Pandory1200 Desktop**. Chop a break, record chords on the computer keyboard and arrange patterns into a song. Use the built-in FM preview or send notes to a USB MIDI synth like the M-VAVE FM-1.

[**Download the USB ZIP**](https://github.com/JasonByers85/phase1200/releases/latest/download/PHASE-1200-Pandory.zip) · [Releases](https://github.com/JasonByers85/phase1200/releases) · [Controls](docs/Controls.txt)

![PHASE tracker with four sample tracks and eight MIDI tracks](docs/preview.png)

## Install on THEA1200

1. Check that [Pandory1200 Desktop](https://teampandory.itch.io/pandory1200) opens on your machine.
2. Download **PHASE-1200-Pandory.zip** from Releases. Extract it on your computer. Drag the **Phase1200** folder to the USB root, beside **Pandory**.
3. Eject safely. Connect your optional synth, insert the USB stick and launch **Pandory Desktop (Linux)** from Media Access.
4. Open **USB Stick → Phase1200** in the desktop file manager. Double-click **PHASE 1200** and choose **Launch** if prompted. Press **Space** to play First Light.

The existing Pandory folder stays untouched. The ZIP adds a desktop launcher inside Phase1200. It does **not** create a Media Access entry or boot straight into PHASE. GitHub's automatic source archives require compilation.

If the desktop blocks the launcher or opens it as text, run this from a terminal **inside Pandory Desktop**.

```sh
sh /run/media/usb/Phase1200/Start.sh
```

**Updating?** Back up Phase1200. Merge the new files, keeping your own projects and Samples folder. Replacing the whole folder can erase your work. Quit with **Ctrl+Q** and shut down THEA1200 before removing the stick.

## Make your first break

1. Press **F3**, select **Jungle Pads**, press **Enter**, then **Space**. You have a 16-row loop at 168 BPM.
2. Play the slices on **Z S X D C V G B H N J M Q 2 W 3**. Press **F2** to record, then **F2** again to finish the take.
3. Stop playback. Use **Double pattern** twice to make four independently editable bars. Select M1 and record a melody across all 64 rows.
4. **F4** saves a named project with its sample bank. **Ctrl+Shift+S** makes a new copy. **Ctrl+T** takes a numbered snapshot.

To chop your own loop, put a WAV or mono 8SVX in `Phase1200/Samples`. Select S1–S4, press **Shift+F9** and open the file. Select the loop and press **B**. Choose 4, 8 or 16 slices and drag the gold markers. **Enter** adds pads in free slots. **P** also creates a fresh pattern.

![Breakbeat slicer with adjustable markers and 16 playable pads](docs/slice.png)

## Recording and playback

- Four monophonic sample tracks share a 64-slot instrument bank. Each note remembers its instrument. **Ctrl+I** opens the bank.
- Eight MIDI tracks record up to four notes per cell with individual lengths. **F6** cycles outputs and local preview. **F7** tests the active channels. Channel routing and polyphony depend on the synth firmware.
- Patterns have 1–128 rows. Drag to select blocks, copy across patterns or duplicate below. **F8** opens song order and repeats.
- Listen to the sample tracks through THEA1200. Monitor hardware MIDI parts at the synth's audio output. If the title shows **NO PCM**, check `Phase1200/phase1200.log` after quitting.

## Compatibility

This release targets the ARM hard-float Linux desktop supplied with Pandory1200. It expects X11, SDL2, ALSA and a writable USB mount at `/run/media/usb`. It includes no operating system, ROMs, emulator or modified Pandory files. The app runs as a normal desktop user.

The packaged binary has been tested under ARM emulation. Physical HDMI audio, mouse activation of the desktop launcher and USB MIDI still need verification on a stock installation. Older PHASE versions may not open projects that use the instrument bank or MIDI chords.

## From source

Install a C compiler, Make, SDL2 development files with `sdl2-config`, and Python 3. Run these commands from the repository root.

| Command | Result |
| --- | --- |
| `make run` | Build and run the SDL desktop tracker in a separate session directory |
| `make check` | Run tracker tests with dummy video and audio on temporary demo copies |
| `make web` | Build the offline browser edition in `dist/Phase-1200.html` |
| `make build/phase-fb` | Build the optional Linux framebuffer version with shared SDL audio |

The browser edition uses system fonts and Web Audio. Web MIDI needs a compatible browser and permission. File saving may download a copy. The framebuffer build requires a dedicated foreground session with display and input access. It is separate from the desktop ZIP.

For the USB package, build on an ARM hard-float Linux system compatible with the target desktop, or cross-compile with matching SDL2 headers and ARM libraries. Run `make usb` with that desktop build in `build/phase1200`. The packager accepts only ARM Linux hard-float executables linked to SDL2. See [build notes](docs/Building.md) and [third-party credits](NOTICE.md).
