# Changes

The development history of `v32as` and `v32asld`, by round, newest first. The current behaviour of everything
listed here is described in `README.md`; this file records what each round (a set of requests from the
projects that use the assembler) added or fixed. Before round 9 the assembler had the features described in the
README's "History and compatibility" section and the preprocessor phases 1 to 3 of `docs/PREPROCESSOR.md`.

## 20270101-release: release zips

- **`make release-build`** makes this system's release zip in `build/dist`, from a copy of the sources, and tries it out; **`make release-upload`** puts it
  into the release on GitHub with its checksum. Scripts: `scripts/release-build.sh`, `scripts/release-upload.sh`.
- `make archive` copies this version's release zips from `build/dist` to `../` before it cleans.
- `scripts/stage_package.sh` lays out the release zip, for the workflow and for `make release-build`.
- Release workflow: the macOS zips are optional. They are made by a job of its own (`make release-build`) that the release does not wait for, and join the
  release when GitHub had a Mac; `with_macos` turns it off. When something else fails, the release is still made, as a draft whose text says what is missing.
- The macOS tests on every push are in a workflow of their own, `ci-macos.yml`.
- Release workflow: the Windows builds install `diffutils` (`cmp`, `diff`), which the smoke test needs.
- Release workflow: a push that changes the workflow while a release is being built no longer makes its last step fail (403).
- Release workflow: the Haiku zip is made on R1/beta6. Haiku took the packages of R1/beta5 off its servers, so nothing could be installed there any more.

## 20261229-dev: converted maps in `%tilemap`

- **`%tilemap _NAME "ground.vmap" WIDTH [HEIGHT]`**: the directive now takes a `.vmap`, the converted map that `tiled2vircon`
  and `MEDIAtoVIRCON` write. The file holds only the tile numbers, so the width in tiles goes after it; the height is worked
  out, or checked if given. The same label and data as from a `.tmx`, without `_NAME_TILE_WIDTH` and `_NAME_TILE_HEIGHT`.
  `-MD` lists the file.
- `src/tmx.c` and `inc/tmx.h` (the reader shared by the v32 tools) read `.vmap` files.
- Tests: `tests/tilemap_tests.sh`.

## 20261225-dev: V32SYNTH without clicks

- `src/v32synth.c` (the copy shared by the v32 tools) has a new MIDI importer; nothing here uses it.
- **Fix: the V32SYNTH player clicked.** A note that began while another sounded, a note that ended in the middle of
  its wave, and a large step of a short envelope made the sound jump, which was heard as crackling (HULLABAHUE's
  music). The player now starts a note, and moves a voice whose volume takes a large step, where its wave is as high
  as what was heard last, and lets a finished note run to the end of its wave. For `sine`, `triangle`, `nestri` and
  the soft waves; `saw`, the pulses and the noises are made of jumps and play as before.
- The bank holds 65 heights for each of these waves in use, and the high half of instrument word 19 says where they
  are (the low half is the loop end, as before). A bank from an older v32as plays without the change. The player is
  `lib/v32synth.inc`, about 330 words longer.
- Documents: `docs/SYNTH.md` ("No clicks", costs; "The player" was in it twice). Tests: `tests/tone_tests.sh`.

## 20261224-dev: `%tilemap`

- **`%tilemap _NAME "level.tmx" ["Layer"]`** (extension, an error under `--standard`): a layer of a Tiled map, with no conversion
  step. Places the label `_NAME:` and the tiles as `integer` lines (the numbers of `tiled2vircon`) and defines `_NAME_WIDTH`,
  `_NAME_HEIGHT`, `_NAME_TILE_WIDTH`, `_NAME_TILE_HEIGHT` from that line on. The file is looked up as `datafile` does and listed by
  `-MD` (so the generated `Makefile` rebuilds when the map changes). Errors at the directive's line; flipped tiles warn.
  New: `src/tmx.c`, `inc/tmx.h` (the reader shared by the v32 tools), in the Makefile, CMakeLists.txt and the release workflow.
  Tests: `tests/tilemap_tests.sh` (run by `make test` and ctest).
- **Fix: `make` without readline's headers stopped** (`readline/readline.h: No such file`) with GNU make 4.3 or later: the test for
  them always said yes. v32as is built without its interactive line editing there now, as with `READLINE=0`.
- Documents: README (en, es, fr), `docs/USAGE*.md`, `v32as(1)` (en, es, fr), `v32as-language(7)`, `--help`.

## 20261220-dev: `--hex` (machine code in hexadecimal) and `--pack`

- **V32SYNTH per-voice volume**: `_synth_volume_voice` takes R0 = voice 1..12 and R1 = level 0..15. The persistent gain
  is multiplied by the master and music/SFX group volumes; invalid voices are ignored, zero mutes without stopping the
  sequencer, and cue restarts preserve the level. `_synth_init` restores every voice to full volume. The state uses the
  previously unused word 14 in each voice slot, so the player's allocation is unchanged; documents now give its actual
  total as 247 words rather than the stale 243. `tests/tone/play.asm` assembles the new calls, and the C and assembly
  players' independent mute/unmute traces were checked equal with `v32sim --spu-trace`.
- **`--hex`**: `v32as --hex FILE.hex` reads 32-bit words written in hexadecimal, checks them as instructions and writes the VBIN
  (`FILE.vbin`), so a program can be written straight in machine code without another tool. A file named `*.hex` is read this way
  without the option; from STDIN give `--hex`. Words: up to eight hex digits, `0x` and `_` allowed, any number per line, `;` `#` `//`
  comments. An instruction with its immediate bit set takes the next word as its immediate; the tags `instruction:`, `immediate:` and
  `data:` (a tag alone on its line holds until the next) say what words are, and data words need one. Errors (nothing written): an
  immediate bit on an instruction that takes none, a `MOV` whose mode and immediate bit disagree, an immediate missing or unasked for,
  a word that is not hexadecimal, a VBIN header whose size is wrong, an `OFFSET:` line not where its words are; only the first ten are
  shown. Warnings (`-w` silences): a field the instruction does not use that is not zero, an I/O port the console does not have.
  `-T` / `-n` list the words as for source (`OFFSET:` lines with `-b`, `-c` or `-O`) with each instruction written out as a comment,
  and that listing, or the `od -An -tx4` text of a VBIN (header included, its size checked), reads back. Not combined with the
  options that need source (`-D -U -I -E -C -g -r --symbols --map --v32x -MD -s --rom-xml --build-scripts --pack`) or more than one input.
  New: `src/hexin.c`, `inc/hexin.h` (the reader, the checker, the VBIN writer, the lister and a disassembler of the whole instruction set:
  the 1,527 instructions of `tests/cases/isa_all.asm` written out and assembled again give the same bytes); `opcode_class` and
  `port_name` in `src/tables.c`. Tests: `tests/hex_tests.sh` (run by `make test`).
- **`--pack[=ROM]`**: after the assembly, what `Make.sh` does without a script: writes the definition (`NAME.xml`), checks that every
  texture and sound file it names is there, converts them (`png2vircon`, `wav2vircon`, `MEDIAtoVIRCON`, chosen as in the scripts, with
  `PACKROM`, `PNG2VIRCON`, `WAV2VIRCON`, `MEDIACONV` and `FORCE_MEDIACONV` naming other programs) and runs `packrom` to make
  `bin/NAME.v32` where the scripts put it, or ROM. With a file missing nothing is converted or packed: the files are listed, the
  status is 2, and the VBIN and the definition stay. It uses the scripts' own plan (`make_plan` in `src/buildscript.c`, now also
  listing the `.vtex` / `.vsnd` files used as they are), so both agree on every name. The regular cartridge only: the optimized twin and
  rebuilding only what changed stay with `--build-scripts`. Not in a `v32cc` build (no way to run a program there). The Windows branch
  (`where`, quoted arguments) was written by reading, not run. Tests: `tests/rom_tests.sh`, with the stand-in tools.
- The usage error for `--rom-xml` and `--build-scripts` now names `--pack` too. Release workflow: the Haiku build line was missing
  `src/v32synth.c` (since 20261217-dev); it and `src/hexin.c` are in it now. `hexin.c` is in the Makefile and in CMakeLists.txt.
- Documents: README (en, es, fr: usage, options, the "Machine code in hexadecimal" section, `--pack` in the cartridge section),
  `docs/USAGE*.md` (a section each for `--hex` and `--pack`), `v32as(1)` (en, es, fr), `--help`.

## 20261219-dev: eight soft waves for `%tone`

- **V32SYNTH**: `wave=epiano`, `organ`, `strings`, `reed`, `flute`, `brass`, `marimba` and `choir`, mellower than `saw` and the pulses. They follow the old waves in the list, so every existing `.tone` file gives the same data. The same `v32synth.c` and `v32synth.h` as in v32lua 20261219-dev. Documented in `docs/SYNTH.md`.

- **Docs: Spanish and French in line with the English.** README.es.md / README.fr.md: `--build-scripts` also writes a
  `Makefile`; the French "Convert" step gains the `MEDIAtoVIRCON` clause for other media formats (the Spanish one now
  links to its section); `MEDIAtoVIRCON` in the list of test stand-ins; inline code split across lines is joined again
  (also in docs/USAGE.es.md / .fr.md, no text change). man/fr/man1/v32as.1, v32asld.1: five `.B word .` lines become
  `.BR word .`.

## 20261218-dev: `%tone` in the Spanish and French documents

- **Fix in the V32SYNTH core (`src/v32synth.c`)**: a bracket ends an instrument's name. `[c @maj]2 d` and `@maj[c]2` were
  written out as `@majd` and `@majc` and refused as unknown instruments. The same file as in v32lua 20261218-dev.
- **README.es.md / README.fr.md**: the "Music: `%tone`" section ("Música: %tone" / "Musique : %tone") that
  the English README has had since 20261217-dev, its line in the table of contents, `docs/SYNTH.md` in the list of other
  documents, and the preprocessor list's `%tone` line now points at the section, as in English.
- **docs/USAGE.es.md / docs/USAGE.fr.md**: section 9's title names `%tone`, and its `%tone` part has the sentence on what
  a song costs, as in English. `docs/SYNTH.md` stays in English, like the other documents under `docs/` except USAGE.
- No other change to the assembler, the linker or the player apart from the version string.

## 20261217-dev: `%tone`, the V32SYNTH tone synth

- **`%tone NAME "file.tone"`** (an extension) brings in a V32SYNTH tone bank: instruments, songs and sound effects in
  text, the format v32lua, v32cc, v32c++ and V32BASIC read too. It writes one looped wave per waveform the file uses next
  to it (`v32synth_<wave>.wav`, rewritten only when its bytes change), adds them to the cartridge's sounds as `%sound`
  would (numbered after the sounds named before it; `--rom-xml` and the build scripts convert them), includes the player
  once and places the bank: `_v32synth_bank_NAME:` and `_NAME_member:` labels in `integer` lines. The `.tone` file is a
  dependency (`-MD`). A tone file error names the file and its line.
- **The player, `lib/v32synth.inc`**: `_synth_update` (once a frame), `_synth_play`, `_synth_sfx`, `_synth_stop` and
  `_synth_playing` (R0 = a cue; 0 = the music voices for the last two), `_synth_note` (R0 to R4), `_synth_volume`,
  `_synth_init` (optional). Every register but R0 is kept. SPU channels 4 to 15, 243 words of RAM at `V32SYNTH_RAM`
  (0x3F0000 unless the program defines it first). It follows the C player of v32cc step for step: a test program's audio
  is identical, sample for sample, to the same program built with v32cc, at 595 cycles a frame on average against 1,273.
- `src/v32synth.c` and `inc/v32synth.h` are the V32SYNTH core shared with v32lua, v32cc, v32c++ and V32BASIC (format
  reader, wave tables, `v32s_asm_bank`). `src/pp.c` (`%tone`; the sound list code is now `rom_add_res`, shared by
  `%texture`, `%sound` and `%tone`), Makefile and CMakeLists.txt.
- Documents: `docs/SYNTH.md` (new), README (en, a line in es/fr), `docs/USAGE*.md` section 9, `v32as-language(7)`,
  `v32as(1)` (en/es/fr), `--help`. Tests: `tests/tone_tests.sh` (23 checks, run by `make test`).

## 20261205-dev: Makefile output, other media formats, one set of messages

- **Makefile: the first `make` learns the included files.** The run that writes the `Makefile` writes no dependency file, so the first `make` took the output as current and a changed include went unnoticed. The compile rule now touches a stamp (`NAME.d.made`), and `make` compiles again whenever something else wrote the output last (the generating run, `Make.sh`, a command typed by hand).
- **`--build-scripts=make`** writes a GNU `Makefile` with the steps of `Make.sh` (`sh,bat,make` in any combination;
  `--build-scripts` alone is still `sh,bat`). It rebuilds what changed, including `%include`d files; `make clean`
  removes what it built. `make NO_OPT=1`, `V32OPT`, `V32OPT_FLAGS`; a failing optimized step is a warning; a
  `Makefile` that v32as did not write is not replaced.
- **MEDIAtoVIRCON in the asset conversion.** PNG and WAV are converted by `png2vircon` and `wav2vircon` as before;
  MEDIAtoVIRCON stands in when the stock converter is not found (`FORCE_MEDIACONV=1`: always). Other media (`.jpg`,
  `.gif`, `.bmp`, `.tga`, `.webp`, `.mp3`, `.ogg`, `.flac`, ...) are converted by it; `MEDIACONV` names the program. In
  a BIOS build the sounds it converts get `--bios`. A project with only PNG and WAV does not need it.
- **The same messages in every tool's scripts**: `note: v32opt not used -- skipping the optimized (Opt) build`,
  `warning: v32opt failed -- skipping the optimized (Opt) build`, `warning: the optimized code did not assemble --
  skipping the optimized (Opt) build`, `warning: the optimized cartridge was not packed`, `ERROR: NAME is needed to
  build, but was not found in PATH`, `ERROR: NAME is needed to convert media other than PNG and WAV, but was not found
  in PATH`. The shared part of the generators is `v32build.h`, the same file in v32as, v32cc, v32c++ and v32lua.
- **`--title-opt=TEXT` and `--no-diff-opt-title`** set the title of the optimized cartridge.
- `src/buildscript.c`, `inc/buildscript.h`, `inc/v32build.h`, `src/main.c`; `--help`, README, `docs/USAGE*.md` and man
  pages (en/es/fr). Tests: `tests/rom_tests.sh` (with a stand-in `tests/rom/stubs/MEDIAtoVIRCON`), the golden
  `Make.sh` and `Make.bat`.

## 20261204-dev: no stale optimized cartridge

From the v32opt tutorial of v32ref.

- **The generated scripts remove an old optimized cartridge.** `Make.sh` and `Make.bat` delete `bin/NAMEOpt.v32` before
  building (and again if packing it fails), so after a build that skipped the optimized steps (`NO_OPT`, no v32opt) or
  failed them, `bin/` never holds the twin of an older program next to the new regular cartridge. v32cc's, v32lua's
  and v32c++'s scripts do the same from their `20261204-dev`. Tests: the golden `tests/rom/golden/Make.sh` and
  `Make.bat`; `make test` passes.

## 20261128-dev: output folders

- **Missing output folders are created.** `-o obj/game.vbin` used to fail with "cannot write 'obj/game.vbin': No such
  file or directory" in a tree without `obj/`. Now every file v32as and v32asld write (the output, `--rom-xml`,
  `--rom-xml-opt`, `-MD` dependency files, `-g` debug files, relocations, symbols, `--map` outputs, the linker's output)
  has its missing parent folders created first (`mkdir` on POSIX, `_mkdir` on Windows). This makes the `obj/` + `bin/`
  layout work from a fresh checkout: `v32as --build-scripts -o obj/game.vbin game.asm && ./Make.sh` leaves every
  intermediate file in `obj/` and the cartridges in `bin/`. A path that cannot be a folder (a plain file in the way) is
  still status 2. `--build-script-dir DIR` still requires DIR to exist. Tests: `tests/rom_tests.sh` (output folders),
  `tests/run_tests.sh` (unwritable output).
- **`floor()`, `ceil()` and `round()` give integers.** In `%if`, `%assign` and `%eval` expressions they used to return
  a float (`round(9.6)` was `10.0`, even `round(3)` was `3.0`), so `integer %eval(round(X))` was rejected and an integer
  argument above 2^24 lost bits on its way through a float. Now an integer argument comes back unchanged, a float one is
  rounded to a 32-bit integer (`round` sends halves away from zero), and a float out of that range (or NaN) is the error
  "value out of range for a 32-bit integer", as for `int()`. `float(round(X))` gives the float form. Documented in the
  README (en/es/fr) and v32as-language(7). Test: `tests/pp/eval_math`.
- **Fix, preprocessor**: a `%$name` line in a skipped `%if`/`%ifctx` branch with no context open was read as a directive
  ("expected identifier"). `control.inc`'s `ENDIF` hits exactly that after an `IF` without `ELSE` at the outer level
  (it `%pop`s, then skips the `%elifctx else` branch holding `%$end:`), so a lone `IF R0 ... ENDIF` failed unless it was
  inside a `WHILE`. Skipped `%$` lines are now plain skipped text. Test: `tests/pp/control_lone_if`.
- **Fix, `v32asld`: archive members.** `v32asld -o x.vbin main.v32ob box.v32ob libgfx.a` failed with "'_draw_box' is defined in
  both box.v32ob and libgfx.a(box.v32ob)" although `box.v32ob` was named: a member was pulled in for every symbol that some
  selected object leaves undefined, even when another selected object (here `box.v32ob`) defines it. Now a member is selected only
  for a symbol that no selected object defines (classic Unix archive semantics; archives are still scanned after every plain object,
  wherever they are named). Tests: `tests/run_tests.sh` (VA-5 archive block).
- **Fix, linked symbol files.** `v32asld -g` (`OUTPUT.sym`) and `--symbols` now say what the single-file ones say. The
  linker could not tell a file-local `.label` from a top-level one, so it guessed from the debug records: with a compiled object
  in the link every code label that no record named was dropped, including the global asm functions of a hand-written object
  (`bars.asm` of `examples/ch16-advanced/mixed`: `clamp` and `bar_height` were in `.debug` and not in `.sym`), and with no
  compiled object every local `.loop` was a function (`F`). Now `v32as -C` marks file-local labels in the object (symbol flag 32,
  `docs/OBJECT.md`) and the linker uses it: `.sym` has one row per top-level label, `F` when code follows (`__function_` removed
  from the name) and `R` for data, functions first and then data, each by address, and a local label is no row and does not end a
  function. `--symbols` leaves the local labels out, and `--symbols-all` (new in `v32asld`) lists them as `function.local`, both
  as `v32as` does. Objects made before this change have no flag and list their locals under the mangled name (`_f__loop`) as
  before. Tests: `tests/run_tests.sh` (the linked `.sym`, `--symbols` and `--symbols-all` equal the single-file ones).
- **Diagnostics of the assembler carry the include and macro notes.** The README promised "included from here" and
  "in expansion of macro" notes, but only the preprocessor's own errors had them: an unknown instruction, a bad operand or an
  undefined label on a line that came from an `%include`d file, a macro or a `%rep` was reported at the right file and line and
  nothing more. The preprocessor's line map (`srcloc_t`) now holds, for every line, the chain of notes (`srcnote_t`, shared by the
  lines of the same origin and rebuilt only when the include or expansion stack changes), `report ()` of the assembler prints it
  after the message (and after the `--map` note), and the postponed diagnostics (undefined label, `global` never defined)
  keep the chain with the position they keep. The preprocessor's `vmsg` prints the same chain, so the two stages cannot drift
  apart. Tests: `tests/run_tests.sh` (include, macro, `%rep`, undefined label, `--standard`, and no note for a clean include).
- **Opt build: `v32as -E -P --keep-locals`.** The generated `Make.sh`/`Make.bat` ran `v32opt` on `v32as -E -P`, where every
  file-local `.label` is renamed `function__label`: v32cc's `.for_1_start` under `__function_fill:` became
  `__function_fill__for_1_start`, and `v32opt` takes every label that starts with `__function_` for a function entry, so each loop
  became a function of its own and its loop, promotion and frame passes found nothing (`ck.c` of `examples/ch16-advanced/optimize`:
  7 transformations and 1951 cycles a frame, against 55 and 790 on the compiler's own text). Measured by hand-editing the text,
  the other difference of `-E` (the data `%define`s turned into numbers) does not matter: 55 and 790 with or without them, since
  `v32opt` resolves integer `%define`s itself. Options considered: (1) run `v32opt` on the source when it has no directive `v32opt`
  cannot read: the script would have to decide that at run time, from files it does not parse (includes), and hand-written code with a
  `%macro` or `%if` would still need `-E`; (2) a `v32opt` flag: its README has none for this and the labels are `v32as`'s business;
  (3) keep the local labels in the `-E` text. Chosen: (3), a new `-E` option `--keep-locals` that leaves `.names` as written (the
  preprocessor still checks them and notes them, so "local label used before any global label" is still an error), and the script
  passes it. Everything else `-E` does (macros, `%if`, `%rep`, `%include`, `%define`) stays, as `v32opt` cannot read those. The
  text assembles to the same program, so the Opt build stays correct for hand-written assembly, which uses the same `.labels`. Checked
  with `Make.sh` on 16 programs of `examples/` (hello, sprite, pong, snake, scroller, dodge, measure, gfx, regions, sound, tilemap,
  tables, flowers, checksum, frames, macros): the screenshot of the plain and the Opt cartridge is identical for all but the four
  that print their own cycle count (measure, tilemap, checksum, frames), and the Opt one is faster in every one but sprite, where it is a hair faster (for example pong 756 to
  695 CPU cycles a frame); `ck.c` through the generated script: 1956 to 790. Tests: `tests/run_tests.sh` (`--keep-locals`),
  `tests/rom_tests.sh` (the Pre file keeps `.labels`; goldens `Make.sh`, `Make.bat`).
- **Version**: `20261128-dev`.

## 20261126-dev: release preparation

- **Fix, `--standard`**: `-2147483648` (INT_MIN) is accepted again. The official assembler reads a decimal literal with `stoi`,
  sign included, so a `-` written right before the digits allows `2147483648`. Without the `-`, or with a space after it,
  the number is still out of range. The default mode was not affected. Tests: `tests/std/int_min*`, `tests/std/int_max_plus1`.
- **Version**: `20261126-dev` in `inc/v32as.h` and `src/ld.c`. `make version` reads it from `inc/v32as.h` and stamps it everywhere else; `make version VERSION=YYYYMMDD-status`
  (`V=` still works) rewrites both and stamps the `.TH` line of every man page, including the Spanish and French ones in
  `man/es/man1` and `man/fr/man1` (their dates in the language's own form). `VDATE=YYYY-MM-DD` sets the date of the pages.
  Without arguments it no longer stamps anything.
- **`make archive`** writes `../v32as-project-YYYYMMDD.zip`, the date being that of the `VERSION`, not today's; `make clean` removes
  `*.zip`, `*.patch` and any older `../v32as-project*.zip`.
- **`make install` / `sysinstall`** also install the documents (to `DOCDIR`, default `PREFIX/share/doc/v32as`), and take
  `DEST_LANG=en|es|fr` for the language of the documents and of the man1 pages (English where a translation is missing).
  `PREFIX` and `DESTDIR` work with `sysinstall`.
- **Translations**: `README.es.md`, `README.fr.md`, `docs/USAGE.es.md`, `docs/USAGE.fr.md` and the section 1 man pages in
  Spanish and French. The design documents and man pages of sections 3 and 7 stay in English.
- **Release workflow**: the release zips carry the translated READMEs, usage guides and man pages in `docs/v32as/`; the version
  check also covers the translated man pages; the release text lists the real downloads.

## 2026-11-25: first release (20261125-release)

- **`-i, --interactive`** starts the interactive mode. Before, it started whenever there was no input file and STDIN was a
  terminal; now that case prints the usage summary (STDERR, status 2). A pipe or redirection on STDIN is still assembled to
  STDOUT, and `-` still reads STDIN. `-i` takes no input files and refuses the options that write files or need a whole
  program (`-o -E -B -C -g -r --symbols --map -MD --rom-xml --rom-xml-opt --build-scripts --v32x -s`).
- **`--help` fits an 80-column terminal** (v32as and v32asld), grouped by topic, as a series of `fputs`.
- **Fixes (crashes and memory safety)**: an output file that cannot be written crashed in `fclose (NULL)` (now status 2); a
  macro that `%unmacro`s itself while running was used after being freed; a deeply nested `%if`/`%eval`/`%assign` expression
  overflowed the stack (now "expression is nested too deeply"); on 32-bit hosts (armv7) a corrupt object's word counts could
  wrap the linker's size check and read out of bounds.
- **Fixes (behaviour)**: a recursive macro stops at its first "nested too deeply" error instead of one per leaf of the
  expansion tree (millions of lines); long single-line expansions no longer take quadratic time (`splice` drops spent hide
  regions); a directory as the input file, `%include` file or `datafile` is an error instead of "out of memory" or empty
  input; `-o` naming an input file is refused (it used to truncate the source); a listing or `-E` output that stopped at an
  error is removed, so `make` does not take it as up to date; `--v32x-data` checks its number; `v32asld -A` reads every
  member before it writes, so a failed run no longer destroys an existing archive; errors inside a `%rep` outside any macro
  point at the body line, not at `%endrep`.
- **`--standard` closer to the official tool**: a bare port value only as the value of `out`; a decimal literal above
  2147483647 and a denormal float are errors; `-0xFFFFFFFF` wraps; a trailing comma in `integer`/`float` lists is accepted;
  directive keywords are lowercase only. Accepted cases that stay are listed in the README.
- **Portability**: Windows (MinGW-w64) builds: `inc/portable.h` (`_fullpath` for `realpath`, `gnu_printf` format checks,
  binary-mode stdio so a VBIN on STDOUT and the text side files are the same bytes as elsewhere), no `getline` in the
  non-readline REPL, `\` as a path separator for output names and build scripts; the heapstat stubs are `static inline`; the
  Makefile passes `CFLAGS`/`LDFLAGS` when linking (sanitizer, `-m32` and cross builds); an empty `LIBDIR` (relocatable
  builds) is skipped.
- **Release plumbing**: `.github/workflows/release-builds.yml` (Windows x86_64/arm64, macOS, Linux x86_64/arm64/armv7/armv8,
  optional OpenBSD and Haiku; zips in the `v32tools` layout, checksums, a draft release from `.github/release-notes.md`),
  `.github/workflows/tests.yml` (the suite on every push: gcc, clang without readline, ASan/UBSan; macOS build), and
  `scripts/smoke_test.sh` (versions, `%include <...>` from the package layout, `-C` + link, `-i`). `.gitignore` no longer
  hides the tests' golden `.hex`, `.map` and `.out` files.
- **Tests run on macOS/BSD**: `tests/run_tests.sh` no longer needs GNU `od -w` (a `hex4` helper over plain `od`, in the
  goldens' format) or GNU `wc` spacing; `tests.yml` runs the suite on macOS too.
- **`make realcheck`** (`tests/realcheck.sh`): builds the official `assemble` and `compile` from a ComputerSoftware
  checkout (`../ComputerSoftware[.git]` or `STOCK=DIR`) and compares VBIN and `-g` output (all three modes) for its
  sample programs, the C tests (shipped and freshly compiled), the ROM packer test and this project's test sources;
  `COMBO=1` adds ~52,000 opcode/operand programs. First run: 593 agree (51,812 with `COMBO=1`), 0 differences beyond
  `tests/realcheck.known`. CI runs it on every push (and the sweep weekly).
- **`--standard` `datafile` lookup**: the current directory first, as the official tool opens the path (found by
  realcheck: a same-named file next to an included source could be picked instead); next to the source stays as a fallback.
- **Documentation**: `docs/USAGE.md` (a task-oriented guide), README quick start and "How it differs from the official
  assembler", the library search path and the `--standard` details documented, man pages updated for `-i`.

## 2026-11-21: memory use, round 2 (VA-7, VA-8, VA-11 of the v32nix proposal), `--stats`

- **File-local label names are kept only when read.** The preprocessor noted every `.local` label twice (mangled and `function.local`) in a
  table; now only for `-g` and `--symbols` (`pp_set_keep_locals`), as the mangled name and the length of its global part; `function.local` is
  made when `--symbols-all` asks for it (`pp_local_name`), `-g` and `--symbols` without `-all` ask only whether a label is local (`pp_is_local`).
  Nothing else reads them (errors, `-C`, `-r`, `--map` and the REPL use the assembler's own names).
- **Arrays sized from the input.** The line map is reserved from the line count (a text) or the file size (a file) and cut to its lines after
  preprocessing, and freed once the text is assembled; the output words and the forward references are reserved from the length of the text,
  and `asm_finish` frees the fixups and cuts words, address list and debug records to size.
- **`--stats`**: the high-water mark and live heap of v32as itself on STDERR (`inc/heapstat.h`, `src/heapstat.c`: counting wrappers over
  malloc/calloc/realloc/free/strdup, sizes from `malloc_usable_size`/`malloc_size`; not available elsewhere).
- Outputs are byte-identical, with and without `-g`, `--symbols`, `--symbols-all`. Tests: `tests/locals` (goldens made with the previous build).
- **VA-9, streaming**: for binary output the last (usually only) input file is assembled as the preprocessor emits it
  (`pp_set_sink`; `asm_stream_begin/line/end`), one line per `yyparse` on a reusable buffer (`v32_lex_line_begin/end`), so neither the
  preprocessed text nor the line map is kept; the line being parsed is located by `asm_resolve` from the line's own `srcloc_t`. Forward
  references keep file, line and column only (`fixup_t`, two words less). The assembler's messages for that file are held back and written when
  the preprocessor is done (dropped if it failed), so order, text and exit status are as when the text was assembled afterwards; `-E`,
  `-T`/`-n`, `-v`, `-s` and files before the last (a failed one must leave the assembler as it was) keep the whole-text path.
  `--stats` "after preprocessing" is then after assembling too. Peak on the stand-in for `ls2` (8.6 K lines): 810 K -> 509 K bytes plain
  (the console saves the text's characters and 3 words a line, about 199 K words), 1272 K -> 970 K with `-g --symbols`. Outputs are
  byte-identical (all tests, 3850 runs of many modes against the previous build, the stand-in and one three times its size).
- **Fix (heapstat link)**: with `V32AS_HEAPSTAT` 0, `heapstat_get` / `heapstat_mark` are static stubs in `inc/heapstat.h`, so a build
  without `src/heapstat.c` (v32nix builds a fixed list of sources) links; `__linux__` counts only with `__GNUC__` and without `__V32CC__`;
  `V32AS_NO_HEAPSTAT` still forces it off.
- **`--stats` on the console** (`__V32CC__`, `inc/heapstat.h`, no new source file): words, from libc's `v32_heap_info` (used, free, largest hole, heap start/end)
  after preprocessing (after assembling, for a streamed file) and at the end, and the **peak break** (`sbrk (0)` minus the heap's start, sampled after every
  `xrealloc`: a lower bound, as libc keeps no high-water mark; stdio and lexer buffers between two samples are not seen). `peak used` is only the larger of the two
  `used` figures. The host path is unchanged. Measured on v32nix in v32sim (the current `v32as.x`, 147 906 words, on the host's `ls2.s`: peak break **91 331** words, the result byte-identical to the host-built `ls2.x`, and the same
  from `cc -S` run on the system); with streaming off, 301 756. The host trace replayed through libc's allocator with word sizes gave 91 812 and 302 239 (original, VA-7/8/9 all off: ~399 K).
- Not done: VA-10 skipped.

## 2026-11-09: ROM definition directives, `--rom-xml`, `--build-scripts`

- **`%title`, `%version`, `%texture`, `%sound`** (not under `--standard`): the cartridge's name and version and its images and sounds, as
  `v32cc` has them in `#title`, `#version`, `#texture`, `#sound`. `%texture NAME "file"` defines NAME as the number of the entry in its list
  (`%version` must be `digits.digits`, as `packrom` requires: an error otherwise; textures and sounds are numbered on their own, in order of first appearance; the same file again keeps its number). The file is looked for
  next to the source holding the directive, then in the `-I` directories. Collected by the preprocessor (`pp_rom_*` in `inc/pp.h`); the assembled
  program is the same with or without them.
- **`--rom-xml FILE`, `--rom-xml-opt FILE`**: write the definition `packrom` reads. A `.png` / `.wav` is named as the `.vtex` / `.vsnd` that
  `png2vircon` / `wav2vircon` make next to the XML (equal base names get `_2`, `_3`, also across upper and lower case); other files by their path
  from the XML. Attribute text is XML-escaped (v32cc's writer does not).
- **`--build-scripts[=sh,bat]`, `--no-build-scripts`, `--build-script-dir DIR`**: `Make.sh` / `Make.bat` that rebuild the cartridge from the
  optimizer on: `v32as -E -P` then `v32opt -O3` on the preprocessed source (only if installed; `v32opt` does not know `%macro`/`%if`/`%rep` and
  deleted a store that an `%else` branch overwrote; a failure only drops the `NAMEOpt` cartridge; `V32OPT_FLAGS` replaces `-O3`), `v32as` (same options, definitions rewritten each
  time), `png2vircon` / `wav2vircon`, `packrom`. Modelled on `v32cc`'s build scripts (`src/buildscript.c`, `inc/buildscript.h`), without the Makefile
  format. The scripts `cd` to their own directory, take the tools from `V32AS`, `V32OPT`, `PACKROM`, `PNG2VIRCON`, `WAV2VIRCON`, and skip the
  optimizer when `NO_OPT` is set.
- **A script is never replaced while it runs, nor a hand-written one at all.** The marker line `Generated by v32as` has to open a comment line; a file
  without it (including `v32cc`'s) is kept with a warning. The scripts call `v32as --no-build-scripts` and set `V32AS_BUILD_SCRIPT`, which
  v32as honours the same way. An unchanged script is not touched; a changed one is written to a temporary file and renamed over the old one.
- `-C` with these directives warns that objects do not store them. Not done: a Makefile format; ROM data in objects and in `v32asld`.
- Tests: `tests/rom_tests.sh` (in `make test`; golden `Make.sh`, `Make.bat` and XML in `tests/rom/golden`, stand-in tools in `tests/rom/stubs`).

## 2026-11-08: CMake build, `-j` fix, `PREFIX` in `sysinstall`; version `20261108-dev`

- **A CMake build** (`CMakeLists.txt`, `cmake/cmake_uninstall.cmake.in`), laid out after v32lua's, alongside the
  Makefile (the two never share products; build in `build-cmake`, not `build`). Needs flex and bison; GNU readline
  is optional (`-DV32AS_READLINE=OFF`). Installs as `make sysinstall` does (`bin/`, `share/man/man{1,3,7}`,
  `share/v32as/lib`), documents under `Vircon32/v32tools/docs/v32as`; on Windows (MSYS2/MinGW) under
  `<Program Files>/Vircon32/v32tools`. `ctest` runs the regression tests, `exe_relative` and `mancheck`.
- **`make -j` no longer corrupts the parser.** `build/parser.tab.c` and `parser.tab.h` were one two-target rule, so
  bison ran twice at once; the header now depends on the `.c`.
- **`make sysinstall` honours `PREFIX`** (it was fixed to `/usr/local`); new `make sysuninstall`.
- `%include` is also looked for in `include/v32as` beside the program (the Windows install layout, moved).
- Version `20261108-dev`.

## 2026-11-05: `OUTPUT.sym` (SA-3), `make version`

- **`%include` finds the macro libraries by itself.** After the `-I` directories (and not with `--standard`), v32as searches the directory `make install` put `lib/*.inc` in (compiled in from `LIBDIR`) and, next to the program, `lib`, `../lib`, `../share/v32as/lib` and `../Vircon32/v32tools/include/v32as`; only those that exist. So `%include "v32as.inc"` works with no `-I` after an install under any prefix or from an unpacked release. The program's own location comes from `/proc/self/exe` (Linux), `GetModuleFileNameA` (Windows) or `_NSGetExecutablePath` (macOS), else `argv[0]`/`$PATH`. The Windows and macOS branches were not compiled here. `tests/exe_relative.sh`.
- **Version 20261105-dev**, stamped with the new `make version [V=... VDATE=...]` (the `VERSION` macros of `v32as` and `v32asld` and the `.TH` line of every man page). `make install` and `make sysinstall` (PREFIX=/usr/local) were already there, with `uninstall`.
- **A resolved symbol file from `-g` (SA-3).** `v32as -g` (not `--standard`) and `v32asld -g` also write `OUTPUT.sym` (`prog.vbin.sym`) in the
  format of v32cc's `NAME.asm.sym`: `kind,name,address,words,cfile,cline` with F (function: top-level label followed by code, name without
  `__function_`, size to the next top-level label, position of its first instruction), R (data label) and V (`%define global_NAME` with words 0
  = not known, `%define var_NAME` of v32lua with words 1). Addresses are always CPU addresses, whatever the `-g` mode. The linker writes F and R
  only (an object holds no `%define`s) and takes a code label for a function when a debug record names it. Details: README, "The .sym file".
  Nothing existing changes except that a new file appears next to `.debug`.
- **`;@home FROM TO` (v32opt's SO-1).** A variable whose home moved (`;@home BP-3 R5` ... `;@home R5 BP-3`, or `TO` = `optimized-out`) gets a new `.vars` record from that point, in its own block; the old one ends there. `tests/markers/c_home.asm`.
- **A `;@var` outside any function lasts to the end of the program.** v32cc's globals (`;@var NAME loc=global_NAME`, written at the top) used to
  end at the first `;@src -`; now only variables of a function (or of a block in it) end there. `tests/markers/c_globals.asm`.

## 2026-11-04: functions of C producers, `;@lang`, symbol locations in `.vars`

- **Function ends for non-Lua producers (SA-1).** `;@lang X` (a comment line of its own, the first one counts) is now read. With a
  language other than `lua`, a new top-level `__function_NAME:` label ends the previous function (its `;@var` ranges and blocks end at that
  label's address, where the FUNCTION column of `.debug` changes), so `v32cc` (`;@lang c`) needs no `;@src -` or `;@fn` after each body. A
  `;@fn` above a label stays a hint for every language. Without `;@lang`, or with `lua`, the behaviour is the same as before.
- **Symbol locations in `.vars` (SA-2).** `;@var NAME loc=SYMBOL` with a label, `label+N`, or a `%define`d name that is a number (v32lua's
  `var_NAME`) or a label is written as `@0xADDRESS` in the LOC column when known at the end of the assembly (a label in the style of the
  `-g` mode, a `%define`d number as it is); registers, `@0x...` and `-` are unchanged; an unknown symbol stays text and warns under
  `-Wmarkers`. With `-C` a `%define`d number is resolved by `v32as`, a label by `v32asld -g` (the object holds the text), giving the same
  file as the joined source.
- **`# lang X` (SA-4).** With `;@lang X` in marker mode the first line of `NAME.vbin.debug` is the comment `# lang X`, and the same line
  starts `NAME.vbin.vars`. Readers must skip lines that start with `#`. Not with `--map`, plain `-g` or `--standard`. **The `.debug` of a
  source that has `;@lang` therefore changes by that one line** (the goldens of `tests/markers/bench*.debug` got it).
- **Object format version 4** (`docs/OBJECT.md`): a version 3 object plus the language and two flags, written only for a source with a
  `;@lang` (in marker mode or with `;@var` lines). Versions 1 to 3 are still read, and objects without `;@lang` are byte-identical to before.

## 2026-10-27: memory use (so that v32as runs on v32nix)

A named file goes through the preprocessor a line at a time, the preprocessor's output is scanned in place, each
file-local label is remembered once, and the debug records and the address list are kept only for `-g`, `-r`, `-C`
and `--symbols-all`. The output is the same.

## Round 9 (answers to V32AS-PROPOSAL)

- **`datafile` search (VA-1)**: absolute path; the directory of the file holding the directive; each `-I DIR`;
  the current directory. The error lists the places tried: `cannot open data file "x" (looked in out/, ../data/, .)`.
  `--standard` keeps the two old places (no `-I`, as for `%include`).
- **`--symbols FILE` (VA-2)**: `address,name,kind` per label, sorted by address; kind `F` (code follows), `D` (data
  follows, or nothing). `--symbols-all` adds file-local labels as `function.local` and every `%define global_NAME number`
  as kind `V`, and every `DATASYM+N` the program refers to (see `datasym`) as `N,DATASYM+N,V`: the offset in the
  address column. Not available with `-C` (use `v32asld --symbols`).
- **`-D` against `%define` (VA-3)**: a `%define` of a `-D` name warns (the file still wins); `-D!NAME=VALUE` or
  `--force-define NAME=VALUE` makes the command line win. A `%define` that changes a macro's value warns
  (`-Wredefine`, on by default; `-Wno-redefine`, `-w` and `--standard` silence it).
- **`--map` (VA-4)**: file names are compared exactly first, then by base name (the longest shared directory tail wins),
  so `main.asm` in the map matches `out/kernel/main.asm`. If no instruction matches at all, a warning names the
  names found in the map.
- **v32asld (VA-5)**: `--symbols FILE`; `-A FILE` makes an archive (`V32-VARC`) of objects; archives given as operands or
  with `-L DIR -l NAME` (libNAME.a) are mined after the objects, a member being linked only when it defines a symbol still
  undefined; `--entry SYMBOL` puts a two-word `jmp SYMBOL` first unless the symbol is already the first word;
  `--v32x --data N [--entry SYMBOL|OFFSET]` writes a V32X executable (header + image linked at 0x100000).
  ``undefined reference to `x' (first used in a.v32ob)``, once per symbol.
- **`-MD -MMD -MP -MF FILE -MT TARGET` (VA-6)**: the sources, `%include` files and `datafile` files read, as a Makefile rule
  (default file: the output name with `.d`).

## Round 10 (answers to the V32DOS proposal)

- **Bug fixed (VA-1)**: a symbol's `datasym` flag was never initialised, so on larger inputs ordinary labels read
  as datasyms and `-r` listed code relocations as `,D` (the V32DOS `byteaddr` module: `call __function_main`).
  `tests/reloc/` runs the reduced repro with the heap poisoned (`MALLOC_PERTURB_`).
- **`datasym` in objects (VA-1)**: `v32as -C` accepts `datasym`, the object records it (format version 2) and
  `v32asld -r FILE` (also `--emit-relocs FILE`) writes the third column, `,C` or `,D`, as `v32as -r` does. A datasym
  has the value 0 in every object and is not moved by the link.
- **`-C` with `--map` (VA-2)**: the object stores the C file and line (and the function) of each instruction in place
  of the assembly ones; instructions the map does not know are left out, as in `-g --map`. `v32asld -g` then writes
  the C-level `.debug` file, the same as `v32as -g --map` would on the joined source. (Object format version 2.)
- **Partial link (VA-3)**: `v32asld -R -o ab.v32ob a.v32ob b.v32ob` (not `-r`, which is the relocation list) joins
  objects into one object. Globals stay global, an `extern` another input defines becomes a reference to it, the
  others stay `extern`; relocations, datasyms and debug records are kept, so linking `ab.v32ob` equals linking
  `a.v32ob b.v32ob`. Archives and `-l` work as in a full link. It refuses `-b -c -O -g -r --symbols --entry --v32x`.
- **Diagnostics through `--map` (VA-4)**: with `--map FILE` (no `-g` needed) every error and warning of the
  assembler or the preprocessor is followed by `a.c:123: note: the assembly line above was generated from here`
  (the function is named when the map has it), or, for a line with no entry of its own, by
  `... it follows the code generated from here` naming the nearest earlier mapped line.
- **The `-r` file (VA-5)**: its format is documented in the README ("The -r (relocation) file").

## Round 11 (answers to PROPOSAL-v32as: `;@src` markers)

- **`-g` reads `;@src` markers (no `--map` needed)**: a comment line of its own, `;@src FILE:LINE` (or `FILE:LINE:COL`;
  `;@src -` for "no source"), as `v32lua -g` writes it (see V32DBG-SPEC). When the source has any marker,
  `NAME.vbin.debug` gets `ADDRESS,FILE,LINE[,FUNCTION]` from them: one entry per marker, at the address of the first
  instruction after it (so two consecutive markers naming the same line give two entries; markers with no instruction
  between them give one, for the last). An instruction no marker starts has no entry (those before the first marker have
  none at all). FILE is split from LINE at the last `:` (or the last two when both end in digits), so a drive letter is
  fine. The marker must be the first thing on its line (a trailing `;@src ...` after an instruction is only a comment).
  Markers survive `%include` and macros as the comments they are; the file name in the marker is what is written.
- **`;@src -` (v32sim request)**: the first instruction after it gets the entry `ADDRESS,-,0` (file `-`, line 0, no
  function), so the sim knows where the last source line ends and the runtime begins. A malformed marker counts as
  `;@src -`. Instructions before the first marker still have no entry.
- **FUNCTION**: the function the instruction is in (rules for where functions start and end came in round 12), written
  `NAME` (`__function_main:` -> `main`, `__function_f__l0:` -> `f__l0`); no fourth column outside functions. Every entry
  of a function has it, not only the first. Unlike plain `-g` (which writes the first label at the address) no other
  label is written in marker mode.
- **`--map FILE` still works**: for an instruction the map names, the map's entry is written; every other marker still
  gets its own. `v32cc` writes no markers today, so its output does not change.
- **`-C`**: the object stores the marker entries in place of the assembly lines (format version 2; function word
  `0xFFFFFFFE` means "no function, and `v32asld -g` must not add a label"), so `v32asld -g` writes the same file as
  `v32as -g` on the joined source. The `--map` precedence is the same.
- **`--standard`**: markers are comments; `-g` writes the assembly lines as before.
- **`-Wmarkers`** (off by default; `-Wno-markers`): warn about a `;@src` whose `FILE:LINE` is malformed (no `:`, a line that
  is not a number >= 1, nothing after `;@src`). Such a marker is treated as `;@src -` (entry `-,0`): no source is better
  than a wrong line. `-w` silences it.
- Tests: `tests/markers/` (golden `.debug` files; markers and `--map` of the same lines give the same file; `--map` wins;
  `-C` + `v32asld -g` and a partial link give the same file; the program is byte-identical with the markers removed).

## Round 12 (answers to V32DBG: `;@var`, `;@scope`, functions)

- **`NAME.vbin.vars`** (with `-g`, next to `NAME.vbin.debug`; only when the source has `;@var` lines; an old file is removed
  otherwise): the locals as address ranges, which only the assembler can compute. Addresses as in `.debug` (`-g`, `-g vbin`,
  `-g v32`), END being the first address that is out of scope. One CSV line each, in order of START (a block before its
  variables): `scope,START,END,DEPTH[,FUNCTION]` and `var,START,END,NAME,LOC,TYPE,FLAGS,DEPTH[,FUNCTION]`. `LOC` is the
  `loc=` as written (`BP-3`, `BP+2`, `R5`, `@0x20003000`, a symbol; `-` for `optimized-out`), `TYPE` the `type=` (`-` if
  none), `FLAGS` the bare words after it (`boxed`, `optimized-out`, joined by `+`; `-` if none; `key=value` words other than
  `loc`/`type` are ignored). `DEPTH` is 0 for the function's own scope and 1, 2, ... for blocks in it, so the sim can pick
  the innermost of two variables with the same name. The scope lines are the `;@scope {` ... `}` blocks.
- **Ranges.** A `;@var` is in scope from the first instruction after it. It ends at the `;@scope }` of the block it was
  declared in, or, with no block, at the end of the function; or at another `;@var` of the same name in the same block (a
  new home, e.g. the optimizer's `loc=R5`, or `;@var NAME optimized-out`). A same-name `;@var` in a nested block shadows and
  does not end the outer one. Empty ranges (`do end`) are left out. An unbalanced `;@scope }` is ignored and an open block
  is closed with its function (both warn under `-Wmarkers`).
- **Functions** (also for the `FUNCTION` column of `.debug`): a function starts at a `__function_NAME:` label and ends at the
  line `;@fn __function_NAME ...` that the Lua compiler writes after its body, at a `;@src -`, or at the end of the program.
  Functions nest (a Lua closure's body sits inside its parent's code, and the parent's code after it is the parent's again),
  and code between functions or after `;@src -` (global initialisation, the runtime) has no function. A `;@fn` written above
  a label (the runtime's `clobbers=` form) is not an end. `__function_NAME_return:` is not a function.
- **Multi-file (`-C`).** The object stores the records (format version 3, see `docs/OBJECT.md`) and `v32asld -g` writes
  `NAME.vbin.vars` as `v32as -g` would for the joined source; `v32asld -R` keeps them. Tested with two files, one function each.
- **`-Wmarkers`** also covers `;@var` (no NAME or no `loc=`), `;@scope` (not `{` or `}`) and the block errors above.
- `--standard`: the `;@` lines are comments; no `.vars`.
- Tests: `tests/markers/` has the `v32lua -g` samples `lua_dbg.asm` and `lua_edge.asm` (the runtime replaced by stubs) with
  their `.debug` and `.vars`, `vars.asm` (every rule above), and `vl1.asm`/`vl2.asm` (linked == joined).

## Release preparation (2026-11-04)

- `make install` also installs `v32asld`, the macro libraries and the man pages; `make uninstall`, `make mancheck` added;
  `make sysinstall` installs under `/usr/local`.
- Manual pages: `v32as(1)`, `v32asld(1)`, `v32as-language(7)`, `v32as-inc(3)`, `v32as-control(3)`.
- `README.md` rewritten as a user-facing document (this file takes over the round-by-round notes).
- Documentation corrected where it disagreed with the program: the `--standard` row for `datafile`, the format of the `-E`
  markers (`# LINE "FILE"`), the `v32asld -w` help text, the message quoted in `lib/v32as.inc`, and the status notes in
  `docs/PREPROCESSOR.md`. `v32as --help` now lists `-B, --binary` and says that `-I` also applies to `datafile`.
