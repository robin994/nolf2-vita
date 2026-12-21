// ------------------------------------------------------------------------- //
//
// Vita: TrueType fonts for the engine's vector fonts (ui/src/cuivectorfont.cpp),
// which on Windows draw each glyph with GDI. Included only by that file, in
// its NOLF2SRC_VITA blocks: the module keeps its own packing, font table and
// ARGB4444 texture, and asks this one for what it asked GDI:
//
//   CreateFontIndirect      VitaTrueTypeFace::Load (the face named in the
//                           layout, looked up in the font file of the game)
//   GetTextMetrics          GetTextMetric
//   GetGlyphOutline         GetGlyphMetrics (GGO_METRICS)
//   GetTextExtentPoint32    GetCharAdvance (one character: " ")
//   TextOut into the DIB    DrawChar24 (white on black, 24 bits per pixel)
//
// The rasteriser is stb_truetype 1.26 (third_party/stb_truetype.h, public
// domain or MIT), compiled here with STBTT_STATIC so none of its symbols
// leave this translation unit (one eboot, docs/PORT_PLAN.md R16).
//
// How GDI's numbers are reproduced (to be checked against font dumps of the
// PC build, docs/PORT_PLAN.md R14):
//
// - Size. The font is asked for with a positive lfHeight, a cell height:
//   GDI's font mapper matches it against the cell height, the OS/2 table's
//   usWinAscent + usWinDescent, so the scale is height / (winAscent +
//   winDescent); tmAscent is winAscent at that scale, rounded, and tmDescent
//   the rest of the height, so tmHeight is the height asked for. Fonts
//   without an OS/2 table use the hhea ascent and descent. Whether GDI's
//   hinted rendering rounds the em to whole pixels first is one of the
//   things the dumps will tell.
// - Glyph boxes. gmBlackBoxX/Y is the size of the glyph's bitmap and
//   gmptGlyphOrigin its top left corner, from the pen position with y up. A
//   glyph with no outline gets a 1 x 1 box at the origin, as GDI reports it.
// - Characters. The font is ANSI_CHARSET: a byte is a Windows-1252 character,
//   mapped to Unicode for the font's cmap; a character the font lacks is its
//   glyph 0, as GDI draws it.
// - Not reproduced: GDI's hinting. Advances and boxes can differ from the
//   PC's by a pixel, and the antialiasing levels are stb's coverage rather
//   than GDI's; both end in the same 4-bit alpha.
//
// ------------------------------------------------------------------------- //

#ifndef NOLF2_VITA_TRUETYPE_H
#define NOLF2_VITA_TRUETYPE_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <windows.h>

#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include "third_party/stb_truetype.h"

namespace
{
	// Windows-1252 0x80..0x9F to Unicode; 0 where the code page has no
	// character (the byte is then looked up as it is)
	const unsigned short s_aVitaCp1252High[32] =
	{
		0x20AC, 0,      0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
		0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0,      0x017D, 0,
		0,      0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
		0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0,      0x017E, 0x0178
	};

	inline int VitaUpperAscii(int c)
	{
		return (c >= 'a' && c <= 'z') ? c - 'a' + 'A' : c;
	}

	// Does a name table string equal pszName, ignoring ASCII case, as GDI
	// compares face names? UTF-16BE for the Unicode and Microsoft platforms,
	// one byte per character for Macintosh Roman.
	inline bool VitaNameEquals(const unsigned char* pStr, int nLen, bool bUtf16, const char* pszName)
	{
		int nChars = bUtf16 ? nLen / 2 : nLen;
		int i;

		if ((int)strlen(pszName) != nChars)
			return false;
		for (i = 0; i < nChars; i++)
		{
			int c = bUtf16 ? (pStr[i * 2] << 8) | pStr[i * 2 + 1] : pStr[i];
			if (VitaUpperAscii(c) != VitaUpperAscii((unsigned char)pszName[i]))
				return false;
		}
		return true;
	}

	// Is the font at nFontStart in pData named pszFace (family, name 1, or
	// full name, name 4)?
	inline bool VitaFontHasName(unsigned char* pData, int nFontStart, const char* pszFace)
	{
		stbtt_uint32 nName = stbtt__find_table(pData, nFontStart, "name");
		stbtt_int32 nCount, nStrings, i;

		if (!nName)
			return false;
		nCount   = ttUSHORT(pData + nName + 2);
		nStrings = nName + ttUSHORT(pData + nName + 4);
		for (i = 0; i < nCount; i++)
		{
			unsigned char* pRec = pData + nName + 6 + 12 * i;
			int nPlatform = ttUSHORT(pRec + 0);
			int nEncoding = ttUSHORT(pRec + 2);
			int nId       = ttUSHORT(pRec + 6);
			int nLen      = ttUSHORT(pRec + 8);
			int nOffset   = ttUSHORT(pRec + 10);
			bool bUtf16;

			if (nId != 1 && nId != 4)
				continue;
			if (nPlatform == 0 || (nPlatform == 3 && (nEncoding == 0 || nEncoding == 1 || nEncoding == 10)))
				bUtf16 = true;
			else if (nPlatform == 1 && nEncoding == 0)
				bUtf16 = false;
			else
				continue;
			if (VitaNameEquals(pData + nStrings + nOffset, nLen, bUtf16, pszFace))
				return true;
		}
		return false;
	}

	class VitaTrueTypeFace
	{
	public:

		enum
		{
			kLoad_Ok = 0,
			kLoad_NoFile,		// the file cannot be read
			kLoad_NotAFont		// stb_truetype does not take it
		};

		VitaTrueTypeFace() : m_pData(NULL), m_fScale(0.0f), m_nAscent(0), m_nDescent(0), m_nAveCharWidth(0)
		{
			memset(&m_Info, 0, sizeof(m_Info));
		}

		~VitaTrueTypeFace()
		{
			Free();
		}

		// Read the font file and pick the face named pszFace in it, at
		// nHeight pixels of cell height. bFaceFound is false when the file
		// has no face of that name: the first is used.
		int Load(const char* pszFile, const char* pszFace, int nHeight, bool& bFaceFound)
		{
			FILE* fp;
			long nSize;
			int nFonts, nFontStart, i;
			int nWinAscent, nWinDescent, nAvgWidth;
			stbtt_uint32 nOS2;

			Free();
			bFaceFound = false;

			fp = fopen(pszFile, "rb");
			if (!fp)
				return kLoad_NoFile;
			fseek(fp, 0, SEEK_END);
			nSize = ftell(fp);
			fseek(fp, 0, SEEK_SET);
			if (nSize <= 0)
			{
				fclose(fp);
				return kLoad_NoFile;
			}
			m_pData = (unsigned char*)malloc(nSize);
			if (!m_pData || fread(m_pData, 1, nSize, fp) != (size_t)nSize)
			{
				fclose(fp);
				Free();
				return kLoad_NoFile;
			}
			fclose(fp);

			nFonts = stbtt_GetNumberOfFonts(m_pData);
			if (nFonts <= 0)
			{
				Free();
				return kLoad_NotAFont;
			}
			nFontStart = stbtt_GetFontOffsetForIndex(m_pData, 0);
			for (i = 0; i < nFonts; i++)
			{
				int nStart = stbtt_GetFontOffsetForIndex(m_pData, i);
				if (nStart >= 0 && VitaFontHasName(m_pData, nStart, pszFace))
				{
					nFontStart = nStart;
					bFaceFound = true;
					break;
				}
			}
			if (nFontStart < 0 || !stbtt_InitFont(&m_Info, m_pData, nFontStart))
			{
				Free();
				return kLoad_NotAFont;
			}

			nOS2 = stbtt__find_table(m_pData, nFontStart, "OS/2");
			if (nOS2)
			{
				nAvgWidth   = ttSHORT(m_pData + nOS2 + 2);
				nWinAscent  = ttUSHORT(m_pData + nOS2 + 74);
				nWinDescent = ttUSHORT(m_pData + nOS2 + 76);
			}
			else
			{
				int nAscent, nDescent, nLineGap;
				stbtt_GetFontVMetrics(&m_Info, &nAscent, &nDescent, &nLineGap);
				nWinAscent  = nAscent;
				nWinDescent = -nDescent;
				nAvgWidth   = 0;
			}
			if (nWinAscent + nWinDescent <= 0)
			{
				Free();
				return kLoad_NotAFont;
			}

			m_fScale        = (float)nHeight / (float)(nWinAscent + nWinDescent);
			m_nAscent       = (int)floor(nWinAscent * m_fScale + 0.5f);
			m_nDescent      = nHeight - m_nAscent;
			m_nAveCharWidth = (int)floor(nAvgWidth * m_fScale + 0.5f);
			return kLoad_Ok;
		}

		void Free()
		{
			if (m_pData)
			{
				free(m_pData);
				m_pData = NULL;
			}
			memset(&m_Info, 0, sizeof(m_Info));
			m_fScale = 0.0f;
		}

		bool IsLoaded() const { return m_pData != NULL; }

		// GetTextMetrics: the fields the font code reads, the rest as GDI
		// fills them for a normal-weight ANSI TrueType font
		void GetTextMetric(TEXTMETRICA& tm) const
		{
			memset(&tm, 0, sizeof(tm));
			tm.tmAscent         = m_nAscent;
			tm.tmDescent        = m_nDescent;
			tm.tmHeight         = m_nAscent + m_nDescent;
			tm.tmAveCharWidth   = m_nAveCharWidth;
			tm.tmWeight         = 400;			// FW_NORMAL
			tm.tmFirstChar      = 0x20;
			tm.tmLastChar       = 0xFF;
			tm.tmDefaultChar    = 0x1F;
			tm.tmBreakChar      = 0x20;
			tm.tmPitchAndFamily = 0x06;			// TMPF_VECTOR | TMPF_TRUETYPE
			tm.tmCharSet        = 0;			// ANSI_CHARSET
		}

		// GetGlyphOutline(GGO_METRICS) with the identity matrix
		void GetGlyphMetrics(unsigned char c, GLYPHMETRICS& gm) const
		{
			int nGlyph = GlyphIndex(c);
			int x0, y0, x1, y1, nAdvance, nLsb;

			stbtt_GetGlyphBitmapBox(&m_Info, nGlyph, m_fScale, m_fScale, &x0, &y0, &x1, &y1);
			stbtt_GetGlyphHMetrics(&m_Info, nGlyph, &nAdvance, &nLsb);
			memset(&gm, 0, sizeof(gm));
			if (x1 <= x0 || y1 <= y0)
			{
				gm.gmBlackBoxX = 1;
				gm.gmBlackBoxY = 1;
			}
			else
			{
				gm.gmBlackBoxX       = x1 - x0;
				gm.gmBlackBoxY       = y1 - y0;
				gm.gmptGlyphOrigin.x = x0;
				gm.gmptGlyphOrigin.y = -y0;
			}
			gm.gmCellIncX = (short)floor(nAdvance * m_fScale + 0.5f);
			gm.gmCellIncY = 0;
		}

		// The advance of one character, as GetTextExtentPoint32 gives the
		// width of a one-character string
		int GetCharAdvance(unsigned char c) const
		{
			int nAdvance, nLsb;
			stbtt_GetGlyphHMetrics(&m_Info, GlyphIndex(c), &nAdvance, &nLsb);
			return (int)floor(nAdvance * m_fScale + 0.5f);
		}

		// TextOut of one character, white on black with a transparent
		// background, into a top-down 24-bit bitmap: (x, y) is the top left
		// corner of the character's cell (TA_TOP | TA_LEFT), so the baseline
		// is tmAscent below it. Clipped to the bitmap.
		void DrawChar24(unsigned char c, int x, int y, unsigned char* pBits, int nWidth, int nHeight, int nPitch) const
		{
			int nGlyph = GlyphIndex(c);
			int x0, y0, x1, y1, nW, nH, nLeft, nTop, i, j;
			unsigned char* pCoverage;

			stbtt_GetGlyphBitmapBox(&m_Info, nGlyph, m_fScale, m_fScale, &x0, &y0, &x1, &y1);
			nW = x1 - x0;
			nH = y1 - y0;
			if (nW <= 0 || nH <= 0)
				return;
			pCoverage = (unsigned char*)malloc(nW * nH);
			if (!pCoverage)
				return;
			stbtt_MakeGlyphBitmap(&m_Info, pCoverage, nW, nH, nW, m_fScale, m_fScale, nGlyph);

			nLeft = x + x0;
			nTop  = y + m_nAscent + y0;
			for (j = 0; j < nH; j++)
			{
				int nY = nTop + j;
				if (nY < 0 || nY >= nHeight)
					continue;
				for (i = 0; i < nW; i++)
				{
					int nX = nLeft + i;
					unsigned char* pPixel;
					int nCov, nOld, nNew;
					if (nX < 0 || nX >= nWidth)
						continue;
					pPixel = pBits + nY * nPitch + nX * 3;
					nCov = pCoverage[j * nW + i];
					nOld = pPixel[0];
					nNew = nCov + (nOld * (255 - nCov) + 127) / 255;	// white over what is there
					pPixel[0] = pPixel[1] = pPixel[2] = (unsigned char)nNew;
				}
			}
			free(pCoverage);
		}

	private:

		VitaTrueTypeFace(const VitaTrueTypeFace&);
		VitaTrueTypeFace& operator=(const VitaTrueTypeFace&);

		int GlyphIndex(unsigned char c) const
		{
			int nCodepoint = c;
			if (c >= 0x80 && c <= 0x9F && s_aVitaCp1252High[c - 0x80])
				nCodepoint = s_aVitaCp1252High[c - 0x80];
			return stbtt_FindGlyphIndex(&m_Info, nCodepoint);
		}

		unsigned char*	m_pData;		// the font file; m_Info points into it
		stbtt_fontinfo	m_Info;
		float			m_fScale;		// pixels per font unit
		int				m_nAscent;		// tmAscent
		int				m_nDescent;		// tmDescent
		int				m_nAveCharWidth;
	};
}

#endif // NOLF2_VITA_TRUETYPE_H
