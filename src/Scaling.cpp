#include "Scaling.h"

#include "Settings.h"

namespace
{
	const scaling::RegInfo REGS[scaling::REG_COUNT] = {
		{ "Battery SOC", "0x0102", "%", "scSoc", "batterySoc" },
		{ "Cell volts", "0x0107/0x010A", "V", "scCellV", "cellVolts" },
		{ "Cell temp", "0x010D/0x0110", "C", "scCellT", "cellTemp" },
		{ "Inverter temp", "0x0435", "C", "scInvT", "inverterTemp" },
		{ "Reserve/stop", "0x0850/0x0855", "%", "scTou", "reserveStopSoc" },
		{ "Dispatch SOC", "0x0886", "%", "scDisp", "dispatchSoc" },
	};

	const float FACTORS[scaling::FACTOR_COUNT] = { 0.001f, 0.01f, 0.1f, 0.4f, 1.0f, 10.0f };
	enum : uint8_t { F_0_001, F_0_01, F_0_1, F_0_4, F_1, F_10 };

	// Presets, by model: measured on each, or (marked) assumed the same as a SMILE-B3 because the
	// SMILE 5 tested had no batteries (its inverter temperature: 24.0C read in an 18-20C room).
	// B3 evidence: docs/smile-b3-survey.md.
	const uint8_t PRESETS[2][scaling::REG_COUNT] = {
		// SOC     cell V  cell T  inv T   TOU %   dispatch SOC
		{ F_0_1, F_0_01, F_0_1, F_0_01, F_1, F_0_4 },		// SMILE-B3 (all measured)
		{ F_0_1, F_0_01, F_0_1, F_0_1, F_1, F_0_4 },		// SMILE 5: inverter temp and TOU % measured, the rest assumed
	};
	const uint8_t GAP_PRESETS[2] = { 0, 3 };	// SMILE-B3 0ms (tested), SMILE 5 300ms (AlphaESS V1.23)
}

namespace scaling
{
	const char* const FACTOR_TEXTS[FACTOR_COUNT] = { "x0.001", "x0.01", "x0.1", "x0.4", "x1", "x10" };
	const uint16_t GAP_CHOICES[GAP_COUNT] = { 0, 100, 200, 300, 500 };

	uint8_t gapPresetIndex(uint8_t model)
	{
		return GAP_PRESETS[model == MODEL_SMILE5 ? 1 : 0];
	}

	uint8_t gapIndex()
	{
		const Settings& s = settings::get();
		const uint8_t i = s.inverterModel == MODEL_OTHER ? s.commandGap : gapPresetIndex(s.inverterModel);
		return i < GAP_COUNT ? i : 0;
	}

	uint16_t commandGapMs()
	{
		return GAP_CHOICES[gapIndex()];
	}

	void setGap(uint8_t index)
	{
		if (index >= GAP_COUNT) return;
		selectModel(MODEL_OTHER);
		settings::get().commandGap = index;
	}

	const char* modelName(uint8_t model)
	{
		static const char* const NAMES[] = { "SMILE-B3", "SMILE 5", "Other" };
		return model < MODEL_COUNT ? NAMES[model] : NAMES[0];
	}

	const char* modelKey(uint8_t model)
	{
		static const char* const KEYS[] = { "smile-b3", "smile5", "other" };
		return model < MODEL_COUNT ? KEYS[model] : KEYS[0];
	}

	const RegInfo& info(uint8_t reg)
	{
		return REGS[reg < REG_COUNT ? reg : 0];
	}

	uint8_t presetIndex(uint8_t model, uint8_t reg)
	{
		if (reg >= REG_COUNT) return F_1;
		return PRESETS[model == MODEL_SMILE5 ? 1 : 0][reg];
	}

	float factorValue(uint8_t index)
	{
		return FACTORS[index < FACTOR_COUNT ? index : static_cast<uint8_t>(F_1)];
	}

	int8_t factorIndexOf(float value)
	{
		for (uint8_t i = 0; i < FACTOR_COUNT; i++)
		{
			const float d = value - FACTORS[i];
			if (d < FACTORS[i] * 0.001f && d > -FACTORS[i] * 0.001f) return static_cast<int8_t>(i);
		}
		return -1;
	}

	uint8_t factorIndex(uint8_t reg)
	{
		const Settings& s = settings::get();
		if (reg >= REG_COUNT) return F_1;
		return s.inverterModel == MODEL_OTHER ? s.scales[reg] : presetIndex(s.inverterModel, reg);
	}

	float factor(uint8_t reg)
	{
		return factorValue(factorIndex(reg));
	}

	void selectModel(uint8_t model)
	{
		Settings& s = settings::get();
		if (model >= MODEL_COUNT || model == s.inverterModel) return;
		if (model == MODEL_OTHER)
		{
			for (uint8_t r = 0; r < REG_COUNT; r++) s.scales[r] = presetIndex(s.inverterModel, r);
			s.commandGap = gapPresetIndex(s.inverterModel);
		}
		s.inverterModel = model;
	}

	void setFactor(uint8_t reg, uint8_t index)
	{
		if (reg >= REG_COUNT || index >= FACTOR_COUNT) return;
		selectModel(MODEL_OTHER);
		settings::get().scales[reg] = index;
	}
}
