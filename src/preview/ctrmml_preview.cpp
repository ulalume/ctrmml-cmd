// The preview module: the preview synth without songs.

#include "averaging_resampler.h"
#include "player_exports.h"

namespace
{
	PreviewPlayback g_playback(make_resampler<AveragingResampler>);
}

PreviewPlayback &module_playback()
{
	return g_playback;
}
