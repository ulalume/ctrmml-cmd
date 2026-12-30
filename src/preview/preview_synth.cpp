#include "preview_synth.h"

#include <algorithm>
#include <cmath>
#include <tuple>
#include <utility>

namespace
{
	constexpr uint32_t kYm2612Clock = 7670454;
	constexpr uint32_t kSn76496Clock = 3579545;
	// The driver steps PSG envelopes once per frame, at any tempo.
	constexpr uint32_t kEnvelopeStepsPerSecond = 60;

	constexpr int kFmInstrumentSize = 30;
	constexpr int kHighestNote = 95;
	constexpr uint8_t kMaxAttenuation = 127;
	constexpr uint8_t kPsgSilence = 15;

	// Of the notes c to b in the lowest octave, in equal temperament with the a
	// above middle c at 440 Hz, rounded.
	constexpr uint16_t kFmFrequencies[12] = {644, 682, 723, 766, 811, 859, 910, 965, 1022, 1083, 1147, 1215};
	constexpr uint16_t kPsgPeriods[12] = {1710, 1614, 1524, 1438, 1357, 1281, 1209, 1141, 1077, 1017, 960, 906};

	// The operators that are heard, by algorithm. Bits and registers have the
	// operators in the order 1, 3, 2, 4.
	constexpr uint8_t kCarriers[8] = {0x08, 0x08, 0x08, 0x08, 0x0c, 0x0e, 0x0e, 0x0f};

	// Bytes of a PSG envelope below 0x10. Others hold a volume and a delay.
	constexpr uint8_t kEnvelopeSustain = 0x01;
	constexpr uint8_t kEnvelopeLoop = 0x02;

	// A released note has no later key off that would end the loop.
	constexpr int kReleaseLoops = 4;

	// Silent chips hold a constant level, so silence is a small peak-to-peak
	// span. This is one step of the YM2612's output.
	constexpr int32_t kSilentSpan = 256;

	// The square law of General MIDI 2 in the 0.75 dB steps of TL.
	uint8_t velocity_attenuation(uint8_t velocity)
	{
		velocity &= 0x7f;
		if (velocity == 0)
			return kMaxAttenuation;
		return static_cast<uint8_t>(std::lround(40.0 * std::log10(127.0 / velocity) / 0.75));
	}

	struct Span
	{
		int32_t low = INT32_MAX;
		int32_t high = INT32_MIN;

		void add(int32_t sample)
		{
			low = std::min(low, sample);
			high = std::max(high, sample);
		}
		bool is_silent() const { return high - low <= kSilentSpan; }
	};
}

PreviewSynth::PreviewSynth(uint32_t rate, Ym2612ChipType chip_type, ResamplerFactory make_resampler)
		: sample_rate(rate), ym2612(kYm2612Clock, chip_type), sn76496(kSn76496Clock),
		  ym2612_output(make_resampler(ym2612, rate)), sn76496_output(make_resampler(sn76496, rate)),
		  silent_frames(rate / 2)
{
	for (int ch = 0; ch < kPsgVoices; ch++)
		set_psg_volume(ch, kPsgSilence);
}

void PreviewSynth::write_fm(int ch, uint8_t reg, uint8_t data)
{
	ym2612.write(ch / 3, reg + ch % 3, data);
}

void PreviewSynth::write_operators(int ch, uint8_t reg, const uint8_t *data)
{
	for (int op = 0; op < 4; op++)
		write_fm(ch, reg + op * 4, data[op]);
}

void PreviewSynth::key_fm(int ch, uint8_t operators)
{
	ym2612.write(0, 0x28, (operators << 4) | (ch / 3 << 2) | (ch % 3));
}

void PreviewSynth::silence_fm(int ch)
{
	static constexpr uint8_t kSilentLevels[4] = {0x7f, 0x7f, 0x7f, 0x7f};
	write_operators(ch, 0x40, kSilentLevels);
	key_fm(ch, 0);
}

void PreviewSynth::load_fm(const uint8_t *data, int len)
{
	if (len < kFmInstrumentSize)
		return;
	fm_instrument.assign(data, data + kFmInstrumentSize);
	for (int ch = 0; ch < kFmVoices; ch++)
	{
		silence_fm(ch);
		write_operators(ch, 0x30, &fm_instrument[0]);  // DT, MUL
		write_operators(ch, 0x50, &fm_instrument[4]);  // KS, AR
		write_operators(ch, 0x60, &fm_instrument[8]);  // AM, DR
		write_operators(ch, 0x70, &fm_instrument[12]); // SR
		write_operators(ch, 0x80, &fm_instrument[16]); // SL, RR
		write_operators(ch, 0x90, &fm_instrument[20]); // SSG-EG
		write_fm(ch, 0xb0, fm_instrument[28]);         // FB, ALG
		write_fm(ch, 0xb4, 0xc0);                      // left and right
	}
}

void PreviewSynth::load_psg(const uint8_t *data, int len)
{
	psg_envelope.assign(data, data + len);
}

void PreviewSynth::set_mode(Mode new_mode)
{
	if (new_mode != mode)
		all_notes_off();
	mode = new_mode;
}

void PreviewSynth::set_mono(bool new_mono)
{
	if (new_mono != mono)
		all_notes_off();
	mono = new_mono;
}

void PreviewSynth::set_fm_op_mask(uint8_t mask)
{
	fm_op_mask = mask & 0x0f;
}

void PreviewSynth::set_ym2612_chip_type(Ym2612ChipType chip_type)
{
	ym2612.set_chip_type(chip_type);
}

void PreviewSynth::note_on(uint8_t midi_note, uint8_t velocity)
{
	note_on_attenuation(midi_note, velocity_attenuation(velocity));
}

void PreviewSynth::note_on_attenuation(uint8_t midi_note, uint8_t tl_attenuation)
{
	silent_frames = 0;
	held_notes.set(midi_note);
	if (mode == Mode::Fm && !fm_instrument.empty())
		start_fm_note(midi_note, std::min(tl_attenuation, kMaxAttenuation));
	else if (mode != Mode::Fm && !psg_envelope.empty())
		start_psg_note(midi_note);
}

void PreviewSynth::start_fm_note(uint8_t midi_note, uint8_t attenuation)
{
	for (int ch = 0; ch < kFmVoices; ch++)
	{
		if (fm_voices[ch].active && fm_voices[ch].midi_note == midi_note)
		{
			key_fm(ch, 0);
			fm_voices[ch].active = fm_voices[ch].held = false;
		}
	}
	FmVoice *voice = &fm_voices[0];
	if (!mono)
	{
		voice = std::min_element(std::begin(fm_voices), std::end(fm_voices), [](const FmVoice &a, const FmVoice &b) {
			return std::tie(a.held, a.active, a.age) < std::tie(b.held, b.active, b.age);
		});
	}
	const int ch = static_cast<int>(voice - fm_voices);
	if (voice->active)
	{
		key_fm(ch, 0);
		if (mono)
			held_notes.reset(voice->midi_note);
	}
	*voice = {true, true, midi_note, ++fm_note_count};

	const int transpose = (fm_instrument[29] >> 1) - 24;
	const int note = std::clamp(midi_note + transpose, 0, kHighestNote);
	const uint16_t pitch = kFmFrequencies[note % 12] | (note / 12 << 11);
	write_fm(ch, 0xa4, pitch >> 8);
	write_fm(ch, 0xa0, pitch & 0xff);

	const uint8_t carriers = kCarriers[fm_instrument[28] & 7];
	uint8_t levels[4];
	for (int op = 0; op < 4; op++)
	{
		levels[op] = fm_instrument[24 + op];
		if (carriers & (1 << op))
			levels[op] = std::min<int>(levels[op] + attenuation, kMaxAttenuation);
	}
	write_operators(ch, 0x40, levels);

	if (mono)
		fm_key_on_pending = true;
	else
		key_fm(ch, fm_op_mask);
}

void PreviewSynth::set_psg_volume(int ch, uint8_t volume)
{
	sn76496.write(0, 0, 0x90 | (ch << 5) | volume);
}

void PreviewSynth::set_psg_pitch(int ch, uint8_t midi_note)
{
	const int note = std::min<int>(midi_note, kHighestNote);
	const uint16_t period = (kPsgPeriods[note % 12] >> (note / 12)) & 0x3ff;
	sn76496.write(0, 0, 0x80 | (ch << 5) | (period & 0x0f));
	sn76496.write(0, 0, period >> 4);
}

void PreviewSynth::start_psg_note(uint8_t midi_note)
{
	int ch = kNoiseChannel;
	if (mode == Mode::PsgTone)
	{
		for (int i = 0; i < kNoiseChannel; i++)
		{
			if (psg_voices[i].active && psg_voices[i].midi_note == midi_note)
			{
				set_psg_volume(i, kPsgSilence);
				psg_voices[i].active = false;
			}
		}
		// An idle channel, or else one with a released note, or else channel 0.
		const auto is_held = [](const PsgVoice &voice) { return voice.active && !voice.released; };
		const PsgVoice *next = std::min_element(psg_voices, psg_voices + kNoiseChannel,
				[&](const PsgVoice &a, const PsgVoice &b) {
					return std::make_pair(is_held(a), a.active) < std::make_pair(is_held(b), b.active);
				});
		ch = mono ? 0 : static_cast<int>(next - psg_voices);
		if (mono && psg_voices[ch].active)
			held_notes.reset(psg_voices[ch].midi_note);
		set_psg_pitch(ch, midi_note);
	}
	else if (mode == Mode::Noise)
	{
		sn76496.write(0, 0, 0xe0 | (midi_note & 0x07));
	}
	else
	{
		// The noise runs at the pitch of tone channel 2.
		sn76496.write(0, 0, mode == Mode::PeriodicNoise ? 0xe3 : 0xe7);
		set_psg_pitch(2, midi_note);
	}
	set_psg_volume(ch, kPsgSilence); // until the first tick of the envelope
	psg_voices[ch] = PsgVoice{};
	psg_voices[ch].active = true;
	psg_voices[ch].midi_note = midi_note;
}

// Follows MDSDRV: after key off the envelope moves on every tick, up to the
// sustain marker.
void PreviewSynth::step_envelope(int ch)
{
	PsgVoice &voice = psg_voices[ch];
	if (!voice.active && !voice.key_off)
		return;
	const size_t size = psg_envelope.size();
	if (voice.position < size && voice.delay >= 0x20 && !voice.key_off)
	{
		voice.delay -= 0x10;
		return;
	}

	// Past its data the envelope has ended.
	auto byte_at = [&](size_t position) { return position < size ? psg_envelope[position] : uint8_t(0); };
	const uint8_t command = byte_at(voice.position);
	if (command == kEnvelopeSustain && voice.key_off)
	{
		voice.position++;
		voice.key_off = false;
	}
	else if (command == kEnvelopeLoop && !voice.key_off
			&& (!voice.released || ++voice.release_loops < kReleaseLoops)
			&& voice.position + 1 < size)
	{
		voice.position = psg_envelope[voice.position + 1];
	}

	const uint8_t value = byte_at(voice.position);
	if (value > 0x0f)
	{
		voice.delay = value;
		voice.position++;
		set_psg_volume(ch, value & 0x0f);
	}
	else if (value != kEnvelopeSustain || voice.released)
	{
		voice = PsgVoice{};
		set_psg_volume(ch, kPsgSilence);
	}
}

void PreviewSynth::note_off(uint8_t midi_note)
{
	silent_frames = 0;
	held_notes.reset(midi_note);
	if (mode == Mode::Fm)
	{
		for (int ch = 0; ch < kFmVoices; ch++)
		{
			if (!fm_voices[ch].active || fm_voices[ch].midi_note != midi_note)
				continue;
			key_fm(ch, 0);
			fm_voices[ch].held = false;
			if (ch == 0)
				fm_key_on_pending = false;
		}
		return;
	}
	for (PsgVoice &voice : psg_voices)
	{
		if (voice.active && voice.midi_note == midi_note)
			voice.key_off = voice.released = true;
	}
}

void PreviewSynth::all_notes_off()
{
	held_notes.reset();
	fm_key_on_pending = false;
	for (int ch = 0; ch < kFmVoices; ch++)
	{
		silence_fm(ch);
		fm_voices[ch] = FmVoice{};
	}
	for (int ch = 0; ch < kPsgVoices; ch++)
	{
		set_psg_volume(ch, kPsgSilence);
		psg_voices[ch] = PsgVoice{};
	}
}

bool PreviewSynth::is_active() const
{
	return held_notes.any() || silent_frames < sample_rate / 2;
}

void PreviewSynth::render(StereoSample *output, int frames)
{
	Span left, right;
	for (int i = 0; i < frames; i++)
	{
		if (i == 1 && fm_key_on_pending)
		{
			fm_key_on_pending = false;
			key_fm(0, fm_op_mask);
		}
		if (++envelope_frames >= sample_rate / kEnvelopeStepsPerSecond)
		{
			envelope_frames = 0;
			for (int ch = 0; ch < kPsgVoices; ch++)
				step_envelope(ch);
		}

		StereoSample sample{};
		ym2612_output->add_sample(sample);
		sn76496_output->add_sample(sample);
		output[i].left += sample.left;
		output[i].right += sample.right;
		left.add(sample.left);
		right.add(sample.right);
	}

	if (held_notes.any() || !left.is_silent() || !right.is_silent())
		silent_frames = 0;
	else
		silent_frames = std::min(silent_frames + static_cast<uint32_t>(frames), sample_rate / 2);
}
