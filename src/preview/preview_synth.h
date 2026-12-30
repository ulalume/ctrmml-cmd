#pragma once

#include <bitset>
#include <cstdint>
#include <memory>
#include <vector>

#include "resampler.h"
#include "sn76496_chip.h"
#include "ym2612_chip.h"

//! Plays single notes with one FM instrument and one PSG envelope.
class PreviewSynth
{
public:
	enum class Mode
	{
		Fm = 0,
		PsgTone = 1,
		Noise = 2,         //!< At the rate that the note selects.
		WhiteNoise = 3,    //!< At the pitch of the note, like Mode::PeriodicNoise.
		PeriodicNoise = 4,
	};

	PreviewSynth(uint32_t sample_rate, Ym2612ChipType chip_type, ResamplerFactory make_resampler);

	//! Takes an FM instrument of 30 bytes from MDSDRV data.
	void load_fm(const uint8_t *data, int len);
	//! Takes a PSG envelope from MDSDRV data.
	void load_psg(const uint8_t *data, int len);
	void set_mode(Mode mode);
	//! In mono mode a new note takes over the voice of the previous one.
	void set_mono(bool mono);
	//! The operators that FM notes key on: bit 0 for OP1 to bit 3 for OP4.
	void set_fm_op_mask(uint8_t mask);
	void set_ym2612_chip_type(Ym2612ChipType chip_type);

	void note_on(uint8_t midi_note, uint8_t velocity);
	//! As note_on(), with the attenuation that an FM note adds to the TL of
	//! its carriers.
	void note_on_attenuation(uint8_t midi_note, uint8_t tl_attenuation);
	void note_off(uint8_t midi_note);
	void all_notes_off();

	//! Adds `frames` samples to `output`.
	void render(StereoSample *output, int frames);
	//! Whether a note is held or was heard in the last half second.
	bool is_active() const;

private:
	static constexpr int kFmVoices = 6;
	static constexpr int kPsgVoices = 4;
	static constexpr int kNoiseChannel = 3;

	struct FmVoice
	{
		bool active = false; //!< Also after note off, until the voice is reused.
		bool held = false;
		uint8_t midi_note = 0;
		uint32_t age = 0;
	};

	struct PsgVoice
	{
		bool active = false;
		uint8_t midi_note = 0;
		size_t position = 0; //!< In the envelope.
		int delay = 0x1f;
		bool key_off = false; //!< Until the sustain marker has been passed.
		bool released = false;
		int release_loops = 0;
	};

	void write_fm(int ch, uint8_t reg, uint8_t data);
	void write_operators(int ch, uint8_t reg, const uint8_t *data);
	void key_fm(int ch, uint8_t operators);
	void silence_fm(int ch);
	void start_fm_note(uint8_t midi_note, uint8_t attenuation);
	void set_psg_volume(int ch, uint8_t volume);
	void set_psg_pitch(int ch, uint8_t midi_note);
	void start_psg_note(uint8_t midi_note);
	void step_envelope(int ch);

	const uint32_t sample_rate;
	Ym2612Chip ym2612;
	Sn76496Chip sn76496;
	const std::unique_ptr<Resampler> ym2612_output;
	const std::unique_ptr<Resampler> sn76496_output;

	Mode mode = Mode::Fm;
	bool mono = false;
	std::bitset<256> held_notes;
	uint32_t silent_frames; //!< Up to half a second.

	std::vector<uint8_t> fm_instrument; //!< Empty before load_fm().
	uint8_t fm_op_mask = 0x0f;
	FmVoice fm_voices[kFmVoices];
	uint32_t fm_note_count = 0;
	//! The chip samples the keys once per frame, so render() keys on a mono
	//! note one frame after the key off of the previous one.
	bool fm_key_on_pending = false;

	std::vector<uint8_t> psg_envelope; //!< Empty before load_psg().
	PsgVoice psg_voices[kPsgVoices];
	uint32_t envelope_frames = 0; //!< Since the last tick.
};
