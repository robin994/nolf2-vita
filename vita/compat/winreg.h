/*
 * winreg.h for the Vita build: the registry types and the three read calls
 * that the modern build's settings code still makes (src/modern/settings/
 * settings_ini.h: launcher.ini first, the registry key as a fallback).
 *
 * The Vita has no registry. vita/platform/win32_registry.c answers every
 * open with ERROR_FILE_NOT_FOUND, the same as a Windows machine where the
 * game's key does not exist, so every value comes from launcher.ini or from
 * the caller's default, as in the modern build on a clean PC.
 */
#ifndef NOLF2_VITA_WINREG_H
#define NOLF2_VITA_WINREG_H

#include <windows.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef DWORD REGSAM;
typedef HKEY *PHKEY;

#define HKEY_CLASSES_ROOT   ((HKEY)(uintptr_t)0x80000000u)
#define HKEY_CURRENT_USER   ((HKEY)(uintptr_t)0x80000001u)
#define HKEY_LOCAL_MACHINE  ((HKEY)(uintptr_t)0x80000002u)
#define HKEY_USERS          ((HKEY)(uintptr_t)0x80000003u)

#define REG_NONE        0
#define REG_SZ          1
#define REG_EXPAND_SZ   2
#define REG_BINARY      3
#define REG_DWORD       4

#define REG_OPTION_NON_VOLATILE 0x00000000L
#define REG_CREATED_NEW_KEY     0x00000001L
#define REG_OPENED_EXISTING_KEY 0x00000002L

#define KEY_QUERY_VALUE 0x0001
#define KEY_SET_VALUE   0x0002
#define KEY_READ        0x20019
#define KEY_WRITE       0x20006
#define KEY_ALL_ACCESS  0xF003F

LONG WINAPI RegOpenKeyExA(HKEY hKey, LPCSTR lpSubKey, DWORD ulOptions, REGSAM samDesired, PHKEY phkResult);
LONG WINAPI RegQueryValueExA(HKEY hKey, LPCSTR lpValueName, LPDWORD lpReserved, LPDWORD lpType, LPBYTE lpData, LPDWORD lpcbData);
LONG WINAPI RegCloseKey(HKEY hKey);
#define RegOpenKeyEx    RegOpenKeyExA
#define RegQueryValueEx RegQueryValueExA

#ifdef __cplusplus
}
#endif

#endif /* NOLF2_VITA_WINREG_H */
