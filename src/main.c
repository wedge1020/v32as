//
// main.c: command-line front end for v32as, the C implementation of the Vircon32
// assembler. Handles option parsing, file and STDIN input, and the interactive mode.
//
// run for help:          ./v32as --help
// assemble to a VBIN:    ./v32as program.asm              (writes program.vbin, cartridge base)
// assemble to a listing: ./v32as --text --cart program.asm
// interactive mode:      ./v32as -i
// (with no input files and a terminal on STDIN, the usage summary is printed)
//
// The bash v32as options (bios, cart, none, binary, step, verbose, help) are still
// accepted as bare words, as long as no file with that name exists.
//
////////////////////////////////////////////////////////////////////////////////////////

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <errno.h>
#include <getopt.h>
#include "hexin.h"
#include <unistd.h>
#include <stdint.h>
#include <limits.h>
#include <sys/stat.h>
#if defined(_WIN32)
#include <windows.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#endif

#ifdef HAVE_READLINE
#include <readline/readline.h>
#include <readline/history.h>
#endif

#include "v32as.h"
#include "portable.h"
#include "buildscript.h"

typedef struct
{
    int          bios;
    int          debug;
    dbgmode_t    debug_mode;
    int          origin_set;
    uint32_t     origin;
    int          cart;
    int          binary;
    int          step;
    int          verbose;
    int          help;
    int          version;
    int          interactive;       // -i: the interactive mode (REPL)
    int          text;              // -T: print a listing instead of writing a VBIN
    int          none;              // -n: no base address (implies --text)
    int          binary_explicit;   // -B was given
    int          v32x;              // --v32x: a v32nix executable (8-word header, then the words), needs --origin
    long         v32x_data;         // --v32x-data=N: zeroed data words after the image (else %define __V32X_DATAWORDS, else 0)
    int          v32x_data_set;
    int          standard;          // --standard: strict official-assembler behaviour
    int          no_warn;           // -w
    int          preprocess;        // -E: stop after preprocessing
    int          no_markers;        // -P: no line markers in -E output
    int          keep_local_names;  // --keep-locals: -E leaves file-local .labels as written
    const char  *output;
    int          object;            // -C: write a relocatable object
    const char  *relocs;            // -r FILE: list of address-holding words
    const char  *map;               // --map FILE: compiler debug file to merge into -g
    const char  *symbols;           // --symbols FILE: label table
    int          symbols_all;       // --symbols-all: also .local labels and compiler variables
    int          stats;             // --stats: v32as's own heap use on stderr
    int          dep;               // -MD: write a dependency file
    const char  *dep_file;          // -MF FILE
    const char  *dep_target;        // -MT TARGET
    int          dep_phony;         // -MP
    int          no_redefine;       // -Wno-redefine
    int          warn_markers;      // -Wmarkers: warn about a malformed ;@src line
    const char  *rom_xml;           // --rom-xml FILE: the ROM definition for packrom
    const char  *rom_xml_opt;       // --rom-xml-opt FILE: the same for the v32opt build
    int          build_scripts;     // --build-scripts: 1, --no-build-scripts: -1
    const char  *script_formats;    // --build-scripts=FORMATS
    const char  *script_dir;        // --build-script-dir DIR
    const char  *title_opt;         // --title-opt=TEXT: the title of the optimized definition
    int          same_opt_title;    // --no-diff-opt-title
    int          hex;               // --hex: the input is hexadecimal machine code, not assembly (a .hex file implies it)
    int          pack;              // --pack: also convert the assets and pack the cartridge (packrom)
    const char  *pack_rom;          // --pack=FILE: where the packed cartridge goes
}
options_t;

// -D / -U in command line order
typedef struct
{
    const char  *arg;
    int          undef;
}
macro_opt_t;

////////////////////////////////////////////////////////////////////////////////////////
//
// Usage
//
static void  usage (FILE *fp)
{
    // the text is laid out for an 80-column terminal (no line over 79 characters)
    fputs ("usage: v32as [OPTION...] [ASMFILE...]\n"
           "       v32as -i [OPTION...]\n"
           "Assemble Vircon32 assembly into a VBIN file (ASMFILE.vbin by default), like\n"
           "the official 'assemble' tool.\n"
           "\n", fp);
    fputs ("Output and target:\n"
           "  -o, --output=FILE    output file (default: the input file with a .vbin\n"
           "                       extension; STDOUT when reading STDIN)\n"
           "  -b, --bios           assemble for the BIOS (addresses start at 0x10000000)\n"
           "  -c, --cart           assemble for a cartridge (0x20000000; the default)\n"
           "  -O, --origin=ADDR    assemble for any base address (e.g. code run from RAM)\n"
           "  -T, --text           print a listing (the instruction encodings) instead of\n"
           "                       writing a VBIN; addresses only with -b, -c or -O\n"
           "  -n, --none           the same as --text with no base address\n"
           "  -B, --binary         write a VBIN (already the default; not with -T/-n/-E)\n"
           "  -C, --object         write a relocatable object (ASMFILE.v32ob) for v32asld;\n"
           "                       'global'/'extern' name the symbols objects share\n"
           "      --hex            the input is machine code written as hexadecimal words\n"
           "                       (a .hex file is read so too): it is checked as\n"
           "                       instructions and written as a VBIN, or listed with -T\n"
           "      --v32x           write a v32nix executable (V32X: an 8-word header, then\n"
           "                       the program) instead of a VBIN; needs --origin\n"
           "      --v32x-data=N    the data words after the program (default: the\n"
           "                       source's %define __V32X_DATAWORDS, from v32cc\n"
           "                       --data-after-text)\n"
           "\n", fp);
    fputs ("Debug and tool output:\n"
           "  -g, --debug[=MODE]   also write OUTPUT.debug (address,file,line[,label]);\n"
           "                       MODE is program (default), vbin or v32, as in the\n"
           "                       official \"-g MODE\". ';@src FILE:LINE' lines (v32lua -g,\n"
           "                       v32cc -g) give the entries, with the function as a 4th\n"
           "                       column; ';@var'/';@scope' lines also write OUTPUT.vars\n"
           "      --map=FILE       v32cc's debug file: -g, -C and the diagnostics then name\n"
           "                       the C file and line of each instruction\n"
           "  -r, --relocs=FILE    write 'index,value' for every word that holds an address\n"
           "      --symbols=FILE   write the label table: 'address,name,kind' per label\n"
           "                       (kind F: code, D: data)\n"
           "      --symbols-all    with --symbols: also file-local and compiler labels,\n"
           "                       and DATASYM+N variables (kind V)\n"
           "  -MD, -MMD            write the sources and the files they read as a Makefile\n"
           "                       rule to OUTPUT.d; -MF FILE names it, -MT TARGET the\n"
           "                       target, -MP adds an empty rule for each dependency\n"
           "      --stats          print v32as's own heap use on STDERR at the end\n"
           "\n", fp);
    fputs ("Cartridge files:\n"
           "      --rom-xml=FILE   also write packrom's ROM definition from the source's\n"
           "                       %title, %version, %texture, %sound and %tone\n"
           "      --rom-xml-opt=FILE  the same for the optimized (v32opt) build\n"
           "      --title-opt=TEXT  the title of the optimized definition (default: the\n"
           "                       title and \" [optimized]\")\n"
           "      --no-diff-opt-title  give the optimized cartridge the same title\n"
           "      --build-scripts[=sh,bat,make]\n"
           "                       write Make.sh and Make.bat (and with make, a Makefile),\n"
           "                       which rebuild the cartridge; textures and sounds that are\n"
           "                       not .png / .wav are converted with MEDIAtoVIRCON\n"
           "                       (a script v32as did not write is never replaced)\n"
           "      --build-script-dir=DIR  write them in DIR, not next to the first source\n"
           "      --no-build-scripts  never write them (V32AS_BUILD_SCRIPT=1: the same)\n"
           "      --pack[=FILE]    after assembling, write the ROM definition, convert the\n"
           "                       textures and sounds and pack the cartridge with packrom\n"
           "                       (bin/NAME.v32 where Make.sh would put it, or FILE); a\n"
           "                       missing texture or sound file stops it before packing\n"
           "\n", fp);
    fputs ("Preprocessor:\n"
           "  -D, --define=NAME[=VALUE]\n"
           "                       predefine NAME (VALUE defaults to 1); a %define in the\n"
           "                       source warns and wins, unless written -D!NAME=VALUE (or\n"
           "                       --force-define), when the command line wins\n"
           "  -U, --undef=NAME     remove a predefined symbol (in command line order)\n"
           "  -I, --include=DIR    add DIR to the %include, datafile and %tilemap search path\n"
           "  -E, --preprocess     only run the preprocessor and print the result\n"
           "  -P                   with -E: omit the '# LINE \"FILE\"' markers\n"
           "      --keep-locals    with -E: leave the file-local .labels as written (not\n"
           "                       renamed to function__label), as v32opt reads them\n"
           "      --standard       the official 'assemble' exactly: no language extensions,\n"
           "                       no extended preprocessor, the official -v messages\n"
           "\n", fp);
    fputs ("Messages and modes:\n"
           "  -w, --no-warnings    inhibit all warnings\n"
           "  -Wno-redefine        no warning when a %define changes a macro's value\n"
           "  -Wmarkers            warn about malformed ;@src, ;@var and ;@scope lines\n"
           "  -v, --verbose        trace the assembly of every instruction on STDERR\n"
           "  -s, --step           pause after each statement (input files only)\n"
           "  -i, --interactive    the interactive mode: each line is assembled as soon as\n"
           "                       it is entered (.help there lists its commands)\n"
           "  -h, --help           display this usage information and exit\n"
           "  -V, --version        display the version and exit\n"
           "\n", fp);
    fputs ("With '-', or with no ASMFILE and STDIN redirected or piped, the source is\n"
           "read from STDIN and the VBIN written to STDOUT. With no ASMFILE at a\n"
           "terminal, v32as prints this summary. The bash-style words bios, cart, none,\n"
           "binary, step, verbose and help are accepted in place of their options.\n", fp);
}

////////////////////////////////////////////////////////////////////////////////////////
//
// --v32x: the v32nix executable (v32nix inc/exec.h): magic "V32X" (0x58323356), version 1, header words 8, text words,
// data words, entry offset 0, origin, flags 0; then the program's words.  Written as 32-bit little-endian words on a
// host; on the console, where a char is a word, one file word per machine word, which is what v32nix's exec reads.
//
typedef struct { int found; long value; } v32x_find_t;

static void  v32x_find_data (void *ud, const char *name, const char *body)
{
    v32x_find_t *f = ud;

    if (strcmp (name, "__V32X_DATAWORDS") == 0 && body != NULL)
    {
        f -> found = 1;
        f -> value = strtol (body, NULL, 0);
    }
}

static int  put_word (FILE *fp, uint32_t w)
{
#ifdef __V32CC__
    fputc ((int) w, fp);                        // (a word of all ones is EOF's value: only ferror tells a failure)
    return (ferror (fp) ? -1 : 0);
#else
    unsigned char  b[4];

    b[0] = (unsigned char) (w & 0xFF);          b[1] = (unsigned char) ((w >> 8) & 0xFF);
    b[2] = (unsigned char) ((w >> 16) & 0xFF);  b[3] = (unsigned char) ((w >> 24) & 0xFF);
    return (fwrite (b, 1, 4, fp) == 4 ? 0 : -1);
#endif
}

static int  write_v32x (asm_t *a, FILE *fp, uint32_t origin, long data)
{
    uint32_t  hdr[8] = { 0x58323356u, 1, 8, 0, 0, 0, 0, 0 };
    size_t    i;

    hdr[3] = (uint32_t) a -> nwords;
    hdr[4] = (uint32_t) data;
    hdr[6] = origin;
    for (i = 0; i < 8; i++)
    {
        if (put_word (fp, hdr[i]) != 0)
        {
            return (-1);
        }
    }
    for (i = 0; i < a -> nwords; i++)
    {
        if (put_word (fp, a -> words[i]) != 0)
        {
            return (-1);
        }
    }
    return (0);
}

////////////////////////////////////////////////////////////////////////////////// the last path separator ('/', and '\\' too on Windows), or NULL
static const char  *last_sep (const char *path)
{
    const char  *slash = strrchr (path, '/');
#ifdef _WIN32
    const char  *bslash = strrchr (path, '\\');

    if (bslash != NULL && (slash == NULL || bslash > slash))  { slash = bslash; }
#endif
    return (slash);
}

////////
//
// FILE.ext -> FILE.vbin, as the official assembler names its output
//
static char  *vbin_name (const char *input, const char *ext)
{
    const char  *slash = last_sep (input);
    const char  *base  = slash ? slash + 1 : input;
    const char  *dot   = strrchr (base, '.');
    size_t       stem  = (dot != NULL && dot != base) ? (size_t) (dot - input) : strlen (input);
    char        *name  = malloc (stem + strlen (ext) + 1);

    if (name != NULL)
    {
        memcpy (name, input, stem);
        strcpy (name + stem, ext);
    }

    return (name);
}

// the same existing file (st_ino is 0 on Windows: no answer there)
static int  same_file (const char *a, const char *b)
{
    struct stat  x, y;

    return (stat (a, &x) == 0 && stat (b, &y) == 0 && x.st_ino != 0 && x.st_ino == y.st_ino && x.st_dev == y.st_dev);
}

// remove a half-written output, but never a device such as /dev/null or a pipe
static void  discard_output (const char *path)
{
    struct stat  st;

    if (stat (path, &st) == 0 && S_ISREG (st.st_mode))
    {
        remove (path);
    }
}

// fopen succeeds on a directory on POSIX systems and the failure only comes later, as a bogus size
static int  is_directory (FILE *fp)
{
    struct stat  st;

    return (fstat (fileno (fp), &st) == 0 && S_ISDIR (st.st_mode));
}

////////////////////////////////////////////////////////////////////////////////////////
//
// Input
//
static char  *read_stream (FILE *fp, size_t *len)
{
    size_t  cap = 1 << 16;
    size_t  n   = 0;
    char   *buf;
    long    size;

    // a file whose size is known is read into one block of that size: doubling a buffer needs the old and the new one at once,
    // which on v32nix (a character is a word, a process has at most ~300 K words) does not fit for a linked program's assembly
    if (fp != stdin && fseek (fp, 0, SEEK_END) == 0 && (size = ftell (fp)) >= 0 && fseek (fp, 0, SEEK_SET) == 0)
    {
        cap = (size_t) size + 1;
    }
    buf = malloc (cap);

    if (buf == NULL)
    {
        return (NULL);
    }

    for (;;)
    {
        size_t  got;

        if (n == cap)
        {
            char  *bigger = realloc (buf, cap * 2);

            if (bigger == NULL)
            {
                free (buf);
                return (NULL);
            }

            buf  = bigger;
            cap *= 2;
        }

        got = fread (buf + n, 1, cap - n, fp);

        if (got == 0)
        {
            break;
        }

        n += got;
    }

    if (ferror (fp))
    {
        free (buf);
        return (NULL);
    }

    *len = n;
    return (buf);
}

////////////////////////////////////////////////////////////////////////////////////////
//
// Interactive mode: assemble each line as it is typed
//
static char  *read_line (const char *prompt)
{
#ifdef HAVE_READLINE
    return (readline (prompt));
#else
    char    *line = NULL;
    size_t   n = 0, cap = 0;
    int      ch;

    fputs  (prompt, stdout);
    fflush (stdout);

    // (getline is not in MinGW's libc)
    while ((ch = fgetc (stdin)) != EOF && ch != '\n')
    {
        if (n + 2 > cap)
        {
            char  *bigger = realloc (line, cap = cap ? cap * 2 : 256);

            if (bigger == NULL)  { free (line);  return (NULL); }
            line = bigger;
        }

        line[n++] = (char) ch;
    }

    if (ch == EOF && n == 0)
    {
        free (line);
        return (NULL);
    }

    if (line == NULL && (line = malloc (1)) == NULL)  { return (NULL); }

    if (n > 0 && line[n - 1] == '\r')  { n--; }
    line[n] = 0;

    return (line);
#endif
}

static void  repl_help (void)
{
    puts ("Type any instruction or data directive to assemble it. Labels (_name:) work\n"
          "too; references to labels defined later stay symbolic in the listing.\n"
          "\n"
          "  .help      show this text\n"
          "  .labels    list the labels defined so far\n"
          "  .dump      show every word assembled so far\n"
          "  .reset     forget everything assembled so far\n"
          "  .quit      leave (so does Ctrl-D)");
}

static void  repl_dump (const asm_t *a)
{
    size_t  i;

    for (i = 0; i < a -> nwords; i++)
    {
        printf ("0x%08X  0x%08X\n", a -> base + (uint32_t) i, a -> words[i]);
    }
}

// returns 0 to leave the interactive mode
static int  repl_command (asm_t *a, const char *cmd)
{
    if (strcmp (cmd, ".help") == 0)
    {
        repl_help ();
    }
    else if (strcmp (cmd, ".labels") == 0)
    {
        asm_print_labels (a, stdout);
    }
    else if (strcmp (cmd, ".dump") == 0)
    {
        repl_dump (a);
    }
    else if (strcmp (cmd, ".reset") == 0)
    {
        asm_reset (a);
        puts ("(cleared)");
    }
    else if (strcmp (cmd, ".quit") == 0 || strcmp (cmd, ".exit") == 0)
    {
        return (0);
    }
    else
    {
        fprintf (stderr, "unknown command '%s' (try .help)\n", cmd);
    }

    return (1);
}

static int  repl (asm_t *a, pp_t *pp)
{
    int  lineno = 0;

    a -> interactive = 1;
    a -> step        = 0;

    printf ("v32as %s interactive mode: .help for commands, Ctrl-D to quit\n", VERSION);

    pp_stream_begin (pp, "<stdin>");

    for (;;)
    {
        char   prompt[32];
        char  *line;
        char  *p;
        char  *end;

        if (pp_pending (pp))
        {
            snprintf (prompt, sizeof (prompt), "   ...> ");
        }
        else if (a -> has_base)
        {
            snprintf (prompt, sizeof (prompt), "[0x%08X] > ", a -> base + (uint32_t) a -> nwords);
        }
        else
        {
            snprintf (prompt, sizeof (prompt), "v32as> ");
        }

        line = read_line (prompt);

        if (line == NULL)
        {
            putchar ('\n');
            break;
        }

        p = line;

        while (isspace ((unsigned char) *p))
        {
            p++;
        }

        end = p + strlen (p);

        while (end > p && isspace ((unsigned char) end[-1]))
        {
            *--end = 0;
        }

        if (*p == 0)
        {
            free (line);
            continue;
        }

#ifdef HAVE_READLINE
        add_history (p);
#endif

        if (*p == '.')
        {
            int  keep = repl_command (a, p);

            free (line);

            if (!keep)
            {
                break;
            }

            continue;
        }

        lineno++;

        if (pp_stream_line (pp, p, strlen (p), lineno) == 0)
        {
            size_t           len;
            size_t           nmap;
            const char      *text = pp_output (pp, &len);
            const srcloc_t  *map  = pp_linemap (pp, &nmap);

            if (len > 0)
            {
                asm_parse_map (a, "<stdin>", text, len, map, nmap);
            }
        }

        pp_output_clear (pp);
        free (line);
    }

    if (a -> nfix > 0)
    {
        fprintf (stderr, "note: %zu label reference(s) were never resolved\n", a -> nfix);
    }

    return (0);
}

////////////////////////////////////////////////////////////////////////////////////////
//
// --stats: this program's own heap use (inc/heapstat.h).  A word is 4 bytes here; on v32nix a character and a pointer
// are one word each, so the host's figure is a guide to the console's, not the console's
//
#if V32AS_HEAPWORDS
heapwords_t  heapwords;

static void  report_stats (void)
{
    int  start, end, used, fre, largest;

    v32_heap_info (&start, &end, &used, &fre, &largest);
    heapstat_sample ();

    if (used > heapwords.peak_used)
    {
        heapwords.peak_used = used;
    }

    // all in words.  "peak break": the highest size the heap (holes and 3-word headers included) was seen to have, sampled after
    // each of v32as's allocations: a lower bound, and the number to hold against the slot's heap.  "used", "free", "largest":
    // the allocator's own count of the words in live blocks, in holes, and in the biggest hole.  "peak used" is the larger of
    // the two used figures taken (after preprocessing and now), not a high-water mark.
    fprintf (stderr, "v32as: heap (words): peak break %d (heap start %d, break now %d); "
                     "after preprocessing: used %d, free %d, largest hole %d, break %d; "
                     "now: used %d, free %d, largest hole %d; peak used (of the two) %d\n",
             heapwords.peak_break, start, end + 1 - start,
             heapwords.mark_used, heapwords.mark_free, heapwords.mark_largest, heapwords.mark_break,
             used, fre, largest, heapwords.peak_used);
}
#else
static void  report_stats (void)
{
    heapstat_t  h = heapstat_get ();

    if (!h.available)
    {
        fprintf (stderr, "v32as: --stats: heap figures are not available in this build\n");
        return;
    }

    fprintf (stderr, "v32as: heap: peak %lu bytes (%lu words), alive now %lu bytes (%lu words); "
                     "after preprocessing: alive %lu bytes (%lu words), peak so far %lu bytes (%lu words); "
                     "%lu allocations, %lu frees\n",
             h.peak, (h.peak + 3) / 4, h.live, (h.live + 3) / 4, h.mark_live, (h.mark_live + 3) / 4,
             h.mark_peak, (h.mark_peak + 3) / 4, h.allocs, h.frees);
}
#endif

////////////////////////////////////////////////////////////////////////////////////////
//
// Streaming: the assembler takes each line as the preprocessor emits it, so neither the preprocessed text nor its line map is
// ever kept (VA-9).  Used for binary output of the last (usually only) input file, without -v or -s; otherwise the text is
// preprocessed first and assembled after (a listing is printed as it goes and a file written as it goes, and an earlier file whose
// preprocessing fails must leave the assembler as it was for the files after it).
//
typedef struct
{
    asm_t     *a;
    pp_t      *pp;
    unsigned   base;            // the preprocessor's errors before this text
}
stream_t;

// after the first error of the preprocessor nothing of this text is assembled (it was never, when the text was kept)
static void  stream_sink (void *ud, const char *text, size_t len, const srcloc_t *where)
{
    stream_t  *s = ud;

    if (pp_errors (s -> pp) == s -> base)
    {
        asm_stream_line (s -> a, text, len, where);
    }
}

static void  stream_begin (stream_t *s, asm_t *a, pp_t *pp, const char *name, size_t input_chars)
{
    s -> a    = a;
    s -> pp   = pp;
    s -> base = pp_errors (pp);

    // the preprocessed text is about a quarter longer than v32cc's assembly (the %defines and the .local renaming)
    asm_stream_begin (a, name, input_chars + input_chars / 4);
    pp_set_sink (pp, stream_sink, s);
}

static void  stream_end (stream_t *s, int failed)
{
    pp_set_sink (s -> pp, NULL, NULL);
    heapstat_mark ();
    asm_stream_end (s -> a, !failed);
}

////////////////////////////////////////////////////////////////////////////////////////
//
// Run one source text through the preprocessor and then (unless -E) the assembler.
// Returns 0, or 1 if the preprocessor found errors (nothing is assembled then).
//
// takes text: it is freed as soon as the preprocessor is done with it, and the preprocessor's output is assembled in place, so at
// most one copy of the program's text is alive at a time (v32nix: a linked hello world is 75 K characters, a character a word)
static int  process_source (asm_t *a, pp_t *pp, const options_t *opt, FILE *out,
                            const char *name, char *text, size_t len, int streaming)
{
    size_t           olen;
    size_t           nmap;
    const srcloc_t  *map;
    int              failed;

    if (streaming)
    {
        stream_t  st;

        stream_begin (&st, a, pp, name, len);
        failed = (pp_process (pp, name, text, len) != 0);
        free (text);
        stream_end (&st, failed);

        return (failed);
    }

    pp_reserve_output (pp, len + len / 2);
    {
        size_t  k, lines = 1;

        for (k = 0; k < len; k++)
        {
            lines += (text[k] == '\n');
        }
        pp_reserve_lines (pp, lines + lines / 8);       // macros add some lines; the map is cut to size below
    }
    failed = (pp_process (pp, name, text, len) != 0);

    free (text);
    pp_trim_linemap (pp);
    heapstat_mark ();
    if (!failed)
    {
        map   = pp_linemap (pp, &nmap);

        if (opt -> preprocess)
        {
            pp_write_expanded (pp, out, !opt -> no_markers);
        }
        else
        {
            char  *otext = pp_output_take (pp, &olen);

            asm_parse_map_owned (a, name, otext, olen, map, nmap);
        }
    }

    pp_output_release (pp);

    return (failed);
}

// a file, read by the preprocessor a line at a time; otherwise as process_source
static int  process_file (asm_t *a, pp_t *pp, const options_t *opt, FILE *out, const char *name, FILE *fp, int streaming)
{
    size_t           olen;
    size_t           nmap;
    const srcloc_t  *map;
    int              failed;
    long             size;

    if (streaming)
    {
        stream_t  st;

        // a file of known size gives the estimate of the output's size
        if (fp == stdin || fseek (fp, 0, SEEK_END) != 0 || (size = ftell (fp)) < 0 || fseek (fp, 0, SEEK_SET) != 0)
        {
            size = 0;
        }

        stream_begin (&st, a, pp, name, (size_t) size);
        failed = (pp_process_file (pp, name, fp) != 0) || ferror (fp);
        stream_end (&st, failed);

        return (failed);
    }

    // a file of known size: the output buffer is allocated once at about its final size, not doubled (v32nix: a character is a word)
    if (fp != stdin && fseek (fp, 0, SEEK_END) == 0 && (size = ftell (fp)) > 0 && fseek (fp, 0, SEEK_SET) == 0)
    {
        pp_reserve_output (pp, (size_t) size + (size_t) size / 2);
        pp_reserve_lines  (pp, (size_t) size / 12 + 16);        // ~17 characters a line in v32cc's assembly; cut to size below
    }

    failed = (pp_process_file (pp, name, fp) != 0) || ferror (fp);
    pp_trim_linemap (pp);
    heapstat_mark ();

    if (!failed)
    {
        map = pp_linemap (pp, &nmap);

        if (opt -> preprocess)
        {
            pp_write_expanded (pp, out, !opt -> no_markers);
        }
        else
        {
            char  *otext = pp_output_take (pp, &olen);

            asm_parse_map_owned (a, name, otext, olen, map, nmap);
        }
    }

    pp_output_release (pp);

    return (failed);
}

////////////////////////////////////////////////////////////////////////////////////////
//
// --symbols: the compiler's variables (%define global_NAME number) and local labels
//
typedef struct
{
    symline_t  *v;
    size_t      n;
    size_t      cap;
}
symbols_t;

static void  collect_variable (void *ud, const char *name, const char *body)
{
    symbols_t      *x = ud;
    char           *end;
    unsigned long   v;

    if (strncmp (name, "global_", 7) != 0)
    {
        return;
    }

    while (isspace ((unsigned char) *body))  { body++; }

    if (*body == 0)
    {
        return;
    }

    v = strtoul (body, &end, 0);

    while (isspace ((unsigned char) *end))  { end++; }

    if (end == body || *end != 0 || v > 0xFFFFFFFFul)
    {
        return;
    }

    if (x -> n == x -> cap)
    {
        x -> cap = x -> cap ? x -> cap * 2 : 64;
        x -> v   = realloc (x -> v, x -> cap * sizeof (symline_t));
    }

    x -> v[x -> n].name = name;
    x -> v[x -> n].addr = (uint32_t) v;
    x -> v[x -> n].kind = 'V';
    x -> n++;
}

// FILE.vbin.sym: global_NAME (v32cc, size unknown) and var_NAME (v32lua, one word, kind '1') with the prefix removed
static void  collect_vsym_variable (void *ud, const char *name, const char *body)
{
    symbols_t      *x = ud;
    char           *end;
    unsigned long   v;
    char            kind = 'V';

    if (strncmp (name, "global_", 7) == 0)
    {
        name += 7;
    }
    else if (strncmp (name, "var_", 4) == 0)
    {
        name += 4;
        kind  = '1';
    }
    else
    {
        return;
    }

    while (isspace ((unsigned char) *body))  { body++; }

    if (*body == 0 || *name == 0)
    {
        return;
    }

    v = strtoul (body, &end, 0);

    while (isspace ((unsigned char) *end))  { end++; }

    if (end == body || *end != 0 || v > 0xFFFFFFFFul)
    {
        return;
    }

    if (x -> n == x -> cap)
    {
        x -> cap = x -> cap ? x -> cap * 2 : 64;
        x -> v   = realloc (x -> v, x -> cap * sizeof (symline_t));
    }

    x -> v[x -> n].name = name;
    x -> v[x -> n].addr = (uint32_t) v;
    x -> v[x -> n].kind = kind;
    x -> n++;
}

static const char  *define_text (void *ud, const char *name)
{
    return (pp_define_text ((const pp_t *) ud, name));
}

static const char  *local_name (void *ud, const char *name)
{
    return (pp_local_name ((pp_t *) ud, name));
}

// for the writers that only ask whether a label is a file-local one (no spelling is made)
static const char  *local_is (void *ud, const char *name)
{
    return (pp_is_local ((pp_t *) ud, name));
}

////////////////////////////////////////////////////////////////////////////////////////
//
// -MD / -MF / -MT / -MP: the files read, as a Makefile rule
//
static void  dep_word (FILE *fp, const char *w)
{
    for (; *w; w++)
    {
        if (*w == ' ' || *w == '#')  { fputc ('\\', fp); }
        if (*w == '$')               { fputc ('$', fp); }
        fputc (*w, fp);
    }
}

static int  write_deps (const options_t *opt, const char **files, int nfiles, pp_t *pp, asm_t *a)
{
    const char        *target = opt -> dep_target != NULL ? opt -> dep_target : opt -> output;
    char              *derived = NULL;
    const char        *path = opt -> dep_file;
    const char *const *ppd;
    size_t             nppd, i, k, ndep = 0, cap;
    const char       **dep;
    FILE              *fp;

    if (path == NULL)
    {
        derived = vbin_name (opt -> output, ".d");
        path    = derived;
    }

    ppd = pp_deps (pp, &nppd);
    cap = (size_t) nfiles + nppd + a -> ndeps + 1;
    dep = malloc (cap * sizeof (char *));

    // the sources first, then what they pulled in; each file once
    for (i = 0; i < cap - 1; i++)
    {
        const char  *f = i < (size_t) nfiles ? files[i]
                       : (i < (size_t) nfiles + nppd ? ppd[i - (size_t) nfiles]
                                                     : a -> deps[i - (size_t) nfiles - nppd]);

        if (strcmp (f, "-") == 0)
        {
            continue;
        }

        for (k = 0; k < ndep && strcmp (dep[k], f) != 0; k++)
        {
        }

        if (k == ndep)
        {
            dep[ndep++] = f;
        }
    }

    fp = v32_fopen_out (path, "w");

    if (fp == NULL)
    {
        fprintf (stderr, "v32as: cannot write '%s': %s\n", path, strerror (errno));
        free (dep);
        free (derived);
        return (2);
    }

    dep_word (fp, target);
    fputc (':', fp);

    for (i = 0; i < ndep; i++)
    {
        fputs (" \\\n  ", fp);
        dep_word (fp, dep[i]);
    }

    fputc ('\n', fp);

    for (i = opt -> dep_phony ? (size_t) nfiles : ndep; i < ndep; i++)
    {
        fputc ('\n', fp);
        dep_word (fp, dep[i]);
        fputs (":\n", fp);
    }

    fclose (fp);
    free (dep);
    free (derived);

    return (0);
}

////////////////////////////////////////////////////////////////////////////////////////
//
// --rom-xml, --rom-xml-opt, --build-scripts: the ROM definition and the scripts that rebuild the cartridge
//
static int  rom_outputs (const options_t *opt, const char *argv0, const char **files, int nfiles,
                         const macro_opt_t *mopts, int nmopts, const char **incdirs, int nincdirs, pp_t *pp)
{
    bs_args_t    flags  = { 0 };
    bs_args_t    inputs = { 0 };
    bs_job_t     job;
    bs_names_t   nm;
    char        *tool   = strdup (argv0);
    char        *title;
    const char  *slash;
    int          scripts = (opt -> build_scripts > 0);
    int          rc = 0;
    int          i;

    // the options the scripts give the assembler again (the output, the definition and the sources are theirs)
    if (opt -> no_warn)       { bs_args_add (&flags, "-w", 0); }
    if (opt -> no_redefine)   { bs_args_add (&flags, "-Wno-redefine", 0); }
    if (opt -> warn_markers)  { bs_args_add (&flags, "-Wmarkers", 0); }

    for (i = 0; i < nmopts; i++)
    {
        bs_args_add (&flags, mopts[i].undef ? "-U" : "-D", 0);
        bs_args_add (&flags, mopts[i].arg, 0);
    }

    for (i = 0; i < nincdirs; i++)
    {
        bs_args_add (&flags, "-I", 0);
        bs_args_add (&flags, incdirs[i], 1);
    }

    if (opt -> debug)
    {
        bs_args_add (&flags, opt -> debug_mode == DBG_VBIN ? "--debug=vbin"
                           : (opt -> debug_mode == DBG_V32 ? "--debug=v32" : "--debug=program"), 0);
    }

    if (opt -> map)
    {
        bs_args_add (&flags, "--map", 0);
        bs_args_add (&flags, opt -> map, 1);
    }

    if (opt -> title_opt)
    {
        char  *t = malloc (strlen (opt -> title_opt) + 16);

        sprintf (t, "--title-opt=%s", opt -> title_opt);
        bs_args_add (&flags, t, 0);
        free (t);
    }

    if (opt -> same_opt_title)
    {
        bs_args_add (&flags, "--no-diff-opt-title", 0);
    }

    bs_set_opt_title (opt -> title_opt, opt -> same_opt_title);

    for (i = 0; i < nfiles; i++)
    {
        bs_args_add (&inputs, files[i], 1);
    }

    // the tool as it was called, without its directory: the scripts find it through the PATH (or V32AS)
    slash = last_sep (tool);

    if (slash != NULL)
    {
        memmove (tool, slash + 1, strlen (slash));
    }

    if (strlen (tool) > 4 && strcmp (tool + strlen (tool) - 4, ".exe") == 0)
    {
        tool[strlen (tool) - 4] = 0;
    }

    // the title when the source has no %title: the program's name
    slash = last_sep (opt -> output);
    title = strdup (slash ? slash + 1 : opt -> output);

    if (strrchr (title, '.') > title)
    {
        *strrchr (title, '.') = 0;
    }

    memset (&job, 0, sizeof (job));
    job.tool    = tool;
    job.bios    = opt -> bios;
    job.output  = opt -> output;
    job.xml     = opt -> rom_xml;
    job.xml_opt = opt -> rom_xml_opt;
    job.dir     = opt -> script_dir;
    job.formats = opt -> script_formats ? opt -> script_formats : "sh,bat";
    job.flags   = &flags;
    job.inputs  = &inputs;
    job.pp      = pp;
    bs_names (&job, &nm);

    if ((opt -> rom_xml || scripts || opt -> pack) && bs_write_xml (pp, nm.xml, opt -> output, opt -> bios, 0, title) != 0)
    {
        rc = 2;
    }

    if (rc == 0 && (opt -> rom_xml_opt || (scripts && nm.has_opt))
        && bs_write_xml (pp, nm.xml_opt, nm.vbin_opt, opt -> bios, 1, title) != 0)
    {
        rc = 2;
    }

    if (rc == 0 && scripts)
    {
        bs_emit_scripts (&job);                  // (a script that cannot be written is a warning: the program is built)
    }

    if (rc == 0 && opt -> pack && bs_pack (&job, opt -> pack_rom) != 0)
    {
        rc = 2;                                  // (the VBIN and the definition stay: the message says what stopped the cartridge)
    }

    bs_names_free (&nm);
    bs_args_free (&flags);
    bs_args_free (&inputs);
    free (tool);
    free (title);

    return (rc);
}

////////////////////////////////////////////////////////////////////////////////////////
//
// Command line
//
static int  legacy_word (const char *arg, options_t *opt)
{
    // the bash version took bare words; honor them unless a file has that name
    if (access (arg, F_OK) == 0)
    {
        return (0);
    }

    if (strcasecmp (arg, "bios")    == 0)  { opt -> bios    = 1;  return (1); }
    if (strcasecmp (arg, "cart")    == 0)  { opt -> cart    = 1;  return (1); }
    if (strcasecmp (arg, "none")    == 0)  { opt -> none    = 1;  return (1); }
    if (strcasecmp (arg, "binary")  == 0)  { opt -> binary_explicit = 1;  return (1); }
    if (strcasecmp (arg, "step")    == 0)  { opt -> step    = 1;  return (1); }
    if (strcasecmp (arg, "verbose") == 0)  { opt -> verbose = 1;  return (1); }
    if (strcasecmp (arg, "help")    == 0)  { opt -> help    = 1;  return (1); }

    return (0);
}

////////////////////////////////////////////////////////////////////////////////////////
//
// The directories searched for %include after every -I: where the macro libraries
// (lib/*.inc) were installed (V32AS_LIBDIR, compiled in from the Makefile's LIBDIR), and the
// places next to the program, so an install under any prefix or an unpacked release finds
// its own libraries: <exe>/lib, <exe>/../lib, <exe>/../share/v32as/lib,
// <exe>/../Vircon32/v32tools/include/v32as. Only those that exist are added.
//
static char  *exe_directory (const char *argv0)
{
    char   buf[4096];
    char   real[4096];
    char  *slash  = NULL;

#if defined(__linux__)
    ssize_t  n  = readlink ("/proc/self/exe", buf, sizeof (buf) - 1);

    if (n > 0)  { buf[n] = '\0';  goto have; }
#endif
#if defined(_WIN32)
    if (GetModuleFileNameA (NULL, buf, (DWORD) sizeof (buf)) > 0)  goto have;
#endif
#if defined(__APPLE__)
    {
        uint32_t  size  = sizeof (buf);

        if ((_NSGetExecutablePath (buf, &size) == 0) && (v32_realpath (buf, real) != NULL))
        {
            snprintf (buf, sizeof (buf), "%s", real);
            goto have;
        }
    }
#endif
    if ((argv0 != NULL) && (strchr (argv0, '/') != NULL) && (v32_realpath (argv0, real) != NULL))
    {
        snprintf (buf, sizeof (buf), "%s", real);
        goto have;
    }
    if ((argv0 != NULL) && (strchr (argv0, '/') == NULL) && (getenv ("PATH") != NULL))
    {
        char  *path  = strdup (getenv ("PATH"));
        char  *save  = NULL;
        char  *entry = NULL;

        for (entry = strtok_r (path, ":", &save); entry != NULL; entry = strtok_r (NULL, ":", &save))
        {
            snprintf (buf, sizeof (buf), "%s/%s", entry, argv0);
            if ((access (buf, X_OK) == 0) && (v32_realpath (buf, real) != NULL))
            {
                free (path);
                snprintf (buf, sizeof (buf), "%s", real);
                goto have;
            }
        }
        free (path);
    }
    return (NULL);
have:
    slash = strrchr (buf, '/');
#if defined(_WIN32)
    if ((strrchr (buf, '\\') != NULL) && ((slash == NULL) || (strrchr (buf, '\\') > slash)))  slash = strrchr (buf, '\\');
#endif
    if (slash == NULL)  return (NULL);
    *slash = '\0';
    return (strdup (buf));
}

static void  add_default_include_dirs (pp_t *pp, const char *argv0)
{
    static const char *const rel[] = { "lib", "../lib", "../share/v32as/lib", "../Vircon32/v32tools/include/v32as", "include/v32as" };
    char  *dir  = exe_directory (argv0);
    char   cand[4400];
    size_t k    = 0;

#ifdef V32AS_LIBDIR
    if (V32AS_LIBDIR[0] != 0 && access (V32AS_LIBDIR, R_OK) == 0)  pp_add_include_dir (pp, V32AS_LIBDIR);   // (empty: a relocatable build, e.g. a release zip)
#endif
    if (dir == NULL)  return;
    for (k = 0; k < sizeof (rel) / sizeof (rel[0]); k++)
    {
        snprintf (cand, sizeof (cand), "%s/%s", dir, rel[k]);
        if (access (cand, R_OK) == 0)  pp_add_include_dir (pp, cand);
    }
    free (dir);
}


////////////////////////////////////////////////////////////////////////////////////////
//
// --hex: machine code written as hexadecimal words (hexin.c): checked, then written as a VBIN or listed (-T)
//
static int  has_hex_extension (const char *path)
{
    size_t  n = strlen (path);

    return (n > 4 && strcasecmp (path + n - 4, ".hex") == 0);
}

static int  hex_main (options_t *opt, const char **files, int nfiles, int nmopts, int nincdirs)
{
    const char  *bad = NULL;
    const char  *in_name = (nfiles == 1 && strcmp (files[0], "-") != 0) ? files[0] : NULL;
    int          listing = (opt -> text || opt -> none);
    char        *derived = NULL;
    FILE        *in = stdin, *out = stdout;
    hex_t        h;
    unsigned     errors;
    int          rc = 0;

    if (opt -> standard)                    bad = "--standard (it is not part of the official assembler)";
    else if (nfiles > 1)                    bad = "more than one input file (it reads one)";
    else if (opt -> object)                 bad = "-C";
    else if (opt -> preprocess)             bad = "-E";
    else if (opt -> debug)                  bad = "-g";
    else if (opt -> relocs)                 bad = "-r";
    else if (opt -> symbols)                bad = "--symbols";
    else if (opt -> map)                    bad = "--map";
    else if (opt -> v32x)                   bad = "--v32x";
    else if (opt -> dep)                    bad = "-MD";
    else if (opt -> step)                   bad = "-s";
    else if (opt -> rom_xml || opt -> rom_xml_opt)  bad = "--rom-xml";
    else if (opt -> build_scripts > 0)      bad = "--build-scripts";
    else if (opt -> pack)                   bad = "--pack";
    else if (nmopts > 0)                    bad = "-D or -U";
    else if (nincdirs > 0)                  bad = "-I";

    if (bad != NULL)
    {
        fprintf (stderr, "v32as: --hex (machine code, no source to preprocess) cannot be combined with %s\n", bad);
        return (2);
    }

    // where the words are, for the listing and for the OFFSET: lines
    hex_init (&h);

    if (opt -> bios || opt -> cart || opt -> origin_set)
    {
        h.has_base = 1;
        h.base     = opt -> origin_set ? opt -> origin : (opt -> bios ? BIOS_BASE : CART_BASE);
    }

    if (in_name != NULL)
    {
        in = fopen (in_name, "rb");

        if (in == NULL)
        {
            fprintf (stderr, "v32as: cannot read '%s': %s\n", in_name, strerror (errno));
            return (2);
        }
    }

    errors = hex_read (&h, in, in_name != NULL ? in_name : "<stdin>", !opt -> no_warn);

    if (in != stdin)
    {
        fclose (in);
    }

    if (errors > 0)
    {
        fprintf (stderr, "v32as: %u error%s: nothing written\n", errors, errors == 1 ? "" : "s");
        hex_free (&h);
        return (1);
    }

    if (opt -> output == NULL && !listing && in_name != NULL)
    {
        derived = vbin_name (in_name, ".vbin");
        opt -> output = derived;
    }

    if (opt -> output != NULL)
    {
        if (in_name != NULL && same_file (in_name, opt -> output))
        {
            fprintf (stderr, "v32as: the output file '%s' is also an input file\n", opt -> output);
            rc = 2;
        }
        else
        {
            out = v32_fopen_out (opt -> output, listing ? "w" : "wb");

            if (out == NULL)
            {
                fprintf (stderr, "v32as: cannot write '%s': %s\n", opt -> output, strerror (errno));
                rc = 2;
            }
        }
    }
    else if (!listing && isatty (STDOUT_FILENO))
    {
        fprintf (stderr, "v32as: refusing to write binary data to a terminal (use -o FILE or redirect STDOUT)\n");
        rc = 2;
    }

    if (rc == 0 && (listing ? hex_listing (&h, out) : hex_write_vbin (&h, out)) != 0)
    {
        fprintf (stderr, "v32as: error writing the output\n");
        rc = 2;
    }

    if (out != NULL && out != stdout)
    {
        fclose (out);

        if (rc != 0 && opt -> output != NULL)
        {
            discard_output (opt -> output);
        }
    }
    else
    {
        fflush (stdout);
    }

    hex_free (&h);
    free (derived);

    return (rc);
}

int  main (int  argc, char **argv)
{
    static const struct option  long_options[] =
    {
        { "bios",     no_argument,       0, 'b' },
        { "cart",     no_argument,       0, 'c' },
        { "none",     no_argument,       0, 'n' },
        { "text",     no_argument,       0, 'T' },
        { "no-warnings", no_argument,    0, 'w' },
        { "include",  required_argument, 0, 'I' },
        { "standard", no_argument,       0, 1001 },
        { "relocs",   required_argument, 0, 'r' },
        { "object",   no_argument,       0, 'C' },
        { "map",      required_argument, 0, 1002 },
        { "symbols",  required_argument, 0, 1003 },
        { "symbols-all", no_argument,    0, 1004 },
        { "stats",    no_argument,       0, 1008 },
        { "force-define", required_argument, 0, 1005 },
        { "v32x",     no_argument,       0, 1006 },
        { "v32x-data", required_argument, 0, 1007 },
        { "rom-xml",  required_argument, 0, 1010 },
        { "rom-xml-opt", required_argument, 0, 1011 },
        { "build-scripts", optional_argument, 0, 1012 },
        { "no-build-scripts", no_argument, 0, 1013 },
        { "keep-locals", no_argument,    0, 1015 },
        { "build-script-dir", required_argument, 0, 1014 },
        { "title-opt", required_argument, 0, 1020 },
        { "no-diff-opt-title", no_argument, 0, 1021 },
        { "hex",      no_argument,       0, 1030 },
        { "pack",     optional_argument, 0, 1031 },
        { "binary",   no_argument,       0, 'B' },
        { "debug",    optional_argument, 0, 'g' },
        { "origin",   required_argument, 0, 'O' },
        { "output",   required_argument, 0, 'o' },
        { "define",   required_argument, 0, 'D' },
        { "undef",    required_argument, 0, 'U' },
        { "preprocess", no_argument,     0, 'E' },
        { "step",     no_argument,       0, 's' },
        { "verbose",  no_argument,       0, 'v' },
        { "interactive", no_argument,    0, 'i' },
        { "help",     no_argument,       0, 'h' },
        { "version",  no_argument,       0, 'V' },
        { 0,          0,                 0,  0  }
    };

    options_t    opt   = { 0 };
    const char **files = calloc ((size_t) argc + 1, sizeof (char *));
    int          nfiles = 0;
    int          c;
    int          i;
    asm_t        a;
    pp_t        *pp;
    macro_opt_t *mopts  = calloc ((size_t) argc + 1, sizeof (macro_opt_t));
    const char **incdirs = calloc ((size_t) argc + 1, sizeof (char *));
    int          nincdirs = 0;
    int          will_repl;
    char        *derived = NULL;
    int          nmopts = 0;
    int          pp_failed = 0;
    int          can_stream;
    FILE        *out   = stdout;
    int          out_opened_here = 0;       // a text output file (-E, -T, -n) that this run created
    int          rc    = 0;

    v32_binary_mode ();

    if (files == NULL || mopts == NULL || incdirs == NULL)
    {
        return (2);
    }

    // gcc-style dependency options (-MD -MMD -MP -MF file -MT target) are taken out first:
    // getopt would read them as the option -M
    {
        int  w = 1;

        for (i = 1; i < argc; i++)
        {
            const char  *x = argv[i];

            if (strcmp (x, "--") == 0)
            {
                while (i < argc)  { argv[w++] = argv[i++]; }
                break;
            }
            else if (strcmp (x, "-MD") == 0 || strcmp (x, "-MMD") == 0)  { opt.dep = 1; }
            else if (strcmp (x, "-MP") == 0)                              { opt.dep_phony = 1; }
            else if ((strncmp (x, "-MF", 3) == 0 || strncmp (x, "-MT", 3) == 0) && (x[3] || i + 1 < argc))
            {
                const char  *val = x[3] ? x + 3 : argv[++i];

                if (x[2] == 'F')  { opt.dep_file = val;  opt.dep = 1; }
                else              { opt.dep_target = val;  opt.dep = 1; }
            }
            else
            {
                argv[w++] = argv[i];
            }
        }

        argc = w;
        argv[argc] = NULL;
    }

    while ((c = getopt_long (argc, argv, "bcnCTBgwO:o:r:D:U:I:W:EPsvihV", long_options, NULL)) != -1)
    {
        switch (c)
        {
            case 'b':  opt.bios    = 1;       break;
            case 'c':  opt.cart    = 1;       break;
            case 'n':  opt.none    = 1;       break;
            case 'T':  opt.text    = 1;       break;
            case 'B':  opt.binary_explicit = 1;  break;
            case 'w':  opt.no_warn = 1;       break;
            case 'I':  incdirs[nincdirs++] = optarg;  break;
            case 1001: opt.standard = 1;      break;
            case 1002: opt.map     = optarg;  break;
            case 1003: opt.symbols = optarg;  break;
            case 1004: opt.symbols_all = 1;   break;
            case 1006: opt.v32x = 1;          break;
            case 1008: opt.stats = 1; heapstat_begin ();   break;
            case 1007:
            {
                char           *end;
                unsigned long   v = strtoul (optarg, &end, 0);

                if (*optarg == '\0' || *optarg == '-' || *end != '\0' || v > 0x7FFFFFFFul)
                {
                    fprintf (stderr, "v32as: invalid --v32x-data '%s' (a number of words)\n", optarg);
                    return (2);
                }

                opt.v32x_data = (long) v;
                opt.v32x_data_set = 1;
                break;
            }
            case 1010: opt.rom_xml = optarg;      break;
            case 1011: opt.rom_xml_opt = optarg;  break;
            case 1012: opt.build_scripts = 1;  opt.script_formats = optarg;  break;
            case 1013: opt.build_scripts = -1;    break;
            case 1014: opt.script_dir = optarg;   break;
            case 1020: opt.title_opt = optarg;    break;
            case 1021: opt.same_opt_title = 1;    break;
            case 1015: opt.keep_local_names = 1;  break;
            case 1030: opt.hex = 1;               break;
            case 1031: opt.pack = 1;  opt.pack_rom = optarg;  break;
            case 1005:
            {
                char  *spec = malloc (strlen (optarg) + 2);

                sprintf (spec, "!%s", optarg);
                mopts[nmopts].arg = spec;  mopts[nmopts++].undef = 0;
                break;
            }
            case 'W':
                if (strcmp (optarg, "no-redefine") == 0)       { opt.no_redefine = 1; }
                else if (strcmp (optarg, "redefine") == 0)     { opt.no_redefine = 0; }
                else if (strcmp (optarg, "markers") == 0)      { opt.warn_markers = 1; }
                else if (strcmp (optarg, "no-markers") == 0)   { opt.warn_markers = 0; }
                else
                {
                    fprintf (stderr, "v32as: unknown warning option -W%s (use -Wredefine, -Wno-redefine, -Wmarkers or -Wno-markers)\n", optarg);
                    return (2);
                }
                break;
            case 'r':  opt.relocs  = optarg;  break;
            case 'C':  opt.object  = 1;       break;
            case 'g':
            {
                const char  *m = optarg;

                // "-g" takes its mode as the next word, like the official assembler's
                // "-g program"; the mode is optional here and defaults to "program"
                if (m == NULL && optind < argc
                    && (strcmp (argv[optind], "program") == 0 || strcmp (argv[optind], "vbin") == 0
                        || strcmp (argv[optind], "v32") == 0))
                {
                    m = argv[optind++];
                }

                opt.debug      = 1;
                opt.debug_mode = DBG_PROGRAM;

                if (m != NULL && strcmp (m, "vbin") == 0)         { opt.debug_mode = DBG_VBIN; }
                else if (m != NULL && strcmp (m, "v32") == 0)     { opt.debug_mode = DBG_V32; }
                else if (m != NULL && strcmp (m, "program") != 0)
                {
                    fprintf (stderr, "v32as: unrecognized reference mode '%s' for -g "
                                     "(use program, vbin or v32)\n", m);
                    return (2);
                }
                break;
            }
            case 'O':
            {
                char  *end;
                unsigned long  v = strtoul (optarg, &end, 0);
                if (*optarg == '\0' || *end != '\0' || v > 0xFFFFFFFFul)
                {
                    fprintf (stderr, "v32as: invalid --origin '%s'\n", optarg);
                    return (2);
                }
                opt.origin_set = 1;
                opt.origin     = (uint32_t) v;
                break;
            }
            case 'o':  opt.output  = optarg;  break;
            case 'D':  mopts[nmopts].arg = optarg;  mopts[nmopts++].undef = 0;  break;
            case 'U':  mopts[nmopts].arg = optarg;  mopts[nmopts++].undef = 1;  break;
            case 'E':  opt.preprocess = 1;    break;
            case 'P':  opt.no_markers = 1;    break;
            case 's':  opt.step    = 1;       break;
            case 'v':  opt.verbose = 1;       break;
            case 'i':  opt.interactive = 1;   break;
            case 'h':  opt.help    = 1;       break;
            case 'V':  opt.version = 1;       break;
            default:
                usage (stderr);
                return (2);
        }
    }

    for (i = optind; i < argc; i++)
    {
        if (!legacy_word (argv[i], &opt))
        {
            files[nfiles++] = argv[i];
        }
    }

    if (opt.help)
    {
        usage (stdout);
        return (0);
    }

    if (opt.version)
    {
        printf ("v32as %s\n", VERSION);
        return (0);
    }

    // what are we producing? A VBIN unless a listing (--text/--none) or only the
    // preprocessed source (-E) was asked for. Reading a terminal means the interactive mode.
    if (opt.binary_explicit && (opt.text || opt.none))
    {
        fprintf (stderr, "v32as: --binary cannot be combined with --text or --none\n");
        return (2);
    }

    if (opt.binary_explicit && opt.preprocess)
    {
        fprintf (stderr, "v32as: --preprocess cannot be combined with --binary\n");
        return (2);
    }

    if (opt.standard && nfiles > 1)
    {
        fprintf (stderr, "v32as: error: too many input files, only 1 is supported (--standard)\n");
        return (1);
    }

    // the interactive mode is asked for (-i); without it, no input files and a terminal on STDIN
    // is not enough to go on: say how v32as is used
    will_repl  = opt.interactive;

    if (will_repl)
    {
        const char  *bad = NULL;

        if (nfiles > 0)                     bad = "input files";
        else if (opt.output)                bad = "-o";
        else if (opt.preprocess)            bad = "-E";
        else if (opt.binary_explicit)       bad = "-B";
        else if (opt.object)                bad = "-C";
        else if (opt.debug)                 bad = "-g";
        else if (opt.relocs)                bad = "-r";
        else if (opt.symbols)               bad = "--symbols";
        else if (opt.map)                   bad = "--map";
        else if (opt.dep)                   bad = "-MD";
        else if (opt.step)                  bad = "-s";
        else if (opt.v32x)                  bad = "--v32x";
        else if (opt.rom_xml || opt.rom_xml_opt)  bad = "--rom-xml";
        else if (opt.build_scripts > 0)     bad = "--build-scripts";
        else if (opt.pack)                  bad = "--pack";

        if (bad != NULL)
        {
            fprintf (stderr, "v32as: --interactive cannot be combined with %s\n", bad);
            return (2);
        }
    }
    else if (nfiles == 0 && isatty (STDIN_FILENO))
    {
        usage (stderr);
        return (2);
    }

    // a .hex file is machine code in hexadecimal: --hex
    if (!opt.hex && !opt.standard && !will_repl && nfiles == 1 && has_hex_extension (files[0]))
    {
        opt.hex = 1;
    }

    if (opt.hex)
    {
        if (will_repl)
        {
            fprintf (stderr, "v32as: --interactive cannot be combined with --hex\n");
            return (2);
        }

        return (hex_main (&opt, files, nfiles, nmopts, nincdirs));
    }

    if (opt.object)
    {
        if (opt.bios || opt.cart || opt.origin_set || opt.debug || opt.relocs
            || opt.text || opt.none || opt.preprocess || opt.binary_explicit)
        {
            fprintf (stderr, "v32as: --object cannot be combined with -b, -c, -O, -g, -r, -T, -n, -E or -B "
                             "(addresses and debug info are decided by the linker)\n");
            return (2);
        }

        if (opt.standard)
        {
            fprintf (stderr, "v32as: --object is not part of the official assembler (--standard)\n");
            return (2);
        }

        if (will_repl)
        {
            fprintf (stderr, "v32as: --object needs an input file\n");
            return (2);
        }

    }
    {
        // -E reports the symbols (__CART__ ...) of the build it stands in for
        int  makes_vbin = !(opt.text || opt.none || will_repl);

        opt.binary = makes_vbin && !opt.preprocess;
        opt.cart  |= (makes_vbin && !opt.object && !opt.bios && !opt.origin_set && !opt.cart);
    }

    if (opt.v32x && (!opt.origin_set || opt.object || !opt.binary))
    {
        fprintf (stderr, "v32as: --v32x needs --origin ADDR and binary output (not --object, --text or -E)\n");
        return (2);
    }

    if (opt.origin_set && (opt.bios || opt.cart))
    {
        fprintf (stderr, "v32as: --origin cannot be combined with --bios or --cart\n");
        return (2);
    }

    if (opt.bios && opt.cart)
    {
        fprintf (stderr, "v32as: --bios and --cart cannot be combined\n");
        return (2);
    }

    // the output file: -o, or the input file's name with a .vbin extension
    if (opt.binary && opt.output == NULL && nfiles == 1 && strcmp (files[0], "-") != 0)
    {
        derived    = vbin_name (files[0], opt.object ? ".v32ob" : ".vbin");

        opt.output = derived;

        if (opt.standard && opt.verbose && derived != NULL)
        {
            printf ("using output path: \"%s\"\n", derived);
        }
    }

    if (opt.output != NULL)
    {
        int  k;

        for (k = 0; k < nfiles; k++)
        {
            if (strcmp (files[k], "-") != 0 && same_file (files[k], opt.output))
            {
                fprintf (stderr, "v32as: the output file '%s' is also an input file\n", opt.output);
                return (2);
            }
        }
    }

    if (opt.debug && (!opt.binary || opt.output == NULL))
    {
        fprintf (stderr, "v32as: -g needs binary output to a file (give -o FILE or a single input file; "
                         "the debug info goes to FILE.debug)\n");
        return (2);
    }

    if (opt.symbols_all && !opt.symbols)
    {
        fprintf (stderr, "v32as: --symbols-all needs --symbols FILE\n");
        return (2);
    }

    if (opt.symbols && (opt.object || opt.preprocess || will_repl))
    {
        fprintf (stderr, "v32as: --symbols needs assembled input (use 'v32asld --symbols' for objects)\n");
        return (2);
    }

    if (opt.dep && opt.preprocess)
    {
        fprintf (stderr, "v32as: -MD cannot be combined with -E\n");
        return (2);
    }

    if (opt.dep && (!opt.dep_file && (!opt.binary || opt.output == NULL)))
    {
        fprintf (stderr, "v32as: -MD needs -MF FILE, or binary output to a file to name the dependency file after\n");
        return (2);
    }

    if (opt.dep && opt.dep_target == NULL && opt.output == NULL)
    {
        fprintf (stderr, "v32as: -MD needs -MT TARGET (there is no output file name to use)\n");
        return (2);
    }

    // a v32as started by a build script leaves the scripts alone (they are the file being run)
    if (opt.build_scripts > 0 && getenv (BS_ENV_GUARD) != NULL)
    {
        opt.build_scripts = -1;
    }

    if (opt.rom_xml || opt.rom_xml_opt || opt.build_scripts > 0 || opt.pack)
    {
        const char  *bad;
        int          k;

        if (opt.standard)
        {
            fprintf (stderr, "v32as: --rom-xml, --rom-xml-opt, --build-scripts and --pack are not part of the official assembler (--standard)\n");
            return (2);
        }

        if (!opt.binary || opt.output == NULL || opt.object || opt.v32x || opt.origin_set)
        {
            fprintf (stderr, "v32as: --rom-xml, --build-scripts and --pack need a BIOS or cartridge VBIN written to a file "
                             "(give -o FILE or a single input file; not with -C, -T, -n, -E, -O or --v32x)\n");
            return (2);
        }

        if (opt.build_scripts > 0 || opt.pack)
        {
            const char  *what = opt.pack ? "--pack" : "--build-scripts";

            if (nfiles == 0)
            {
                fprintf (stderr, "v32as: %s needs source files\n", what);
                return (2);
            }

            for (k = 0; k < nfiles; k++)
            {
                if (strcmp (files[k], "-") == 0)
                {
                    fprintf (stderr, "v32as: %s needs source files (not STDIN)\n", what);
                    return (2);
                }
            }

            if (opt.script_formats == NULL)
            {
                opt.script_formats = "sh,bat";
            }

            bad = opt.build_scripts > 0 ? bs_bad_format (opt.script_formats) : NULL;

            if (bad != NULL)
            {
                fprintf (stderr, "v32as: unknown build script format '%s' (use sh, bat and/or make)\n", bad);
                return (2);
            }
        }
    }

    if (opt.map != NULL)                // loaded now: errors and warnings use it too
    {
        FILE  *mfp = fopen (opt.map, "r");
        int    bad;

        if (mfp == NULL)
        {
            fprintf (stderr, "v32as: cannot read '%s': %s\n", opt.map, strerror (errno));
            return (2);
        }

        bad = asm_cmap_load (mfp, opt.map);
        fclose (mfp);

        if (bad != 0)
        {
            return (2);
        }
    }

    if (opt.relocs && (!opt.binary || opt.output == NULL))
    {
        fprintf (stderr, "v32as: -r needs binary output to a file (give -o FILE or a single input file)\n");
        return (2);
    }

    pp = pp_new ();
    pp_set_standard (pp, opt.standard);
    pp_set_warnings (pp, !opt.no_warn);
    pp_set_redefine_warning (pp, !opt.no_redefine && !opt.standard);
    pp_set_keep_local_names (pp, opt.keep_local_names);
    pp_set_keep_locals (pp, opt.debug || opt.symbols != NULL || opt.object);      // the names of file-local labels: -g, --symbols and -C (flag 32 of the object) read them
    pp_set_target   (pp, opt.bios ? "BIOS" : (opt.cart ? "CART" : (opt.origin_set ? "ORIGIN" : "NONE")),
                     opt.origin_set ? opt.origin : (opt.bios ? BIOS_BASE : (opt.cart ? CART_BASE : 0)));

    for (i = 0; i < nincdirs; i++)
    {
        pp_add_include_dir (pp, incdirs[i]);
    }
    if (!opt.standard)
    {
        add_default_include_dirs (pp, argv[0]);
    }

    for (i = 0; i < nmopts; i++)
    {
        if (mopts[i].undef)
        {
            pp_undefine (pp, mopts[i].arg);
        }
        else if (pp_define_cmdline (pp, mopts[i].arg) != 0)
        {
            fprintf (stderr, "v32as: invalid macro name in -D '%s'\n", mopts[i].arg);
            return (2);
        }
    }

    asm_init (&a);

    a.has_base = (opt.bios || opt.cart || opt.origin_set || opt.object);
    a.object   = opt.object;
    a.base     = opt.origin_set ? opt.origin : (opt.bios ? BIOS_BASE : (opt.cart ? CART_BASE : 0));
    a.verbose  = opt.verbose && !opt.standard;      // --standard: -v is the official stage log
    a.step     = opt.step && !opt.standard;         // official: -s has no effect
    a.standard = opt.standard;
    a.src_markers  = !opt.standard;                 // ;@src comments are read except under --standard
    a.warn_markers = opt.warn_markers && !opt.standard;
    a.no_warn  = opt.no_warn;
    a.define_of  = define_text;                     // ;@var loc=NAME with NAME a %define
    a.define_ud  = pp;
    a.incdirs  = incdirs;
    a.nincdirs = nincdirs;
    a.listing  = !opt.binary;
    // what only some outputs need is not kept (a linked program's assembly on v32nix, a character a word, needs every word)
    a.no_rel   = opt.binary && !opt.relocs && !opt.object && !opt.symbols_all;
    a.no_rec   = opt.binary && !opt.debug && !opt.object;

    // text output goes out as the assembly proceeds; binary output only after success
    if (opt.output != NULL && !opt.binary)
    {
        out = v32_fopen_out (opt.output, "w");

        if (out == NULL)
        {
            fprintf (stderr, "v32as: cannot write '%s': %s\n", opt.output, strerror (errno));
            return (2);
        }

        out_opened_here = 1;
    }

    a.out = out;

    if (opt.standard && opt.verbose && opt.binary)
    {
        printf ("stage 1: running lexer\nstage 2: running preprocessor\n"
                "stage 3: running parser\nstage 4: running emitter\n");
    }

    // see "Streaming" above
    can_stream = opt.binary && !opt.preprocess && !a.verbose && !opt.step;

    if (nfiles == 0 || (nfiles == 1 && strcmp (files[0], "-") == 0))
    {
        if (will_repl)
        {
            rc = repl (&a, pp);
            asm_free (&a);
            pp_free (pp);
            free (files);
            free (mopts);
            free (incdirs);
            free (derived);
            return (rc);
        }

        // single shot from STDIN: stepping makes no sense here
        {
            size_t  len  = 0;
            char   *text = read_stream (stdin, &len);

            if (text == NULL)
            {
                fprintf (stderr, "v32as: unable to read STDIN\n");
                return (2);
            }

            a.step = 0;

            if (process_source (&a, pp, &opt, out, "<stdin>", text, len, can_stream))
            {
                rc = 1;
                pp_failed = 1;
            }
        }
    }
    else
    {
        if (opt.step && !isatty (STDIN_FILENO))
        {
            fprintf (stderr, "v32as: warning: STDIN is not a terminal; ignoring --step\n");
            a.step = 0;
        }

        for (i = 0; i < nfiles; i++)
        {
            FILE   *fp   = (strcmp (files[i], "-") == 0) ? stdin : fopen (files[i], "rb");
            size_t  len  = 0;
            char   *text;

            if (fp != NULL && fp != stdin && is_directory (fp))
            {
                fclose (fp);
                fp    = NULL;
                errno = EISDIR;
            }

            if (fp == NULL)
            {
                fprintf (stderr, "v32as: unable to read '%s': %s\n", files[i], strerror (errno));
                rc = 1;
                continue;
            }

            if (fp != stdin)
            {
                // a named file goes through the preprocessor a line at a time (it is never all in memory)
                int  failed = process_file (&a, pp, &opt, out, files[i], fp, can_stream && i == nfiles - 1);

                fclose (fp);
                if (failed)
                {
                    rc = 1;
                    pp_failed = 1;
                }
                continue;
            }

            text = read_stream (fp, &len);

            if (fp != stdin)
            {
                fclose (fp);
            }

            if (text == NULL)
            {
                fprintf (stderr, "v32as: unable to read '%s'\n", files[i]);
                rc = 1;
                continue;
            }

            if (process_source (&a, pp, &opt, out, files[i], text, len, can_stream && i == nfiles - 1))
            {
                rc = 1;
                pp_failed = 1;
            }
        }
    }

    // after a preprocessor error part of the program was never assembled: don't pile
    // "undefined label" complaints on top of it
    if (opt.preprocess || pp_failed)
    {
        if (out != stdout)
        {
            fclose (out);

            if (rc != 0 && out_opened_here)
            {
                discard_output (opt.output);
            }
        }
        else
        {
            fflush (stdout);
        }

        if (opt.stats)
        {
            report_stats ();
        }

        asm_free (&a);
        pp_free  (pp);
        free     (files);
        free     (mopts);
        free     (incdirs);
        free     (derived);

        return (rc);
    }

    asm_finish (&a);

    if (a.errors > 0)
    {
        rc = 1;
    }

    if (rc == 0 && opt.binary)
    {
        if (opt.standard && opt.verbose)
        {
            printf ("saving binary file\n");
        }

        if (opt.output != NULL)
        {
            out = v32_fopen_out (opt.output, "wb");

            if (out == NULL)
            {
                fprintf (stderr, "v32as: cannot write '%s': %s\n", opt.output, strerror (errno));
                rc = 2;
            }
        }
        else if (isatty (STDOUT_FILENO))
        {
            fprintf (stderr, "v32as: refusing to write binary data to a terminal "
                             "(use -o FILE or redirect STDOUT)\n");
            rc = 2;
        }

        if (rc == 0 && opt.v32x && !opt.v32x_data_set)
        {
            v32x_find_t  f = { 0, 0 };

            pp_each_define (pp, v32x_find_data, &f);
            opt.v32x_data = f.found ? f.value : 0;
        }

        if (rc == 0 && (opt.object ? asm_write_object (&a, out, local_is, pp)
                                   : opt.v32x ? write_v32x (&a, out, opt.origin, opt.v32x_data)
                                              : asm_write_vbin (&a, out)) != 0)
        {
            fprintf (stderr, "v32as: error writing the output\n");
            rc = 2;
        }
        else if (rc == 0 && opt.standard && opt.verbose)
        {
            printf ("output file created, size: %zu dwords = %zu bytes\n", a.nwords, a.nwords * 4);
        }
    }

    if (rc == 0 && opt.binary && opt.debug)
    {
        char   *path = malloc (strlen (opt.output) + 8);
        FILE   *dfp;

        sprintf (path, "%s.debug", opt.output);
        dfp = v32_fopen_out (path, "w");

        if (dfp == NULL
            || (asm_cmap_loaded () ? asm_write_debug_map (&a, dfp, opt.debug_mode)
                                   : asm_write_debug (&a, dfp, opt.debug_mode)) != 0)
        {
            fprintf (stderr, "v32as: cannot write '%s': %s\n", path, strerror (errno));
            rc = 2;
        }

        if (dfp != NULL)
        {
            fclose (dfp);
        }

        free (path);
    }

    // FILE.vars: the ranges of the ;@var / ;@scope lines (only when there are some; an old file would mislead)
    if (rc == 0 && opt.binary && opt.debug)
    {
        char   *path = malloc (strlen (opt.output) + 8);

        sprintf (path, "%s.vars", opt.output);

        if (asm_vars_finish (&a) > 0)
        {
            FILE  *vfp = v32_fopen_out (path, "w");

            if (vfp == NULL || asm_write_vars (&a, vfp, opt.debug_mode) != 0)
            {
                fprintf (stderr, "v32as: cannot write '%s': %s\n", path, strerror (errno));
                rc = 2;
            }

            if (vfp != NULL)
            {
                fclose (vfp);
            }
        }
        else
        {
            unlink (path);
        }

        free (path);
    }

    // FILE.sym: the symbols with final addresses, in v32cc's .asm.sym format (with -g only; no stale file is left behind)
    if (rc == 0 && opt.binary && opt.debug && !opt.standard)
    {
        char       *path = malloc (strlen (opt.output) + 8);
        symbols_t   ex = { 0 };
        FILE       *yfp;

        sprintf (path, "%s.sym", opt.output);
        pp_each_define (pp, collect_vsym_variable, &ex);
        yfp = v32_fopen_out (path, "w");

        if (yfp == NULL || asm_write_vsym (&a, yfp, local_is, pp, ex.v, ex.n) != 0)
        {
            fprintf (stderr, "v32as: cannot write '%s': %s\n", path, strerror (errno));
            rc = 2;
        }

        if (yfp != NULL)
        {
            fclose (yfp);
        }

        free (ex.v);
        free (path);
    }

    if (rc == 0 && opt.binary && opt.relocs)
    {
        FILE  *rfp = v32_fopen_out (opt.relocs, "w");

        if (rfp == NULL || asm_write_relocs (&a, rfp) != 0)
        {
            fprintf (stderr, "v32as: cannot write '%s': %s\n", opt.relocs, strerror (errno));
            rc = 2;
        }

        if (rfp != NULL)
        {
            fclose (rfp);
        }
    }


    if (rc == 0 && opt.symbols)
    {
        symbols_t  ex = { 0 };
        FILE      *sfp = v32_fopen_out (opt.symbols, "w");

        if (sfp == NULL)
        {
            fprintf (stderr, "v32as: cannot write '%s': %s\n", opt.symbols, strerror (errno));
            rc = 2;
        }
        else
        {
            if (opt.symbols_all)
            {
                pp_each_define (pp, collect_variable, &ex);
            }

            if (asm_write_symbols (&a, sfp, opt.symbols_all, opt.symbols_all ? local_name : local_is, pp, ex.v, ex.n) != 0)
            {
                fprintf (stderr, "v32as: cannot write '%s': %s\n", opt.symbols, strerror (errno));
                rc = 2;
            }

            fclose (sfp);
        }

        free (ex.v);
    }

    if (rc == 0 && opt.dep)
    {
        rc = write_deps (&opt, files, nfiles, pp, &a);
    }

    if (out != NULL && out != stdout)
    {
        fclose (out);
    }
    else if (out == stdout)
    {
        fflush (stdout);
    }

    // a listing or preprocessed source that stopped at an error is not left behind as if it were the result
    if (rc != 0 && !opt.binary && opt.output != NULL && out_opened_here)
    {
        discard_output (opt.output);
    }

    if (rc == 0 && opt.object && !opt.no_warn
        && (pp_rom_title (pp) || pp_rom_version (pp) || pp_rom_resources (pp, 0) || pp_rom_resources (pp, 1)))
    {
        fprintf (stderr, "v32as: warning: %%title, %%version, %%texture and %%sound (and the waves of %%tone) are not stored in an object (-C); "
                         "they take effect where the program is assembled to a VBIN\n");
    }

    if (rc == 0 && opt.binary && (opt.rom_xml || opt.rom_xml_opt || opt.build_scripts > 0 || opt.pack))
    {
        rc = rom_outputs (&opt, argv[0], files, nfiles, mopts, nmopts, incdirs, nincdirs, pp);
    }

    if (rc == 0 && opt.standard && opt.verbose && opt.binary)
    {
        printf ("assembly successful\n");
    }

    if (opt.stats)
    {
        report_stats ();
    }

    asm_free (&a);
    pp_free  (pp);
    free     (files);
    free     (mopts);
    free     (incdirs);
    free     (derived);

    return (rc);
}
