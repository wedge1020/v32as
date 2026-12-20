#!/bin/sh
# usage: hex_tests.sh path/to/v32as   (sh, grep, sed, od, tr, cmp)
# --hex: machine code written as hexadecimal words, checked, written as a VBIN or listed
BIN=${1:-../bin/v32as}
cd "$(dirname "$0")" || exit 1
case $BIN in /*) ;; *) BIN=$OLDPWD/$BIN ;; esac
HERE=$(pwd)
T=${TMPDIR:-/tmp}/v32as_hex_test.$$; mkdir -p "$T"; trap 'rm -rf "$T"' EXIT
pass=0; fail=0
ok()  { pass=$((pass+1)); }
bad() { fail=$((fail+1)); echo "FAIL: $1"; }
hex4() { od -An -tx4 -v "$@" | tr -s ' \t' '\n\n' | sed -e '/^$/d'; }       # one word per line
cd "$T" || exit 1

# --- the whole instruction set: assembled, dumped as text, read back, listed, read back, written out as source and assembled again
"$BIN" -c -o isa.vbin "$HERE/cases/isa_all.asm" 2>/dev/null || bad "isa_all.asm does not assemble"
hex4 isa.vbin | sed 's/^/ /' > isa.hex
"$BIN" isa.hex -o isa2.vbin 2>"$T/err" && cmp -s isa.vbin isa2.vbin && ok || bad "the od text of a VBIN reads back to the same VBIN"
"$BIN" --hex -c -T isa.hex > isa.lst 2>/dev/null && ok || bad "--hex -T"
"$BIN" --hex isa.lst -o isa3.vbin 2>"$T/err" && cmp -s isa.vbin isa3.vbin && ok || bad "the listing reads back to the same VBIN"
grep '^instruction:' isa.lst | sed 's/.*; //' > isa_dis.asm
! grep -q '?' isa_dis.asm && "$BIN" -c -o isa4.vbin isa_dis.asm 2>/dev/null && cmp -s isa.vbin isa4.vbin && ok || bad "the written-out instructions assemble to the same VBIN"
"$BIN" -T -c "$HERE/cases/isa_all.asm" 2>/dev/null | grep -v '^data:' | grep -c '^instruction:' | grep -q "^$(grep -c '^instruction:' isa.lst)$" && ok || bad "the same number of instructions as the assembler's own listing"
"$BIN" -c -o g.vbin "$HERE/cases/sysreg.asm" 2>/dev/null; hex4 g.vbin | sed 's/^/ /' > g.hex
"$BIN" g.hex -o g2.vbin 2>/dev/null && cmp -s g.vbin g2.vbin && ok || bad "sysreg.asm: the text of its VBIN reads back"
# data in the program: the assembler's own listing tags it, so it reads back; the plain words of a VBIN with data do not (a data word is read as an instruction)
for f in data zstring; do
  "$BIN" -c -o g.vbin "$HERE/cases/$f.asm" 2>/dev/null; "$BIN" -T -c "$HERE/cases/$f.asm" > g.lst 2>/dev/null
  if grep -q '^immediate: *[A-Za-z_.]' g.lst; then ok   # (a label that is not defined yet is shown by name: it cannot be read back)
  else "$BIN" --hex g.lst -o g2.vbin 2>"$T/err" && cmp -s g.vbin g2.vbin && ok || bad "$f.asm: the assembler's listing reads back"; fi
done

# --- the text
printf '; a program\n4E000000 00000005   # mov R0, 5\n00000000 // hlt\n' > a.hex
"$BIN" a.hex 2>/dev/null; [ "$(hex4 a.vbin | tr '\n' ' ')" = "2d323356 4e494256 00000003 4e000000 00000005 00000000 " ] && ok || bad "a .hex file is assembled without --hex (a.vbin, comments, two words on a line)"
printf '0x4e000000, 0x0000_0005\n\n   00000000\n' > b.hex; "$BIN" b.hex -o b.vbin 2>/dev/null && cmp -s a.vbin b.vbin && ok || bad "0x, _, commas, blank lines, lower case"
printf '4E000000 00000005\n00000000\n' | "$BIN" --hex > s.vbin 2>/dev/null; cmp -s a.vbin s.vbin && ok || bad "STDIN with --hex writes the VBIN to STDOUT"
printf '4E000000 00000005\n' > up.HEX; "$BIN" up.HEX -o up.vbin 2>/dev/null && [ -s up.vbin ] && ok || bad ".HEX also"
cp a.hex noext; "$BIN" noext -o noext.vbin 2>/dev/null; [ -s noext.vbin ] && bad "a file with another name was read as hex" || ok
"$BIN" --hex noext -o noext.vbin 2>/dev/null && cmp -s a.vbin noext.vbin && ok || bad "--hex with another file name"
"$BIN" --hex -o /dev/null a.hex 2>&1 | grep -q . && bad "a good file said something" || ok

# --- tags: data, and a tag alone on its line
printf 'instruction: 4E000000 00000005\ndata: 3FC00000 00001234\n' > t.hex
"$BIN" t.hex 2>"$T/err" && [ ! -s "$T/err" ] && [ "$(hex4 t.vbin | tail -n +4 | tr '\n' ' ')" = "4e000000 00000005 3fc00000 00001234 " ] && ok || bad "data: takes the words after it on its line, without a warning"
printf 'data:\n3FC00000\n00001234\ninstruction: 00000000\n' | "$BIN" --hex -T 2>/dev/null > t.lst
[ "$(grep -c '^data:' t.lst)" = 2 ] && grep -q '; hlt' t.lst && ok || bad "a tag alone on its line holds until the next tag"
"$BIN" --hex -T t.hex 2>/dev/null | grep -q '^OFFSET' && bad "OFFSET lines without a base" || ok
"$BIN" --hex -T -b t.hex 2>/dev/null | head -1 | grep -q 'OFFSET:      0x10000000' && ok || bad "-b gives the BIOS base"
"$BIN" --hex -T -O 0x100 t.hex 2>/dev/null | sed -n 5p | grep -q 'OFFSET:      0x00000102' && ok || bad "-O gives any base (the data starts at the third word)"
"$BIN" --hex -n t.hex 2>/dev/null | head -1 | grep -q 'instruction: 0x4E000000   ; mov R0, 5' && ok || bad "the listing writes the instruction out"

# --- the header
printf '2d323356 4e494256 00000002\n00000000 00000000\n' > h.hex; "$BIN" h.hex 2>/dev/null && [ "$(hex4 h.vbin | tail -n +3 | head -1)" = 00000002 ] && ok || bad "a VBIN header is read and left out"
printf '2d323356 4e494256 00000003\n00000000 00000000\n' > h.hex; "$BIN" h.hex -o h.vbin 2>"$T/err"; grep -q 'header says the program is 3 words, the words that follow are 2' "$T/err" && ok || bad "a wrong size in the header"
printf '2d323356 00000000 00000002\n00000000\n' > h.hex; "$BIN" h.hex -o h.vbin 2>"$T/err"; grep -q "expected 'VBIN'" "$T/err" && ok || bad "a wrong second signature word"
printf '2d323356 4e494256\n' > h.hex; "$BIN" h.hex -o h.vbin 2>"$T/err"; grep -q 'header is cut short' "$T/err" && ok || bad "a header cut short"

# --- errors: nothing is written, status 1, the message names the line
rm -f e.vbin
chk() {   # words message
  printf '%b\n' "$1" > e.hex; rm -f e.vbin
  "$BIN" e.hex 2>"$T/err"; rc=$?
  [ "$rc" = 1 ] && [ ! -f e.vbin ] && grep -q "$2" "$T/err" && ok || { bad "$3 (rc=$rc)"; cat "$T/err"; }
}
chk '4E000000' 'e.hex:1: error: the immediate word of 0x4E000000 is missing' "an immediate that is missing at the end"
chk '4E000000\ninstruction: 0' 'the immediate word of 0x4E000000 (line 1) is missing' "an instruction tagged where the immediate should be"
chk '4E000000\ndata: 5' 'the immediate word of 0x4E000000 (line 1) is missing' "data where the immediate should be"
chk '02000000' 'HLT takes no immediate word' "an immediate bit on HLT"
chk '4C000000 0' 'MOV with mode 0 needs an immediate' "MOV mode 0 without the immediate bit"
chk '4F004000 5' 'MOV with mode 1 takes no immediate' "MOV mode 1 with an immediate"
chk 'immediate: 5' "tagged 'immediate:' but no instruction" "an immediate with no instruction"
chk '0000000G' "'0000000G' is not a hexadecimal word" "a bad digit"
chk '123456789' 'is not a hexadecimal word' "nine digits"
chk 'foo: 5' "unknown tag 'foo:'" "an unknown tag"
chk 'immediate: _later' "is a name, not a number" "a name from a listing of source"
chk '; nothing here' 'there are no words to assemble' "no words"
chk 'OFFSET:' 'OFFSET: needs an address' "OFFSET: without a number"
printf 'OFFSET: 0x20000000\n00000000\nOFFSET: 0x20000005\n00000000\n' > e.hex; "$BIN" e.hex 2>"$T/err"; grep -q 'e.hex:3: error: OFFSET 0x20000005 is not where these words are (0x20000001)' "$T/err" && ok || bad "an OFFSET line that is not where its words are"
printf 'OFFSET: 0x20000000\n00000000\nOFFSET: 0x20000001\n00000000\n' > e.hex; "$BIN" e.hex -o /dev/null 2>/dev/null && ok || bad "OFFSET lines that match"
printf 'OFFSET: 0x20000000\n00000000\n' > e.hex; "$BIN" -b e.hex -o /dev/null 2>"$T/err"; grep -q 'OFFSET 0x20000000 is not where these words are (0x10000000)' "$T/err" && ok || bad "an OFFSET line against -b"
# only the first ten are shown
i=0; : > many.hex; while [ $i -lt 25 ]; do echo 'zz' >> many.hex; i=$((i+1)); done
"$BIN" many.hex 2>"$T/err"; [ "$(grep -c 'is not a hexadecimal word' "$T/err")" = 10 ] && grep -q 'more errors follow; only the first 10 are shown' "$T/err" && grep -q '25 errors: nothing written' "$T/err" && ok || bad "ten errors are shown, the rest are counted"

# --- warnings
printf '00000005\n' > w.hex; "$BIN" w.hex -o w.vbin 2>"$T/err"; grep -q 'warning: 0x00000005: HLT does not use the port field, which is not zero' "$T/err" && [ -s w.vbin ] && ok || bad "a field that is not used: a warning, and the VBIN is written"
"$BIN" -w w.hex -o w.vbin 2>"$T/err"; [ ! -s "$T/err" ] && ok || bad "-w silences warnings"
printf '00220000\n' > w.hex; "$BIN" w.hex -o w.vbin 2>"$T/err"; grep -q 'HLT does not use the R1, R2 fields, which are not zero' "$T/err" && ok || bad "several fields"
printf '5C000000\n' > w.hex   # IN R0 with the port field 0 is fine; port 0x3FFF is not a port
printf '5C003FFF\n' > w.hex; "$BIN" w.hex -o w.vbin 2>"$T/err"; grep -q 'names I/O port 0x3FFF, which the console does not have' "$T/err" && ok || bad "an I/O port the console does not have"

# --- what it will not combine with
for o in "--standard" "-E" "-C" "-g" "-r x" "--symbols x" "--map x" "--v32x" "-MD" "-s" "--rom-xml x.xml" "--build-scripts" "--pack" "-D X=1" "-U X" "-I ."; do
  "$BIN" --hex $o a.hex -o /dev/null >/dev/null 2>"$T/err" && bad "--hex $o accepted" || { grep -q 'cannot be combined\|not part of' "$T/err" && ok || bad "--hex $o: message"; }
done
"$BIN" --hex a.hex b.hex >/dev/null 2>&1 && bad "two input files" || ok
"$BIN" -i --hex >/dev/null 2>&1 </dev/null && bad "-i --hex" || ok
"$BIN" --hex -o a.hex a.hex 2>"$T/err"; grep -q 'is also an input file' "$T/err" && ok || bad "the output is the input"
"$BIN" --hex nosuchfile.hex 2>"$T/err"; grep -q "cannot read 'nosuchfile.hex'" "$T/err" && ok || bad "a missing input file"
"$BIN" --hex -T a.hex -o l.txt 2>/dev/null && grep -q '^instruction:' l.txt && ok || bad "-T with -o writes the listing to the file"
printf 'mov R0, 5\n' > src.asm; "$BIN" src.asm -o src.vbin 2>/dev/null && [ -s src.vbin ] && ok || bad "assembly is not affected"

echo "hex tests: passed $pass, failed $fail"
[ "$fail" = 0 ]
