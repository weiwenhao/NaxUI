typedef struct {
    unsigned int low;
    unsigned int high;
} filetime_compat;

__declspec(dllimport) void __stdcall GetSystemTimeAsFileTime(
        filetime_compat *filetime);

void __stdcall GetSystemTimePreciseAsFileTime(
        filetime_compat *filetime) {
    GetSystemTimeAsFileTime(filetime);
}

void *__imp_GetSystemTimePreciseAsFileTime =
        (void *) GetSystemTimePreciseAsFileTime;
