// portable.h: the few POSIX functions that Windows (MinGW-w64) lacks
#ifndef V32_PORTABLE_H
#define V32_PORTABLE_H

#include <stdlib.h>

// MinGW's plain 'printf' format archetype knows no %zu / %lld; its stdio (with __USE_MINGW_ANSI_STDIO, the gnu11 default) does
#ifdef __MINGW32__
#define V32_PRINTF  gnu_printf
#else
#define V32_PRINTF  printf
#endif

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <stdio.h>

// Windows opens "w" files and stdout in text mode (LF -> CRLF): that corrupts a VBIN written to STDOUT and makes the
// .debug/.sym/relocs/-E output differ from the other platforms. Call first thing in main.
static inline void  v32_binary_mode (void)
{
    _fmode = _O_BINARY;
    _setmode (_fileno (stdin),  _O_BINARY);
    _setmode (_fileno (stdout), _O_BINARY);
}

// realpath (path, NULL) -> malloc'ed absolute path (_fullpath does not check that the file exists)
static inline char  *v32_realpath (const char *path, char *resolved)
{
    return (resolved != NULL ? _fullpath (resolved, path, 4096) : _fullpath (NULL, path, 0));
}
#else
#define v32_binary_mode()  ((void) 0)
#define v32_realpath  realpath
#endif

// fopen for an output file: when the folder it goes in is missing, create it (and its parents) and try again, so that
// -o obj/x.vbin, --rom-xml obj/x.xml, -MD and the linker's outputs work in a fresh tree without a mkdir first
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#define v32_mkdir1(d)  _mkdir (d)
#else
#define v32_mkdir1(d)  mkdir ((d), 0777)
#endif

static inline FILE  *v32_fopen_out (const char *path, const char *mode)
{
    FILE    *fp = fopen (path, mode);
    char    *dir;
    size_t   n, i;

    if (fp != NULL || errno != ENOENT || path == NULL)
    {
        return (fp);
    }

    n = strlen (path);
    while (n > 0 && path[n - 1] != '/' && path[n - 1] != '\\')
    {
        n--;
    }

    if (n <= 1 || (dir = malloc (n + 1)) == NULL)
    {
        errno = ENOENT;
        return (NULL);
    }

    memcpy (dir, path, n);
    dir[n] = '\0';

    // each prefix that ends at a separator, left to right (an existing one fails with EEXIST, which is fine)
    for (i = 1; i < n; i++)
    {
        if ((dir[i] == '/' || dir[i] == '\\') && dir[i - 1] != ':' && dir[i - 1] != '/' && dir[i - 1] != '\\')
        {
            dir[i] = '\0';
            (void) v32_mkdir1 (dir);
            dir[i] = path[i];
        }
    }

    free (dir);
    fp = fopen (path, mode);
    return (fp);
}

#endif
