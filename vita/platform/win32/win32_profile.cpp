// kernel32's .ini functions (launcher.ini, the modern build's settings), as
// Win32 documents them: names without case, values trimmed and unquoted, a
// NULL section or key lists the names, a NULL value or key deletes. The
// file's other lines (comments, blank lines) are kept when writing.

#include <windows.h>

#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

#include <string>
#include <vector>

static std::string Trim(const std::string& s)
{
	size_t a = 0, b = s.size();
	while (a < b && isspace((unsigned char)s[a]))
		++a;
	while (b > a && isspace((unsigned char)s[b - 1]))
		--b;
	return s.substr(a, b - a);
}

static bool ReadLines(LPCSTR file, std::vector<std::string>& lines)
{
	FILE* f = fopen(file, "rb");
	if (!f)
		return false;
	std::string cur;
	int c;
	while ((c = fgetc(f)) != EOF)
	{
		if (c == '\n')
		{
			if (!cur.empty() && cur.back() == '\r')
				cur.pop_back();
			lines.push_back(cur);
			cur.clear();
		}
		else
			cur += (char)c;
	}
	if (!cur.empty())
		lines.push_back(cur);
	fclose(f);
	return true;
}

// "[name]" -> name
static bool SectionName(const std::string& line, std::string& name)
{
	std::string t = Trim(line);
	if (t.size() < 2 || t[0] != '[')
		return false;
	size_t end = t.find(']');
	if (end == std::string::npos)
		return false;
	name = Trim(t.substr(1, end - 1));
	return true;
}

// "key=value" -> key, value
static bool KeyValue(const std::string& line, std::string& key, std::string& value)
{
	std::string t = Trim(line);
	if (t.empty() || t[0] == ';')
		return false;
	size_t eq = t.find('=');
	if (eq == std::string::npos)
		return false;
	key = Trim(t.substr(0, eq));
	value = Trim(t.substr(eq + 1));
	return true;
}

// Copy a list of names, each ended by a NUL, the list by a second NUL
static DWORD CopyList(const std::vector<std::string>& names, LPSTR out, DWORD size)
{
	if (size < 2)
	{
		if (size)
			out[0] = 0;
		return 0;
	}
	DWORD n = 0;
	for (const std::string& name : names)
	{
		for (char c : name)
		{
			if (n + 2 >= size)
			{
				out[n] = 0;
				out[n + 1] = 0;
				return size - 2;
			}
			out[n++] = c;
		}
		if (n + 2 >= size)
		{
			out[n] = 0;
			out[n + 1] = 0;
			return size - 2;
		}
		out[n++] = 0;
	}
	out[n] = 0;
	return n;
}

static DWORD CopyValue(const std::string& value, LPSTR out, DWORD size)
{
	if (!size)
		return 0;
	DWORD n = (DWORD)value.size();
	if (n > size - 1)
		n = size - 1;
	memcpy(out, value.data(), n);
	out[n] = 0;
	return n;
}

DWORD WINAPI GetPrivateProfileStringA(LPCSTR section, LPCSTR key, LPCSTR def, LPSTR out, DWORD size, LPCSTR file)
{
	std::vector<std::string> lines;
	bool have = file && ReadLines(file, lines);

	if (!section)
	{
		std::vector<std::string> names;
		std::string name;
		for (const std::string& l : lines)
			if (SectionName(l, name))
				names.push_back(name);
		return CopyList(names, out, size);
	}

	std::vector<std::string> keys;
	bool inSection = false;
	std::string name, k, v;
	for (const std::string& l : lines)
	{
		if (SectionName(l, name))
		{
			inSection = !strcasecmp(name.c_str(), section);
			continue;
		}
		if (!inSection || !KeyValue(l, k, v))
			continue;
		if (!key)
			keys.push_back(k);
		else if (!strcasecmp(k.c_str(), key))
		{
			// A value in matching quotes loses them
			if (v.size() >= 2 && (v[0] == '"' || v[0] == '\'') && v.back() == v[0])
				v = v.substr(1, v.size() - 2);
			return CopyValue(v, out, size);
		}
	}
	if (!key && have)
		return CopyList(keys, out, size);

	// The default, without its trailing blanks
	std::string d = def ? def : "";
	while (!d.empty() && isspace((unsigned char)d.back()))
		d.pop_back();
	return CopyValue(d, out, size);
}

BOOL WINAPI WritePrivateProfileStringA(LPCSTR section, LPCSTR key, LPCSTR value, LPCSTR file)
{
	if (!section || !file)
		return FALSE;
	std::vector<std::string> lines;
	ReadLines(file, lines);

	// Find the section: [start, end) holds its lines after the header
	int header = -1, end = (int)lines.size();
	std::string name, k, v;
	for (int i = 0; i < (int)lines.size(); ++i)
	{
		if (SectionName(lines[i], name))
		{
			if (header >= 0)
			{
				end = i;
				break;
			}
			if (!strcasecmp(name.c_str(), section))
				header = i;
		}
	}

	if (!key)
	{
		// Delete the whole section
		if (header >= 0)
			lines.erase(lines.begin() + header, lines.begin() + end);
	}
	else
	{
		int at = -1;
		if (header >= 0)
			for (int i = header + 1; i < end; ++i)
				if (KeyValue(lines[i], k, v) && !strcasecmp(k.c_str(), key))
				{
					at = i;
					break;
				}
		if (!value)
		{
			if (at >= 0)
				lines.erase(lines.begin() + at);
		}
		else
		{
			std::string line = std::string(key) + "=" + value;
			if (at >= 0)
				lines[at] = line;
			else if (header >= 0)
			{
				// After the section's last non-blank line
				int pos = end;
				while (pos > header + 1 && Trim(lines[pos - 1]).empty())
					--pos;
				lines.insert(lines.begin() + pos, line);
			}
			else
			{
				lines.push_back(std::string("[") + section + "]");
				lines.push_back(line);
			}
		}
	}

	FILE* f = fopen(file, "wb");
	if (!f)
		return FALSE;
	for (const std::string& l : lines)
	{
		fwrite(l.data(), 1, l.size(), f);
		fwrite("\r\n", 1, 2, f);
	}
	return fclose(f) == 0;
}
