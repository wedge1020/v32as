#!/bin/sh
# scripts/stage_package.sh FOLDER: lay out the release zip of v32as in FOLDER (a new one), from what is built in bin/. Run it from the top of the
# sources. The release workflow and scripts/release-build.sh use it. The layout is that of the v32tools folder (/usr/local/Vircon32/v32tools, or
# C:\Program Files\Vircon32\v32tools), which the tools share:
#     v32as[.exe], v32asld[.exe]
#     include/v32as/*.inc      the %include library: v32as finds it here, next to itself
#     docs/v32as/              README*.md, CHANGES.md, LICENSE, docs/*.md, and man/ beside them so that links work (MANPATH=docs/v32as/man)
set -eu
[ $# = 1 ] && [ -f inc/v32as.h ] || { echo "usage: scripts/stage_package.sh FOLDER (from the top of the sources)" >&2; exit 2; }
[ ! -e "$1" ] || { echo "stage_package: $1 exists already" >&2; exit 1; }
fail() { echo "stage_package: $*" >&2; exit 1; }
PKG=$1
DOCS=$PKG/docs/v32as
mkdir -p "$PKG/include/v32as" "$DOCS/docs"
cp bin/* "$PKG/"
cp lib/*.inc "$PKG/include/v32as/"
cp README*.md CHANGES.md LICENSE "$DOCS/"
cp docs/*.md "$DOCS/docs/"
cp -R man "$DOCS/"
# the Spanish and French documents are expected; say so if one is missing
for f in README.es.md README.fr.md docs/USAGE.es.md docs/USAGE.fr.md \
         man/es/man1/v32as.1 man/es/man1/v32asld.1 man/fr/man1/v32as.1 man/fr/man1/v32asld.1; do
    [ -f "$f" ] || echo "stage_package: warning: $f is missing from the package" >&2
done
