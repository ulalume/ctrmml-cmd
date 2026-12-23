#include "common/json_writer.h"

#include "stringf.h"

JsonWriter &JsonWriter::open(const char *key, char bracket)
{
	separate(key);
	out += bracket;
	return *this;
}

JsonWriter &JsonWriter::close(char bracket)
{
	out += bracket;
	return *this;
}

void JsonWriter::separate(const char *key)
{
	if (!out.empty() && out.back() != '{' && out.back() != '[')
		out += ',';
	if (key)
		out.append("\"").append(key).append("\":");
}

void JsonWriter::append_string(const std::string &value)
{
	out += '"';
	for (unsigned char c : value)
	{
		if (c == '"' || c == '\\')
			out.append({'\\', static_cast<char>(c)});
		else if (c == '\n')
			out += "\\n";
		else if (c == '\r')
			out += "\\r";
		else if (c == '\t')
			out += "\\t";
		else if (c < 0x20)
			out += stringf("\\u%04x", c);
		else
			out += static_cast<char>(c);
	}
	out += '"';
}
