#include "worldsave/WorldSaveScanner.h"
#include "render/BlockColorMap.h"
#include "state/LanguageManager.h"
#include "state/MapCacheManager.h"
#include "state/MapRenderState.h"

#include "ll/api/service/Bedrock.h"
#include "mc/world/level/Level.h"
#include "mc/world/level/biome/Biome.h"
#include "mc/world/level/biome/BiomeIdType.h"
#include "mc/world/level/biome/registry/BiomeRegistry.h"
#include "mc/world/level/levelgen/synth/PerlinSimplexNoise.h"
#include "mc/world/level/storage/DBStorage.h"
#include "mc/world/level/storage/LevelStorage.h"
#include "mc/world/level/storage/db_helpers/Category.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace WorldSaveScanner {
namespace {

// ==================== 扫描状态与线程同步 ====================
std::atomic<bool> s_isScanning{false};
std::atomic<bool> s_cancelRequested{false};
std::atomic<bool> s_isCompleted{false};
std::atomic<int> s_processedChunks{0};
std::atomic<int> s_totalChunks{0};

std::mutex s_stateMutex;
std::string s_statusMessage;
std::chrono::steady_clock::time_point s_startTime;
float s_lastElapsedSeconds = 0.0f;

std::mutex s_threadMutex;
std::thread s_workerThread;

void SetStatus(std::string msg) {
    std::lock_guard<std::mutex> lock(s_stateMutex);
    s_statusMessage = std::move(msg);
}

void UpdateElapsedLocked() {
    if (s_isScanning.load(std::memory_order_relaxed)) {
        auto now = std::chrono::steady_clock::now();
        s_lastElapsedSeconds = std::chrono::duration<float>(now - s_startTime).count();
    }
}

// ==================== 二进制读取工具 ====================
struct ByteReader {
    const uint8_t* data = nullptr;
    size_t size = 0;
    size_t pos = 0;

    bool CanRead(size_t n) const noexcept { return pos <= size && (size - pos) >= n; }

    bool ReadU8(uint8_t& out) noexcept {
        if (!CanRead(1)) return false;
        out = data[pos++];
        return true;
    }

    bool ReadI8(int8_t& out) noexcept {
        uint8_t v = 0;
        if (!ReadU8(v)) return false;
        out = static_cast<int8_t>(v);
        return true;
    }

    bool ReadU16LE(uint16_t& out) noexcept {
        if (!CanRead(2)) return false;
        out = static_cast<uint16_t>(data[pos]) | (static_cast<uint16_t>(data[pos + 1]) << 8);
        pos += 2;
        return true;
    }

    bool ReadI32LE(int32_t& out) noexcept {
        if (!CanRead(4)) return false;
        uint32_t v = static_cast<uint32_t>(data[pos]) |
                     (static_cast<uint32_t>(data[pos + 1]) << 8) |
                     (static_cast<uint32_t>(data[pos + 2]) << 16) |
                     (static_cast<uint32_t>(data[pos + 3]) << 24);
        pos += 4;
        out = static_cast<int32_t>(v);
        return true;
    }

    bool ReadU32LE(uint32_t& out) noexcept {
        int32_t v = 0;
        if (!ReadI32LE(v)) return false;
        out = static_cast<uint32_t>(v);
        return true;
    }

    bool Skip(size_t n) noexcept {
        if (!CanRead(n)) return false;
        pos += n;
        return true;
    }

    bool ReadStringLE(std::string_view& out) noexcept {
        uint16_t len = 0;
        if (!ReadU16LE(len)) return false;
        if (!CanRead(len)) return false;
        out = std::string_view(reinterpret_cast<const char*>(data + pos), len);
        pos += len;
        return true;
    }
};

inline int32_t ReadI32LEUnaligned(const char* p) noexcept {
    uint32_t v = static_cast<uint32_t>(static_cast<uint8_t>(p[0])) |
                 (static_cast<uint32_t>(static_cast<uint8_t>(p[1])) << 8) |
                 (static_cast<uint32_t>(static_cast<uint8_t>(p[2])) << 16) |
                 (static_cast<uint32_t>(static_cast<uint8_t>(p[3])) << 24);
    return static_cast<int32_t>(v);
}

inline int FloorDiv(int a, int b) noexcept {
    int q = a / b;
    int r = a % b;
    if (r != 0 && ((r < 0) != (b < 0))) --q;
    return q;
}

inline uint64_t PackChunkCoord(int cx, int cz) noexcept {
    return (static_cast<uint64_t>(static_cast<uint32_t>(cx)) << 32) |
           static_cast<uint32_t>(cz);
}

inline void UnpackChunkCoord(uint64_t key, int& cx, int& cz) noexcept {
    cx = static_cast<int>(static_cast<uint32_t>(key >> 32));
    cz = static_cast<int>(static_cast<uint32_t>(key & 0xFFFFFFFFu));
}

inline uint64_t PackRegionCoord(int rx, int rz) noexcept {
    return PackChunkCoord(rx, rz);
}

inline void UnpackRegionCoord(uint64_t key, int& rx, int& rz) noexcept {
    UnpackChunkCoord(key, rx, rz);
}

// ==================== 轻量级 Little-Endian NBT 解析器 ====================
// 提取方块 CompoundTag 中的 "name" 与可选 "states.pillar_axis"，其余字段安全跳过。
bool SkipNbtPayload(ByteReader& r, uint8_t tagType, int depth) noexcept {
    if (depth > 32) return false;
    switch (tagType) {
        case 0: return true;
        case 1: return r.Skip(1);
        case 2: return r.Skip(2);
        case 3:
        case 5: return r.Skip(4);
        case 4:
        case 6: return r.Skip(8);
        case 7: { // ByteArray
            int32_t len = 0;
            if (!r.ReadI32LE(len) || len < 0) return false;
            return r.Skip(static_cast<size_t>(len));
        }
        case 8: { // String
            std::string_view sv;
            return r.ReadStringLE(sv);
        }
        case 9: { // List
            uint8_t elemType = 0;
            int32_t count = 0;
            if (!r.ReadU8(elemType) || !r.ReadI32LE(count) || count < 0 || count > 65536) return false;
            if (elemType == 0 && count > 0) return false;
            for (int32_t i = 0; i < count; ++i) {
                if (!SkipNbtPayload(r, elemType, depth + 1)) return false;
            }
            return true;
        }
        case 10: { // Compound
            while (true) {
                uint8_t childType = 0;
                if (!r.ReadU8(childType)) return false;
                if (childType == 0) return true;
                std::string_view childName;
                if (!r.ReadStringLE(childName)) return false;
                if (!SkipNbtPayload(r, childType, depth + 1)) return false;
            }
        }
        case 11: { // IntArray
            int32_t len = 0;
            if (!r.ReadI32LE(len) || len < 0 || len > 1048576) return false;
            return r.Skip(static_cast<size_t>(len) * 4);
        }
        case 12: { // LongArray
            int32_t len = 0;
            if (!r.ReadI32LE(len) || len < 0 || len > 1048576) return false;
            return r.Skip(static_cast<size_t>(len) * 8);
        }
        default:
            return false;
    }
}

bool ReadStatesCompound(ByteReader& r, bool& outHorizontalPillar) noexcept {
    while (true) {
        uint8_t childType = 0;
        if (!r.ReadU8(childType)) return false;
        if (childType == 0) return true;

        std::string_view childName;
        if (!r.ReadStringLE(childName)) return false;

        if (childType == 8 && childName == "pillar_axis") {
            std::string_view val;
            if (!r.ReadStringLE(val)) return false;
            if (val == "x" || val == "z") outHorizontalPillar = true;
        } else {
            if (!SkipNbtPayload(r, childType, 2)) return false;
        }
    }
}

bool ReadBlockCompoundInfo(ByteReader& r, std::string& outName, bool& outHorizontalPillar) {
    outName.clear();
    outHorizontalPillar = false;

    uint8_t rootType = 0;
    if (!r.ReadU8(rootType) || rootType != 10) return false;
    std::string_view rootName;
    if (!r.ReadStringLE(rootName)) return false;

    while (true) {
        uint8_t fieldType = 0;
        if (!r.ReadU8(fieldType)) return false;
        if (fieldType == 0) return true;

        std::string_view fieldName;
        if (!r.ReadStringLE(fieldName)) return false;

        if (fieldType == 8 && fieldName == "name") {
            std::string_view val;
            if (!r.ReadStringLE(val)) return false;
            outName.assign(val.data(), val.size());
        } else if (fieldType == 10 && fieldName == "states") {
            if (!ReadStatesCompound(r, outHorizontalPillar)) return false;
        } else {
            if (!SkipNbtPayload(r, fieldType, 1)) return false;
        }
    }
}

bool ReadVarInt32(ByteReader& r, int32_t& out) noexcept {
    uint32_t result = 0;
    int shift = 0;
    for (int i = 0; i < 5; ++i) {
        uint8_t b = 0;
        if (!r.ReadU8(b)) return false;
        result |= static_cast<uint32_t>(b & 0x7F) << shift;
        if ((b & 0x80) == 0) {
            out = static_cast<int32_t>((result >> 1) ^ (~(result & 1) + 1));
            return true;
        }
        shift += 7;
    }
    return false;
}

// ==================== 区块 key 构造与解析 ====================
constexpr uint8_t kTagData3D = 0x2B;
constexpr uint8_t kTagVersion = 0x2C;
constexpr uint8_t kTagSubChunkPrefix = 0x2F;
constexpr uint8_t kTagLegacyVersion = 0x76;

std::string MakeChunkKey(int cx, int cz, int dimId, uint8_t tag, int8_t subY = 0, bool hasSubY = false) {
    std::string key;
    key.reserve(dimId == 0 ? 10 : 14);
    auto appendI32 = [&](int32_t v) {
        uint32_t u = static_cast<uint32_t>(v);
        key.push_back(static_cast<char>(u & 0xFF));
        key.push_back(static_cast<char>((u >> 8) & 0xFF));
        key.push_back(static_cast<char>((u >> 16) & 0xFF));
        key.push_back(static_cast<char>((u >> 24) & 0xFF));
    };
    appendI32(cx);
    appendI32(cz);
    if (dimId != 0) appendI32(dimId);
    key.push_back(static_cast<char>(tag));
    if (hasSubY) key.push_back(static_cast<char>(subY));
    return key;
}

bool ParseChunkKeyForDimension(
    std::string_view key,
    int targetDim,
    int& outCx,
    int& outCz,
    uint8_t& outTag,
    int8_t& outSubY,
    bool& outHasSubY
) noexcept {
    outHasSubY = false;
    outSubY = 0;
    if (targetDim == 0) {
        if (key.size() == 9) {
            outCx = ReadI32LEUnaligned(key.data());
            outCz = ReadI32LEUnaligned(key.data() + 4);
            outTag = static_cast<uint8_t>(key[8]);
            return true;
        }
        if (key.size() == 10 && static_cast<uint8_t>(key[8]) == kTagSubChunkPrefix) {
            outCx = ReadI32LEUnaligned(key.data());
            outCz = ReadI32LEUnaligned(key.data() + 4);
            outTag = kTagSubChunkPrefix;
            outSubY = static_cast<int8_t>(key[9]);
            outHasSubY = true;
            return true;
        }
        return false;
    } else {
        if (key.size() == 13) {
            int dim = ReadI32LEUnaligned(key.data() + 8);
            if (dim != targetDim) return false;
            outCx = ReadI32LEUnaligned(key.data());
            outCz = ReadI32LEUnaligned(key.data() + 4);
            outTag = static_cast<uint8_t>(key[12]);
            return true;
        }
        if (key.size() == 14 && static_cast<uint8_t>(key[12]) == kTagSubChunkPrefix) {
            int dim = ReadI32LEUnaligned(key.data() + 8);
            if (dim != targetDim) return false;
            outCx = ReadI32LEUnaligned(key.data());
            outCz = ReadI32LEUnaligned(key.data() + 4);
            outTag = kTagSubChunkPrefix;
            outSubY = static_cast<int8_t>(key[13]);
            outHasSubY = true;
            return true;
        }
        return false;
    }
}

// ==================== 轻量统计 ====================
struct ScanStats {
    int totalChunks = 0;
    int chunksAlreadyLocked = 0;
    int reRenderedEmptyLocked = 0;
    int chunksNoSubChunks = 0;
    int chunksAllAir = 0;
    int chunksRendered = 0;
    int subChunksDecodeFailed = 0;
    int subChunksRuntime = 0;
};

// ==================== SubChunk 与 Data3D 解码结构 ====================
struct DecodedSubChunk {
    bool valid = false;
    bool isSingleValue = false;
    uint16_t singleIndex = 0;
    std::vector<uint16_t> paletteIndices; // 4096 项, 顺序 (x<<8)|(z<<4)|y
    std::vector<std::string> paletteNames;
    std::vector<uint8_t> paletteHorizontalPillar; // 1 = 横置原木 (pillar_axis == x/z)

    std::string_view GetBlockName(int lx, int ly, int lz, bool* outHorizontal = nullptr) const noexcept {
        if (!valid || paletteNames.empty()) return {};
        uint16_t idx = isSingleValue
            ? singleIndex
            : paletteIndices[(static_cast<size_t>(lx) << 8) | (static_cast<size_t>(lz) << 4) | static_cast<size_t>(ly)];
        if (idx >= paletteNames.size()) return {};
        if (outHorizontal && idx < paletteHorizontalPillar.size()) {
            *outHorizontal = (paletteHorizontalPillar[idx] != 0);
        }
        return paletteNames[idx];
    }

    bool IsAllAir() const noexcept {
        if (!valid || paletteNames.empty()) return true;
        if (isSingleValue && singleIndex < paletteNames.size()) {
            const auto& n = paletteNames[singleIndex];
            return n.empty() || n == "minecraft:air" || n == "air" ||
                   n == "minecraft:cave_air" || n == "minecraft:void_air";
        }
        return false;
    }
};

bool DecodeSubChunk(
    const std::string& raw,
    DecodedSubChunk& out,
    ScanStats& stats
) {
    out = DecodedSubChunk{};
    if (raw.size() < 2) {
        ++stats.subChunksDecodeFailed;
        return false;
    }

    ByteReader r{reinterpret_cast<const uint8_t*>(raw.data()), raw.size(), 0};
    uint8_t version = 0;
    if (!r.ReadU8(version)) {
        ++stats.subChunksDecodeFailed;
        return false;
    }

    uint8_t storageCount = 1;
    if (version == 9) {
        if (!r.ReadU8(storageCount)) {
            ++stats.subChunksDecodeFailed;
            return false;
        }
        int8_t subIdx = 0;
        if (!r.ReadI8(subIdx)) {
            ++stats.subChunksDecodeFailed;
            return false;
        }
    } else if (version == 8) {
        if (!r.ReadU8(storageCount)) {
            ++stats.subChunksDecodeFailed;
            return false;
        }
    } else if (version == 1) {
        storageCount = 1;
    } else {
        ++stats.subChunksDecodeFailed;
        return false;
    }

    if (storageCount == 0) {
        // 空 SubChunk，等价全空气
        out.valid = true;
        out.isSingleValue = true;
        out.singleIndex = 0;
        out.paletteNames.push_back("minecraft:air");
        out.paletteHorizontalPillar.push_back(0);
        return true;
    }

    uint8_t header = 0;
    if (!r.ReadU8(header)) {
        ++stats.subChunksDecodeFailed;
        return false;
    }

    bool isRuntime = (header & 1) != 0;
    uint8_t bitsPerBlock = header >> 1;

    if (isRuntime) {
        ++stats.subChunksRuntime;
        ++stats.subChunksDecodeFailed;
        return false;
    }

    if (bitsPerBlock == 0) {
        out.isSingleValue = true;
        out.singleIndex = 0;
        std::string name;
        bool horiz = false;
        if (!ReadBlockCompoundInfo(r, name, horiz)) {
            ++stats.subChunksDecodeFailed;
            return false;
        }
        out.paletteNames.push_back(std::move(name));
        out.paletteHorizontalPillar.push_back(horiz ? 1 : 0);
        out.valid = true;
        return true;
    }

    if (bitsPerBlock > 16) {
        ++stats.subChunksDecodeFailed;
        return false;
    }
    int blocksPerWord = 32 / bitsPerBlock;
    if (blocksPerWord <= 0) {
        ++stats.subChunksDecodeFailed;
        return false;
    }
    int wordCount = (4096 + blocksPerWord - 1) / blocksPerWord;
    if (!r.CanRead(static_cast<size_t>(wordCount) * 4)) {
        ++stats.subChunksDecodeFailed;
        return false;
    }

    const uint32_t mask = (1u << bitsPerBlock) - 1u;
    out.paletteIndices.resize(4096);
    int blockIdx = 0;
    for (int w = 0; w < wordCount; ++w) {
        uint32_t word = 0;
        if (!r.ReadU32LE(word)) return false;
        for (int i = 0; i < blocksPerWord && blockIdx < 4096; ++i) {
            out.paletteIndices[blockIdx++] = static_cast<uint16_t>((word >> (i * bitsPerBlock)) & mask);
        }
    }

    int32_t paletteSize = 0;
    if (!r.ReadI32LE(paletteSize) || paletteSize <= 0 || paletteSize > 4096) {
        ++stats.subChunksDecodeFailed;
        return false;
    }

    out.paletteNames.reserve(static_cast<size_t>(paletteSize));
    out.paletteHorizontalPillar.reserve(static_cast<size_t>(paletteSize));
    for (int32_t i = 0; i < paletteSize; ++i) {
        std::string name;
        bool horiz = false;
        if (!ReadBlockCompoundInfo(r, name, horiz)) {
            ++stats.subChunksDecodeFailed;
            return false;
        }
        out.paletteNames.push_back(std::move(name));
        out.paletteHorizontalPillar.push_back(horiz ? 1 : 0);
    }

    out.valid = true;
    return true;
}

// ==================== Data3D 生物群系解码 ====================
struct DecodedChunkBiomes {
    std::string cellBiomeNames[4][4]; // [cz4][cx4]
    bool hasData = false;
};

void DecodeData3DBiomes(
    const std::string& raw,
    int dimId,
    const std::unordered_map<uint16_t, std::string>& biomeIdMap,
    DecodedChunkBiomes& out
) {
    out = DecodedChunkBiomes{};
    if (raw.size() <= 512) return;

    ByteReader r{reinterpret_cast<const uint8_t*>(raw.data()), raw.size(), 512};
    int maxSections = (dimId == 0) ? 24 : (dimId == 1 ? 8 : 16);

    auto lookupName = [&](int32_t biomeId) -> std::string {
        if (biomeId < 0 || biomeId > 65535) return {};
        auto it = biomeIdMap.find(static_cast<uint16_t>(biomeId));
        if (it != biomeIdMap.end()) return it->second;
        return {};
    };

    for (int sec = 0; sec < maxSections && r.CanRead(1); ++sec) {
        uint8_t header = 0;
        if (!r.ReadU8(header)) break;

        if ((header >> 1) == 0x7F) {
            continue;
        }

        uint8_t bits = header >> 1;
        if (bits == 0) {
            int32_t biomeId = 0;
            if (!r.ReadI32LE(biomeId)) break;
            std::string name = lookupName(biomeId);
            if (!name.empty() && MapCacheManager::IsValidBiomeForDimension(dimId, name)) {
                for (int cz4 = 0; cz4 < 4; ++cz4) {
                    for (int cx4 = 0; cx4 < 4; ++cx4) {
                        out.cellBiomeNames[cz4][cx4] = name;
                    }
                }
                out.hasData = true;
            }
            continue;
        }

        if (bits > 16) break;
        int entriesPerWord = 32 / bits;
        if (entriesPerWord <= 0) break;
        int wordCount = (4096 + entriesPerWord - 1) / entriesPerWord;
        if (!r.CanRead(static_cast<size_t>(wordCount) * 4)) break;

        const size_t wordsStart = r.pos;
        if (!r.Skip(static_cast<size_t>(wordCount) * 4)) break;

        int32_t paletteSize = 0;
        if (!r.ReadI32LE(paletteSize) || paletteSize <= 0 || paletteSize > 4096) break;
        if (!r.CanRead(static_cast<size_t>(paletteSize) * 4)) break;

        std::vector<int32_t> palette(static_cast<size_t>(paletteSize));
        for (int32_t i = 0; i < paletteSize; ++i) {
            if (!r.ReadI32LE(palette[static_cast<size_t>(i)])) break;
        }

        const uint32_t mask = (1u << bits) - 1u;
        for (int cz4 = 0; cz4 < 4; ++cz4) {
            for (int cx4 = 0; cx4 < 4; ++cx4) {
                int lx = cx4 * 4 + 2;
                int lz = cz4 * 4 + 2;
                int ly = 8;
                int entryIdx = (lx << 8) | (lz << 4) | ly;
                int wordIdx = entryIdx / entriesPerWord;
                int bitOffset = (entryIdx % entriesPerWord) * bits;
                if (wordIdx < wordCount) {
                    const uint8_t* wp = r.data + wordsStart + static_cast<size_t>(wordIdx) * 4;
                    uint32_t word = static_cast<uint32_t>(wp[0]) |
                                    (static_cast<uint32_t>(wp[1]) << 8) |
                                    (static_cast<uint32_t>(wp[2]) << 16) |
                                    (static_cast<uint32_t>(wp[3]) << 24);
                    uint32_t pIdx = (word >> bitOffset) & mask;
                    if (pIdx < palette.size()) {
                        std::string name = lookupName(palette[pIdx]);
                        if (!name.empty() && MapCacheManager::IsValidBiomeForDimension(dimId, name)) {
                            out.cellBiomeNames[cz4][cx4] = std::move(name);
                            out.hasData = true;
                        }
                    }
                }
            }
        }
    }
}

// ==================== 与手动跑图 (PlayerHook.h) 1:1 对齐的辅助函数 ====================
inline bool IsAirBlock(std::string_view name) noexcept {
    return name.empty() || name == "minecraft:air" || name == "air" ||
           name == "minecraft:cave_air" || name == "minecraft:void_air";
}

inline bool IsWaterBlock(std::string_view name) noexcept {
    return name == "minecraft:water" || name == "water" ||
           name == "minecraft:flowing_water" || name == "flowing_water";
}

inline bool IsAlwaysWaterloggedPlantName(std::string_view rawName) noexcept {
    if (rawName.empty()) return false;
    std::string lower;
    lower.reserve(rawName.size());
    for (char c : rawName) {
        lower.push_back((c >= 'A' && c <= 'Z') ? static_cast<char>(c + ('a' - 'A')) : c);
    }
    if (lower.find("dried_kelp") != std::string::npos) return false;
    return lower.find("kelp") != std::string::npos ||
           lower.find("seagrass") != std::string::npos ||
           lower.find("bubble_column") != std::string::npos;
}

inline bool IsWaterPassableName(std::string_view name) noexcept {
    if (IsAirBlock(name) || IsWaterBlock(name)) return true;
    return BlockColorMap::IsInvisibleOrTechnicalOverlay(name) ||
           BlockColorMap::IsFlowerBlock(name) ||
           name.find("coral") != std::string_view::npos ||
           name.find("sea_pickle") != std::string_view::npos ||
           name.find("lily_pad") != std::string_view::npos;
}

inline bool IsSwampDualToneBiome(std::string_view rawName) noexcept {
    if (rawName.empty()) return false;
    std::string lower;
    lower.reserve(rawName.size());
    for (char c : rawName) {
        lower.push_back((c >= 'A' && c <= 'Z') ? static_cast<char>(c + ('a' - 'A')) : c);
    }
    return lower.find("swamp") != std::string::npos && lower.find("mangrove") == std::string::npos;
}

inline float HashGrid2D(int gx, int gz, uint32_t seed) noexcept {
    uint32_t h = static_cast<uint32_t>(gx) * 374761393u + static_cast<uint32_t>(gz) * 668265263u + seed;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= (h >> 16);
    return static_cast<float>(h & 0xFFFFu) / 65535.0f;
}

inline float SmoothValueNoise2D(float fx, float fz, uint32_t seed) noexcept {
    int x0 = static_cast<int>(std::floor(fx));
    int z0 = static_cast<int>(std::floor(fz));
    float tx = fx - static_cast<float>(x0);
    float tz = fz - static_cast<float>(z0);
    float ux = tx * tx * (3.0f - 2.0f * tx);
    float uz = tz * tz * (3.0f - 2.0f * tz);

    float v00 = HashGrid2D(x0, z0, seed);
    float v10 = HashGrid2D(x0 + 1, z0, seed);
    float v01 = HashGrid2D(x0, z0 + 1, seed);
    float v11 = HashGrid2D(x0 + 1, z0 + 1, seed);

    float vx0 = v00 + (v10 - v00) * ux;
    float vx1 = v01 + (v11 - v01) * ux;
    return vx0 + (vx1 - vx0) * uz;
}

inline mce::Color ComputeSwampGrassColor(int worldX, int worldZ, bool smoothEdge = true) noexcept {
    static const PerlinSimplexNoise s_swampGrassNoise(2345u, 1);
    float noiseVal = s_swampGrassNoise.getValue(static_cast<float>(worldX) * 0.0225f, static_cast<float>(worldZ) * 0.0225f);

    float t = 0.0f;
    if (smoothEdge) {
        t = std::clamp((noiseVal - (-0.126f)) / 0.060f, 0.0f, 1.0f);
        t = t * t * (3.0f - 2.0f * t);
    } else {
        t = (noiseVal < -0.096f) ? 0.0f : 1.0f;
    }

    constexpr float kDeepGreenR = 0.205f, kDeepGreenG = 0.365f, kDeepGreenB = 0.172f;
    constexpr float kWitheredR  = 0.285f, kWitheredG  = 0.300f, kWitheredB  = 0.130f;
    return mce::Color(
        kDeepGreenR + (kWitheredR - kDeepGreenR) * t,
        kDeepGreenG + (kWitheredG - kDeepGreenG) * t,
        kDeepGreenB + (kWitheredB - kDeepGreenB) * t,
        1.0f
    );
}

inline mce::Color ApplyLavaPatternTint(int worldX, int worldZ) noexcept {
    float n1 = SmoothValueNoise2D(static_cast<float>(worldX) * 0.32f, static_cast<float>(worldZ) * 0.32f, 0x4C415641u);
    float n2 = HashGrid2D(worldX, worldZ, 0x9E3779B9u);
    float t  = std::clamp(n1 * 0.65f + n2 * 0.35f, 0.0f, 1.0f);
    return mce::Color(
        0.808f + 0.102f * t,
        0.349f + 0.137f * t,
        0.059f + 0.082f * t,
        1.0f
    );
}

inline bool IsGroundFoliageToSkip(std::string_view rawName) noexcept {
    if (rawName.empty()) return false;
    // 跳过地面矮草、高草、蕨、双层草、枯萎灌木等非实心小草本，避免被当作 +1 高度方块造成麻子点阴影
    if (rawName == "minecraft:short_grass" || rawName == "short_grass" ||
        rawName == "minecraft:tall_grass" || rawName == "tall_grass" ||
        rawName == "minecraft:tallgrass" || rawName == "tallgrass" ||
        rawName == "minecraft:fern" || rawName == "fern" ||
        rawName == "minecraft:large_fern" || rawName == "large_fern" ||
        rawName == "minecraft:double_plant" || rawName == "double_plant" ||
        rawName == "minecraft:deadbush" || rawName == "deadbush" ||
        rawName == "minecraft:dead_bush" || rawName == "dead_bush" ||
        rawName == "minecraft:short_dry_grass" || rawName == "short_dry_grass" ||
        rawName == "minecraft:tall_dry_grass" || rawName == "tall_dry_grass" ||
        rawName == "minecraft:firefly_bush" || rawName == "firefly_bush" ||
        rawName == "minecraft:bush" || rawName == "bush" ||
        rawName == "minecraft:leaf_litter" || rawName == "leaf_litter" ||
        rawName == "minecraft:vine" || rawName == "vine" ||
        rawName == "minecraft:glow_lichen" || rawName == "glow_lichen") {
        return true;
    }
    return false;
}

inline bool ShouldSkipTopBlock(std::string_view name) noexcept {
    if (IsAirBlock(name)) return true;
    if (IsGroundFoliageToSkip(name)) return true;
    if (BlockColorMap::IsInvisibleOrTechnicalOverlay(name)) return true;
    if (!MapRenderState::loadFlowers && BlockColorMap::IsFlowerBlock(name)) return true;
    if (!MapRenderState::displayRedstone && BlockColorMap::IsRedstoneBlock(name)) return true;
    if (!MapRenderState::displayStainedGlass && BlockColorMap::IsGlassOrStainedGlassBlock(name)) return true;
    return false;
}

uint8_t FindOrAddBiomeIndex(MapCacheManager::RegionData& reg, const std::string& biomeName) {
    if (biomeName.empty()) return MapCacheManager::BIOME_INDEX_UNKNOWN;
    for (size_t i = 0; i < reg.biomeTable.size(); ++i) {
        if (reg.biomeTable[i] == biomeName) return static_cast<uint8_t>(i);
    }
    if (reg.biomeTable.size() >= 254) return MapCacheManager::BIOME_INDEX_UNKNOWN;
    reg.biomeTable.push_back(biomeName);
    return static_cast<uint8_t>(reg.biomeTable.size() - 1);
}

mce::Color ComputeBlockPixelColor(
    std::string_view blockName,
    const mce::Color& grassCol,
    const mce::Color& foliageCol,
    const mce::Color& waterCol
) {
    if (MapRenderState::blockColorMode == 1) {
        return BlockColorMap::GetVanillaBlockColor(
            blockName, grassCol, foliageCol, waterCol, MapRenderState::biomeColorsInVanilla
        );
    }
    return BlockColorMap::GetBlockColor(blockName, grassCol, foliageCol, waterCol);
}

// 从 Level 的 BiomeRegistry 构建数值 ID -> 生物群系名映射表
std::unordered_map<uint16_t, std::string> BuildBiomeIdMap() {
    std::unordered_map<uint16_t, std::string> map;
    auto levelOpt = ll::service::getLevel();
    if (!levelOpt.has_value()) return map;

    auto& registry = levelOpt->getBiomeRegistry();
    for (auto const& [hashKey, biomePtr] : registry.mBiomesByName.get()) {
        (void)hashKey;
        Biome* biome = biomePtr.get();
        if (!biome) continue;
        uint16_t id = static_cast<uint16_t>(biome->mId.get().mValue);
        std::string name = biome->mHash->getString();
        if (!name.empty()) {
            map.emplace(id, std::move(name));
        }
    }
    return map;
}

// ==================== 后台扫描主流程 ====================
void RunScanWorker() {
    const auto startTime = std::chrono::steady_clock::now();
    {
        std::lock_guard<std::mutex> lock(s_stateMutex);
        s_startTime = startTime;
        s_lastElapsedSeconds = 0.0f;
    }

    auto finishWithStatus = [&](bool completed, std::string msg) {
        {
            std::lock_guard<std::mutex> lock(s_stateMutex);
            s_lastElapsedSeconds = std::chrono::duration<float>(std::chrono::steady_clock::now() - s_startTime).count();
            s_statusMessage = std::move(msg);
        }
        s_isCompleted.store(completed, std::memory_order_release);
        s_isScanning.store(false, std::memory_order_release);
    };

    try {
        // 1. 获取本地存档 DBStorage (仅单人本地存档可用)
        LevelStorage* storage = nullptr;
        if (auto dbOpt = ll::service::getDBStorage(); dbOpt.has_value()) {
            storage = &dbOpt.value();
        } else if (auto levelOpt = ll::service::getLevel(); levelOpt.has_value()) {
            storage = &levelOpt->getLevelStorage();
        }

        if (!storage) {
            finishWithStatus(false, LanguageManager::GetText("SYNC_WORLD_SAVE_NOT_FOUND"));
            return;
        }

        // 2. 获取目标维度与缓存目录
        int targetDim = MapRenderState::GetEffectiveViewDimensionId();
        if (targetDim < 0 || targetDim > 2) targetDim = 0;
        const bool isCave = (targetDim == 1) ? true : (targetDim == 0 && MapRenderState::bigMapOverworldCave);

        std::string cacheDir;
        {
            std::lock_guard<std::mutex> lock(MapCacheManager::g_cacheMutex);
            cacheDir = MapCacheManager::g_cacheDir;
        }
        if (cacheDir.empty()) {
            finishWithStatus(false, "地图缓存目录未就绪，请先进入世界");
            return;
        }

        std::string regionDir = cacheDir + MapCacheManager::GetRegionSubdir(isCave);
        std::error_code ec;
        std::filesystem::create_directories(regionDir, ec);

        // 3. 构建生物群系 ID 映射表
        SetStatus("正在索引存档区块...");
        auto biomeIdMap = BuildBiomeIdMap();

        // 4. 枚举目标维度所有已保存区块及其真实存在的 SubChunk Y 列表
        struct ChunkEntry {
            uint32_t subMask = 0; // bit (sy - minSubY)
            bool hasData3D = false;
        };
        const int minSubY = (targetDim == 0) ? -4 : 0;
        const int maxSubY = (targetDim == 0) ? 19 : ((targetDim == 1) ? 7 : 15);

        std::unordered_map<uint64_t, ChunkEntry> chunkEntries;
        chunkEntries.reserve(4096);

        storage->forEachKeyWithPrefix(
            "",
            DBHelpers::Category::Chunk,
            [&](std::string_view key, std::string_view /*val*/) {
                if (s_cancelRequested.load(std::memory_order_relaxed) ||
                    MapRenderState::g_isShuttingDown.load(std::memory_order_relaxed)) {
                    return;
                }
                int cx = 0, cz = 0;
                uint8_t tag = 0;
                int8_t subY = 0;
                bool hasSubY = false;
                if (!ParseChunkKeyForDimension(key, targetDim, cx, cz, tag, subY, hasSubY)) return;
                if (tag == kTagSubChunkPrefix && hasSubY) {
                    int sy = static_cast<int>(subY);
                    if (sy >= minSubY && sy <= maxSubY) {
                        chunkEntries[PackChunkCoord(cx, cz)].subMask |= (1u << (sy - minSubY));
                    }
                } else if (tag == kTagData3D) {
                    chunkEntries[PackChunkCoord(cx, cz)].hasData3D = true;
                } else if (tag == kTagVersion || tag == kTagLegacyVersion) {
                    chunkEntries.try_emplace(PackChunkCoord(cx, cz));
                }
            }
        );

        if (s_cancelRequested.load(std::memory_order_relaxed) ||
            MapRenderState::g_isShuttingDown.load(std::memory_order_relaxed)) {
            finishWithStatus(false, "已取消同步");
            return;
        }

        if (chunkEntries.empty()) {
            finishWithStatus(true, "未在当前维度存档中找到已保存的区块");
            return;
        }

        // 5. 按 Region (16x16 区块) 分组
        std::map<uint64_t, std::vector<uint64_t>> regionChunks;
        for (const auto& [ck, entry] : chunkEntries) {
            (void)entry;
            int cx = 0, cz = 0;
            UnpackChunkCoord(ck, cx, cz);
            int rx = FloorDiv(cx, 16);
            int rz = FloorDiv(cz, 16);
            regionChunks[PackRegionCoord(rx, rz)].push_back(ck);
        }

        const int totalChunks = static_cast<int>(chunkEntries.size());
        s_totalChunks.store(totalChunks, std::memory_order_release);
        s_processedChunks.store(0, std::memory_order_release);

        ScanStats stats;
        stats.totalChunks = totalChunks;

        int processed = 0;
        int savedRegions = 0;
        const std::string defaultBiome =
            (targetDim == 1) ? "minecraft:nether_wastes" : ((targetDim == 2) ? "minecraft:the_end" : "minecraft:plains");

        std::string readBuf;
        readBuf.reserve(32768);

        // 6. 逐 Region 读取、渲染、合并与落盘
        for (const auto& [regKey, chunks] : regionChunks) {
            if (s_cancelRequested.load(std::memory_order_relaxed) ||
                MapRenderState::g_isShuttingDown.load(std::memory_order_relaxed)) {
                finishWithStatus(false, "已取消同步");
                return;
            }

            int rx = 0, rz = 0;
            UnpackRegionCoord(regKey, rx, rz);
            std::string filePath = regionDir + "region_" + std::to_string(rx) + "_" + std::to_string(rz) + ".bin";

            auto reg = std::make_unique<MapCacheManager::RegionData>();
            reg->dimId = targetDim;
            reg->saveDir = regionDir;
            MapCacheManager::LoadRegionFromFile(filePath, *reg, isCave);

            bool regionModified = false;

            char msgBuf[128];
            snprintf(msgBuf, sizeof(msgBuf), "正在渲染区域 (%d, %d)...", rx, rz);
            SetStatus(msgBuf);

            for (uint64_t ck : chunks) {
                if (s_cancelRequested.load(std::memory_order_relaxed) ||
                    MapRenderState::g_isShuttingDown.load(std::memory_order_relaxed)) {
                    finishWithStatus(false, "已取消同步");
                    return;
                }

                int cx = 0, cz = 0;
                UnpackChunkCoord(ck, cx, cz);
                int localCx = cx - rx * 16;
                int localCz = cz - rz * 16;

                // 保留玩家跑图已精确渲染并锁定的区块；若锁定区块实际为空/残缺(<128像素)，则解除锁定重扫
                if (reg->IsChunkRendered(localCx, localCz)) {
                    int validPixels = 0;
                    for (int lz = 0; lz < 16; ++lz) {
                        int pz = localCz * 16 + lz;
                        for (int lx = 0; lx < 16; ++lx) {
                            int px = localCx * 16 + lx;
                            if (reg->colors[(pz * MapCacheManager::REGION_SIZE + px) * 4 + 3] > 10) {
                                ++validPixels;
                            }
                        }
                    }
                    if (validPixels >= 128) {
                        ++stats.chunksAlreadyLocked;
                        ++processed;
                        s_processedChunks.store(processed, std::memory_order_relaxed);
                        continue;
                    }
                    reg->SetChunkRendered(localCx, localCz, false);
                    ++stats.reRenderedEmptyLocked;
                }

                const ChunkEntry& entry = chunkEntries[ck];

                // 仅读取真实存在的 SubChunks (按从高到低排序)
                std::vector<std::pair<int, DecodedSubChunk>> subChunks;
                subChunks.reserve(static_cast<size_t>(maxSubY - minSubY + 1));

                bool hasAnyLoadedSubChunk = false;
                for (int sy = maxSubY; sy >= minSubY; --sy) {
                    uint32_t bit = 1u << (sy - minSubY);
                    // 如果索引时发现了具体 subMask，就严格只读存在的层；否则回退扫描全部层
                    if (entry.subMask != 0 && (entry.subMask & bit) == 0) continue;

                    std::string sKey = MakeChunkKey(cx, cz, targetDim, kTagSubChunkPrefix, static_cast<int8_t>(sy), true);
                    readBuf.clear();
                    if (!storage->loadData(sKey, readBuf, DBHelpers::Category::Chunk) || readBuf.empty()) {
                        continue;
                    }
                    hasAnyLoadedSubChunk = true;

                    DecodedSubChunk decoded;
                    if (DecodeSubChunk(readBuf, decoded, stats) && !decoded.IsAllAir()) {
                        subChunks.emplace_back(sy, std::move(decoded));
                    }
                }

                if (!hasAnyLoadedSubChunk) {
                    ++stats.chunksNoSubChunks;
                    ++processed;
                    s_processedChunks.store(processed, std::memory_order_relaxed);
                    continue;
                }
                if (subChunks.empty()) {
                    ++stats.chunksAllAir;
                    ++processed;
                    s_processedChunks.store(processed, std::memory_order_relaxed);
                    continue;
                }

                // 读取 Data3D 生物群系
                DecodedChunkBiomes chunkBiomes;
                if (entry.hasData3D) {
                    std::string bKey = MakeChunkKey(cx, cz, targetDim, kTagData3D);
                    readBuf.clear();
                    if (storage->loadData(bKey, readBuf, DBHelpers::Category::Chunk) && !readBuf.empty()) {
                        DecodeData3DBiomes(readBuf, targetDim, biomeIdMap, chunkBiomes);
                    }
                }

                // 构建 SubChunk 快速索引表 (sy -> const DecodedSubChunk*)
                const int numSubLevels = maxSubY - minSubY + 1;
                std::vector<const DecodedSubChunk*> subLookup(static_cast<size_t>(numSubLevels), nullptr);
                int highestNonAirSy = minSubY - 1;
                for (const auto& [sy, sc] : subChunks) {
                    subLookup[static_cast<size_t>(sy - minSubY)] = &sc;
                    if (sy > highestNonAirSy) highestNonAirSy = sy;
                }

                auto getBlockAt = [&](int lx, int wy, int lz, bool* outHoriz = nullptr) -> std::string_view {
                    if (outHoriz) *outHoriz = false;
                    int sy = FloorDiv(wy, 16);
                    if (sy < minSubY || sy > maxSubY) return "minecraft:air";
                    const DecodedSubChunk* sc = subLookup[static_cast<size_t>(sy - minSubY)];
                    if (!sc) return "minecraft:air";
                    int ly = wy - sy * 16;
                    return sc->GetBlockName(lx, ly, lz, outHoriz);
                };

                // 预先计算 4x4 单元格生物群系索引与 tint
                uint8_t cellBiomeIndices[4][4];
                mce::Color cellGrass[4][4];
                mce::Color cellFoliage[4][4];
                mce::Color cellWater[4][4];
                bool cellIsSwamp[4][4];
                for (int cz4 = 0; cz4 < 4; ++cz4) {
                    for (int cx4 = 0; cx4 < 4; ++cx4) {
                        const std::string& bName =
                            (!chunkBiomes.cellBiomeNames[cz4][cx4].empty())
                                ? chunkBiomes.cellBiomeNames[cz4][cx4]
                                : defaultBiome;
                        cellBiomeIndices[cz4][cx4] = FindOrAddBiomeIndex(*reg, bName);
                        BlockColorMap::GetBiomeTints(bName, cellGrass[cz4][cx4], cellFoliage[cz4][cx4], cellWater[cz4][cx4]);
                        cellIsSwamp[cz4][cx4] = IsSwampDualToneBiome(bName);
                    }
                }

                const int minWorldY = minSubY * 16;
                const int maxScanStartY = (targetDim == 1) ? 125 : (highestNonAirSy * 16 + 15);

                // 逐列 (16x16) 扫描，严格对齐 PlayerHook.h 地表扫描管线
                bool chunkHasAnyPixel = false;
                for (int lz = 0; lz < 16; ++lz) {
                    int pz = localCz * 16 + lz;
                    int cz4 = lz >> 2;
                    for (int lx = 0; lx < 16; ++lx) {
                        int px = localCx * 16 + lx;
                        int cx4 = lx >> 2;
                        int pixelIdx = pz * MapCacheManager::REGION_SIZE + px;
                        int worldX = cx * 16 + lx;
                        int worldZ = cz * 16 + lz;

                        if (reg->colors[pixelIdx * 4 + 3] > 10) {
                            chunkHasAnyPixel = true;
                            continue;
                        }

                        // 1. 寻找首个可见顶面方块 (topY - 1)
                        int topY = minWorldY;
                        bool foundTop = false;
                        bool passedNetherRoof = (targetDim != 1);
                        bool curHoriz = false;
                        std::string_view blockName;

                        for (int wy = maxScanStartY; wy >= minWorldY; --wy) {
                            bool hAxis = false;
                            std::string_view bn = getBlockAt(lx, wy, lz, &hAxis);
                            if (targetDim == 1 && !passedNetherRoof) {
                                if (IsAirBlock(bn)) passedNetherRoof = true;
                                continue;
                            }
                            if (ShouldSkipTopBlock(bn)) continue;
                            topY = wy + 1;
                            blockName = bn;
                            curHoriz = hAxis;
                            foundTop = true;
                            break;
                        }

                        if (!foundTop) continue;

                        struct OverlayLayer { mce::Color color; };
                        OverlayLayer overlays[8];
                        int overlayCount = 0;
                        int waterDepth = 0;
                        int maxIntrinsicLight = 0;
                        bool addedUnderwaterPlantOverlay = false;
                        std::string_view lastOverlayName;

                        // 2. 多层半透明 Overlay 与水层深度穿透 (完全对齐 PlayerHook.h)
                        int floorY = topY - 1;
                        while (floorY > minWorldY) {
                            int curIntrinsic = BlockColorMap::GetIntrinsicBlockLight(blockName);
                            if (curIntrinsic > maxIntrinsicLight) maxIntrinsicLight = curIntrinsic;

                            mce::Color ovCol;
                            float ovAlpha = 0.0f;

                            if (ShouldSkipTopBlock(blockName)) {
                                --floorY;
                            } else if (IsAlwaysWaterloggedPlantName(blockName)) {
                                if (MapRenderState::showKelpOnMap && MapRenderState::blockColorMode == 0 &&
                                    !addedUnderwaterPlantOverlay && overlayCount < 8) {
                                    std::string lowerPlant;
                                    lowerPlant.reserve(blockName.size());
                                    for (char c : blockName) {
                                        lowerPlant.push_back((c >= 'A' && c <= 'Z') ? static_cast<char>(c + ('a' - 'A')) : c);
                                    }
                                    if (lowerPlant.find("kelp") != std::string::npos) {
                                        float kAlpha = std::clamp(0.45f - static_cast<float>(waterDepth) * 0.004f, 0.34f, 0.45f);
                                        overlays[overlayCount++] = { mce::Color(0.24f, 0.62f, 0.24f, kAlpha) };
                                        addedUnderwaterPlantOverlay = true;
                                    } else if (lowerPlant.find("seagrass") != std::string::npos) {
                                        float sAlpha = std::clamp(0.36f - static_cast<float>(waterDepth) * 0.004f, 0.24f, 0.36f);
                                        overlays[overlayCount++] = { mce::Color(0.20f, 0.56f, 0.20f, sAlpha) };
                                        addedUnderwaterPlantOverlay = true;
                                    }
                                }
                                ++waterDepth;
                                --floorY;
                            } else if (IsWaterBlock(blockName)) {
                                ++waterDepth;
                                --floorY;
                            } else if (MapRenderState::blockTransparency && BlockColorMap::GetTranslucentOverlayColor(blockName, ovCol, ovAlpha)) {
                                ovCol.a = ovAlpha;
                                if (blockName != lastOverlayName && overlayCount < 8) {
                                    overlays[overlayCount++] = { ovCol };
                                    lastOverlayName = blockName;
                                }
                                --floorY;
                            } else if (waterDepth > 0 && IsWaterPassableName(blockName)) {
                                --floorY;
                            } else {
                                break;
                            }

                            blockName = getBlockAt(lx, floorY, lz, &curHoriz);
                        }

                        // 3. 严格对齐 PlayerHook.h 高度记录规则 (交由 MapCacheManager 统一计算地形阴影!)
                        int16_t sampleHeight = static_cast<int16_t>(floorY + 1);
                        if (waterDepth > 0) {
                            sampleHeight = static_cast<int16_t>(floorY);
                        } else if (MapRenderState::adjustHeightForShortBlocks &&
                                   MapRenderState::IsShortBlock(std::string(blockName))) {
                            sampleHeight = static_cast<int16_t>(floorY);
                        }

                        // 4. 生物群系 tint（含沼泽双色草地与邻域平滑混合）
                        mce::Color bGrass = cellGrass[cz4][cx4];
                        mce::Color bFoliage = cellFoliage[cz4][cx4];
                        mce::Color bWater = cellWater[cz4][cx4];
                        if (cellIsSwamp[cz4][cx4]) {
                            bGrass = ComputeSwampGrassColor(worldX, worldZ, MapRenderState::biomeBlending);
                        }

                        // 5. 计算底层实心方块基础颜色
                        mce::Color finalColor(0.0f, 0.0f, 0.0f, 0.0f);
                        if (blockName.find("snow") != std::string_view::npos && MapRenderState::blockColorMode == 0) {
                            finalColor = mce::Color(0.95f, 0.98f, 1.0f, 1.0f);
                        } else if (blockName.find("lava") != std::string_view::npos &&
                                   blockName.find("cauldron") == std::string_view::npos &&
                                   MapRenderState::blockColorMode == 0) {
                            finalColor = ApplyLavaPatternTint(worldX, worldZ);
                        } else if (!blockName.empty() && !IsAirBlock(blockName)) {
                            std::string effectiveName;
                            std::string_view colorName = blockName;
                            if (curHoriz && BlockColorMap::IsPillarLogOrStem(blockName)) {
                                effectiveName = BlockColorMap::GetHorizontalWoodName(blockName);
                                colorName = effectiveName;
                            }
                            finalColor = ComputeBlockPixelColor(colorName, bGrass, bFoliage, bWater);
                            if (!(finalColor.a <= 0.01f && finalColor.r <= 0.001f && finalColor.g <= 0.001f && finalColor.b <= 0.001f)) {
                                finalColor.a = 1.0f;
                            }
                        }

                        // 6. 水体叠加 (严格对齐 PlayerHook.h 水深透明度公式)
                        if (waterDepth > 0) {
                            mce::Color waterCol = bWater;
                            if (MapRenderState::blockColorMode == 1 && !MapRenderState::biomeColorsInVanilla) {
                                waterCol = mce::Color(64.0f / 255.0f, 64.0f / 255.0f, 1.0f, 1.0f);
                            }
                            if (finalColor.a <= 0.01f) {
                                finalColor = waterCol;
                                finalColor.a = 1.0f;
                            } else {
                                float waterAlpha = std::clamp(0.48f + static_cast<float>(waterDepth) * 0.022f, 0.50f, 0.86f);
                                finalColor = mce::Color(
                                    finalColor.r * (1.0f - waterAlpha) + waterCol.r * waterAlpha,
                                    finalColor.g * (1.0f - waterAlpha) + waterCol.g * waterAlpha,
                                    finalColor.b * (1.0f - waterAlpha) + waterCol.b * waterAlpha,
                                    1.0f
                                );
                            }
                        }

                        // 7. 多层半透明方块由下至上 Alpha 混合 (严格对齐 PlayerHook.h)
                        if (overlayCount > 0 && finalColor.a <= 0.01f) {
                            finalColor = mce::Color(0.22f, 0.25f, 0.22f, 1.0f);
                        }
                        float remainingBgWeight = 1.0f;
                        for (int ovIdx = overlayCount - 1; ovIdx >= 0; --ovIdx) {
                            const mce::Color& ov = overlays[ovIdx].color;
                            float a = std::clamp(ov.a, 0.0f, 0.45f);
                            if (remainingBgWeight * (1.0f - a) < 0.48f) {
                                a = std::max(0.0f, 1.0f - (0.48f / std::max(remainingBgWeight, 0.01f)));
                            }
                            remainingBgWeight *= (1.0f - a);
                            finalColor.r = finalColor.r * (1.0f - a) + ov.r * a;
                            finalColor.g = finalColor.g * (1.0f - a) + ov.g * a;
                            finalColor.b = finalColor.b * (1.0f - a) + ov.b * a;
                            finalColor.a = 1.0f;
                        }

                        if (finalColor.a > 0.01f) {
                            int floorIntrinsic = BlockColorMap::GetIntrinsicBlockLight(blockName);
                            if (floorIntrinsic > maxIntrinsicLight) maxIntrinsicLight = floorIntrinsic;

                            // 写入无阴影原始方块底色 + 精确高度；坡度阴影与昼夜光照统一由 MapCacheManager 烘焙
                            uint8_t cr = static_cast<uint8_t>(std::clamp(static_cast<int>(finalColor.r * 255.0f + 0.5f), 0, 255));
                            uint8_t cg = static_cast<uint8_t>(std::clamp(static_cast<int>(finalColor.g * 255.0f + 0.5f), 0, 255));
                            uint8_t cb = static_cast<uint8_t>(std::clamp(static_cast<int>(finalColor.b * 255.0f + 0.5f), 0, 255));
                            reg->colors[pixelIdx * 4 + 0] = cr;
                            reg->colors[pixelIdx * 4 + 1] = cg;
                            reg->colors[pixelIdx * 4 + 2] = cb;
                            reg->colors[pixelIdx * 4 + 3] = 255;
                            reg->heights[pixelIdx] = sampleHeight;
                            uint8_t skyLight = (targetDim == 1) ? 0 : 15;
                            reg->lightLevels[pixelIdx] = static_cast<uint8_t>((skyLight << 4) | (maxIntrinsicLight & 0x0F));
                            chunkHasAnyPixel = true;
                            regionModified = true;
                        }
                    }
                }

                // 写入生物群系单元格
                if (chunkHasAnyPixel) {
                    for (int cz4 = 0; cz4 < 4; ++cz4) {
                        int bCellZ = localCz * 4 + cz4;
                        for (int cx4 = 0; cx4 < 4; ++cx4) {
                            int bCellX = localCx * 4 + cx4;
                            int bIdx = bCellZ * MapCacheManager::BIOME_CELLS_PER_REGION + bCellX;
                            if (cellBiomeIndices[cz4][cx4] != MapCacheManager::BIOME_INDEX_UNKNOWN) {
                                reg->biomeCells[bIdx] = cellBiomeIndices[cz4][cx4];
                            }
                        }
                    }
                    reg->SetChunkRendered(localCx, localCz, true);
                    ++stats.chunksRendered;
                }

                ++processed;
                s_processedChunks.store(processed, std::memory_order_relaxed);
            }

            if (regionModified) {
                if (MapCacheManager::SaveRegionToFile(filePath, *reg)) {
                    uint64_t hash = MapCacheManager::GetRegionHash(rx, rz, isCave);
                    MapCacheManager::RegisterExternalSavedRegion(hash, rx, rz, isCave, reg.get());
                    ++savedRegions;
                }
            }
        }

        char doneBuf[220];
        snprintf(doneBuf, sizeof(doneBuf),
                 "同步完成：共 %d 区块，新增 %d，已锁定 %d，解码失败 %d，无子区块 %d",
                 totalChunks, stats.chunksRendered, stats.chunksAlreadyLocked,
                 stats.subChunksDecodeFailed, stats.chunksNoSubChunks);
        finishWithStatus(true, doneBuf);
    } catch (...) {
        finishWithStatus(false, "同步过程中发生异常，已安全中止");
    }
}

} // namespace

Progress GetProgress() {
    Progress p;
    p.isScanning = s_isScanning.load(std::memory_order_acquire);
    p.isCompleted = s_isCompleted.load(std::memory_order_acquire);
    p.processedChunks = s_processedChunks.load(std::memory_order_relaxed);
    p.totalChunks = s_totalChunks.load(std::memory_order_relaxed);
    if (p.totalChunks > 0) {
        p.progressFraction = std::clamp(static_cast<float>(p.processedChunks) / static_cast<float>(p.totalChunks), 0.0f, 1.0f);
    }
    {
        std::lock_guard<std::mutex> lock(s_stateMutex);
        UpdateElapsedLocked();
        p.elapsedSeconds = s_lastElapsedSeconds;
        p.statusMessage = s_statusMessage;
    }
    return p;
}

bool HasLocalSave() {
    return ll::service::getDBStorage().has_value() || ll::service::getLevel().has_value();
}

void StartScan() {
    std::lock_guard<std::mutex> tLock(s_threadMutex);
    if (s_isScanning.load(std::memory_order_acquire)) {
        return;
    }
    if (s_workerThread.joinable()) {
        s_workerThread.join();
    }

    s_cancelRequested.store(false, std::memory_order_release);
    s_isCompleted.store(false, std::memory_order_release);
    s_processedChunks.store(0, std::memory_order_release);
    s_totalChunks.store(0, std::memory_order_release);
    s_isScanning.store(true, std::memory_order_release);
    {
        std::lock_guard<std::mutex> lock(s_stateMutex);
        s_startTime = std::chrono::steady_clock::now();
        s_lastElapsedSeconds = 0.0f;
        s_statusMessage = "正在初始化存档同步...";
    }

    s_workerThread = std::thread(RunScanWorker);
}

void CancelScan() {
    s_cancelRequested.store(true, std::memory_order_release);
}

void Shutdown() {
    s_cancelRequested.store(true, std::memory_order_release);
    std::lock_guard<std::mutex> tLock(s_threadMutex);
    if (s_workerThread.joinable()) {
        s_workerThread.join();
    }
    s_isScanning.store(false, std::memory_order_release);
}

} // namespace WorldSaveScanner
