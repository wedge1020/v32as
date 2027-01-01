**v32as** is an alternate, drop-in assembler for [Vircon32](https://www.vircon32.com), written in C, with a linker (`v32asld`) beside it. Give it the same source as the official `assemble` and it writes the same bytes; `v32as game.asm` writes `game.vbin` exactly as `assemble game.asm` does. Everything else is an addition you can use or ignore, and `--standard` switches all of it off.

New in this release (`@VERSION@`): tile maps, the V32SYNTH tone synth, programs written in hexadecimal machine code, and cartridges packed in one step. See "What's new" below.

## How it differs from the official assembler

- **A real preprocessor.** The official tool has `%define`, `%ifdef` and `%include`. v32as keeps them with the same meaning and adds function-like defines, `%if` expressions and compile-time arithmetic (`%eval`), multi-line macros that can check their operands, `%rep` loops, and file-local labels. It ships two small macro libraries: helpers like `INC`, `CLAMP`, `SWAP` and `PUSHALL`, and structured `IF`/`ELSE`/`ENDIF` and `WHILE`/`ENDWHILE`.
- **The internal registers.** `MOV` can read and write the CPU's `IP`, `IR` and `IV` registers, which makes self-patching code possible.
- **A friendlier language.** It adds binary, octal and `h`-suffix numbers, character literals, `true`/`false`, `label+N` operands, a label and an instruction on one line, and case-insensitive mnemonics.
- **Separate assembly and linking.** `-C` writes relocatable objects, and `v32asld` links them into a VBIN or packs them into archives.
- **Better errors.** Messages name the file and line you wrote, even inside `%include` files and macros, and show the include and expansion chain.
- **More for tools and debuggers.** It adds listings (`-T`), a verbose or step-by-step trace, and `.debug` files with byte offsets or C-level lines (`--map`, for `v32cc`). It can also write symbol, variable and relocation tables and Makefile dependency files.
- **Cartridge paperwork.** `%title`, `%texture` and `%sound` in the source make v32as write the XML that `packrom` reads, plus `Make.sh`/`Make.bat` and `Makefile` build scripts. `--pack` does the whole job at once: it converts the pictures and sounds and runs `packrom`.
- **Music and maps from their own files.** `%tone` brings in a V32SYNTH `.tone` file (instruments, songs and sound effects written as notes) with its player, and `%tilemap` places a layer of a [Tiled](https://www.mapeditor.org) map as data.
- **Machine code, if you like.** `--hex` reads a program written as hexadecimal words, checks them as instructions and writes the VBIN.
- **An interactive mode.** `v32as -i` assembles each line as you type it and shows the encoding.

## What's new since 20261207-release

**New**

- **`%tone NAME "file.tone"`**: V32SYNTH music and sound effects. The player, `lib/v32synth.inc`, uses SPU channels 4 to 15 and has separate volumes for music, effects and each voice (`docs/SYNTH.md`). The `.tone` format is the one v32cc, v32c++, v32lua, v32csharp, V32BASIC and MEDIAtoVIRCON use too.
- **`%tilemap _NAME "level.tmx" ["Layer"]`**, or `%tilemap _NAME "ground.vmap" WIDTH [HEIGHT]` for a converted map: the tiles as data, with the sizes as defines.
- **`--hex FILE.hex`**: assemble hexadecimal machine code. The listing it writes (`-T`) names every instruction and can be read back.
- **`--pack[=ROM]`**: from source to `bin/NAME.v32` without a build script.

**Fixed**

- `make` stopped on systems without readline's headers with GNU make 4.3 or later. v32as is built without line editing there now.

These are extensions: `--standard` switches the new directives off like the others.

## Downloads

Pick the zip for your system: `v32as-@VERSION@-<os>-<arch>.zip`.

| System | Architectures |
| --- | --- |
| Windows | x86_64, arm64 |
| macOS | x86_64 (Intel), arm64 (Apple silicon), once they are built: GitHub does not always have a Mac free |
| Linux | x86_64, arm64, armv7 and armv8 (Raspberry Pi) |
| OpenBSD 7.9, Haiku R1/beta6 | included when their (optional) builds succeeded |

Each zip unpacks straight into your `v32tools` folder (`/usr/local/Vircon32/v32tools`, or `C:\Program Files\Vircon32\v32tools` on Windows), or anywhere on your `PATH`. It holds:

- `v32as` and `v32asld`;
- the macro libraries in `include/v32as/`, which v32as finds by itself;
- the README, the usage guide and the manual pages in `docs/v32as/`, in English, Spanish (`*.es.md`, `man/es/`) and French (`*.fr.md`, `man/fr/`).

Check a download against `SHA256SUMS.txt`. To pack cartridges, with `--pack` too, you also need the official Vircon32 DevTools (`packrom`, `png2vircon`, `wav2vircon`), and MEDIAtoVIRCON for pictures and sounds that are not PNG or WAV.

The Linux, Windows and BSD binaries are built without GNU readline, so the interactive mode works there without line editing or history. Build from source with readline installed to get them.

## Quick start

```sh
v32as game.asm                      # game.vbin, as the official assembler writes it
v32as -i -c                         # try instructions interactively at cartridge addresses
v32as --rom-xml game.xml game.asm   # also the packrom definition, from %title/%texture/%sound
packrom game.xml                    # (official DevTools) game.v32
v32as --pack game.asm               # or all of it in one step: bin/game.v32
```

For a guided tour, start with `docs/USAGE.md`. The [README](https://github.com/wedge1020/v32as#readme) is the full reference, and the manual pages are `v32as(1)`, `v32asld(1)`, `v32as-language(7)`, `v32as-inc(3)` and `v32as-control(3)`. Bug reports and feature requests are welcome in the issues.
