// The player module: songs and the preview synth. Songs come from the main
// module as serialize_song() bytes.

#include "audio/playback.h"
#include "preview/player_exports.h"

namespace
{
	Playback g_playback;
}

PreviewPlayback &module_playback()
{
	return g_playback;
}
