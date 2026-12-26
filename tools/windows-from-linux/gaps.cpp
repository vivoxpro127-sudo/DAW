// Two identifiers and one time function that the free Windows libraries lack.
#include <windows.h>
#include <initguid.h>
DEFINE_GUID(CLSID_D2D1Opacity, 0x811d79a4, 0xde28, 0x4454, 0x80, 0x94, 0xc6, 0x46, 0x85, 0xf8, 0xbd, 0x4c);
DEFINE_GUID(CLSID_SpVoice, 0x96749377, 0x3391, 0x11d2, 0x9e, 0xe3, 0x00, 0xc0, 0x4f, 0x79, 0x73, 0x96);
static int zoneName(size_t* length, char* name, size_t size, int summer) {
    TIME_ZONE_INFORMATION z; GetTimeZoneInformation(&z);
    const int n = WideCharToMultiByte(CP_ACP, 0, summer ? z.DaylightName : z.StandardName, -1, name, (int) size, nullptr, nullptr);
    if (length) *length = (size_t) (n > 0 ? n : 0); return n > 0 ? 0 : 22;
}
extern "C" { void* __imp__get_tzname = (void*) &zoneName; }
