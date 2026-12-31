#!/usr/bin/env bash
# The layer in a stand-in for the game: no window, no bbport. VVL=dir adds the validation layer
# (an extracted vulkan-validation-layers package). Pictures: out/test/*.png
set -u; R=$(cd "$(dirname "$0")/.." && pwd); T=$R/out/test; mkdir -p "$T"; bad=0
export XDG_DATA_HOME=$T/share SDL_VIDEODRIVER=dummy YHARNAM_MAP=1 YHARNAM_MAP_DATA=$R/data VK_ADD_LAYER_PATH=$R/layer VK_INSTANCE_LAYERS=VK_LAYER_YHARNAM_map
if [[ -n ${VVL:-} ]]; then export VK_ADD_LAYER_PATH=$R/layer:$VVL/usr/share/vulkan/explicit_layer.d LD_LIBRARY_PATH=$VVL/usr/lib VK_INSTANCE_LAYERS=VK_LAYER_YHARNAM_map:VK_LAYER_KHRONOS_validation; fi
for f in 44:3440:1440 50:1920:1080 64:1280:800; do IFS=: read -r fmt w h <<< "$f"; rm -f "$T"/*.rgba
  "$R/out/mock-game" "$T" "$fmt" "$w" "$h" > "$T/log-$fmt.txt" 2>&1; rc=$?; [[ $rc == 2 ]] && { echo "format $fmt: skipped"; continue; }
  n=$(grep -c 'Validation Error' "$T/log-$fmt.txt"); grep -q 'switched off' "$T/log-$fmt.txt" && rc=9
  python3 -I - "$T" "$fmt" "$w" "$h" <<'P' || rc=8
import sys,os
from PIL import Image
t,f,w,h=sys.argv[1],int(sys.argv[2]),int(sys.argv[3]),int(sys.argv[4]); r={}
for n in ('closed','open','zoomed','after'):
    b=open(f'{t}/{n}.rgba','rb').read()
    if f==64:
        import array; a=array.array('I',b); b=bytes(x for v in a for x in ((v>>2)&255,(v>>12)&255,(v>>22)&255,255)); i=Image.frombytes('RGBA',(w,h),b)
    else: i=Image.frombytes('RGBA',(w,h),b,'raw','BGRA')
    i=i.convert('RGB'); r[n]=i
    if n in('open','zoomed'): i.save(f'{t}/{n}-{f}.png',compress_level=1)
one=lambda i:len(i.resize((64,64)).getcolors(9999))==1
assert one(r['closed']) and one(r['after']),'the game picture is changed while the map is closed'
assert not one(r['open']) and r['open'].tobytes()!=r['zoomed'].tobytes(),'no map'
P
  echo "format $fmt ${w}x$h: exit $rc, validation errors $n"; [[ $rc == 0 && $n == 0 ]] || bad=1
done; rm -f "$T"/*.rgba
"$R/out/mock-game" "$T" 44 640 360 pad > "$T/log-pad.txt" 2>&1 || bad=1; cat "$T/log-pad.txt"; grep -q 'Validation Error' "$T/log-pad.txt" && bad=1
"$R/out/mock-game" "$T" 44 640 360 travel > "$T/log-travel.txt" 2>&1 || bad=1; cat "$T/log-travel.txt"; grep -q 'Validation Error' "$T/log-travel.txt" && bad=1
echo '{"beacons":[{"page":0,"x":-90,"y":90},{"page":0,"x":-30,"y":130}],"markers":[{"page":0,"stamp":3,"x":-75,"y":90}],"points":["BOSS","HUNTER","PERSON","KEY","DOOR","NOTE","INSIGHT","WEAPON","ATTIRE","TOOL","RUNE","GEM","STONE","VIAL","SUPPLY","RITUAL"],"compass":{"points":true}}' > "$T/compass.json"
for f in 44:3440:1440 50:1920:1080 44:1280:800; do IFS=: read -r fmt w h <<< "$f"
  YHARNAM_MAP_STATE=$T/compass.json "$R/out/mock-game" "$T" "$fmt" "$w" "$h" compass > "$T/log-compass.txt" 2>&1 || bad=1; echo "compass ${w}x$h"; cat "$T/log-compass.txt"
  grep -q 'Validation Error\|switched off' "$T/log-compass.txt" && bad=1
  python3 -I - "$T" "$w" "$h" <<'P' || bad=1
import sys
from PIL import Image
t,w,h=sys.argv[1],int(sys.argv[2]),int(sys.argv[3]); r=[]
for n in ('north','east'):
    i=Image.frombytes('RGBA',(w,h),open(f'{t}/compass-{n}.rgba','rb').read(),'raw','BGRA').convert('RGB'); r.append(i.tobytes()); i.save(f'{t}/compass-{n}-{w}.png',compress_level=1)
assert r[0]!=r[1],'the compass does not turn'
P
done; rm -f "$T"/*.rgba
YHARNAM_MAP_PAD=0 "$R/out/mock-game" "$T" 44 640 360 pad > "$T/log-pad0.txt" 2>&1 || bad=1; grep -E 'ok|FAIL|failed' "$T/log-pad0.txt"
exit $bad
