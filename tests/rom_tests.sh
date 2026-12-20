#!/bin/sh
# usage: rom_tests.sh path/to/v32as   (sh, grep, cmp, ls, sed and sleep; make, if there is one)
# %title / %version / %texture / %sound, --rom-xml, and the Make.sh / Make.bat / Makefile that --build-scripts writes
BIN=${1:-../bin/v32as}
cd "$(dirname "$0")" || exit 1
case $BIN in /*) ;; *) BIN=$OLDPWD/$BIN ;; esac
HERE=$(pwd)
T=${TMPDIR:-/tmp}/v32as_rom_test.$$; mkdir -p "$T"; trap 'rm -rf "$T"' EXIT
pass=0; fail=0
ok()  { pass=$((pass+1)); }
bad() { fail=$((fail+1)); echo "FAIL: $1"; }
inode() { set -- $(ls -i "$1"); echo "$1"; }          # (ls -i pads its number with blanks on some systems)
chmod +x "$HERE"/rom/stubs/* 2>/dev/null     # (an archive may have lost the mode)
PATH=$HERE/rom/stubs:$PATH; export PATH
STUBLOG=$T/stub.log; export STUBLOG
[ -n "$(inode "$HERE/rom_tests.sh")" ] || { echo "FAIL: cannot read inode numbers with ls -i"; exit 1; }
unset V32AS_BUILD_SCRIPT NO_OPT OPTFAIL
V32AS=$BIN; export V32AS                # the scripts call v32as by name: this is the one under test

fresh() { cd "$HERE" || exit 1; rm -rf "$T/p"; cp -R "$HERE/rom/proj" "$T/p"; cd "$T/p" || exit 1; : > "$STUBLOG"; }

# --- the directives: numbers, case, and nothing under --standard
fresh
"$BIN" -E -P game.asm 2>/dev/null | grep -q 'mov R0, 1$' && ok || bad "%texture NAME is the texture's number (bg.png = 1)"
"$BIN" -E -P game.asm 2>/dev/null | grep -q 'mov R1, 0$' && ok || bad "%sound NAME numbers sounds on their own (boom.wav = 0)"
"$BIN" -E -P game.asm 2>/dev/null | grep -q 'mov R2, 1$' && ok || bad "the same file named again keeps its number"
"$BIN" --standard -E game.asm >/dev/null 2>"$T/err" && bad "%title under --standard" || { grep -q 'unsupported preprocessor directive "title"' "$T/err" && ok || bad "--standard message"; }
printf '%%TITLE "x"\n%%Texture T "gfx/bg.png"\n  mov R0, T\n' > up.asm
"$BIN" -E -P up.asm 2>/dev/null | grep -q 'mov R0, 0$' && ok || bad "directive names are case-insensitive"
printf '%%if 0\n%%texture T "gfx/bg.png"\n%%endif\n%%texture U "gfx/font.png"\n  mov R0, U\n' > skip.asm
"$BIN" -E -P skip.asm 2>/dev/null | grep -q 'mov R0, 0$' && ok || bad "a skipped %texture is not counted"

# --- diagnostics
for t in '%title|the title is missing' '%title ""|the title is empty' '%version|the version is missing' \
         '%texture|the file name is missing' '%texture ""|is empty' '%sound X Y|expected a string' '%title "a" junk|expected end of line'; do
  printf '%s\n  hlt\n' "${t%%|*}" > d.asm
  "$BIN" -E -P d.asm >/dev/null 2>"$T/err" && bad "${t%%|*} accepted" || { grep -q "${t#*|}" "$T/err" && ok || bad "message for ${t%%|*}"; }
done
printf '%%texture "nothere.png"\n  hlt\n' > d.asm
"$BIN" -E -P d.asm >/dev/null 2>"$T/err" && grep -q 'cannot find the texture file "nothere.png"' "$T/err" && ok || bad "a missing texture file warns (and assembles)"
for v in 1.2.3 1 1. .5 1.x v1.0; do
  printf '%%version %s\n  hlt\n' "$v" > d.asm
  "$BIN" -E -P d.asm >/dev/null 2>"$T/err" && bad "version $v accepted" || { grep -q 'not of the form MAJOR.MINOR' "$T/err" && ok || bad "message for version $v"; }
done
for v in 1.0 12.345 '"3.1"'; do printf '%%version %s\n  hlt\n' "$v" > d.asm; "$BIN" -E -P d.asm >/dev/null 2>&1 && ok || bad "version $v rejected"; done
printf '%%title "A"\n%%title "B"\n  hlt\n' > d.asm
"$BIN" -E -P d.asm >/dev/null 2>"$T/err" && grep -q '%title changes the title from "A"' "$T/err" && ok || bad "a second %title warns, the last wins"
L=$(printf 'abcdefghij%.0s' 1 2 3 4 5 6 7)
printf '%%title "%s"\n  hlt\n' "$L" > d.asm
"$BIN" --rom-xml t.xml -w d.asm 2>/dev/null; grep -q "title=\"$(printf %s "$L" | cut -c1-63)\"" t.xml && ok || bad "a long title is cut to 63"

# --- the definition
fresh
"$BIN" --rom-xml game.xml game.asm 2>/dev/null && cmp -s game.xml "$HERE/rom/golden/game.xml" && ok || bad "--rom-xml (golden game.xml)"
[ -f gameOpt.xml ] && bad "--rom-xml alone also wrote the Opt twin" || ok
"$BIN" --rom-xml-opt o.xml game.asm 2>/dev/null && cmp -s o.xml "$HERE/rom/golden/gameOpt.xml" && ok || bad "--rom-xml-opt (golden gameOpt.xml)"
"$BIN" --rom-xml sub.xml -o out.vbin game.asm 2>/dev/null; grep -q '<binary path="out.vbin" />' sub.xml && ok || bad "binary named from the XML"
mkdir -p x/y; "$BIN" --rom-xml x/y/g.xml game.asm 2>/dev/null; grep -q '<binary path="../../game.vbin" />' x/y/g.xml && grep -q 'path="../../gfx/pre.vtex"' x/y/g.xml && ok || bad "paths are relative to the XML's directory"
printf '_a: hlt\n' > plain.asm; "$BIN" -b --rom-xml b.xml plain.asm 2>/dev/null
grep -q 'type="bios" title="plain" version="1.0"' b.xml && ok || bad "BIOS definition, title from the file name, version 1.0"
printf '%%texture "a/x.png"\n%%texture "b/x.png"\n%%texture "c/X.PNG"\n _a: hlt\n' > clash.asm
mkdir -p a b c; : > a/x.png; : > b/x.png; : > c/X.PNG
"$BIN" --rom-xml c.xml clash.asm 2>/dev/null; grep -q 'path="x.vtex"' c.xml && grep -q 'path="x_2.vtex"' c.xml && grep -q 'path="X_3.vtex"' c.xml && ok || bad "equal base names (also in another case) get _2, _3"

# --- the options that cannot work
for o in "--rom-xml x.xml --standard" "--build-scripts --standard" "--rom-xml x.xml -T" "--rom-xml x.xml -O 0x100" "--rom-xml x.xml -C" \
         "--build-scripts=zsh" ; do
  "$BIN" $o game.asm >/dev/null 2>&1 && bad "$o accepted" || ok
done
"$BIN" --build-scripts -o x.vbin < game.asm >/dev/null 2>&1 && bad "--build-scripts from STDIN" || ok
"$BIN" -C -o g.v32ob game.asm 2>&1 | grep -q 'not stored in an object' && ok || bad "-C with ROM directives warns"
fresh; ls Make.sh >/dev/null 2>&1 && bad "plain assembly wrote a script" || ok
"$BIN" game.asm 2>/dev/null; ls Make.sh game.xml >/dev/null 2>&1 && bad "plain assembly wrote a script or a definition" || ok

# --- the scripts
fresh
"$BIN" --build-scripts game.asm 2>/dev/null && cmp -s Make.sh "$HERE/rom/golden/Make.sh" && ok || bad "Make.sh (golden)"
cmp -s Make.bat "$HERE/rom/golden/Make.bat" && ok || bad "Make.bat (golden)"
[ -x Make.sh ] && ok || bad "Make.sh is executable"
grep -q "$(printf '\r')" Make.bat && ok || bad "Make.bat has CRLF line ends"
cmp -s game.xml "$HERE/rom/golden/game.xml" && cmp -s gameOpt.xml "$HERE/rom/golden/gameOpt.xml" && ok || bad "--build-scripts writes both definitions"
./Make.sh >"$T/run.log" 2>&1 && grep -q 'BUILD SUCCESSFUL' "$T/run.log" && [ -f bin/game.v32 ] && [ -f bin/gameOpt.v32 ] && ok || bad "Make.sh builds both cartridges"
grep -q '^v32opt -O3 gamePre.asm -o gameOpt.asm' "$STUBLOG" && grep -q '^png2vircon gfx/bg.png -o bg.vtex' "$STUBLOG" \
  && grep -q '^wav2vircon snd/boom.wav -o boom.vsnd' "$STUBLOG" && grep -q '^packrom gameOpt.xml -o bin/gameOpt.v32' "$STUBLOG" && ok || bad "the tools are called as written"
[ -f gfx/pre.vtex ] && ! grep -q 'png2vircon gfx/pre' "$STUBLOG" && ok || bad "a .vtex is used as it is"
# from another directory
rm -rf bin; ( cd / && "$T/p/Make.sh" >/dev/null 2>&1 ) && [ -f bin/game.v32 ] && ok || bad "Make.sh can be run from anywhere"
# the optimizer is given the preprocessed source: it does not know %macro, %if, %rep
fresh
printf '%%macro two 1\n  iadd %%1, 1\n  iadd %%1, 1\n%%endmacro\n%%title "M"\n_m:\n  two R0\n%%if 1\n  mov R1, 5\n%%else\n  mov R1, 6\n%%endif\n%%rep 2\n  iadd R1, 1\n%%endrep\n  hlt\n' > mac.asm
"$BIN" --build-scripts mac.asm 2>/dev/null; ./Make.sh >"$T/run.log" 2>&1
grep -q '^v32opt -O3 macPre.asm -o macOpt.asm' "$STUBLOG" && [ -f macPre.asm ] && ! grep -q '%' macPre.asm && grep -q 'mov R1, 5' macPre.asm && ! grep -q 'mov R1, 6' macPre.asm && ok || bad "v32opt reads the preprocessed source"
[ -f bin/mac.v32 ] && [ -f bin/macOpt.v32 ] && ok || bad "a program with macros builds both cartridges"
grep -q -- '-E -P --keep-locals -c mac.asm -o macPre.asm' Make.sh && ok || bad "the preprocessing step is in the script"
# a compiler's file-local labels reach the optimizer as written: "__function_f__for_1_start" would be a function of its own to it
fresh
printf '%%title "L"\n__function_f:\n  push BP\n.for_1_start:\n  iadd R0, 1\n  jmp .for_1_start\n.return:\n  pop BP\n  ret\n%%define N 3\n__function_g:\n.return:\n  mov R1, N\n  ret\n' > loc.asm
"$BIN" --build-scripts loc.asm 2>/dev/null; ./Make.sh >"$T/run.log" 2>&1
grep -q '^\.for_1_start:' locPre.asm && grep -q '^\.return:' locPre.asm && ! grep -q '__function_f__' locPre.asm && grep -q 'mov R1, 3' locPre.asm && ok || bad "v32opt reads the .labels as written"
[ -f bin/loc.v32 ] && [ -f bin/locOpt.v32 ] && ok || bad "a program with .labels builds both cartridges"
fresh; "$BIN" -g -D X=1 --build-scripts game.asm 2>/dev/null
grep -q -- '-E -P --keep-locals -c -D X=1 game.asm -o gamePre.asm' Make.sh && ! grep -- '-E -P' Make.sh | grep -q -- '--debug' && ok || bad "the preprocessing step has -D but not -g"
fresh; "$BIN" --build-scripts game.asm 2>/dev/null; printf '%%if\n' > game.asm
./Make.sh >"$T/run.log" 2>&1 && bad "a source that no longer assembles built" || { grep -q 'BUILD FAILED' "$T/run.log" && ok || bad "BUILD FAILED for a broken source"; }
fresh; "$BIN" --build-scripts game.asm 2>/dev/null
V32OPT_FLAGS=-O1 ./Make.sh >/dev/null 2>&1; grep -q '^v32opt -O1 gamePre.asm' "$STUBLOG" && ok || bad "V32OPT_FLAGS changes the optimization level"
# no optimizer / optimizer that fails
rm -rf bin gameOpt.*; NO_OPT=1 ./Make.sh >"$T/run.log" 2>&1 && [ -f bin/game.v32 ] && [ ! -f bin/gameOpt.v32 ] && grep -q 'skipping the optimized' "$T/run.log" && ok || bad "NO_OPT: only the regular cartridge"
rm -rf bin gameOpt.*; OPTFAIL=1 ./Make.sh >"$T/run.log" 2>&1 && [ -f bin/game.v32 ] && [ ! -f bin/gameOpt.v32 ] && grep -q 'v32opt failed' "$T/run.log" && ok || bad "a failing v32opt does not fail the build"
rm -rf bin; V32OPT=nosuchoptimizer ./Make.sh >"$T/run.log" 2>&1 && [ -f bin/game.v32 ] && [ ! -f bin/gameOpt.v32 ] && ok || bad "v32opt not installed: only the regular cartridge"
V32AS=nosuchassembler ./Make.sh >"$T/run.log" 2>&1 && bad "a missing assembler passed" || { grep -q 'nosuchassembler is needed' "$T/run.log" && grep -q 'BUILD FAILED' "$T/run.log" && ok || bad "missing tool message"; }
# a conversion that fails fails the build
mv gfx/bg.png gfx/bg.gone; ./Make.sh >"$T/run.log" 2>&1 && bad "a failed conversion passed" || { grep -q 'BUILD FAILED' "$T/run.log" && ok || bad "BUILD FAILED"; }
mv gfx/bg.gone gfx/bg.png

# --- scripts that exist
fresh
printf '#!/bin/sh\necho mine\n' > Make.sh; printf '@echo mine\r\n' > Make.bat; cp Make.sh m.sh; cp Make.bat m.bat
"$BIN" --build-scripts game.asm 2>"$T/err"; cmp -s Make.sh m.sh && cmp -s Make.bat m.bat && ok || bad "a hand-written Make.sh / Make.bat is never replaced"
grep -q 'Make.sh exists and was not generated by v32as' "$T/err" && ok || bad "... and says so"
"$BIN" --no-build-scripts --rom-xml game.xml game.asm 2>"$T/err"; grep -q 'leaving it alone' "$T/err" && bad "--no-build-scripts still complained" || ok
printf '#!/bin/bash\n# Generated by v32cc. Edit the sources\necho cc\n' > Make.sh; cp Make.sh m.sh
"$BIN" --build-scripts=sh game.asm 2>/dev/null; cmp -s Make.sh m.sh && ok || bad "a v32cc script is not replaced"
printf '#!/bin/sh\necho "Generated by v32as" is only a phrase here\n' > Make.sh; cp Make.sh m.sh
"$BIN" --build-scripts=sh game.asm 2>/dev/null; cmp -s Make.sh m.sh && ok || bad "the marker must open a comment line"
rm -f Make.sh Make.bat
"$BIN" --build-scripts=sh game.asm 2>/dev/null; [ -f Make.sh ] && [ ! -f Make.bat ] && ok || bad "--build-scripts=sh writes only Make.sh"
"$BIN" --build-scripts=bat game.asm 2>/dev/null; [ -f Make.bat ] && ok || bad "--build-scripts=bat"
# unchanged: not even rewritten
I=$(inode Make.sh); "$BIN" --build-scripts game.asm 2>/dev/null; [ "$(inode Make.sh)" = "$I" ] && ok || bad "an unchanged script is left alone"
# the environment variable the scripts set
echo '# my edit' >> Make.sh; cp Make.sh m.sh
V32AS_BUILD_SCRIPT=1 "$BIN" --build-scripts game.asm 2>/dev/null; cmp -s Make.sh m.sh && ok || bad "V32AS_BUILD_SCRIPT: scripts are not touched"
[ -f game.xml ] || bad "... but the definition is still written"
"$BIN" --build-scripts game.asm 2>/dev/null; cmp -s Make.sh m.sh && bad "without it the script is regenerated" || ok
# running the script does not rewrite it (it calls v32as with --no-build-scripts), and runs of v32as from it see the guard
cp Make.sh m.sh; I=$(inode Make.sh); ./Make.sh >/dev/null 2>&1; cmp -s Make.sh m.sh && [ "$(inode Make.sh)" = "$I" ] && ok || bad "running Make.sh leaves it alone"
grep -q -- '--no-build-scripts' Make.sh && grep -q 'export V32AS_BUILD_SCRIPT=1' Make.sh && ok || bad "Make.sh protects itself"
# replacing a script while something is reading it: the reader keeps the text it opened (the new script is another file)
cp Make.sh old.sh; exec 3< Make.sh
"$BIN" --build-scripts -D HELD=1 game.asm 2>/dev/null
cat <&3 > held.sh; exec 3<&-
grep -q 'HELD' Make.sh && ok || bad "the script was replaced"
cmp -s held.sh old.sh && ok || bad "a reader of the old script keeps the old text (the replacement is atomic)"
cp old.sh Make.sh
# the same with a shell that is running it: the running copy finishes
sed 's|^echo Pack the ROM|sleep 2; echo Pack the ROM|' Make.sh > slow && cat slow > Make.sh
( ./Make.sh >"$T/slow.log" 2>&1; echo "exit=$?" >> "$T/slow.log" ) &
sleep 1
"$BIN" --build-scripts -D CHANGED=1 game.asm 2>/dev/null
wait
grep -q 'CHANGED' Make.sh && ok || bad "the script was replaced while running"
grep -q 'BUILD SUCCESSFUL' "$T/slow.log" && grep -q 'exit=0' "$T/slow.log" && ok || bad "the running copy finished"

# --- layouts and other inputs
fresh
mkdir -p "src/my gfx" obj; : > "src/my gfx/a b.png"
printf '%%title "T"\n%%texture "my gfx/a b.png"\n%%include "defs.inc"\n_x: hlt\n' > src/main.asm; echo '%define Z 1' > src/defs.inc
"$BIN" -I src -D FOO=1 -g --build-scripts -o obj/main.vbin src/main.asm 2>/dev/null
[ -f Make.sh ] && [ ! -f src/Make.sh ] && ok || bad "src/ + obj/: the scripts go to the parent"
grep -q '"\$V32AS" -c -D FOO=1 -I src --debug=program src/main.asm -o obj/main.vbin --rom-xml obj/main.xml --rom-xml-opt obj/mainOpt.xml' Make.sh && ok || bad "the options are repeated, paths from the script's directory"
grep -q "'src/my gfx/a b.png' -o 'obj/a b.vtex'" Make.sh && ok || bad "names with spaces are quoted"
grep -q '"\$V32AS" -c -D FOO=1 -I src --debug=program obj/mainOpt.asm' Make.sh && ok || bad "the Opt assembly reads %include through the source's directory (once)"
./Make.sh >"$T/run.log" 2>&1 && [ -f bin/main.v32 ] && [ -f obj/main.vbin.debug ] && [ -f obj/mainOpt.vbin.debug ] && ok || bad "that script builds"
fresh; printf '_a: hlt\n' > a.asm; printf '_b: hlt\n' > b.asm
"$BIN" --build-scripts=sh -o two.vbin a.asm b.asm 2>/dev/null; grep -q 'V32OPT\|Opt' Make.sh | grep -v '^#' ; grep -v '^#' Make.sh | grep -q 'Opt' && bad "two sources: no optimized twin" || ok
./Make.sh >/dev/null 2>&1 && [ -f bin/two.v32 ] && ok || bad "two sources build"
fresh; "$BIN" --build-scripts --build-script-dir "$T/p/out" game.asm 2>/dev/null; mkdir -p out; "$BIN" --build-scripts --build-script-dir out game.asm 2>/dev/null
[ -f out/Make.sh ] && grep -q '\.\./game.asm' out/Make.sh && ok || bad "--build-script-dir"
# ROM directives with a source that is included
fresh; printf '%%texture T "gfx/bg.png"\n' > res.inc; printf '%%include "res.inc"\n_m: mov R0, T\n  hlt\n' > inc.asm
"$BIN" --rom-xml inc.xml inc.asm 2>/dev/null; grep -q 'path="bg.vtex"' inc.xml && ok || bad "%texture inside an included file"

# output folders that do not exist yet are created (-o, --rom-xml, -MD; the obj/ + bin/ layout)
fresh; printf '%%title "T"\n_m: hlt\n' > o.asm
"$BIN" -o obj/a/o.vbin --rom-xml obj/b/o.xml -MD o.asm 2>/dev/null && [ -s obj/a/o.vbin ] && [ -s obj/b/o.xml ] && [ -s obj/a/o.d ] && ok || bad "-o / --rom-xml / -MD create a missing output folder"
"$BIN" -g -o deep/x/y/o.vbin o.asm 2>/dev/null && [ -s deep/x/y/o.vbin.debug ] && ok || bad "-g writes the .debug into a created folder"
"$BIN" -E -o pre/o.asm o.asm 2>/dev/null && [ -s pre/o.asm ] && ok || bad "-E -o creates the folder"
: > afile; "$BIN" -o afile/o.vbin o.asm 2>"$T/err" && bad "a file in the way of a folder accepted" || { grep -q "cannot write 'afile/o.vbin'" "$T/err" && ok || bad "message when a file is in the way"; }
"$BIN" -C -o objs/o.v32ob o.asm 2>/dev/null && "${BIN%/*}/v32asld" -o out/o.vbin objs/o.v32ob 2>/dev/null && [ -s out/o.vbin ] && ok || bad "-C and v32asld -o create missing folders"

# --- other media: MEDIAtoVIRCON converts what the stock converters do not
unset MEDIACONV FORCE_MEDIACONV PNG2VIRCON WAV2VIRCON V32OPT V32OPT_FLAGS
med() {
  fresh; printf '%%title "M"\n%%texture "a.png"\n%%texture "a.jpg"\n%%sound "s.wav"\n%%sound "s.mp3"\n_m: hlt\n' > m.asm
  : > a.png; : > a.jpg; : > s.wav; : > s.mp3
}
med; "$BIN" --build-scripts=sh,bat,make m.asm 2>"$T/err"; ./Make.sh >"$T/run.log" 2>&1 && grep -q '^png2vircon a.png -o a.vtex' "$STUBLOG" \
  && grep -q '^MEDIAtoVIRCON a.jpg -o a_2.vtex' "$STUBLOG" && grep -q '^wav2vircon s.wav -o s.vsnd' "$STUBLOG" \
  && grep -q '^MEDIAtoVIRCON s.mp3 -o s_2.vsnd$' "$STUBLOG" && ok || bad "PNG/WAV go to the stock converters, jpg/mp3 to MEDIAtoVIRCON, a.png and a.jpg do not collide"
: > "$STUBLOG"; FORCE_MEDIACONV=1 ./Make.sh >"$T/run.log" 2>&1 && grep -q '^MEDIAtoVIRCON a.png -o a.vtex' "$STUBLOG" && ! grep -q '2vircon ' "$STUBLOG" && ok || bad "FORCE_MEDIACONV"
: > "$STUBLOG"; PNG2VIRCON=nosuchpng ./Make.sh >"$T/run.log" 2>&1 && grep -q '^MEDIAtoVIRCON a.png -o a.vtex' "$STUBLOG" && ok || bad "no png2vircon: MEDIAtoVIRCON converts the PNG"
MEDIACONV=nosuchconv ./Make.sh >"$T/run.log" 2>&1 && bad "a missing MEDIAtoVIRCON passed" || { grep -qx 'ERROR: nosuchconv is needed to convert media other than PNG and WAV, but was not found in PATH' "$T/run.log" && ok || bad "missing MEDIAtoVIRCON message"; }
fresh; "$BIN" --build-scripts game.asm 2>/dev/null; MEDIACONV=nosuchconv ./Make.sh >"$T/run.log" 2>&1 && ok || bad "PNG/WAV only: MEDIAtoVIRCON is not needed"
printf '%%sound "s.mp3"\n_start: jmp _start\n__error_handler: hlt\n' > b.asm; : > s.mp3
"$BIN" -b --build-scripts=sh,make b.asm 2>/dev/null; : > "$STUBLOG"; NO_OPT=1 ./Make.sh >"$T/run.log" 2>&1
grep -q '^MEDIAtoVIRCON s.mp3 -o s.vsnd --bios$' "$STUBLOG" && grep -q 's\.mp3 -o s\.vsnd --bios' Makefile && ok || bad "a BIOS sound is converted with --bios"

# --- the shared messages
NOTE='note: v32opt not used -- skipping the optimized (Opt) build'
FAILED='warning: v32opt failed -- skipping the optimized (Opt) build'
fresh; "$BIN" --build-scripts=sh,bat,make game.asm 2>/dev/null
NO_OPT=1 ./Make.sh >"$T/run.log" 2>&1; grep -qxF "$NOTE" "$T/run.log" && ok || bad "Make.sh: the note"
OPTFAIL=1 ./Make.sh >"$T/run.log" 2>&1; grep -qxF "$FAILED" "$T/run.log" && ok || bad "Make.sh: the warning"
grep -qF 'echo note: v32opt not used -- skipping the optimized ^(Opt^) build' Make.bat && grep -qF 'echo warning: v32opt failed -- skipping the optimized ^(Opt^) build' Make.bat && ok || bad "Make.bat: the messages"

# --- the Makefile
[ -f Makefile ] && grep -q '^# Generated by v32as' Makefile && ok || bad "--build-scripts=make writes a Makefile"
fresh; "$BIN" --build-scripts game.asm 2>/dev/null; [ ! -f Makefile ] && ok || bad "no Makefile unless asked for"
echo 'all:' > Makefile; cp Makefile m.mk; "$BIN" --build-scripts=make game.asm 2>"$T/err"; cmp -s Makefile m.mk && grep -q 'Makefile exists and was not generated by v32as' "$T/err" && ok || bad "a hand-written Makefile is never replaced"
if command -v make >/dev/null 2>&1; then
  unset MAKEFLAGS MFLAGS MAKELEVEL
  fresh; "$BIN" --build-scripts=make game.asm 2>/dev/null; : > "$STUBLOG"
  make >"$T/run.log" 2>&1 && [ -f bin/game.v32 ] && [ -f bin/gameOpt.v32 ] && grep -q '^v32opt -O3 gamePre.asm -o gameOpt.asm' "$STUBLOG" && ok || bad "make builds both cartridges"
  NO_OPT=1 make >"$T/run.log" 2>&1 && [ ! -f bin/gameOpt.v32 ] && grep -qxF "$NOTE" "$T/run.log" && ok || bad "make NO_OPT: note, the old Opt cartridge is removed"
  OPTFAIL=1 make >"$T/run.log" 2>&1 && [ -f bin/game.v32 ] && [ ! -f bin/gameOpt.v32 ] && grep -qxF "$FAILED" "$T/run.log" && ok || bad "make: a failing v32opt is a warning"
  make >"$T/run.log" 2>&1; make V32OPT=nosuchoptimizer >"$T/run.log" 2>&1 && [ ! -f bin/gameOpt.v32 ] && grep -qxF "$NOTE" "$T/run.log" && ok || bad "make: v32opt not installed"
  make clean >/dev/null 2>&1; [ ! -f bin/game.v32 ] && [ ! -f game.vbin ] && [ -f game.asm ] && ok || bad "make clean"
  make V32AS=nosuchassembler >"$T/run.log" 2>&1 && bad "make: a missing assembler passed" || { grep -q 'ERROR: nosuchassembler is needed to build, but was not found in PATH' "$T/run.log" && ok || bad "make: missing tool message"; }
  # the run that writes the Makefile writes no dependency file: the first make must still learn the %include files
  fresh; echo '%define DEPTEST 1' > deptest.inc; printf '%%include "deptest.inc"\n_start: jmp _start\n__error_handler: hlt\n' > d.asm
  "$BIN" --build-scripts=sh,make d.asm 2>/dev/null; NO_OPT=1 make >"$T/run.log" 2>&1; grep -q -- '-MF d.d' "$T/run.log" && ok || bad "the first make after generating assembles"
  NO_OPT=1 make >"$T/run.log" 2>&1; grep -q -- '-MF d.d' "$T/run.log" && bad "a second make assembles again" || ok
  sleep 1; touch deptest.inc; NO_OPT=1 make >"$T/run.log" 2>&1; grep -q -- '-MF d.d' "$T/run.log" && ok || bad "make: an %include touched after the first make"
  # something else writes the output (here Make.sh), with a new include: make learns it too
  sleep 1; echo '%define DEPTWO 1' > two.inc; printf '%%include "deptest.inc"\n%%include "two.inc"\n_start: jmp _start\n__error_handler: hlt\n' > d.asm
  NO_OPT=1 ./Make.sh >/dev/null 2>&1; NO_OPT=1 make >"$T/run.log" 2>&1; sleep 1; touch two.inc; NO_OPT=1 make >"$T/run.log" 2>&1; grep -q -- '-MF d.d' "$T/run.log" && ok || bad "make after Make.sh: a new %include"
  make clean >/dev/null 2>&1; [ ! -f d.d ] && [ ! -f d.d.made ] && ok || bad "make clean removes the dependency file and its stamp"
  med; "$BIN" --build-scripts=make m.asm 2>/dev/null; : > "$STUBLOG"
  make NO_OPT=1 >"$T/run.log" 2>&1 && grep -q '^MEDIAtoVIRCON a.jpg -o a_2.vtex' "$STUBLOG" && grep -q '^wav2vircon s.wav -o s.vsnd' "$STUBLOG" && ok || bad "make: other media"
  make clean >/dev/null 2>&1; make NO_OPT=1 MEDIACONV=nosuchconv >"$T/run.log" 2>&1 && bad "make: a missing MEDIAtoVIRCON passed" || { grep -q 'ERROR: nosuchconv is needed to convert media other than PNG and WAV' "$T/run.log" && ok || bad "make: missing MEDIAtoVIRCON message"; }
fi

# --- --pack: the work of the script after the assembly, done by v32as
fresh
"$BIN" --pack game.asm 2>"$T/err" && [ -f bin/game.v32 ] && [ -f game.xml ] && ok || bad "--pack makes bin/game.v32 and the definition"
grep -q 'v32as: packed bin/game.v32' "$T/err" && ok || bad "--pack says what it made"
cmp -s game.xml "$HERE/rom/golden/game.xml" && ok || bad "--pack writes the same definition as --rom-xml"
grep -q '^png2vircon gfx/bg.png -o bg.vtex' "$STUBLOG" && grep -q '^png2vircon gfx/font.png -o font.vtex' "$STUBLOG" \
  && grep -q '^wav2vircon snd/boom.wav -o boom.vsnd' "$STUBLOG" && grep -q '^packrom game.xml -o bin/game.v32' "$STUBLOG" && ok || bad "--pack calls the tools as the scripts do"
! grep -q 'png2vircon gfx/pre' "$STUBLOG" && ok || bad "--pack uses a .vtex as it is"
[ ! -f Make.sh ] && [ ! -f Make.bat ] && [ ! -f gameOpt.xml ] && ok || bad "--pack writes no script and no optimized twin"
# another name for the cartridge, in a folder that does not exist yet
fresh; "$BIN" --pack=out/g.v32 game.asm 2>"$T/err" && [ -f out/g.v32 ] && [ ! -f bin/game.v32 ] && grep -q 'packed out/g.v32' "$T/err" && ok || bad "--pack=ROM"
# a file the definition names is missing: nothing is converted or packed, the VBIN and the definition are there
fresh; mv gfx/bg.png gfx/bg.gone; : > "$STUBLOG"
"$BIN" --pack game.asm 2>"$T/err"; rc=$?
[ "$rc" = 2 ] && [ ! -f bin/game.v32 ] && [ ! -s "$STUBLOG" ] && [ -f game.vbin ] && [ -f game.xml ] && ok || bad "--pack with a missing texture (rc=$rc)"
grep -q "cannot find the texture file 'gfx/bg.png'" "$T/err" && grep -q '1 file that the ROM definition names is missing' "$T/err" && ok || bad "--pack names the missing file"
fresh; rm gfx/pre.vtex; : > "$STUBLOG"; "$BIN" --pack game.asm 2>"$T/err"
grep -q "cannot find the file 'gfx/pre.vtex'" "$T/err" && [ ! -s "$STUBLOG" ] && ok || bad "--pack: a missing .vtex used as it is"
fresh; rm gfx/bg.png snd/boom.wav; "$BIN" --pack game.asm 2>"$T/err"; grep -q '2 files that the ROM definition names are missing' "$T/err" && ok || bad "--pack counts the missing files"
# the tools
fresh; PACKROM=nosuchpackrom "$BIN" --pack game.asm 2>"$T/err"; rc=$?
[ "$rc" = 2 ] && grep -q 'nosuchpackrom is needed to pack the cartridge' "$T/err" && [ ! -f bin/game.v32 ] && ok || bad "--pack: a missing packrom (rc=$rc)"
fresh; PNG2VIRCON=nosuchconv FORCE_MEDIACONV= "$BIN" --pack game.asm 2>"$T/err"; grep -q "^MEDIAtoVIRCON gfx/bg.png -o bg.vtex" "$STUBLOG" && ok || bad "--pack: PNG2VIRCON names a program that is not there: MEDIAtoVIRCON is used"
fresh; FORCE_MEDIACONV=1 "$BIN" --pack game.asm 2>"$T/err"; grep -q '^MEDIAtoVIRCON gfx/bg.png -o bg.vtex' "$STUBLOG" && grep -q '^MEDIAtoVIRCON snd/boom.wav -o boom.vsnd' "$STUBLOG" && ok || bad "--pack: FORCE_MEDIACONV"
fresh; PACKROM=false "$BIN" --pack game.asm 2>"$T/err"; rc=$?; [ "$rc" = 2 ] && grep -q 'packrom failed\|false failed' "$T/err" && ok || bad "--pack: a packrom that fails is a failure (rc=$rc)"
fresh; printf '_a: hlt\n' > plain.asm; "$BIN" -b --pack plain.asm 2>/dev/null && [ -f bin/plain.v32 ] && grep -q '^packrom plain.xml -o bin/plain.v32' "$STUBLOG" && ok || bad "--pack for a BIOS with no textures or sounds"
# from another folder: the cartridge goes where the scripts would put it
fresh; mkdir -p src obj; cp game.asm src/; cp -R gfx snd src/; ( cd src && "$BIN" --pack -o ../obj/game.vbin game.asm 2>/dev/null ); [ -f bin/game.v32 ] && [ -f obj/game.vbin ] && ok || bad "--pack in the src/ + obj/ layout: bin/ in the parent"
# the options it cannot work with
for o in "--pack --standard" "--pack -T" "--pack -C" "--pack -O 0x100" "--pack --v32x"; do
  fresh; "$BIN" $o game.asm >/dev/null 2>&1 && bad "$o accepted" || ok
done
fresh; "$BIN" --pack -o x.vbin < game.asm >/dev/null 2>&1 && bad "--pack from STDIN" || ok
fresh; "$BIN" --pack --build-scripts game.asm 2>/dev/null && [ -f Make.sh ] && [ -f bin/game.v32 ] && ok || bad "--pack with --build-scripts does both"

echo "rom tests: passed $pass, failed $fail"
[ "$fail" = 0 ]
