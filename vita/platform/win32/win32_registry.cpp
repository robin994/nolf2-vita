// advapi32's registry reads: the Vita has no registry, so every key is
// missing, as on a PC where the game's key was never written (winreg.h).

#include <winreg.h>

LONG WINAPI RegOpenKeyExA(HKEY, LPCSTR, DWORD, REGSAM, PHKEY result)
{
	if (result)
		*result = NULL;
	return ERROR_FILE_NOT_FOUND;
}

LONG WINAPI RegQueryValueExA(HKEY, LPCSTR, LPDWORD, LPDWORD, LPBYTE, LPDWORD)
{
	return ERROR_FILE_NOT_FOUND;
}

LONG WINAPI RegCloseKey(HKEY)
{
	return ERROR_SUCCESS;
}
