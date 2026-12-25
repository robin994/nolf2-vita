// The eboot's entry point: what the launcher and Lithtech.exe do on Windows.
//
// On Windows the player starts the launcher (src/Game/Launcher upstream,
// LauncherDlg.cpp), which changes into the game's folder, builds a command
// line and starts Lithtech.exe with it; the engine's WinMain
// (sys/win/client.cpp) reads it. Here main does the launcher's part and calls
// WinMain in the same process.
//
// The command line is the modern launcher's for a direct start ("Play",
// single player, no detail dialog: MODERN.md M-L6/M-L8) on a fresh install,
// in the same order:
//   -windowtitle, the user's archives in Resources\, the game's archives
//   (FindRezFiles), custom, the patches, the map packs, nolf2src.rez or
//   the retail Update_v1x3.rez when present, custom last, +multiplayer 0,
//   the advanced options' defaults, and the display (the Vita's one mode,
//   full screen).

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <string>
#include <vector>
#include <algorithm>
#include <sys/stat.h>
#include <dirent.h>
#include <malloc.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/power.h>

#include "nolf2_job.h"
#include "vita_path.h"

extern "C" int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpszCmdParam, int nCmdShow);
extern "C" int _newlib_heap_size_user;
#ifdef NOLF2_SAMPLER
void nolf2_start_sampler(const char* pCommandLine);	// sampler.cpp
#endif
extern "C" void nolf2_log(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
extern "C" void nolf2_log_flush(void);

namespace
{
	// The rez base and the window title (the launcher's m_csRezBase and
	// IDS_GAME_NAME).
	const char* const kRezBase = "Game";
	const char* const kGameName = "No One Lives Forever 2";
	// The launcher's DIR_RESOURCES.
	const char* const kResourcesDir = "Resources";

	bool IsFile(const char* pPath)
	{
		struct stat st;
		return stat(pPath, &st) == 0 && S_ISREG(st.st_mode);
	}

	bool IsDir(const char* pPath)
	{
		struct stat st;
		return stat(pPath, &st) == 0 && S_ISDIR(st.st_mode);
	}

	// GetFileAttributes(...) != 0xFFFFFFFF: a file or a folder.
	bool Exists(const char* pPath)
	{
		struct stat st;
		return stat(pPath, &st) == 0;
	}

	bool EndsWithRez(const std::string& sName)
	{
		return sName.size() > 4 && strcasecmp(sName.c_str() + sName.size() - 4, ".rez") == 0;
	}

	bool LessNoCase(const std::string& a, const std::string& b)
	{
		return strcasecmp(a.c_str(), b.c_str()) < 0;
	}

	// The .rez files of Resources\, in NTFS's order (by name, case ignored).
	std::vector<std::string> ResourceRezFiles()
	{
		std::vector<std::string> aFiles;
		DIR* pDir = opendir(kResourcesDir);
		if (!pDir)
			return aFiles;
		while (struct dirent* pEntry = readdir(pDir))
		{
			std::string sName = pEntry->d_name;
			if (sName == "." || sName == ".." || !EndsWithRez(sName))
				continue;
			std::string sPath = std::string(kResourcesDir) + "\\" + sName;
			if (IsFile(sPath.c_str()))
				aFiles.push_back(sName);
		}
		closedir(pDir);
		std::sort(aFiles.begin(), aFiles.end(), LessNoCase);
		return aFiles;
	}

	bool EndsWith(const std::string& s, const char* pSuffix)
	{
		size_t n = strlen(pSuffix);
		return s.size() >= n && s.compare(s.size() - n, n, pSuffix) == 0;
	}

	// The launcher's OnPlay command line (LauncherDlg.cpp). Returns false
	// where the launcher stops with IDS_CANTFINDREZFILE.
	bool BuildCommandLine(std::string& sCmd)
	{
		// FindRezFiles: <base>.rez or a <base> folder; sound.rez or a sound
		// folder.
		std::string sGameRez = std::string(kRezBase) + ".rez";
		if (!IsFile(sGameRez.c_str()))
			sGameRez = IsDir(kRezBase) ? kRezBase : "";
		std::string sSoundRez = IsFile("sound.rez") ? "sound.rez" : (IsDir("sound") ? "sound" : "");
		if (sGameRez.empty())
		{
			nolf2_log("main: no %s.rez nor %s folder in %s", kRezBase, kRezBase, nolf2_cwd());
			return false;
		}

		sCmd += " -windowtitle \"";
		sCmd += kGameName;
		sCmd += "\"";

		std::vector<std::string> aResources = ResourceRezFiles();
		for (size_t i = 0; i < aResources.size(); ++i)
		{
			sCmd += " -rez ";
			sCmd += kResourcesDir;
			sCmd += "\\";
			sCmd += aResources[i];
		}

		sCmd += " -rez " + sGameRez;
		if (!sSoundRez.empty())
			sCmd += " -rez " + sSoundRez;
		sCmd += std::string(" -rez ") + kRezBase + "2.rez";
		sCmd += std::string(" -rez ") + kRezBase + "dll.rez";
		sCmd += " -rez Sound.rez";
		sCmd += std::string(" -rez ") + kRezBase + "l.rez";
		sCmd += " -rez custom";
		sCmd += std::string(" -rez ") + kRezBase + "p.rez";
		sCmd += std::string(" -rez ") + kRezBase + "p2.rez";

		// No registry: the map packs and the 1.3 update where their
		// installers put them (M-L6)
		if (Exists("MapPack001.rez"))
			sCmd += " -rez MapPack001.rez";
		if (Exists("MapPack002.rez"))
			sCmd += " -rez MapPack002.rez";
		if (Exists("nolf2src.rez"))
			sCmd += " -rez nolf2src.rez";
		// A retail install patched to 1.3 has the update's own archive
		// instead (nolf2src.rez is its data repacked): the registry's
		// UpdateCommandLine1, "-rez Update_v1x3.rez", in the same place.
		// Its five game binaries are the PC's; on the Vita those names are
		// the eboot's own modules, and CRes.dll/SRes.dll are 1.3's, as the
		// sources are.
		if (Exists("Update_v1x3.rez"))
			sCmd += " -rez Update_v1x3.rez";
		if (!EndsWith(sCmd, " -rez custom"))
			sCmd += " -rez custom";

		// ACTION_PLAY
		sCmd += " +multiplayer 0";

		// The advanced options as a fresh install has them
		// (CLauncherApp::GetAdvancedOptionsCommandLineString)
		sCmd += " +DisableMusic 0 +DisableSound 0 +DisableTripBuf 0"
			" +DisableHardwareCursor 0 +DisableHardwareSound 0 +DisableSoundFilters 0";

		// The display (CDisplayMgr::GetDisplaySettingsString): the renderer's
		// one mode, full screen (+Windowed 0, so the engine keeps the mode
		// and does not take a desktop's size)
		sCmd += " ++CardDesc Vita ++Renderer \"PS Vita\""
			" +ScreenWidth 960 +ScreenHeight 544 +BitDepth 32 +Windowed 0";
		return true;
	}
}

// Diagnostics, off unless the data folder has a watchdog.txt holding a number
// of seconds: after that time the eboot stops itself with a data abort, and
// the core dump (ux0:data/*.psp2dmp) has every thread's registers and stack.
// It answers "where is it stuck?" for a hang, which leaves no dump. With
// "exit" after the number it ends the process instead, for measurements. With
// "hang" it does the same, but a game that has not asked for its messages for
// 90 s (more than any loading) leaves the core dump, at once and without the
// log, which may be what is stuck.
static bool g_bWatchdogExit, g_bWatchdogHang;
extern volatile unsigned g_nNolf2Beat;	// win32_window.cpp: PeekMessage counts, once a frame of the game


// Set by a renderer that draws on its own thread: stops it between two
// commands. Ending the process while it is inside sceGxm crashes there.
void (*g_pfnNolf2StopDrawing)();

#ifdef NOLF2_PROFILE_GENERATE
extern "C" void nolf2_profile_dump(void);	// profile_dump.c
#endif

static int WatchdogThread(SceSize, void* pArg)
{
	int nSeconds = *(int*)pArg;
	unsigned nLast = 0;
	for (int i = 0, nStuck = 0; g_bWatchdogHang && i < nSeconds; ++i)
	{
		sceKernelDelayThread(1000000);
		nStuck = g_nNolf2Beat == nLast ? nStuck + 1 : 0;
		nLast = g_nNolf2Beat;
		if (nStuck >= 90 && nLast)
			*(volatile int*)0 = 0;
	}
	if (!g_bWatchdogHang)
		sceKernelDelayThread((SceUInt)nSeconds * 1000000u);
	if (g_bWatchdogExit)
	{
#ifdef NOLF2_PROFILE_GENERATE
		nolf2_profile_dump();
#endif
		fflush(NULL);	// frametime.log is kept in memory until here
		nolf2_log("watchdog: %d s, end of the measurement", nSeconds);
		nolf2_log_flush();
		if (g_pfnNolf2StopDrawing)
			g_pfnNolf2StopDrawing();
		sceKernelExitProcess(0);
	}
	nolf2_log("watchdog: %d s, stopping with a core dump", nSeconds);
	nolf2_log_flush();
	*(volatile int*)0 = 0;
	return 0;
}

static void StartWatchdog()
{
	FILE* f = fopen("watchdog.txt", "r");
	if (!f)
		return;
	int nSeconds = 0;
	if (fscanf(f, "%d", &nSeconds) != 1 || nSeconds < 1 || nSeconds > 3600)
		nSeconds = 0;
	char szMode[8] = "";
	if (fscanf(f, "%7s", szMode) != 1)
		szMode[0] = '\0';
	g_bWatchdogHang = !strcmp(szMode, "hang");
	g_bWatchdogExit = g_bWatchdogHang || !strcmp(szMode, "exit");
	fclose(f);
	if (!nSeconds)
		return;
	// Above the game's threads, so a busy loop cannot starve it
	SceUID thid = sceKernelCreateThread("nolf2_watchdog", WatchdogThread, 0x40, 0x4000, 0, 0, NULL);
	if (thid >= 0)
		sceKernelStartThread(thid, sizeof(nSeconds), &nSeconds);
	nolf2_log("main: watchdog %d s (thread 0x%08x)", nSeconds, (unsigned)thid);
}

// The engine copies its modules out of the archives (GetTempFileName: 6 MB a
// session) and removes them when it ends; a game closed with the PS button
// never does. Only the names it gives: three letters, a number, .tmp
static void RemoveTemp()
{
	DIR* d = opendir("temp");
	if (!d)
		return;
	std::vector<std::string> aNames;
	while (struct dirent* e = readdir(d))
	{
		const char* p = e->d_name;
		const size_t n = strlen(p);
		if (n >= 8 && n <= 11 && !strcasecmp(p + n - 4, ".tmp") && strspn(p + 3, "0123456789ABCDEF") == n - 7)
			aNames.push_back(std::string("temp/") + p);
	}
	closedir(d);
	for (size_t i = 0; i < aNames.size(); ++i)
		remove(aNames[i].c_str());
	if (!aNames.empty())
		nolf2_log("main: %u temporary files of earlier sessions removed", (unsigned)aNames.size());
}

static void LogExit()
{
	nolf2_log("main: exit()");
	nolf2_log_flush();
}

bool g_bNolf2FourthCore;	// threads may ask for SCE_KERNEL_CPU_MASK_SYSTEM

int main(int, char**)
{
	// The launcher's SetCurrentDirectory(InstallDir)
	nolf2_set_cwd(NOLF2_DATA_DIR);
	nolf2_log("NOLF 2 for PS Vita: data in %s", nolf2_cwd());
	// If this line is missing (no log.txt at all), the C runtime failed
	// before main: the heap size (vita_memory.c) is the first suspect.
	struct mallinfo mi = mallinfo();
	nolf2_log("main: heap %d MB requested, %d KB in use, %d KB free",
		_newlib_heap_size_user / (1024 * 1024), (int)(mi.uordblks / 1024), (int)(mi.fordblks / 1024));

	// The clocks the system allows a game (an application starts lower)
	scePowerSetArmClockFrequency(444);
	scePowerSetBusClockFrequency(222);
	scePowerSetGpuClockFrequency(222);
	scePowerSetGpuXbarClockFrequency(166);
	// The system's core is the game's only with the CapUnlocker plugin: the
	// kernel says so by accepting the mask
	const SceUID nSelf = sceKernelGetThreadId();
	const int nWas = sceKernelGetThreadCpuAffinityMask(nSelf);
	const int nFourth = sceKernelChangeThreadCpuAffinityMask(nSelf, SCE_KERNEL_CPU_MASK_SYSTEM);
	g_bNolf2FourthCore = nFourth >= 0;
	if (g_bNolf2FourthCore)
		sceKernelChangeThreadCpuAffinityMask(nSelf, nWas);
	nolf2_log("main: fourth core %s (0x%08x), thread mask 0x%x", g_bNolf2FourthCore ? "available" : "refused: is CapUnlocker loaded?",
		(unsigned)nFourth, (unsigned)nWas);
	nolf2_job_init(g_bNolf2FourthCore);
	nolf2_log("main: clocks ARM %d, bus %d, GPU %d MHz", scePowerGetArmClockFrequency(),
		scePowerGetBusClockFrequency(), scePowerGetGpuClockFrequency());

	atexit(LogExit);
	StartWatchdog();

	std::string sCmd;
	if (!BuildCommandLine(sCmd))
	{
		MessageBoxA(NULL, "Can't find the game's archives.", kGameName, MB_OK | MB_ICONSTOP);
		return 1;
	}
	RemoveTemp();
	// Tests (tools/vita_deploy.py run --args): args.txt in the data folder is
	// added at the end, as arguments typed after the launcher's would be
	if (FILE* f = fopen("args.txt", "r"))
	{
		char szArgs[512];
		if (fgets(szArgs, sizeof(szArgs), f))
		{
			szArgs[strcspn(szArgs, "\r\n")] = '\0';
			sCmd += " ";
			sCmd += szArgs;
		}
		fclose(f);
	}
	nolf2_log("main: command line:%s", sCmd.c_str());
#ifdef NOLF2_SAMPLER
	nolf2_start_sampler(sCmd.c_str());
#endif

	std::vector<char> aCmd(sCmd.begin(), sCmd.end());
	aCmd.push_back('\0');
	int nResult = WinMain(GetModuleHandleA(NULL), NULL, &aCmd[0], SW_SHOW);
	nolf2_log("main: WinMain returned %d", nResult);
	return nResult;
}
