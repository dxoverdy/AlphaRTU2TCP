/*
Scaling.h - which inverter model this is, and the multipliers that turn its raw register values into
units for the panel and dispatch.

AlphaESS models don't all scale the same register the same way (a SMILE-B3 reports inverter
temperature in 0.01°C, a SMILE 5 in 0.1°C).  Only the registers the firmware itself turns into units
are here - Modbus TCP clients always get raw registers.  Choose SMILE-B3 or SMILE 5 for the measured
presets, or Other to set each multiplier by hand (it starts from the model chosen before).
*/
#pragma once

#include <stdint.h>

namespace scaling
{
	enum Model : uint8_t { MODEL_SMILE_B3, MODEL_SMILE5, MODEL_OTHER, MODEL_COUNT };

	// The scaled registers (pairs that always share a scale are one entry).
	enum Reg : uint8_t { BATTERY_SOC, CELL_VOLTS, CELL_TEMP, INVERTER_TEMP, TOU_SOC, DISPATCH_SOC, REG_COUNT };

	struct RegInfo
	{
		const char* label;		// Panel menu label, up to 13 characters
		const char* addresses;	// e.g. "0x0107/0x010A"
		const char* unit;		// "%", "V", "C"
		const char* key;		// NVS key for the Other multiplier
		const char* apiName;	// Web API name, e.g. "inverterTemp"
	};

	// The multipliers on offer.
	constexpr uint8_t FACTOR_COUNT = 6;
	extern const char* const FACTOR_TEXTS[FACTOR_COUNT];	// "x0.001" .. "x10"

	const char* modelName(uint8_t model);		// "SMILE-B3", "SMILE 5", "Other"
	const char* modelKey(uint8_t model);		// "smile-b3", "smile5", "other" (web API)
	const RegInfo& info(uint8_t reg);
	uint8_t presetIndex(uint8_t model, uint8_t reg);	// Factor index; Other -> the SMILE-B3 preset
	float factorValue(uint8_t index);
	int8_t factorIndexOf(float value);			// -1 if not one of FACTOR_TEXTS

	uint8_t factorIndex(uint8_t reg);			// In use now: the model's preset, or the Other setting
	float factor(uint8_t reg);					// = factorValue(factorIndex(reg))

	// Command gap: the least time between RS485 commands.  AlphaESS's V1.23 document asks for > 300ms;
	// a SMILE-B3 never needed it (0, tested), the SMILE 5 preset follows the document (300, not measured).
	constexpr uint8_t GAP_COUNT = 5;
	extern const uint16_t GAP_CHOICES[GAP_COUNT];	// 0, 100, 200, 300, 500 ms
	uint8_t gapPresetIndex(uint8_t model);		// Index into GAP_CHOICES; Other -> the SMILE-B3 preset
	uint8_t gapIndex();							// In use now
	uint16_t commandGapMs();					// = GAP_CHOICES[gapIndex()]
	void setGap(uint8_t index);					// Not saved; switches to Other first if needed

	// Change the model in the settings (not saved).  Choosing Other copies the current model's
	// multipliers first, so only the odd one needs changing.
	void selectModel(uint8_t model);
	// Set one multiplier (not saved); switches to Other first if needed.
	void setFactor(uint8_t reg, uint8_t index);
}
