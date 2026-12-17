/*
AlphaText.cpp - texts for AlphaESS status / fault / warning / grid-code register values.

Sources:
	- AlphaESS "Modbus register parameter list" V1.39 (2024-11-29), annex notes: Note1 battery status,
	  Note2 battery relay, Note3 battery type, Note4 battery fault, Note5 inverter work mode, Note6 system
	  fault, Note7/Note29 dispatch mode, Note8 grid regulation, Note26 inverter fault, Note28 battery
	  warning, Note32 inverter warning.  V1.39 wins wherever documents disagree.
	- AlphaESS V1.23 register list and Alpha2MQTT's Definitions.h, only for bits V1.39 leaves blank
	  (battery fault bits 11, 15, 20, 22, 25).
	- AlphaESS Modbus/Server API Guide (dispatch, V1.0) for what the dispatch modes do.

AlphaESS's wording has been shortened to fit a 21-character display line (20 characters max, plain
ASCII, sentence case): "comms", "temp", "volt", "freq", "chg", "dischg", "SW"/"HW" (software/hardware
detected).  Meanings are kept as close to the original as the space allows.

Platform caveat: several notes have separate columns for EMS2.5 and EMS3.5/3.6.  Which EMS platform
a SMILE-B3 runs is not documented.  Battery faults use the EMS2.5 column (as Alpha2MQTT did); battery
warnings, inverter warnings and inverter faults are only documented for EMS3.5/3.6, so they may never
be set on a B3.
*/
#include "AlphaText.h"

namespace alphatext
{
	namespace
	{
		struct Entry
		{
			uint16_t value;
			const char* text;
		};

		struct GridCode
		{
			uint16_t code;
			const char* name;
			const char* description;
		};

		const char* const UNKNOWN = "Unknown";

		const char* lookup(const Entry* table, size_t count, uint16_t value)
		{
			for (size_t i = 0; i < count; i++)
			{
				if (table[i].value == value)
				{
					return table[i].text;
				}
			}
			return UNKNOWN;
		}

		// Adds texts for the set bits of one 32 bit word; returns the new count, sets *unknown.
		size_t decodeBits(const char* const* table, uint32_t bits, const char** out, size_t maxOut, size_t written, uint32_t* unknown)
		{
			uint32_t unknownMask = 0;
			for (uint8_t bit = 0; bit < 32; bit++)
			{
				const uint32_t mask = (uint32_t)1 << bit;
				if (!(bits & mask))
				{
					continue;
				}
				if (table[bit] == nullptr)
				{
					unknownMask |= mask;
				}
				else if (written < maxOut && out != nullptr)
				{
					out[written++] = table[bit];
				}
			}
			if (unknown != nullptr)
			{
				*unknown = unknownMask;
			}
			return written;
		}

		// ---- Note8: grid regulation (0x1000), V1.39 "AL" column.  17, 26 and 27 are blank in
		// V1.39 (older lists had Philippines 60Hz, JET-GR, Taiwan), so they count as unknown. ----
		static const GridCode GRID_CODES[] = {
			{ 0, "VDE0126-50Hz", "Germany VDE 0126-1-1, 50 Hz" },
			{ 1, "VDE4105/11.18", "Germany low voltage, VDE-AR-N 4105" },
			{ 2, "AS4777.2", "Australia AS/NZS 4777.2" },
			{ 3, "G83_2", "UK <=16A per phase (old, pre-2019)" },
			{ 4, "C10/C11", "Belgium Synergrid C10/11" },
			{ 5, "TOR Erzeuger", "Austria TOR Erzeuger" },
			{ 6, "EN50549-NL", "Netherlands EN 50549" },
			{ 7, "EN50549-DK", "Denmark EN 50549" },
			{ 8, "CEB", "Sri Lanka CEB" },
			{ 9, "CEI-021", "Italy CEI 0-21" },
			{ 10, "NRS097-2-1", "South Africa NRS 097-2-1" },
			{ 11, "EN50549-GR", "Greece EN 50549" },
			{ 12, "UTE_C15_712", "France UTE C15-712" },
			{ 13, "IEC61727", "International IEC 61727" },
			{ 14, "G59_3", "UK >16A per phase (old, pre-2019)" },
			{ 15, "RD1699", "Spain RD 1699" },
			{ 16, "G99", "UK >16A per phase" },
			{ 18, "VDE0126-60Hz", "VDE 0126-1-1, 60 Hz" },
			{ 19, "AS4777.2-SA", "South Australia AS4777.2" },
			{ 20, "G98", "UK <=16A per phase" },
			{ 21, "EN50549-CZ", "Czech Republic EN 50549" },
			{ 22, "PEA", "Thailand PEA (provincial)" },
			{ 23, "MEA", "Thailand MEA (Bangkok)" },
			{ 24, "BISI", "" },
			{ 25, "JET-GR Series", "Japan JET grid connection" },
			{ 28, "50Hz Default", "Generic 50 Hz default" },
			{ 29, "60Hz Default", "Generic 60 Hz default" },
			{ 30, "WAREHOUSE", "Factory / warehouse setting" },
			{ 31, "AS4777.2-NZ", "New Zealand AS/NZS 4777.2" },
			{ 32, "Korea", "South Korea" },
			{ 33, "G98/G99-IE", "Ireland G98/G99" },
			{ 34, "NC Rfg", "EU network code RfG (V1.23: Poland)" },
			{ 35, "UL 1741", "USA UL 1741" },
			{ 36, "UL1741-Rule 21", "California UL 1741 Rule 21" },
			{ 37, "UL1741-Hawaiian", "Hawaii UL 1741" },
			{ 38, "EN50549", "Europe EN 50549 (generic)" },
		};
		static const size_t GRID_CODE_COUNT = sizeof(GRID_CODES) / sizeof(GRID_CODES[0]);

		// UK and Ireland first (current, then the old G59/G83), then A-Z by name (case ignored).
		static const uint16_t GRID_ORDER[] = {
			16, 20, 33, 14, 3,
			28, 29, 2, 31, 19, 24, 4, 8, 9, 38, 21, 7, 11, 6, 13, 25, 32, 23, 34, 10, 22, 15, 5, 35, 37,
			36, 12, 0, 18, 1, 30,
		};
		static_assert(sizeof(GRID_ORDER) / sizeof(GRID_ORDER[0]) == GRID_CODE_COUNT, "GRID_ORDER must list every grid code");

		const GridCode* findGridCode(uint16_t code)
		{
			for (size_t i = 0; i < GRID_CODE_COUNT; i++)
			{
				if (GRID_CODES[i].code == code)
				{
					return &GRID_CODES[i];
				}
			}
			return nullptr;
		}

		// ---- Note1: battery status (0x0103) = (charge flag << 8) | discharge flag.  V1.39 gives no
		// meaning for the flags or for charge flag 2; read as "charge / discharge allowed". ----
		static const Entry BATTERY_STATUS[] = {
			{ 0, "No chg, no dischg" },
			{ 1, "Dischg only" },
			{ 256, "Charge only" },
			{ 257, "Charge and dischg" },
			{ 512, "Chg flag 2 only" },
			{ 513, "Chg flag 2 + dischg" },
		};

		// ---- Note2: battery relay status (0x0104) ----
		static const Entry BATTERY_RELAY[] = {
			{ 0, "Both relays open" },
			{ 1, "Only dischg relay on" },
			{ 2, "Only charge relay on" },
			{ 3, "Both relays closed" },
		};

		// ---- Note3: battery type (0x011A) ----
		static const Entry BATTERY_TYPES[] = {
			{ 2, "M4860" },
			{ 3, "M48100" },
			{ 13, "48112-P" },
			{ 16, "Smile5-BAT" },
			{ 24, "M4856-P" },
			{ 27, "Smile-BAT-10.3P" },
			{ 30, "Smile-BAT-10.1P" },
			{ 33, "Smile-BAT-5.8P" },
			{ 34, "Smile-BAT5-JP" },
			{ 35, "Smile-BAT-13.7P" },
		};

		// ---- Note5: inverter work mode (0x0440) ----
		static const Entry WORK_MODES[] = {
			{ 0, "Waiting" },
			{ 1, "Online (on grid)" },
			{ 2, "Backup (UPS)" },
			{ 3, "Bypass" },
			{ 4, "Fault" },
			{ 5, "DC mode" },
			{ 6, "Self-test" },
			{ 7, "Checking grid" },
			{ 8, "Updating master" },
			{ 9, "Updating slave" },
			{ 10, "Updating ARM" },
		};

		// ---- Note7 / Note29: dispatch mode (0x0885).  20 is factory burn-in; 21-25 are "OSW"
		// variants of 1/2/3/19 with no documented difference. ----
		static const Entry DISPATCH_MODES[] = {
			{ 1, "Charge from PV only" },
			{ 2, "SOC control" },
			{ 3, "Load following" },
			{ 4, "Maximise output" },
			{ 5, "Normal" },
			{ 6, "Optimise consumption" },
			{ 7, "Maximise consumption" },
			{ 8, "ECO" },
			{ 9, "FCAS" },
			{ 10, "PV power setting" },
			{ 19, "No battery charge" },
			{ 20, "Burn-in (factory)" },
			{ 21, "OSW charge from PV" },
			{ 22, "OSW SOC control" },
			{ 23, "OSW load following" },
			{ 25, "OSW no batt charge" },
		};

		// ---- Note6: system fault (0x08D4-0x08D5), "EMS2.5/EMS3.5/EMS3.6" (AL) column.  The AE
		// column (bits 18-27: generator, air-con, fire...) is for other products and not used. ----
		static const char* const SYSTEM_FAULTS[32] = {
			"Network card fault",	// 0
			"Clock (RTC) fault",	// 1
			"EEPROM fault",			// 2
			"Inverter comms error",	// 3
			"Grid meter lost",		// 4
			"PV meter lost",		// 5
			"Battery BMS lost",		// 6
			"UPS battery low volt",	// 7
			"Backup overload",		// 8
			"Inverter slave lost",	// 9
			"Inverter master lost",	// 10
			"Parallel comms error",	// 11
			"Parallel mode differ",	// 12
			"Flash memory fault",	// 13
			"SDRAM error",			// 14
			"Extension CAN error",	// 15
			"Inv type not set",		// 16
		};

		// ---- Note4: battery fault (0x011E-0x011F), EMS2.5 column.  Bits 11, 15, 20, 22 and 25 are
		// blank in V1.39 and come from V1.23 (via Alpha2MQTT).
		// EMS3.5/3.6 column, not used (bits 0-1 as EMS2.5): 2 circuit breaker open, 3 dial switch mode
		// inconsistent, 4 slave battery comms lost, 5 SN missing, 6 master battery comms lost, 7 firmware
		// versions inconsistent, 8 multi master, 9 MOS high temp, 10 insulation, 11 total voltage abnormal,
		// 12 MOS feedback, 13 pre-charge failure, 14 17823 comms, 15 17841 comms, 16 MOS temp sensor. ----
		static const char* const BATTERY_FAULTS[32] = {
			"Temp sensor error",	// 0
			"MOS switch error",		// 1
			"Cell temp imbalance",	// 2
			"Balancer fault",		// 3
			"Charge overcurrent",	// 4
			"Balancer MOS fault",	// 5
			"Dischg overcurrent",	// 6
			"Terminal overtemp",	// 7  "Pole Over Temp"
			"Cell overvoltage",		// 8
			"Cell volt imbalance",	// 9
			"Discharge low temp",	// 10
			"Low volt shutdown",	// 11 (V1.23)
			"Cell low voltage",		// 12
			"ISO comms fault",		// 13
			"LMU SN duplicated",	// 14
			"BMU SN duplicated",	// 15 (V1.23)
			"Insulation fault",		// 16 "IR Fault"
			"LMU comms fault",		// 17
			"Cell overtemp",		// 18
			"BMU comms fault",		// 19
			"Inverter comms fault",	// 20 (V1.23)
			"Charge low temp",		// 21
			"Top BMU comms fault",	// 22 (V1.23)
			"Volt detect fault",	// 23
			"Wiring harness fault",	// 24
			"Cluster cut fault",	// 25 (V1.23)
			"Relay fault",			// 26
			"LMU ID duplicated",	// 27
			"LMU ID discontinuous",	// 28
			"Current sensor fault",	// 29
			nullptr,				// 30
			"Temp sensor fault",	// 31
		};

		// ---- Note28: battery warning (0x011C-0x011D), EMS3.5/3.6 ----
		static const char* const BATTERY_WARNINGS[32] = {
			"Temp imbalance",		// 0
			"Battery overtemp",		// 1
			"Discharge low temp",	// 2
			"Charge low temp",		// 3
			"Dischg overcurrent",	// 4
			"Charge overcurrent",	// 5
			"Cell overvoltage",		// 6
			"Cell low voltage",		// 7
			"Software mismatch",	// 8  sw_inconsistence
			"MOS temp sensor err",	// 9
			"SOC mismatch",			// 10 soc_inconsistence
			"BMS comms lost",		// 11 bms_sci_lost
			"BMS fan error",		// 12
		};

		// ---- Note32: inverter warning 1 (0x0436-0x0437), EMS3.5/3.6 only ----
		static const char* const INVERTER_WARNINGS_1[32] = {
			"Battery overvoltage",	// 0
			"Battery undervoltage",	// 1
			"Output overload",		// 2
			"Temp sensor abnormal",	// 3
			"DC power abnormal",	// 4
			"Battery stopped",		// 5
			"Inverter overtemp",	// 6
			"PV voltage high",		// 7
			"Battery open circuit",	// 8
			"Battery reversed",		// 9
			"DC bus overvoltage",	// 10
			"Grid lost",			// 11
			"Grid volt abnormal",	// 12
			"Grid freq abnormal",	// 13
			"10min grid volt high",	// 14 10-minute average
			"Grid volt spike",		// 15 grid_volt_inst_over
			"Earth (PE) lost",		// 16
			"Live/neutral swapped",	// 17
			"Low temperature",		// 18
			"Earth leakage (GFCI)",	// 19
			"Insulation warning",	// 20 iso
			"DC injection (DCI)",	// 21
			"DC volt offset (DCV)",	// 22
			"Islanding detected",	// 23
			"Fan abnormal",			// 24
			"Neutral lost",			// 25
			"EMS serial comms",		// 26 ems_sci
			"EMS CAN comms",		// 27
			"Flash ID error",		// 28
			"Flash read error",		// 29
			"Flash write error",	// 30
			"Machine type error",	// 31
		};

		// ---- Note32: inverter warning 2 (0x0438-0x0439) ----
		static const char* const INVERTER_WARNINGS_2[32] = {
			"Inverter volt low",	// 0
			"Inv overcurrent (SW)",	// 1
			"Inv overcurrent (HW)",	// 2
			"Boost overcurr (SW)",	// 3
			"Boost overcurr (HW)",	// 4
			"Buck-boost OC (SW)",	// 5
			"Buck-boost OC (HW)",	// 6
			"DC bus undervoltage",	// 7
			"No PV input",			// 8
			"Input power limited",	// 9
			"Output power limited",	// 10
			"Derated: over freq",	// 11
			"Derated: over volt",	// 12
			"Derated: over temp",	// 13
			"High volt ride-thru",	// 14 hvrt
			"Low volt ride-thru",	// 15 lvrt
			"NTC sensor failed",	// 16
			"Bad grid waveform",	// 17
			"EPS capacitance low",	// 18
			"Parallel alarm",		// 19
			"Parallel pos error",	// 20 para_error_location
			"Parallel overload",	// 21 para_avg_overload
			"Parallel addr clash",	// 22
			"Parallel online fail",	// 23
			"Parallel unbalanced",	// 24
			"Parallel on mismatch",	// 25 para_turnon_inconsistent
			"Backup neutral lost",	// 26
			"Battery count wrong",	// 27
			"Grid phase order bad",	// 28
			"DC volt sample error",	// 29
			"Black box flash err",	// 30
			"Clock (RTC) fault",	// 31
		};

		// ---- Note26: inverter fault 1 (0x043A-0x043B), EMS3.5/3.6 ----
		static const char* const INVERTER_FAULTS_1[32] = {
			"Grid overvoltage",		// 0
			"Grid undervoltage",	// 1
			"Grid overfrequency",	// 2
			"Grid underfrequency",	// 3
			"Grid phase lock fail",	// 4
			"DC bus overvolt 1",	// 5
			"DC bus overvolt 2",	// 6
			"Insulation fault",		// 7
			"Earth leakage (GFCI)",	// 8
			"GFCI self-test fail",	// 9
			"Grid relay fault",		// 10
			"Overtemperature",		// 11
			"PV reversed",			// 12
			"Battery reversed",		// 13
			"Master-slave comms",	// 14
			"Display comms fault",	// 15
			"Chip 1 update fail",	// 16
			"PV1 overvoltage",		// 17 mppt1
			"PV1 overcurrent (SW)",	// 18
			"PV1 overcurrent (HW)",	// 19
			"PV1 overtemp",			// 20
			"PV2 overvoltage",		// 21 mppt2
			"PV2 overcurrent (SW)",	// 22
			"PV2 overcurrent (HW)",	// 23
			"PV2 overtemp",			// 24
			"Battery overvoltage",	// 25
			"Battery undervoltage",	// 26
			"Battery lost",			// 27
			"Battery overtemp",		// 28
			"Bat1 charge overcurr",	// 29
			"Bat1 dischg overcurr",	// 30
			"Bat2 charge overcurr",	// 31
		};

		// ---- Note26: inverter fault 2 (0x043C-0x043D) ----
		static const char* const INVERTER_FAULTS_2[32] = {
			"Bat2 dischg overcurr",	// 0
			"Bat1 HW overcurrent",	// 1
			"Bat2 HW overcurrent",	// 2
			"Inverter overtemp",	// 3
			"Inverter overvoltage",	// 4
			"Inverter undervolt",	// 5
			"Output DC overcurr",	// 6
			"Inverter overcurrent",	// 7
			"Inv HW overcurrent",	// 8
			"Output DC overvolt",	// 9
			"Output short circuit",	// 10
			"Output overload",		// 11
			"Aux supply undervolt",	// 12 apu_uvp
			"Battery relay fault",	// 13
			"DC input disturbance",	// 14
			"Grid disturbance",		// 15
			"Grid unbalanced",		// 16
			"Grid freq jitter",		// 17
			"Grid overcurrent",		// 18
			"Grid curr track fail",	// 19
			"Backup overvoltage",	// 20
			"DC bus unbalanced",	// 21
			"DC bus undervoltage",	// 22
			"DC bus unbalanced 2",	// 23
			"IGBT overcurrent",		// 24
			"Grid disturbance 2",	// 25
			"Arc fault (AFCI)",		// 26
			"Grid curr sample err",	// 27
			"DSP self-check fail",	// 28
			"Grid short overcurr",	// 29
			"Bat overvolt (HW)",	// 30
			"Neutral-earth fault",	// 31 zero_ground_fault
		};
	}

	const char* gridCodeName(uint16_t code)
	{
		const GridCode* g = findGridCode(code);
		return g ? g->name : nullptr;
	}

	size_t gridCodeCount()
	{
		return GRID_CODE_COUNT;
	}

	uint16_t gridCodeAt(size_t index)
	{
		return index < GRID_CODE_COUNT ? GRID_ORDER[index] : 0xFFFF;
	}

	const char* gridCodeDescription(uint16_t code)
	{
		const GridCode* g = findGridCode(code);
		return g ? g->description : "";
	}

	const char* batteryStatus(uint16_t value)
	{
		return lookup(BATTERY_STATUS, sizeof(BATTERY_STATUS) / sizeof(BATTERY_STATUS[0]), value);
	}

	const char* batteryRelayStatus(uint16_t value)
	{
		return lookup(BATTERY_RELAY, sizeof(BATTERY_RELAY) / sizeof(BATTERY_RELAY[0]), value);
	}

	const char* batteryType(uint16_t value)
	{
		return lookup(BATTERY_TYPES, sizeof(BATTERY_TYPES) / sizeof(BATTERY_TYPES[0]), value);
	}

	const char* inverterWorkMode(uint16_t value)
	{
		return lookup(WORK_MODES, sizeof(WORK_MODES) / sizeof(WORK_MODES[0]), value);
	}

	const char* dispatchModeName(uint16_t mode)
	{
		return lookup(DISPATCH_MODES, sizeof(DISPATCH_MODES) / sizeof(DISPATCH_MODES[0]), mode);
	}

	size_t systemFaults(uint32_t bits, const char** out, size_t maxOut, uint32_t* unknownBits)
	{
		return decodeBits(SYSTEM_FAULTS, bits, out, maxOut, 0, unknownBits);
	}

	size_t inverterWarnings(uint32_t w1, uint32_t w2, const char** out, size_t maxOut, uint32_t* unknown1, uint32_t* unknown2)
	{
		const size_t n = decodeBits(INVERTER_WARNINGS_1, w1, out, maxOut, 0, unknown1);
		return decodeBits(INVERTER_WARNINGS_2, w2, out, maxOut, n, unknown2);
	}

	size_t inverterFaults(uint32_t f1, uint32_t f2, const char** out, size_t maxOut, uint32_t* unknown1, uint32_t* unknown2)
	{
		const size_t n = decodeBits(INVERTER_FAULTS_1, f1, out, maxOut, 0, unknown1);
		return decodeBits(INVERTER_FAULTS_2, f2, out, maxOut, n, unknown2);
	}

	size_t batteryFaults(uint32_t bits, const char** out, size_t maxOut, uint32_t* unknownBits)
	{
		return decodeBits(BATTERY_FAULTS, bits, out, maxOut, 0, unknownBits);
	}

	size_t batteryWarnings(uint32_t bits, const char** out, size_t maxOut, uint32_t* unknownBits)
	{
		return decodeBits(BATTERY_WARNINGS, bits, out, maxOut, 0, unknownBits);
	}
}
