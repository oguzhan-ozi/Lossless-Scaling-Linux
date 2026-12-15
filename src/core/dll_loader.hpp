#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace ls {

struct DllShaders {
    std::unordered_map<uint32_t, std::vector<uint8_t>> rcdata; // resource ID -> raw bytes
    bool valid = false;
    int spirvCount = 0;
    std::string versionString;
    std::string error;

    bool hasSpirv(uint32_t resourceId) const;
    const std::vector<uint8_t>& getSpirv(uint32_t resourceId) const;
};

class DllLoader {
public:
    // Parses PE32+ RT_RCDATA from Lossless.dll (read-only) and extracts SPIR-V shaders (IDs 303..400).
    static DllShaders loadFromFile(const std::string& path);
};

} // namespace ls
