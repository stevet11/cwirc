/* CWirc - minimal XPM decoder, shared by the GTK and Windows GUIs
   (c) Steve Thielemann KX4XD - 2026

   This program is distributed under the terms of the GNU General Public License
   See the COPYING file for details
*/
#ifndef XPM_H
#define XPM_H

#include <stdint.h>

/* Decode an XPM image (as #included from a .xpm file) into width*height
   pixels, row by row from the top, as 0xAARRGGBB : alpha 0xFF, or 0 for
   "None" (transparent) pixels. Return a malloc()ed array to free(), or NULL
   on error. */
uint32_t *cwirc_xpm_decode(char **xpm,int *width,int *height);

#endif
