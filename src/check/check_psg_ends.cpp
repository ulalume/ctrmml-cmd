#include "check/check_psg_ends.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <memory>
#include <set>
#include <vector>

#include "check/channel_walker.h"
#include "platform/mdsdrv.h"
#include "song/highlight_tracker.h"
#include "stringf.h"

namespace
{
	constexpr double kFrameRate = 60.;
	// A frame advances the song by the tempo in units of 1/128 tick.
	constexpr double kTempoUnits = 128.;
	constexpr int kMaxTempo = 256;
	constexpr int kInitialTempo = 129;

	// Whether an envelope is a single value for one frame, and not silent. The
	// data has a number of frames in the high bits of a value and an attenuation
	// in the low ones, and 0x00 at the end.
	bool ends_at_once(const std::vector<uint8_t> &envelope)
	{
		return envelope.at(0) >> 4 == 1 && (envelope[0] & 0x0f) != 0x0f && envelope.at(1) == 0x00;
	}

	std::set<int> find_short_envelopes(Song &song)
	{
		std::set<int> ids;
		MDSDRV_Data data;
		for (const std::string &key : song.get_tag_order_list())
		{
			uint16_t id = 0;
			if (std::sscanf(key.c_str(), "@%hu", &id) != 1 || !iequal(song.get_tag(key).at(0), "psg"))
				continue;
			data.add_instrument(id, song.get_tag(key));
			if (ends_at_once(data.get_data_bank().at(data.get_envelope_map_view().at(id))))
				ids.insert(id);
		}
		return ids;
	}

	int tempo_of_bpm(int bpm, unsigned int ppqn)
	{
		const double ticks_per_second = bpm * ppqn / 60.;
		return std::clamp(static_cast<int>(ticks_per_second / kFrameRate * kTempoUnits + 0.5), 1, kMaxTempo);
	}

	// The tempo of the song from each tick where it changes.
	using Tempos = std::map<uint32_t, int>;

	double count_frames(const Tempos &tempos, uint32_t begin, uint32_t end)
	{
		double frames = 0;
		for (auto tempo = std::prev(tempos.upper_bound(begin)); begin < end; ++tempo)
		{
			const auto next = std::next(tempo);
			const uint32_t until = next == tempos.end() ? end : std::min(end, next->first);
			frames += (until - begin) * kTempoUnits / tempo->second;
			begin = until;
		}
		return frames;
	}

	// A note from its key on to its key off.
	struct HeldNote
	{
		const Event *source;
		std::shared_ptr<InputRef> position;
		int instrument;
		uint32_t begin;
		uint32_t end;
	};

	class NoteCollector
	{
	public:
		explicit NoteCollector(std::vector<HeldNote> &notes) : notes(notes)
		{
		}

		void visit(const Event &event, const Event *source, uint32_t tick)
		{
			switch (event.type)
			{
				case Event::INS:
					instrument = event.param;
					instrument_changed = true;
					break;
				case Event::DRUM_MODE:
					drum_mode = event.param != 0;
					break;
				case Event::SLUR:
					slurred = true;
					break;
				case Event::REST:
					holding = false;
					break;
				case Event::NOTE:
				case Event::TIE:
					play(event, source, tick);
					break;
				default:
					break;
			}
		}

	private:
		void play(const Event &event, const Event *source, uint32_t tick)
		{
			const bool is_note = event.type == Event::NOTE;
			if (is_note && drum_mode)
			{
				holding = false;
				return;
			}
			// A new instrument starts its envelope in the middle of a note as well.
			if (instrument_changed || (is_note && !slurred))
			{
				notes.push_back({source, event.reference, instrument, tick, tick});
				holding = true;
			}
			if (holding)
				notes.back().end = tick + event.on_time;
			if (event.off_time)
				holding = false;
			instrument_changed = false;
			if (is_note)
				slurred = false;
		}

		std::vector<HeldNote> &notes;
		int instrument = 0;
		bool instrument_changed = false;
		bool drum_mode = false;
		bool slurred = false;
		bool holding = false;
	};
}

namespace ctrmml_cmd
{
	void check_psg_ends(Song &song, const std::string &path, CheckReport &report)
	{
		const std::set<int> short_envelopes = find_short_envelopes(song);
		if (short_envelopes.empty())
			return;

		Tempos tempos = {{0, kInitialTempo}};
		std::vector<HeldNote> notes;
		for (auto &[channel, track] : song.get_track_map())
		{
			if (channel >= kChannelTrackCount)
				break;
			const bool is_psg = channel >= kFirstPsgChannel && channel <= kLastPsgChannel;
			NoteCollector collector(notes);
			ChannelWalker(song, track, [&](const Event &event, const Event *source, uint32_t tick) {
				if (event.type == Event::TEMPO)
					tempos[tick] = std::clamp(event.param + 1, 1, kMaxTempo);
				else if (event.type == Event::TEMPO_BPM)
					tempos[tick] = tempo_of_bpm(event.param, song.get_ppqn());
				else if (is_psg)
					collector.visit(event, source, tick);
			});
		}

		std::set<const Event *> reported;
		for (const HeldNote &note : notes)
		{
			if (!short_envelopes.count(note.instrument))
				continue;
			// The key off falls on a whole frame, up to one frame late.
			const int frames = std::lround(count_frames(tempos, note.begin, note.end));
			if (frames <= 2 || !reported.insert(note.source).second)
				continue;
			report.warnings.push_back(message_at(note.position, path,
					stringf("PSG envelope @%d cuts this note after 1 of its %d frames: end it with / to hold the value",
							note.instrument, frames),
					"psg_end_warning"));
		}
	}
}
