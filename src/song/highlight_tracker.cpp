#include "song/highlight_tracker.h"

#include "input.h"

#include <algorithm>
#include <optional>
#include <unordered_set>

TrackInfoGenerator::TrackInfoGenerator(Song &song, Track &track)
		: Player(song, track), TrackInfo(), slur_flag(false)
{
	loop_start = -1;
	loop_length = 0;
	length = 0;

	while (is_enabled())
		step_event();

	length = get_play_time();
	if (loop_start >= 0)
		loop_length = length - loop_start;
}

void TrackInfoGenerator::write_event()
{
	if ((event.type == Event::NOTE || event.type == Event::TIE || event.type == Event::REST) &&
			(on_time || off_time))
	{
		// Merge TIE into the preceding event
		if (event.type == Event::TIE && !events.empty())
		{
			auto &prev = events.rbegin()->second;
			if (last_was_rest)
			{
				// REST + TIE: keep on_time=0 so piano roll won't draw it
				prev.off_time += on_time + off_time;
			}
			else
			{
				// NOTE + TIE: extend sounding duration
				prev.on_time += prev.off_time + on_time;
				prev.off_time = off_time;
			}
			// Append references so collect_highlights covers the tie token
			auto refs = get_references();
			if (get_var(Event::DRUM_MODE))
				refs.push_back(reference);
			prev.references.insert(prev.references.end(), refs.begin(), refs.end());

			slur_flag = false;
			return;
		}

		last_was_rest = (event.type == Event::REST);

		ExtEvent ext;
		ext.note = event.param;
		ext.on_time = on_time;
		ext.is_tie = false;
		ext.is_slur = slur_flag;
		ext.off_time = off_time;
		ext.volume = get_var(Event::VOL_FINE);
		ext.coarse_volume_flag = coarse_volume_flag();
		ext.instrument = get_var(Event::INS);
		ext.transpose = get_var(Event::TRANSPOSE);
		ext.pitch_envelope = get_var(Event::PITCH_ENVELOPE);
		ext.portamento = get_var(Event::PORTAMENTO);
		ext.references = get_references();
		ext.position = ext.references.back();
		if (get_var(Event::DRUM_MODE))
			ext.references.push_back(reference);
		events.emplace(get_play_time(), std::move(ext));

		slur_flag = false;
	}
	else if (event.type == Event::SEGNO)
	{
		loop_start = get_play_time();
	}
	else if (event.type == Event::SLUR)
	{
		slur_flag = true;
	}
}

bool TrackInfoGenerator::loop_hook()
{
	return false;
}

std::vector<HighlightPosition> collect_highlights(
		const std::map<int, TrackInfo> &tracks,
		uint32_t ticks,
		uint32_t max_entries)
{
	std::unordered_set<uint64_t> uniq;
	for (const auto &track_pair : tracks)
	{
		const auto &info = track_pair.second;
		int offset = 0;

		if (ticks > static_cast<uint32_t>(info.length) && info.loop_length)
			offset = ((ticks - info.loop_start) / info.loop_length) * info.loop_length;

		auto it = info.events.lower_bound(ticks - offset);
		if (it != info.events.begin())
		{
			--it;
			const auto &ev = it->second;
			for (const auto &ref : ev.references)
			{
				if (!ref || ref->get_filename().size())
					continue;
				uint64_t key = (static_cast<uint64_t>(ref->get_line()) << 32) |
											 static_cast<uint64_t>(ref->get_column());
				uniq.insert(key);
			}
		}
	}

	std::vector<HighlightPosition> out;
	for (uint64_t key : uniq)
	{
		if (out.size() >= max_entries)
			break;
		out.push_back({static_cast<uint32_t>(key >> 32), static_cast<uint32_t>(key)});
	}
	return out;
}

namespace
{
	bool is_note_or_jump(Event::Type type)
	{
		return type == Event::NOTE || type == Event::TIE ||
					 type == Event::REST || type == Event::JUMP;
	}

	bool is_loop_event(Event::Type type)
	{
		return type == Event::LOOP_START || type == Event::LOOP_BREAK ||
					 type == Event::LOOP_END;
	}

	uint32_t get_loop_length(
			Track &track,
			unsigned long position)
	{
		int depth = 0;
		int count = track.get_event(position).param - 1;
		int start_time = 0;
		int end_time = track.get_event(position).play_time;
		int break_time = 0;
		while (position-- > 0)
		{
			auto &event = track.get_event(position);
			start_time = event.play_time;
			if (event.type == Event::LOOP_END)
			{
				depth++;
			}
			else if (event.type == Event::LOOP_BREAK && !depth)
			{
				break_time = end_time - event.play_time;
			}
			else if (event.type == Event::LOOP_START)
			{
				if (depth)
					depth--;
				else
					break;
			}
		}
		return static_cast<uint32_t>((end_time - start_time) * count - break_time);
	}

	uint32_t get_subroutine_length(
			Song &song,
			unsigned int param,
			unsigned int max_recursion)
	{
		if (max_recursion == 0)
			return 0;

		try
		{
			Track &track = song.get_track(param);
			auto event_count = track.get_event_count();
			if (!event_count)
				return 0;

			auto &event = track.get_event(event_count - 1);
			uint32_t end_time = event.play_time + event.on_time + event.off_time;
			if (event.type == Event::JUMP)
			{
				end_time = event.play_time +
									 get_subroutine_length(song, event.param, max_recursion - 1);
			}
			else if (event.type == Event::LOOP_END)
			{
				end_time = event.play_time + get_loop_length(track, event_count - 1);
			}
			return end_time - track.get_event(0).play_time;
		}
		catch (std::exception &)
		{
			return 0;
		}
	}

	// Empty if the channel has no event at or after the cursor to play.
	std::optional<uint32_t> find_channel_tick(Song &song, Track &track, unsigned long line_end, int line, int col)
	{
		// The first event of the line that is not before the cursor.
		unsigned long next = line_end;
		while (next > 0)
		{
			const auto &ref = track.get_event(next - 1).reference;
			if (ref && (static_cast<int>(ref->get_line()) < line
					|| (static_cast<int>(ref->get_line()) == line && static_cast<int>(ref->get_column()) < col)))
				break;
			--next;
		}
		for (; next < track.get_event_count(); ++next)
		{
			const Event &event = track.get_event(next);
			if (is_note_or_jump(event.type))
				return event.play_time;
			if (is_loop_event(event.type))
				break;
		}

		// None before the end of the loop or the track: where the last one ends.
		while (next-- > 0)
		{
			const Event &event = track.get_event(next);
			uint32_t length = event.on_time + event.off_time;
			if (event.type == Event::JUMP)
				length = get_subroutine_length(song, event.param, 10);
			else if (event.type == Event::LOOP_END)
				length = get_loop_length(track, next);
			else if (!is_note_or_jump(event.type))
				continue;
			if (length != 0)
				return event.play_time + length;
		}
		return std::nullopt;
	}
}

uint32_t find_cursor_tick(
		Song &song,
		const CompileLineMap &lines,
		uint32_t line,
		uint32_t col)
{
	const auto line_tracks = lines.find(static_cast<int>(line));
	if (line_tracks == lines.end())
		return 0;

	std::optional<uint32_t> earliest;
	for (const auto &[track_id, line_end] : line_tracks->second)
	{
		if (track_id >= kChannelTrackCount)
			break;
		const auto tick = find_channel_tick(song, song.get_track(track_id), line_end,
				static_cast<int>(line), static_cast<int>(col));
		if (tick && (!earliest || *tick < *earliest))
			earliest = tick;
	}
	return earliest.value_or(0);
}
