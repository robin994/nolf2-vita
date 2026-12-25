// ------------------------------------------------------------------------- //
//
// Vita: the modern build's pad reader (src/modern/xinput/padread.h) on the
// Vita's own controls, included by padread.h in place of its XInput reader.
// The interface is the same three functions, in the including module's
// anonymous namespace as there, and the state is XInput's (PadState, the
// PAD_* bits, the sticks -32768..32767 with y up positive, the triggers
// 0..255), so gamepad_device.h and clientpad.cpp read it unchanged.
//
// The controls are always there: no DLL to load, no slot to look for, no
// scan thread.
//
//   Vita                 XInput
//   cross circle         A B
//   square triangle      X Y
//   L R                  left and right trigger, fully pressed: the default
//                        layout's zoom and fire (clientpad.cpp, s_PadDefaults).
//                        A PlayStation TV controller's L2/R2 report the same
//                        bits (SCE_CTRL_LTRIGGER/RTRIGGER)
//   rear touch, left and left and right shoulder (bumper): the default
//   right half           layout's previous and next weapon. A PlayStation TV
//                        controller's L1/R1 too
//   start select         START BACK
//   d-pad                d-pad
//   left, right stick
//   L3 R3                the stick clicks (a PlayStation TV controller only;
//                        their defaults, run and centre view, the stick does
//                        already: past three-quarters it runs)
//
// The triggers are digital on the Vita: 0 or 255, so the trigger axes read
// 0 or 1000. This is a fidelity choice of the control scheme, recorded in
// docs/PORT_PLAN.md (F2, input).
//
// ------------------------------------------------------------------------- //

#ifndef NOLF2_VITA_PADREAD_H
#define NOLF2_VITA_PADREAD_H

#include <psp2/ctrl.h>
#include <psp2/touch.h>
#include "vita_padscript.h"

namespace
{
	// Vita stick axis 0..255 (128 centre, y down) to XInput's -32768..32767
	inline SHORT PadRead_VitaAxis(unsigned char v, bool bFlip)
	{
		int n = ((int)v - 128) * 256;
		if (bFlip)
			n = -n - 1;
		if (n > 32767)
			n = 32767;
		if (n < -32768)
			n = -32768;
		return (SHORT)n;
	}

	// The controls exist; the first call sets the analog sampling mode.
	bool PadRead_Available()
	{
		static bool s_bInit = false;
		if (!s_bInit)
		{
			sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG_WIDE);
			sceTouchSetSamplingState(SCE_TOUCH_PORT_BACK, SCE_TOUCH_SAMPLING_STATE_START);
			s_bInit = true;
		}
		return true;
	}

	// The console stops a game nobody touches: after the user's few minutes the
	// screen goes dark and the game stands still, in the middle of a loading
	// too. That is right in a pause; not in a scene, which has no use for the
	// controls, nor while a script plays (vita_padscript.h)
	void PadRead_Awake()
	{
		static uint64_t s_nLast;
		const uint64_t nNow = sceKernelGetProcessTimeWide();
		if (nNow - s_nLast < 1000000)
			return;
		bool bAwake = g_nPadScript > 0;
#ifdef __PLAYER_MGR_H__	// the client shell's reader (clientpad.cpp)
		bAwake |= g_pPlayerMgr && g_pPlayerMgr->IsUsingExternalCamera() && g_pInterfaceMgr
			&& g_pInterfaceMgr->GetGameState() == GS_PLAYING;
#endif
		if (bAwake)
			sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DEFAULT);
		s_nLast = nNow;
	}

	// This frame's state of the controls.
	bool PadRead_State(PadState* pPad)
	{
		static const struct { unsigned int vita; WORD pad; } s_aMap[] =
		{
			{ SCE_CTRL_UP,       PAD_DPAD_UP },
			{ SCE_CTRL_DOWN,     PAD_DPAD_DOWN },
			{ SCE_CTRL_LEFT,     PAD_DPAD_LEFT },
			{ SCE_CTRL_RIGHT,    PAD_DPAD_RIGHT },
			{ SCE_CTRL_START,    PAD_START },
			{ SCE_CTRL_SELECT,   PAD_BACK },
			{ SCE_CTRL_L3,       PAD_LEFT_THUMB },
			{ SCE_CTRL_R3,       PAD_RIGHT_THUMB },
			{ SCE_CTRL_L1,       PAD_LEFT_SHOULDER },
			{ SCE_CTRL_R1,       PAD_RIGHT_SHOULDER },
			{ SCE_CTRL_CROSS,    PAD_A },
			{ SCE_CTRL_CIRCLE,   PAD_B },
			{ SCE_CTRL_SQUARE,   PAD_X },
			{ SCE_CTRL_TRIANGLE, PAD_Y },
		};
		SceCtrlData ctrl;
		unsigned int i;

		memset(pPad, 0, sizeof(*pPad));
		PadRead_Available();

		memset(&ctrl, 0, sizeof(ctrl));
		if (sceCtrlPeekBufferPositiveExt2(0, &ctrl, 1) < 0)
			return false;
		const unsigned int nRear = PadScript_Apply(&ctrl);
		PadRead_Awake();
		if (nRear & 1)
			pPad->wButtons |= PAD_LEFT_SHOULDER;
		if (nRear & 2)
			pPad->wButtons |= PAD_RIGHT_SHOULDER;

		for (i = 0; i < sizeof(s_aMap) / sizeof(s_aMap[0]); i++)
		{
			if (ctrl.buttons & s_aMap[i].vita)
				pPad->wButtons |= s_aMap[i].pad;
		}
		// L and R: the triggers, all or nothing
		if (ctrl.buttons & SCE_CTRL_LTRIGGER)
			pPad->bLeftTrigger = 255;
		if (ctrl.buttons & SCE_CTRL_RTRIGGER)
			pPad->bRightTrigger = 255;

		// The rear touch pad's halves: the shoulders (the panel reports x
		// 0..1919)
		SceTouchData touch;
		memset(&touch, 0, sizeof(touch));
		if (sceTouchPeek(SCE_TOUCH_PORT_BACK, &touch, 1) >= 0)
		{
			for (i = 0; i < touch.reportNum && i < SCE_TOUCH_MAX_REPORT; i++)
				pPad->wButtons |= (touch.report[i].x < 960) ? PAD_LEFT_SHOULDER : PAD_RIGHT_SHOULDER;
		}

		pPad->sThumbLX = PadRead_VitaAxis(ctrl.lx, false);
		pPad->sThumbLY = PadRead_VitaAxis(ctrl.ly, true);
		pPad->sThumbRX = PadRead_VitaAxis(ctrl.rx, false);
		pPad->sThumbRY = PadRead_VitaAxis(ctrl.ry, true);
		return true;
	}

	// Nothing to stop: there is no scan thread.
	void PadRead_Term()
	{
	}
}

#endif // NOLF2_VITA_PADREAD_H
