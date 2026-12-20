/*
FxSound
Copyright (C) 2025  FxSound LLC

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU Affero General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU Affero General Public License for more details.

You should have received a copy of the GNU Affero General Public License
along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

/*
 * Linux implementation of FileDate.cpp (file.h, "FileDate.cpp" section).
 *
 * Same API, implemented with stat()/statx()/utimensat() instead of CreateFile/GetFileTime.
 * FILETIME keeps its Windows meaning (100 ns ticks since 1601-01-01 UTC) so callers that
 * compare or store FILETIMEs behave the same.
 *
 * Creation time: statx() birth time when the filesystem provides it, otherwise the
 * modification time. Linux cannot set a file's creation time, so fileSetBackCreateTime*()
 * moves the modification time back instead.
 */

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include "codedefs.h"
#include "pt_defs.h"
#include "slout.h"
#include "pstr.h"
#include "File.h"

namespace
{
	const uint64_t kEpochDiff100ns = 116444736000000000ULL; // 1601-01-01 -> 1970-01-01

	FILETIME toFileTime(const struct timespec& ts)
	{
		uint64_t t = static_cast<uint64_t>(ts.tv_sec) * 10000000ULL + static_cast<uint64_t>(ts.tv_nsec) / 100ULL + kEpochDiff100ns;
		FILETIME ft;
		ft.dwLowDateTime = static_cast<DWORD>(t & 0xFFFFFFFFu);
		ft.dwHighDateTime = static_cast<DWORD>(t >> 32);
		return ft;
	}

	struct timespec fromFileTime(const FILETIME& ft)
	{
		uint64_t t = (static_cast<uint64_t>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
		t = t > kEpochDiff100ns ? t - kEpochDiff100ns : 0;
		struct timespec ts;
		ts.tv_sec = static_cast<time_t>(t / 10000000ULL);
		ts.tv_nsec = static_cast<long>((t % 10000000ULL) * 100ULL);
		return ts;
	}

	bool toPath(const wchar_t* w, char* out, size_t size)
	{
		return w != nullptr && fx_wide_to_utf8(w, out, size) == 0;
	}

	bool wideFromNarrow(const char* in, wchar_t* out)
	{
		return in != nullptr && pstrConvertToWideCharString(const_cast<char*>(in), out, PT_MAX_PATH_STRLEN) == OKAY;
	}

	bool setTimes(const wchar_t* wpath, const struct timespec* access, const struct timespec* modified)
	{
		char path[PATH_MAX];
		if (!toPath(wpath, path, sizeof(path)))
			return false;
		struct timespec times[2];
		times[0] = access != nullptr ? *access : timespec{0, UTIME_OMIT};
		times[1] = modified != nullptr ? *modified : timespec{0, UTIME_OMIT};
		return utimensat(AT_FDCWD, path, times, 0) == 0;
	}
}

int PT_DECLSPEC fileGetModifiedDate_Wide(wchar_t* wcp_fullpath, FILETIME* ftp_modified_date, CSlout* /*hp_slout*/)
{
	char path[PATH_MAX];
	struct stat st;
	if (ftp_modified_date == nullptr || !toPath(wcp_fullpath, path, sizeof(path)) || stat(path, &st) != 0)
		return NOT_OKAY;
	*ftp_modified_date = toFileTime(st.st_mtim);
	return OKAY;
}

int PT_DECLSPEC fileGetModifiedDate(char* cp_fullpath, FILETIME* ftp_modified_date, CSlout* hp_slout)
{
	wchar_t w[PT_MAX_PATH_STRLEN];
	if (!wideFromNarrow(cp_fullpath, w))
		return NOT_OKAY;
	return fileGetModifiedDate_Wide(w, ftp_modified_date, hp_slout);
}

int PT_DECLSPEC fileGetCreationDate_Wide(wchar_t* wcp_fullpath, FILETIME* ftp_creation_date, CSlout* /*hp_slout*/)
{
	char path[PATH_MAX];
	if (ftp_creation_date == nullptr || !toPath(wcp_fullpath, path, sizeof(path)))
		return NOT_OKAY;

	struct statx stx;
	if (statx(AT_FDCWD, path, 0, STATX_BTIME | STATX_MTIME, &stx) == 0)
	{
		const struct statx_timestamp& t = (stx.stx_mask & STATX_BTIME) ? stx.stx_btime : stx.stx_mtime;
		struct timespec ts;
		ts.tv_sec = static_cast<time_t>(t.tv_sec);
		ts.tv_nsec = static_cast<long>(t.tv_nsec);
		*ftp_creation_date = toFileTime(ts);
		return OKAY;
	}

	struct stat st;
	if (stat(path, &st) != 0)
		return NOT_OKAY;
	*ftp_creation_date = toFileTime(st.st_mtim);
	return OKAY;
}

int PT_DECLSPEC fileGetCreationDate(char* cp_fullpath, FILETIME* ftp_creation_date, CSlout* hp_slout)
{
	wchar_t w[PT_MAX_PATH_STRLEN];
	if (!wideFromNarrow(cp_fullpath, w))
		return NOT_OKAY;
	return fileGetCreationDate_Wide(w, ftp_creation_date, hp_slout);
}

int PT_DECLSPEC fileSetModifiedDate_Wide(wchar_t* wcp_fullpath, FILETIME* ftp_modified_date, CSlout* /*hp_slout*/)
{
	if (ftp_modified_date == nullptr)
		return NOT_OKAY;
	struct timespec ts = fromFileTime(*ftp_modified_date);
	return setTimes(wcp_fullpath, nullptr, &ts) ? OKAY : NOT_OKAY;
}

int PT_DECLSPEC fileSetModifiedDate(char* cp_fullpath, FILETIME* ftp_modified_date, CSlout* hp_slout)
{
	wchar_t w[PT_MAX_PATH_STRLEN];
	if (!wideFromNarrow(cp_fullpath, w))
		return NOT_OKAY;
	return fileSetModifiedDate_Wide(w, ftp_modified_date, hp_slout);
}

int PT_DECLSPEC fileSetBackCreateTime_Wide(wchar_t* wcp_fullpath, long l_time_back_in_secs, CSlout* /*hp_slout*/)
{
	struct timespec now;
	clock_gettime(CLOCK_REALTIME, &now);
	now.tv_sec -= l_time_back_in_secs;
	return setTimes(wcp_fullpath, nullptr, &now) ? OKAY : NOT_OKAY;
}

int PT_DECLSPEC fileSetBackCreateTime(char* cp_fullpath, long l_time_back_in_secs, CSlout* hp_slout)
{
	wchar_t w[PT_MAX_PATH_STRLEN];
	if (!wideFromNarrow(cp_fullpath, w))
		return NOT_OKAY;
	return fileSetBackCreateTime_Wide(w, l_time_back_in_secs, hp_slout);
}

int PT_DECLSPEC fileCompareDates_Wide(wchar_t* wcp_fullpath1, wchar_t* wcp_fullpath2, int* ip_first_file_newer, CSlout* hp_slout)
{
	// Same rule as Windows: each file's date is the later of its creation and modified times.
	FILETIME m1, m2, c1, c2;
	if (wcp_fullpath1 == nullptr || wcp_fullpath2 == nullptr)
		return NOT_OKAY;
	if (fileGetModifiedDate_Wide(wcp_fullpath1, &m1, hp_slout) != OKAY ||
		fileGetModifiedDate_Wide(wcp_fullpath2, &m2, hp_slout) != OKAY ||
		fileGetCreationDate_Wide(wcp_fullpath1, &c1, hp_slout) != OKAY ||
		fileGetCreationDate_Wide(wcp_fullpath2, &c2, hp_slout) != OKAY)
		return NOT_OKAY;

	const FILETIME& n1 = CompareFileTime(&c1, &m1) == -1 ? m1 : c1;
	const FILETIME& n2 = CompareFileTime(&c2, &m2) == -1 ? m2 : c2;
	*ip_first_file_newer = CompareFileTime(&n1, &n2) == -1 ? IS_FALSE : IS_TRUE;
	return OKAY;
}

int PT_DECLSPEC fileCompareDates(char* cp_fullpath1, char* cp_fullpath2, int* ip_first_file_newer, CSlout* hp_slout)
{
	wchar_t w1[PT_MAX_PATH_STRLEN], w2[PT_MAX_PATH_STRLEN];
	if (!wideFromNarrow(cp_fullpath1, w1) || !wideFromNarrow(cp_fullpath2, w2))
		return NOT_OKAY;
	return fileCompareDates_Wide(w1, w2, ip_first_file_newer, hp_slout);
}

int PT_DECLSPEC fileTouch_Wide(wchar_t* wcp_file_fullpath, CSlout* /*hp_slout*/)
{
	// Like the Windows version, the file must already exist.
	char path[PATH_MAX];
	if (!toPath(wcp_file_fullpath, path, sizeof(path)))
		return NOT_OKAY;
	return utimensat(AT_FDCWD, path, nullptr, 0) == 0 ? OKAY : NOT_OKAY;
}

int PT_DECLSPEC fileTouch(char* cp_file_fullpath, CSlout* hp_slout)
{
	wchar_t w[PT_MAX_PATH_STRLEN];
	if (!wideFromNarrow(cp_file_fullpath, w))
		return NOT_OKAY;
	return fileTouch_Wide(w, hp_slout);
}

int PT_DECLSPEC fileGetModifiedDateString_Wide(wchar_t* wcp_fullpath, wchar_t* wcp_formatted_datetime, CSlout* /*hp_slout*/)
{
	// Same layout as the Windows version, in local time: "3/1/2006 7:45:11 PM".
	char path[PATH_MAX];
	struct stat st;
	if (wcp_formatted_datetime == nullptr || !toPath(wcp_fullpath, path, sizeof(path)) || stat(path, &st) != 0)
		return NOT_OKAY;
	struct tm lt;
	if (localtime_r(&st.st_mtime, &lt) == nullptr)
		return NOT_OKAY;
	int hour12 = lt.tm_hour % 12 == 0 ? 12 : lt.tm_hour % 12;
	::swprintf(wcp_formatted_datetime, PT_MAX_GENERIC_STRLEN, L"%d/%d/%d %d:%02d:%02d %ls",
		lt.tm_mon + 1, lt.tm_mday, lt.tm_year + 1900, hour12, lt.tm_min, lt.tm_sec, lt.tm_hour < 12 ? L"AM" : L"PM");
	return OKAY;
}

int PT_DECLSPEC fileGetModifiedDateString(char* cp_fullpath, char* cp_formatted_datetime, CSlout* hp_slout)
{
	wchar_t w[PT_MAX_PATH_STRLEN];
	wchar_t formatted[PT_MAX_GENERIC_STRLEN];
	if (cp_formatted_datetime == nullptr || !wideFromNarrow(cp_fullpath, w))
		return NOT_OKAY;
	if (fileGetModifiedDateString_Wide(w, formatted, hp_slout) != OKAY)
		return NOT_OKAY;
	if (pstrConvertWideCharStringToAnsiCharString(formatted, cp_formatted_datetime, PT_MAX_GENERIC_STRLEN) != OKAY)
		return NOT_OKAY;
	return OKAY;
}
