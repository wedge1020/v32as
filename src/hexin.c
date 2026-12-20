//
// hexin.c: machine code written as hexadecimal words (--hex): see hexin.h
//
// The words are checked against the instruction format:
//   word:  opcode (6 bits) | immediate bit | register 1 (4) | register 2 (4) | mode (3) | port (14)
// An error is a word the assembler could never have written (an immediate on an instruction that takes none, a MOV
// whose mode and immediate bit disagree, an immediate missing or in the wrong place, a size or an OFFSET that is not
// what the words come to).  A warning is a field the instruction does not use that is not zero, or an I/O port that
// the console does not have: the processor ignores the first and the second is probably a typing mistake.
//
////////////////////////////////////////////////////////////////////////////////////////

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include <stdarg.h>

#include "v32as.h"
#include "hexin.h"

#define  HEX_MAX_ERRORS  10
#define  VBIN_MAGIC0   0x2D323356u           // "V32-"
#define  VBIN_MAGIC1   0x4E494256u           // "VBIN"

enum { U_R1 = 1, U_R2 = 2, U_PORT = 4 };      // the fields of an instruction word that it uses
enum { IMM_NEVER, IMM_MAYBE, IMM_ALWAYS };

////////////////////////////////////////////////////////////////////////////////////////
//
// The words
//
void  hex_init (hex_t *h)
{
    memset (h, 0, sizeof (*h));
}

void  hex_free (hex_t *h)
{
    free (h -> word);
    free (h -> kind);
    free (h -> line);
    memset (h, 0, sizeof (*h));
}

static void  hex_push (hex_t *h, uint32_t w, int kind, int line)
{
    if (h -> n == h -> cap)
    {
        size_t  cap = h -> cap ? h -> cap * 2 : 256;

        h -> word = realloc (h -> word, cap * sizeof (uint32_t));
        h -> kind = realloc (h -> kind, cap);
        h -> line = realloc (h -> line, cap * sizeof (int));

        if (h -> word == NULL || h -> kind == NULL || h -> line == NULL)
        {
            fprintf (stderr, "v32as: out of memory\n");
            exit (2);
        }

        h -> cap = cap;
    }

    h -> word[h -> n] = w;
    h -> kind[h -> n] = (unsigned char) kind;
    h -> line[h -> n] = line;
    h -> n++;
}

////////////////////////////////////////////////////////////////////////////////////////
//
// Messages
//
typedef struct
{
    hex_t       *h;
    const char  *name;
    int          warn;
}
ctx_t;

static void  say (ctx_t *c, int line, int is_error, const char *fmt, ...)  __attribute__ ((format (V32_PRINTF, 4, 5)));

static void  say (ctx_t *c, int line, int is_error, const char *fmt, ...)
{
    va_list  ap;

    if (is_error)
    {
        if (++c -> h -> errors > HEX_MAX_ERRORS)
        {
            if (c -> h -> errors == HEX_MAX_ERRORS + 1)
            {
                fprintf (stderr, "%s: more errors follow; only the first %d are shown\n", c -> name, HEX_MAX_ERRORS);
            }

            return;                                 // (the first ones are the cause: the rest follow from them)
        }
    }
    else
    {
        c -> h -> warnings++;

        if (!c -> warn)
        {
            return;
        }
    }

    fprintf (stderr, "%s:%d: %s: ", c -> name, line, is_error ? "error" : "warning");
    va_start (ap, fmt);
    vfprintf (stderr, fmt, ap);
    va_end (ap);
    fputc ('\n', stderr);
}

////////////////////////////////////////////////////////////////////////////////////////
//
// Reading an instruction word
//
typedef struct
{
    unsigned  op, imm, r1, r2, mode, port;
    int       cls;
}
dec_t;

static void  decode (uint32_t w, dec_t *d)
{
    d -> op   = (w >> 26) & 0x3F;
    d -> imm  = (w >> 25) & 1;
    d -> r1   = (w >> 21) & 0xF;
    d -> r2   = (w >> 17) & 0xF;
    d -> mode = (w >> 14) & 7;
    d -> port = w & PORT_MASK;
    d -> cls  = opcode_class (d -> op);
}

// which fields the instruction uses, and whether it takes an immediate (what the assembler writes for it)
static void  uses (const dec_t *d, unsigned *used, int *imm_rule)
{
    static const unsigned  mov_uses[8] = { U_R1, U_R1 | U_R2, U_R1, U_R1 | U_R2, U_R1 | U_R2, U_R2, U_R1 | U_R2, U_R1 | U_R2 };
    static const int       mov_imm[8]  = { 1, 0, 1, 0, 1, 1, 0, 1 };

    *used     = 0;
    *imm_rule = IMM_NEVER;

    switch (d -> cls)
    {
        case OC_NONE:                                                                  break;
        case OC_R:     *used = U_R1;                                                   break;
        case OC_RR:    *used = U_R1 | U_R2;                                            break;
        case OC_RI:
        case OC_RF:    *used = d -> imm ? U_R1 : (U_R1 | U_R2);  *imm_rule = IMM_MAYBE;  break;
        case OC_JMP:   *used = d -> imm ? 0 : U_R1;              *imm_rule = IMM_MAYBE;  break;
        case OC_CJMP:  *used = d -> imm ? U_R1 : (U_R1 | U_R2);  *imm_rule = IMM_MAYBE;  break;
        case OC_LEA:   *used = U_R1 | U_R2;                      *imm_rule = IMM_MAYBE;  break;
        case OC_IN:    *used = U_R1 | U_PORT;                                          break;
        case OC_OUT:   *used = d -> imm ? U_PORT : (U_PORT | U_R2);  *imm_rule = IMM_MAYBE;  break;
        case OC_MOV:   *used = mov_uses[d -> mode];              *imm_rule = mov_imm[d -> mode] ? IMM_ALWAYS : IMM_NEVER;  break;
        default:                                                                       break;
    }
}

// the immediate as the instruction would read it, for the listing
static void  put_int (char *buf, size_t n, uint32_t v)
{
    int32_t  s = (int32_t) v;

    if (s >= -65536 && s <= 65535)
    {
        snprintf (buf, n, "%d", (int) s);
    }
    else
    {
        snprintf (buf, n, "0x%08X", (unsigned) v);
    }
}

static void  put_float (char *buf, size_t n, uint32_t v)
{
    union { uint32_t u; float f; }  x;

    x.u = v;

    if (!isfinite (x.f))
    {
        snprintf (buf, n, "0x%08X", (unsigned) v);
        return;
    }

    snprintf (buf, n, "%.9g", (double) x.f);

    if (strpbrk (buf, ".eE") == NULL)
    {
        strncat (buf, ".0", n - strlen (buf) - 1);
    }
}

static void  put_port (char *buf, size_t n, unsigned port)
{
    const char  *nm = port_name (port);

    if (nm != NULL)
    {
        snprintf (buf, n, "%s", nm);
    }
    else
    {
        snprintf (buf, n, "0x%X", port);
    }
}

// the instruction as source, in the form v32as reads
static void  disasm (char *out, size_t n, uint32_t w, uint32_t imm, int have_imm)
{
    dec_t   d;
    char    name[16], a[40], b[40];
    size_t  i;
    int32_t off;

    decode (w, &d);

    for (i = 0; opcode_name (d.op)[i] != 0 && i < sizeof (name) - 1; i++)
    {
        name[i] = (char) tolower ((unsigned char) opcode_name (d.op)[i]);
    }

    name[i] = 0;
    off     = (int32_t) imm;

    switch (d.cls)
    {
        case OC_R:      snprintf (out, n, "%s R%u", name, d.r1);  return;
        case OC_RR:     snprintf (out, n, "%s R%u, R%u", name, d.r1, d.r2);  return;
        case OC_RI:
        case OC_RF:
            if (!d.imm)       { snprintf (out, n, "%s R%u, R%u", name, d.r1, d.r2);  return; }
            if (!have_imm)    { break; }
            if (d.cls == OC_RF)  put_float (a, sizeof (a), imm);  else  put_int (a, sizeof (a), imm);
            snprintf (out, n, "%s R%u, %s", name, d.r1, a);
            return;
        case OC_JMP:
            if (!d.imm)       { snprintf (out, n, "%s R%u", name, d.r1);  return; }
            if (!have_imm)    { break; }
            snprintf (out, n, "%s 0x%08X", name, (unsigned) imm);
            return;
        case OC_CJMP:
            if (!d.imm)       { snprintf (out, n, "%s R%u, R%u", name, d.r1, d.r2);  return; }
            if (!have_imm)    { break; }
            snprintf (out, n, "%s R%u, 0x%08X", name, d.r1, (unsigned) imm);
            return;
        case OC_LEA:
            if (!d.imm)       { snprintf (out, n, "%s R%u, [R%u]", name, d.r1, d.r2);  return; }
            if (!have_imm)    { break; }
            snprintf (out, n, "%s R%u, [R%u%c%d]", name, d.r1, d.r2, off < 0 ? '-' : '+', (int) (off < 0 ? -(int64_t) off : off));
            return;
        case OC_IN:
            put_port (a, sizeof (a), d.port);
            snprintf (out, n, "%s R%u, %s", name, d.r1, a);
            return;
        case OC_OUT:
            put_port (a, sizeof (a), d.port);
            if (!d.imm)       { snprintf (out, n, "%s %s, R%u", name, a, d.r2);  return; }
            if (!have_imm)    { break; }
            put_int (b, sizeof (b), imm);
            snprintf (out, n, "%s %s, %s", name, a, b);
            return;
        case OC_MOV:
            if (d.imm != (d.mode == 0 || d.mode == 2 || d.mode == 4 || d.mode == 5 || d.mode == 7))  { break; }
            if (d.imm && !have_imm)  { break; }
            switch (d.mode)
            {
                case 0:  put_int (a, sizeof (a), imm);  snprintf (out, n, "mov R%u, %s", d.r1, a);  return;
                case 1:  snprintf (out, n, "mov R%u, R%u", d.r1, d.r2);  return;
                case 2:  snprintf (out, n, "mov R%u, [0x%X]", d.r1, (unsigned) imm);  return;
                case 3:  snprintf (out, n, "mov R%u, [R%u]", d.r1, d.r2);  return;
                case 4:  snprintf (out, n, "mov R%u, [R%u%c%d]", d.r1, d.r2, off < 0 ? '-' : '+', (int) (off < 0 ? -(int64_t) off : off));  return;
                case 5:  snprintf (out, n, "mov [0x%X], R%u", (unsigned) imm, d.r2);  return;
                case 6:  snprintf (out, n, "mov [R%u], R%u", d.r1, d.r2);  return;
                default: snprintf (out, n, "mov [R%u%c%d], R%u", d.r1, off < 0 ? '-' : '+', (int) (off < 0 ? -(int64_t) off : off), d.r2);  return;
            }
        default:
            snprintf (out, n, "%s", name);
            return;
    }

    snprintf (out, n, "%s ?", name);              // not an instruction the assembler could have written
}

////////////////////////////////////////////////////////////////////////////////////////
//
// Checking an instruction word.  Returns 1 when an immediate word follows it.
//
static int  check_instruction (ctx_t *c, uint32_t w, int line)
{
    dec_t     d;
    unsigned  used;
    int       rule;
    char      stray[64];

    decode (w, &d);
    uses (&d, &used, &rule);

    if (d.cls == OC_MOV)
    {
        if (rule == IMM_ALWAYS && !d.imm)
        {
            say (c, line, 1, "0x%08X: MOV with mode %u needs an immediate word (the immediate bit is not set)", (unsigned) w, d.mode);
        }
        else if (rule == IMM_NEVER && d.imm)
        {
            say (c, line, 1, "0x%08X: MOV with mode %u takes no immediate word (the immediate bit is set)", (unsigned) w, d.mode);
        }
    }
    else if (rule == IMM_NEVER && d.imm)
    {
        say (c, line, 1, "0x%08X: %s takes no immediate word (the immediate bit is set)", (unsigned) w, opcode_name (d.op));
    }

    {
        const char  *names[4];
        int          k = 0, i;

        if (!(used & U_R1) && d.r1)      { names[k++] = "R1"; }
        if (!(used & U_R2) && d.r2)      { names[k++] = "R2"; }
        if (!(used & U_PORT) && d.port)  { names[k++] = "port"; }
        if (d.cls != OC_MOV && d.mode)   { names[k++] = "mode"; }

        stray[0] = 0;

        for (i = 0; i < k; i++)
        {
            strcat (stray, i ? ", " : "");
            strcat (stray, names[i]);
        }

        if (k > 0)
        {
            say (c, line, 0, "0x%08X: %s does not use the %s field%s, which %s not zero (is this data? tag it 'data:')",
                 (unsigned) w, opcode_name (d.op), stray, k > 1 ? "s" : "", k > 1 ? "are" : "is");
        }
    }

    if (stray[0] == 0 && (used & U_PORT) && !port_is_known (d.port))
    {
        say (c, line, 0, "0x%08X: %s names I/O port 0x%X, which the console does not have", (unsigned) w, opcode_name (d.op), d.port);
    }

    return ((int) d.imm);
}

////////////////////////////////////////////////////////////////////////////////////////
//
// Reading
//
// a word: hex digits, 0x allowed, _ allowed between digits, up to eight digits
static int  parse_word (const char *t, uint32_t *v)
{
    unsigned long  x = 0;
    int            digits = 0;

    if (t[0] == '0' && (t[1] == 'x' || t[1] == 'X'))
    {
        t += 2;
    }

    for (; *t; t++)
    {
        if (*t == '_' && digits > 0 && t[1] != 0)
        {
            continue;
        }

        if (!isxdigit ((unsigned char) *t) || ++digits > 8)
        {
            return (0);
        }

        x = (x << 4) | (unsigned long) (isdigit ((unsigned char) *t) ? *t - '0' : tolower ((unsigned char) *t) - 'a' + 10);
    }

    *v = (uint32_t) x;

    return (digits > 0);
}

static int  all_dashes (const char *t)
{
    size_t  n = strlen (t);

    return (n >= 2 && strspn (t, "-") == n);
}

typedef struct
{
    int       pending;             // the last instruction has its immediate bit set: its immediate comes next
    int       pend_line;
    uint32_t  pend_word;
    int       tag;                 // 0: decide for yourself, else HEX_*
    int       hdr;                 // 0: not seen, 1: V32- seen, 2: VBIN seen, 3: size read
    uint32_t  declared;            // the size the header gave
    int       declared_line;
}
state_t;

static void  add_word (ctx_t *c, state_t *s, uint32_t v, int tag, int line)
{
    hex_t  *h = c -> h;
    int     kind = tag;

    if (s -> pending)
    {
        if (tag == 0 || tag == HEX_IMMEDIATE || (tag == HEX_INSTRUCTION && s -> pend_line == line))
        {
            kind = HEX_IMMEDIATE;
        }
        else
        {
            say (c, line, 1, "the immediate word of 0x%08X (line %d) is missing: its immediate bit is set", (unsigned) s -> pend_word, s -> pend_line);
        }

        s -> pending = 0;
    }
    else if (tag == HEX_IMMEDIATE)
    {
        say (c, line, 1, "0x%08X is tagged 'immediate:' but no instruction before it has its immediate bit set", (unsigned) v);
        kind = HEX_DATA;
    }

    if (kind == 0)
    {
        kind = HEX_INSTRUCTION;
    }

    hex_push (h, v, kind, line);

    if (kind == HEX_INSTRUCTION && check_instruction (c, v, line))
    {
        s -> pending   = 1;
        s -> pend_line = line;
        s -> pend_word = v;
    }
}

static void  do_offset (ctx_t *c, uint32_t v, int line)
{
    hex_t  *h = c -> h;

    if (!h -> has_base)
    {
        h -> has_base = 1;
        h -> base     = v - (uint32_t) h -> n;
    }
    else if (h -> base + (uint32_t) h -> n != v)
    {
        say (c, line, 1, "OFFSET 0x%08X is not where these words are (0x%08X): words were added or removed above, or the base is "
                         "not what -b, -c or -O said", (unsigned) v, (unsigned) (h -> base + (uint32_t) h -> n));
    }
}

static void  do_line (ctx_t *c, state_t *s, char *text, int line)
{
    int    tag_here = 0, words_here = 0, want_offset = 0;
    char  *p = text;

    // the comment
    for (p = text; *p; p++)
    {
        if (*p == ';' || *p == '#' || (*p == '/' && p[1] == '/'))
        {
            *p = 0;
            break;
        }
    }

    for (p = text; ; )
    {
        char      *tok, save;
        size_t     n;
        uint32_t   v;

        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == ',')  { p++; }

        if (*p == 0)  { break; }

        tok = p;

        while (*p && *p != ' ' && *p != '\t' && *p != '\r' && *p != ',')  { p++; }

        n    = (size_t) (p - tok);
        save = *p;
        *p   = 0;

        if (n > 1 && tok[n - 1] == ':')
        {
            char  low[16];
            size_t  i;

            for (i = 0; i + 1 < n && i < sizeof (low) - 1; i++)  { low[i] = (char) tolower ((unsigned char) tok[i]); }
            low[i] = 0;

            if (strcmp (low, "instruction") == 0)   { s -> tag = HEX_INSTRUCTION;  tag_here = 1;  words_here = 0; }
            else if (strcmp (low, "immediate") == 0) { s -> tag = HEX_IMMEDIATE;    tag_here = 1;  words_here = 0; }
            else if (strcmp (low, "data") == 0)      { s -> tag = HEX_DATA;         tag_here = 1;  words_here = 0; }
            else if (strcmp (low, "offset") == 0)    { want_offset = 1; }
            else
            {
                say (c, line, 1, "unknown tag '%s' (use instruction:, immediate:, data: or OFFSET:)", tok);
            }
        }
        else if (all_dashes (tok))
        {
            // the line between two statements of a listing
        }
        else if (!parse_word (tok, &v))
        {
            if ((isalpha ((unsigned char) tok[0]) || tok[0] == '_' || tok[0] == '.') && s -> tag != 0)
            {
                say (c, line, 1, "'%s' is a name, not a number: the listing of an assembly source (-T) shows a label that was not defined yet "
                                 "like this; the word it stands for is in the VBIN (v32as --hex -T lists it as a number)", tok);
            }
            else
            {
                say (c, line, 1, "'%s' is not a hexadecimal word (up to eight digits, 0x allowed)", tok);
            }

            want_offset = 0;
        }
        else if (want_offset)
        {
            do_offset (c, v, line);
            want_offset = 0;
        }
        else if (c -> h -> n == 0 && s -> hdr == 0 && s -> tag == 0 && v == VBIN_MAGIC0)
        {
            s -> hdr = 1;
        }
        else if (s -> hdr == 1)
        {
            if (v != VBIN_MAGIC1)
            {
                say (c, line, 1, "0x%08X follows the VBIN signature word 'V32-': expected 'VBIN' (0x%08X)", (unsigned) v, VBIN_MAGIC1);
            }

            s -> hdr = 2;
        }
        else if (s -> hdr == 2)
        {
            s -> declared      = v;
            s -> declared_line = line;
            s -> hdr           = 3;
        }
        else
        {
            add_word (c, s, v, s -> tag, line);
            words_here++;
        }

        *p = save;
    }

    if (want_offset)
    {
        say (c, line, 1, "OFFSET: needs an address");
    }

    // a tag followed by words on its line is for those words; one alone on its line holds until the next tag
    if (tag_here && words_here > 0)
    {
        s -> tag = 0;
    }
}

unsigned  hex_read (hex_t *h, FILE *fp, const char *name, int warn)
{
    ctx_t    c = { h, name, warn };
    state_t  s;
    char    *buf = NULL, *p;
    size_t   len = 0, cap = 0;
    int      line = 0;

    memset (&s, 0, sizeof (s));

    for (;;)
    {
        size_t  got;

        if (len + 4097 > cap)
        {
            cap = (len + 4097) * 2;
            buf = realloc (buf, cap);

            if (buf == NULL)
            {
                fprintf (stderr, "v32as: out of memory\n");
                exit (2);
            }
        }

        got = fread (buf + len, 1, 4096, fp);
        len += got;

        if (got == 0)
        {
            break;
        }
    }

    if (buf == NULL)
    {
        return (0);
    }

    buf[len] = 0;

    for (p = buf; p < buf + len; )
    {
        char  *eol = memchr (p, '\n', (size_t) (buf + len - p));

        if (eol == NULL)  { eol = buf + len; }

        *eol = 0;
        do_line (&c, &s, p, ++line);
        p = eol + 1;
    }

    if (s.pending)
    {
        say (&c, s.pend_line, 1, "the immediate word of 0x%08X is missing: its immediate bit is set and the input ends", (unsigned) s.pend_word);
    }

    if (s.hdr == 1 || s.hdr == 2)
    {
        say (&c, line, 1, "the VBIN header is cut short");
    }
    else if (s.hdr == 3 && s.declared != (uint32_t) h -> n)
    {
        say (&c, s.declared_line, 1, "the header says the program is %u words, the words that follow are %u", (unsigned) s.declared, (unsigned) h -> n);
    }

    if (h -> n == 0 && h -> errors == 0)
    {
        say (&c, line > 0 ? line : 1, 1, "there are no words to assemble");
    }

    free (buf);

    return (h -> errors);
}

////////////////////////////////////////////////////////////////////////////////////////
//
// Writing
//
int  hex_write_vbin (const hex_t *h, FILE *fp)
{
    size_t          total = 12 + h -> n * 4;
    unsigned char  *buf   = malloc (total);
    size_t          i;
    int             ok;

    if (buf == NULL)
    {
        return (-1);
    }

    memcpy (buf, "V32-VBIN", 8);

    for (i = 0; i < 4; i++)
    {
        buf[8 + i] = (unsigned char) (((uint32_t) h -> n >> (8 * i)) & 0xFF);
    }

    for (i = 0; i < h -> n; i++)
    {
        uint32_t  w = h -> word[i];

        buf[12 + i * 4 + 0] = (unsigned char) (w & 0xFF);
        buf[12 + i * 4 + 1] = (unsigned char) ((w >> 8) & 0xFF);
        buf[12 + i * 4 + 2] = (unsigned char) ((w >> 16) & 0xFF);
        buf[12 + i * 4 + 3] = (unsigned char) ((w >> 24) & 0xFF);
    }

    ok = (fwrite (buf, 1, total, fp) == total);
    free (buf);

    return (ok ? 0 : -1);
}

int  hex_listing (const hex_t *h, FILE *fp)
{
    size_t  i = 0;

    while (i < h -> n)
    {
        if (h -> has_base)
        {
            fprintf (fp, "OFFSET:      0x%08X\n", (unsigned) (h -> base + (uint32_t) i));
        }

        if (h -> kind[i] == HEX_DATA)
        {
            for ( ; i < h -> n && h -> kind[i] == HEX_DATA; i++)
            {
                fprintf (fp, "data:        0x%08X\n", (unsigned) h -> word[i]);
            }
        }
        else
        {
            char  text[160];
            int   with = (i + 1 < h -> n && h -> kind[i + 1] == HEX_IMMEDIATE);

            disasm (text, sizeof (text), h -> word[i], with ? h -> word[i + 1] : 0, with);
            fprintf (fp, "instruction: 0x%08X   ; %s\n", (unsigned) h -> word[i], text);
            i++;

            if (with)
            {
                fprintf (fp, "immediate:   0x%08X\n", (unsigned) h -> word[i]);
                i++;
            }
        }

        fprintf (fp, "-----------------------\n");
    }

    return (ferror (fp) ? -1 : 0);
}
