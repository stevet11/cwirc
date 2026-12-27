/* Decode an XPM image (as #included from a .xpm file) into a 32-bit DIB.
   Transparent pixels get the given color. Return NULL on error.
   (c) Steve Thielemann KX4XD - 2026
*/
HBITMAP cwirc_xpm_to_bitmap(char **xpm,COLORREF transparent,int *width,
	int *height);
