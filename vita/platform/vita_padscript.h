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
// (capture_FRAME.ppm) at the start; key=N, a Windows key code pressed and
// released at the start (117: F6, the quick save); or con and the rest of the
// line, a command for the game's console ("con god": invulnerable, whatever it
// was, "con ghost 1" and 0: unseen or not; the game's "cheat god" and "cheat
// poltergeist" are switches). # starts a comment. Vita3K on a Mac gives
// black pictures (MoltenVK: no memory mapping, so no surface is copied back):
// look at its window there.
//
//     12.0 0.1 cross
//     15.0 2.0 ly=0 r
//     17.5 0   shot
//     18.0 0   con GetPos
//
// To play a level (vita_padbot.h; the sticks and buttons still do it all):
//     go=X,Z       the left stick walks there, whatever the view
//     look=X,Y,Z   the right stick aims there
//     enemy        the right stick aims at the nearest living character;
//                  enemy=N: only one within N units
//     follow       walks to that character, stops beside it, looks at its
//                  face; follow=N: only within N units. Both take a model's
//                  name after N: enemy=400,Pilot
//     defend=N,NAME  shoots whoever is in sight within N units but NAME;
//                  with nobody in sight, follows NAME
//     weapon=N,AMMO  takes that weapon of the player's, loaded with that
//                  ammunition (their numbers are in the state's line)
//     escort=N,NAME  the same, talks to NAME when it can be talked to, and
//                  is put beside it when it cannot be reached on foot
//     hunt=N,NAME  shoots the nearest NAME within N units, and goes beside
//                  it (SetPos) while it is out of sight; hunt=N,NAME,HIM:
//                  the NAME nearest to HIM
//     state        logs the player's state once a second, and the level's
//                  commands as they run (CommandMgr.cpp)
// A line starting with @ begins a section: the lines after it count their
// time from when it begins, and end when the next one does. The lines before
// the first @ go on, by the title's time. A section begins, after the one
// before it, once
//     @level NAME   that level is being played
//     @near X Z R   the player is within R units
//     @after N      N seconds have passed in the section before
//     @clear R      nobody living is within R units
//     @who NAME X Z R  that model's character is within R units of there
//     @gone NAME    there is no such character
//
// ------------------------------------------------------------------------- //

#ifndef NOLF2_VITA_PADSCRIPT_H
#define NOLF2_VITA_PADSCRIPT_H

#include <psp2/ctrl.h>
#include <psp2/kernel/processmgr.h>
#include <stdio.h>
#include <string.h>
#ifdef __PLAYER_MGR_H__
#include "TargetMgr.h"
#include "GadgetTargetFX.h"
#endif

// The renderer takes a picture when this changes
extern "C" int g_nNolf2Shot;
// Lines done: the engine and the client shell each read the script
extern "C" unsigned char g_aNolf2Script[8192];
// When each section began, and the current one: the client shell decides, the
// engine's reader follows
extern "C" float g_aNolf2Section[160];
extern "C" int g_nNolf2Section;
extern "C" int g_nNolf2Fire;		// vita_padbot.h holds: 1 the right trigger, 2 square
extern "C" int g_nNolf2Trace;
extern "C" void nolf2_log(const char* fmt, ...);

namespace
{
	struct PadScriptLine
	{
		float fStart, fEnd;
		unsigned int nButtons;
		short aAxis[4];			// -1: not named
		unsigned char nRear;	// 1 left, 2 right
		bool bShot;
		int nKey;
		int nSection;
		char nLook;				// vita_padbot.h: 1 a point, 2 a character, 3 following it, 4 defending it, 5 escorting it, 6 hunting it
		bool bGo, bState;
		float aGo[2], aLook[3], fEnemy;
		char aWho[24];
		char aHim[24];
		int nWeapon, nAmmo;			// weapon=: vita_padbot.h, one time
		char aConsole[100];
	};

	PadScriptLine* g_pPadScript = NULL;
	int g_nPadScript = -1;
	char g_aPadSection[160][80];
	int g_nPadSections = 1;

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
		enum { MAX_LINES = 8192 };
		g_pPadScript = new PadScriptLine[MAX_LINES];
		char a[256];
		while (g_nPadScript < MAX_LINES && fgets(a, sizeof(a), f))
		{
			if (char* p = strchr(a, '#'))
				*p = 0;
			if (a[0] == '@')
			{
				if (g_nPadSections < 160)
					snprintf(g_aPadSection[g_nPadSections++], sizeof(g_aPadSection[0]), "%.*s", (int)strcspn(a, "\r\n"), a);
				continue;
			}
			PadScriptLine& l = g_pPadScript[g_nPadScript];
			memset(&l, 0, sizeof(l));
			memset(l.aAxis, -1, sizeof(l.aAxis));
			float fLength;
			int nRead = 0;
			if (sscanf(a, "%f %f%n", &l.fStart, &fLength, &nRead) < 2)
				continue;
			l.fEnd = l.fStart + fLength;
			l.nSection = g_nPadSections - 1;
			const char* pLine = a + nRead + strspn(a + nRead, " \t");
			if (!strncmp(pLine, "con ", 4))
			{
				snprintf(l.aConsole, sizeof(l.aConsole), "%.*s", (int)strcspn(pLine + 4, "\r\n"), pLine + 4);
				g_nPadScript++;
				continue;
			}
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
				if (!strncmp(p, "key=", 4))
					sscanf(p + 4, "%d", &l.nKey);
				if (sscanf(p, "go=%f,%f", &l.aGo[0], &l.aGo[1]) == 2)
					l.bGo = true;
				if (sscanf(p, "look=%f,%f,%f", &l.aLook[0], &l.aLook[1], &l.aLook[2]) == 3)
					l.nLook = 1;
				if (!strncmp(p, "enemy", 5))
				{
					l.nLook = 2;
					l.fEnemy = 1e9f;
					sscanf(p + 5, "=%f,%23s", &l.fEnemy, l.aWho);
				}
				if (!strncmp(p, "follow", 6))
				{
					l.nLook = 3;
					l.fEnemy = 1e9f;
					sscanf(p + 6, "=%f,%23s", &l.fEnemy, l.aWho);
				}
				if (sscanf(p, "defend=%f,%23s", &l.fEnemy, l.aWho) == 2)
					l.nLook = 4;
				if (sscanf(p, "escort=%f,%23s", &l.fEnemy, l.aWho) == 2)
					l.nLook = 5;
				if (sscanf(p, "hunt=%f,%23[^, \t\r\n],%23s", &l.fEnemy, l.aWho, l.aHim) >= 2)
					l.nLook = 6;
				sscanf(p, "weapon=%d,%d", &l.nWeapon, &l.nAmmo);
				if (!strcmp(p, "state"))
					g_nNolf2Trace = l.bState = true;
				if (!strcmp(p, "shot"))
					l.bShot = true;
			}
			g_nPadScript++;
		}
		fclose(f);
	}

#ifdef __PLAYER_MGR_H__	// the client shell's reader (clientpad.cpp)
#include "vita_padbot.h"
#endif

	// Lays the script over the controls; returns the rear halves it touches
	unsigned int PadScript_Apply(SceCtrlData* pCtrl)
	{
		if (g_nPadScript < 0)
			PadScript_Load();
		if (!g_nPadScript)
			return 0;
		const float fTotal = sceKernelGetProcessTimeWide() / 1000000.0f;
#ifdef __PLAYER_MGR_H__
		PadBot_Sections(fTotal);
#endif
		unsigned int nRear = 0;
		unsigned char* const aAxes[4] = { &pCtrl->lx, &pCtrl->ly, &pCtrl->rx, &pCtrl->ry };
		for (int n = 0; n < g_nPadScript; n++)
		{
			PadScriptLine& l = g_pPadScript[n];
			const float fNow = l.nSection ? fTotal - g_aNolf2Section[g_nNolf2Section] : fTotal;
			if ((l.nSection && l.nSection != g_nNolf2Section) || fNow < l.fStart)
				continue;
			if (l.bShot)
			{
				l.bShot = false;
				g_nNolf2Shot = n + 1;	// each module reads the script: the same shot once
			}
			if (l.nKey && !g_aNolf2Script[n])
			{
				g_aNolf2Script[n] = 1;
				nolf2_log("script: %.1f s, key %d", fNow, l.nKey);
				PostMessageA(NULL, WM_KEYDOWN, l.nKey, 1);
				PostMessageA(NULL, WM_KEYUP, l.nKey, 1);
			}
#ifdef __PLAYER_MGR_H__	// the client shell's reader (clientpad.cpp)
			if (l.aConsole[0] && !g_aNolf2Script[n])
			{
				g_aNolf2Script[n] = 1;
				nolf2_log("script: %.1f s, %s", fNow, l.aConsole);
				if (!strcmp(l.aConsole, "god") && g_pCheatMgr)
					g_pCheatMgr->ForceGodMode();
				else if (!strncmp(l.aConsole, "ghost ", 6) && g_pCheatMgr)
					g_pCheatMgr->ForceInvisible(l.aConsole[6] == '1');
				else
					g_pLTClient->RunConsoleString(l.aConsole);
			}
#endif
			if (fNow >= l.fEnd)
				continue;
			pCtrl->buttons |= l.nButtons;
			nRear |= l.nRear;
			for (int i = 0; i < 4; i++)
				if (l.aAxis[i] >= 0)
					*aAxes[i] = (unsigned char)l.aAxis[i];
#ifdef __PLAYER_MGR_H__
			PadBot_Line(l, pCtrl, fTotal);
#endif
		}
		if (g_nNolf2Fire & 1)
			pCtrl->buttons |= SCE_CTRL_RTRIGGER;
		if (g_nNolf2Fire & 2)
			pCtrl->buttons |= SCE_CTRL_SQUARE;
		return nRear;
	}
}

#endif // NOLF2_VITA_PADSCRIPT_H
