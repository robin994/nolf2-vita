// kernel32 and msvcrt file functions (windows.h, io.h, direct.h,
// vita_compat.h), on the C library. Every path goes through nolf2_path:
// these call the wrapped libc functions with the game's own path
// (vita_path.h).

#include <windows.h>
#include <io.h>
#include <direct.h>

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "vita_path.h"
#include "win32_internal.h"

BOOL WINAPI CreateDirectoryA(LPCSTR path, LPSECURITY_ATTRIBUTES)
{
	if (mkdir(path, 0777) == 0)
		return TRUE;
	nolf2_set_last_error(errno == EEXIST ? ERROR_ALREADY_EXISTS : ERROR_PATH_NOT_FOUND);
	return FALSE;
}

BOOL WINAPI RemoveDirectoryA(LPCSTR path)
{
	if (rmdir(path) == 0)
		return TRUE;
	nolf2_set_last_error_errno();
	return FALSE;
}

BOOL WINAPI DeleteFileA(LPCSTR path)
{
	if (unlink(path) == 0)
		return TRUE;
	nolf2_set_last_error_errno();
	return FALSE;
}

BOOL WINAPI CopyFileA(LPCSTR from, LPCSTR to, BOOL fail_if_exists)
{
	struct stat st;
	if (fail_if_exists && stat(to, &st) == 0)
	{
		nolf2_set_last_error(ERROR_FILE_EXISTS);
		return FALSE;
	}
	FILE* in = fopen(from, "rb");
	if (!in)
	{
		nolf2_set_last_error(ERROR_FILE_NOT_FOUND);
		return FALSE;
	}
	FILE* out = fopen(to, "wb");
	if (!out)
	{
		fclose(in);
		nolf2_set_last_error(ERROR_PATH_NOT_FOUND);
		return FALSE;
	}
	static char buf[64 * 1024];
	size_t n;
	BOOL ok = TRUE;
	while ((n = fread(buf, 1, sizeof(buf), in)) > 0)
	{
		if (fwrite(buf, 1, n, out) != n)
		{
			ok = FALSE;
			break;
		}
	}
	fclose(in);
	if (fclose(out) != 0)
		ok = FALSE;
	if (!ok)
	{
		unlink(to);
		nolf2_set_last_error(ERROR_WRITE_FAULT);
	}
	return ok;
}

BOOL WINAPI MoveFileA(LPCSTR from, LPCSTR to)
{
	struct stat st;
	// Win32 refuses to replace an existing file
	if (stat(to, &st) == 0)
	{
		nolf2_set_last_error(ERROR_ALREADY_EXISTS);
		return FALSE;
	}
	if (rename(from, to) == 0)
		return TRUE;
	nolf2_set_last_error_errno();
	return FALSE;
}

UINT WINAPI GetDriveTypeA(LPCSTR)
{
	// No CD drive and no drive letters: windows.h
	return DRIVE_NO_ROOT_DIR;
}

static UINT g_ErrorMode;

UINT WINAPI SetErrorMode(UINT mode)
{
	UINT old = g_ErrorMode;
	g_ErrorMode = mode;
	return old;
}

HFILE WINAPI OpenFile(LPCSTR path, LPOFSTRUCT ofs, UINT style)
{
	if (ofs)
	{
		memset(ofs, 0, sizeof(*ofs));
		ofs->cBytes = (BYTE)sizeof(*ofs);
		strncpy(ofs->szPathName, path, OFS_MAXPATHNAME - 1);
	}
	if (style & OF_EXIST)
	{
		struct stat st;
		if (stat(path, &st) == 0)
			return 1;
		nolf2_set_last_error(ERROR_FILE_NOT_FOUND);
		if (ofs)
			ofs->nErrCode = ERROR_FILE_NOT_FOUND;
		return HFILE_ERROR;
	}
	int fd = open(path, O_RDONLY);
	if (fd < 0)
	{
		nolf2_set_last_error(ERROR_FILE_NOT_FOUND);
		if (ofs)
			ofs->nErrCode = ERROR_FILE_NOT_FOUND;
		return HFILE_ERROR;
	}
	return fd;
}

// The data folder in Win32 form, ending in a backslash
static void DataDirWin32(char* out, size_t size)
{
	snprintf(out, size, "%s\\", NOLF2_DATA_DIR);
	for (char* p = out; *p; ++p)
		if (*p == '/')
			*p = '\\';
}

DWORD WINAPI GetModuleFileNameA(HMODULE module, LPSTR out, DWORD size)
{
	char path[MAX_PATH];
	const char* name = module ? nolf2_module_file_name(module) : NULL;
	if (module && !name)
	{
		nolf2_set_last_error(ERROR_MOD_NOT_FOUND);
		return 0;
	}
	if (name && (strchr(name, ':') || name[0] == '\\'))
	{
		strncpy(path, name, sizeof(path) - 1);
		path[sizeof(path) - 1] = 0;
	}
	else
	{
		DataDirWin32(path, sizeof(path));
		strncat(path, name ? name : "NOLF2.exe", sizeof(path) - strlen(path) - 1);
	}
	DWORD n = (DWORD)strlen(path);
	if (size == 0)
		return 0;
	if (n >= size)
	{
		memcpy(out, path, size - 1);
		out[size - 1] = 0;
		nolf2_set_last_error(ERROR_INSUFFICIENT_BUFFER);
		return size;
	}
	memcpy(out, path, n + 1);
	return n;
}

DWORD WINAPI GetTempPathA(DWORD size, LPSTR out)
{
	// The data folder's own temporary directory
	char path[MAX_PATH];
	DataDirWin32(path, sizeof(path));
	strncat(path, "temp\\", sizeof(path) - strlen(path) - 1);
	mkdir(path, 0777);
	DWORD n = (DWORD)strlen(path);
	if (n + 1 > size)
		return n + 1;
	memcpy(out, path, n + 1);
	return n;
}

UINT WINAPI GetTempFileNameA(LPCSTR dir, LPCSTR prefix, UINT unique, LPSTR out)
{
	// As Win32: <dir>\<first three letters of prefix><hex>.tmp; with unique 0
	// a number not yet used, and the file is created
	char pre[4] = { 0 };
	strncpy(pre, prefix ? prefix : "", 3);
	size_t dl = strlen(dir);
	const char* sep = (dl && dir[dl - 1] != '\\' && dir[dl - 1] != '/') ? "\\" : "";
	if (unique)
	{
		snprintf(out, MAX_PATH, "%s%s%s%X.tmp", dir, sep, pre, unique & 0xFFFF);
		return unique & 0xFFFF;
	}
	static UINT s_next = 0;
	if (!s_next)
		s_next = (GetTickCount() & 0xFFFF) | 1;
	for (int tries = 0; tries < 0x10000; ++tries)
	{
		UINT n = s_next++ & 0xFFFF;
		if (!n)
			continue;
		snprintf(out, MAX_PATH, "%s%s%s%X.tmp", dir, sep, pre, n);
		int fd = open(out, O_WRONLY | O_CREAT | O_EXCL, 0666);
		if (fd >= 0)
		{
			close(fd);
			return n;
		}
	}
	nolf2_set_last_error(ERROR_FILE_EXISTS);
	return 0;
}

// --- msvcrt directory functions

char* _getcwd(char* buffer, int maxlen)
{
	const char* cwd = nolf2_cwd();
	size_t n = strlen(cwd);
	if (!buffer)
	{
		buffer = (char*)malloc(maxlen > (int)n ? (size_t)maxlen : n + 1);
		if (!buffer)
			return NULL;
	}
	else if ((int)n + 1 > maxlen)
	{
		errno = ERANGE;
		return NULL;
	}
	memcpy(buffer, cwd, n + 1);
	return buffer;
}

int _chdir(const char* dirname)
{
	return nolf2_set_cwd(dirname);
}

BOOL WINAPI SetCurrentDirectoryA(LPCSTR path)
{
	if (nolf2_set_cwd(path) != 0)
	{
		nolf2_set_last_error_errno();
		return FALSE;
	}
	return TRUE;
}

int _mkdir(const char* dirname)
{
	return mkdir(dirname, 0777);
}

int _rmdir(const char* dirname)
{
	return rmdir(dirname);
}

// --- _findfirst: a Win32 pattern ("dir\\*.*") over readdir

struct FindState
{
	DIR* dir;
	char dirPath[MAX_PATH];
	char pattern[MAX_PATH];
	int dots; // "." and ".." still to report
};

// Win32 wildcard match, ignoring case; "*.*" matches every name
static bool WildMatch(const char* pat, const char* name)
{
	if (!strcmp(pat, "*.*") || !strcmp(pat, "*"))
		return true;
	while (*pat)
	{
		if (*pat == '*')
		{
			while (*pat == '*')
				++pat;
			if (!*pat)
				return true;
			for (const char* n = name; *n; ++n)
				if (WildMatch(pat, n))
					return true;
			// "x.*" also matches "x" (no extension), as on Windows
			return !strcmp(pat, ".*") || WildMatch(pat, "");
		}
		if (!*name)
			return !strcmp(pat, ".*") || !strcmp(pat, ".");
		if (*pat != '?' && tolower((unsigned char)*pat) != tolower((unsigned char)*name))
			return false;
		++pat;
		++name;
	}
	return !*name;
}

static void FillFind(FindState* s, const char* name, struct _finddata_t* info)
{
	char full[MAX_PATH * 2];
	struct stat st;
	memset(info, 0, sizeof(*info));
	strncpy(info->name, name, sizeof(info->name) - 1);
	snprintf(full, sizeof(full), "%s\\%s", s->dirPath, name);
	if (stat(full, &st) == 0)
	{
		info->attrib = S_ISDIR(st.st_mode) ? _A_SUBDIR : _A_ARCH;
		if (!(st.st_mode & S_IWUSR))
			info->attrib |= _A_RDONLY;
		info->size = S_ISDIR(st.st_mode) ? 0 : (_fsize_t)st.st_size;
		info->time_write = (long)st.st_mtime;
		info->time_access = (long)st.st_atime;
		info->time_create = (long)st.st_ctime;
	}
	else
	{
		info->attrib = _A_SUBDIR;
	}
}

static int FindNext(FindState* s, struct _finddata_t* info)
{
	while (s->dots > 0)
	{
		const char* d = (s->dots == 2) ? "." : "..";
		--s->dots;
		if (WildMatch(s->pattern, d))
		{
			FillFind(s, d, info);
			return 0;
		}
	}
	struct dirent* e;
	while ((e = readdir(s->dir)) != NULL)
	{
		if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
			continue;
		if (WildMatch(s->pattern, e->d_name))
		{
			FillFind(s, e->d_name, info);
			return 0;
		}
	}
	errno = ENOENT;
	return -1;
}

long _findfirst(const char* filespec, struct _finddata_t* info)
{
	FindState* s = (FindState*)calloc(1, sizeof(FindState));
	if (!s)
		return -1;
	const char* slash = NULL;
	for (const char* p = filespec; *p; ++p)
		if (*p == '\\' || *p == '/' || *p == ':')
			slash = p;
	if (slash)
	{
		size_t n = (size_t)(slash - filespec) + (*slash == ':' ? 1 : 0);
		if (n >= sizeof(s->dirPath))
			n = sizeof(s->dirPath) - 1;
		memcpy(s->dirPath, filespec, n);
		s->dirPath[n] = 0;
		strncpy(s->pattern, slash + 1, sizeof(s->pattern) - 1);
	}
	else
	{
		strcpy(s->dirPath, ".");
		strncpy(s->pattern, filespec, sizeof(s->pattern) - 1);
	}
	s->dir = opendir(s->dirPath[0] ? s->dirPath : "\\");
	if (!s->dir)
	{
		free(s);
		errno = ENOENT;
		return -1;
	}
	// Windows lists "." and ".." in every folder but a drive's root
	s->dots = 2;
	if (FindNext(s, info) != 0)
	{
		closedir(s->dir);
		free(s);
		return -1;
	}
	return (long)(intptr_t)s;
}

int _findnext(long handle, struct _finddata_t* info)
{
	if (handle == -1)
	{
		errno = EINVAL;
		return -1;
	}
	return FindNext((FindState*)(intptr_t)handle, info);
}

int _findclose(long handle)
{
	if (handle == -1)
	{
		errno = EINVAL;
		return -1;
	}
	FindState* s = (FindState*)(intptr_t)handle;
	closedir(s->dir);
	free(s);
	return 0;
}

// --- _splitpath / _makepath, as msvcrt

void _splitpath(const char* path, char* drive, char* dir, char* fname, char* ext)
{
	const char* p = path;
	if (drive)
		drive[0] = 0;
	if (p[0] && p[1] == ':')
	{
		if (drive)
		{
			drive[0] = p[0];
			drive[1] = ':';
			drive[2] = 0;
		}
		p += 2;
	}
	const char* lastSlash = NULL;
	const char* lastDot = NULL;
	for (const char* q = p; *q; ++q)
	{
		if (*q == '\\' || *q == '/')
		{
			lastSlash = q;
			lastDot = NULL;
		}
		else if (*q == '.')
			lastDot = q;
	}
	const char* nameStart = lastSlash ? lastSlash + 1 : p;
	if (dir)
	{
		size_t n = (size_t)(nameStart - p);
		memcpy(dir, p, n);
		dir[n] = 0;
	}
	const char* nameEnd = lastDot ? lastDot : nameStart + strlen(nameStart);
	if (fname)
	{
		size_t n = (size_t)(nameEnd - nameStart);
		memcpy(fname, nameStart, n);
		fname[n] = 0;
	}
	if (ext)
		strcpy(ext, lastDot ? lastDot : "");
}

void _makepath(char* path, const char* drive, const char* dir, const char* fname, const char* ext)
{
	path[0] = 0;
	if (drive && drive[0])
	{
		path[0] = drive[0];
		path[1] = ':';
		path[2] = 0;
	}
	if (dir && dir[0])
	{
		strcat(path, dir);
		char last = dir[strlen(dir) - 1];
		if (last != '\\' && last != '/')
			strcat(path, "\\");
	}
	if (fname)
		strcat(path, fname);
	if (ext && ext[0])
	{
		if (ext[0] != '.')
			strcat(path, ".");
		strcat(path, ext);
	}
}

// --- File handles (CreateFile)

namespace
{
const uint32_t kFileMagic = 0x46494C45; // "FILE"

struct FileHandle
{
	uint32_t magic;
	int fd;
};
} // namespace

bool nolf2_is_file_handle(HANDLE h)
{
	return h && h != INVALID_HANDLE_VALUE && ((FileHandle*)h)->magic == kFileMagic;
}

BOOL nolf2_close_file_handle(HANDLE h)
{
	FileHandle* f = (FileHandle*)h;
	int r = close(f->fd);
	f->magic = 0;
	free(f);
	return r == 0;
}

HANDLE WINAPI CreateFileA(LPCSTR path, DWORD access, DWORD, LPSECURITY_ATTRIBUTES, DWORD disposition, DWORD, HANDLE)
{
	int flags = (access & GENERIC_WRITE) ? ((access & GENERIC_READ) ? O_RDWR : O_WRONLY) : O_RDONLY;
	struct stat st;
	bool exists = stat(path, &st) == 0;
	switch (disposition)
	{
	case CREATE_NEW:
		if (exists)
		{
			nolf2_set_last_error(ERROR_FILE_EXISTS);
			return INVALID_HANDLE_VALUE;
		}
		flags |= O_CREAT;
		break;
	case CREATE_ALWAYS: flags |= O_CREAT | O_TRUNC; break;
	case OPEN_EXISTING: break;
	case OPEN_ALWAYS: flags |= O_CREAT; break;
	case TRUNCATE_EXISTING: flags |= O_TRUNC; break;
	}
	int fd = open(path, flags, 0666);
	if (fd < 0)
	{
		nolf2_set_last_error_errno();
		return INVALID_HANDLE_VALUE;
	}
	FileHandle* f = (FileHandle*)malloc(sizeof(FileHandle));
	f->magic = kFileMagic;
	f->fd = fd;
	// Win32 reports an existing file for OPEN_ALWAYS and CREATE_ALWAYS
	nolf2_set_last_error(exists && (disposition == OPEN_ALWAYS || disposition == CREATE_ALWAYS) ? ERROR_ALREADY_EXISTS : 0);
	return (HANDLE)f;
}

BOOL WINAPI ReadFile(HANDLE h, LPVOID buffer, DWORD size, LPDWORD done, LPVOID)
{
	if (!nolf2_is_file_handle(h))
	{
		nolf2_set_last_error(ERROR_INVALID_HANDLE);
		return FALSE;
	}
	DWORD total = 0;
	while (total < size)
	{
		ssize_t n = read(((FileHandle*)h)->fd, (char*)buffer + total, size - total);
		if (n < 0)
		{
			if (done)
				*done = total;
			nolf2_set_last_error_errno();
			return FALSE;
		}
		if (n == 0)
			break;
		total += (DWORD)n;
	}
	if (done)
		*done = total;
	return TRUE;
}

BOOL WINAPI WriteFile(HANDLE h, LPCVOID buffer, DWORD size, LPDWORD done, LPVOID)
{
	if (!nolf2_is_file_handle(h))
	{
		nolf2_set_last_error(ERROR_INVALID_HANDLE);
		return FALSE;
	}
	DWORD total = 0;
	while (total < size)
	{
		ssize_t n = write(((FileHandle*)h)->fd, (const char*)buffer + total, size - total);
		if (n <= 0)
		{
			if (done)
				*done = total;
			nolf2_set_last_error_errno();
			return FALSE;
		}
		total += (DWORD)n;
	}
	if (done)
		*done = total;
	return TRUE;
}

DWORD WINAPI SetFilePointer(HANDLE h, LONG distance, LONG* high, DWORD method)
{
	if (!nolf2_is_file_handle(h))
	{
		nolf2_set_last_error(ERROR_INVALID_HANDLE);
		return INVALID_FILE_SIZE;
	}
	off_t d = distance;
	if (high)
		d = (off_t)(((uint64_t)(uint32_t)*high << 32) | (uint32_t)distance);
	int whence = method == FILE_CURRENT ? SEEK_CUR : method == FILE_END ? SEEK_END : SEEK_SET;
	off_t r = lseek(((FileHandle*)h)->fd, d, whence);
	if (r < 0)
	{
		nolf2_set_last_error_errno();
		return INVALID_FILE_SIZE;
	}
	if (high)
		*high = (LONG)((uint64_t)r >> 32);
	return (DWORD)r;
}

DWORD WINAPI GetFileSize(HANDLE h, LPDWORD high)
{
	struct stat st;
	if (!nolf2_is_file_handle(h) || fstat(((FileHandle*)h)->fd, &st) != 0)
	{
		nolf2_set_last_error(ERROR_INVALID_HANDLE);
		return INVALID_FILE_SIZE;
	}
	if (high)
		*high = (DWORD)((uint64_t)st.st_size >> 32);
	return (DWORD)st.st_size;
}
