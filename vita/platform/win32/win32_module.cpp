// kernel32's module loader and resources (windows.h says what it does).
//
// A module is either one of the game's DLLs linked into the eboot (its
// exports are the nolf2_<module>_<name> symbols that tools/link_module.py
// leaves global), or a PE file of the user's game data read for its
// resources only (the string tables and other resources of CRes.dll and
// SRes.dll, and of the PC executable for the main module). No code from a
// PE file is ever run.

#include <windows.h>

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#include "vita_path.h"
#include "win32_internal.h"
#include "../video/bink_vita.h"

// --- The game's DLLs in the eboot

extern "C" {
void nolf2_cshell_SetMasterDatabase();
void nolf2_object_SetMasterDatabase();
void nolf2_object_ObjectDLLSetup();
// Its sections (link_module.py --reload; the linker names their ends)
typedef void (*Constructor)();
// Weak: not in the build that collects a profile
#define OBJECT_SECTION __attribute__((weak))
extern char __start_nolf2_object_data[] OBJECT_SECTION, __stop_nolf2_object_data[] OBJECT_SECTION;
extern char __start_nolf2_object_bss[] OBJECT_SECTION;
extern Constructor __start_nolf2_object_init[] OBJECT_SECTION, __stop_nolf2_object_init[] OBJECT_SECTION;
void* nolf2_object_dso = &nolf2_object_dso; // its __dso_handle
void __cxa_finalize(void* dso);
void nolf2_clientfx_SetMasterDatabase();
void nolf2_clientfx_fxGetNum();
void nolf2_clientfx_fxGetRef();
void nolf2_clientfx_fxDelete();
void nolf2_clientfx_fxSetPlayer();
void nolf2_clientfx_fxSetAppFocus();
void nolf2_clientfx_fxSetCreateFunction();
void nolf2_clientfx_fxCreatePropList();
void nolf2_clientfx_fxFreePropList();
void nolf2_snddrv_SoundSysDesc();
void nolf2_snddrv_SoundSysMake();
}

static const BuiltinExport s_CShellExports[] = {
	{ "SetMasterDatabase", nolf2_cshell_SetMasterDatabase },
	{ NULL, NULL },
};

static const BuiltinExport s_ObjectExports[] = {
	{ "SetMasterDatabase", nolf2_object_SetMasterDatabase },
	{ "ObjectDLLSetup", nolf2_object_ObjectDLLSetup },
	{ NULL, NULL },
};

static const BuiltinExport s_ClientFxExports[] = {
	{ "SetMasterDatabase", nolf2_clientfx_SetMasterDatabase },
	{ "fxGetNum", nolf2_clientfx_fxGetNum },
	{ "fxGetRef", nolf2_clientfx_fxGetRef },
	{ "fxDelete", nolf2_clientfx_fxDelete },
	{ "fxSetPlayer", nolf2_clientfx_fxSetPlayer },
	{ "fxSetAppFocus", nolf2_clientfx_fxSetAppFocus },
	{ "fxSetCreateFunction", nolf2_clientfx_fxSetCreateFunction },
	{ "fxCreatePropList", nolf2_clientfx_fxCreatePropList },
	{ "fxFreePropList", nolf2_clientfx_fxFreePropList },
	{ NULL, NULL },
};

static const BuiltinExport s_SndDrvExports[] = {
	{ "SoundSysDesc", nolf2_snddrv_SoundSysDesc },
	{ "SoundSysMake", nolf2_snddrv_SoundSysMake },
	{ NULL, NULL },
};

struct Builtin
{
	const char* fileName; // as the PC game names the file
	const BuiltinExport* exports;
};

static const Builtin s_Builtins[] = {
	{ "cshell.dll", s_CShellExports },
	{ "object.lto", s_ObjectExports },
	{ "clientfx.fxd", s_ClientFxExports },
	{ "snddrv.dll", s_SndDrvExports },
	{ "binkw32.dll", g_BinkExports },	// over SceAvPlayer (bink_vita.cpp)
};

// Object.lto's variables and constructors, as a DLL's: Windows gives them new
// at each load and runs the destructors at the unload. The game counts on it:
// CServerMgr unloads the module with each server, and nothing else clears
// its globals (g_pDebrisMgr) or the server shell, a static object.
//
// __stop_nolf2_object_bss is not the end to clear up to: it was the program's
// very end, an address in none of its segments, which vita-elf-create leaves
// without a relocation. Where the console moved the program (not on Vita3K, or
// hardly) the size came out wrong, some variables stayed, and the second load
// found the classes' list closed in a ring: a new game after a mission never
// started. The section below comes after the module's, and has its own address.
__asm__(".pushsection nolf2_tail,\"aw\",%nobits\n.global nolf2_object_end\nnolf2_object_end: .space 64\n.popsection");
extern "C" char nolf2_object_end[];

static void RenewObject()
{
	if (!__start_nolf2_object_init)
		return;
	static char* s_pData; // as linked, before any constructor
	const size_t n = __stop_nolf2_object_data - __start_nolf2_object_data;
	if (!s_pData)
	{
		s_pData = (char*)malloc(n);
		if (!s_pData)
		{
			nolf2_log("object.lto: no memory for its first data, %u bytes", (unsigned)n);
			abort();
		}
		memcpy(s_pData, __start_nolf2_object_data, n);
	}
	else
	{
		memcpy(__start_nolf2_object_data, s_pData, n);
		memset(__start_nolf2_object_bss, 0, nolf2_object_end - __start_nolf2_object_bss);
	}
	for (Constructor* p = __start_nolf2_object_init; p != __stop_nolf2_object_init; ++p)
		(*p)();
}

// --- Loaded modules

#define MODULE_MAGIC 0x4D4F444C // "MODL"

struct Section
{
	uint32_t rva, vsize, rawOffset, rawSize;
};

struct Module
{
	uint32_t magic;
	char path[MAX_PATH];  // as given to LoadLibrary
	int refs;
	const Builtin* builtin;
	// PE image for resources (NULL: none)
	uint8_t* file;
	size_t fileSize;
	Section* sections;
	int numSections;
	uint32_t rsrcRva;
	Module* next;
};

static Module* g_Modules;
static Module g_MainModule; // the eboot, standing for the PC executable
static bool g_MainLoaded;

static const char* BaseName(const char* path)
{
	const char* b = path;
	for (const char* p = path; *p; ++p)
		if (*p == '\\' || *p == '/' || *p == ':')
			b = p + 1;
	return b;
}

static Module* AsModule(HMODULE h)
{
	Module* m = (Module*)h;
	if (!m)
		return NULL;
	if (m == &g_MainModule)
		return m;
	for (Module* p = g_Modules; p; p = p->next)
		if (p == m)
			return m;
	return NULL;
}

static uint16_t Rd16(const uint8_t* p)
{
	return (uint16_t)(p[0] | (p[1] << 8));
}

static uint32_t Rd32(const uint8_t* p)
{
	return (uint32_t)(p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24));
}

// The file offset of an RVA, or 0 if no section holds it
static uint32_t RvaToOffset(const Module* m, uint32_t rva, uint32_t len)
{
	for (int i = 0; i < m->numSections; ++i)
	{
		const Section& s = m->sections[i];
		uint32_t span = s.vsize > s.rawSize ? s.vsize : s.rawSize;
		if (rva >= s.rva && rva + len <= s.rva + span)
		{
			uint32_t off = s.rawOffset + (rva - s.rva);
			if (off + len > m->fileSize || rva + len > s.rva + s.rawSize)
				return 0;
			return off;
		}
	}
	return 0;
}

// Read a PE file and find its resource section
static bool LoadPE(Module* m, const char* path)
{
	FILE* f = fopen(path, "rb");
	if (!f)
		return false;
	fseek(f, 0, SEEK_END);
	long size = ftell(f);
	fseek(f, 0, SEEK_SET);
	if (size < 0x200)
	{
		fclose(f);
		return false;
	}
	uint8_t* data = (uint8_t*)malloc((size_t)size);
	if (!data || fread(data, 1, (size_t)size, f) != (size_t)size)
	{
		free(data);
		fclose(f);
		return false;
	}
	fclose(f);

	bool ok = false;
	do
	{
		if (data[0] != 'M' || data[1] != 'Z')
			break;
		uint32_t pe = Rd32(data + 0x3C);
		if (pe + 24 > (uint32_t)size || memcmp(data + pe, "PE\0\0", 4) != 0)
			break;
		const uint8_t* fh = data + pe + 4;
		int numSections = Rd16(fh + 2);
		uint32_t optSize = Rd16(fh + 16);
		const uint8_t* opt = fh + 20;
		if ((size_t)(opt - data) + optSize > (size_t)size || Rd16(opt) != 0x10B)
			break; // only PE32, as the game's files are
		uint32_t numDirs = Rd32(opt + 92);
		uint32_t rsrcRva = numDirs > 2 ? Rd32(opt + 96 + 2 * 8) : 0;
		const uint8_t* sec = opt + optSize;
		if ((size_t)(sec - data) + (size_t)numSections * 40 > (size_t)size)
			break;
		m->sections = (Section*)calloc((size_t)numSections, sizeof(Section));
		for (int i = 0; i < numSections; ++i)
		{
			const uint8_t* s = sec + i * 40;
			m->sections[i].vsize = Rd32(s + 8);
			m->sections[i].rva = Rd32(s + 12);
			m->sections[i].rawSize = Rd32(s + 16);
			m->sections[i].rawOffset = Rd32(s + 20);
		}
		m->numSections = numSections;
		m->file = data;
		m->fileSize = (size_t)size;
		m->rsrcRva = rsrcRva;
		ok = true;
	} while (0);

	if (!ok)
		free(data);
	return ok;
}

// The name a PE DLL gives itself in its export directory ("" if none)
static void PEExportName(const Module* m, char* out, size_t size)
{
	out[0] = 0;
	const uint8_t* opt = m->file + Rd32(m->file + 0x3C) + 24; // LoadPE checked it
	uint32_t dir = Rd32(opt + 96) ? RvaToOffset(m, Rd32(opt + 96), 40) : 0;
	uint32_t name = dir ? RvaToOffset(m, Rd32(m->file + dir + 12), 1) : 0;
	if (!name)
		return;
	size_t n = 0;
	while (n + 1 < size && name + n < m->fileSize && m->file[name + n])
	{
		out[n] = (char)m->file[name + n];
		++n;
	}
	out[n] = 0;
}

static const Builtin* FindBuiltin(const char* fileName)
{
	for (const Builtin& b : s_Builtins)
		if (!strcasecmp(fileName, b.fileName))
			return &b;
	return NULL;
}

static void FreePE(Module* m)
{
	free(m->file);
	free(m->sections);
	m->file = NULL;
	m->sections = NULL;
	m->numSections = 0;
	m->rsrcRva = 0;
}

static void EnsureMain()
{
	if (g_MainLoaded)
		return;
	g_MainLoaded = true;
	g_MainModule.magic = MODULE_MAGIC;
	g_MainModule.refs = 1;
	// The PC executable's resources, when the user's data has it
	static const char* const names[] = { "NOLF2.exe", "Lithtech.exe" };
	for (const char* n : names)
	{
		if (LoadPE(&g_MainModule, n))
		{
			strncpy(g_MainModule.path, n, sizeof(g_MainModule.path) - 1);
			break;
		}
	}
}

// The strings the modern variant adds to the game (ClientResShared.rc, 31000
// and up). On the PC they are in the CRes.dll built with it; here the texts
// come from the user's retail CRes.dll, which has none of them, so its menu
// lines would be there with nothing written on them. A CRes.dll that has them
// wins. Left out: 31114 ("Controller" before a button's name: the names are
// already the console's) and the window modes, whose lines are hidden.
struct ModernString
{
	UINT id;
	const char* text;
	bool logged;
};

static ModernString s_ModernStrings[] = {
	{ 31004, "Field of view" },
	{ 31005, "The view's height in degrees. A wide screen shows more at the sides." },
	{ 31006, "Frame rate limit" },
	{ 31007, "The most frames drawn each second." },
	{ 31008, "None" },
	{ 31009, "Smooth the edges of 3D objects. More samples make the game slower." },
	{ 31010, "4:3 cinematics" },
	{ 31011, "Show the cutscenes in 4:3, as they were framed, with black bars at the sides." },
	{ 31100, "Controller" },
	{ 31101, "Set up the sticks: how fast they look around, which way, and their dead zones." },
	{ 31102, "CONTROLLER" },
	{ 31103, "Look speed" },
	{ 31104, "How fast the right stick turns the view, in percent." },
	{ 31105, "Invert look" },
	{ 31106, "Push the right stick up to look down." },
	{ 31107, "Look dead zone" },
	{ 31108, "How far, in percent, the right stick moves before the view turns." },
	{ 31109, "Move dead zone" },
	{ 31110, "How far, in percent, the left stick moves before you move." },
	{ 31111, "Restore controller defaults" },
	{ 31112, "Put the buttons back as they were." },
	{ 31113, "Restore the controller's default buttons?" },
};

static int LoadModernString(UINT id, char* out, int size)
{
	for (ModernString& s : s_ModernStrings)
	{
		if (s.id != id)
			continue;
		int n = snprintf(out, size, "%s", s.text);
		if (!s.logged)
			nolf2_log("LoadString: %u is not in the game's files, using \"%s\"", id, out);
		s.logged = true;
		return n < size ? n : size - 1;
	}
	return 0;
}

extern "C" {

const char* nolf2_module_file_name(HMODULE h)
{
	Module* m = AsModule(h);
	if (!m)
		return NULL;
	if (m->builtin)
		return m->builtin->fileName;
	return m->path[0] ? m->path : NULL;
}

HMODULE WINAPI LoadLibraryA(LPCSTR name)
{
	if (!name || !name[0])
	{
		nolf2_set_last_error(ERROR_INVALID_PARAMETER);
		return NULL;
	}
	const char* base = BaseName(name);

	// Already loaded: the same name (as Windows matches loaded modules)
	for (Module* p = g_Modules; p; p = p->next)
	{
		if (!strcasecmp(BaseName(p->path), base))
		{
			++p->refs;
			return (HMODULE)p;
		}
	}

	const Builtin* builtin = FindBuiltin(base);

	Module* m = (Module*)calloc(1, sizeof(Module));
	if (!m)
	{
		nolf2_set_last_error(ERROR_NOT_ENOUGH_MEMORY);
		return NULL;
	}
	m->magic = MODULE_MAGIC;
	strncpy(m->path, name, sizeof(m->path) - 1);
	m->refs = 1;
	m->builtin = builtin;
	if (!builtin && !LoadPE(m, name))
	{
		free(m);
		nolf2_log("LoadLibrary: %s not found (no such module on the Vita)", name);
		nolf2_set_last_error(ERROR_MOD_NOT_FOUND);
		return NULL;
	}
	if (!builtin)
	{
		// The engine and the game copy a DLL out of the archives to a
		// temporary file (csh1A.tmp) and load that: the DLL's own name for
		// itself tells which of the eboot's modules it stands for. Its
		// resources are not used (those are in CRes.dll and SRes.dll).
		char own[64];
		PEExportName(m, own, sizeof(own));
		m->builtin = FindBuiltin(own);
		if (m->builtin)
			FreePE(m);
	}
	if (m->builtin && m->builtin->exports == s_ObjectExports)
		RenewObject();
	nolf2_log("LoadLibrary: %s (%s)", name, m->builtin ? m->builtin->fileName : "resources");
	m->next = g_Modules;
	g_Modules = m;
	return (HMODULE)m;
}

HMODULE WINAPI GetModuleHandleA(LPCSTR name)
{
	if (!name)
	{
		EnsureMain();
		return (HMODULE)&g_MainModule;
	}
	const char* base = BaseName(name);
	for (Module* p = g_Modules; p; p = p->next)
		if (!strcasecmp(BaseName(p->path), base))
			return (HMODULE)p;
	nolf2_set_last_error(ERROR_MOD_NOT_FOUND);
	return NULL;
}

FARPROC WINAPI GetProcAddress(HMODULE h, LPCSTR name)
{
	Module* m = AsModule(h);
	if (m && m->builtin && (uintptr_t)name >= 0x10000)
	{
		for (const BuiltinExport* e = m->builtin->exports; e->name; ++e)
			if (!strcmp(e->name, name))
				return (FARPROC)e->fn;
	}
	nolf2_set_last_error(ERROR_PROC_NOT_FOUND);
	return NULL;
}

BOOL WINAPI FreeLibrary(HMODULE h)
{
	Module* m = AsModule(h);
	if (!m || m == &g_MainModule)
	{
		nolf2_set_last_error(ERROR_INVALID_HANDLE);
		return FALSE;
	}
	if (--m->refs > 0)
		return TRUE;
	if (m->builtin && m->builtin->exports == s_ObjectExports)
		__cxa_finalize(&nolf2_object_dso);
	for (Module** pp = &g_Modules; *pp; pp = &(*pp)->next)
	{
		if (*pp == m)
		{
			*pp = m->next;
			break;
		}
	}
	FreePE(m);
	m->magic = 0;
	free(m);
	return TRUE;
}

} // extern "C"

// --- Resources

// The resource directory entry at dirOffset (from the start of the resource
// section) that matches id (a number below 0x10000) or name, or NULL
static const uint8_t* FindEntry(const Module* m, uint32_t dirOffset, LPCSTR id)
{
	uint32_t base = RvaToOffset(m, m->rsrcRva, 16);
	if (!base)
		return NULL;
	uint32_t dir = RvaToOffset(m, m->rsrcRva + dirOffset, 16);
	if (!dir)
		return NULL;
	const uint8_t* d = m->file + dir;
	int named = Rd16(d + 12), ids = Rd16(d + 14);
	const uint8_t* e = d + 16;
	if (RvaToOffset(m, m->rsrcRva + dirOffset + 16, (uint32_t)(named + ids) * 8) == 0 && named + ids)
		return NULL;

	uintptr_t num = (uintptr_t)id;
	char want[256] = { 0 };
	if (num >= 0x10000)
	{
		// "#123" names the number 123
		if (id[0] == '#')
			num = strtoul(id + 1, NULL, 10);
		else
		{
			strncpy(want, id, sizeof(want) - 1);
			num = 0x10000;
		}
	}

	for (int i = 0; i < named + ids; ++i, e += 8)
	{
		uint32_t nameField = Rd32(e);
		if (num < 0x10000)
		{
			if (!(nameField & 0x80000000u) && (nameField & 0xFFFF) == num)
				return e;
		}
		else if (nameField & 0x80000000u)
		{
			// A counted UTF-16 name, compared without case
			uint32_t off = RvaToOffset(m, m->rsrcRva + (nameField & 0x7FFFFFFF), 2);
			if (!off)
				continue;
			int len = Rd16(m->file + off);
			if (RvaToOffset(m, m->rsrcRva + (nameField & 0x7FFFFFFF), 2 + (uint32_t)len * 2) == 0)
				continue;
			if ((size_t)len != strlen(want))
				continue;
			bool same = true;
			for (int c = 0; c < len && same; ++c)
			{
				uint16_t ch = Rd16(m->file + off + 2 + c * 2);
				same = ch < 0x80 && toupper(ch) == toupper((unsigned char)want[c]);
			}
			if (same)
				return e;
		}
	}
	return NULL;
}

// The data entry of a resource, in the language the module has first
// (a game file has one: its language)
static const uint8_t* FindData(const Module* m, LPCSTR name, LPCSTR type)
{
	if (!m || !m->file || !m->rsrcRva)
		return NULL;
	const uint8_t* t = FindEntry(m, 0, type);
	if (!t || !(Rd32(t + 4) & 0x80000000u))
		return NULL;
	const uint8_t* n = FindEntry(m, Rd32(t + 4) & 0x7FFFFFFF, name);
	if (!n || !(Rd32(n + 4) & 0x80000000u))
		return NULL;
	uint32_t langDir = RvaToOffset(m, m->rsrcRva + (Rd32(n + 4) & 0x7FFFFFFF), 16);
	if (!langDir)
		return NULL;
	const uint8_t* d = m->file + langDir;
	if (Rd16(d + 12) + Rd16(d + 14) == 0)
		return NULL;
	uint32_t first = RvaToOffset(m, m->rsrcRva + (Rd32(n + 4) & 0x7FFFFFFF) + 16, 8);
	if (!first)
		return NULL;
	uint32_t leaf = Rd32(m->file + first + 4);
	if (leaf & 0x80000000u)
		return NULL;
	uint32_t entry = RvaToOffset(m, m->rsrcRva + leaf, 16);
	return entry ? m->file + entry : NULL;
}

static Module* ResourceModule(HMODULE h)
{
	if (!h)
	{
		EnsureMain();
		return &g_MainModule;
	}
	return AsModule(h);
}

// cp1252 for the Unicode characters it has in 0x80-0x9F
static const uint16_t s_Cp1252High[32] = {
	0x20AC, 0, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0, 0x017D, 0,
	0, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0, 0x017E, 0x0178,
};

static char ToCp1252(uint16_t c)
{
	if (c < 0x80 || (c >= 0xA0 && c < 0x100))
		return (char)c;
	for (int i = 0; i < 32; ++i)
		if (s_Cp1252High[i] == c)
			return (char)(0x80 + i);
	return '?';
}

extern "C" {

HRSRC WINAPI FindResourceA(HMODULE h, LPCSTR name, LPCSTR type)
{
	const uint8_t* e = FindData(ResourceModule(h), name, type);
	if (!e)
		nolf2_set_last_error(ERROR_RESOURCE_NAME_NOT_FOUND);
	return (HRSRC)e;
}

HGLOBAL WINAPI LoadResource(HMODULE h, HRSRC res)
{
	Module* m = ResourceModule(h);
	if (!m || !res)
		return NULL;
	const uint8_t* e = (const uint8_t*)res;
	uint32_t off = RvaToOffset(m, Rd32(e), Rd32(e + 4));
	return off ? (HGLOBAL)(m->file + off) : NULL;
}

LPVOID WINAPI LockResource(HGLOBAL res)
{
	return (LPVOID)res;
}

DWORD WINAPI SizeofResource(HMODULE h, HRSRC res)
{
	return res ? Rd32((const uint8_t*)res + 4) : 0;
}

static int LoadPEString(HINSTANCE h, UINT id, LPSTR out, int size)
{
	Module* m = ResourceModule(h);
	// A string table block holds 16 strings: block id/16 + 1, RT_STRING (6)
	const uint8_t* e = FindData(m, MAKEINTRESOURCE((id >> 4) + 1), MAKEINTRESOURCE(6));
	if (!e)
		return 0;
	uint32_t rva = Rd32(e), len = Rd32(e + 4);
	uint32_t off = RvaToOffset(m, rva, len);
	if (!off)
		return 0;
	const uint8_t* p = m->file + off;
	const uint8_t* end = p + len;
	for (UINT i = 0; i < (id & 15); ++i)
	{
		if (p + 2 > end)
			return 0;
		p += 2 + Rd16(p) * 2;
	}
	if (p + 2 > end)
		return 0;
	int n = Rd16(p);
	p += 2;
	if (p + n * 2 > end)
		return 0;
	int copy = n < size - 1 ? n : size - 1;
	for (int i = 0; i < copy; ++i)
		out[i] = ToCp1252(Rd16(p + i * 2));
	out[copy] = 0;
	return copy;
}

int WINAPI LoadStringA(HINSTANCE h, UINT id, LPSTR out, int size)
{
	if (!out || size <= 0)
		return 0;
	out[0] = 0;
	int n = LoadPEString(h, id, out, size);
	return n ? n : LoadModernString(id, out, size);
}

bool nolf2_find_message(HMODULE h, DWORD id, char* out, size_t size)
{
	Module* m = ResourceModule(h);
	// RT_MESSAGETABLE (11), the table is resource 1
	const uint8_t* e = FindData(m, MAKEINTRESOURCE(1), MAKEINTRESOURCE(11));
	if (!e || !size)
		return false;
	uint32_t len = Rd32(e + 4);
	uint32_t off = RvaToOffset(m, Rd32(e), len);
	if (!off || len < 4)
		return false;
	const uint8_t* t = m->file + off;
	uint32_t blocks = Rd32(t);
	if (4 + blocks * 12 > len)
		return false;
	for (uint32_t b = 0; b < blocks; ++b)
	{
		const uint8_t* blk = t + 4 + b * 12;
		uint32_t lo = Rd32(blk), hi = Rd32(blk + 4), entries = Rd32(blk + 8);
		if (id < lo || id > hi)
			continue;
		uint32_t pos = entries;
		for (uint32_t i = lo; i < id; ++i)
		{
			if (pos + 4 > len)
				return false;
			pos += Rd16(t + pos);
		}
		if (pos + 4 > len)
			return false;
		uint32_t elen = Rd16(t + pos), eflags = Rd16(t + pos + 2);
		if (elen < 4 || pos + elen > len)
			return false;
		const uint8_t* text = t + pos + 4;
		uint32_t tlen = elen - 4;
		size_t n = 0;
		if (eflags & 1)
		{
			for (uint32_t c = 0; c + 1 < tlen && n + 1 < size; c += 2)
			{
				uint16_t ch = Rd16(text + c);
				if (!ch)
					break;
				out[n++] = ToCp1252(ch);
			}
		}
		else
		{
			for (uint32_t c = 0; c < tlen && text[c] && n + 1 < size; ++c)
				out[n++] = (char)text[c];
		}
		out[n] = 0;
		return true;
	}
	return false;
}

} // extern "C"
