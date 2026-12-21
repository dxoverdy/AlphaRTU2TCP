#include "Settings.h"

#include <Preferences.h>
#include <string.h>

#include "config.h"
#include "Log.h"

namespace
{
	Settings current;
	Preferences prefs;
	const char* NAMESPACE = "a2m";

	template <typename T>
	T clampValue(T value, T low, T high)
	{
		return value < low ? low : (value > high ? high : value);
	}

	void validate(Settings& s)
	{
		s.chargeWatts = clampValue<uint16_t>(s.chargeWatts, settings::MIN_WATTS, static_cast<uint16_t>(ABSOLUTE_MAX_WATTS));
		s.dischargeWatts = clampValue<uint16_t>(s.dischargeWatts, settings::MIN_WATTS, static_cast<uint16_t>(ABSOLUTE_MAX_WATTS));
		s.modeWatts = clampValue<uint16_t>(s.modeWatts, settings::MIN_WATTS, static_cast<uint16_t>(ABSOLUTE_MAX_WATTS));
		s.modeMinutes = clampValue<uint16_t>(s.modeMinutes, 1, settings::MAX_DURATION_MINUTES);
		s.chargeMinutes = clampValue<uint16_t>(s.chargeMinutes, 1, settings::MAX_DURATION_MINUTES);
		s.dischargeMinutes = clampValue<uint16_t>(s.dischargeMinutes, 1, settings::MAX_DURATION_MINUTES);
		s.chargeSoc = clampValue<uint8_t>(s.chargeSoc, 0, 100);
		s.dischargeSoc = clampValue<uint8_t>(s.dischargeSoc, 0, 100);
		if (s.clockSyncHours != 0 && s.clockSyncHours != 1 && s.clockSyncHours != 6 && s.clockSyncHours != 12)
		{
			s.clockSyncHours = 24;
		}
		if (timezones::find(s.timeZone) < 0)
		{
			strncpy(s.timeZone, timezones::find(CLOCK_TIMEZONE) < 0 ? timezones::name(0) : CLOCK_TIMEZONE, sizeof(s.timeZone) - 1);
			s.timeZone[sizeof(s.timeZone) - 1] = '\0';
		}
		if (!settings::validDeviceName(s.deviceName))
		{
			strlcpy(s.deviceName, DEVICE_NAME, sizeof(s.deviceName));
		}
		if (s.inverterModel >= scaling::MODEL_COUNT)
		{
			s.inverterModel = scaling::MODEL_SMILE_B3;
		}
		for (uint8_t r = 0; r < scaling::REG_COUNT; r++)
		{
			if (s.scales[r] >= scaling::FACTOR_COUNT) s.scales[r] = scaling::presetIndex(scaling::MODEL_SMILE_B3, r);
		}
		if (s.commandGap >= scaling::GAP_COUNT) s.commandGap = 0;
		if (s.modbusTcpMode > static_cast<uint8_t>(ModbusTcpMode::off))
		{
			s.modbusTcpMode = static_cast<uint8_t>(MODBUS_TCP_MODE);
		}
		if (s.screenTimeoutSeconds != 0)
		{
			s.screenTimeoutSeconds = clampValue<uint16_t>(s.screenTimeoutSeconds, 10, 3600);
		}
	}
}

namespace settings
{
	void begin()
	{
		prefs.begin(NAMESPACE, false);
		const Settings defaults;
		current.chargeWatts = prefs.getUShort("chgW", defaults.chargeWatts);
		current.chargeMinutes = prefs.getUShort("chgMin", defaults.chargeMinutes);
		current.chargeSoc = prefs.getUChar("chgSoc", defaults.chargeSoc);
		current.dischargeWatts = prefs.getUShort("disW", defaults.dischargeWatts);
		current.dischargeMinutes = prefs.getUShort("disMin", defaults.dischargeMinutes);
		current.dischargeSoc = prefs.getUChar("disSoc", defaults.dischargeSoc);
		current.modeWatts = prefs.getUShort("modeW", defaults.modeWatts);
		current.modeMinutes = prefs.getUShort("modeMin", defaults.modeMinutes);
		current.screenTimeoutSeconds = prefs.getUShort("scrTo", defaults.screenTimeoutSeconds);
		// Auto clock sync is off for a new box, but one that saved settings before that change keeps its 24h.
		current.clockSyncHours = prefs.getUChar("clkH", prefs.isKey("chgW") ? 24 : defaults.clockSyncHours);
		if (prefs.isKey("tz")) prefs.getString("tz", current.timeZone, sizeof(current.timeZone));
		if (prefs.isKey("name")) prefs.getString("name", current.deviceName, sizeof(current.deviceName));
		if (prefs.isKey("ssid")) prefs.getString("ssid", current.wifiSsid, sizeof(current.wifiSsid));
		if (prefs.isKey("wpass")) prefs.getString("wpass", current.wifiPassword, sizeof(current.wifiPassword));
		current.inverterModel = prefs.getUChar("model", defaults.inverterModel);
		for (uint8_t r = 0; r < scaling::REG_COUNT; r++)
		{
			current.scales[r] = prefs.getUChar(scaling::info(r).key, scaling::presetIndex(scaling::MODEL_SMILE_B3, r));
		}
		current.commandGap = prefs.getUChar("gap", defaults.commandGap);
		current.ethernet = prefs.getBool("eth", defaults.ethernet);
		current.cloud = prefs.getBool("cloud", defaults.cloud);
		current.modbusTcpMode = prefs.getUChar("mtcpMode", defaults.modbusTcpMode);
		current.modbusTcpWrites = prefs.getBool("mtcpWr", defaults.modbusTcpWrites);
		validate(current);
		LOGF("Settings: charge %uW %umin %u%%, discharge %uW %umin %u%%, other modes %uW %umin, screen %us, clock sync %uh, time zone %s",
			 current.chargeWatts, current.chargeMinutes, current.chargeSoc, current.dischargeWatts,
			 current.dischargeMinutes, current.dischargeSoc, current.modeWatts, current.modeMinutes, current.screenTimeoutSeconds,
			 current.clockSyncHours, current.timeZone);
		LOGF("Inverter model: %s, RS485 command gap %ums", scaling::modelName(current.inverterModel), scaling::commandGapMs());
		LOGF("Device name %s, WiFi %s", current.deviceName, current.wifiSsid[0] ? current.wifiSsid : "(built-in network)");
		LOGF("Connections: Ethernet %s, cloud %s, Modbus TCP mode %u, writes %s", current.ethernet ? "on" : "off",
			 current.cloud ? "on" : "off", current.modbusTcpMode, current.modbusTcpWrites ? "allowed" : "off");
	}

	Settings& get()
	{
		return current;
	}

	bool validDeviceName(const char* name)
	{
		// A hostname: letters, digits and '-', not starting or ending with '-', 1-31 characters.
		const size_t n = strlen(name);
		if (n == 0 || n >= sizeof(Settings::deviceName) || name[0] == '-' || name[n - 1] == '-') return false;
		for (size_t i = 0; i < n; i++)
		{
			const char c = name[i];
			if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-')) return false;
		}
		return true;
	}

	void save()
	{
		validate(current);
		// Preferences only writes to flash when a value actually changes.
		prefs.putUShort("chgW", current.chargeWatts);
		prefs.putUShort("chgMin", current.chargeMinutes);
		prefs.putUChar("chgSoc", current.chargeSoc);
		prefs.putUShort("disW", current.dischargeWatts);
		prefs.putUShort("disMin", current.dischargeMinutes);
		prefs.putUChar("disSoc", current.dischargeSoc);
		prefs.putUShort("modeW", current.modeWatts);
		prefs.putUShort("modeMin", current.modeMinutes);
		prefs.putUShort("scrTo", current.screenTimeoutSeconds);
		prefs.putUChar("clkH", current.clockSyncHours);
		prefs.putString("tz", current.timeZone);
		prefs.putString("name", current.deviceName);
		prefs.putString("ssid", current.wifiSsid);
		prefs.putString("wpass", current.wifiPassword);
		prefs.putUChar("model", current.inverterModel);
		for (uint8_t r = 0; r < scaling::REG_COUNT; r++)
		{
			prefs.putUChar(scaling::info(r).key, current.scales[r]);
		}
		prefs.putUChar("gap", current.commandGap);
		prefs.putBool("eth", current.ethernet);
		prefs.putBool("cloud", current.cloud);
		prefs.putUChar("mtcpMode", current.modbusTcpMode);
		prefs.putBool("mtcpWr", current.modbusTcpWrites);
		LOGF("Settings saved");
	}
}
