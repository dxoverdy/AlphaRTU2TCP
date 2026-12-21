/*
Ui.h - front panel: status pages, menu and editors on the OLED, driven by the navigation keys.

	Asleep    -> any key wakes (that press does nothing else)
	Status    LEFT/RIGHT page   SET or MID menu   BACK sleep
	Menu      UP/DOWN move      SET/MID/RIGHT select   BACK/LEFT back
	Editor    UP/DOWN change (hold to speed up)   LEFT/RIGHT next field   SET/MID accept   BACK cancel
	Confirm   SET/MID go        BACK edit again

The screen turns off after the "Screen timeout" setting with no key presses.
*/
#pragma once

#include <stdint.h>

namespace ui
{
	void begin(bool safeMode);
	void loop();
	uint32_t msSinceKey();		// Since the last key press (panel or web)
}
