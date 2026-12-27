#pragma once
#include "d3d_raster.h"

/* Draws the batches of d3d_raster.c on the graphics card, through a private OpenGL context
 * without a window. The finished picture is copied back to the target in memory, so the rest
 * of the program does not know who drew it. */
bool gpu_init(void);
/* false = nothing was drawn, the caller must use the CPU */
bool gpu_draw(const RasterState *states, int nstates, const TLVertex *verts, const int *tri_state,
              const uint8_t *tri_mat, int ntris);
/* the pixels behind `tex` were rewritten */
void gpu_texture_changed(const uint32_t *tex);
/* rows [y0, y1) of the target `px` were written by the CPU */
void gpu_target_dirty(const uint32_t *px, int y0, int y1);
