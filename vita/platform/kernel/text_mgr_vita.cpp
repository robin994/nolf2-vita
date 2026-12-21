// The engine's GDI text API (ILTClient::CreateFont, CreateSurfaceFromString,
// DrawStringToSurface...), in place of sys/win/text_mgr.cpp, which draws
// with GDI into a DIB. NOLF2 draws all its text with the font manager
// (ILTFontManager, vector fonts on stb_truetype, vita_truetype.h); the one
// user of this API is the engine's debug graphs (debuggraphmgr.cpp), for
// their labels. On the Vita no GDI font is made: CreateFont fails as
// Windows' fails for a font it cannot make, and the graphs draw without
// labels, the path debuggraphmgr already has.

#include "bdefs.h"
#include "iltclient.h"
#include "text_mgr.h"

static ILTClient* ilt_client;
define_holder(ILTClient, ilt_client);

static HLTFONT tmgr_CreateFont(const char* pFontName, int, int, bool, bool, bool)
{
	static bool s_bTold = false;
	if (!s_bTold)
	{
		s_bTold = true;
		dsi_ConsolePrint("CreateFont: no GDI fonts on the Vita (%s)", pFontName ? pFontName : "");
	}
	return LTNULL;
}

static void tmgr_DeleteFont(HLTFONT)
{
}

static LTRESULT tmgr_SetFontExtraSpace(HLTFONT, int)
{
	return LT_INVALIDPARAMS;
}

static LTRESULT tmgr_GetFontExtraSpace(HLTFONT, int& pixels)
{
	pixels = 0;
	return LT_INVALIDPARAMS;
}

static void tmgr_GetStringDimensions(HLTFONT, HSTRING, int* sizeX, int* sizeY)
{
	if (sizeX)
		*sizeX = 0;
	if (sizeY)
		*sizeY = 0;
}

static void tmgr_DrawStringToSurface(HSURFACE, HLTFONT, HSTRING, LTRect*, HLTCOLOR, HLTCOLOR)
{
}

static HSURFACE tmgr_CreateSurfaceFromString(HLTFONT, HSTRING, HLTCOLOR, HLTCOLOR, int, int)
{
	return LTNULL;
}

void tmgr_Init()
{
	ilt_client->CreateFont = tmgr_CreateFont;
	ilt_client->DeleteFont = tmgr_DeleteFont;
	ilt_client->SetFontExtraSpace = tmgr_SetFontExtraSpace;
	ilt_client->GetFontExtraSpace = tmgr_GetFontExtraSpace;
	ilt_client->GetStringDimensions = tmgr_GetStringDimensions;
	ilt_client->DrawStringToSurface = tmgr_DrawStringToSurface;
	ilt_client->CreateSurfaceFromString = tmgr_CreateSurfaceFromString;
}

void tmgr_Term()
{
}
