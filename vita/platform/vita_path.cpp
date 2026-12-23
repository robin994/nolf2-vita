// See vita_path.h.

#include "vita_path.h"

#include <errno.h>
#include <string.h>
#include <stdio.h>
#include <stdarg.h>
#include <fcntl.h>
#include <dirent.h>
#include <unistd.h>
#include <sys/stat.h>

#include <map>
#include <mutex>
#include <string>

extern "C" int __real_stat(const char*, struct stat*);

static char g_cwd[512] = NOLF2_DATA_DIR;

const char* nolf2_cwd(void)
{
	return g_cwd;
}

// A Vita path has its device before the first colon ("ux0:"); a Windows
// one has a drive letter ("C:")
static bool HasVitaDevice(const char* p)
{
	const char* colon = strchr(p, ':');
	if (!colon || colon - p < 2)
		return false;
	for (const char* q = p; q < colon; ++q)
		if (*q == '/' || *q == '\\')
			return false;
	return true;
}

char* nolf2_path(const char* path, char* out, size_t size)
{
	char buf[1024];
	size_t n;
	if (!path)
		path = "";

	// The root the path starts from
	const char* rest = path;
	if (HasVitaDevice(path))
	{
		buf[0] = 0;
	}
	else if (((path[0] >= 'A' && path[0] <= 'Z') || (path[0] >= 'a' && path[0] <= 'z')) && path[1] == ':')
	{
		strcpy(buf, NOLF2_DATA_DIR);
		rest = path + 2;
	}
	else if (path[0] == '\\' || path[0] == '/')
	{
		strcpy(buf, NOLF2_DATA_DIR);
	}
	else
	{
		strcpy(buf, g_cwd);
	}
	n = strlen(buf);

	// Append the components, resolving "." and ".."
	const char* p = rest;
	while (*p)
	{
		while (*p == '\\' || *p == '/')
			++p;
		if (!*p)
			break;
		const char* end = p;
		while (*end && *end != '\\' && *end != '/')
			++end;
		size_t len = (size_t)(end - p);
		if (len == 1 && p[0] == '.')
		{
		}
		else if (len == 2 && p[0] == '.' && p[1] == '.')
		{
			char* slash = strrchr(buf, '/');
			char* colon = strchr(buf, ':');
			if (slash && (!colon || slash > colon))
			{
				*slash = 0;
				n = (size_t)(slash - buf);
			}
			else if (colon && colon[1])
			{
				colon[1] = 0;
				n = (size_t)(colon + 1 - buf);
			}
		}
		else
		{
			if (n + 1 + len + 1 > sizeof(buf))
			{
				errno = ENAMETOOLONG;
				return NULL;
			}
			if (n > 0 && buf[n - 1] != ':' && buf[n - 1] != '/')
				buf[n++] = '/';
			memcpy(buf + n, p, len);
			n += len;
			buf[n] = 0;
		}
		p = end;
	}
	if (n == 0 || buf[n - 1] == ':')
	{
		// "ux0:" alone is the device root
		if (n + 2 > sizeof(buf))
		{
			errno = ENAMETOOLONG;
			return NULL;
		}
		buf[n++] = '/';
		buf[n] = 0;
	}

	if (n + 1 > size)
	{
		errno = ENAMETOOLONG;
		return NULL;
	}
	memcpy(out, buf, n + 1);
	return out;
}

int nolf2_set_cwd(const char* path)
{
	char t[sizeof(g_cwd)];
	struct stat st;
	if (!nolf2_path(path, t, sizeof(t)))
		return -1;
	if (__real_stat(t, &st) != 0 || !S_ISDIR(st.st_mode))
	{
		errno = ENOENT;
		return -1;
	}
	size_t n = strlen(t);
	if (n > 1 && t[n - 1] == '/' && t[n - 2] != ':')
		t[n - 1] = 0;
	strcpy(g_cwd, t);
	return 0;
}

static std::mutex g_DirMutex;
static std::map<std::string, bool> g_DirMissing;

// With the lock. A folder of one that is missing is missing too: only the
// first of them is looked for
static bool DirMissing(const std::string& dir)
{
	const std::map<std::string, bool>::iterator it = g_DirMissing.find(dir);
	if (it != g_DirMissing.end())
		return it->second;
	const size_t slash = dir.rfind('/');
	bool missing = slash != std::string::npos && slash > 0 && dir[slash - 1] != ':' && DirMissing(dir.substr(0, slash));
	if (!missing)
	{
		struct stat st;
		missing = __real_stat(dir.c_str(), &st) != 0 && errno == ENOENT;
	}
	return g_DirMissing[dir] = missing;
}

bool nolf2_dir_missing(const char* file)
{
	char t[1024];
	if (!nolf2_path(file, t, sizeof(t)))
		return false;
	char* slash = strrchr(t, '/');
	if (!slash || slash == t || slash[-1] == ':')
		return false;
	*slash = 0;
	for (char* p = t; *p; ++p)
		if (*p >= 'A' && *p <= 'Z')
			*p += 'a' - 'A';
	std::lock_guard<std::mutex> lock(g_DirMutex);
	return DirMissing(t);
}

// The C library's path functions, translating first (--wrap at the link)

#define PATH(var, src)                              \
	char var[1024];                                 \
	if (!nolf2_path((src), var, sizeof(var)))       \
		return -1;

extern "C" {

FILE* __real_fopen(const char*, const char*);
FILE* __real_freopen(const char*, const char*, FILE*);
int __real_open(const char*, int, ...);
int __real_stat(const char*, struct stat*);
int __real_remove(const char*);
int __real_rename(const char*, const char*);
int __real_mkdir(const char*, mode_t);
int __real_rmdir(const char*);
int __real_unlink(const char*);
int __real_access(const char*, int);
DIR* __real_opendir(const char*);

FILE* __wrap_fopen(const char* path, const char* mode)
{
	char t[1024];
	if (!nolf2_path(path, t, sizeof(t)))
		return NULL;
	return __real_fopen(t, mode);
}

FILE* __wrap_freopen(const char* path, const char* mode, FILE* f)
{
	char t[1024];
	if (path && !nolf2_path(path, t, sizeof(t)))
		return NULL;
	return __real_freopen(path ? t : NULL, mode, f);
}

int __wrap_open(const char* path, int flags, ...)
{
	PATH(t, path);
	va_list ap;
	va_start(ap, flags);
	int mode = (flags & O_CREAT) ? va_arg(ap, int) : 0;
	va_end(ap);
	return __real_open(t, flags, mode);
}

int __wrap_stat(const char* path, struct stat* st)
{
	PATH(t, path);
	return __real_stat(t, st);
}

int __wrap_remove(const char* path)
{
	PATH(t, path);
	return __real_remove(t);
}

int __wrap_rename(const char* from, const char* to)
{
	PATH(a, from);
	PATH(b, to);
	return __real_rename(a, b);
}

int __wrap_mkdir(const char* path, mode_t mode)
{
	PATH(t, path);
	const int r = __real_mkdir(t, mode);
	std::lock_guard<std::mutex> lock(g_DirMutex);
	g_DirMissing.clear();
	return r;
}

int __wrap_rmdir(const char* path)
{
	PATH(t, path);
	return __real_rmdir(t);
}

int __wrap_unlink(const char* path)
{
	PATH(t, path);
	return __real_unlink(t);
}

int __wrap_access(const char* path, int mode)
{
	PATH(t, path);
	return __real_access(t, mode);
}

DIR* __wrap_opendir(const char* path)
{
	char t[1024];
	if (!nolf2_path(path, t, sizeof(t)))
		return NULL;
	return __real_opendir(t);
}

int __wrap_chdir(const char* path)
{
	return nolf2_set_cwd(path);
}

char* __wrap_getcwd(char* buf, size_t size)
{
	size_t n = strlen(g_cwd);
	if (!buf || size < n + 1)
	{
		errno = ERANGE;
		return NULL;
	}
	memcpy(buf, g_cwd, n + 1);
	return buf;
}

} // extern "C"
