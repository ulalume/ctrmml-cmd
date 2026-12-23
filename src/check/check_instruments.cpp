#include "check/check_instruments.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <map>
#include <sstream>

#include "input.h"
#include "platform/mdsdrv.h"
#include "stringf.h"

namespace
{
	const char *const kBlank = " \t";

	// Counted from 1.
	struct SourceSpan
	{
		uint32_t line = 0;
		uint32_t col = 0;
		uint32_t length = 0;
	};

	// Where the first two values of each tag are.
	using ValueSpans = std::map<std::string, std::vector<SourceSpan>>;

	void add_value_spans(std::vector<SourceSpan> &spans, const std::string &line, size_t pos, uint32_t line_number)
	{
		while (spans.size() < 2)
		{
			pos = line.find_first_not_of(" \t\r,", pos);
			if (pos == std::string::npos || line[pos] == ';')
				return;
			size_t begin = pos;
			size_t end = std::min(line.find_first_of(" \t\r\",;", pos), line.size());
			pos = end;
			if (line[begin] == '"')
			{
				for (end = ++begin; end < line.size() && line[end] != '"'; ++end)
				{
					if (line[end] == '\\')
						++end;
				}
				end = std::min(end, line.size());
				pos = std::min(end + 1, line.size());
				if (begin == end) // only the quotes
				{
					--begin;
					end = pos;
				}
			}
			spans.push_back({line_number, static_cast<uint32_t>(begin + 1), static_cast<uint32_t>(end - begin)});
		}
	}

	ValueSpans find_value_spans(const std::string &text)
	{
		ValueSpans tags;
		std::string key; // of the tag that an indented line continues
		std::istringstream in(text);
		std::string line;
		for (uint32_t line_number = 1; std::getline(in, line); ++line_number)
		{
			size_t values = 0;
			if (line.find_first_of("#@") == 0)
			{
				values = std::min(line.find_first_of(" \t\r"), line.size());
				key = line.substr(0, values);
			}
			else if (line.find_first_of(kBlank) != 0)
			{
				if (!line.empty() && line[0] != ';' && line[0] != '\r')
					key.clear();
				continue;
			}
			if (!key.empty())
				add_value_spans(tags[key], line, values, line_number);
		}
		return tags;
	}
}

namespace ctrmml_cmd
{
	std::vector<CheckMessage> check_instruments(Song &song, const MmlSource &source, const std::string &path)
	{
		std::vector<CheckMessage> errors;
		const ValueSpans tag_spans = find_value_spans(source.text.value_or(std::string()));
		// Stands for an instrument that only `2op` may refer to.
		const Tag placeholder = {"psg", "15"};
		MDSDRV_Data data;
		data.add_instrument(0, placeholder);
		for (const std::string &key : song.get_tag_order_list())
		{
			uint16_t id = 0;
			if (std::sscanf(key.c_str(), "@%hu", &id) != 1)
				continue;
			const Tag &tag = song.get_tag(key);
			const auto spans = tag_spans.find(key);
			auto add_error = [&](size_t value, const std::string &text, const char *code) {
				CheckMessage error;
				error.message = text.substr(0, text.find('\n'));
				error.path = path;
				error.code = code;
				if (spans != tag_spans.end() && !spans->second.empty())
				{
					const SourceSpan &span = spans->second[std::min(value, spans->second.size() - 1)];
					error.line = span.line;
					error.col = span.col;
					error.length = span.length;
				}
				errors.push_back(error);
			};

			if (iequal(tag.at(0), "pcm"))
			{
				const std::string file = tag.size() > 1 ? tag[1] : std::string();
				std::error_code ignored;
				if (file.empty())
					add_error(1, "missing pcm sample", "pcm_missing");
				else if (!std::filesystem::exists(source.base_dir + "/" + file, ignored))
					add_error(1, "missing pcm sample: " + file, "pcm_missing");
				else
					data.add_instrument(id, placeholder);
				continue;
			}
			try
			{
				data.add_instrument(id, tag);
			}
			catch (InputError &e)
			{
				const std::string text = e.what();
				add_error(text.rfind("2op ins", 0) == 0 ? 1 : 0, text, "conversion_error");
			}
		}
		return errors;
	}
}
