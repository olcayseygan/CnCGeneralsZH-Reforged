#!/usr/bin/env bash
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
# Lays out Zero Hour and Generals from an install medium or an existing install, without installing or Wine.
#
#   ./extract-game.sh [--disc <iso|folder>]... <source> [target]
#
#   source  an .iso, a mounted disc, or a folder holding an install (a copy of a Windows one)
#   target  the Zero Hour folder to fill; default ~/Games/Command & Conquer Generals Zero Hour, after asking
#   --disc  a further disc of the same set (Generals' second disc); asked for when it is needed and not given
#
# Zero Hour's files go into target, Generals' into target/ZH_Generals, where the game looks (README.md,
# "Where it looks for Zero Hour"). Run it once per game when the games are on separate media.
#
# Media come in two kinds:
#   Windows Installer (the retail Generals and Zero Hour discs): a .msi with Data1.cab, Data2.cab ... beside it,
#     Generals' Data2.cab on its second disc. Needs msiinfo (msitools) and cabextract.
#   InstallShield (data1.hdr + data1.cab, e.g. The First Decade): needs unshield.
# An .iso needs 7z or bsdtar.

set -euo pipefail

DEFAULT_TARGET="$HOME/Games/Command & Conquer Generals Zero Hour"

say() { echo "[extract] $*"; }
fail() { echo "[extract] ERROR: $*" >&2; exit 1; }
confirm() {
  local answer
  read -r -p "[extract] $1 [y/N] " answer || true
  [[ $answer == [yY] || $answer == [yY][eE][sS] ]]
}

usage() { echo "usage: $0 [--disc <iso|folder>]... <iso|folder> [target]   (default target: $DEFAULT_TARGET)" >&2; exit 2; }

extra_discs=()
args=()
while [ $# -gt 0 ]; do
  case "$1" in
    --disc) [ $# -ge 2 ] || usage; extra_discs+=("$2"); shift 2 ;;
    --disc=*) extra_discs+=("${1#--disc=}"); shift ;;
    -h|--help) usage ;;
    *) args+=("$1"); shift ;;
  esac
done
[ ${#args[@]} -ge 1 ] && [ ${#args[@]} -le 2 ] || usage
source=${args[0]}
[ -e "$source" ] || fail "\"$source\" does not exist."
for d in ${extra_discs[@]+"${extra_discs[@]}"}; do
  [ -e "$d" ] || fail "\"$d\" does not exist."
done

if [ ${#args[@]} -eq 2 ]; then
  target=${args[1]}
else
  target=$DEFAULT_TARGET
  confirm "Extract to \"$target\"?" || fail "cancelled; name a target as the second argument."
fi
# Retail data must stay outside this source checkout, even if the chosen path uses a symlink. Checked on
# the nearest folder that exists before anything is made, so a refused run leaves no empty folder, and
# again once the target is real, for a path that climbs back with "..".
repo=$(CDPATH= cd "$(dirname "$0")" && pwd -P)
refuse_inside_repo() {
  case "$1/" in
    "$repo/"*) fail "choose a target outside the source checkout (for example $DEFAULT_TARGET)." ;;
  esac
}
existing=$target
rest=
while [ ! -d "$existing" ]; do
  rest="/$(basename "$existing")$rest"
  existing=$(dirname "$existing")
done
refuse_inside_repo "$(CDPATH= cd "$existing" && pwd -P)$rest"
mkdir -p "$target"
target=$(CDPATH= cd "$target" && pwd -P)
refuse_inside_repo "$target"

# Scratch space beside the target: a DVD's worth of files would not fit a RAM-backed /tmp.
work=$(mktemp -d "$(dirname "$target")/.extract-game.XXXXXX")
# files unpacked from a read-only disc keep their read-only modes; make them removable again
trap 'chmod -R u+w "$work" 2>/dev/null; rm -rf "$work"' EXIT

# --- the medium's files ---
# unpack_disc <iso|folder>: prints the folder holding that disc's files (runs in a subshell: no globals)
unpack_disc() {
  local src=$1 out rc
  if [ -d "$src" ]; then
    CDPATH= cd "$src" && pwd -P
    return
  fi
  out=$(mktemp -d "$work/disc.XXXXXX")
  say "unpacking $src" >&2
  if command -v 7z >/dev/null 2>&1; then
    # 7z exits 1 on warnings (an ISO with both ISO 9660 and UDF headers, data after the payload): not fatal
    rc=0
    7z x -y -bd -o"$out" "$src" >/dev/null || rc=$?
    [ $rc -le 1 ] || fail "7z could not unpack \"$src\" (exit $rc)."
  elif command -v bsdtar >/dev/null 2>&1; then
    bsdtar -xf "$src" -C "$out" || fail "bsdtar could not unpack \"$src\"."
  else
    fail "unpacking an image needs 7z or bsdtar: sudo apt-get install 7zip (or p7zip-full), or mount it and pass the folder."
  fi
  chmod -R u+w "$out" 2>/dev/null || true
  echo "$out"
}

t=$(unpack_disc "$source")
trees=("$t")
for d in ${extra_discs[@]+"${extra_discs[@]}"}; do
  t=$(unpack_disc "$d")
  trees+=("$t")
done
tree=${trees[0]}

# InstallShield keeps the files in cabinets, one folder per component group; merged, the groups give back
# the installed tree.
have_headers=
while IFS= read -r -d '' header; do
  command -v unshield >/dev/null 2>&1 || fail "this is an InstallShield medium; install unshield (sudo apt-get install unshield)."
  merged="$work/merged"
  mkdir -p "$merged"
  say "unpacking the InstallShield cabinets beside $header"
  groups="$work/groups"
  rm -rf "$groups"
  unshield -d "$groups" x "$header" >/dev/null || fail "unshield could not unpack \"$header\"."
  for group in "$groups"/*/; do
    [ -d "$group" ] || continue
    cp -a "$group." "$merged/"
  done
  have_headers=1
done < <(find "${trees[@]}" -type f -iname 'data1.hdr' -print0)
[ -z "$have_headers" ] || tree=$merged

# Windows Installer: the cabinets hold the files under the MSI's file keys, not their names. The MSI's
# File, Component and Directory tables give each key its folder and name; its Media table names the
# cabinets, which may be spread over several discs.
# find_ci <name>: the first file of that name, any case, on any disc given so far
find_ci() {
  find "${trees[@]}" -type f -iname "$1" -print -quit 2>/dev/null
}
msi_layout() {
  local msi=$1 out=$2 tables="$work/msi-tables" cabs="$work/msi-cabs" keyed="$work/msi-keyed"
  local cab hit next missing=0 placed=0 lost=0 key rel
  command -v msiinfo >/dev/null 2>&1 \
    || fail "this is a Windows Installer medium; install msitools (sudo apt-get install msitools / brew install msitools)."
  command -v cabextract >/dev/null 2>&1 \
    || fail "this is a Windows Installer medium; install cabextract (sudo apt-get install cabextract / brew install cabextract)."
  say "reading $(basename "$msi")"
  rm -rf "$tables" "$cabs" "$keyed"
  mkdir -p "$tables" "$cabs" "$keyed" "$out"
  for t in File Component Directory Media; do
    msiinfo export "$msi" "$t" | tr -d '\r' > "$tables/$t.idt" || fail "msiinfo could not read the $t table of \"$msi\"."
  done

  # the cabinets, gathered into one folder so cabextract can follow files that run on into the next one
  while IFS= read -r cab; do
    [ -n "$cab" ] || continue
    if [ "${cab#\#}" != "$cab" ]; then
      msiinfo extract "$msi" "${cab#\#}" > "$cabs/${cab#\#}" || fail "msiinfo could not take \"${cab#\#}\" out of \"$msi\"."
      continue
    fi
    hit=$(find_ci "$cab")
    while [ -z "$hit" ]; do
      next=
      # from the terminal: this loop's own input is the list of cabinets
      read -r -p "[extract] $cab is on another disc: its .iso or folder (empty to go on without it): " next < /dev/tty || true
      [ -n "$next" ] || break
      [ -e "$next" ] || { say "\"$next\" does not exist."; continue; }
      next=$(unpack_disc "$next") || continue
      trees+=("$next")
      hit=$(find_ci "$cab")
    done
    if [ -z "$hit" ]; then
      say "$cab is missing; the files in it will be missing too."
      missing=1
      continue
    fi
    cp "$hit" "$cabs/$cab"
  done < <(awk -F'\t' 'FNR > 3 && $4 != "" { print $4 }' "$tables/Media.idt")

  say "unpacking the cabinets"
  for cab in "$cabs"/*; do
    [ -f "$cab" ] || continue
    # a file begun in the previous cabinet comes out with that one; cabextract complains here, harmlessly
    cabextract -q -d "$keyed" "$cab" >/dev/null 2>&1 || true
  done

  # key <tab> path: Directory DefaultDir is "target:source", each "short|long"; "." is the parent itself
  while IFS=$'\t' read -r key rel; do
    if [ -f "$keyed/$key" ]; then
      mkdir -p "$out/$(dirname "$rel")"
      mv -f "$keyed/$key" "$out/$rel"
      placed=$((placed + 1))
    else
      lost=$((lost + 1))
      [ $lost -gt 10 ] || say "not in the cabinets: $rel"
    fi
  done < <(awk -F'\t' '
    function longname(s,   a, n) { sub(/:.*/, "", s); n = split(s, a, "|"); return a[n] }
    function dirpath(d,   p, s, guard) {
      p = ""
      while (d != "" && guard++ < 64) {
        s = dname[d]
        if (dparent[d] == "" || dparent[d] == d) break      # TARGETDIR, "SourceDir"
        if (s != "." && s != "") p = s "/" p
        d = dparent[d]
      }
      return p
    }
    FNR <= 3 { next }
    FILENAME ~ /Directory\.idt$/ { dparent[$1] = $2; dname[$1] = longname($3); next }
    FILENAME ~ /Component\.idt$/ { cdir[$1] = $3; next }
    FILENAME ~ /File\.idt$/      { print $1 "\t" dirpath(cdir[$2]) longname($3) }
  ' "$tables/Directory.idt" "$tables/Component.idt" "$tables/File.idt")
  [ $lost -le 10 ] || say "... $((lost - 10)) more not in the cabinets."
  if [ $lost -gt 0 ]; then say "laid out $placed files from $(basename "$msi"), $lost missing"
  else say "laid out $placed files from $(basename "$msi")"; fi
  [ $placed -gt 0 ] || fail "nothing came out of the cabinets of \"$msi\"."
  [ $missing -eq 0 ] || [ $lost -eq 0 ] || say "run it again with --disc <the other disc> to get the rest."
}

if [ -z "$have_headers" ]; then
  msi_n=0
  seen=
  while IFS= read -r -d '' msi; do
    # the same .msi on both discs of a set: once is enough
    lc=$(basename "$msi" | tr '[:upper:]' '[:lower:]')
    case "/$seen/" in *"/$lc/"*) continue ;; esac
    seen="$seen/$lc"
    msi_n=$((msi_n + 1))
    msi_layout "$msi" "$work/msi$msi_n"
  done < <(find "${trees[@]}" -type f -iname '*.msi' -print0)
  if [ $msi_n -gt 0 ]; then
    tree="$work/msi-all"
    mkdir -p "$tree"
    for i in $(seq 1 $msi_n); do cp -a "$work/msi$i/." "$tree/"; done
  fi
fi

# --- find each game by the archive it is known by ---
find_root() {
  local hit
  hit=$(find "$tree" -type f -iname "$1" -print -quit)
  [ -n "$hit" ] && dirname "$hit"
}
zero_hour=$(find_root 'INIZH.big' || true)
generals=$(find_root 'Textures.big' || true)
# an install whose Generals sits beside it, where the game itself would look
if [ -z "$generals" ] && [ -n "$zero_hour" ] && [ -d "$source" ]; then
  for beside in "$zero_hour/../Command & Conquer Generals" "$zero_hour/../Command & Conquer(tm) Generals"; do
    if [ -d "$beside" ] && [ -n "$(find "$beside" -maxdepth 1 -type f -iname 'Textures.big' -print -quit)" ]; then
      generals=$(CDPATH= cd "$beside" && pwd -P)
      break
    fi
  done
fi
# both in one folder: the game reads Generals from the Zero Hour folder itself, nothing to split
[ "$generals" != "$zero_hour" ] || generals=
if [ -z "$zero_hour" ] && [ -z "$generals" ]; then
  say "what is on \"$source\" (first levels):"
  { find "${trees[@]}" -maxdepth 2 | head -40 | sed 's/^/[extract]   /'; } || true
  fail "no INIZH.big (Zero Hour) or Textures.big (Generals) under \"$source\". Is it the install medium?"
fi

copy_into() {
  local from=$1 to=$2
  mkdir -p "$to"
  if [ -n "$(ls -A "$to" 2>/dev/null | grep -v -x ZH_Generals || true)" ]; then
    confirm "\"$to\" already has files. Overwrite the ones the medium also has?" || fail "cancelled."
  fi
  say "copying $(basename "$from") -> $to"
  # the Zero Hour folder's own copy of Generals stays out of the Zero Hour copy; files from a read-only
  # disc or install stay writable, so a second run can overwrite them
  find "$from" -mindepth 1 -maxdepth 1 ! -iname ZH_Generals -exec cp -Rp {} "$to/" \;
  chmod -R u+w "$to" 2>/dev/null || true
}

[ -z "$zero_hour" ] || copy_into "$zero_hour" "$target"
[ -z "$generals" ] || copy_into "$generals" "$target/ZH_Generals"

# --- what the game will find ---
has() { [ -n "$(find "$1" -maxdepth 1 -type f -iname "$2" -print -quit 2>/dev/null)" ]; }
missing=
has "$target" 'INIZH.big' || missing="$missing Zero Hour (INIZH.big)"
has "$target" 'Textures.big' || has "$target/ZH_Generals" 'Textures.big' || missing="$missing${missing:+,} Generals (Textures.big)"
if [ -n "$missing" ]; then
  say "done, but \"$target\" still lacks$missing: run this again with that game's medium and the same target."
  exit 0
fi
say "done: Zero Hour in \"$target\", Generals in ZH_Generals inside it."
say "a disc carries version 1.00; the engine is Zero Hour 1.04's, so a 1.04 install's files are the safer source."
if [ "$target" = "$DEFAULT_TARGET" ]; then
  say "the game finds this folder by itself."
else
  say "start the game with -root \"$target\", or choose this folder when it asks."
fi
