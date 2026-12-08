#pragma once

#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>
#include <string_view>

// The small JSON the app's own files use: objects, arrays, strings, numbers, and booleans.

inline std::string jsonString(const std::string& s) {
	std::string out = "\"";
	for (unsigned char c : s) {
		if (c == '"' || c == '\\') {
			out += '\\';
			out += static_cast<char>(c);
		} else if (c < 0x20) {
			char buf[8];
			std::snprintf(buf, sizeof buf, "\\u%04x", c);
			out += buf;
		} else {
			out += static_cast<char>(c);
		}
	}
	return out + "\"";
}

// Enough digits that reading the text back gives the same float.
inline std::string jsonFloat(float v) {
	char buf[64];
	auto res =
		std::to_chars(buf, buf + sizeof buf, v, std::chars_format::general, std::numeric_limits<float>::max_digits10);
	if (res.ec != std::errc()) return "0";
	return {buf, res.ptr};
}

// Writes the whole file or leaves the old one: the text goes to a temporary file that then replaces it.
inline bool writeTextFile(const std::filesystem::path& path, const std::string& text) {
	std::error_code ec;
	std::filesystem::create_directories(path.parent_path(), ec);
	if (ec) return false;
	std::filesystem::path tmp = path;
	tmp += ".tmp";
	{
		std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
		if (!out) return false;
		out << text;
		if (!out) return false;
	}
	std::filesystem::rename(tmp, path, ec);
	if (ec) {
		std::filesystem::remove(tmp);
		return false;
	}
	return true;
}

// False when the file cannot be read.
inline bool readTextFile(const std::filesystem::path& path, std::string& text) {
	std::ifstream in(path, std::ios::binary);
	if (!in) return false;
	text.assign(std::istreambuf_iterator<char>(in), {});
	return true;
}

// Reads JSON one value at a time. Every read skips the whitespace before it and returns false on bad input.
class JsonReader {
public:
	explicit JsonReader(std::string_view text) : in(text) {}

	// True when only whitespace is left.
	bool done() {
		skip();
		return i == in.size();
	}
	bool peek(char c) {
		skip();
		return i < in.size() && in[i] == c;
	}
	bool eat(char c) {
		if (!peek(c)) return false;
		++i;
		return true;
	}
	bool parseString(std::string& out) {
		if (!eat('"')) return false;
		out.clear();
		while (i < in.size()) {
			char c = in[i++];
			if (c == '"') return true;
			if (c != '\\') {
				if (static_cast<unsigned char>(c) < 0x20) return false;
				out += c;
				continue;
			}
			if (i >= in.size()) return false;
			char e = in[i++];
			if (e == 'u') {
				if (i + 4 > in.size()) return false;
				int code = 0;
				for (int k = 0; k < 4; ++k) {
					char h = in[i++];
					code <<= 4;
					if (h >= '0' && h <= '9')
						code += h - '0';
					else if (h >= 'a' && h <= 'f')
						code += h - 'a' + 10;
					else if (h >= 'A' && h <= 'F')
						code += h - 'A' + 10;
					else
						return false;
				}
				if (code < 0x80)
					out += static_cast<char>(code);
				else if (code < 0x800) {
					out += static_cast<char>(0xc0 | (code >> 6));
					out += static_cast<char>(0x80 | (code & 0x3f));
				} else {
					out += static_cast<char>(0xe0 | (code >> 12));
					out += static_cast<char>(0x80 | ((code >> 6) & 0x3f));
					out += static_cast<char>(0x80 | (code & 0x3f));
				}
			} else if (e == '"' || e == '\\' || e == '/')
				out += e;
			else if (e == 'n')
				out += '\n';
			else if (e == 't')
				out += '\t';
			else if (e == 'r')
				out += '\r';
			else
				return false;
		}
		return false;
	}
	bool parseNumber(double& out) {
		skip();
		if (i >= in.size()) return false;
		const char* begin = in.data() + i;
		char* end = nullptr;
		out = std::strtod(begin, &end);
		if (end == begin || !std::isfinite(out)) return false;
		i += static_cast<size_t>(end - begin);
		return true;
	}
	bool parseBool(bool& out) {
		skip();
		if (in.substr(i, 4) == "true") {
			i += 4;
			out = true;
			return true;
		}
		if (in.substr(i, 5) == "false") {
			i += 5;
			out = false;
			return true;
		}
		return false;
	}
	bool skipValue() {
		skip();
		if (i >= in.size()) return false;
		char c = in[i];
		if (c == '"') {
			std::string ignored;
			return parseString(ignored);
		}
		if (c == 't' || c == 'f') {
			bool ignored;
			return parseBool(ignored);
		}
		if (c == 'n' && in.substr(i, 4) == "null") {
			i += 4;
			return true;
		}
		if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) {
			double ignored;
			return parseNumber(ignored);
		}
		if (c == '[') return skipList('[', ']');
		if (c == '{') return skipList('{', '}');
		return false;
	}

	// Reads the members of an object, calling member(key) with the reader at each value. member reads or skips
	// that value and returns false to stop.
	template <class Member> bool parseObject(Member member) {
		if (!eat('{')) return false;
		if (eat('}')) return true;
		for (;;) {
			std::string key;
			if (!parseString(key) || !eat(':') || !member(key)) return false;
			if (eat(',')) continue;
			return eat('}');
		}
	}
	// Reads the items of an array, calling item() with the reader at each one.
	template <class Item> bool parseArray(Item item) {
		if (!eat('[')) return false;
		if (eat(']')) return true;
		for (;;) {
			if (!item()) return false;
			if (eat(',')) continue;
			return eat(']');
		}
	}

private:
	std::string_view in;
	size_t i = 0;

	void skip() {
		while (i < in.size() && std::isspace(static_cast<unsigned char>(in[i])))
			++i;
	}
	bool skipList(char open, char close) {
		if (!eat(open)) return false;
		int depth = 1;
		bool inString = false;
		bool escaped = false;
		while (i < in.size() && depth > 0) {
			char c = in[i++];
			if (inString) {
				if (escaped)
					escaped = false;
				else if (c == '\\')
					escaped = true;
				else if (c == '"')
					inString = false;
				continue;
			}
			if (c == '"')
				inString = true;
			else if (c == open)
				++depth;
			else if (c == close)
				--depth;
		}
		return depth == 0;
	}
};
