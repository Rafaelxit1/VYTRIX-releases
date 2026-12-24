#pragma once

// Administrador só quando necessário: o VYTRIX arranca normal e, se um tweak do sistema
// (HKLM) precisar, o utilizador escolhe "Reiniciar como administrador" (pedido UAC do Windows).
namespace Elevation {
bool isAdmin();
// Abre uma nova instância elevada (--elevated). true se o utilizador aceitou o UAC.
bool relaunchAsAdmin();
}
