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
//   L1 R1                a PlayStation TV controller's: the d-pad's left and
//                        right, the previous and next weapon. The rear touch
//                        pad is not used: hands holding the console rest on it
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
#include <psp2/kernel/sysmem.h>
#include "vita_padscript.h"

extern "C" void nolf2_remote_log(const char* p, size_t n) __attribute__((weak));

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
			// the Ext readers have a mode of their own: without it the sticks
			// may stay at their centre, the buttons working
			const int nMode = sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG_WIDE);
			const int nExt = sceCtrlSetSamplingModeExt(SCE_CTRL_MODE_ANALOG_WIDE);
			nolf2_log("pad: sampling mode was %d, the extended one %d", nMode, nExt);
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

	// The diagnostics' build (platform/remote.cpp, NOLF2_REMOTE): what the controls themselves say, before a
	// script's lines, by this reader and by the extended one
	void PadRead_Log(const SceCtrlData& c)
	{
		static uint64_t s_nLast;
		static unsigned int s_nButtons;
		const uint64_t nNow = sceKernelGetProcessTimeWide();
		SceCtrlData p;
		memset(&p, 0, sizeof(p));
		sceCtrlPeekBufferPositiveExt2(0, &p, 1);
		const bool bMoved = abs(c.lx - 128) > 30 || abs(c.ly - 128) > 30 || abs(c.rx - 128) > 30 || abs(c.ry - 128) > 30
			|| abs(p.lx - 128) > 30 || abs(p.ly - 128) > 30 || abs(p.rx - 128) > 30 || abs(p.ry - 128) > 30;
		if (c.buttons == s_nButtons && (!bMoved || nNow - s_nLast < 500000))
			return;
		s_nButtons = c.buttons;
		s_nLast = nNow;
		nolf2_log("pad: buttons %08x sticks %d %d, %d %d; extended %08x %d %d, %d %d", (unsigned)c.buttons, c.lx, c.ly, c.rx, c.ry,
			(unsigned)p.buttons, p.lx, p.ly, p.rx, p.ry);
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
			{ SCE_CTRL_L1,       PAD_DPAD_LEFT },
			{ SCE_CTRL_R1,       PAD_DPAD_RIGHT },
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
		// The console's own L and R are LTRIGGER and RTRIGGER by the plain
		// reader; the Ext2 one, which a PlayStation TV controller's L2/R2 and
		// stick clicks need, calls them L1 and R1 (seen on the console: they
		// changed the weapon instead of zooming and firing)
		static const bool s_bVita = sceKernelGetModelForCDialog() != SCE_KERNEL_MODEL_VITATV;
		if ((s_bVita ? sceCtrlPeekBufferPositive(0, &ctrl, 1) : sceCtrlPeekBufferPositiveExt2(0, &ctrl, 1)) < 0)
			return false;
		if (nolf2_remote_log)
			PadRead_Log(ctrl);
		const unsigned int nRear = PadScript_Apply(&ctrl);
		PadRead_Awake();
		if (nRear & 1)
			pPad->wButtons |= PAD_DPAD_LEFT;
		if (nRear & 2)
			pPad->wButtons |= PAD_DPAD_RIGHT;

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
