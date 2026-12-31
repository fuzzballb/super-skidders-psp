#!/bin/sh
# copies the PC sources with the changes baking needs, and compiles the baker
cd "$(dirname "$0")" && mkdir -p gen && for f in pak gl track sim render view; do sed -e 's/glUniform1i(p->ortho, 0)/glUniform1i(p->ortho, camOrtho)/' -e 's/^static u32 stamp;/static u32 stamp; static int camOrtho;/' -e 's/#define NLEVEL 6/#define NLEVEL 12/' ../../src/$f.c > gen/$f.c; done
# names newer than OpenGL 1.1 come from the game's own list, not from the system's header
{ echo '#define GL_GLEXT_LEGACY'; echo '#include <GL/gl.h>'; echo '#define glActiveTexture glActiveTexture_'; echo '#define glTexImage3D glTexImage3D_'; sed -n '/^enum {/,/^};/p' gen/gl.c | grep -o 'GL_[A-Z0-9_]* =' | sed 's/ =//;s/^/#undef /'; } > gen/glnames.h
sed -i 's/#include <GL\/gl.h>/#include "glnames.h"/' gen/gl.c
gcc -w -O3 -ffast-math -march=native -fopenmp -std=gnu17 -I. -o gen/bake bake.c -lEGL -lGL -lm
