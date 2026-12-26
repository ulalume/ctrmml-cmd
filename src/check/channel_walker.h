#pragma once

#include <cstdint>
#include <functional>
#include <utility>

#include "player.h"
#include "song.h"
#include "track.h"

namespace ctrmml_cmd
{
	//! The channels of the PSG.
	constexpr int kFirstPsgChannel = 6;
	constexpr int kLastPsgChannel = 9;

	//! Plays a channel once, with the macros it calls. Visits each event with
	//! its place in the track that holds it and the tick it is at.
	class ChannelWalker : public Basic_Player
	{
	public:
		using Visitor = std::function<void(const Event &event, const Event *source, uint32_t tick)>;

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
				visit(event, track_event, play_time);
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
}
