//
// hexin.h: machine code written as hexadecimal words (--hex): read, checked, written as a VBIN or listed
//
// The input is text: 32-bit words in hexadecimal, as many per line as you like, separated by blanks or commas, with
// or without 0x, with _ allowed inside a number (4E00_0000).  ';', '#' and '//' start a comment.  Words are taken
// to be instructions, with the immediate word that follows an instruction whose immediate bit is set; a tag
//
//     instruction:   immediate:   data:
//
// says what the words after it on the line are (a tag alone on its line holds until the next tag), and so does
// the listing that -T writes, so a listing can be edited and read back.  "OFFSET: 0xADDR" lines (the listing's) are
// checked against the position of the words that follow, and lines of dashes are skipped.  The words of a VBIN
// dumped as text (od -An -tx4: V32-, VBIN, the size, then the program) are accepted too, header included.
//
////////////////////////////////////////////////////////////////////////////////////////

#ifndef V32AS_HEXIN_H
#define V32AS_HEXIN_H

#include <stdint.h>
#include <stddef.h>
#include <stdio.h>

enum { HEX_INSTRUCTION = 1, HEX_IMMEDIATE, HEX_DATA };

typedef struct
{
    uint32_t       *word;
    unsigned char  *kind;           // HEX_*
    int            *line;           // the line each word was read from
    size_t          n, cap;
    int             has_base;       // an address for the listing (-b, -c, -O, or the first OFFSET: line)
    uint32_t        base;
    unsigned        errors, warnings;
}
hex_t;

void  hex_init  (hex_t *h);
void  hex_free  (hex_t *h);

// Read and check the words of FP (NAME is how the messages call it).  Messages go to STDERR as "NAME:LINE: error: ..."
// (warnings only when WARN).  Returns the number of errors.
unsigned  hex_read  (hex_t *h, FILE *fp, const char *name, int warn);

// The VBIN: "V32-VBIN", the size in words, the words (little endian).  0, or -1 on a write error.
int   hex_write_vbin (const hex_t *h, FILE *fp);

// The listing: what -T writes for assembled source, with the instruction written out as a comment.
// The OFFSET lines only when h->has_base.
int   hex_listing    (const hex_t *h, FILE *fp);

#endif
