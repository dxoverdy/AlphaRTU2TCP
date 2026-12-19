#include "TimeZones.h"

#include <string.h>

namespace
{
	struct Zone
	{
		const char* name;
		const char* posix;
	};

	// Alphabetical, UTC first.  Checked against the IANA database for 2026-2029 (zones whose rules
	// a POSIX string can't hold, like Morocco's Ramadan hour, are left out).  POSIX rules as in the IANA database's tzdata (2024), with Dublin
	// written the conventional way round (GMT in winter, IST in summer).
	const Zone ZONES[] = {
		{ "UTC", "UTC0" },
		{ "Africa/Cairo", "EET-2EEST,M4.5.5/0,M10.5.4/24" },
		{ "Africa/Johannesburg", "SAST-2" },
		{ "Africa/Lagos", "WAT-1" },
		{ "Africa/Nairobi", "EAT-3" },
		{ "America/Anchorage", "AKST9AKDT,M3.2.0,M11.1.0" },
		{ "America/Bogota", "<-05>5" },
		{ "America/Buenos_Aires", "<-03>3" },
		{ "America/Chicago", "CST6CDT,M3.2.0,M11.1.0" },
		{ "America/Denver", "MST7MDT,M3.2.0,M11.1.0" },
		{ "America/Halifax", "AST4ADT,M3.2.0,M11.1.0" },
		{ "America/Lima", "<-05>5" },
		{ "America/Los_Angeles", "PST8PDT,M3.2.0,M11.1.0" },
		{ "America/Mexico_City", "CST6" },
		{ "America/New_York", "EST5EDT,M3.2.0,M11.1.0" },
		{ "America/Phoenix", "MST7" },
		{ "America/Santiago", "<-04>4<-03>,M9.1.6/24,M4.1.6/24" },
		{ "America/Sao_Paulo", "<-03>3" },
		{ "America/St_Johns", "NST3:30NDT,M3.2.0,M11.1.0" },
		{ "America/Toronto", "EST5EDT,M3.2.0,M11.1.0" },
		{ "America/Vancouver", "MST7" },		// Permanent daylight time since November 2026
		{ "Asia/Bangkok", "<+07>-7" },
		{ "Asia/Dhaka", "<+06>-6" },
		{ "Asia/Dubai", "<+04>-4" },
		{ "Asia/Ho_Chi_Minh", "<+07>-7" },
		{ "Asia/Hong_Kong", "HKT-8" },
		{ "Asia/Jakarta", "WIB-7" },
		{ "Asia/Jerusalem", "IST-2IDT,M3.4.4/26,M10.5.0" },
		{ "Asia/Karachi", "PKT-5" },
		{ "Asia/Kathmandu", "<+0545>-5:45" },
		{ "Asia/Kolkata", "IST-5:30" },
		{ "Asia/Manila", "PST-8" },
		{ "Asia/Riyadh", "<+03>-3" },
		{ "Asia/Seoul", "KST-9" },
		{ "Asia/Shanghai", "CST-8" },
		{ "Asia/Singapore", "<+08>-8" },
		{ "Asia/Taipei", "CST-8" },
		{ "Asia/Tehran", "<+0330>-3:30" },
		{ "Asia/Tokyo", "JST-9" },
		{ "Atlantic/Azores", "<-01>1<+00>,M3.5.0/0,M10.5.0/1" },
		{ "Atlantic/Canary", "WET0WEST,M3.5.0/1,M10.5.0" },
		{ "Atlantic/Reykjavik", "GMT0" },
		{ "Australia/Adelaide", "ACST-9:30ACDT,M10.1.0,M4.1.0/3" },
		{ "Australia/Brisbane", "AEST-10" },
		{ "Australia/Darwin", "ACST-9:30" },
		{ "Australia/Hobart", "AEST-10AEDT,M10.1.0,M4.1.0/3" },
		{ "Australia/Melbourne", "AEST-10AEDT,M10.1.0,M4.1.0/3" },
		{ "Australia/Perth", "AWST-8" },
		{ "Australia/Sydney", "AEST-10AEDT,M10.1.0,M4.1.0/3" },
		{ "Europe/Amsterdam", "CET-1CEST,M3.5.0,M10.5.0/3" },
		{ "Europe/Athens", "EET-2EEST,M3.5.0/3,M10.5.0/4" },
		{ "Europe/Berlin", "CET-1CEST,M3.5.0,M10.5.0/3" },
		{ "Europe/Brussels", "CET-1CEST,M3.5.0,M10.5.0/3" },
		{ "Europe/Bucharest", "EET-2EEST,M3.5.0/3,M10.5.0/4" },
		{ "Europe/Budapest", "CET-1CEST,M3.5.0,M10.5.0/3" },
		{ "Europe/Copenhagen", "CET-1CEST,M3.5.0,M10.5.0/3" },
		{ "Europe/Dublin", "GMT0IST,M3.5.0/1,M10.5.0" },
		{ "Europe/Helsinki", "EET-2EEST,M3.5.0/3,M10.5.0/4" },
		{ "Europe/Istanbul", "<+03>-3" },
		{ "Europe/Kyiv", "EET-2EEST,M3.5.0/3,M10.5.0/4" },
		{ "Europe/Lisbon", "WET0WEST,M3.5.0/1,M10.5.0" },
		{ "Europe/London", "GMT0BST,M3.5.0/1,M10.5.0" },
		{ "Europe/Madrid", "CET-1CEST,M3.5.0,M10.5.0/3" },
		{ "Europe/Moscow", "MSK-3" },
		{ "Europe/Oslo", "CET-1CEST,M3.5.0,M10.5.0/3" },
		{ "Europe/Paris", "CET-1CEST,M3.5.0,M10.5.0/3" },
		{ "Europe/Prague", "CET-1CEST,M3.5.0,M10.5.0/3" },
		{ "Europe/Rome", "CET-1CEST,M3.5.0,M10.5.0/3" },
		{ "Europe/Stockholm", "CET-1CEST,M3.5.0,M10.5.0/3" },
		{ "Europe/Vienna", "CET-1CEST,M3.5.0,M10.5.0/3" },
		{ "Europe/Warsaw", "CET-1CEST,M3.5.0,M10.5.0/3" },
		{ "Europe/Zurich", "CET-1CEST,M3.5.0,M10.5.0/3" },
		{ "Pacific/Auckland", "NZST-12NZDT,M9.5.0,M4.1.0/3" },
		{ "Pacific/Fiji", "<+12>-12" },
		{ "Pacific/Honolulu", "HST10" },
	};
	constexpr size_t COUNT = sizeof(ZONES) / sizeof(ZONES[0]);
}

namespace timezones
{
	size_t count()
	{
		return COUNT;
	}

	const char* name(size_t index)
	{
		return index < COUNT ? ZONES[index].name : ZONES[0].name;
	}

	const char* posix(size_t index)
	{
		return index < COUNT ? ZONES[index].posix : ZONES[0].posix;
	}

	int find(const char* zoneName)
	{
		for (size_t i = 0; i < COUNT; i++)
		{
			if (strcmp(ZONES[i].name, zoneName) == 0)
			{
				return static_cast<int>(i);
			}
		}
		return -1;
	}

	const char* posixFor(const char* zoneName)
	{
		const int i = find(zoneName);
		return i < 0 ? ZONES[0].posix : ZONES[i].posix;
	}
}
