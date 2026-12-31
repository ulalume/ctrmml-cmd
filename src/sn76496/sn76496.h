// license:BSD-3-Clause
// copyright-holders:ulalume
#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct sn76496 sn76496;

typedef struct
{
	uint32_t clock;
	uint32_t output_rate;   //!< Tones above half of it are silent.
	uint32_t feedback_mask; //!< The top bit of the noise shift register.
	uint32_t noise_tap1;
	uint32_t noise_tap2;
	uint8_t negate;         //!< Inverts the output.
	uint8_t clock_divider;
	uint8_t ncr;            //!< The noise of the NCR8496.
	uint8_t sega;           //!< A period of 0 is not one of 0x400.
} sn76496_config;

//! Returns null if there is no memory.
sn76496 *sn76496_create(const sn76496_config *config);
void sn76496_destroy(sn76496 *chip);
//! The rate that sn76496_render() renders at.
uint32_t sn76496_sample_rate(const sn76496 *chip);
void sn76496_write(sn76496 *chip, uint8_t data);
//! Renders the channels, mixed into one.
void sn76496_render(sn76496 *chip, int32_t *samples, uint32_t sample_count);
//! Silences the tone channels of bits 0 to 2 and the noise channel of bit 3.
void sn76496_set_mute_mask(sn76496 *chip, uint32_t mask);

#ifdef __cplusplus
}
#endif
