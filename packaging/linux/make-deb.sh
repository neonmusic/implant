#!/bin/bash
# Il pacchetto .deb di IMPLANT: il plugin VST3 e LV2 (per Sol DAW e le altre DAW), messo in /usr/lib/vst3 e /usr/lib/lv2.
#   Prima si compila (cmake --build build), poi:  packaging/linux/make-deb.sh  →  build/packages/implant_<versione>_amd64.deb
# Si installa con doppio clic, o con: sudo apt install ./implant_<versione>_amd64.deb
# Dentro non c'è niente di personale: i preset di fabbrica e le forme di Paula sono nel plugin. Va bene per il sito.
set -euo pipefail
umask 022 # file 644 e cartelle 755 nel pacchetto

ROOT=$(cd "$(dirname "$0")/../.." && pwd)
BUILD="$ROOT/${IMPLANT_BUILD:-build}"
OUT="$BUILD/packages"
ARTEFACTS="$BUILD/Implant_artefacts/Release"
VST3="$ARTEFACTS/VST3/IMPLANT.vst3"
LV2="$ARTEFACTS/LV2/IMPLANT.lv2"
VERSION=$(sed -n 's/^project(IMPLANT VERSION \([0-9.]*\)).*/\1/p' "$ROOT/CMakeLists.txt")
MAINTAINER=${IMPLANT_MAINTAINER:-"Neon <neon.music.distribution@gmail.com>"}

# Un plugin compilato a metà è vuoto: meglio fermarsi
for so in "$VST3/Contents/x86_64-linux/IMPLANT.so" "$LV2/libIMPLANT.so"; do
    if [ ! -s "$so" ] || [ "$(stat -c %s "$so")" -lt 3000000 ]; then
        echo "Manca IMPLANT compilato (o è vuoto): prima cmake --build $(basename "$BUILD")" >&2
        exit 1
    fi
done

mkdir -p "$OUT"
stage="$OUT/stage"
rm -rf "$stage"
mkdir -p "$stage/DEBIAN" "$stage/usr/lib/vst3" "$stage/usr/lib/lv2"
install -D -m 644 "$ROOT/LICENSE" "$stage/usr/share/doc/implant/copyright"

cp -rL "$VST3" "$stage/usr/lib/vst3/"
cp -rL "$LV2" "$stage/usr/lib/lv2/"
find "$stage/usr/lib" -name "*.so" -exec strip --strip-unneeded {} +
find "$stage/usr/lib" -type d -exec chmod 755 {} +
find "$stage/usr/lib" -type f -exec chmod 644 {} +

# Le librerie che servono, chieste al sistema (dpkg-shlibdeps)
work="$OUT/shlibs"
rm -rf "$work"
mkdir -p "$work/debian"
printf 'Source: implant\n\nPackage: implant\nArchitecture: amd64\n' > "$work/debian/control"
depends=$(cd "$work" && dpkg-shlibdeps -O "$stage/usr/lib/vst3/IMPLANT.vst3/Contents/x86_64-linux/IMPLANT.so" "$stage/usr/lib/lv2/IMPLANT.lv2/libIMPLANT.so" 2>/dev/null \
          | sed -n 's/^shlibs:Depends=//p')
rm -rf "$work"

cat > "$stage/DEBIAN/control" <<CONTROL
Package: implant
Version: $VERSION
Architecture: amd64
Maintainer: $MAINTAINER
Installed-Size: $(du -sk "$stage" | cut -f1)
Depends: $depends
Suggests: sol-daw
Section: sound
Priority: optional
Homepage: https://github.com/neonmusic/implant
Description: IMPLANT, a retro chip synth with a patchbay
 Plug a real-sounding console chip into the drawer: SID (Commodore 64),
 AY-3-8910 / YM2149 (Spectrum, Amstrad, MSX, Atari ST), Paula (Amiga) or
 POKEY (Atari 8-bit), with music-player tricks and a semi-modular patchbay.
 160 factory presets. VST3 and LV2 plugin for Sol DAW and other DAWs.
 Free software (GNU AGPL v3), made by Neon.
CONTROL

dpkg-deb --root-owner-group -Zxz --build "$stage" "$OUT/implant_${VERSION}_amd64.deb"
rm -rf "$stage"
ls -la "$OUT/implant_${VERSION}_amd64.deb"
