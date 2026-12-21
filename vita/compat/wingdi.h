/* ------------------------------------------------------------------------- *
 * Vita: the GDI types the code names (wingdi.h, which windows.h includes on
 * Windows). Types and constants only: the Vita has no GDI. The one module
 * that drew with it, the engine's vector fonts (ui/src/cuivectorfont.cpp),
 * rasterises with stb_truetype in its NOLF2SRC_VITA blocks
 * (vita/platform/vita_truetype.h) and keeps the rest of its code, which
 * reads these structures.
 *
 * Layouts as in the Windows SDK; the two file structures are written to disk
 * as they are (the font bitmap dump), so their sizes are checked.
 * ------------------------------------------------------------------------- */

#ifndef NOLF2_VITA_WINGDI_H
#define NOLF2_VITA_WINGDI_H

#ifndef _WINDOWS_
#include <windows.h>
#endif

#define BI_RGB          0
#define DIB_RGB_COLORS  0

typedef struct tagRGBQUAD {
	BYTE rgbBlue;
	BYTE rgbGreen;
	BYTE rgbRed;
	BYTE rgbReserved;
} RGBQUAD;

typedef struct tagBITMAPINFOHEADER {
	DWORD biSize;
	LONG  biWidth;
	LONG  biHeight;
	WORD  biPlanes;
	WORD  biBitCount;
	DWORD biCompression;
	DWORD biSizeImage;
	LONG  biXPelsPerMeter;
	LONG  biYPelsPerMeter;
	DWORD biClrUsed;
	DWORD biClrImportant;
} BITMAPINFOHEADER, *LPBITMAPINFOHEADER;

typedef struct tagBITMAPINFO {
	BITMAPINFOHEADER bmiHeader;
	RGBQUAD          bmiColors[1];
} BITMAPINFO, *LPBITMAPINFO;

/* Packed to 2 bytes, as the SDK's #include <pshpack2.h> does */
#pragma pack(push, 2)
typedef struct tagBITMAPFILEHEADER {
	WORD  bfType;
	DWORD bfSize;
	WORD  bfReserved1;
	WORD  bfReserved2;
	DWORD bfOffBits;
} BITMAPFILEHEADER;
#pragma pack(pop)

#ifdef __cplusplus
static_assert(sizeof(BITMAPFILEHEADER) == 14, "BITMAPFILEHEADER is 14 bytes on disk");
static_assert(sizeof(BITMAPINFOHEADER) == 40, "BITMAPINFOHEADER is 40 bytes on disk");
#endif

typedef struct _FIXED {
	WORD  fract;
	short value;
} FIXED;

typedef struct _MAT2 {
	FIXED eM11;
	FIXED eM12;
	FIXED eM21;
	FIXED eM22;
} MAT2;

typedef struct _GLYPHMETRICS {
	UINT  gmBlackBoxX;
	UINT  gmBlackBoxY;
	POINT gmptGlyphOrigin;
	short gmCellIncX;
	short gmCellIncY;
} GLYPHMETRICS;

typedef struct tagTEXTMETRICA {
	LONG tmHeight;
	LONG tmAscent;
	LONG tmDescent;
	LONG tmInternalLeading;
	LONG tmExternalLeading;
	LONG tmAveCharWidth;
	LONG tmMaxCharWidth;
	LONG tmWeight;
	LONG tmOverhang;
	LONG tmDigitizedAspectX;
	LONG tmDigitizedAspectY;
	BYTE tmFirstChar;
	BYTE tmLastChar;
	BYTE tmDefaultChar;
	BYTE tmBreakChar;
	BYTE tmItalic;
	BYTE tmUnderlined;
	BYTE tmStruckOut;
	BYTE tmPitchAndFamily;
	BYTE tmCharSet;
} TEXTMETRICA, TEXTMETRIC;

typedef DWORD COLORREF;
#define RGB(r, g, b) ((COLORREF)(((BYTE)(r) | ((WORD)((BYTE)(g)) << 8)) | (((DWORD)(BYTE)(b)) << 16)))

/* kernel32's MulDiv: a * b / c in 64 bits, rounded to the nearest integer
 * (half away from zero), -1 when c is 0 or the result does not fit in an
 * int. The font code turns 8-bit coverage into 4-bit alpha with it, so a
 * truncating implementation would shift every level. Implemented by the
 * platform layer (phase F2). */
#ifdef __cplusplus
extern "C" {
#endif
int WINAPI MulDiv(int a, int b, int c);
#ifdef __cplusplus
}
#endif

#endif /* NOLF2_VITA_WINGDI_H */
