#pragma once

#include <filesystem>

#include "macro_core.h"

namespace dh {

// Fichier absent, illisible ou corrompu → valeurs par défaut (sans exception).
Config loadConfigFile(const std::filesystem::path& path);

// Écrit le fichier en binaire/tronqué. Retourne true si l'écriture a réussi.
bool saveConfigFile(const std::filesystem::path& path, const Config& cfg);

} // namespace dh
