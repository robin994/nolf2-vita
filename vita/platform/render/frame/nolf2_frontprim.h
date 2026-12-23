/*
 * nolf2_frontprim.h: ILTDrawPrim recorded. Included by d3ddrawprim.cpp after
 * its class, whose place it takes in the interface database: a call on the
 * game's thread goes into the packet with its vertices, any other is the
 * class's own.
 */
#ifndef NOLF2_FRONTPRIM_H
#define NOLF2_FRONTPRIM_H

#include "nolf2_frame.h"

#include <map>

class CNolf2FrontPrim : public CD3DDrawPrim
{
public:
	declare_interface(CNolf2FrontPrim);

	CNolf2FrontPrim() : m_hCamera(NULL), m_nBlocks(0) {}

	virtual LTRESULT BeginDrawPrim()
	{
		if (!nolf2_frame_recording())
			return CD3DDrawPrim::BeginDrawPrim();
		SendCamera();
		++m_nBlocks;
		Nolf2Record([this] { CD3DDrawPrim::BeginDrawPrim(); });
		return LT_OK;
	}
	virtual LTRESULT EndDrawPrim()
	{
		if (!nolf2_frame_recording())
			return CD3DDrawPrim::EndDrawPrim();
		if (!m_nBlocks)
			return LT_ERROR;
		--m_nBlocks;
		Nolf2Record([this] { CD3DDrawPrim::EndDrawPrim(); });
		return LT_OK;
	}

	// The backend gets a camera of its own for each of the game's, moved to
	// where the game's is when something is drawn with it
	virtual LTRESULT SetCamera(const HOBJECT hCamera)
	{
		if (!nolf2_frame_recording())
			return CD3DDrawPrim::SetCamera(hCamera);
		m_hCamera = hCamera;
		if (hCamera)
			SendCamera();
		else
			Nolf2Record([this] { CD3DDrawPrim::SetCamera((HOBJECT)NULL); });
		return LT_OK;
	}

	virtual LTRESULT SetTexture(const HTEXTURE hTexture)
	{
		if (!nolf2_frame_recording())
			return CD3DDrawPrim::SetTexture(hTexture);
		// The backend does not load
		if (hTexture && !((SharedTexture*)hTexture)->m_pRenderData)
			r_GetRenderStruct()->BindTexture((SharedTexture*)hTexture, false);
		Nolf2Record([this, hTexture] { CD3DDrawPrim::SetTexture(hTexture); });
		return LT_OK;
	}

#define NOLF2_STATE(Name, T) \
	virtual LTRESULT Name(T Value) \
	{ \
		if (!nolf2_frame_recording()) \
			return CD3DDrawPrim::Name(Value); \
		Nolf2Record([this, Value] { CD3DDrawPrim::Name(Value); }); \
		return LT_OK; \
	}
	NOLF2_STATE(SetTransformType, const ELTTransformType)
	NOLF2_STATE(SetColorOp, const ELTColorOp)
	NOLF2_STATE(SetAlphaBlendMode, const ELTBlendMode)
	NOLF2_STATE(SetZBufferMode, const ELTZBufferMode)
	NOLF2_STATE(SetAlphaTestMode, const ELTTestMode)
	NOLF2_STATE(SetClipMode, const ELTClipMode)
	NOLF2_STATE(SetFillMode, ELTDPFillMode)
	NOLF2_STATE(SetCullMode, ELTDPCullMode)
	NOLF2_STATE(SetReallyClose, bool)
#undef NOLF2_STATE

#define NOLF2_DRAW(Name, T) \
	virtual LTRESULT Name(T* p, const uint32 n) \
	{ \
		if (!nolf2_frame_recording()) \
			return CD3DDrawPrim::Name(p, n); \
		BeforeDraw(); \
		T* pCopy = Nolf2FrameCopy(p, n); \
		Nolf2Record([this, pCopy, n] { CD3DDrawPrim::Name(pCopy, n); }); \
		return LT_OK; \
	}
#define NOLF2_DRAW_FLAT(Name, T) \
	virtual LTRESULT Name(T* p, const uint32 n, LT_VERTRGBA rgba) \
	{ \
		if (!nolf2_frame_recording()) \
			return CD3DDrawPrim::Name(p, n, rgba); \
		BeforeDraw(); \
		T* pCopy = Nolf2FrameCopy(p, n); \
		LT_VERTRGBA* pColor = Nolf2FrameCopy(&rgba, 1); \
		Nolf2Record([this, pCopy, n, pColor] { CD3DDrawPrim::Name(pCopy, n, *pColor); }); \
		return LT_OK; \
	}
	NOLF2_DRAW(DrawPrim, LT_POLYGT3) NOLF2_DRAW(DrawPrim, LT_POLYFT3) NOLF2_DRAW(DrawPrim, LT_POLYG3) NOLF2_DRAW(DrawPrim, LT_POLYF3)
	NOLF2_DRAW(DrawPrim, LT_POLYGT4) NOLF2_DRAW(DrawPrim, LT_POLYFT4) NOLF2_DRAW(DrawPrim, LT_POLYG4) NOLF2_DRAW(DrawPrim, LT_POLYF4)
	NOLF2_DRAW(DrawPrim, LT_LINEGT) NOLF2_DRAW(DrawPrim, LT_LINEFT) NOLF2_DRAW(DrawPrim, LT_LINEG) NOLF2_DRAW(DrawPrim, LT_LINEF)
	NOLF2_DRAW(DrawPrimPoint, LT_VERTGT) NOLF2_DRAW(DrawPrimPoint, LT_VERTG)
	NOLF2_DRAW(DrawPrimFan, LT_VERTGT) NOLF2_DRAW(DrawPrimFan, LT_VERTG)
	NOLF2_DRAW(DrawPrimStrip, LT_VERTGT) NOLF2_DRAW(DrawPrimStrip, LT_VERTG)
	NOLF2_DRAW_FLAT(DrawPrimFan, LT_VERTFT) NOLF2_DRAW_FLAT(DrawPrimFan, LT_VERTF)
	NOLF2_DRAW_FLAT(DrawPrimStrip, LT_VERTFT) NOLF2_DRAW_FLAT(DrawPrimStrip, LT_VERTF)
#undef NOLF2_DRAW
#undef NOLF2_DRAW_FLAT

private:
	struct View
	{
		LTVector vPos;
		LTRotation rRot;
		int aRect[4];
	};

	void BeforeDraw()
	{
		if (!m_nBlocks)
			SendCamera();
	}

	void SendCamera()
	{
		if (!m_hCamera)
			return;
		const CameraInstance* pCamera = (CameraInstance*)m_hCamera;
		View* pView = (View*)nolf2_frame_alloc(sizeof(View));
		pView->vPos = pCamera->m_Pos;
		pView->rRot = pCamera->m_Rotation;
		pView->aRect[0] = pCamera->m_Left;
		pView->aRect[1] = pCamera->m_Top;
		pView->aRect[2] = pCamera->m_Right;
		pView->aRect[3] = pCamera->m_Bottom;
		const HOBJECT hCamera = m_hCamera;
		Nolf2Record([this, hCamera, pView]
		{
			CameraInstance*& p = Cameras()[hCamera];
			if (!p)
			{
				p = new CameraInstance;
				p->m_ObjectType = OT_CAMERA;
			}
			p->m_Pos = pView->vPos;
			p->m_Rotation = pView->rRot;
			p->m_Left = pView->aRect[0];
			p->m_Top = pView->aRect[1];
			p->m_Right = pView->aRect[2];
			p->m_Bottom = pView->aRect[3];
			CD3DDrawPrim::SetCamera((HOBJECT)p);
		});
	}

	// A handful: the interface's, the player's, the loading screen's
	static std::map<HOBJECT, CameraInstance*>& Cameras()
	{
		static std::map<HOBJECT, CameraInstance*> s_Cameras;
		return s_Cameras;
	}

	HOBJECT m_hCamera;		// the frontend's
	uint32 m_nBlocks;
};

#endif /* NOLF2_FRONTPRIM_H */
