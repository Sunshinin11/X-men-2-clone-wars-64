#!/bin/bash
# faz_pacote.sh PECAS PROGRAMA DESTINO : monta o ZIP do gerador de ROM para Windows (roda no Linux, com o zip)
#   PECAS     tem python/ (CPython 3.12 para Windows) e tools/ (as da libdragon, e bake-audio e trim-audio, de tools/n64_bake_audio.cpp e n64_trim_audio.cpp).
#             As ferramentas sao compiladas com o mingw-w64 (-static) e o utf8.rc daqui, para aceitar pastas com acento.
#   PROGRAMA  tem xmen2_heavy_60_opt.elf.stripped, .elf.sym, libdragon.version e intro/*.sprite, como saem da compilacao da ROM
#   DESTINO   onde o ZIP fica
set -e; A=$(realpath "$1"); E=$(realpath "$2"); mkdir -p "$3"; Z=$(realpath "$3"); cd "$(dirname "$0")/../.."
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; P="$T/X-Men 2 64 - ROM Builder"; mkdir -p "$P/bin/engine/intro" "$P/bin/scripts" "$P/bin/tools"
cp -rL "$A/python" "$P/bin/"; for t in mkdfs n64tool ed64romconfig bake-audio trim-audio; do cp "$A/tools/$t.exe" "$P/bin/tools/"; done
cp tools/windows/*.py "$P/bin/scripts/"; cp "tools/windows/BUILD ROM.bat" "$P/"; sed 's/$/\r/' tools/windows/README.txt > "$P/README.txt"
cp "$E/libdragon.version" "$P/bin/engine/"; cp "$E"/intro/dragon[1-4].sprite "$P/bin/engine/intro/"
cp "$E/xmen2_heavy_60_opt.elf.stripped" "$E/xmen2_heavy_60_opt.elf.sym" "$P/bin/engine/"
cd "$T"; rm -f "$Z/X-Men-2-64-ROM-Builder-Windows.zip"; zip -9 -q -r "$Z/X-Men-2-64-ROM-Builder-Windows.zip" *; ls -la "$Z/X-Men-2-64-ROM-Builder-Windows.zip"
