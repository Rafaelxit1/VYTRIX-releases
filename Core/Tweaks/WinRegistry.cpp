#include "WinRegistry.h"

#ifdef _WIN32

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstring>
#include <vector>

using namespace vx;

namespace {

std::wstring widen(const std::string &s)
{
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

std::string narrow(const std::wstring &w)
{
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

HKEY rootOf(Hive h) { return h == Hive::HKLM ? HKEY_LOCAL_MACHINE : HKEY_CURRENT_USER; }

std::string errText(LONG code)
{
    if (code == ERROR_ACCESS_DENIED)
        return "acesso negado (precisa de administrador ou está protegido pelo Windows)";
    return "erro do Windows " + std::to_string(static_cast<long>(code));
}

bool notFound(LONG code) { return code == ERROR_FILE_NOT_FOUND || code == ERROR_PATH_NOT_FOUND; }

} // namespace

bool WinRegistry::read(const RegKey &key, std::optional<RegValue> &out, std::string &err)
{
    out.reset();
    HKEY h = nullptr;
    LONG rc = RegOpenKeyExW(rootOf(key.hive), widen(key.path).c_str(), 0,
                            KEY_QUERY_VALUE | KEY_WOW64_64KEY, &h);
    if (notFound(rc)) return true;
    if (rc != ERROR_SUCCESS) { err = errText(rc); return false; }

    const std::wstring name = widen(key.name);
    DWORD type = 0, size = 0;
    rc = RegQueryValueExW(h, name.c_str(), nullptr, &type, nullptr, &size);
    if (notFound(rc)) { RegCloseKey(h); return true; }
    if (rc != ERROR_SUCCESS) { RegCloseKey(h); err = errText(rc); return false; }

    std::vector<BYTE> buf(size + 4, 0);
    DWORD got = size;
    rc = RegQueryValueExW(h, name.c_str(), nullptr, &type, buf.data(), &got);
    RegCloseKey(h);
    if (rc != ERROR_SUCCESS) { err = errText(rc); return false; }

    if (type == REG_DWORD && got == sizeof(DWORD)) {
        DWORD v = 0;
        memcpy(&v, buf.data(), sizeof v);
        out = RegValue::dword(v);
    } else if (type == REG_QWORD && got == sizeof(ULONGLONG)) {
        ULONGLONG v = 0;
        memcpy(&v, buf.data(), sizeof v);
        out = RegValue::qword(v);
    } else if (type == REG_SZ || type == REG_EXPAND_SZ) {
        std::wstring w(reinterpret_cast<const wchar_t *>(buf.data()), got / sizeof(wchar_t));
        while (!w.empty() && w.back() == L'\0') w.pop_back();
        out = RegValue::str(narrow(w));
    } else {
        // Tipo que o VYTRIX não sabe repor com exatidão: recusa em vez de arriscar.
        err = "tipo de valor não suportado (tipo " + std::to_string(type) + ")";
        return false;
    }
    return true;
}

bool WinRegistry::write(const RegKey &key, const RegValue &value, std::string &err)
{
    HKEY h = nullptr;
    LONG rc = RegCreateKeyExW(rootOf(key.hive), widen(key.path).c_str(), 0, nullptr, 0,
                              KEY_SET_VALUE | KEY_WOW64_64KEY, nullptr, &h, nullptr);
    if (rc != ERROR_SUCCESS) { err = errText(rc); return false; }

    const std::wstring name = widen(key.name);
    switch (value.type) {
    case RegType::Dword: {
        const DWORD v = static_cast<DWORD>(value.number);
        rc = RegSetValueExW(h, name.c_str(), 0, REG_DWORD, reinterpret_cast<const BYTE *>(&v), sizeof v);
        break;
    }
    case RegType::Qword: {
        const ULONGLONG v = value.number;
        rc = RegSetValueExW(h, name.c_str(), 0, REG_QWORD, reinterpret_cast<const BYTE *>(&v), sizeof v);
        break;
    }
    case RegType::String: {
        const std::wstring w = widen(value.text);
        rc = RegSetValueExW(h, name.c_str(), 0, REG_SZ, reinterpret_cast<const BYTE *>(w.c_str()),
                            static_cast<DWORD>((w.size() + 1) * sizeof(wchar_t)));
        break;
    }
    }
    RegCloseKey(h);
    if (rc != ERROR_SUCCESS) { err = errText(rc); return false; }
    return true;
}

bool WinRegistry::remove(const RegKey &key, std::string &err)
{
    HKEY h = nullptr;
    LONG rc = RegOpenKeyExW(rootOf(key.hive), widen(key.path).c_str(), 0,
                            KEY_SET_VALUE | KEY_WOW64_64KEY, &h);
    if (notFound(rc)) return true;
    if (rc != ERROR_SUCCESS) { err = errText(rc); return false; }
    rc = RegDeleteValueW(h, widen(key.name).c_str());
    RegCloseKey(h);
    if (rc != ERROR_SUCCESS && !notFound(rc)) { err = errText(rc); return false; }
    return true;
}

#else // não Windows

bool WinRegistry::read(const vx::RegKey &, std::optional<vx::RegValue> &, std::string &err)
{ err = "só funciona no Windows"; return false; }
bool WinRegistry::write(const vx::RegKey &, const vx::RegValue &, std::string &err)
{ err = "só funciona no Windows"; return false; }
bool WinRegistry::remove(const vx::RegKey &, std::string &err)
{ err = "só funciona no Windows"; return false; }

#endif
