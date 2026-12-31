#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Puts the map where an ordinary bbport start (Steam entry, desktop, terminal) finds it:
#   $XDG_DATA_HOME/yharnam-map/                         library, map data, map.log
#   $XDG_DATA_HOME/vulkan/implicit_layer.d/yharnam_map.json   layer manifest, idle unless YHARNAM_MAP=1
#   <AppImage>.env                                      variables the AppImage runtime reads by itself
# The AppImage, the port's files and Steam's configuration are not touched. Undo: ./install.sh remove
set -eu
here=$(cd "$(dirname "$(readlink -f "$0")")" && pwd); share=${XDG_DATA_HOME:-$HOME/.local/share}
app=${BBPORT_APPIMAGE:-$HOME/Applications/Bloodborne-bbport-x86_64.AppImage}
dir=$share/yharnam-map manifest=$share/vulkan/implicit_layer.d/yharnam_map.json env=$app.env
if pgrep -x bb-probe >/dev/null; then echo 'Gra działa. Najpierw ją zamknij.' >&2; exit 1; fi
# Only our own lines leave the .env; anything else in it stays.
others=$( [[ -f $env ]] && grep -v '^YHARNAM_MAP' "$env" || true )
if [[ ${1:-} == remove ]]; then
  rm -f "$manifest" "$dir"/{libyharnam_map.so,map.log,yharnam.art,yharnam.map,yharnam.marks} "$dir"/LICENSE*.txt; rmdir "$dir" 2>/dev/null || true
  if [[ -n $others ]]; then printf '%s\n' "$others" > "$env"; else rm -f "$env"; fi
  echo 'Mapa odinstalowana.'; exit 0
fi
for f in "$here/out/libyharnam_map.so" "$here/data/yharnam.art" "$here/data/yharnam.map" "$app"; do [[ -e $f ]] || { echo "Brak pliku: $f" >&2; exit 1; }; done
mkdir -p "$dir" "${manifest%/*}"
cp --reflink=auto -f "$here"/data/* "$dir/"; cp -f "$here/out/libyharnam_map.so" "$dir/.new.so"; mv -f "$dir/.new.so" "$dir/libyharnam_map.so"
sed "s|\"../out/libyharnam_map.so\"|\"$dir/libyharnam_map.so\"|" "$here/layer/yharnam_map.json" > "$manifest.new"; mv -f "$manifest.new" "$manifest"
{ [[ -z $others ]] || printf '%s\n' "$others"; printf 'YHARNAM_MAP=1\nYHARNAM_MAP_DATA="%s"\nYHARNAM_MAP_LOG="%s"\n' "$dir" "$dir/map.log"; } > "$env.new"; mv -f "$env.new" "$env"
echo "Zainstalowano: $dir, $manifest, $env"
