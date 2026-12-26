#!/bin/sh
# Launch inside Pandory Desktop, as the normal desktop user.
set -eu
cd /run/media/usb/Phase1200 || exit 1
export PATH=/bin:/usr/bin:/sbin:/usr/sbin
log=phase1200.log
if [ -w . ]; then exec > "$log" 2>&1; fi
echo "PHASE 1200 / Pandory Desktop"
echo "DISPLAY=${DISPLAY:-unset}"
ls -l /dev/snd/midi* 2>/dev/null || echo "No raw MIDI node at launch"
if [ -z "${DISPLAY:-}" ]; then
 echo "Start Pandory Desktop (Linux) first."
 exit 1
fi
export SDL_VIDEODRIVER=x11 SDL_AUDIODRIVER=alsa SDL_RENDER_DRIVER=software
# FAT permissions vary. Run the program from the private session directory.
tmp=$(mktemp -d /tmp/phase1200.XXXXXX) || exit 1
trap 'rm -f "$tmp/phase1200"; rmdir "$tmp"' EXIT
cp phase1200 "$tmp/phase1200"
chmod 700 "$tmp/phase1200"
rc=0
"$tmp/phase1200" || rc=$?
echo "Exit $rc"
if [ "$rc" -ne 0 ] && [ -x /usr/bin/xterm ]; then
 /usr/bin/xterm -title "PHASE 1200 startup log" -geometry 88x18 -e /bin/sh -c 'cat phase1200.log; echo "Press Enter to close"; read line' || :
fi
exit "$rc"
