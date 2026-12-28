#include "config_io.h"

#include <fstream>
#include <sstream>

namespace dh {

Config loadConfigFile(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return Config{};
    }
    std::ostringstream buffer;
    buffer << in.rdbuf();
    if (in.bad()) {
        return Config{};
    }
    return configFromText(buffer.str());
}

bool saveConfigFile(const std::filesystem::path& path, const Config& cfg) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        return false;
    }
    const std::string text = serializeConfig(cfg);
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    out.flush();
    return out.good();
}

} // namespace dh
