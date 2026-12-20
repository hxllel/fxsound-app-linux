/*
 * Linux compatibility layer for the FxSound DSP engine (DfxDsp) and its utility code.
 *
 * This directory is only on the include path of the Linux build (dsp/CMakeLists.txt).
 * The small headers next to this one (windows.h, crtdbg.h, ...) stand in for the Windows
 * SDK/CRT headers the sources include and all forward here.
 *
 * Only what the DSP sources actually use is provided. Nothing here talks to the system
 * audio stack; that lives in audiopassthru/src/linux.
 */
#ifndef FXSOUND_PLATFORM_LINUX_H
#define FXSOUND_PLATFORM_LINUX_H

#if !defined(_WIN32)

#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <wctype.h>
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

/* ---- Basic Win32 types ---------------------------------------------------------------- */
typedef int BOOL;
typedef unsigned char BYTE;
typedef unsigned short WORD;
typedef uint32_t DWORD;
typedef int32_t LONG;
typedef uint32_t ULONG;
typedef uint32_t UINT;
typedef int INT;
typedef short SHORT;
typedef unsigned short USHORT;
typedef char CHAR;
typedef unsigned char UCHAR;
typedef float FLOAT;
typedef wchar_t WCHAR;
typedef wchar_t TCHAR;
typedef char *LPSTR;
typedef const char *LPCSTR;
typedef wchar_t *LPWSTR;
typedef const wchar_t *LPCWSTR;
typedef wchar_t *LPTSTR;
typedef const wchar_t *LPCTSTR;
typedef void *LPVOID;
typedef const void *LPCVOID;
typedef void *HANDLE;
typedef void *HWND;
typedef void *HINSTANCE;
typedef void *HMODULE;
typedef void *HKEY;
typedef void *HDC;
typedef DWORD *LPDWORD;
typedef BYTE *LPBYTE;
typedef BOOL *LPBOOL;
typedef long LRESULT;
typedef intptr_t WPARAM;
typedef intptr_t LPARAM;
typedef intptr_t INT_PTR;
typedef uintptr_t UINT_PTR;
typedef intptr_t LONG_PTR;
typedef uintptr_t ULONG_PTR;
typedef uintptr_t DWORD_PTR;
typedef int64_t LONGLONG;
typedef uint64_t ULONGLONG;
#define __int64 long long /* allows "unsigned __int64" like MSVC */
typedef long HRESULT;

typedef struct _FILETIME { DWORD dwLowDateTime; DWORD dwHighDateTime; } FILETIME, *PFILETIME, *LPFILETIME;
static inline LONG CompareFileTime(const FILETIME *a, const FILETIME *b)
{
	uint64_t x = ((uint64_t)a->dwHighDateTime << 32) | a->dwLowDateTime;
	uint64_t y = ((uint64_t)b->dwHighDateTime << 32) | b->dwLowDateTime;
	return x < y ? -1 : (x > y ? 1 : 0);
}
typedef struct _SYSTEMTIME { WORD wYear, wMonth, wDayOfWeek, wDay, wHour, wMinute, wSecond, wMilliseconds; } SYSTEMTIME, *LPSYSTEMTIME;
typedef struct _SECURITY_ATTRIBUTES { DWORD nLength; LPVOID lpSecurityDescriptor; BOOL bInheritHandle; } SECURITY_ATTRIBUTES, *LPSECURITY_ATTRIBUTES;

#ifndef TRUE
#define TRUE 1
#endif
#ifndef FALSE
#define FALSE 0
#endif
#ifndef MAX_PATH
#define MAX_PATH 260
#endif
#ifndef _MAX_PATH
#define _MAX_PATH 260
#endif
#ifndef _MAX_DRIVE
#define _MAX_DRIVE 3
#endif
#ifndef _MAX_DIR
#define _MAX_DIR 256
#endif
#ifndef _MAX_FNAME
#define _MAX_FNAME 256
#endif
#ifndef _MAX_EXT
#define _MAX_EXT 256
#endif

#define WINAPI
#define CALLBACK
#define APIENTRY
#define __stdcall
#define __cdecl
#define __declspec(x)
#define _T(x) L##x
#define TEXT(x) L##x

#define LOWORD(l) ((WORD)(((DWORD_PTR)(l)) & 0xffff))
#define HIWORD(l) ((WORD)((((DWORD_PTR)(l)) >> 16) & 0xffff))
#define LOBYTE(w) ((BYTE)(((DWORD_PTR)(w)) & 0xff))
#define HIBYTE(w) ((BYTE)((((DWORD_PTR)(w)) >> 8) & 0xff))
#define MAKELONG(a, b) ((LONG)(((WORD)(((DWORD_PTR)(a)) & 0xffff)) | ((DWORD)((WORD)(((DWORD_PTR)(b)) & 0xffff))) << 16))

/* ---- Message boxes: there is no UI in the engine on Linux, report to stderr ------------- */
#define MB_OK 0x0
#define MB_OKCANCEL 0x1
#define MB_YESNO 0x4
#define MB_ICONERROR 0x10
#define MB_ICONSTOP 0x10
#define MB_ICONWARNING 0x30
#define MB_ICONEXCLAMATION 0x30
#define MB_ICONINFORMATION 0x40
#define MB_TASKMODAL 0x2000
#define MB_SYSTEMMODAL 0x1000
#define MB_SETFOREGROUND 0x10000
#define MB_TOPMOST 0x40000
#define IDOK 1
#define IDCANCEL 2
#define IDYES 6
#define IDNO 7

static inline int MessageBoxA(HWND, const char *text, const char *caption, UINT)
{
	fprintf(stderr, "[%s] %s\n", caption ? caption : "FxSound", text ? text : "");
	return IDOK;
}
static inline int MessageBoxW(HWND, const wchar_t *text, const wchar_t *caption, UINT)
{
	fprintf(stderr, "[%ls] %ls\n", caption ? caption : L"FxSound", text ? text : L"");
	return IDOK;
}
#define MessageBox MessageBoxW

static inline void OutputDebugStringA(const char *s) { fprintf(stderr, "%s", s ? s : ""); }
static inline void OutputDebugStringW(const wchar_t *s) { fprintf(stderr, "%ls", s ? s : L""); }
#define OutputDebugString OutputDebugStringW

/* Dynamic libraries: the DSP never loads any on Linux. */
static inline HMODULE LoadLibraryW(const wchar_t *) { return NULL; }
static inline HMODULE LoadLibraryA(const char *) { return NULL; }
static inline BOOL FreeLibrary(HMODULE) { return TRUE; }
static inline void *GetProcAddress(HMODULE, const char *) { return NULL; }
#define LoadLibrary LoadLibraryW

static inline void Sleep(DWORD ms) { usleep((useconds_t)ms * 1000u); }

/* ---- CRT wide-character and string helpers ------------------------------------------- */
static inline int _wtoi(const wchar_t *s) { return (int)wcstol(s, NULL, 10); }
static inline long _wtol(const wchar_t *s) { return wcstol(s, NULL, 10); }
#ifdef __cplusplus
double fx_wtof_c_locale(const wchar_t *s); /* defined after the locale helpers below */
static inline double _wtof(const wchar_t *s) { return fx_wtof_c_locale(s); }
#else
static inline double _wtof(const wchar_t *s) { return wcstod(s, NULL); }
#endif

#define _stricmp strcasecmp
#define _strnicmp strncasecmp
#define stricmp strcasecmp
#define strnicmp strncasecmp
#define _wcsicmp wcscasecmp
#define _wcsnicmp wcsncasecmp
#define wcsicmp wcscasecmp
#define _snprintf snprintf
#define _vsnprintf vsnprintf
#define _snwprintf swprintf
#define _strdup strdup
#define wcstok_s wcstok /* same 3-argument form as C99 wcstok */
#define strtok_s strtok_r
#define _wcsdup wcsdup
#define _unlink unlink
#define _access access
#define _getcwd getcwd
#define _fileno fileno
#define _isnan isnan
#define _finite isfinite
#define _hypot hypot

#include <strings.h>

static inline wchar_t *_wcslwr(wchar_t *s) { for (wchar_t *p = s; p && *p; ++p) *p = (wchar_t)towlower(*p); return s; }
static inline wchar_t *_wcsupr(wchar_t *s) { for (wchar_t *p = s; p && *p; ++p) *p = (wchar_t)towupper(*p); return s; }
static inline char *_strlwr(char *s) { for (char *p = s; p && *p; ++p) *p = (char)tolower((unsigned char)*p); return s; }
static inline char *_strupr(char *s) { for (char *p = s; p && *p; ++p) *p = (char)toupper((unsigned char)*p); return s; }
#define strlwr _strlwr
#define strupr _strupr

static inline char *_itoa(int v, char *buf, int radix)
{
	if (radix == 16) sprintf(buf, "%x", v); else sprintf(buf, "%d", v);
	return buf;
}
#define itoa _itoa
static inline wchar_t *_itow(int v, wchar_t *buf, int radix)
{
	if (radix == 16) swprintf(buf, 34, L"%x", v); else swprintf(buf, 34, L"%d", v);
	return buf;
}

/* ---- More CRT / Win32 file helpers --------------------------------------------------- */
typedef int errno_t;
#define _stat64i32 stat
#define _stati64 stat
#define _wstati64 fx_wstat
#define _wstat64i32 fx_wstat

static inline const wchar_t *_wcserror(int err)
{
	static __thread wchar_t buf[256];
	const char *msg = strerror(err);
	size_t n = mbstowcs(buf, msg, 255);
	if (n == (size_t)-1) n = 0;
	buf[n] = L'\0';
	return buf;
}

#define S_OK 0
#define E_FAIL ((HRESULT)0x80004005L)
#define SUCCEEDED(hr) (((HRESULT)(hr)) >= 0)
#define FAILED(hr) (((HRESULT)(hr)) < 0)

static inline DWORD GetLastError(void) { return (DWORD)errno; }

#define FORMAT_MESSAGE_FROM_SYSTEM 0x00001000
#define FORMAT_MESSAGE_IGNORE_INSERTS 0x00000200
static inline DWORD FormatMessageW(DWORD, const void *, DWORD code, DWORD, wchar_t *buf, DWORD size, void *)
{
	if (buf == NULL || size == 0) return 0;
	size_t n = mbstowcs(buf, strerror((int)code), size - 1);
	if (n == (size_t)-1) n = 0;
	buf[n] = L'\0';
	return (DWORD)n;
}
#define FormatMessage FormatMessageW

typedef struct _GUID { uint32_t Data1; uint16_t Data2; uint16_t Data3; uint8_t Data4[8]; } GUID;
static inline HRESULT CoCreateGuid(GUID *g)
{
	FILE *f = fopen("/dev/urandom", "rb");
	if (f == NULL) return E_FAIL;
	size_t got = fread(g, 1, sizeof(*g), f);
	fclose(f);
	if (got != sizeof(*g)) return E_FAIL;
	g->Data3 = (uint16_t)((g->Data3 & 0x0FFF) | 0x4000); /* version 4 */
	g->Data4[0] = (uint8_t)((g->Data4[0] & 0x3F) | 0x80); /* RFC 4122 variant */
	return S_OK;
}
/* "{XXXXXXXX-XXXX-XXXX-XXXX-XXXXXXXXXXXX}": returns characters written including the terminator, 0 if it does not fit. */
static inline int StringFromGUID2(GUID g, wchar_t *buf, int size)
{
	if (size < 39) return 0;
	swprintf(buf, (size_t)size, L"{%08X-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X}",
		g.Data1, g.Data2, g.Data3, g.Data4[0], g.Data4[1], g.Data4[2], g.Data4[3], g.Data4[4], g.Data4[5], g.Data4[6], g.Data4[7]);
	return 39;
}

/* ---- MultiByteToWideChar / WideCharToMultiByte -------------------------------------
 * Linux text is UTF-8, so CP_ACP and CP_UTF8 are both treated as UTF-8. Returns the number
 * of characters written (or needed, when the output size is 0), including the terminator
 * when the input length is -1, like Win32.
 */
#define CP_ACP 0
#define CP_UTF8 65001
#define MB_PRECOMPOSED 0x1
static inline int MultiByteToWideChar(UINT, DWORD, const char *src, int src_len, wchar_t *dst, int dst_len)
{
	const unsigned char *p = (const unsigned char *)src;
	const unsigned char *end = src_len < 0 ? NULL : p + src_len;
	int n = 0;
	for (;;)
	{
		if (end ? p >= end : *p == 0)
		{
			if (src_len < 0) { if (dst_len > 0) { if (n >= dst_len) return 0; dst[n] = L'\0'; } n++; }
			return n;
		}
		uint32_t cp; int extra;
		if (*p < 0x80) { cp = *p; extra = 0; }
		else if ((*p >> 5) == 0x6) { cp = *p & 0x1F; extra = 1; }
		else if ((*p >> 4) == 0xE) { cp = *p & 0x0F; extra = 2; }
		else if ((*p >> 3) == 0x1E) { cp = *p & 0x07; extra = 3; }
		else { cp = 0xFFFD; extra = 0; }
		++p;
		for (int i = 0; i < extra; ++i)
		{
			if ((end && p >= end) || (*p >> 6) != 0x2) { cp = 0xFFFD; break; }
			cp = (cp << 6) | (*p++ & 0x3F);
		}
		if (dst_len > 0) { if (n >= dst_len) return 0; dst[n] = (wchar_t)cp; }
		n++;
	}
}
static inline int WideCharToMultiByte(UINT, DWORD, const wchar_t *src, int src_len, char *dst, int dst_len, const char *, BOOL *)
{
	int n = 0;
	for (int i = 0; src_len < 0 || i < src_len; ++i)
	{
		uint32_t cp = (uint32_t)src[i];
		char buf[4]; int len;
		if (cp < 0x80) { buf[0] = (char)cp; len = 1; }
		else if (cp < 0x800) { buf[0] = (char)(0xC0 | (cp >> 6)); buf[1] = (char)(0x80 | (cp & 0x3F)); len = 2; }
		else if (cp < 0x10000) { buf[0] = (char)(0xE0 | (cp >> 12)); buf[1] = (char)(0x80 | ((cp >> 6) & 0x3F)); buf[2] = (char)(0x80 | (cp & 0x3F)); len = 3; }
		else { buf[0] = (char)(0xF0 | (cp >> 18)); buf[1] = (char)(0x80 | ((cp >> 12) & 0x3F)); buf[2] = (char)(0x80 | ((cp >> 6) & 0x3F)); buf[3] = (char)(0x80 | (cp & 0x3F)); len = 4; }
		if (dst_len > 0) { if (n + len > dst_len) return 0; memcpy(dst + n, buf, (size_t)len); }
		n += len;
		if (src_len < 0 && cp == 0) break;
	}
	return n;
}

/* Converts a wide path to UTF-8 for the POSIX file APIs. Returns 0 on success. */
static inline int fx_wide_to_utf8(const wchar_t *w, char *out, size_t out_size)
{
	size_t n = wcstombs(out, w, out_size);
	if (n == (size_t)-1 || n >= out_size) { if (out_size) out[0] = '\0'; return -1; }
	return 0;
}

#define _stat stat
#define _wstat fx_wstat
static inline int fx_wstat(const wchar_t *path, struct stat *st)
{
	char p[4096];
	if (fx_wide_to_utf8(path, p, sizeof(p)) != 0) { errno = ENAMETOOLONG; return -1; }
	return stat(p, st);
}

static inline FILE *_wfopen(const wchar_t *path, const wchar_t *mode)
{
	char p[4096], m[16];
	if (fx_wide_to_utf8(path, p, sizeof(p)) != 0 || fx_wide_to_utf8(mode, m, sizeof(m)) != 0) return NULL;
	return fopen(p, m);
}
static inline int _wfopen_s(FILE **fp, const wchar_t *path, const wchar_t *mode)
{
	*fp = _wfopen(path, mode);
	return *fp ? 0 : (errno ? errno : ENOENT);
}
static inline int _wremove(const wchar_t *path)
{
	char p[4096];
	if (fx_wide_to_utf8(path, p, sizeof(p)) != 0) return -1;
	return remove(p);
}
static inline int _wrename(const wchar_t *from, const wchar_t *to)
{
	char a[4096], b[4096];
	if (fx_wide_to_utf8(from, a, sizeof(a)) != 0 || fx_wide_to_utf8(to, b, sizeof(b)) != 0) return -1;
	return rename(a, b);
}
static inline int _wunlink(const wchar_t *path) { return _wremove(path); }
static inline BOOL PathFileExistsW(const wchar_t *path) { struct stat st; return fx_wstat(path, &st) == 0; }
#define PathFileExists PathFileExistsW
static inline BOOL CreateDirectoryW(const wchar_t *path, LPSECURITY_ATTRIBUTES)
{
	char p[4096];
	if (fx_wide_to_utf8(path, p, sizeof(p)) != 0) return FALSE;
	return mkdir(p, 0755) == 0;
}
#define CreateDirectory CreateDirectoryW
static inline int _wmkdir(const wchar_t *path)
{
	char p[4096];
	if (fx_wide_to_utf8(path, p, sizeof(p)) != 0) return -1;
	return mkdir(p, 0755);
}

/* _wsplitpath / _splitpath: no drive letters on Linux; drive is always empty. */
static inline void _wsplitpath(const wchar_t *path, wchar_t *drive, wchar_t *dir, wchar_t *fname, wchar_t *ext)
{
	const wchar_t *slash = wcsrchr(path, L'/');
	const wchar_t *bslash = wcsrchr(path, L'\\');
	if (bslash && (!slash || bslash > slash)) slash = bslash;
	const wchar_t *base = slash ? slash + 1 : path;
	const wchar_t *dot = wcsrchr(base, L'.');
	if (!dot) dot = base + wcslen(base);
	if (drive) drive[0] = L'\0';
	if (dir) { size_t n = (size_t)(base - path); wmemcpy(dir, path, n); dir[n] = L'\0'; }
	if (fname) { size_t n = (size_t)(dot - base); wmemcpy(fname, base, n); fname[n] = L'\0'; }
	if (ext) wcscpy(ext, dot);
}
static inline void _splitpath(const char *path, char *drive, char *dir, char *fname, char *ext)
{
	const char *slash = strrchr(path, '/');
	const char *bslash = strrchr(path, '\\');
	if (bslash && (!slash || bslash > slash)) slash = bslash;
	const char *base = slash ? slash + 1 : path;
	const char *dot = strrchr(base, '.');
	if (!dot) dot = base + strlen(base);
	if (drive) drive[0] = '\0';
	if (dir) { size_t n = (size_t)(base - path); memcpy(dir, path, n); dir[n] = '\0'; }
	if (fname) { size_t n = (size_t)(dot - base); memcpy(fname, base, n); fname[n] = '\0'; }
	if (ext) strcpy(ext, dot);
}

/* ---- MSVC wide printf/scanf semantics ------------------------------------------------
 * In MSVC's wide functions "%s"/"%c" take wchar_t strings/chars and "%S"/"%C" take narrow
 * ones. C99/glibc is the opposite ("%s" is narrow, "%ls" is wide). The sources were written
 * for MSVC, so every call is routed through a wrapper that rewrites the format first.
 * MSVC also accepts swprintf(array, fmt, ...) with the size deduced from the array; the
 * template overload below does the same.
 */
#ifdef __cplusplus
#include <cstdarg>
#include <cwchar>
#include <cstdio>
#include <string>
#include <vector>
#include <map>

#include <locale.h>

namespace fxcompat
{
	enum { kFmtMax = 1024 };

	/* Numbers in presets and registry values must use '.', whatever the user's locale.
	 * Windows' CRT starts in the "C" locale and FxSound never changes it; on Linux a UI
	 * toolkit may call setlocale(LC_ALL, ""), which would make "%g" write/read "62,5".
	 * The wrappers below switch the calling thread to "C" for the duration of the call. */
	inline locale_t cLocale()
	{
		static locale_t loc = newlocale(LC_ALL_MASK, "C", (locale_t)0);
		return loc;
	}
	struct CLocaleScope
	{
		locale_t previous;
		CLocaleScope() : previous(uselocale(cLocale())) {}
		~CLocaleScope() { uselocale(previous); }
	};

	/* Returns fmt rewritten to C99 conventions in out, or fmt itself if it does not fit. */
	inline const wchar_t *translateFormat(const wchar_t *fmt, wchar_t *out, size_t out_size, bool scanf_mode)
	{
		size_t o = 0;
		const wchar_t *p = fmt;
		while (*p)
		{
			if (o + 4 >= out_size)
				return fmt;
			if (*p != L'%') { out[o++] = *p++; continue; }
			out[o++] = *p++;
			if (*p == L'%') { out[o++] = *p++; continue; }
			while (*p && wcschr(L"-+ #0123456789.*", *p) && o + 4 < out_size)
				out[o++] = *p++;
			if (scanf_mode && *p == L'[')
				continue; /* character class: copied verbatim by the main loop */
			if (*p == L'h' && (p[1] == L's' || p[1] == L'c')) { ++p; out[o++] = *p++; continue; }          /* %hs: narrow */
			if (*p == L'l' && (p[1] == L's' || p[1] == L'c')) { out[o++] = *p++; out[o++] = *p++; continue; } /* %ls: wide */
			if (*p == L'w' && (p[1] == L's' || p[1] == L'c')) { ++p; out[o++] = L'l'; out[o++] = *p++; continue; }
			if (*p == L's' || *p == L'c') { out[o++] = L'l'; out[o++] = *p++; continue; }                    /* MSVC wide */
			if (*p == L'S') { out[o++] = L's'; ++p; continue; }                                              /* MSVC narrow */
			if (*p == L'C') { out[o++] = L'c'; ++p; continue; }
			if (p[0] == L'I' && p[1] == L'6' && p[2] == L'4') { out[o++] = L'l'; out[o++] = L'l'; p += 3; continue; }
		}
		out[o] = L'\0';
		return out;
	}

	inline int vswprintfMsvc(wchar_t *buf, size_t size, const wchar_t *fmt, va_list ap)
	{
		wchar_t f[kFmtMax];
		CLocaleScope c_locale;
		int r = ::vswprintf(buf, size, translateFormat(fmt, f, kFmtMax, false), ap);
		if (r < 0 && size > 0)
			buf[size - 1] = L'\0'; /* truncated: keep it terminated like MSVC */
		return r;
	}
}

inline double fx_wtof_c_locale(const wchar_t *s)
{
	fxcompat::CLocaleScope c_locale;
	return wcstod(s, NULL);
}

inline int fx_swprintf(wchar_t *buf, size_t size, const wchar_t *fmt, ...)
{
	va_list ap; va_start(ap, fmt);
	int r = fxcompat::vswprintfMsvc(buf, size, fmt, ap);
	va_end(ap);
	return r;
}
template <size_t N>
inline int fx_swprintf(wchar_t (&buf)[N], const wchar_t *fmt, ...)
{
	va_list ap; va_start(ap, fmt);
	int r = fxcompat::vswprintfMsvc(buf, N, fmt, ap);
	va_end(ap);
	return r;
}
inline int fx_vswprintf(wchar_t *buf, size_t size, const wchar_t *fmt, va_list ap)
{
	return fxcompat::vswprintfMsvc(buf, size, fmt, ap);
}
/* ---- Text files ----------------------------------------------------------------------
 * MSVC lets a FILE be read and written with both narrow (fgets) and wide (fgetws, fwprintf)
 * calls, and text mode turns "\r\n" into "\n". glibc fixes a stream's orientation on first
 * use (after one fgetws, fgets fails without consuming anything) and never strips "\r".
 * valsRead() mixes both, and presets saved on Windows have "\r\n" line ends.
 * So every stream stays byte oriented: wide calls read/write UTF-8 through the narrow API,
 * and line reads drop a "\r" before the "\n" like Windows text mode.
 */
inline void fx_strip_cr(char *line)
{
	size_t n = strlen(line);
	if (n >= 2 && line[n - 2] == '\r' && line[n - 1] == '\n') { line[n - 2] = '\n'; line[n - 1] = '\0'; }
}

inline char *fx_fgets(char *buf, int size, FILE *fp)
{
	char *r = ::fgets(buf, size, fp);
	if (r != NULL)
		fx_strip_cr(buf);
	return r;
}

inline wchar_t *fx_fgetws(wchar_t *buf, int size, FILE *fp)
{
	/* At most size-1 bytes, so the decoded line always fits in size wide characters. */
	char line[8192];
	if (size <= 0)
		return NULL;
	int bytes = size < (int)sizeof(line) ? size : (int)sizeof(line);
	if (::fgets(line, bytes, fp) == NULL)
		return NULL;
	fx_strip_cr(line);
	if (MultiByteToWideChar(CP_UTF8, 0, line, -1, buf, size) == 0)
		buf[0] = L'\0';
	return buf;
}

inline int fx_fputws(const wchar_t *str, FILE *fp)
{
	int need = WideCharToMultiByte(CP_UTF8, 0, str, -1, NULL, 0, NULL, NULL);
	std::string out((size_t)(need > 0 ? need : 1), '\0');
	WideCharToMultiByte(CP_UTF8, 0, str, -1, &out[0], need, NULL, NULL);
	return ::fputs(out.c_str(), fp) < 0 ? -1 : 0;
}

inline int fx_fwprintf(FILE *fp, const wchar_t *fmt, ...)
{
	wchar_t f[fxcompat::kFmtMax];
	const wchar_t *cfmt = fxcompat::translateFormat(fmt, f, fxcompat::kFmtMax, false);
	std::wstring text(1024, L'\0');
	fxcompat::CLocaleScope c_locale;
	for (;;)
	{
		va_list ap; va_start(ap, fmt);
		int r = ::vswprintf(&text[0], text.size(), cfmt, ap);
		va_end(ap);
		if (r >= 0) { text.resize((size_t)r); break; }
		if (text.size() >= (1u << 20)) return -1;
		text.assign(text.size() * 4, L'\0');
	}
	return fx_fputws(text.c_str(), fp) < 0 ? -1 : (int)text.size();
}

inline int fx_swscanf(const wchar_t *str, const wchar_t *fmt, ...)
{
	wchar_t f[fxcompat::kFmtMax];
	fxcompat::CLocaleScope c_locale;
	va_list ap; va_start(ap, fmt);
	int r = ::vswscanf(str, fxcompat::translateFormat(fmt, f, fxcompat::kFmtMax, true), ap);
	va_end(ap);
	return r;
}

/* MSVC wsprintf: no size argument, output is capped at 1024 characters. */
template <size_t N>
inline int fx_wsprintf(wchar_t (&buf)[N], const wchar_t *fmt, ...)
{
	va_list ap; va_start(ap, fmt);
	int r = fxcompat::vswprintfMsvc(buf, N < 1025 ? N : 1025, fmt, ap);
	va_end(ap);
	return r;
}
inline int fx_wsprintf(wchar_t *buf, const wchar_t *fmt, ...)
{
	va_list ap; va_start(ap, fmt);
	int r = fxcompat::vswprintfMsvc(buf, 1025, fmt, ap);
	va_end(ap);
	return r;
}

#define swprintf fx_swprintf
#define swprintf_s fx_swprintf
#define wsprintf fx_wsprintf
#define wsprintfW fx_wsprintf
#define vswprintf fx_vswprintf
#define fwprintf fx_fwprintf
#define fgetws fx_fgetws
#define fputws fx_fputws
#define fgets fx_fgets
/* <cstdio>/<cwchar> were included above, so std:: names must resolve to the wrappers too. */
namespace std { using ::fx_fgets; using ::fx_fgetws; using ::fx_fputws; using ::fx_fwprintf; using ::fx_swprintf; using ::fx_swscanf; using ::fx_vswprintf; }
#define swscanf fx_swscanf
#endif /* __cplusplus */

/* ---- crtdbg.h ------------------------------------------------------------------------- */
#define _ASSERT(expr) ((void)0)
#define _ASSERTE(expr) ((void)0)
#define _CrtCheckMemory() (1)
#define _CrtSetDbgFlag(f) (0)
#define _CrtDumpMemoryLeaks() (0)

#endif /* !_WIN32 */
#endif /* FXSOUND_PLATFORM_LINUX_H */
