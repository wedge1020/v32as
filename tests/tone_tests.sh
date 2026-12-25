#!/bin/sh
# usage: tone_tests.sh path/to/v32as   (sh, grep, sed, cmp)
# %tone NAME "file.tone": the V32SYNTH bank, its wave sounds and the player (lib/v32synth.inc)
BIN=${1:-../bin/v32as}
cd "$(dirname "$0")" || exit 1
case $BIN in /*) ;; *) BIN=$OLDPWD/$BIN ;; esac
HERE=$(pwd)
T=${TMPDIR:-/tmp}/v32as_tone_test.$$; mkdir -p "$T"; trap 'rm -rf "$T"' EXIT
pass=0; fail=0
ok()  { pass=$((pass+1)); }
bad() { fail=$((fail+1)); echo "FAIL: $1"; }
cp -R "$HERE/tone" "$T/p"; cd "$T/p" || exit 1

# --- a program: it assembles, the waves are written beside the tone file and listed as sounds
"$BIN" --rom-xml play.xml play.asm -o play.vbin 2>"$T/err" && ok || { bad "play.asm does not assemble"; cat "$T/err"; }
[ -s play.vbin ] && ok || bad "no play.vbin"
[ -f v32synth_pulse25.wav ] && [ -f v32synth_nestri.wav ] && [ -f v32synth_square.wav ] && ok || bad "the wave files are written next to the tone file"
[ -f v32synth_sine.wav ] && bad "a wave the file does not use was written" || ok
grep -c '<sound path=' play.xml | grep -q '^4$' && ok || bad "four sounds: the program's own and three waves (the second %tone adds none)"
sed -n '/<sounds>/,/<\/sounds>/p' play.xml | sed -n 2p | grep -q 'own.vsnd' && ok || bad "the program's own sound keeps number 0"
sed -n '/<sounds>/,/<\/sounds>/p' play.xml | sed -n 3p | grep -q 'v32synth_nestri.vsnd' && ok || bad "the waves follow, in the order of the wave list (nestri before square and pulse25)"

# --- the preprocessed text: labels, the wave numbers in the instruments, the player once
"$BIN" -E -P play.asm >pp.asm 2>/dev/null
grep -q '^_v32synth_bank_t:' pp.asm && grep -q '^_v32synth_bank_t2:' pp.asm && ok || bad "a _v32synth_bank_NAME label per %tone"
for l in _t_lead _t_bass _t_blip _t_tune _t_coin _t2_lead; do grep -q "^$l:" pp.asm && ok || bad "label $l"; done
[ "$(grep -c '^_synth_update:' pp.asm)" = 1 ] && ok || bad "the player is included once"
sed -n '/^_t_lead:/{n;p;}' pp.asm | grep -q 'integer 3,' && ok || bad "the lead's wave (pulse25) is sound 3"
sed -n '/^_t_bass:/{n;p;}' pp.asm | grep -q 'integer 1,' && ok || bad "the bass's wave (nestri) is sound 1"

# --- the heights of a wave without jumps (nestri): instrument word 19 holds where they are, above the loop end (256)
h=$(sed -n '/^_t_bass:/,/^_t_blip:/p' pp.asm | grep integer | tail -1 | sed 's/.*[ ,]//')
[ "${h:-0}" -gt 65535 ] && [ $((h % 65536)) = 256 ] && ok || bad "the bass (nestri) has no heights: $h"
h=$(sed -n '/^_t_lead:/,/^_t_bass:/p' pp.asm | grep integer | tail -1 | sed 's/.*[ ,]//')
[ "$h" = 256 ] && ok || bad "the lead (pulse25) should have no heights: $h"

# --- the RAM the player keeps can move
printf '%%define V32SYNTH_RAM 0x200000\n_main: hlt\n%%tone t "test.tone"\n' > ram.asm
"$BIN" -E -P ram.asm 2>/dev/null | grep -q '0x200000\|2097152' && ok || bad "V32SYNTH_RAM moves the player's RAM"

# --- a bracket ends an instrument's name: "@maj]2 c" is not the instrument "@majc"
printf 'instrument maj wave=sine\nsong a\n1: [c @maj]2 d @maj[e]2\nend\n' > br.tone
printf '_main: hlt\n%%tone t "br.tone"\n' > br.asm
"$BIN" br.asm -o br.vbin 2>"$T/err" && ok || { bad "an instrument name before a bracket"; cat "$T/err"; }

# --- diagnostics
printf '_main: hlt\n%%tone t "nothere.tone"\n' > d.asm
"$BIN" d.asm -o d.vbin 2>"$T/err" && bad "a missing tone file assembles" || { grep -q 'cannot find the tone file "nothere.tone"' "$T/err" && ok || bad "message for a missing tone file"; }
printf '_main: hlt\n%%tone t "bad.tone"\n' > d.asm
"$BIN" d.asm -o d.vbin 2>"$T/err" && bad "a bad tone file assembles" || { grep -q 'bad.tone:3' "$T/err" && ok || bad "a bad tone file reports its own line"; }
printf '_main: hlt\n%%tone "test.tone"\n' > d.asm
"$BIN" d.asm -o d.vbin 2>"$T/err" && bad "%tone without a name assembles" || { grep -q 'expected the bank' "$T/err" && ok || bad "message for %tone without a name"; }
printf '_main: hlt\n%%tone t\n' > d.asm
"$BIN" d.asm -o d.vbin 2>"$T/err" && bad "%tone without a file assembles" || { grep -q 'the file name is missing' "$T/err" && ok || bad "message for %tone without a file"; }
printf '_main: hlt\n%%tone t "test.tone"\n' > d.asm
"$BIN" --standard d.asm -o d.vbin 2>"$T/err" && bad "%tone under --standard" || { grep -q 'unsupported preprocessor directive "tone"' "$T/err" && ok || bad "--standard message for %tone"; }

echo "tone tests: $pass passed, $fail failed"
[ "$fail" = 0 ]
