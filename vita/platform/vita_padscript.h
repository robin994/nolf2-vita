// ------------------------------------------------------------------------- //
//
// Vita: a test's controls, off unless the data folder has input.txt
// (tools/vita3k_run.py --input). Included by vita_padread.h, which lays the
// script over what the hardware reports, so everything after the reading is
// the game's own.
//
// Each line: start and length in seconds (from the title's start), then what
// is held: the names below, lx ly rx ry with a value 0..255 (128 centre, up
// and left 0), rearleft and rearright, or "shot", which saves the picture
// (capture_FRAME.ppm) at the start. # starts a comment. Vita3K on a Mac gives
// black pictures (MoltenVK: no memory mapping, so no surface is copied back):
// look at its window there.
//
//     12.0 0.1 cross
//     15.0 2.0 ly=0 r
//     17.5 0   shot
//
// ------------------------------------------------------------------------- //

#ifndef NOLF2_VITA_PADSCRIPT_H
#define NOLF2_VITA_PADSCRIPT_H

#include <psp2/ctrl.h>
#include <psp2/kernel/processmgr.h>
#include <stdio.h>
#include <string.h>

// The renderer takes a picture when this changes
extern "C" int g_nNolf2Shot;

namespace
{
	struct PadScriptLine
	{
		float fStart, fEnd;
		unsigned int nButtons;
		short aAxis[4];			// -1: not named
		unsigned char nRear;	// 1 left, 2 right
		bool bShot;
	};

	PadScriptLine* g_pPadScript = NULL;
	int g_nPadScript = -1;

	void PadScript_Load()
	{
		static const struct { const char* s; unsigned int n; } s_aNames[] =
		{
			{ "up", SCE_CTRL_UP }, { "down", SCE_CTRL_DOWN }, { "left", SCE_CTRL_LEFT }, { "right", SCE_CTRL_RIGHT },
			{ "start", SCE_CTRL_START }, { "select", SCE_CTRL_SELECT },
			{ "l", SCE_CTRL_LTRIGGER }, { "r", SCE_CTRL_RTRIGGER },
			{ "cross", SCE_CTRL_CROSS }, { "circle", SCE_CTRL_CIRCLE },
			{ "square", SCE_CTRL_SQUARE }, { "triangle", SCE_CTRL_TRIANGLE },
		};
		static const char* const s_aAxes[4] = { "lx=", "ly=", "rx=", "ry=" };
		g_nPadScript = 0;
		FILE* f = fopen("input.txt", "r");
		if (!f)
			return;
		enum { MAX_LINES = 512 };
		g_pPadScript = new PadScriptLine[MAX_LINES];
		char a[256];
		while (g_nPadScript < MAX_LINES && fgets(a, sizeof(a), f))
		{
			if (char* p = strchr(a, '#'))
				*p = 0;
			PadScriptLine& l = g_pPadScript[g_nPadScript];
			memset(&l, 0, sizeof(l));
			memset(l.aAxis, -1, sizeof(l.aAxis));
			float fLength;
			int nRead = 0;
			if (sscanf(a, "%f %f%n", &l.fStart, &fLength, &nRead) < 2)
				continue;
			l.fEnd = l.fStart + fLength;
			for (char* p = strtok(a + nRead, " \t\r\n"); p; p = strtok(NULL, " \t\r\n"))
			{
				for (unsigned int i = 0; i < sizeof(s_aNames) / sizeof(s_aNames[0]); i++)
					if (!strcmp(p, s_aNames[i].s))
						l.nButtons |= s_aNames[i].n;
				for (int i = 0; i < 4; i++)
				{
					int n;
					if (!strncmp(p, s_aAxes[i], 3) && sscanf(p + 3, "%d", &n) == 1)
						l.aAxis[i] = (short)n;
				}
				if (!strcmp(p, "rearleft"))
					l.nRear |= 1;
				if (!strcmp(p, "rearright"))
					l.nRear |= 2;
				if (!strcmp(p, "shot"))
					l.bShot = true;
			}
			g_nPadScript++;
		}
		fclose(f);
	}

	// Lays the script over the controls; returns the rear halves it touches
	unsigned int PadScript_Apply(SceCtrlData* pCtrl)
	{
		if (g_nPadScript < 0)
			PadScript_Load();
		if (!g_nPadScript)
			return 0;
		const float fNow = sceKernelGetProcessTimeWide() / 1000000.0f;
		unsigned int nRear = 0;
		unsigned char* const aAxes[4] = { &pCtrl->lx, &pCtrl->ly, &pCtrl->rx, &pCtrl->ry };
		for (int n = 0; n < g_nPadScript; n++)
		{
			PadScriptLine& l = g_pPadScript[n];
			if (fNow < l.fStart)
				continue;
			if (l.bShot)
			{
				l.bShot = false;
				g_nNolf2Shot = n + 1;	// each module reads the script: the same shot once
			}
			if (fNow >= l.fEnd)
				continue;
			pCtrl->buttons |= l.nButtons;
			nRear |= l.nRear;
			for (int i = 0; i < 4; i++)
				if (l.aAxis[i] >= 0)
					*aAxes[i] = (unsigned char)l.aAxis[i];
		}
		return nRear;
	}
}

#endif // NOLF2_VITA_PADSCRIPT_H
