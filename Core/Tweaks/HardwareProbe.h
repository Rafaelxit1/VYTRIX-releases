#pragma once

#include "Tweak.h"

// Deteta o essencial do PC para esconder tweaks que não se aplicam (placa gráfica, portátil, Windows).
// Só leitura: não altera nada.
namespace HardwareProbe {
vx::HwProfile probe();
}
