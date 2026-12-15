#include "core/dll_loader.hpp"

#include <cstring>
#include <fstream>

namespace ls {

namespace {

template <typename T>
bool readAt(const std::vector<uint8_t>& buf, size_t off, T& out) {
    if (off + sizeof(T) > buf.size()) return false;
    std::memcpy(&out, buf.data() + off, sizeof(T));
    return true;
}

struct Section {
    uint32_t virtualAddress;
    uint32_t virtualSize;
    uint32_t rawOffset;
    uint32_t rawSize;
};

bool rvaToOffset(uint32_t rva, const std::vector<Section>& secs, size_t fileSize, size_t& outOff) {
    for (const auto& s : secs) {
        const uint32_t span = std::max(s.virtualSize, s.rawSize);
        if (rva >= s.virtualAddress && rva < s.virtualAddress + span) {
            const uint32_t delta = rva - s.virtualAddress;
            if (delta < s.rawSize && static_cast<size_t>(s.rawOffset) + delta < fileSize) {
                outOff = static_cast<size_t>(s.rawOffset) + delta;
                return true;
            }
        }
    }
    return false;
}

struct ResDir {
    uint32_t characteristics;
    uint32_t timeDateStamp;
    uint16_t majorVersion;
    uint16_t minorVersion;
    uint16_t numNamed;
    uint16_t numId;
};

struct ResEntry {
    uint32_t nameOrId;
    uint32_t offsetToData;
};

struct ResDataEntry {
    uint32_t offsetToDataRva;
    uint32_t size;
    uint32_t codePage;
    uint32_t reserved;
};

} // namespace

bool DllShaders::hasSpirv(uint32_t resourceId) const {
    auto it = rcdata.find(resourceId);
    if (it == rcdata.end() || it->second.size() < 4) return false;
    uint32_t magic = 0;
    std::memcpy(&magic, it->second.data(), 4);
    return magic == 0x07230203u;
}

const std::vector<uint8_t>& DllShaders::getSpirv(uint32_t resourceId) const {
    static const std::vector<uint8_t> empty;
    auto it = rcdata.find(resourceId);
    return (it != rcdata.end()) ? it->second : empty;
}

DllShaders DllLoader::loadFromFile(const std::string& path) {
    DllShaders res;
    std::ifstream ifs(path, std::ios::binary | std::ios::ate);
    if (!ifs) {
        res.error = "Unable to open DLL: " + path;
        return res;
    }
    const std::streamsize sz = ifs.tellg();
    if (sz < 256) {
        res.error = "File too small to be a valid PE DLL";
        return res;
    }
    ifs.seekg(0);
    std::vector<uint8_t> buf(static_cast<size_t>(sz));
    if (!ifs.read(reinterpret_cast<char*>(buf.data()), sz)) {
        res.error = "Failed to read DLL bytes";
        return res;
    }

    uint16_t mz = 0;
    uint32_t peOff = 0;
    if (!readAt(buf, 0, mz) || mz != 0x5A4Du || !readAt(buf, 0x3C, peOff)) {
        res.error = "Invalid DOS header";
        return res;
    }
    uint32_t peSig = 0;
    if (!readAt(buf, peOff, peSig) || peSig != 0x00004550u) {
        res.error = "Invalid PE signature";
        return res;
    }

    uint16_t numSections = 0;
    uint16_t optHdrSize = 0;
    if (!readAt(buf, peOff + 6, numSections) || !readAt(buf, peOff + 20, optHdrSize)) {
        res.error = "Corrupt COFF header";
        return res;
    }

    const size_t optOff = peOff + 24;
    uint16_t optMagic = 0;
    if (!readAt(buf, optOff, optMagic) || optMagic != 0x020Bu) {
        res.error = "Expected PE32+ (64-bit) DLL";
        return res;
    }

    // Resource DataDirectory is index 2: in PE32+, DataDirectory starts at optOff + 112.
    // Index 2 is at optOff + 112 + 2*8 = optOff + 128.
    uint32_t resRva = 0, resSize = 0;
    if (!readAt(buf, optOff + 128, resRva) || !readAt(buf, optOff + 132, resSize) || resRva == 0) {
        res.error = "No PE resource directory found";
        return res;
    }

    const size_t secOff = optOff + optHdrSize;
    std::vector<Section> secs;
    secs.reserve(numSections);
    for (uint16_t i = 0; i < numSections; ++i) {
        const size_t p = secOff + static_cast<size_t>(i) * 40;
        Section s{};
        if (!readAt(buf, p + 8, s.virtualSize) ||
            !readAt(buf, p + 12, s.virtualAddress) ||
            !readAt(buf, p + 16, s.rawSize) ||
            !readAt(buf, p + 20, s.rawOffset)) {
            res.error = "Corrupt section header";
            return res;
        }
        secs.push_back(s);
    }

    size_t resRootOff = 0;
    if (!rvaToOffset(resRva, secs, buf.size(), resRootOff)) {
        res.error = "Unable to map resource directory RVA";
        return res;
    }

    ResDir rootDir{};
    if (!readAt(buf, resRootOff, rootDir)) {
        res.error = "Corrupt root resource directory";
        return res;
    }

    const size_t rootEntries = static_cast<size_t>(rootDir.numNamed) + rootDir.numId;
    size_t rcdataOff = 0;
    bool foundRcdata = false;

    for (size_t i = 0; i < rootEntries; ++i) {
        ResEntry e{};
        if (!readAt(buf, resRootOff + sizeof(ResDir) + i * sizeof(ResEntry), e)) break;
        const bool isName = (e.nameOrId & 0x80000000u) != 0;
        const bool isDir = (e.offsetToData & 0x80000000u) != 0;
        if (!isName && e.nameOrId == 10 && isDir) { // 10 = RT_RCDATA
            rcdataOff = resRootOff + (e.offsetToData & 0x7FFFFFFFu);
            foundRcdata = true;
            break;
        }
    }

    if (!foundRcdata) {
        res.error = "RT_RCDATA directory missing in DLL";
        return res;
    }

    ResDir rcDir{};
    if (!readAt(buf, rcdataOff, rcDir)) {
        res.error = "Corrupt RT_RCDATA directory";
        return res;
    }

    const size_t rcEntries = static_cast<size_t>(rcDir.numNamed) + rcDir.numId;
    for (size_t i = 0; i < rcEntries; ++i) {
        ResEntry idEntry{};
        if (!readAt(buf, rcdataOff + sizeof(ResDir) + i * sizeof(ResEntry), idEntry)) break;
        if ((idEntry.nameOrId & 0x80000000u) != 0) continue; // skip named entries
        const uint32_t resId = idEntry.nameOrId;
        if ((idEntry.offsetToData & 0x80000000u) == 0) continue;

        const size_t langDirOff = resRootOff + (idEntry.offsetToData & 0x7FFFFFFFu);
        ResDir langDir{};
        if (!readAt(buf, langDirOff, langDir)) continue;
        if (langDir.numNamed + langDir.numId == 0) continue;

        ResEntry langEntry{};
        if (!readAt(buf, langDirOff + sizeof(ResDir), langEntry)) continue;
        if ((langEntry.offsetToData & 0x80000000u) != 0) continue;

        const size_t dataEntryOff = resRootOff + langEntry.offsetToData;
        ResDataEntry de{};
        if (!readAt(buf, dataEntryOff, de)) continue;

        size_t payloadOff = 0;
        if (!rvaToOffset(de.offsetToDataRva, secs, buf.size(), payloadOff)) continue;
        if (payloadOff + de.size > buf.size()) continue;

        if (de.size >= 4) {
            uint32_t magic = 0;
            std::memcpy(&magic, buf.data() + payloadOff, 4);
            if (magic == 0x07230203u) {
                std::vector<uint8_t> spv(buf.begin() + payloadOff, buf.begin() + payloadOff + de.size);
                res.rcdata.emplace(resId, std::move(spv));
                ++res.spirvCount;
            }
        }
    }

    res.valid = (res.spirvCount >= 98) && res.hasSpirv(303) && res.hasSpirv(304) && res.hasSpirv(305);
    if (!res.valid) {
        res.error = "DLL does not contain the expected 98 LSFG3 SPIR-V shaders (found " +
                    std::to_string(res.spirvCount) + ")";
    }
    return res;
}

} // namespace ls
