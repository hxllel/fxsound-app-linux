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
 * Linux implementation of the reg module (reg.h).
 *
 * Windows keeps DSP state (EQ bands, effect values, preset folders...) in the registry.
 * On Linux the same API is backed by a small text file so the callers stay unchanged:
 *
 *   $FXSOUND_REGISTRY_FILE                 if set (used by tests for a clean, isolated store)
 *   $XDG_CONFIG_HOME/FxSound/registry.txt  otherwise
 *   ~/.config/FxSound/registry.txt         if XDG_CONFIG_HOME is not set
 *
 * One value per line, UTF-8:   <root> TAB <key path> TAB <value name> TAB <S|D> TAB <data>
 * ("" value name = the key's default value, like RegQueryValueEx(hkey, L"")).
 * Key paths and value names are case-insensitive, as in the Windows registry.
 * Every change rewrites the file atomically (temp file + rename).
 */

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <cwctype>
#include <map>
#include <mutex>
#include <string>
#include <sys/stat.h>
#include <tuple>
#include <unistd.h>

#include "codedefs.h"
#include "slout.h"
#include "reg.h"

namespace
{
	struct Value
	{
		bool is_dword = false;
		std::wstring str;
		unsigned long dword = 0;
	};

	// (root, lower-cased key path, lower-cased value name) -> value
	typedef std::tuple<int, std::wstring, std::wstring> Key;

	std::mutex g_mutex;
	std::map<Key, Value> g_values;
	std::map<Key, std::wstring> g_display_path; // original spelling of key paths and names, for the file
	bool g_loaded = false;

	std::wstring lower(const std::wstring& s)
	{
		std::wstring out(s);
		for (auto& c : out)
			c = static_cast<wchar_t>(std::towlower(c));
		return out;
	}

	// Normalizes "A\\B\\" and "A/B" to "a\b".
	std::wstring normPath(const wchar_t* path)
	{
		std::wstring p = path != nullptr ? path : L"";
		for (auto& c : p)
			if (c == L'/')
				c = L'\\';
		while (!p.empty() && p.back() == L'\\')
			p.pop_back();
		while (!p.empty() && p.front() == L'\\')
			p.erase(0, 1);
		return p;
	}

	std::string toUtf8(const std::wstring& w)
	{
		std::string out;
		for (wchar_t wc : w)
		{
			uint32_t cp = static_cast<uint32_t>(wc);
			if (cp < 0x80) out.push_back(static_cast<char>(cp));
			else if (cp < 0x800) { out.push_back(static_cast<char>(0xC0 | (cp >> 6))); out.push_back(static_cast<char>(0x80 | (cp & 0x3F))); }
			else if (cp < 0x10000) { out.push_back(static_cast<char>(0xE0 | (cp >> 12))); out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F))); out.push_back(static_cast<char>(0x80 | (cp & 0x3F))); }
			else { out.push_back(static_cast<char>(0xF0 | (cp >> 18))); out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F))); out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F))); out.push_back(static_cast<char>(0x80 | (cp & 0x3F))); }
		}
		return out;
	}

	std::wstring fromUtf8(const std::string& s)
	{
		std::wstring out;
		size_t i = 0;
		while (i < s.size())
		{
			unsigned char c = static_cast<unsigned char>(s[i]);
			uint32_t cp; int extra;
			if (c < 0x80) { cp = c; extra = 0; }
			else if ((c >> 5) == 0x6) { cp = c & 0x1F; extra = 1; }
			else if ((c >> 4) == 0xE) { cp = c & 0x0F; extra = 2; }
			else if ((c >> 3) == 0x1E) { cp = c & 0x07; extra = 3; }
			else { cp = 0xFFFD; extra = 0; }
			++i;
			for (int k = 0; k < extra && i < s.size(); ++k, ++i)
				cp = (cp << 6) | (static_cast<unsigned char>(s[i]) & 0x3F);
			out.push_back(static_cast<wchar_t>(cp));
		}
		return out;
	}

	std::string escape(const std::string& s)
	{
		std::string out;
		for (char c : s)
		{
			if (c == '\\') out += "\\\\";
			else if (c == '\t') out += "\\t";
			else if (c == '\n') out += "\\n";
			else if (c == '\r') out += "\\r";
			else out.push_back(c);
		}
		return out;
	}

	std::string unescape(const std::string& s)
	{
		std::string out;
		for (size_t i = 0; i < s.size(); ++i)
		{
			if (s[i] == '\\' && i + 1 < s.size())
			{
				char n = s[++i];
				out.push_back(n == 't' ? '\t' : n == 'n' ? '\n' : n == 'r' ? '\r' : n);
			}
			else
				out.push_back(s[i]);
		}
		return out;
	}

	std::string storePath()
	{
		if (const char* f = std::getenv("FXSOUND_REGISTRY_FILE"))
			if (*f)
				return f;
		std::string base;
		if (const char* x = std::getenv("XDG_CONFIG_HOME"))
			if (*x)
				base = x;
		if (base.empty())
		{
			const char* home = std::getenv("HOME");
			base = std::string(home != nullptr ? home : ".") + "/.config";
		}
		return base + "/FxSound/registry.txt";
	}

	void makeParentDirs(const std::string& file)
	{
		for (size_t pos = 1; (pos = file.find('/', pos)) != std::string::npos; ++pos)
			mkdir(file.substr(0, pos).c_str(), 0755); // EEXIST is fine
	}

	void loadLocked()
	{
		if (g_loaded)
			return;
		g_loaded = true;

		FILE* f = std::fopen(storePath().c_str(), "r");
		if (f == nullptr)
			return;

		char buf[8192];
		std::string line;
		while (std::fgets(buf, sizeof(buf), f) != nullptr)
		{
			line += buf;
			if (line.empty() || line.back() != '\n')
				continue; // long line: keep reading
			line.pop_back();

			std::string fields[5];
			size_t start = 0;
			int n = 0;
			for (; n < 4; ++n)
			{
				size_t tab = line.find('\t', start);
				if (tab == std::string::npos)
					break;
				fields[n] = line.substr(start, tab - start);
				start = tab + 1;
			}
			if (n == 4)
			{
				fields[4] = line.substr(start);
				std::wstring path = fromUtf8(unescape(fields[1]));
				std::wstring name = fromUtf8(unescape(fields[2]));
				Key key(std::atoi(fields[0].c_str()), lower(path), lower(name));
				Value v;
				v.is_dword = (fields[3] == "D");
				if (v.is_dword)
					v.dword = std::strtoul(fields[4].c_str(), nullptr, 10);
				else
					v.str = fromUtf8(unescape(fields[4]));
				g_values[key] = v;
				g_display_path[key] = path + L'\t' + name;
			}
			line.clear();
		}
		std::fclose(f);
	}

	bool saveLocked()
	{
		std::string path = storePath();
		makeParentDirs(path);
		std::string tmp = path + ".tmp";

		FILE* f = std::fopen(tmp.c_str(), "w");
		if (f == nullptr)
			return false;

		for (const auto& kv : g_values)
		{
			const std::wstring& display = g_display_path[kv.first];
			size_t tab = display.find(L'\t');
			std::wstring p = display.substr(0, tab);
			std::wstring n = tab == std::wstring::npos ? L"" : display.substr(tab + 1);
			std::fprintf(f, "%d\t%s\t%s\t%s\t", std::get<0>(kv.first),
				escape(toUtf8(p)).c_str(), escape(toUtf8(n)).c_str(), kv.second.is_dword ? "D" : "S");
			if (kv.second.is_dword)
				std::fprintf(f, "%lu\n", kv.second.dword);
			else
				std::fprintf(f, "%s\n", escape(toUtf8(kv.second.str)).c_str());
		}

		bool ok = std::fflush(f) == 0;
		ok = (std::fclose(f) == 0) && ok;
		if (!ok || std::rename(tmp.c_str(), path.c_str()) != 0)
		{
			std::remove(tmp.c_str());
			return false;
		}
		return true;
	}

	bool validClass(int c)
	{
		return c == REG_CLASSES_ROOT || c == REG_LOCAL_MACHINE || c == REG_USERS || c == REG_CURRENT_USER;
	}

	int setValue(int key_class, const wchar_t* key_path, const wchar_t* value_name, const Value& v)
	{
		if (!validClass(key_class) || key_path == nullptr)
			return NOT_OKAY;
		std::wstring path = normPath(key_path);
		std::wstring name = value_name != nullptr ? value_name : L"";
		Key key(key_class, lower(path), lower(name));

		std::lock_guard<std::mutex> lock(g_mutex);
		loadLocked();
		auto it = g_values.find(key);
		if (it != g_values.end() && it->second.is_dword == v.is_dword && it->second.dword == v.dword && it->second.str == v.str)
			return OKAY; // unchanged: skip the disk write
		g_values[key] = v;
		g_display_path[key] = path + L'\t' + name;
		return saveLocked() ? OKAY : NOT_OKAY;
	}

	bool getValue(int key_class, const wchar_t* key_path, const wchar_t* value_name, Value* out)
	{
		if (!validClass(key_class) || key_path == nullptr)
			return false;
		Key key(key_class, lower(normPath(key_path)), lower(value_name != nullptr ? value_name : L""));

		std::lock_guard<std::mutex> lock(g_mutex);
		loadLocked();
		auto it = g_values.find(key);
		if (it == g_values.end())
			return false;
		*out = it->second;
		return true;
	}

	// Copies a string value like RegQueryValueEx: the buffer size is in bytes and must hold
	// the terminator; if it does not fit, the value is reported as missing.
	bool copyString(const Value& v, wchar_t* out, unsigned long buffer_bytes)
	{
		if (v.is_dword || out == nullptr)
			return false;
		size_t need = (v.str.size() + 1) * sizeof(wchar_t);
		if (need > buffer_bytes)
			return false;
		std::wmemcpy(out, v.str.c_str(), v.str.size() + 1);
		return true;
	}

	// Removes a key, its values and (when recursive) every subkey below it.
	int removeKey(int key_class, const wchar_t* key_path, bool recursive)
	{
		if (!validClass(key_class) || key_path == nullptr)
			return NOT_OKAY;
		std::wstring path = lower(normPath(key_path));
		std::wstring prefix = path + L'\\';

		std::lock_guard<std::mutex> lock(g_mutex);
		loadLocked();
		bool changed = false;
		for (auto it = g_values.begin(); it != g_values.end();)
		{
			const std::wstring& p = std::get<1>(it->first);
			bool match = std::get<0>(it->first) == key_class &&
				(p == path || (recursive && p.compare(0, prefix.size(), prefix) == 0));
			if (match)
			{
				g_display_path.erase(it->first);
				it = g_values.erase(it);
				changed = true;
			}
			else
				++it;
		}
		if (!changed)
			return OKAY;
		return saveLocked() ? OKAY : NOT_OKAY;
	}

	std::wstring widen(const char* s)
	{
		return fromUtf8(s != nullptr ? s : "");
	}
}

/* ---- Default value of a key (regWithoutKeyname.cpp) ------------------------------------ */

int PT_DECLSPEC regCreateKey_Wide(int i_key_class, wchar_t* wcp_keyname, wchar_t* wcp_data)
{
	if (wcp_data == nullptr)
		return NOT_OKAY;
	Value v;
	v.str = wcp_data;
	return setValue(i_key_class, wcp_keyname, L"", v);
}

int PT_DECLSPEC regCreateKey(int i_key_class, char* cp_keyname, char* cp_data)
{
	if (cp_keyname == nullptr || cp_data == nullptr)
		return NOT_OKAY;
	std::wstring key = widen(cp_keyname), data = widen(cp_data);
	return regCreateKey_Wide(i_key_class, &key[0], &data[0]);
}

int PT_DECLSPEC regCreateKeyTest_Wide(int i_key_class, wchar_t* wcp_keyname, wchar_t* wcp_data, int* ip_success_flag)
{
	*ip_success_flag = IS_FALSE;
	if (wcp_keyname == nullptr || wcp_data == nullptr)
		return NOT_OKAY;
	if (regCreateKey_Wide(i_key_class, wcp_keyname, wcp_data) == OKAY)
		*ip_success_flag = IS_TRUE;
	return OKAY;
}

int PT_DECLSPEC regReadKey_Wide(int i_key_class, wchar_t* wcp_keyname, int* ip_key_exists_flag, wchar_t* wcp_data, unsigned long ul_buffer_size)
{
	*ip_key_exists_flag = IS_FALSE;
	if (wcp_keyname == nullptr || !validClass(i_key_class))
		return NOT_OKAY;
	Value v;
	if (getValue(i_key_class, wcp_keyname, L"", &v) && copyString(v, wcp_data, ul_buffer_size))
		*ip_key_exists_flag = IS_TRUE;
	return OKAY;
}

int PT_DECLSPEC regReadKey(int i_key_class, char* cp_keyname, int* ip_key_exists_flag, char* cp_data, unsigned long ul_buffer_size)
{
	*ip_key_exists_flag = IS_FALSE;
	if (cp_keyname == nullptr || !validClass(i_key_class))
		return NOT_OKAY;
	std::wstring key = widen(cp_keyname);
	Value v;
	if (getValue(i_key_class, key.c_str(), L"", &v) && !v.is_dword)
	{
		std::string data = toUtf8(v.str);
		if (data.size() + 1 <= ul_buffer_size)
		{
			std::memcpy(cp_data, data.c_str(), data.size() + 1);
			*ip_key_exists_flag = IS_TRUE;
		}
	}
	return OKAY;
}

int PT_DECLSPEC regRemoveKey_Wide(int i_key_class, wchar_t* wcp_keyname)
{
	return removeKey(i_key_class, wcp_keyname, false);
}

int PT_DECLSPEC regRemoveKey(int i_key_class, char* cp_keyname)
{
	if (cp_keyname == nullptr)
		return NOT_OKAY;
	std::wstring key = widen(cp_keyname);
	return removeKey(i_key_class, key.c_str(), false);
}

int PT_DECLSPEC regReadRegisteredOwner_Wide(wchar_t* wcp_owner, int i_max_length)
{
	if (wcp_owner == nullptr || i_max_length <= 0)
		return NOT_OKAY;
	const char* user = std::getenv("USER");
	std::wstring owner = (user != nullptr && *user) ? widen(user) : std::wstring(REG_REGISTERED_OWNER_DEFAULT_VALUE_WIDE);
	std::wcsncpy(wcp_owner, owner.c_str(), static_cast<size_t>(i_max_length) - 1);
	wcp_owner[i_max_length - 1] = L'\0';
	return OKAY;
}

int PT_DECLSPEC regReadRegisteredOwner(char* cp_owner, int i_max_length)
{
	if (cp_owner == nullptr || i_max_length <= 0)
		return NOT_OKAY;
	const char* user = std::getenv("USER");
	std::snprintf(cp_owner, static_cast<size_t>(i_max_length), "%s", (user != nullptr && *user) ? user : "default");
	return OKAY;
}

/* ---- Named values (regWithKeyname.cpp) ------------------------------------------------- */

int PT_DECLSPEC regCreateKeyWithKeyname_Dword_Wide(int i_key_class, wchar_t* wcp_subkey, wchar_t* wcp_keyname, unsigned long ul_value)
{
	if (wcp_keyname == nullptr)
		return NOT_OKAY;
	Value v;
	v.is_dword = true;
	v.dword = ul_value;
	return setValue(i_key_class, wcp_subkey, wcp_keyname, v);
}

int PT_DECLSPEC regCreateKeyWithKeyname_String_Wide(int i_key_class, wchar_t* wcp_subkey, wchar_t* wcp_keyname, wchar_t* wcp_value)
{
	if (wcp_keyname == nullptr || wcp_value == nullptr)
		return NOT_OKAY;
	Value v;
	v.str = wcp_value;
	return setValue(i_key_class, wcp_subkey, wcp_keyname, v);
}

int PT_DECLSPEC regReadKeyWithKeyname_String_Wide(int i_key_class, wchar_t* wcp_subkey, wchar_t* wcp_keyname, int* ip_key_exists_flag, wchar_t* wcp_value, unsigned long ul_buffer_size)
{
	*ip_key_exists_flag = IS_FALSE;
	if (wcp_subkey == nullptr || wcp_keyname == nullptr || !validClass(i_key_class))
		return NOT_OKAY;
	Value v;
	if (getValue(i_key_class, wcp_subkey, wcp_keyname, &v) && copyString(v, wcp_value, ul_buffer_size))
		*ip_key_exists_flag = IS_TRUE;
	return OKAY;
}

int PT_DECLSPEC regReadKeyWithKeyname_Dword_Wide(int i_key_class, wchar_t* wcp_subkey, wchar_t* wcp_keyname, int* ip_key_exists_flag, unsigned long* ulp_value)
{
	*ip_key_exists_flag = IS_FALSE;
	if (wcp_subkey == nullptr || wcp_keyname == nullptr || !validClass(i_key_class))
		return NOT_OKAY;
	Value v;
	if (getValue(i_key_class, wcp_subkey, wcp_keyname, &v) && v.is_dword)
	{
		*ulp_value = v.dword;
		*ip_key_exists_flag = IS_TRUE;
	}
	return OKAY;
}

/* ---- regRecursiveDelete.cpp ------------------------------------------------------------ */

int PT_DECLSPEC regRecursiveDeleteFolder_Wide(int i_key_class, wchar_t* wcp_folder)
{
	return removeKey(i_key_class, wcp_folder, true);
}
