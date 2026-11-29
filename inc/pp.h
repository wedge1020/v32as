//
// pp.h: the v32as preprocessor (text in, text + line map out)
//
// The preprocessor runs in front of the assembler proper. It consumes source text,
// executes the %directives, expands macros, and produces plain assembly text plus a map
// from every output line back to the (file, line) it came from, so that diagnostics, the
// -g debug file and "datafile" lookups keep pointing at what the programmer wrote.
//
// Phase 1 implements exact parity with the stock Vircon32 assembler's preprocessor:
//
//     %define NAME tokens...     %undef NAME
//     %ifdef NAME   %ifndef NAME   %else   %endif
//     %include "file"            %error "msg"   %warning "msg"
//
// (directive names are case-insensitive here; macro names are not)
//
////////////////////////////////////////////////////////////////////////////////////////

#ifndef V32AS_PP_H
#define V32AS_PP_H

#include <stddef.h>
#include <stdio.h>

// The notes that go after a diagnostic about a line that came from a macro expansion, a %rep or an %include, innermost first:
// "in expansion of macro 'X' (defined at f:l)", "in %rep, iteration N", "included from here".  Made by the preprocessor
// and shared by every line of the same origin; valid for the life of the process.
typedef struct srcnote
{
    int                     kind;       // SRCNOTE_*
    const char             *file;       // where the note is written (the invocation, or the %include line)
    int                     line;
    const char             *name;       // SRCNOTE_MACRO: the macro, defined at dfile:dline
    const char             *dfile;
    int                     dline;
    int                     n;          // SRCNOTE_REP: the iteration; SRCNOTE_MORE: how many levels are left out
    const struct srcnote   *next;
}
srcnote_t;

enum { SRCNOTE_MACRO = 1, SRCNOTE_REP = 2, SRCNOTE_INCLUDE = 3, SRCNOTE_MORE = 4 };

// Where one line of preprocessor output came from
typedef struct
{
    const char       *file;         // interned: valid for the life of the process
    int               line;
    int               expanded;     // a macro was expanded on this line: columns are unreliable
    const srcnote_t  *notes;        // NULL for a line of the main file that no macro or %rep produced
}
srcloc_t;

// Calls fn once per note with the text of its line ("f.asm:12: note: included from here", no newline)
void         pp_notes_each  (const srcnote_t *n, void (*fn) (void *ud, const char *text), void *ud);

typedef struct pp  pp_t;

pp_t        *pp_new         (void);
void         pp_free        (pp_t *p);

// -D NAME / -D NAME=VALUE (a bare NAME is defined as 1, like a C compiler), -U NAME
int          pp_define_cmdline (pp_t *p, const char *spec);
void         pp_undefine    (pp_t *p, const char *name);

// Preprocess a whole file's text. Output accumulates until pp_output_clear().
// Returns the number of errors found in this call.
unsigned     pp_process     (pp_t *p, const char *name, const char *text, size_t len);
unsigned     pp_process_file (pp_t *p, const char *name, FILE *fp);     // the same, read a line at a time

// Line-at-a-time use (interactive mode): one stream stays open, so %ifdef blocks and
// definitions persist from line to line.
void         pp_stream_begin (pp_t *p, const char *name);
unsigned     pp_stream_line  (pp_t *p, const char *line, size_t len, int lineno);
int          pp_pending      (const pp_t *p);       // inside %macro / %rep / %if: more input is expected

// Instead of accumulating the output text and its line map, hand each output line (without its newline) and the place it came from to
// SINK as it is produced (NULL: accumulate again).  The text and location are valid during the call only.  pp_output stays empty then.
typedef void  (*pp_sink_t) (void *ud, const char *text, size_t len, const srcloc_t *loc);
void         pp_set_sink    (pp_t *p, pp_sink_t sink, void *ud);

// Results
const char     *pp_output   (const pp_t *p, size_t *len);
const srcloc_t *pp_linemap  (const pp_t *p, size_t *nlines);
void            pp_reserve_output (pp_t *p, size_t chars);   // size the output buffer once, from an estimate of the output length
void            pp_reserve_lines (pp_t *p, size_t lines);   // size the line map once, from an estimate of the line count
void            pp_trim_linemap (pp_t *p);                  // cut the line map to its lines (after a whole file)
void            pp_output_release (pp_t *p);                // pp_output_clear, and the line map is freed too (not for the REPL)
void            pp_output_clear (pp_t *p);
char           *pp_output_take  (pp_t *p, size_t *len);   // the output buffer, now the caller's (malloc'd, room for len + 4)
unsigned        pp_errors   (const pp_t *p);

// Write the preprocessed text (as -E does). With markers, a cpp-style '# N "file"'
// line is written wherever the source position is not simply the next line.
void         pp_write_expanded (const pp_t *p, FILE *fp, int markers);

const char  *pp_intern      (const char *s);

// Configuration
void         pp_set_standard    (pp_t *p, int on);     // exact stock-assembler behaviour, no extensions
void         pp_set_warnings    (pp_t *p, int on);
void         pp_set_target      (pp_t *p, const char *kind, unsigned base);   // "BIOS" "CART" "ORIGIN" "NONE"
void         pp_add_include_dir (pp_t *p, const char *dir);
void         pp_set_redefine_warning (pp_t *p, int on);     // -Wredefine (default on, never under --standard)

// Files read by %include so far, in order (for -MD)
const char  *const  *pp_deps (const pp_t *p, size_t *n);

// The replacement text of the object-like macro NAME, or NULL
const char  *pp_define_text (const pp_t *p, const char *name);

// Every object-like macro as (name, replacement text); for the compiler's variables
void         pp_each_define (pp_t *p, void (*cb) (void *ud, const char *name, const char *body), void *ud);

// The ROM definition the source asked for with %title, %version, %texture and %sound (extensions, not under
// --standard). Texture and sound lists are separate (sound = 0: textures, 1: sounds); an entry is the file name
// as written and, when it was found (next to the file with the directive, then the -I directories), where.
const char  *pp_rom_title     (const pp_t *p);          // NULL: none given
const char  *pp_rom_version   (const pp_t *p);          // NULL: none given
size_t       pp_rom_resources (const pp_t *p, int sound);
const char  *pp_rom_resource  (const pp_t *p, int sound, size_t i, const char **found);

// For a label the assembler sees (e.g. "_draw__again") that came from a file-local ".again"
// under "_draw:", its spelling "_draw.again"; NULL for any other label
const char  *pp_local_name (pp_t *p, const char *mangled);

// The preprocessor notes its file-local labels (for pp_local_name, pp_is_local) only when told to (default: not): they are
// only needed by what is written after the assembly (-g, --symbols), and then only as names
void         pp_set_keep_locals (pp_t *p, int on);
void         pp_set_keep_local_names (pp_t *p, int on);   // the text keeps ".label" as written (the checks are made all the same)

// the label's name if it is a file-local label (a .name under a global label), else NULL; makes no new string
const char  *pp_is_local   (pp_t *p, const char *mangled);

#endif
