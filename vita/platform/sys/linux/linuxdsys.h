// ------------------------------------------------------------------------- //
//
// Vita: the engine's system-dependent interface (dsi_*), the header that
// src/Engine/runtime/kernel/src/dsys.h includes under __LINUX.
//
// The declarations are those of sys/win/dsys_interface.h, which the Windows
// build compiles: same functions, same ClientGlob members in the same order.
// What differs is only what has no meaning without Win32:
//
//  * ClientGlob's window and module handles are the Win32 layer's HWND and
//    HINSTANCE (vita/platform/win32: one window, the eboot's modules), so
//    the engine's sys/win code that the Vita compiles uses them as is.
//  * <windows.h> and <mmsystem.h> are included as there, from vita/compat
//    (types and declarations only): the interface itself does not need them,
//    but the engine's sources get them through bdefs.h -> dsys.h, and rely on
//    it (WAVEFORMAT in the sound code, for one). <tchar.h> is not: nothing
//    uses it.
//
// The implementation is sys/win/dsys_interface.cpp, compiled for the Vita
// with NOLF2SRC_VITA blocks over the Win32 layer.
//
// ------------------------------------------------------------------------- //

#ifndef __DSYS_INTERFACE_H__
#define __DSYS_INTERFACE_H__

#ifndef __SETJMP_H__
#include <setjmp.h>
#define __SETJMP_H__
#endif

#include <stdarg.h>

#include <windows.h>
#include <mmsystem.h>

// Client globals.
#ifdef DE_CLIENT_COMPILE
    #define MAX_KEYBUFFER       100

    #define SOUND_DRIVER_NAME_LEN   32
    #define SOUND_DRIVER_NAME_ARG   "+sounddll"

    class CClientMgr;

    class ClientGlob {
        public:
            ClientGlob () {
                m_bIsConsoleUp      = 0;
                m_bConsoleEnabled   = 1;
                m_bInputEnabled     = 1;

                m_pGameResources    = 0;
                m_pWorldName        = 0; }

        int             m_bProcessWindowMessages;
        jmp_buf         m_MemoryJmp;
        HWND            m_hMainWnd;

        HINSTANCE       m_hInstance;

        char            *m_WndClassName;
        const char      *m_WndCaption;

        int             m_bInitializingRenderer;
        int             m_bBreakOnError; // Break in dsi_OnReturnError?
        int             m_bClientActive;
        int             m_bLostFocus;
        int             m_bAppClosing;
        int             m_bDialogUp;
        int             m_bRendererShutdown;    // They called ShutdownRender so we shouldn't
                                                // reinitialize the renderer.

        int             m_bHost;
        char            *m_pGameResources;

        const char      *m_pWorldName;
        char            m_CachePath[500];

        unsigned long   m_KeyDowns[MAX_KEYBUFFER];
        unsigned long   m_KeyUps[MAX_KEYBUFFER];
        int             m_KeyDownReps[MAX_KEYBUFFER];

        unsigned short  m_nKeyDowns;
        unsigned short  m_nKeyUps;

        int             m_bIsConsoleUp;

        int             m_bInputEnabled;

        char            m_ExitMessage[500];

        char            m_acSoundDriverName[ SOUND_DRIVER_NAME_LEN ];

        bool            m_bConsoleEnabled;
    };

    extern ClientGlob g_ClientGlob;
#endif

#ifndef __LTBASEDEFS_H__
#include "ltbasedefs.h"
#endif

#ifndef __VERSION_INFO_H__
#include "version_info.h"
#endif

class CClientMgr;
class CClassMgr;


// These are called in the startup code (in client.cpp and server_interface.cpp).
// They initialize the system-dependent modules.
// 0 = success
// 1 = couldn't load resource module (de_msg.dll).
int dsi_Init();
void dsi_Term();

// Called (in debug version) when any function uses RETURN_ERROR.
void dsi_OnReturnError(int err);

// ClientDE implementations.
RMode* dsi_GetRenderModes();
void dsi_RelinquishRenderModes(RMode *pMode);
LTRESULT dsi_GetRenderMode(RMode *pMode);
LTRESULT dsi_SetRenderMode(RMode *pMode);
LTRESULT dsi_ShutdownRender(uint32 flags);

// Initializes the client shell and client resources (on Windows: copies the
// DLLs into a temp directory; on the Vita: the statically linked modules).
LTRESULT dsi_InitClientShellDE();
LTRESULT dsi_LoadServerObjects(CClassMgr *pInfo);

// Called when we run out of memory.  Shuts down everything
// and comes up with an error message.
void dsi_OnMemoryFailure();

void dsi_ServerSleep(uint32 ms);

// Client-only things.
void dsi_ClientSleep(uint32 ms);

LTBOOL dsi_IsInputEnabled();

uint16 dsi_NumKeyDowns();
uint16 dsi_NumKeyUps();
uint32 dsi_GetKeyDown(uint32 i);
uint32 dsi_GetKeyDownRep(uint32 i);
uint32 dsi_GetKeyUp(uint32 i);
void dsi_ClearKeyDowns();
void dsi_ClearKeyUps();
void dsi_ClearKeyMessages();

LTBOOL dsi_IsConsoleUp();
void dsi_SetConsoleUp(LTBOOL bUp);
void dsi_SetConsoleEnable(bool bEnabled);
bool dsi_IsConsoleEnabled();
LTBOOL dsi_IsClientActive();
void dsi_OnClientShutdown(char *pMsg);

const char* dsi_GetDefaultWorld();


// Sets up a message for a LTRESULT.
LTRESULT dsi_SetupMessage(char *pMsg, int maxMsgLen, LTRESULT dResult, va_list marker);

// Puts an error message in the console if the renderer is initialized or
// a message box otherwise.
LTRESULT dsi_DoErrorMessage(const char *pMessage);

// Retrieves path to a file.  If the file is outside of a rez file, then
// the full input path is returned.  If the file is inside a rez file,
// a temporary file is created based on the pTempPath parameter.
LTRESULT GetOrCopyFile(char const* pszTempPath, char const* pszFilename,
                       char* pszOutName, int outNameLen, bool& bFileCopied);
LTRESULT GetOrCopyClientFile( char const* pszFilename, char* pszOutName,
                             int outNameLen, bool& bFileCopied);


void dsi_PrintToConsole(const char *pMsg, ...);   // Print to console.

void* dsi_GetInstanceHandle();  // Win32: an HINSTANCE. The Vita: NULL.
void* dsi_GetResourceModule();  // Win32: an HINSTANCE. The Vita: NULL.
void* dsi_GetMainWindow();      // Win32: an HWND. The Vita: NULL.

// Message box.
void dsi_MessageBox(const char *pMsg, const char *pTitle);

// Get the version info of the executable.
// Returns LT_OK or an error.
LTRESULT dsi_GetVersionInfo(LTVersionInfo &info);


#endif  // __DSYS_INTERFACE_H__
