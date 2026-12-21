// ----------------------------------------------------------------------------
// drawprim_null.cpp: ILTDrawPrim for the null renderer (render_null.cpp).
//
// The game draws its HUD and menus through ILTDrawPrim, which the D3D
// renderer registers as CD3DDrawPrim (render_b/src/sys/d3d/d3ddrawprim.cpp).
// Here the same name is registered on render_b's CGenDrawPrim, which keeps
// the state and fills the primitives as on Windows; the calls that would
// reach Direct3D (the block and the drawing) return LT_OK and draw nothing.
// ----------------------------------------------------------------------------

#include "bdefs.h"
#include "iltdrawprim.h"
#include "gendrawprim.h"

class CD3DDrawPrim : public CGenDrawPrim
{
public:
	declare_interface(CD3DDrawPrim);

	virtual LTRESULT BeginDrawPrim() { return LT_OK; }
	virtual LTRESULT EndDrawPrim() { return LT_OK; }
	virtual LTRESULT DrawPrim (LT_POLYGT3 *, const uint32) { return LT_OK; }
	virtual LTRESULT DrawPrim (LT_POLYFT3 *, const uint32) { return LT_OK; }
	virtual LTRESULT DrawPrim (LT_POLYG3 *, const uint32) { return LT_OK; }
	virtual LTRESULT DrawPrim (LT_POLYF3 *, const uint32) { return LT_OK; }
	virtual LTRESULT DrawPrim (LT_POLYGT4 *, const uint32) { return LT_OK; }
	virtual LTRESULT DrawPrim (LT_POLYFT4 *, const uint32) { return LT_OK; }
	virtual LTRESULT DrawPrim (LT_POLYG4 *, const uint32) { return LT_OK; }
	virtual LTRESULT DrawPrim (LT_POLYF4 *, const uint32) { return LT_OK; }
	virtual LTRESULT DrawPrim (LT_LINEGT *, const uint32) { return LT_OK; }
	virtual LTRESULT DrawPrim (LT_LINEFT *, const uint32) { return LT_OK; }
	virtual LTRESULT DrawPrim (LT_LINEG *, const uint32) { return LT_OK; }
	virtual LTRESULT DrawPrim (LT_LINEF *, const uint32) { return LT_OK; }
	virtual LTRESULT DrawPrimPoint (LT_VERTGT *, const uint32) { return LT_OK; }
	virtual LTRESULT DrawPrimPoint (LT_VERTG *, const uint32) { return LT_OK; }
	virtual LTRESULT DrawPrimFan (LT_VERTGT *, const uint32) { return LT_OK; }
	virtual LTRESULT DrawPrimFan (LT_VERTFT *, const uint32, LT_VERTRGBA) { return LT_OK; }
	virtual LTRESULT DrawPrimFan (LT_VERTG *, const uint32) { return LT_OK; }
	virtual LTRESULT DrawPrimFan (LT_VERTF *, const uint32, LT_VERTRGBA) { return LT_OK; }
	virtual LTRESULT DrawPrimStrip (LT_VERTGT *, const uint32) { return LT_OK; }
	virtual LTRESULT DrawPrimStrip (LT_VERTFT *, const uint32, LT_VERTRGBA) { return LT_OK; }
	virtual LTRESULT DrawPrimStrip (LT_VERTG *, const uint32) { return LT_OK; }
	virtual LTRESULT DrawPrimStrip (LT_VERTF *, const uint32, LT_VERTRGBA) { return LT_OK; }
};

// Both registrations of d3ddrawprim.cpp: the game's (Default) and the
// engine's own, which its console, UI controls and debug geometry hold.
define_interface(CD3DDrawPrim, ILTDrawPrim);
instantiate_interface(CD3DDrawPrim, ILTDrawPrim, Internal);
