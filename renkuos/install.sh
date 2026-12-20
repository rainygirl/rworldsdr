#!/bin/sh
# Installs R WorldSDR on RenkuOS / Haiku:
#   ./install.sh            build here with make, or use dist/<arch>/ if there is no compiler
# The app goes to ~/config/non-packaged/apps with its data/ folder next to it,
# and gets a Deskbar Applications menu entry (first time: after a reboot).
set -e
cd "$(dirname "$0")"
NAME=rworldsdr
if command -v g++ >/dev/null 2>&1 && [ -z "$USE_DIST" ]; then
	make
	BIN=$NAME
else
	BIN=dist/$(getarch)/$NAME
	cp "$BIN" /tmp/$NAME && BIN=/tmp/$NAME
	rc -o /tmp/$NAME.rsrc src/app.rdef
	xres -o "$BIN" /tmp/$NAME.rsrc
	chmod +x "$BIN"
	mimeset -f "$BIN"
fi
APPS="$HOME/config/non-packaged/apps/R WorldSDR"
mkdir -p "$APPS/data"
cp "$BIN" "$APPS/R WorldSDR"
cp data/receivers.json data/flags.bin data/flags@2x.bin "$APPS/data/"
FONTS=$HOME/config/non-packaged/data/fonts/ttfonts
mkdir -p "$FONTS"
for f in fonts/*.ttf; do cp "$f" "$FONTS/RWorldSDR-$(basename "$f")"; done
mimeset -f "$APPS/R WorldSDR"
MENU=/boot/system/non-packaged/data/deskbar/menu/Applications
mkdir -p "$MENU"
LINK="$MENU/R WorldSDR"
[ "$(readlink "$LINK" 2>/dev/null)" = "$APPS/R WorldSDR" ] || ln -sf "$APPS/R WorldSDR" "$LINK"
echo "installed: $APPS/R WorldSDR"
