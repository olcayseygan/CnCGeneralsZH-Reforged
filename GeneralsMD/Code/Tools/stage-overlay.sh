#!/usr/bin/env bash
#	Copyright 2026 İlyas Akın
#	Additional terms under GNU GPL section 7 apply: see LICENSE.md.
#
#	This program is free software: you can redistribute it and/or modify
#	it under the terms of the GNU General Public License as published by
#	the Free Software Foundation, either version 3 of the License, or
#	(at your option) any later version.
#
#	This program is distributed in the hope that it will be useful,
#	but WITHOUT ANY WARRANTY; without even the implied warranty of
#	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
#	GNU General Public License for more details.
#
#	You should have received a copy of the GNU General Public License
#	along with this program.  If not, see <http://www.gnu.org/licenses/>.
#
# Stages the fork's overlay (P1, decision 9): the folder the game searches before its install root,
# exactly as the app bundle will carry it in Contents/Resources/Overlay. One script, so the build's
# zh_overlay target, the app bundle and every harness (replay-check.sh, overlay-crc-check.sh,
# root-readonly-check.sh, packaging-resolution-check.sh) stage the same files the same way.
#
#   stage-overlay.sh <Code/Data> <Run folder, or ""> <out> [--dev]
#
# The shipped overlay, from generals' Windows post-build list (CMakeLists.txt) less what package.bat
# leaves out, as P1 inferred it (to be confirmed against upstream's release tooling):
#   Data/INI/, Data/Patch.str, Data/Cursors/, Data/Audio/, Data/Scripts/, Data/Turkish/, Data/German/,
#   Data/Ukrainian/, Data/Russian/, Data/French/, Data/Arabic/, Data/Persian/, Install_Final.bmp, Art/Textures/, Art/W3D/, Window/, Maps/
# A folder the post-build list gains has to be added here too: Art/W3D is in the multiplayer INI CRC
# (GameEngine.cpp's checksumModels), and an overlay without it was refused by every Windows player.
# and the fork's art archives, Reforged*.big from the Run folder when vendor.sh has fetched them,
# LINKED here (1.65 GB): the bundle step copies them through the links.
# --dev stages the development-only folders instead, Scenarios/ and Cinema/ (-scenario, -cinema),
# which never ship: a second overlay the tools pass, so E1 runs exactly the shipped one.
#
# <out> is removed and made anew first, so every file is written into a folder of its own and never
# through a link (the lesson of P1 step 2's incident).
set -euo pipefail

if [ $# -lt 3 ]; then
	echo "usage: $0 <Code/Data> <Run folder, or \"\"> <out> [--dev]" >&2
	exit 2
fi
data="$(cd "$1" && pwd)"
run="${2:-}"
out="$3"
dev="${4:-}"

rm -rf -- "$out"
mkdir -p "$out"

copy() {	# copy <file or folder under Code/Data> <where under out>
	local src="$data/$1" dst="$out/$2"
	if [ -d "$src" ]; then
		mkdir -p "$dst"
		( cd "$src" && find . -type f ! -name '._*' ) | while IFS= read -r f; do
			mkdir -p "$(dirname "$dst/$f")"
			cp -- "$src/$f" "$dst/$f"
		done
	elif [ -f "$src" ]; then
		mkdir -p "$(dirname "$dst")"
		cp -- "$src" "$dst"
	fi
}

if [ "$dev" = "--dev" ]; then
	copy Scenarios Scenarios
	copy Cinema Cinema
else
	copy INI Data/INI
	# CRLF, as a Windows build ships them: the multiplayer INI CRC reads each line with its carriage return,
	# so LF masters would give another CRC and no join with a Windows player (.gitattributes). A checkout
	# made before that attribute keeps its LF files, so they are converted here, as git converts: each LF
	# not already after a CR, and a last line without one left as it is. A CRLF checkout is unchanged.
	command -v perl > /dev/null || { echo "stage-overlay: perl is needed to write the INI files with CRLF" >&2; exit 1; }
	find "$out/Data/INI" -type f -exec perl -pi -e 's/(?<!\r)\n/\r\n/' {} +
	copy Patch.str Data/Patch.str
	copy Cursors Data/Cursors
	# the fork's own sound files, opened loose; in no checksum
	copy Audio Data/Audio
	copy Scripts Data/Scripts
	copy Turkish Data/Turkish
	copy German Data/German
	copy Ukrainian Data/Ukrainian
	copy Russian Data/Russian
	copy French Data/French
	copy Arabic Data/Arabic
	copy Persian Data/Persian
	copy Install_Final.bmp Install_Final.bmp
	copy Art/Textures Art/Textures
	# the fork's own models: their names and bytes are in the multiplayer INI CRC
	copy Art/W3D Art/W3D
	copy Window Window
	# the fork's own maps, byte for byte on every platform (.gitattributes); no folder until the first
	copy Maps Maps
	# The string tables and the window layouts go CRLF the same way: the online sign-in holds every
	# shipped file to the Windows release's sha256, and an LF Patch.str was refused as "not the one the
	# game shipped with" (issue 319).
	find "$out/Data" "$out/Window" -type f \( -iname '*.str' -o -iname '*.wnd' -o -iname '*.txt' \) \
		-exec perl -pi -e 's/(?<!\r)\n/\r\n/' {} +
	if [ -n "$run" ] && [ -d "$run" ]; then
		for big in "$run"/Reforged*.big; do
			[ -f "$big" ] && ln -s "$(cd "$(dirname "$big")" && pwd)/$(basename "$big")" "$out/$(basename "$big")"
		done
	fi
fi
touch "$out.staged"	# beside, not inside: the game would see a file inside as a loose file
