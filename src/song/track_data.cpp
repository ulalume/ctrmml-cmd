#include "song/track_data.h"

#include "common/json_writer.h"
#include "input.h"

namespace
{
	constexpr int kEventValues = 8;
}

std::vector<int32_t> track_data(const CompiledSong &compiled)
{
	std::vector<int32_t> data;
	const auto append = [&data](auto... values) { (data.push_back(static_cast<int32_t>(values)), ...); };

	append(compiled.song ? compiled.song->get_ppqn() : 0, compiled.tracks.size());
	for (const auto &[track_id, info] : compiled.tracks)
	{
		append(track_id, info.length, info.loop_start, info.loop_length, info.events.size());
		for (const auto &[tick, event] : info.events)
		{
			append(tick, event.note, event.on_time, event.volume, event.transpose, event.instrument);
			if (event.position)
				append(event.position->get_line(), event.position->get_column());
			else
				append(-1, -1);
		}
	}
	return data;
}

std::string track_data_json(const CompiledSong &compiled)
{
	const std::vector<int32_t> data = track_data(compiled);
	auto next = data.begin();
	JsonWriter json;
	json.begin_object().field("ppqn", *next++).begin_array("tracks");
	for (int32_t tracks = *next++; tracks > 0; --tracks)
	{
		json.begin_object();
		for (const char *key : {"id", "length", "loop_start", "loop_length"})
			json.field(key, *next++);
		json.begin_array("events");
		for (int32_t events = *next++; events > 0; --events)
		{
			json.begin_array();
			for (int i = 0; i < kEventValues; ++i)
				json.value(*next++);
			json.end_array();
		}
		json.end_array().end_object();
	}
	return json.end_array().end_object().str();
}
