#include "NvDrsRegistry.h"

#if defined(_WIN32) && defined(VYTRIX_HAS_NVAPI)

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstdlib>
#include <string>

#include "nvapi.h"
#include "NvApiDriverSettings.h"

using namespace vx;

namespace {

std::string nvError(NvAPI_Status st)
{
    NvAPI_ShortString msg{};
    NvAPI_GetErrorMessage(st, msg);
    std::string out = std::string("NVAPI: ") + msg;
    if (st == NVAPI_LIBRARY_NOT_FOUND || st == NVAPI_NVIDIA_DEVICE_NOT_FOUND || st == NVAPI_NO_IMPLEMENTATION)
        out += " (é preciso uma placa NVIDIA com o driver instalado)";
    else if (st == NVAPI_INVALID_USER_PRIVILEGE)
        out += " (precisa de administrador)";
    return out;
}

// Sessão DRS aberta só durante uma operação.
class Session
{
public:
    Session()
    {
        status = NvAPI_Initialize();
        if (status != NVAPI_OK) return;
        initialized = true;
        status = NvAPI_DRS_CreateSession(&handle);
        if (status != NVAPI_OK) return;
        created = true;
        status = NvAPI_DRS_LoadSettings(handle);
        if (status != NVAPI_OK) return;
        status = NvAPI_DRS_GetBaseProfile(handle, &profile);
    }
    ~Session()
    {
        if (created) NvAPI_DRS_DestroySession(handle);
        if (initialized) NvAPI_Unload();
    }
    Session(const Session &) = delete;
    Session &operator=(const Session &) = delete;

    bool ok() const { return status == NVAPI_OK; }

    NvAPI_Status status = NVAPI_OK;
    NvDRSSessionHandle handle = nullptr;
    NvDRSProfileHandle profile = nullptr;

private:
    bool initialized = false;
    bool created = false;
};

bool parseId(const RegKey &key, NvU32 &id, std::string &err)
{
    if (key.hive != Hive::NvDrs || key.name.empty()) { err = "chave NVIDIA inválida"; return false; }
    char *end = nullptr;
    const unsigned long v = std::strtoul(key.name.c_str(), &end, 16);
    if (end == nullptr || *end != '\0') { err = "id de setting NVIDIA inválido: " + key.name; return false; }
    id = static_cast<NvU32>(v);
    return true;
}

} // namespace

bool NvDrsRegistry::read(const RegKey &key, std::optional<RegValue> &out, std::string &err)
{
    out.reset();
    NvU32 id = 0;
    if (!parseId(key, id, err)) return false;

    Session s;
    if (!s.ok()) { err = nvError(s.status); return false; }

    NVDRS_SETTING setting{};
    setting.version = NVDRS_SETTING_VER;
    const NvAPI_Status st = NvAPI_DRS_GetSetting(s.handle, s.profile, id, &setting);
    if (st == NVAPI_SETTING_NOT_FOUND) return true;
    if (st != NVAPI_OK) { err = nvError(st); return false; }

    // Se o valor vem do padrão do driver, o utilizador não definiu nada: conta como "não existe".
    if (setting.settingLocation == NVDRS_DEFAULT_PROFILE_LOCATION) return true;
    if (setting.settingType != NVDRS_DWORD_TYPE) { err = "tipo de setting NVIDIA não suportado"; return false; }
    out = RegValue::dword(setting.u32CurrentValue);
    return true;
}

bool NvDrsRegistry::write(const RegKey &key, const RegValue &value, std::string &err)
{
    NvU32 id = 0;
    if (!parseId(key, id, err)) return false;
    if (value.type != RegType::Dword) { err = "o perfil NVIDIA só aceita números (DWORD)"; return false; }

    Session s;
    if (!s.ok()) { err = nvError(s.status); return false; }

    NVDRS_SETTING setting{};
    setting.version = NVDRS_SETTING_VER;
    setting.settingId = id;
    setting.settingType = NVDRS_DWORD_TYPE;
    setting.settingLocation = NVDRS_CURRENT_PROFILE_LOCATION;
    setting.u32CurrentValue = static_cast<NvU32>(value.number);

    NvAPI_Status st = NvAPI_DRS_SetSetting(s.handle, s.profile, &setting);
    if (st != NVAPI_OK) { err = nvError(st); return false; }
    st = NvAPI_DRS_SaveSettings(s.handle);
    if (st != NVAPI_OK) { err = nvError(st); return false; }
    return true;
}

bool NvDrsRegistry::remove(const RegKey &key, std::string &err)
{
    NvU32 id = 0;
    if (!parseId(key, id, err)) return false;

    Session s;
    if (!s.ok()) { err = nvError(s.status); return false; }

    NvAPI_Status st = NvAPI_DRS_DeleteProfileSetting(s.handle, s.profile, id);
    if (st == NVAPI_SETTING_NOT_FOUND) return true;
    if (st != NVAPI_OK) { err = nvError(st); return false; }
    st = NvAPI_DRS_SaveSettings(s.handle);
    if (st != NVAPI_OK) { err = nvError(st); return false; }
    return true;
}

#else // sem NVAPI

bool NvDrsRegistry::read(const vx::RegKey &, std::optional<vx::RegValue> &, std::string &err)
{ err = "ajustes NVIDIA indisponíveis nesta compilação"; return false; }
bool NvDrsRegistry::write(const vx::RegKey &, const vx::RegValue &, std::string &err)
{ err = "ajustes NVIDIA indisponíveis nesta compilação"; return false; }
bool NvDrsRegistry::remove(const vx::RegKey &, std::string &err)
{ err = "ajustes NVIDIA indisponíveis nesta compilação"; return false; }

#endif
