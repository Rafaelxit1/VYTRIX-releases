#include "HardwareProbe.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cctype>
#include <string>

namespace {

std::string lower(std::wstring w)
{
    std::string s;
    for (wchar_t c : w) s.push_back(c < 128 ? static_cast<char>(std::tolower(static_cast<unsigned char>(c))) : '?');
    return s;
}

// Placas gráficas: classe "Display" do Windows. Cada placa tem um MatchingDeviceId "pci\ven_10de&dev_...".
void scanGpus(vx::HwProfile &hw)
{
    HKEY cls = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE,
                      L"SYSTEM\\CurrentControlSet\\Control\\Class\\{4d36e968-e325-11ce-bfc1-08002be10318}",
                      0, KEY_ENUMERATE_SUB_KEYS | KEY_WOW64_64KEY, &cls) != ERROR_SUCCESS)
        return;

    for (DWORD i = 0;; ++i) {
        wchar_t name[64];
        DWORD len = 64;
        if (RegEnumKeyExW(cls, i, name, &len, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS)
            break;
        HKEY sub = nullptr;
        if (RegOpenKeyExW(cls, name, 0, KEY_QUERY_VALUE | KEY_WOW64_64KEY, &sub) != ERROR_SUCCESS)
            continue;
        wchar_t id[512];
        DWORD size = sizeof(id) - sizeof(wchar_t);
        DWORD type = 0;
        if (RegQueryValueExW(sub, L"MatchingDeviceId", nullptr, &type, reinterpret_cast<LPBYTE>(id), &size) == ERROR_SUCCESS
            && type == REG_SZ) {
            id[size / sizeof(wchar_t)] = L'\0';
            const std::string s = lower(id);
            if (s.find("ven_10de") != std::string::npos) hw.nvidia = true;
            if (s.find("ven_1002") != std::string::npos) hw.amd = true;
            if (s.find("ven_8086") != std::string::npos) hw.intelGpu = true;
        }
        RegCloseKey(sub);
    }
    RegCloseKey(cls);
}

int windowsBuild()
{
    wchar_t buf[32];
    DWORD size = sizeof(buf);
    if (RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion",
                     L"CurrentBuildNumber", RRF_RT_REG_SZ | RRF_SUBKEY_WOW6464KEY, nullptr, buf, &size) != ERROR_SUCCESS)
        return 0;
    return _wtoi(buf);
}

} // namespace

namespace HardwareProbe {
vx::HwProfile probe()
{
    vx::HwProfile hw;
    scanGpus(hw);
    hw.build = windowsBuild();
    SYSTEM_POWER_STATUS sps{};
    if (GetSystemPowerStatus(&sps))
        hw.laptop = sps.BatteryFlag != 128 && sps.BatteryFlag != 255;  // 128 = sem bateria, 255 = desconhecido
    return hw;
}
}

#else

namespace HardwareProbe {
vx::HwProfile probe() { return {}; }
}

#endif
