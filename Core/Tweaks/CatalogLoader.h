#pragma once

#include <QString>
#include <vector>

#include "Tweak.h"

// Lê o catálogo de tweaks (JSON embutido no .exe) para estruturas do motor.
namespace CatalogLoader {
std::vector<vx::TweakDef> load(const QString &resourcePath, QString *error = nullptr);
}
