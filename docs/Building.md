# Building the USB archive

Use the SDL desktop build. It expects the host's SDL2 shared library and glibc. A newer Linux build host can introduce symbols missing from the target desktop. The release was cross-compiled for ARM hard-float with a glibc 2.31 baseline, using Zig 0.13 and the target SDL2 shared library as a link input.

For a matching cross-build set `SDL_INCLUDE` to the directory that contains SDL.h and `SDL_ARM` to the path of your target libSDL2-2.0.so.0 library. Header files and the library must be compatible. From the repository root run

```sh
mkdir -p build
zig cc -target arm-linux-gnueabihf.2.31 -mcpu=cortex_a7 -fPIC -pie \
  -I"$SDL_INCLUDE" -O2 -s src/phase.c src/vendor/cJSON.c \
  "$SDL_ARM" -lm -o build/phase1200-armhf
python3 tools/package.py usb --binary build/phase1200-armhf
```

The archive is `dist/PHASE-1200-Pandory.zip`. Only the explicitly listed binary, launcher, guides, notices and three stock demo projects are included. No USB contents are read by the packager.

Run `make check` with the host compiler. For a release, also test the extracted ARM executable on a matching system. The launcher copies the executable to a temporary directory to handle USB file permissions. It keeps the working directory on the USB so projects, sample imports and logs stay together.

## Hardware checklist

- Start from the USB file manager in Pandory Desktop. Check for PCM ON and listen to First Light.
- Load Jungle Pads, record slices, save a new project and reopen it.
- Connect a USB MIDI synth before launching. Use F6 and F7, then check separate channels with distinct patches.
- Quit, relaunch and confirm that the saved project is present. Shut down before moving the stick.
