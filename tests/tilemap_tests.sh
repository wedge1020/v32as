#!/bin/sh
# usage: tilemap_tests.sh path/to/v32as   (sh, grep, cmp)
# %tilemap _NAME "level.tmx" ["Layer"]: the constants, the label and the tiles
# %tilemap _NAME "ground.vmap" WIDTH [HEIGHT]: the same for a converted map
BIN=${1:-../bin/v32as}
cd "$(dirname "$0")" || exit 1
case $BIN in /*) ;; *) BIN=$OLDPWD/$BIN ;; esac
HERE=$(pwd)
T=${TMPDIR:-/tmp}/v32as_tilemap_test.$$; mkdir -p "$T"; trap 'rm -rf "$T"' EXIT
pass=0; fail=0
ok()  { pass=$((pass+1)); }
bad() { fail=$((fail+1)); echo "FAIL: $1"; }
cp -R "$HERE/tilemap" "$T/p"; cd "$T/p" || exit 1
# refused NAME SOURCE-LINE MESSAGE: the source does not assemble, and the message is at line 2
refused() {
  printf '_main: hlt\n%s\n' "$2" > e.asm
  "$BIN" e.asm -o e.vbin 2>"$T/err" && bad "$1 assembles" || { grep -q "e.asm:2.*error: .*$3" "$T/err" && ok || { bad "message for $1"; cat "$T/err"; }; }
}

"$BIN" play.asm -o play.vbin 2>"$T/err" && "$BIN" play.ref -o ref.vbin 2>>"$T/err" && cmp -s play.vbin ref.vbin && ok || { bad "play.asm differs from play.ref"; cat "$T/err"; }
"$BIN" -g play.asm -o g.vbin 2>"$T/err" && grep -q ',play.asm,2$' g.vbin.debug && ok || bad "-g"
"$BIN" -T play.asm 2>/dev/null > t.lst && "$BIN" -T play.ref 2>/dev/null | cmp -s - t.lst && ok || bad "-T listing differs"
"$BIN" -E -P play.asm > pp.asm 2>"$T/err" && "$BIN" pp.asm -o pp.vbin 2>>"$T/err" && cmp -s pp.vbin ref.vbin && ok || bad "-E output does not assemble to the same"
"$BIN" -C -o play.v32ob play.asm 2>"$T/err" && ok || bad "-C"
"$BIN" -MD play.asm -o md.vbin 2>"$T/err" && grep -q 'level.tmx' md.d && ok || bad "-MD does not list the map"
mkdir sub inc; mv level.tmx inc/; cp play.asm sub/
"$BIN" -I inc sub/play.asm -o i.vbin 2>"$T/err" && cmp -s i.vbin ref.vbin && ok || bad "the map through -I"
cp inc/level.tmx sub/; rm -r inc
"$BIN" sub/play.asm -o s.vbin 2>"$T/err" && cmp -s s.vbin ref.vbin && ok || bad "the map beside the source"
cp sub/level.tmx .

refused "a missing map" '%tilemap _m "nothere.tmx"' 'cannot find the map file "nothere.tmx"'
refused "a missing layer" '%tilemap _m "level.tmx" "Water"' 'has no layer "Water"; it has "Ground", "Walls"'
printf '<map width="2" height="2" tilewidth="8" tileheight="8"><layer name="a"><data encoding="csv">1,2</data></layer></map>\n' > short.tmx
refused "a damaged map" '%tilemap _m "short.tmx"' 'has 2 tiles, not 2 x 2'
printf '_main: hlt\n%%tilemap _m "level.tmx"\n%%tilemap _m "level.tmx" "Walls"\n' > e.asm
"$BIN" e.asm -o e.vbin 2>"$T/err" && bad "a name given twice assembles" || { grep -q "e.asm:3.*already a %tilemap named '_m'" "$T/err" && ok || bad "message for a name given twice"; }
refused "no name" '%tilemap "level.tmx"' "expected the map's name"
refused "a name that is no label" '%tilemap m "level.tmx"' "starts with an underscore"
refused "no file" '%tilemap m' 'the file name of the map is missing'
printf '<map width="2" height="1" tilewidth="8" tileheight="8"><layer name="a"><data encoding="csv">2147483650,1</data></layer></map>\n' > flip.tmx
printf '%%tilemap _f "flip.tmx"\n' > f.asm
"$BIN" f.asm -o f.vbin 2>"$T/err" && grep -q 'f.asm:1.*warning: .*flip marks dropped; 1 tile' "$T/err" && ok || bad "flipped tiles warn"
"$BIN" --standard play.asm -o st.vbin 2>"$T/err" && bad "%tilemap under --standard" || { grep -q 'unsupported preprocessor directive "tilemap"' "$T/err" && ok || bad "--standard message for %tilemap"; }

# .vmap: little-endian words, no size: 1 0 -1 5(flipped vertically) / 7 8 9 10
printf '\001\000\000\000\000\000\000\000\377\377\377\377\005\000\000\100\007\000\000\000\010\000\000\000\011\000\000\000\012\000\000\000' > g.vmap
cp g.vmap h.VMap
printf '    jmp _main\n%%tilemap _g "g.vmap" 4          ; height worked out\n%%tilemap _h "h.VMap" 2 4\n_main: mov R0, _g\n    mov R1, _g_WIDTH\n    mov R2, _g_HEIGHT\n    mov R3, _h_WIDTH\n    mov R4, _h_HEIGHT\n%%ifdef _g_TILE_WIDTH\n%%error tile width\n%%endif\n%%ifdef _g_TILE_HEIGHT\n%%error tile height\n%%endif\n    hlt\n' > v.asm
printf '    jmp _main\n_g:\n    integer 1, 0, -1, 5\n    integer 7, 8, 9, 10\n_h:\n    integer 1, 0\n    integer -1, 5\n    integer 7, 8\n    integer 9, 10\n_main: mov R0, _g\n    mov R1, 4\n    mov R2, 2\n    mov R3, 2\n    mov R4, 4\n    hlt\n' > v.ref
"$BIN" v.asm -o v.vbin 2>"$T/err" && "$BIN" v.ref -o vr.vbin 2>>"$T/err" && cmp -s v.vbin vr.vbin && ok || { bad "a .vmap: the tiles and the constants"; cat "$T/err"; }
"$BIN" v.asm -o v.vbin 2>"$T/err"; grep -q 'v.asm:2.*warning: .*flip marks dropped; 1 tile' "$T/err" && ok || bad "a .vmap: flip mark warning"
"$BIN" -MD v.asm -o vm.vbin 2>"$T/err" && grep -q 'g.vmap' vm.d && grep -q 'h.VMap' vm.d && ok || bad "-MD does not list the .vmap"
refused "a .vmap without a width" '%tilemap _m "g.vmap"' 'how wide the map is.*has 8 tiles'
refused "a width the tiles do not fill" '%tilemap _m "g.vmap" 3' 'has 8 tiles, not rows of 3'
refused "a wrong height" '%tilemap _m "g.vmap" 4 3' 'has 8 tiles, not 4 x 3'
refused "a layer name for a .vmap" '%tilemap _m "g.vmap" "Walls"' 'size of the map in tiles'
refused "a third number" '%tilemap _m "g.vmap" 4 2 1' 'size of the map in tiles'
: > empty.vmap
refused "an empty .vmap" '%tilemap _m "empty.vmap" 4' 'is not a .vmap'
printf '12345' > odd.vmap
refused "a .vmap of 5 bytes" '%tilemap _m "odd.vmap" 1' 'is not a .vmap'
refused "a missing .vmap" '%tilemap _m "nothere.vmap" 4' 'cannot find the map file "nothere.vmap"'

echo "tilemap tests: $pass passed, $fail failed"
[ $fail -eq 0 ]
