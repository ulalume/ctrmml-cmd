#include "check_tracks.h"

#include <functional>
#include <set>
#include <unordered_map>

#include "highlight_tracker.h"
#include "player.h"
#include "stringf.h"
#include "track.h"

namespace
{
	constexpr int kFirstPsgChannel = 6;
	constexpr int kLastPsgChannel = 9;
	constexpr int kLowestRomNote = 0;
	constexpr int kRomNoteEnd = 94; // SLR - NOTE = 0xe0 - 0x82

	//! Plays a channel once, with the macros it calls. Visits each event with
	//! its place in the track that holds it.
	class ChannelWalker : public Basic_Player
	{
	public:
		using Visitor = std::function<void(const Event &event, const Event *source)>;

		ChannelWalker(Song &song, Track &track, Visitor visitor)
				: Basic_Player(song, track), visit(std::move(visitor))
		{
			while (is_enabled())
				step_event();
		}

	private:
		void event_hook() override
		{
			if (track_event)
				visit(event, track_event);
		}

		bool loop_hook() override
		{
			return false;
		}

		void end_hook() override
		{
		}

		Visitor visit;
	};

	// The tracks that notes in drum mode select. They are tables of notes, not
	// channels to play.
	std::set<int> find_drum_tracks(Song &song)
	{
		std::set<int> tracks;
		for (auto &[id, track] : song.get_track_map())
		{
			bool drum_mode = false;
			for (const Event &event : track.get_events())
			{
				if (event.type == Event::DRUM_MODE)
					drum_mode = event.param != 0;
				else if (event.type == Event::NOTE && drum_mode)
					tracks.insert(event.param);
			}
		}
		return tracks;
	}

	const char *unsupported_on_psg(Song &song, const Event &event)
	{
		if (event.type == Event::PAN || (event.type == Event::PAN_ENVELOPE && event.param != 0))
			return "Panning is not supported for PSG channels: in-app playback will stop here "
					"(MDSDRV hardware ignores it)";
		if (event.type == Event::PLATFORM && iequal(song.get_platform_command(event.param).at(0), "lfo"))
			return "LFO is not supported for PSG channels: in-app playback will stop here "
					"(MDSDRV hardware interprets it as a noise-mode command)";
		return nullptr;
	}

	std::string outside_rom_range(int note)
	{
		if (note < kLowestRomNote)
			return stringf("Below the MDSDRV/ROM melodic range: lowest useful note is o1 c. "
					"Lower notes clamp to o1 c (%d < %d)", note, kLowestRomNote);
		if (note >= kRomNoteEnd)
			return stringf("Above the MDSDRV/ROM melodic range: ROM export will fail (%d > %d)", note, kRomNoteEnd);
		return std::string();
	}
}

namespace ctrmml_cmd
{
	std::vector<CheckMessage> check_tracks(Song &song, const std::string &path)
	{
		const std::set<int> drum_tracks = find_drum_tracks(song);
		std::unordered_map<const Event *, int> event_tracks;
		for (auto &[id, track] : song.get_track_map())
		{
			for (const Event &event : track.get_events())
				event_tracks.emplace(&event, id);
		}

		std::vector<CheckMessage> unsupported;
		std::vector<CheckMessage> channel_notes;
		std::vector<CheckMessage> macro_notes;
		std::set<const Event *> reported_notes;
		for (auto &[track_id, track] : song.get_track_map())
		{
			if (track_id >= kChannelTrackCount)
				break;
			const int channel = track_id;
			const bool is_psg = channel >= kFirstPsgChannel && channel <= kLastPsgChannel;
			std::set<const Event *> reported_unsupported;
			bool drum_mode = false;
			ChannelWalker(song, track, [&](const Event &event, const Event *source) {
				const int event_track = event_tracks.at(source);
				const std::string channel_name = stringf(" (channel %c", 'A' + channel)
						+ (event_track == channel ? ")" : stringf(", macro *%d)", event_track));

				const char *text = is_psg ? unsupported_on_psg(song, event) : nullptr;
				if (text && reported_unsupported.insert(source).second)
					unsupported.push_back(message_at(event.reference, path, text + channel_name, "playback_unsupported_warning"));

				if (event.type == Event::DRUM_MODE)
					drum_mode = event.param != 0;
				if (event.type != Event::NOTE || drum_mode || drum_tracks.count(channel))
					return;
				const std::string range = outside_rom_range(event.param);
				if (range.empty() || !reported_notes.insert(source).second)
					return;
				if (event_track == channel)
					channel_notes.push_back(message_at(event.reference, path, range + ".", "rom_note_range_warning"));
				else
					macro_notes.push_back(message_at(event.reference, path, range + channel_name, "rom_note_range_warning"));
			});
		}
		unsupported.insert(unsupported.end(), channel_notes.begin(), channel_notes.end());
		unsupported.insert(unsupported.end(), macro_notes.begin(), macro_notes.end());
		return unsupported;
	}
}
