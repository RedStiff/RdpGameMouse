#include "wlan_boost.h"
#include <wlanapi.h>
#include <cstdarg>
#include <cstdio>

#pragma comment(lib, "wlanapi.lib")
#pragma comment(lib, "ole32.lib")

static const DWORD kPollMs = 500;
static const DWORD kHoldMs = 15000;
// Після перепідключення Wi-Fi драйвер може скинути налаштування, тож поки режим увімкнено,
// вони періодично застосовуються знову.
static const DWORD kReapplyMs = 10000;

static void (*g_log)(const wchar_t*);

static void Log(const wchar_t* fmt, ...) {
    if (!g_log) return;
    wchar_t buf[256];
    va_list args;
    va_start(args, fmt);
    vswprintf(buf, 256, fmt, args);
    va_end(args);
    g_log(buf);
}

// Застосовує режим до всіх підключених адаптерів. Повертає кількість адаптерів, де вдалося.
static int Apply(HANDLE h, bool on) {
    PWLAN_INTERFACE_INFO_LIST list = nullptr;
    if (WlanEnumInterfaces(h, nullptr, &list) != ERROR_SUCCESS) return 0;
    int ok = 0;
    for (DWORD i = 0; i < list->dwNumberOfItems; i++) {
        const WLAN_INTERFACE_INFO& itf = list->InterfaceInfo[i];
        if (itf.isState != wlan_interface_state_connected) continue;
        BOOL scan = on ? FALSE : TRUE, streaming = on ? TRUE : FALSE;
        DWORD r1 = WlanSetInterface(h, &itf.InterfaceGuid, wlan_intf_opcode_background_scan_enabled, sizeof(scan), &scan, nullptr);
        DWORD r2 = WlanSetInterface(h, &itf.InterfaceGuid, wlan_intf_opcode_media_streaming_mode, sizeof(streaming), &streaming, nullptr);
        if (r1 == ERROR_SUCCESS && r2 == ERROR_SUCCESS) ok++;
        else Log(L"Wi-Fi %ls: не вдалося змінити режим (%lu, %lu).", itf.strInterfaceDescription, r1, r2);
    }
    WlanFreeMemory(list);
    return ok;
}

static bool (*g_wanted)();
static HANDLE g_thread, g_stop;

static DWORD WINAPI BoostThread(void*) {
    HANDLE h = nullptr;
    DWORD lastWanted = 0, lastApply = 0;
    while (WaitForSingleObject(g_stop, kPollMs) == WAIT_TIMEOUT) {
        DWORD now = GetTickCount();
        if (g_wanted()) lastWanted = now;
        bool want = lastWanted && now - lastWanted < kHoldMs;
        if (want && (!h || now - lastApply > kReapplyMs)) {
            bool first = !h;
            DWORD version = 0;
            if (!h && WlanOpenHandle(2, nullptr, &version, &h) != ERROR_SUCCESS) h = nullptr;
            if (h) {
                int n = Apply(h, true);
                if (first && n) Log(L"Wi-Fi: режим низької затримки увімкнено.");
            }
            lastApply = now;
        } else if (!want && h) {
            Apply(h, false);
            WlanCloseHandle(h, nullptr);
            h = nullptr;
            Log(L"Wi-Fi: звичайний режим.");
        }
    }
    if (h) {
        Apply(h, false);
        WlanCloseHandle(h, nullptr);
    }
    return 0;
}

void StartWlanBoost(bool (*wanted)(), void (*log)(const wchar_t* msg)) {
    if (g_thread) return;
    g_wanted = wanted;
    g_log = log;
    g_stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    g_thread = CreateThread(nullptr, 0, BoostThread, nullptr, 0, nullptr);
}

void StopWlanBoost() {
    if (!g_thread) return;
    SetEvent(g_stop);
    WaitForSingleObject(g_thread, 3000);
    CloseHandle(g_thread);
    CloseHandle(g_stop);
    g_thread = g_stop = nullptr;
}
