#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Puts the map where an ordinary bbport start (Steam entry, desktop, terminal) finds it:
#   $XDG_DATA_HOME/yharnam-map/                               library, map data, map.log, pins.json (markers)
#   $XDG_DATA_HOME/vulkan/implicit_layer.d/yharnam_map.json   layer manifest, idle unless YHARNAM_MAP=1
#   <AppImage>.env                                            variables the AppImage runtime reads by itself
# The AppImage, the port's files and Steam's configuration are not touched.
#
#   ./install.sh "Map Of Yharnam ... .zip"   first time: takes the map data out of the mod's archive
#   ./install.sh                             again, with the data already there
#   ./install.sh remove                      takes everything away but your markers
# BBPORT_APPIMAGE names the AppImage if it is not ~/Applications/Bloodborne-bbport-x86_64.AppImage.
set -eu
here=$(cd "$(dirname "$(readlink -f "$0")")" && pwd)
share=${XDG_DATA_HOME:-$HOME/.local/share}
app=${BBPORT_APPIMAGE:-$HOME/Applications/Bloodborne-bbport-x86_64.AppImage}
dir=$share/yharnam-map
manifest=$share/vulkan/implicit_layer.d/yharnam_map.json
env=$app.env
die() { echo "$*" >&2; exit 1; }

! pgrep -x bb-probe >/dev/null || die 'The game is running. Close it first.'
# Only our own lines leave the .env; anything else in it stays.
others=$([[ -f $env ]] && grep -v '^YHARNAM_MAP' "$env" || true)

if [[ ${1:-} == remove ]]; then
  rm -f "$manifest" "$dir"/{libyharnam_map.so,map.log,yharnam.art,yharnam.map,yharnam.marks} "$dir"/LICENSE*.txt
  rmdir "$dir" 2>/dev/null || true
  if [[ -n $others ]]; then printf '%s\n' "$others" > "$env"; else rm -f "$env"; fi
  echo 'The map is removed.'
  [[ ! -f $dir/pins.json ]] || echo "Your markers stay in $dir/pins.json"
  exit 0
fi

[[ -e $app ]] || die "No AppImage at $app; name it with BBPORT_APPIMAGE=..."
[[ -e $here/out/libyharnam_map.so ]] || die 'Not built yet: run make first.'
files=(yharnam.art yharnam.map yharnam.marks)
if [[ -n ${1:-} ]]; then
  [[ -f $1 ]] || die "No such file: $1"
  mkdir -p "$here/data"
  # Only the data and its licences: the archive's programs stay in it.
  for f in "${files[@]}" LICENSE.txt LICENSE-imgui.txt LICENSE-json.txt; do
    unzip -p "$1" "bin/Map of Yharnam/$f" > "$here/data/$f.new" || die "$f is not in $1"
    mv -f "$here/data/$f.new" "$here/data/$f"
  done
fi
for f in "${files[@]}"; do
  [[ -s $here/data/$f ]] || die "No map data. Give the mod's archive: ./install.sh 'Map Of Yharnam v1.2 (BB Port) ... .zip'"
done

mkdir -p "$dir" "${manifest%/*}"
cp --reflink=auto -f "$here"/data/* "$dir/"
cp -f "$here/out/libyharnam_map.so" "$dir/.new.so"
mv -f "$dir/.new.so" "$dir/libyharnam_map.so"
sed "s|\"../out/libyharnam_map.so\"|\"$dir/libyharnam_map.so\"|" "$here/layer/yharnam_map.json" > "$manifest.new"
mv -f "$manifest.new" "$manifest"
{
  [[ -z $others ]] || printf '%s\n' "$others"
  printf 'YHARNAM_MAP=1\nYHARNAM_MAP_DATA="%s"\nYHARNAM_MAP_LOG="%s"\nYHARNAM_MAP_STATE="%s"\n' \
    "$dir" "$dir/map.log" "$dir/pins.json"
} > "$env.new"
mv -f "$env.new" "$env"
echo "Installed: $dir"
