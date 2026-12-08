// Checks that this user may switch Wi-Fi to low-latency mode and that Windows restores it when
// the handle closes. Prints background-scan / streaming-mode state before, during and after.
#include <windows.h>
#include <wlanapi.h>
#include <cstdio>
#pragma comment(lib, "wlanapi.lib")
#pragma comment(lib, "ole32.lib")

static void Show(const char* when) {
    HANDLE h; DWORD v;
    if (WlanOpenHandle(2, nullptr, &v, &h)) return;
    PWLAN_INTERFACE_INFO_LIST list;
    WlanEnumInterfaces(h, nullptr, &list);
    for (DWORD i = 0; i < list->dwNumberOfItems; i++) {
        GUID g = list->InterfaceInfo[i].InterfaceGuid;
        DWORD size; PVOID p; BOOL scan = -1, stream = -1;
        if (!WlanQueryInterface(h, &g, wlan_intf_opcode_background_scan_enabled, nullptr, &size, &p, nullptr)) { scan = *(BOOL*)p; WlanFreeMemory(p); }
        if (!WlanQueryInterface(h, &g, wlan_intf_opcode_media_streaming_mode, nullptr, &size, &p, nullptr)) { stream = *(BOOL*)p; WlanFreeMemory(p); }
        printf("%-7s %ls: background_scan=%d streaming=%d\n", when, list->InterfaceInfo[i].strInterfaceDescription, scan, stream);
    }
    WlanFreeMemory(list);
    WlanCloseHandle(h, nullptr);
}

int main(int argc, char** argv) {
    if (argc > 1 && !strcmp(argv[1], "show")) {  // only print the current state
        Show("now");
        return 0;
    }
    Show("before");
    HANDLE h; DWORD v;
    WlanOpenHandle(2, nullptr, &v, &h);
    PWLAN_INTERFACE_INFO_LIST list;
    WlanEnumInterfaces(h, nullptr, &list);
    for (DWORD i = 0; i < list->dwNumberOfItems; i++) {
        BOOL f = FALSE, t = TRUE;
        DWORD r1 = WlanSetInterface(h, &list->InterfaceInfo[i].InterfaceGuid, wlan_intf_opcode_background_scan_enabled, sizeof f, &f, nullptr);
        DWORD r2 = WlanSetInterface(h, &list->InterfaceInfo[i].InterfaceGuid, wlan_intf_opcode_media_streaming_mode, sizeof t, &t, nullptr);
        printf("set: scan=%lu streaming=%lu\n", r1, r2);
    }
    WlanFreeMemory(list);
    Show("during");
    WlanCloseHandle(h, nullptr);  // no explicit restore: checks Windows reverts on close
    Sleep(500);
    Show("after");
    return 0;
}
