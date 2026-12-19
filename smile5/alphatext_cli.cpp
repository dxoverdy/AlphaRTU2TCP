// alphatext_cli - the firmware's own lookup texts (src/AlphaText.cpp) on the command line, for make_table.py.
//   alphatext_cli <kind> <value> [value2]     kinds: grid battstatus battrelay batttype workmode dispatch
//                                              sysfault battfault battwarn invwarn invfault
#include "../src/AlphaText.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
using namespace alphatext;
static void bits(size_t n, const char** out, uint32_t u1, uint32_t u2) {
	const char* sep = "";
	for (size_t i = 0; i < n; i++) { printf("%s%s", sep, out[i]); sep = ", "; }
	for (int b = 0; b < 32; b++) if (u1 >> b & 1) { printf("%sbit %d", sep, b); sep = ", "; }
	for (int b = 0; b < 32; b++) if (u2 >> b & 1) { printf("%sword 2 bit %d", sep, b); sep = ", "; }
	if (!*sep) printf("none");
}
int main(int argc, char** argv) {
	if (argc < 3) return 1;
	const char* k = argv[1];
	uint32_t v = strtoul(argv[2], nullptr, 0), v2 = argc > 3 ? strtoul(argv[3], nullptr, 0) : 0;
	const char* out[64]; uint32_t u1 = 0, u2 = 0;
	if (!strcmp(k, "grid")) { const char* n = gridCodeName(v); printf("%s %s", n ? n : "unknown", n ? gridCodeDescription(v) : ""); }
	else if (!strcmp(k, "battstatus")) printf("%s", batteryStatus(v));
	else if (!strcmp(k, "battrelay")) printf("%s", batteryRelayStatus(v));
	else if (!strcmp(k, "batttype")) printf("%s", batteryType(v));
	else if (!strcmp(k, "workmode")) printf("%s", inverterWorkMode(v));
	else if (!strcmp(k, "dispatch")) printf("%s", dispatchModeName(v));
	else if (!strcmp(k, "sysfault")) bits(systemFaults(v, out, 64, &u1), out, u1, 0);
	else if (!strcmp(k, "battfault")) bits(batteryFaults(v, out, 64, &u1), out, u1, 0);
	else if (!strcmp(k, "battwarn")) bits(batteryWarnings(v, out, 64, &u1), out, u1, 0);
	else if (!strcmp(k, "invwarn")) bits(inverterWarnings(v, v2, out, 64, &u1, &u2), out, u1, u2);
	else if (!strcmp(k, "invfault")) bits(inverterFaults(v, v2, out, 64, &u1, &u2), out, u1, u2);
	return 0;
}
