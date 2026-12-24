#pragma once

// Descoberta dinâmica de serviços através do Service Control Manager (só Windows).
// Usado pela aplicação (análise/resumo) e pelo serviço privilegiado (revalidação no
// momento da alteração). Nunca altera nada: as alterações estão em ServiceEngine.

#ifdef _WIN32

#include "ServiceClassifier.h"

#include <string>
#include <vector>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace vytrix::service::scm {

std::wstring widen(const std::u16string &text);
std::u16string narrow16(const std::wstring &text);
std::string utf8(const std::wstring &text);
std::wstring fromUtf8(const std::string &text);

// Nomes internos de todos os serviços Win32 (próprio processo / partilhado e por utilizador).
DWORD enumerateNames(std::vector<std::wstring> &names);

// Resolve o nome canónico (o SCM é case-insensitive). Falha se não for um serviço Win32 existente.
DWORD canonicalName(const std::wstring &requested, std::wstring &canonical);

// Recolhe todos os factos usados na classificação. Campos que não puderam ser lidos
// ficam marcados como desconhecidos (nunca como "seguro").
DWORD inspect(const std::wstring &name, ServiceFacts &facts);

MachineContext collectContext();

DWORD queryStart(const std::wstring &name, DWORD &startType, DWORD &delayed, DWORD &state);
DWORD writeStart(const std::wstring &name, DWORD startType, DWORD delayed);

// Pára um serviço (sem cascata). stopped=false se já estava parado.
DWORD stopService(const std::wstring &name, DWORD timeoutMs, bool &stopped);
DWORD startService(const std::wstring &name, DWORD timeoutMs);

} // namespace vytrix::service::scm

#endif
