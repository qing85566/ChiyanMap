#include "state/MapCacheManager.h"
#include "state/WaypointManager.h"
#include "state/MultiworldManager.h"
#include "mod/ChiyanMap.h"
#include "worldgen/BedrockBiomeValidator.h"
#include <fstream>
#include <filesystem>
#include <cstring>
#include <thread>
#include <chrono>
#include <ctime>
#include <iomanip>
#include <sstream>
#include <cmath>
#include <Windows.h>
#include <wincodec.h>
#include <shellapi.h>
#include <unordered_set>
#include <mc/world/level/levelgen/synth/PerlinSimplexNoise.h>

namespace MapCacheManager {
    std::unordered_map<uint64_t, RegionData*> g_loadedRegions;
    std::vector<uint64_t> g_loadQueue;
    std::mutex g_cacheMutex;
    std::atomic<bool> g_running{false};
    std::atomic<uint64_t> g_accessTickCounter{1};
    // 协程退出同步信号：IOWorkerThread 结束时 release（保留兼容，退出同步已改用 join）
    std::binary_semaphore g_ioDone{0};

    // [退出崩溃修复] 后台线程句柄：绝不 detach，退出时统一 join。
    // 线程入口与窗口/渲染回调都位于本 DLL，detach 后无法保证 DLL 卸载前线程已结束。
    std::thread* g_ioThread = nullptr;
    static std::thread* s_exportThread = nullptr;
    static std::mutex s_exportThreadMutex;
    static std::atomic<bool> s_exportAbort{false};
    
    // 初始化为空，等待进入世界时分配
    std::string g_cacheDir = "";
    static int s_currentLoadedDimId = -999;
    static std::string s_currentLoadedMapId = "default";

    // 磁盘上已存在的所有区域文件哈希集合，受 g_cacheMutex 保护
    static std::unordered_set<uint64_t> s_existingRegionFiles;
    // 待更新至 GPU 显存的脏区域哈希集合，受 g_cacheMutex 保护
    static std::unordered_set<uint64_t> s_dirtyTextureHashes;

    // 脏状态表，受 g_cacheMutex 保护
    static std::unordered_map<uint64_t, bool> s_branchDirtyMap;
    static std::atomic<uint32_t> s_branchDirtyVersion{1};

    // 跨进程文件锁保护：.cache.lock 独占写句柄与冲突状态
    static HANDLE s_cacheLockHandle = INVALID_HANDLE_VALUE;
    static std::atomic<bool> s_cacheLockedByAnotherProcess{false};

    static void ReleaseCacheLock() {
        if (s_cacheLockHandle != INVALID_HANDLE_VALUE) {
            CloseHandle(s_cacheLockHandle);
            s_cacheLockHandle = INVALID_HANDLE_VALUE;
        }
        s_cacheLockedByAnotherProcess.store(false);
    }

    static void AcquireCacheLock(const std::filesystem::path& dimCacheDir) {
        ReleaseCacheLock();
        try {
            std::filesystem::path lockDir = dimCacheDir.has_parent_path() ? dimCacheDir.parent_path() : dimCacheDir;
            std::error_code ec;
            std::filesystem::create_directories(lockDir, ec);
            std::filesystem::path lockPath = lockDir / ".cache.lock";
            // 允许其他进程只读共享 (FILE_SHARE_READ)，独占写锁并在进程退出/崩溃时由内核自动清理 (FILE_FLAG_DELETE_ON_CLOSE)
            HANDLE h = CreateFileW(
                lockPath.wstring().c_str(),
                GENERIC_READ | GENERIC_WRITE,
                FILE_SHARE_READ,
                NULL,
                OPEN_ALWAYS,
                FILE_ATTRIBUTE_HIDDEN | FILE_FLAG_DELETE_ON_CLOSE,
                NULL
            );
            if (h != INVALID_HANDLE_VALUE) {
                s_cacheLockHandle = h;
                s_cacheLockedByAnotherProcess.store(false);
                std::string pidStr = "PID=" + std::to_string(GetCurrentProcessId()) + "\n";
                DWORD written = 0;
                WriteFile(h, pidStr.data(), (DWORD)pidStr.size(), &written, NULL);
                FlushFileBuffers(h);
            } else if (GetLastError() == ERROR_SHARING_VIOLATION || GetLastError() == ERROR_LOCK_VIOLATION) {
                if (MapRenderState::ignoreMapLocks) {
                    s_cacheLockedByAnotherProcess.store(false);
                    chiyan_map::ChiyanMap::getInstance().getSelf().getLogger().warn(
                        "[ChiyanMap] Cache directory '{}' is locked by another game process (.cache.lock), but ignoreMapLocks is enabled. Continuing in read/write mode.",
                        lockDir.string()
                    );
                } else {
                    s_cacheLockedByAnotherProcess.store(true);
                    chiyan_map::ChiyanMap::getInstance().getSelf().getLogger().warn(
                        "[ChiyanMap] Cache directory '{}' is locked by another game process (.cache.lock). Entering safe read-only disk mode.",
                        lockDir.string()
                    );
                }
            }
        } catch (...) {}
    }

    static void MarkBranchPyramidDirtyForRegionUnlocked(int rx, int rz, bool isCave) {
        for (int drx = 0; drx <= 1; ++drx) {
            for (int drz = 0; drz <= 1; ++drz) {
                int crx = rx + drx;
                int crz = rz + drz;
                s_branchDirtyMap[GetBranchHash(1, crx >> 1, crz >> 1, isCave)] = true;
                s_branchDirtyMap[GetBranchHash(2, crx >> 2, crz >> 2, isCave)] = true;
            }
        }
        s_branchDirtyVersion.fetch_add(1, std::memory_order_relaxed);
    }

    int GetLoadedDimensionId() {
        return s_currentLoadedDimId;
    }

    std::string GetCurrentLoadedMapId() {
        return s_currentLoadedMapId;
    }

    void SwitchMap(const std::string& mapId) {
        if (MapRenderState::currentWorldId.empty()) return;
        SwitchWorld(MapRenderState::currentWorldId, s_currentLoadedDimId >= 0 ? s_currentLoadedDimId : 0, mapId);
        MapRenderState::clearGPUCache.store(true);
        MapRenderState::hoverBiomeAlpha = 0.0f;
        MapRenderState::hoverBiomeTargetAlpha = 0.0f;
        MapRenderState::hoverBiomeHasValidResult = false;
        InvalidateExportPreview();
    }

    void SwitchViewDimension(int dimensionId) {
        if (MapRenderState::currentWorldId.empty()) return;
        SwitchWorld(MapRenderState::currentWorldId, dimensionId);
    }

    // ==========================================
    // [生物群系段读写辅助] 文件格式：colors + heights + biomeCount(1) + biomeTable + biomeCells(4096)
    // 旧文件无此段（fileSize <= colors+heights），新文件包含
    // ==========================================
    static void WriteBiomeSection(std::ofstream& out, const RegionData& region) {
        uint8_t biomeCount = (uint8_t)std::min<size_t>(region.biomeTable.size(), 255);
        out.write((char*)&biomeCount, 1);
        for (uint8_t i = 0; i < biomeCount; i++) {
            const std::string& name = region.biomeTable[i];
            uint8_t len = (uint8_t)std::min<size_t>(name.size(), 255);
            out.write((char*)&len, 1);
            if (len > 0) out.write(name.data(), len);
        }
        out.write((char*)region.biomeCells, sizeof(region.biomeCells));
    }

    static void ReadBiomeSection(std::ifstream& in, RegionData& region, std::streamoff fileSize, std::streamoff sectionStart) {
        if (fileSize <= sectionStart) return;  // 旧文件，无生物群系段
        uint8_t biomeCount = 0;
        in.read((char*)&biomeCount, 1);
        region.biomeTable.clear();
        region.biomeTable.reserve(biomeCount);
        for (uint8_t i = 0; i < biomeCount; i++) {
            uint8_t len = 0;
            in.read((char*)&len, 1);
            std::string name(len, '\0');
            if (len > 0) in.read(&name[0], len);
            region.biomeTable.push_back(std::move(name));
        }
        // 仅当剩余字节足够时读取 biomeCells（防止截断文件）
        std::streamoff curPos = in.tellg();
        if (curPos >= 0 && fileSize - curPos >= (std::streamoff)sizeof(region.biomeCells)) {
            in.read((char*)region.biomeCells, sizeof(region.biomeCells));
        }
    }

    // ==========================================
    // [自愈引擎] 检测并修复历史版本中因阴影递归乘算而崩塌的黑色树冠残影与白色爆点
    // ==========================================
    static void SanitizeLoadedRegionColors(RegionData& reg, bool isCave, int rx = 0, int rz = 0, bool hasRegionCoords = false) {
        if (isCave) return; // 仅对主世界地表执行自愈

        bool healedAny = false;

        // [自愈增强 1] 苍白之园树叶历史偏差自愈 & 沼泽双色草地原版噪声位置自愈：
        for (int i = 0; i < REGION_SIZE * REGION_SIZE; ++i) {
            uint8_t a = reg.colors[i * 4 + 3];
            if (a < 10) continue;
            uint8_t r = reg.colors[i * 4 + 0];
            uint8_t g = reg.colors[i * 4 + 1];
            uint8_t b = reg.colors[i * 4 + 2];

            // 匹配未校准的橄榄绿色相 (r 约 115~145, g 约 125~155, b 约 95~125, g 显著高于 b 且 g > r)
            if (r >= 115 && r <= 145 && g >= 125 && g <= 155 && b >= 95 && b <= 125 && (g - b) >= 15 && (g - r) >= 3) {
                int px = i % REGION_SIZE;
                int pz = i / REGION_SIZE;
                int cellX = px / BIOME_CELL_SIZE;
                int cellZ = pz / BIOME_CELL_SIZE;
                int bIdx = cellZ * BIOME_CELLS_PER_REGION + cellX;
                if (bIdx >= 0 && bIdx < (int)sizeof(reg.biomeCells)) {
                    uint8_t bId = reg.biomeCells[bIdx];
                    if (bId != BIOME_INDEX_UNKNOWN && bId < reg.biomeTable.size() && reg.biomeTable[bId].find("pale_garden") != std::string::npos) {
                        float factor = (float)g / 135.0f; // 保持原有高度差明暗比
                        reg.colors[i * 4 + 0] = (uint8_t)std::clamp((int)(110.0f * factor), 0, 255);
                        reg.colors[i * 4 + 1] = (uint8_t)std::clamp((int)(115.0f * factor), 0, 255);
                        reg.colors[i * 4 + 2] = (uint8_t)std::clamp((int)(107.0f * factor), 0, 255);
                        healedAny = true;
                    }
                }
            } else if (g > r && g >= 45) {
                // [斑驳森林历史自愈] 修复历史版本中因被按普通森林绿色渲染的草地与树叶 (g > r)
                int px = i % REGION_SIZE;
                int pz = i / REGION_SIZE;
                int cellX = px / BIOME_CELL_SIZE;
                int cellZ = pz / BIOME_CELL_SIZE;
                int bIdx = cellZ * BIOME_CELLS_PER_REGION + cellX;
                if (bIdx >= 0 && bIdx < (int)sizeof(reg.biomeCells)) {
                    uint8_t bId = reg.biomeCells[bIdx];
                    if (bId != BIOME_INDEX_UNKNOWN && bId < reg.biomeTable.size() && (reg.biomeTable[bId].find("dappled_forest") != std::string::npos || reg.biomeTable[bId].find("dappled") != std::string::npos)) {
                        float factor = (float)g / 110.0f; // 保持原有高度差明暗比
                        reg.colors[i * 4 + 0] = (uint8_t)std::clamp((int)(223.0f * factor), 0, 255);
                        reg.colors[i * 4 + 1] = (uint8_t)std::clamp((int)(104.0f * factor), 0, 255);
                        reg.colors[i * 4 + 2] = (uint8_t)std::clamp((int)(39.0f * factor), 0, 255);
                        healedAny = true;
                    }
                }
            } else if (hasRegionCoords && r >= 50 && r <= 75 && g >= 73 && g <= 95 && b >= 30 && b <= 46 && g > r) {
                // 匹配沼泽草地未着色基底色域（排除沼泽树叶 g=66 与沼泽水体 b>=50），按原版 PerlinSimplexNoise(2345u, 1) 校准精确坐标
                int px = i % REGION_SIZE;
                int pz = i / REGION_SIZE;
                int cellX = px / BIOME_CELL_SIZE;
                int cellZ = pz / BIOME_CELL_SIZE;
                int bIdx = cellZ * BIOME_CELLS_PER_REGION + cellX;
                if (bIdx >= 0 && bIdx < (int)sizeof(reg.biomeCells)) {
                    uint8_t bId = reg.biomeCells[bIdx];
                    if (bId != BIOME_INDEX_UNKNOWN && bId < reg.biomeTable.size()) {
                        const std::string& bName = reg.biomeTable[bId];
                        if (bName.find("swamp") != std::string::npos && bName.find("mangrove") == std::string::npos) {
                            static const PerlinSimplexNoise s_swampNoise(2345u, 1);
                            int worldX = rx * REGION_SIZE + px;
                            int worldZ = rz * REGION_SIZE + pz;
                            float noiseVal = s_swampNoise.getValue((float)worldX * 0.0225f, (float)worldZ * 0.0225f);
                            float t = std::clamp((noiseVal - (-0.126f)) / 0.060f, 0.0f, 1.0f);
                            t = t * t * (3.0f - 2.0f * t);
                            uint8_t newR = (uint8_t)std::clamp((int)((0.205f + (0.285f - 0.205f) * t) * 255.0f + 0.5f), 0, 255);
                            uint8_t newG = (uint8_t)std::clamp((int)((0.365f + (0.300f - 0.365f) * t) * 255.0f + 0.5f), 0, 255);
                            uint8_t newB = (uint8_t)std::clamp((int)((0.172f + (0.130f - 0.172f) * t) * 255.0f + 0.5f), 0, 255);
                            if (r != newR || g != newG || b != newB) {
                                reg.colors[i * 4 + 0] = newR;
                                reg.colors[i * 4 + 1] = newG;
                                reg.colors[i * 4 + 2] = newB;
                                healedAny = true;
                            }
                        }
                    }
                }
            }
        }

        int corruptBlackCount = 0;
        int corruptWhiteCount = 0;

        for (int i = 0; i < REGION_SIZE * REGION_SIZE; ++i) {
            uint8_t a = reg.colors[i * 4 + 3];
            if (a < 10) continue;
            int16_t h = reg.heights[i];
            if (h < 55) continue;

            uint8_t r = reg.colors[i * 4 + 0];
            uint8_t g = reg.colors[i * 4 + 1];
            uint8_t b = reg.colors[i * 4 + 2];

            if (r <= 5 && g <= 6 && b <= 5) {
                corruptBlackCount++;
            } else if (r >= 250 && g >= 250 && b >= 250) {
                corruptWhiteCount++;
            }
        }

        // 仅当检测到严重衰减特征（至少30个纯黑像素或黑白斑点交错）时启动修复
        if (corruptBlackCount < 30) {
            if (healedAny) {
                reg.dirty = true;
                reg.textureDirty = true;
            }
            return;
        }

        auto isBadPixel = [&](int x, int z) -> bool {
            int idx = (z * REGION_SIZE + x) * 4;
            if (reg.colors[idx + 3] < 10) return false;
            int16_t h = reg.heights[z * REGION_SIZE + x];
            if (h < 55) return false;
            uint8_t r = reg.colors[idx + 0];
            uint8_t g = reg.colors[idx + 1];
            uint8_t b = reg.colors[idx + 2];
            return (r <= 5 && g <= 6 && b <= 5) || (r >= 250 && g >= 250 && b >= 250);
        };

        for (int z = 0; z < REGION_SIZE; ++z) {
            for (int x = 0; x < REGION_SIZE; ++x) {
                if (!isBadPixel(x, z)) continue;

                int idx = (z * REGION_SIZE + x) * 4;
                int16_t currentY = reg.heights[z * REGION_SIZE + x];

                uint32_t sumR = 0, sumG = 0, sumB = 0;
                int validNeighbors = 0;

                for (int radius = 1; radius <= 3 && validNeighbors == 0; ++radius) {
                    for (int dz = -radius; dz <= radius; ++dz) {
                        int nz = z + dz;
                        if (nz < 0 || nz >= REGION_SIZE) continue;
                        for (int dx = -radius; dx <= radius; ++dx) {
                            if (dx == 0 && dz == 0) continue;
                            int nx = x + dx;
                            if (nx < 0 || nx >= REGION_SIZE) continue;

                            int nIdx = (nz * REGION_SIZE + nx) * 4;
                            if (reg.colors[nIdx + 3] < 10) continue;
                            int16_t nh = reg.heights[nz * REGION_SIZE + nx];
                            if (std::abs(currentY - nh) > 8) continue;

                            uint8_t nr = reg.colors[nIdx + 0];
                            uint8_t ng = reg.colors[nIdx + 1];
                            uint8_t nb = reg.colors[nIdx + 2];

                            // 排除同样损坏的像素和水体
                            if ((nr <= 5 && ng <= 6 && nb <= 5) || (nr >= 250 && ng >= 250 && nb >= 250)) continue;
                            if (nb > 120 && nb > ng && nb > nr) continue;

                            sumR += nr;
                            sumG += ng;
                            sumB += nb;
                            validNeighbors++;
                        }
                    }
                }

                if (validNeighbors > 0) {
                    reg.colors[idx + 0] = (uint8_t)(sumR / validNeighbors);
                    reg.colors[idx + 1] = (uint8_t)(sumG / validNeighbors);
                    reg.colors[idx + 2] = (uint8_t)(sumB / validNeighbors);
                    healedAny = true;
                } else {
                    int cellX = x / BIOME_CELL_SIZE;
                    int cellZ = z / BIOME_CELL_SIZE;
                    int bIdx = cellZ * BIOME_CELLS_PER_REGION + cellX;
                    std::string bName;
                    if (bIdx >= 0 && bIdx < (int)sizeof(reg.biomeCells)) {
                        uint8_t bId = reg.biomeCells[bIdx];
                        if (bId != BIOME_INDEX_UNKNOWN && bId < reg.biomeTable.size()) {
                            bName = reg.biomeTable[bId];
                        }
                    }

                    if (bName.find("taiga") != std::string::npos || bName.find("spruce") != std::string::npos || bName.find("pine") != std::string::npos) {
                        reg.colors[idx + 0] = 45; reg.colors[idx + 1] = 75; reg.colors[idx + 2] = 45;
                    } else if (bName.find("birch") != std::string::npos) {
                        reg.colors[idx + 0] = 100; reg.colors[idx + 1] = 140; reg.colors[idx + 2] = 60;
                    } else if (bName.find("desert") != std::string::npos) {
                        reg.colors[idx + 0] = 214; reg.colors[idx + 1] = 204; reg.colors[idx + 2] = 150;
                    } else {
                        reg.colors[idx + 0] = 60; reg.colors[idx + 1] = 105; reg.colors[idx + 2] = 45;
                    }
                    healedAny = true;
                }
            }
        }

        if (healedAny) {
            reg.dirty = true;
            reg.textureDirty = true;
        }
    }

    bool LoadRegionFromFile(const std::string& filePath, RegionData& reg, bool isCave) {
        std::ifstream in(filePath, std::ios::binary | std::ios::ate);
        if (!in) return false;
        auto fileSize = in.tellg();
        if (fileSize < (std::streamoff)sizeof(reg.colors)) return false;

        in.seekg(0, std::ios::beg);
        in.read((char*)reg.colors, sizeof(reg.colors));

        if (fileSize >= (std::streamoff)(sizeof(reg.colors) + sizeof(reg.heights))) {
            in.read((char*)reg.heights, sizeof(reg.heights));
            for (int i = 0; i < REGION_SIZE * REGION_SIZE; ++i) {
                if (reg.colors[i * 4 + 3] < 10) {
                    reg.heights[i] = HEIGHT_UNKNOWN;
                }
            }
        }
        ReadBiomeSection(in, reg, fileSize, (std::streamoff)(sizeof(reg.colors) + sizeof(reg.heights)));

        // [光照数据段] 向后兼容：若文件包含光照段则读取，否则保持默认 0xF0
        std::streamoff curPosAfterBiome = in.tellg();
        if (curPosAfterBiome >= 0 && fileSize - curPosAfterBiome >= (std::streamoff)sizeof(reg.lightLevels)) {
            in.read((char*)reg.lightLevels, sizeof(reg.lightLevels));
        } else {
            std::fill(std::begin(reg.lightLevels), std::end(reg.lightLevels), (uint8_t)0xF0);
        }

        // [区块渲染锁定段] 向后兼容：旧版本缓存无此段，保持全 0（允许刷新一次后自动锁定）
        std::fill(std::begin(reg.renderedChunks), std::end(reg.renderedChunks), 0ULL);
        std::streamoff curPosAfterLight = in.tellg();
        constexpr std::streamoff kChunkLockFooterSize = (std::streamoff)(sizeof(uint32_t) * 2 + sizeof(reg.renderedChunks));
        if (curPosAfterLight >= 0 && fileSize - curPosAfterLight >= kChunkLockFooterSize) {
            uint32_t magic = 0, version = 0;
            in.read((char*)&magic, sizeof(magic));
            in.read((char*)&version, sizeof(version));
            if (magic == 0x434D434Bu && version == 3u) {
                in.read((char*)reg.renderedChunks, sizeof(reg.renderedChunks));
            }
        }

        int rx = 0, rz = 0;
        bool hasRegionCoords = false;
        size_t regPos = filePath.rfind("region_");
        if (regPos != std::string::npos) {
            if (sscanf_s(filePath.c_str() + regPos, "region_%d_%d", &rx, &rz) == 2) {
                hasRegionCoords = true;
            }
        }
        SanitizeLoadedRegionColors(reg, isCave, rx, rz, hasRegionCoords);
        reg.textureDirty = true;
        return true;
    }

    static bool WriteRegionFileAtomic(const std::string& filePath, const RegionData& reg) {
        try {
            std::filesystem::path dstPath(reinterpret_cast<const char8_t*>(filePath.c_str()));
            if (dstPath.has_parent_path()) {
                std::error_code ec;
                std::filesystem::create_directories(dstPath.parent_path(), ec);
            }
            std::string tmpStr = filePath + ".tmp";
            std::filesystem::path tmpPath(reinterpret_cast<const char8_t*>(tmpStr.c_str()));
            std::ofstream out(tmpPath, std::ios::binary | std::ios::trunc);
            if (!out) return false;
            out.write((const char*)reg.colors, sizeof(reg.colors));
            out.write((const char*)reg.heights, sizeof(reg.heights));
            WriteBiomeSection(out, reg);
            out.write((const char*)reg.lightLevels, sizeof(reg.lightLevels));
            constexpr uint32_t chunkLockMagic = 0x434D434Bu;
            constexpr uint32_t chunkLockVersion = 3u;
            out.write((const char*)&chunkLockMagic, sizeof(chunkLockMagic));
            out.write((const char*)&chunkLockVersion, sizeof(chunkLockVersion));
            out.write((const char*)reg.renderedChunks, sizeof(reg.renderedChunks));
            out.flush();
            bool ok = !out.fail();
            out.close();
            if (!ok) {
                std::error_code ec;
                std::filesystem::remove(tmpPath, ec);
                return false;
            }
            if (!MoveFileExW(tmpPath.wstring().c_str(), dstPath.wstring().c_str(), MOVEFILE_REPLACE_EXISTING)) {
                std::error_code ec;
                std::filesystem::rename(tmpPath, dstPath, ec);
                if (ec) {
                    std::filesystem::remove(tmpPath, ec);
                    return false;
                }
            }
            return true;
        } catch (...) {
            return false;
        }
    }

    bool SaveRegionToFile(const std::string& filePath, const RegionData& reg) {
        return WriteRegionFileAtomic(filePath, reg);
    }

    void RegisterExternalSavedRegion(uint64_t hash, int rx, int rz, bool isCave, const RegionData* updatedData) {
        std::lock_guard<std::mutex> lock(g_cacheMutex);
        s_existingRegionFiles.insert(hash);
        auto it = g_loadedRegions.find(hash);
        if (it != g_loadedRegions.end() && it->second != nullptr) {
            if (updatedData) {
                std::memcpy(it->second->colors, updatedData->colors, sizeof(it->second->colors));
                std::memcpy(it->second->heights, updatedData->heights, sizeof(it->second->heights));
                std::memcpy(it->second->lightLevels, updatedData->lightLevels, sizeof(it->second->lightLevels));
                std::memcpy(it->second->biomeCells, updatedData->biomeCells, sizeof(it->second->biomeCells));
                it->second->biomeTable = updatedData->biomeTable;
                std::memcpy(it->second->renderedChunks, updatedData->renderedChunks, sizeof(it->second->renderedChunks));
            }
            it->second->textureDirty = true;
            it->second->dirty = false;
            it->second->lastAccessTick = g_accessTickCounter.fetch_add(1, std::memory_order_relaxed);
        }
        s_dirtyTextureHashes.insert(hash);
        MarkBranchPyramidDirtyForRegionUnlocked(rx, rz, isCave);
        MapRenderState::g_spatialCacheGen.fetch_add(1, std::memory_order_relaxed);
    }


    void IOWorkerThread() {
        auto lastSaveTime = std::chrono::steady_clock::now();

        while (g_running) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));

            try {

            std::vector<uint64_t> toLoad;
            std::string currentDir;
            int loadedDimId = -999;
            {
                std::lock_guard<std::mutex> lock(g_cacheMutex);
                if (g_cacheDir.empty()) continue; // 没有世界路径时挂起
                currentDir = g_cacheDir;
                loadedDimId = s_currentLoadedDimId;
                if (!g_loadQueue.empty()) {
                    toLoad = g_loadQueue;
                    g_loadQueue.clear();
                }
            }

            // 通道 1：极速读取（地表直接存放在 dim_<n>/ 下，洞穴在 cave/ 子目录）
            // [修复] 使用锁内拷贝的 currentDir 而非无锁读取 g_cacheDir，
            // 避免 SwitchWorld 并发赋值 g_cacheDir 时的 std::string use-after-free
            for (uint64_t hash : toLoad) {
                int rx, rz; DecodeRegionHash(hash, rx, rz);
                bool isCave = IsCaveHash(hash);
                std::string dir = currentDir + GetRegionSubdir(isCave);
                std::string filePath = dir + "region_" + std::to_string(rx) + "_" + std::to_string(rz) + ".bin";

                RegionData* newRegion = new RegionData();
                newRegion->dimId = loadedDimId;
                newRegion->saveDir = dir;
                if (!LoadRegionFromFile(filePath, *newRegion, isCave)) {
                    delete newRegion;
                    std::lock_guard<std::mutex> lock(g_cacheMutex);
                    g_loadedRegions.erase(hash);
                    s_existingRegionFiles.erase(hash);
                    s_dirtyTextureHashes.erase(hash);
                    continue;
                }
                newRegion->textureDirty = true;
                newRegion->lastAccessTick = g_accessTickCounter.fetch_add(1, std::memory_order_relaxed);

                {
                    std::lock_guard<std::mutex> lock(g_cacheMutex);
                    // 核心防护：若在读取期间维度已被并发切换，坚决丢弃旧维度加载结果，杜绝污染新维度
                    if (s_currentLoadedDimId == loadedDimId && g_cacheDir == currentDir) {
                        if (g_loadedRegions[hash] == nullptr) {
                            g_loadedRegions[hash] = newRegion;
                            s_existingRegionFiles.insert(hash);
                            s_dirtyTextureHashes.insert(hash);
                            MarkBranchPyramidDirtyForRegionUnlocked(rx, rz, isCave);
                        } else {
                            delete newRegion;
                        }
                    } else {
                        delete newRegion;
                    }
                }
            }

            // 通道 2：低频保存与 LRU 内存上限控制 (Max Loaded Regions)
            auto now = std::chrono::steady_clock::now();
            long long saveIntervalSec = MapRenderState::forceFastMapWriting ? 1 : 2;
            if (std::chrono::duration_cast<std::chrono::seconds>(now - lastSaveTime).count() >= saveIntervalSec) {
                lastSaveTime = now;
                bool lockedByOther = s_cacheLockedByAnotherProcess.load();
                std::vector<std::pair<uint64_t, RegionData>> regionsToSave;
                {
                    std::lock_guard<std::mutex> lock(g_cacheMutex);
                    for (auto& pair : g_loadedRegions) {
                        if (pair.second && pair.second->dirty) {
                            if (pair.second->saveDir.empty()) {
                                pair.second->saveDir = g_cacheDir + GetRegionSubdir(IsCaveHash(pair.first));
                            }
                            if (pair.second->dimId < 0) {
                                pair.second->dimId = s_currentLoadedDimId;
                            }
                            if (!lockedByOther) {
                                regionsToSave.push_back({pair.first, *pair.second});
                            }
                            pair.second->dirty = false;
                        }
                    }
                }
                for (auto& item : regionsToSave) {
                    int rx, rz; DecodeRegionHash(item.first, rx, rz);
                    std::string dir = item.second.saveDir;
                    if (dir.empty()) continue;

                    // 铁律安全防护：绝对禁止跨维度目录写入
                    if (item.second.dimId == 0) {
                        if (dir.find("dim_1") != std::string::npos || dir.find("dim_2") != std::string::npos) continue;
                    } else if (item.second.dimId == 1) {
                        if (dir.find("dim_0") != std::string::npos || dir.find("dim_2") != std::string::npos) continue;
                    } else if (item.second.dimId == 2) {
                        if (dir.find("dim_0") != std::string::npos || dir.find("dim_1") != std::string::npos) continue;
                    }

                    std::string filePath = dir + "region_" + std::to_string(rx) + "_" + std::to_string(rz) + ".bin";
                    WriteRegionFileAtomic(filePath, item.second);
                }

                // 通道 3：[Max Loaded Regions] 当内存驻留 RegionData 数量超过上限时，按 LRU 淘汰最久未访问的已落盘区域
                {
                    std::lock_guard<std::mutex> lock(g_cacheMutex);
                    size_t maxAllowed = (size_t)std::clamp(MapRenderState::g_maxLoadedRegions, 64, 4096);
                    size_t residentCount = 0;
                    for (const auto& pair : g_loadedRegions) {
                        if (pair.second != nullptr) residentCount++;
                    }
                    if (residentCount > maxAllowed) {
                        bool bigMapActive = MapRenderState::showBigMap;
                        int vMinRx = MapRenderState::g_viewedMinRx;
                        int vMaxRx = MapRenderState::g_viewedMaxRx;
                        int vMinRz = MapRenderState::g_viewedMinRz;
                        int vMaxRz = MapRenderState::g_viewedMaxRz;

                        std::vector<std::pair<uint64_t, uint64_t>> candidates; // (lastAccessTick, hash)
                        candidates.reserve(residentCount);
                        for (const auto& pair : g_loadedRegions) {
                            if (pair.second != nullptr && !pair.second->dirty && !pair.second->textureDirty) {
                                if (bigMapActive && vMaxRx >= vMinRx && vMaxRz >= vMinRz) {
                                    int rx, rz;
                                    DecodeRegionHash(pair.first, rx, rz);
                                    // 核心防护：处于大地图当前视口覆盖范围内的区域，绝对免除 LRU 淘汰！
                                    // 彻底杜绝“边加载边淘汰视口内区域，导致已渲染地貌反复沦为黑块”的恶性循环！
                                    if (rx >= vMinRx && rx <= vMaxRx && rz >= vMinRz && rz <= vMaxRz) {
                                        continue;
                                    }
                                }
                                candidates.push_back({pair.second->lastAccessTick, pair.first});
                            }
                        }
                        std::sort(candidates.begin(), candidates.end(), [](const auto& a, const auto& b) {
                            return a.first < b.first;
                        });
                        size_t toEvict = std::min(residentCount - maxAllowed, candidates.size());
                        for (size_t i = 0; i < toEvict; ++i) {
                            uint64_t evictHash = candidates[i].second;
                            auto it = g_loadedRegions.find(evictHash);
                            if (it != g_loadedRegions.end() && it->second != nullptr && !it->second->dirty) {
                                delete it->second;
                                g_loadedRegions.erase(it);
                            }
                        }
                    }
                }
            }

            } catch (...) {
                // [修复] 捕获所有异常防止 std::terminate → 0xC0000409 FAST_FAIL_FATAL_APP_EXIT
                // 项目记忆：MapCacheManager.cpp 的 IOWorkerCoro/内存分配 必须包裹 try-catch
            }
        }
        g_ioDone.release();
    }

    // ==========================================
    // [缓存净化自愈引擎]
    // 自动扫描缓存目录，跨维度强力净化：
    //  - 维度 0 (主世界地表与洞穴): 若含有下界/末地专属群系，或在洞穴中含有大量下界特征方块(地狱岩/下界熔岩海/菌岩)，立即彻底清除
    //  - 维度 1 (下界洞穴): 若含有主世界群系，或存在纯蓝水体像素，立即彻底删除被污染的对应 region 文件
    //  - 维度 2 (末地): 若含有非末地专属群系，立即清除
    // ==========================================
    static void CleanupCorruptedDimensionCache(const std::filesystem::path& cacheDir, int dimensionId) {
        if (dimensionId < 0 || dimensionId > 2) return;
        std::error_code ec;

        auto checkAndPurgeFile = [&](const std::filesystem::path& filePath, bool isCaveSubdir) {
            if (!std::filesystem::exists(filePath, ec)) return false;
            std::ifstream in(filePath, std::ios::binary | std::ios::ate);
            if (!in) return false;
            auto fileSize = in.tellg();
            in.seekg(0, std::ios::beg);

            constexpr size_t colorSize = REGION_SIZE * REGION_SIZE * 4;
            constexpr size_t heightSize = REGION_SIZE * REGION_SIZE * sizeof(int16_t);
            constexpr size_t headerSize = colorSize + heightSize;
            if (fileSize < (std::streamoff)colorSize) return false;

            bool isCorrupted = false;

            // 1. 生物群系检测: 验证文件中记录的群系是否属于该维度 (最权威的维度判定)
            if (fileSize > (std::streamoff)headerSize) {
                in.seekg(headerSize, std::ios::beg);
                uint8_t biomeCount = 0;
                in.read((char*)&biomeCount, 1);
                if (biomeCount > 0 && biomeCount <= 255) {
                    for (uint8_t i = 0; i < biomeCount; i++) {
                        uint8_t len = 0;
                        in.read((char*)&len, 1);
                        std::string bName(len, '\0');
                        if (len > 0) in.read(&bName[0], len);
                        if (!IsValidBiomeForDimension(dimensionId, bName)) {
                            isCorrupted = true;
                            break;
                        }
                    }
                }
            }

            // 2. 颜色与方块特征检测 (针对生物群系未记录或历史残存文件的深层比对)
            if (!isCorrupted) {
                std::vector<uint8_t> colors(colorSize);
                in.seekg(0, std::ios::beg);
                in.read((char*)colors.data(), colorSize);

                if (dimensionId == 1 && isCaveSubdir) {
                    // 下界水体检测: 下界无自然水体，若洞穴图存在大面积纯蓝水体像素则判定为主世界洞穴污染
                    int waterPixels = 0;
                    for (size_t i = 0; i < colorSize; i += 4) {
                        uint8_t r = colors[i + 0];
                        uint8_t g = colors[i + 1];
                        uint8_t b = colors[i + 2];
                        uint8_t a = colors[i + 3];
                        if (a > 200 && b > 180 && b > r + 80 && b > g + 50) {
                            waterPixels++;
                            if (waterPixels > 30) {
                                isCorrupted = true;
                                break;
                            }
                        }
                    }
                } else if (dimensionId == 0) {
                    // 主世界洞穴或地表: 绝对不应存在大面积下界特征 (地狱岩、下界熔岩海、诡异/绯红菌岩)
                    // 地狱岩特征: 暗红褐色 (80 <= r <= 145 && 15 <= g <= 55 && 15 <= b <= 55 && r > g * 2)
                    // 下界熔岩海特征: 高亮橙红 (r >= 180 && 60 <= g <= 150 && b <= 50)
                    // 诡异/绯红菌岩: 蓝绿/鲜红紫
                    if (isCaveSubdir) {
                        int netherrackCount = 0;
                        int netherLavaCount = 0;
                        int netherNyliumCount = 0;
                        for (size_t i = 0; i < colorSize; i += 4) {
                            uint8_t a = colors[i + 3];
                            if (a < 50) continue;
                            uint8_t r = colors[i + 0];
                            uint8_t g = colors[i + 1];
                            uint8_t b = colors[i + 2];

                            if (r >= 80 && r <= 145 && g >= 15 && g <= 55 && b >= 15 && b <= 55 && r > (uint16_t)g * 2) {
                                netherrackCount++;
                            } else if (r >= 180 && g >= 60 && g <= 150 && b <= 50) {
                                netherLavaCount++;
                            } else if ((r <= 35 && g >= 95 && b >= 95) || (r >= 110 && r <= 160 && g <= 35 && b <= 65)) {
                                netherNyliumCount++;
                            }
                        }

                        // 主世界天然洞穴绝不含地狱岩与诡异菌岩，成百上千像素则必定是下界污染
                        if (netherrackCount > 500 || 
                            (netherrackCount > 200 && (netherLavaCount > 300 || netherNyliumCount > 100)) ||
                            (netherrackCount + netherNyliumCount + netherLavaCount > 3000)) {
                            isCorrupted = true;
                        }
                    } else {
                        // 地表模式：排除红色花朵(r~216)和恶地陶瓦后，纯暗红地狱岩成千上万像素则为污染
                        int netherrackCount = 0;
                        for (size_t i = 0; i < colorSize; i += 4) {
                            uint8_t a = colors[i + 3];
                            if (a < 50) continue;
                            uint8_t r = colors[i + 0];
                            uint8_t g = colors[i + 1];
                            uint8_t b = colors[i + 2];
                            if (r >= 80 && r <= 145 && g >= 15 && g <= 55 && b >= 15 && b <= 55 && r > (uint16_t)g * 2) {
                                netherrackCount++;
                            }
                        }
                        if (netherrackCount > 1000) {
                            isCorrupted = true;
                        }
                    }
                }
            }
            in.close();

            if (isCorrupted) {
                // 仅删除已损坏的目标文件，保留正常的对偶地表/洞穴文件
                std::filesystem::remove(filePath, ec);
                return true;
            }
            return false;
        };

        if (std::filesystem::is_directory(cacheDir, ec)) {
            for (auto const& entry : std::filesystem::directory_iterator(cacheDir, ec)) {
                if (!entry.is_regular_file()) continue;
                std::string fname = entry.path().filename().string();
                if (fname.rfind("region_", 0) == 0 && fname.ends_with(".bin")) {
                    checkAndPurgeFile(entry.path(), false);
                }
            }
        }
        auto caveDir = cacheDir / "cave";
        if (std::filesystem::is_directory(caveDir, ec)) {
            for (auto const& entry : std::filesystem::directory_iterator(caveDir, ec)) {
                if (!entry.is_regular_file()) continue;
                std::string fname = entry.path().filename().string();
                if (fname.rfind("region_", 0) == 0 && fname.ends_with(".bin")) {
                    checkAndPurgeFile(entry.path(), true);
                }
            }
        }
    }

    static int CountRegionBinFiles(const std::filesystem::path& dir) {
        std::error_code ec;
        if (!std::filesystem::is_directory(dir, ec)) return 0;
        int count = 0;
        for (auto const& entry : std::filesystem::recursive_directory_iterator(dir, ec)) {
            if (entry.is_regular_file()) {
                std::string fn = entry.path().filename().string();
                if (fn.rfind("region_", 0) == 0 && fn.ends_with(".bin")) {
                    count++;
                }
            }
        }
        return count;
    }

    void SwitchWorld(const std::string& worldId, int dimensionId, const std::string& targetMapId) {
        std::lock_guard<std::mutex> lock(g_cacheMutex);
        int oldDimId = s_currentLoadedDimId;
        
        if (!g_cacheDir.empty()) {
            for (auto& pair : g_loadedRegions) {
                if (pair.second && pair.second->dirty) {
                    int rx, rz; DecodeRegionHash(pair.first, rx, rz);
                    std::string dir = pair.second->saveDir.empty() ? (g_cacheDir + GetRegionSubdir(IsCaveHash(pair.first))) : pair.second->saveDir;
                    int regDim = pair.second->dimId >= 0 ? pair.second->dimId : (oldDimId >= 0 ? oldDimId : dimensionId);

                    // 铁律安全防护：绝对禁止跨维度目录写入
                    bool safeToSave = true;
                    if (regDim == 0) {
                        if (dir.find("dim_1") != std::string::npos || dir.find("dim_2") != std::string::npos) safeToSave = false;
                    } else if (regDim == 1) {
                        if (dir.find("dim_0") != std::string::npos || dir.find("dim_2") != std::string::npos) safeToSave = false;
                    } else if (regDim == 2) {
                        if (dir.find("dim_0") != std::string::npos || dir.find("dim_1") != std::string::npos) safeToSave = false;
                    }

                    if (safeToSave && !dir.empty()) {
                        std::string filePath = dir + "region_" + std::to_string(rx) + "_" + std::to_string(rz) + ".bin";
                        WriteRegionFileAtomic(filePath, *pair.second);
                    }
                }
                if (pair.second) delete pair.second;
            }
        }
        
        s_currentLoadedDimId = dimensionId;
        g_loadedRegions.clear();
        g_loadQueue.clear();
        s_existingRegionFiles.clear();
        s_dirtyTextureHashes.clear();

        // 路径示例：mods/ChiyanMap/data/cache/<worldId>/dim_<n>/ (default)
        // 或 mods/ChiyanMap/data/cache/<worldId>/maps/<mapId>/dim_<n>/ (subworlds)
        // 地表 (region_*.bin) 直接存放于 dim_<n>/ 下；洞穴存放于 dim_<n>/cave/ 下
        std::string mapToLoad = !targetMapId.empty() ? targetMapId : MultiworldManager::GetViewedMapId();
        s_currentLoadedMapId = mapToLoad.empty() ? "default" : mapToLoad;
        auto baseDataDir = chiyan_map::ChiyanMap::getInstance().getSelf().getDataDir();
        auto cacheRoot = baseDataDir / "cache";
        auto worldDir = cacheRoot / worldId;
        auto cacheDir = MultiworldManager::GetMapCacheDir(worldId, s_currentLoadedMapId, dimensionId);

        int exactCount = CountRegionBinFiles(worldDir);

        // 如果当前世界缓存目录为空或只有极少量文件，尝试从历史/跨版本智能检索并恢复已存地图
        if (exactCount < 5) {
            std::string rawLevelId = worldId;
            size_t sPos = rawLevelId.find("_S");
            if (sPos != std::string::npos) rawLevelId = rawLevelId.substr(0, sPos);

            std::filesystem::path bestCandidate;
            int bestCount = exactCount;

            // 1. 本地 cache 目录检索同 levelId 的历史目录 (如旧种子/不同出生点后缀)
            std::error_code ec;
            if (std::filesystem::is_directory(cacheRoot, ec)) {
                for (auto const& entry : std::filesystem::directory_iterator(cacheRoot, ec)) {
                    if (!entry.is_directory()) continue;
                    if (entry.path() == worldDir) continue;
                    std::string fn = entry.path().filename().string();
                    if (fn.rfind(rawLevelId, 0) == 0) {
                        int c = CountRegionBinFiles(entry.path());
                        if (c > bestCount) {
                            bestCount = c;
                            bestCandidate = entry.path();
                        }
                    }
                }
            }

            // 2. 跨版本检索 (针对 LeviLauncher 等将各版本置于 versions/<ver>/ 的启动器)
            if (bestCount < 5) {
                try {
                    // baseDataDir 结构一般为: <root>/versions/<currentVer>/mods/ChiyanMap/data
                    auto curVerDir = baseDataDir.parent_path().parent_path().parent_path();
                    auto versionsDir = curVerDir.parent_path();
                    if (std::filesystem::is_directory(versionsDir, ec)) {
                        for (auto const& verEntry : std::filesystem::directory_iterator(versionsDir, ec)) {
                            if (!verEntry.is_directory()) continue;
                            if (verEntry.path() == curVerDir) continue;
                            auto otherCacheRoot = verEntry.path() / "mods" / "ChiyanMap" / "data" / "cache";
                            if (!std::filesystem::is_directory(otherCacheRoot, ec)) continue;

                            for (auto const& entry : std::filesystem::directory_iterator(otherCacheRoot, ec)) {
                                if (!entry.is_directory()) continue;
                                std::string fn = entry.path().filename().string();
                                if (fn == worldId || fn.rfind(rawLevelId, 0) == 0) {
                                    int c = CountRegionBinFiles(entry.path());
                                    if (c > bestCount) {
                                        bestCount = c;
                                        bestCandidate = entry.path();
                                    }
                                }
                            }
                        }
                    }
                } catch(...) {}
            }

            // 3. 若发现包含更多历史缓存的有效候选目录，自动将其补齐迁移至当前世界目录
            if (!bestCandidate.empty() && bestCount > exactCount) {
                std::filesystem::create_directories(worldDir, ec);
                std::filesystem::copy(bestCandidate, worldDir, 
                                      std::filesystem::copy_options::recursive | std::filesystem::copy_options::skip_existing, ec);
                // 同时也检查并迁移该历史版本的 waypoints
                try {
                    auto oldWpDir = bestCandidate.parent_path().parent_path() / "waypoints";
                    auto curWpDir = std::filesystem::path("mods/ChiyanMap/waypoints");
                    if (std::filesystem::is_directory(oldWpDir, ec)) {
                        std::filesystem::create_directories(curWpDir, ec);
                        for (auto const& wpEntry : std::filesystem::directory_iterator(oldWpDir, ec)) {
                            if (!wpEntry.is_regular_file()) continue;
                            std::string wfn = wpEntry.path().filename().string();
                            if (wfn.rfind(rawLevelId, 0) == 0) {
                                std::filesystem::copy_file(wpEntry.path(), curWpDir / wfn, 
                                                          std::filesystem::copy_options::skip_existing, ec);
                            }
                        }
                    }
                } catch(...) {}
            }
        }

        std::filesystem::create_directories(cacheDir);
        std::filesystem::create_directories(cacheDir / "cave");

        // [向后兼容] 迁移旧版主世界地表缓存：
        //   旧布局: dim_<n>/surface/region_*.bin
        //   新布局: dim_<n>/region_*.bin
        // 将 surface/ 目录下的 region_*.bin 移动到 dim_<n>/ 下，避免老玩家的地表地图失效。
        std::error_code ec;
        auto oldSurfaceDir = cacheDir / "surface";
        if (std::filesystem::is_directory(oldSurfaceDir, ec)) {
            for (auto const& entry : std::filesystem::directory_iterator(oldSurfaceDir, ec)) {
                if (!entry.is_regular_file()) continue;
                std::string filename = entry.path().filename().string();
                if (filename.rfind("region_", 0) != 0) continue;
                auto target = cacheDir / filename;
                // 若新位置已存在同名文件则保留新文件，仅在不存在时移动
                if (!std::filesystem::exists(target)) {
                    std::filesystem::rename(entry.path(), target, ec);
                    if (ec) {
                        // rename 失败（跨分区等）则回退到 copy + remove
                        std::filesystem::copy_file(entry.path(), target, std::filesystem::copy_options::overwrite_existing, ec);
                        if (!ec) std::filesystem::remove(entry.path(), ec);
                    }
                }
            }
            // 尝试清理空的 surface 目录
            std::filesystem::remove(oldSurfaceDir, ec);
        }

        // [自愈引擎] 自动检测并净化下界/末地中被主世界数据污染的历史缓存文件 (如 birch_forest_mutated 等)
        CleanupCorruptedDimensionCache(cacheDir, dimensionId);

        // [跨进程文件锁保护] 获取/更新 .cache.lock，检测是否有其它客户端进程正在写入同一地图缓存
        AcquireCacheLock(cacheDir);
        s_branchDirtyMap.clear();

        // 末尾保留分隔符以兼容现有 currentDir + "region_..." 字符串拼接
        g_cacheDir = cacheDir.string() + "/";

        // [预加载] 扫描磁盘上的 region 文件并排队异步加载, 使全屏大地图能立即显示已有数据
        // 而不是从黑屏开始逐步加载。扫描地表(dim_<n>/)和洞穴(dim_<n>/cave/)两个目录。
        // 遵循 Max Loaded Regions 内存驻留上限，超出部分在大地图浏览平移时按需流式加载。
        size_t maxPreload = (size_t)std::clamp(MapRenderState::g_maxLoadedRegions, 64, 4096);
        auto preloadDir = [&](const std::string& subdir, bool isCave) {
            auto fullDir = cacheDir / subdir;
            std::error_code ec2;
            if (!std::filesystem::is_directory(fullDir, ec2)) return;
            for (auto const& entry : std::filesystem::directory_iterator(fullDir, ec2)) {
                if (!entry.is_regular_file()) continue;
                std::string filename = entry.path().filename().string();
                if (filename.rfind("region_", 0) != 0) continue;
                // 解析文件名 region_RX_RZ.bin → rx, rz (手动解析避免 sscanf 警告)
                int rx = 0, rz = 0;
                if (filename.size() > 8 && filename.compare(0, 7, "region_") == 0) {
                    size_t pos = 7;
                    bool negX = false;
                    if (pos < filename.size() && filename[pos] == '-') { negX = true; pos++; }
                    while (pos < filename.size() && filename[pos] >= '0' && filename[pos] <= '9') {
                        rx = rx * 10 + (filename[pos] - '0'); pos++;
                    }
                    if (negX) rx = -rx;
                    if (pos < filename.size() && filename[pos] == '_') {
                        pos++;
                        bool negZ = false;
                        if (pos < filename.size() && filename[pos] == '-') { negZ = true; pos++; }
                        while (pos < filename.size() && filename[pos] >= '0' && filename[pos] <= '9') {
                            rz = rz * 10 + (filename[pos] - '0'); pos++;
                        }
                        if (negZ) rz = -rz;
                    } else { continue; }
                    uint64_t hash = GetRegionHash(rx, rz, isCave);
                    s_existingRegionFiles.insert(hash);
                    if (g_loadedRegions.size() < maxPreload && g_loadedRegions.find(hash) == g_loadedRegions.end()) {
                        g_loadedRegions[hash] = nullptr;
                        g_loadQueue.push_back(hash);
                    }
                }
            }
        };
        preloadDir("", false);       // 地表数据
        preloadDir("cave", true);   // 洞穴/下界数据
    }

    void Init() {
        if (g_ioThread || MapRenderState::g_isShuttingDown.load()) return; // 防止退出期 / 重复启动
        g_running = true;
        g_ioThread = new std::thread(IOWorkerThread);
    }

    void Shutdown() {
        static std::atomic<bool> s_shutdownOnce{false};
        if (s_shutdownOnce.exchange(true)) return;

        s_exportAbort.store(true);
        g_running = false;

        // [退出崩溃修复] 等待线程真正结束，而不是只等函数体末尾的 g_ioDone.release()：
        // 旧实现 detach 后仅靠信号量，线程仍需经过 CRT 收尾，且无句柄可等待，
        // DLL 卸载 / 静态析构阶段线程入口代码可能已失效。
        if (g_ioThread) {
            if (g_ioThread->joinable()) g_ioThread->join();
            // 故意不 delete：退出阶段不再调用跨 DLL allocator 的 operator delete
            g_ioThread = nullptr;
        }

        std::thread* exportThread = nullptr;
        {
            std::lock_guard<std::mutex> lk(s_exportThreadMutex);
            exportThread = s_exportThread;
            s_exportThread = nullptr;
        }
        if (exportThread && WaitForSingleObject(exportThread->native_handle(), 3000) == WAIT_OBJECT_0) {
            if (exportThread->joinable()) exportThread->join();
        }

        // [持久化] 游戏关闭时保存所有脏区域 (含下界/末地), 避免退出时数据丢失
        if (!g_cacheDir.empty() && !s_cacheLockedByAnotherProcess.load()) {
            for (auto& pair : g_loadedRegions) {
                if (pair.second && pair.second->dirty) {
                    int rx, rz; DecodeRegionHash(pair.first, rx, rz);
                    std::string dir = pair.second->saveDir.empty() ? (g_cacheDir + GetRegionSubdir(IsCaveHash(pair.first))) : pair.second->saveDir;
                    int regDim = pair.second->dimId >= 0 ? pair.second->dimId : s_currentLoadedDimId;
                    bool safeToSave = true;
                    if (regDim == 0) {
                        if (dir.find("dim_1") != std::string::npos || dir.find("dim_2") != std::string::npos) safeToSave = false;
                    } else if (regDim == 1) {
                        if (dir.find("dim_0") != std::string::npos || dir.find("dim_2") != std::string::npos) safeToSave = false;
                    } else if (regDim == 2) {
                        if (dir.find("dim_0") != std::string::npos || dir.find("dim_1") != std::string::npos) safeToSave = false;
                    }
                    if (safeToSave && !dir.empty()) {
                        std::string filePath = dir + "region_" + std::to_string(rx) + "_" + std::to_string(rz) + ".bin";
                        WriteRegionFileAtomic(filePath, *pair.second);
                    }
                }
            }
        }

        // [退出崩溃修复] 不再集中 delete RegionData / clear 全局容器：
        // 这些对象由 LeviLamina allocator 分配，在 LdrShutdownProcess 阶段批量释放
        // 会与 MallocRedirect 半拆卸的堆交互，破坏后续 RtlFreeHeap 所需的堆块链表。
        // 进程终止时由操作系统统一回收。
        ReleaseCacheLock();
    }

    bool IsChunkLocked(int chunkX, int chunkZ, bool isCave) {
        std::lock_guard<std::mutex> lock(g_cacheMutex);
        if (g_cacheDir.empty()) return false;
        int worldX = chunkX << 4;
        int worldZ = chunkZ << 4;
        int rx = (worldX < 0 ? (worldX + 1) / REGION_SIZE - 1 : worldX / REGION_SIZE);
        int rz = (worldZ < 0 ? (worldZ + 1) / REGION_SIZE - 1 : worldZ / REGION_SIZE);
        uint64_t hash = GetRegionHash(rx, rz, isCave);
        auto it = g_loadedRegions.find(hash);
        if (it == g_loadedRegions.end() || it->second == nullptr) return false;
        RegionData* reg = it->second;
        int localCx = (worldX - rx * REGION_SIZE) >> 4;
        int localCz = (worldZ - rz * REGION_SIZE) >> 4;
        if (!reg->IsChunkRendered(localCx, localCz)) return false;

        // 保底防黑块：主世界/下界地表若区块内仍存在未渲染透明/黑像素，绝不视为已锁定
        if (!isCave && reg->dimId != 2) {
            int baseX = localCx << 4;
            int baseZ = localCz << 4;
            for (int lz = 0; lz < 16; ++lz) {
                int row = (baseZ + lz) * REGION_SIZE + baseX;
                for (int lx = 0; lx < 16; ++lx) {
                    if (reg->colors[(row + lx) * 4 + 3] < 10) {
                        reg->SetChunkRendered(localCx, localCz, false);
                        return false;
                    }
                }
            }
        }
        return true;
    }

    void UnlockAllLoadedChunks() {
        std::lock_guard<std::mutex> lock(g_cacheMutex);
        for (auto& pair : g_loadedRegions) {
            if (pair.second != nullptr) {
                std::fill(std::begin(pair.second->renderedChunks), std::end(pair.second->renderedChunks), 0ULL);
                pair.second->dirty = true;
            }
        }
    }

    void UnlockChunksNearBlock(int worldX, int worldZ) {
        std::lock_guard<std::mutex> lock(g_cacheMutex);
        if (g_cacheDir.empty()) return;
        int minCx = (worldX - 2) >> 4;
        int maxCx = (worldX + 2) >> 4;
        int minCz = (worldZ - 2) >> 4;
        int maxCz = (worldZ + 2) >> 4;
        for (int isCaveIdx = 0; isCaveIdx < 2; ++isCaveIdx) {
            bool isCave = (isCaveIdx != 0);
            for (int cz = minCz; cz <= maxCz; ++cz) {
                for (int cx = minCx; cx <= maxCx; ++cx) {
                    int wx = cx << 4;
                    int wz = cz << 4;
                    int rx = (wx < 0 ? (wx + 1) / REGION_SIZE - 1 : wx / REGION_SIZE);
                    int rz = (wz < 0 ? (wz + 1) / REGION_SIZE - 1 : wz / REGION_SIZE);
                    uint64_t hash = GetRegionHash(rx, rz, isCave);
                    auto it = g_loadedRegions.find(hash);
                    if (it != g_loadedRegions.end() && it->second != nullptr) {
                        int localCx = (wx - rx * REGION_SIZE) >> 4;
                        int localCz = (wz - rz * REGION_SIZE) >> 4;
                        if (it->second->IsChunkRendered(localCx, localCz)) {
                            it->second->SetChunkRendered(localCx, localCz, false);
                            it->second->dirty = true;
                        }
                    }
                }
            }
        }
    }

    void UpdateFromScan(int targetDim, int centerX, int centerZ, mce::Color scanColors[MAP_DATA_SIZE][MAP_DATA_SIZE], float scanHeights[MAP_DATA_SIZE][MAP_DATA_SIZE], bool isCave, uint8_t (*scanLights)[MAP_DATA_SIZE], const std::vector<uint64_t>* completedChunks) {
        if (!MapRenderState::g_loadNewChunks && !MapRenderState::g_updateChunks) return;
        std::lock_guard<std::mutex> lock(g_cacheMutex);
        if (g_cacheDir.empty()) return; // 未进世界前禁止写入
        // [严格维度防护] 拒绝写入不属于当前加载维度或玩家物理维度的扫描数据，彻底阻断跨维度污染
        if (targetDim != s_currentLoadedDimId || targetDim != MapRenderState::currentDimensionId) return;
        if (s_currentLoadedDimId != MapRenderState::currentDimensionId) return;
        if (s_currentLoadedMapId != MultiworldManager::GetActiveMapId()) return;
        std::string expectedDimStr = "dim_" + std::to_string(targetDim);
        if (g_cacheDir.find(expectedDimStr) == std::string::npos) return;
        int startX = centerX - MAP_DATA_RADIUS; int startZ = centerZ - MAP_DATA_RADIUS;
        int maxWriteDist = (MapRenderState::g_mapWritingDistance > 0)
            ? std::min(MAP_DATA_RADIUS, MapRenderState::g_mapWritingDistance * 16)
            : MAP_DATA_RADIUS;

        std::string dir = g_cacheDir + GetRegionSubdir(isCave);

        // 缓存最近访问的区域指针与哈希，利用空间局部性消除每像素哈希表检索
        uint64_t lastHash = (uint64_t)-1;
        RegionData* currentRegion = nullptr;

        // 收集本次扫描触碰到的所有区域（513x513 扫描至多触及 4~9 个区域）
        struct TouchedReg {
            int rx;
            int rz;
            uint64_t hash;
            RegionData* reg;
        };
        TouchedReg touchedRegs[16];
        int touchedCount = 0;

        for (int z = 0; z < MAP_DATA_SIZE; z++) {
            int dz = z - MAP_DATA_RADIUS;
            if (std::abs(dz) > maxWriteDist) continue;
            for (int x = 0; x < MAP_DATA_SIZE; x++) {
                int dx = x - MAP_DATA_RADIUS;
                if (std::abs(dx) > maxWriteDist) continue;

                mce::Color c = scanColors[x][z];
                if (c.a <= 0.01f) continue;

                int worldX = startX + x; int worldZ = startZ + z;
                int rx = (worldX < 0 ? (worldX + 1) / REGION_SIZE - 1 : worldX / REGION_SIZE);
                int rz = (worldZ < 0 ? (worldZ + 1) / REGION_SIZE - 1 : worldZ / REGION_SIZE);
                uint64_t hash = GetRegionHash(rx, rz, isCave);

                if (hash != lastHash) {
                    lastHash = hash;
                    auto it = g_loadedRegions.find(hash);
                    if (it == g_loadedRegions.end() || it->second == nullptr) {
                        RegionData* newRegion = new RegionData();
                        newRegion->dimId = targetDim;
                        newRegion->saveDir = dir;
                        std::string filePath = dir + "region_" + std::to_string(rx) + "_" + std::to_string(rz) + ".bin";
                        LoadRegionFromFile(filePath, *newRegion, isCave);
                        newRegion->textureDirty = true;
                        g_loadedRegions[hash] = newRegion;
                        s_existingRegionFiles.insert(hash);
                        s_dirtyTextureHashes.insert(hash);
                        currentRegion = newRegion;
                    } else {
                        currentRegion = it->second;
                    }
                    if (currentRegion) {
                        currentRegion->dimId = targetDim;
                        if (currentRegion->saveDir.empty()) {
                            currentRegion->saveDir = dir;
                        }
                        // 登记到 touchedRegs 数组
                        bool found = false;
                        for (int i = 0; i < touchedCount; ++i) {
                            if (touchedRegs[i].hash == hash) {
                                found = true;
                                break;
                            }
                        }
                        if (!found && touchedCount < 16) {
                            touchedRegs[touchedCount++] = { rx, rz, hash, currentRegion };
                        }
                    }
                }

                RegionData* region = currentRegion;
                if (!region) continue;

                int localX = worldX - (rx * REGION_SIZE); int localZ = worldZ - (rz * REGION_SIZE);
                // 已准确渲染并锁定的区块禁止被重复扫描覆盖，除非玩家操作使其解锁
                if (region->IsChunkRendered(localX >> 4, localZ >> 4)) continue;

                float currentY = scanHeights[x][z];
                int index = (localZ * REGION_SIZE + localX) * 4;

                // [地图写入控制开关] 缓存级二次校验 Load New Chunks / Update Chunks
                bool wasExplored = (region->colors[index + 3] >= 10);
                if (!wasExplored && !MapRenderState::g_loadNewChunks) continue;
                if (wasExplored && !MapRenderState::g_updateChunks) continue;

                // 核心修复：region->colors 严格存储无阴影的基础原始颜色，杜绝保存与重载过程中的光影衰减循环
                region->colors[index + 0] = (uint8_t)(std::clamp(c.r, 0.0f, 1.0f) * 255.0f);
                region->colors[index + 1] = (uint8_t)(std::clamp(c.g, 0.0f, 1.0f) * 255.0f);
                region->colors[index + 2] = (uint8_t)(std::clamp(c.b, 0.0f, 1.0f) * 255.0f);
                region->colors[index + 3] = (uint8_t)(std::clamp(c.a, 0.0f, 1.0f) * 255.0f);

                // [地表Y与光照缓存] 记录此列的地表高度与打包光照
                int heightIndex = localZ * REGION_SIZE + localX;
                region->heights[heightIndex] = (int16_t)std::clamp(currentY, -64.0f, 320.0f);
                if (scanLights) {
                    region->lightLevels[heightIndex] = scanLights[x][z];
                }
            }
        }

        // 标记本次扫描完整、无错完成的区块为已锁定，后续到达不再重复刷新（除非玩家操作变动）
        if (completedChunks && !completedChunks->empty()) {
            for (uint64_t chunkKey : *completedChunks) {
                int32_t chunkX = (int32_t)(uint32_t)(chunkKey >> 32);
                int32_t chunkZ = (int32_t)(uint32_t)(chunkKey & 0xFFFFFFFFu);
                int worldX = (int)chunkX << 4;
                int worldZ = (int)chunkZ << 4;
                int rx = (worldX < 0 ? (worldX + 1) / REGION_SIZE - 1 : worldX / REGION_SIZE);
                int rz = (worldZ < 0 ? (worldZ + 1) / REGION_SIZE - 1 : worldZ / REGION_SIZE);
                uint64_t hash = GetRegionHash(rx, rz, isCave);
                RegionData* region = nullptr;
                auto it = g_loadedRegions.find(hash);
                if (it == g_loadedRegions.end() || it->second == nullptr) {
                    RegionData* newRegion = new RegionData();
                    newRegion->dimId = targetDim;
                    newRegion->saveDir = dir;
                    std::string filePath = dir + "region_" + std::to_string(rx) + "_" + std::to_string(rz) + ".bin";
                    LoadRegionFromFile(filePath, *newRegion, isCave);
                    newRegion->textureDirty = true;
                    g_loadedRegions[hash] = newRegion;
                    s_existingRegionFiles.insert(hash);
                    s_dirtyTextureHashes.insert(hash);
                    region = newRegion;
                } else {
                    region = it->second;
                }
                if (region) {
                    int localCx = (worldX - rx * REGION_SIZE) >> 4;
                    int localCz = (worldZ - rz * REGION_SIZE) >> 4;
                    if (!region->IsChunkRendered(localCx, localCz)) {
                        region->SetChunkRendered(localCx, localCz, true);
                        region->dirty = true;
                    }
                }
            }
        }

        // 统一更新所触碰区域的脏标记、纹理脏标记与金字塔层级（从 26 万次像素级调用优化为 4~9 次区域级调用）
        for (int i = 0; i < touchedCount; ++i) {
            RegionData* reg = touchedRegs[i].reg;
            if (reg) {
                reg->dirty = true;
                reg->textureDirty = true;
                reg->lastAccessTick = g_accessTickCounter.fetch_add(1, std::memory_order_relaxed);
            }
            s_existingRegionFiles.insert(touchedRegs[i].hash);
            s_dirtyTextureHashes.insert(touchedRegs[i].hash);
            MarkBranchPyramidDirtyForRegionUnlocked(touchedRegs[i].rx, touchedRegs[i].rz, isCave);
        }
        MapRenderState::g_spatialCacheGen.fetch_add(1, std::memory_order_relaxed);
    }

    // ==========================================
    // [动态光影核心] 准备 GPU 纹理或 PNG 导出时即时计算 3D 浮雕、高低深度光影与昼夜方块光照，
    // 杜绝将光影烘焙入磁盘与内存缓存导致的递归衰减黑化问题
    // ==========================================
    static void ShadeRegionBuffer(const RegionData* region, uint8_t* outBuffer, int rx, int rz, bool isCave, bool forceNighttime = false) {
        if (!region || !outBuffer) return;

        const RegionData* northRegion = nullptr;
        const RegionData* westRegion = nullptr;
        const RegionData* northWestRegion = nullptr;

        auto itN = g_loadedRegions.find(GetRegionHash(rx, rz - 1, isCave));
        if (itN != g_loadedRegions.end()) northRegion = itN->second;

        auto itW = g_loadedRegions.find(GetRegionHash(rx - 1, rz, isCave));
        if (itW != g_loadedRegions.end()) westRegion = itW->second;

        auto itNW = g_loadedRegions.find(GetRegionHash(rx - 1, rz - 1, isCave));
        if (itNW != g_loadedRegions.end()) northWestRegion = itNW->second;

        int slopeMode = MapRenderState::terrainSlopes;
        bool depth = MapRenderState::terrainDepth;
        int regDim = (region->dimId >= 0) ? region->dimId : s_currentLoadedDimId;
        bool enableLighting = MapRenderState::mapLighting;
        float skyBright = MapRenderState::ComputeSkyLightBrightness(MapRenderState::g_gameTimeTicks.load(), regDim, forceNighttime);
        int layerMode = std::clamp(MapRenderState::bigMapLayerMode, 0, 2);
        int topoMaxY = std::clamp(MapRenderState::topoMaxHeight, 64, 320);

        auto getBiomeColor = [](const std::string& rawName, float& outR, float& outG, float& outB) {
            if (rawName.empty() || rawName == "unknown" || rawName == "minecraft:unknown") {
                outR = 0.45f; outG = 0.45f; outB = 0.48f; return;
            }
            if (rawName.find("deep_ocean") != std::string::npos || rawName.find("deep_cold_ocean") != std::string::npos) { outR = 0.08f; outG = 0.16f; outB = 0.48f; return; }
            if (rawName.find("frozen_ocean") != std::string::npos) { outR = 0.45f; outG = 0.62f; outB = 0.85f; return; }
            if (rawName.find("warm_ocean") != std::string::npos) { outR = 0.18f; outG = 0.72f; outB = 0.78f; return; }
            if (rawName.find("ocean") != std::string::npos) { outR = 0.12f; outG = 0.28f; outB = 0.72f; return; }
            if (rawName.find("river") != std::string::npos) { outR = 0.18f; outG = 0.42f; outB = 0.82f; return; }
            if (rawName.find("cherry") != std::string::npos) { outR = 0.96f; outG = 0.68f; outB = 0.82f; return; }
            if (rawName.find("plains") != std::string::npos || rawName.find("meadow") != std::string::npos) { outR = 0.55f; outG = 0.76f; outB = 0.35f; return; }
            if (rawName.find("forest") != std::string::npos || rawName.find("taiga") != std::string::npos) { outR = 0.20f; outG = 0.52f; outB = 0.22f; return; }
            if (rawName.find("jungle") != std::string::npos) { outR = 0.16f; outG = 0.68f; outB = 0.18f; return; }
            if (rawName.find("swamp") != std::string::npos || rawName.find("mangrove") != std::string::npos) { outR = 0.26f; outG = 0.42f; outB = 0.28f; return; }
            if (rawName.find("desert") != std::string::npos || rawName.find("beach") != std::string::npos) { outR = 0.92f; outG = 0.82f; outB = 0.48f; return; }
            if (rawName.find("badlands") != std::string::npos || rawName.find("mesa") != std::string::npos) { outR = 0.82f; outG = 0.44f; outB = 0.22f; return; }
            if (rawName.find("savanna") != std::string::npos) { outR = 0.74f; outG = 0.68f; outB = 0.32f; return; }
            if (rawName.find("snow") != std::string::npos || rawName.find("ice") != std::string::npos || rawName.find("frozen") != std::string::npos) { outR = 0.86f; outG = 0.92f; outB = 0.98f; return; }
            if (rawName.find("peaks") != std::string::npos || rawName.find("mountain") != std::string::npos || rawName.find("hills") != std::string::npos) { outR = 0.52f; outG = 0.54f; outB = 0.58f; return; }
            if (rawName.find("mushroom") != std::string::npos) { outR = 0.72f; outG = 0.28f; outB = 0.78f; return; }
            if (rawName.find("nether_wastes") != std::string::npos) { outR = 0.62f; outG = 0.20f; outB = 0.16f; return; }
            if (rawName.find("crimson") != std::string::npos) { outR = 0.78f; outG = 0.16f; outB = 0.24f; return; }
            if (rawName.find("warped") != std::string::npos) { outR = 0.16f; outG = 0.66f; outB = 0.62f; return; }
            if (rawName.find("soul") != std::string::npos) { outR = 0.36f; outG = 0.28f; outB = 0.22f; return; }
            if (rawName.find("basalt") != std::string::npos) { outR = 0.32f; outG = 0.32f; outB = 0.36f; return; }
            uint32_t h = 2166136261u;
            for (unsigned char c : rawName) { h ^= c; h *= 16777619u; }
            outR = 0.25f + ((h & 0xFF) / 255.0f) * 0.60f;
            outG = 0.25f + (((h >> 8) & 0xFF) / 255.0f) * 0.60f;
            outB = 0.25f + (((h >> 16) & 0xFF) / 255.0f) * 0.60f;
        };

        auto getTopoColor = [&](float y, float& outR, float& outG, float& outB) {
            if (y < 63.0f) {
                float t = std::clamp((y + 64.0f) / 127.0f, 0.0f, 1.0f);
                outR = 0.08f + t * 0.14f; outG = 0.20f + t * 0.32f; outB = 0.48f + t * 0.38f;
            } else {
                float span = std::max(16.0f, (float)topoMaxY - 63.0f);
                float t = std::clamp((y - 63.0f) / span, 0.0f, 1.0f);
                if (t < 0.25f) {
                    float k = t / 0.25f;
                    outR = 0.26f + k * 0.24f; outG = 0.66f + k * 0.10f; outB = 0.28f - k * 0.06f;
                } else if (t < 0.55f) {
                    float k = (t - 0.25f) / 0.30f;
                    outR = 0.50f + k * 0.34f; outG = 0.76f - k * 0.14f; outB = 0.22f + k * 0.06f;
                } else if (t < 0.82f) {
                    float k = (t - 0.55f) / 0.27f;
                    outR = 0.84f - k * 0.32f; outG = 0.62f - k * 0.18f; outB = 0.28f + k * 0.16f;
                } else {
                    float k = (t - 0.82f) / 0.18f;
                    outR = 0.52f + k * 0.44f; outG = 0.44f + k * 0.52f; outB = 0.44f + k * 0.52f;
                }
            }
        };

        auto shadePixel = [&](int x, int z, float northY, float westY, float northWestY) {
            int idx = (z * REGION_SIZE + x) * 4;
            uint8_t a = region->colors[idx + 3];
            if (a < 10) {
                outBuffer[idx + 0] = 0;
                outBuffer[idx + 1] = 0;
                outBuffer[idx + 2] = 0;
                outBuffer[idx + 3] = 0;
                return;
            }

            int hIdx = z * REGION_SIZE + x;
            int16_t h = region->heights[hIdx];
            float currentY = (h != HEIGHT_UNKNOWN) ? (float)h : 64.0f;

            if (layerMode == 1) {
                float fr = 0.0f, fg = 0.0f, fb = 0.0f;
                getTopoColor(currentY, fr, fg, fb);
                int band = (int)std::floor(currentY / 8.0f);
                if (band != (int)std::floor(northY / 8.0f) || band != (int)std::floor(westY / 8.0f)) {
                    fr *= 0.62f; fg *= 0.62f; fb *= 0.62f;
                } else if ((int)std::floor(currentY) != (int)std::floor(northY) || (int)std::floor(currentY) != (int)std::floor(westY)) {
                    fr *= 0.88f; fg *= 0.88f; fb *= 0.88f;
                }
                outBuffer[idx + 0] = (uint8_t)(std::clamp(fr, 0.0f, 1.0f) * 255.0f);
                outBuffer[idx + 1] = (uint8_t)(std::clamp(fg, 0.0f, 1.0f) * 255.0f);
                outBuffer[idx + 2] = (uint8_t)(std::clamp(fb, 0.0f, 1.0f) * 255.0f);
                outBuffer[idx + 3] = a;
                return;
            }
            if (layerMode == 2) {
                int bcx = x / BIOME_CELL_SIZE;
                int bcz = z / BIOME_CELL_SIZE;
                uint8_t bi = region->biomeCells[bcz * BIOME_CELLS_PER_REGION + bcx];
                std::string bName = (bi != BIOME_INDEX_UNKNOWN && bi < region->biomeTable.size()) ? region->biomeTable[bi] : "";
                float fr = 0.0f, fg = 0.0f, fb = 0.0f;
                getBiomeColor(bName, fr, fg, fb);
                if (x > 0 && region->biomeCells[bcz * BIOME_CELLS_PER_REGION + ((x - 1) / BIOME_CELL_SIZE)] != bi) {
                    fr *= 0.65f; fg *= 0.65f; fb *= 0.65f;
                } else if (z > 0 && region->biomeCells[((z - 1) / BIOME_CELL_SIZE) * BIOME_CELLS_PER_REGION + bcx] != bi) {
                    fr *= 0.65f; fg *= 0.65f; fb *= 0.65f;
                }
                outBuffer[idx + 0] = (uint8_t)(std::clamp(fr, 0.0f, 1.0f) * 255.0f);
                outBuffer[idx + 1] = (uint8_t)(std::clamp(fg, 0.0f, 1.0f) * 255.0f);
                outBuffer[idx + 2] = (uint8_t)(std::clamp(fb, 0.0f, 1.0f) * 255.0f);
                outBuffer[idx + 3] = a;
                return;
            }

            if (std::abs(currentY - northY) >= 64.0f) northY = currentY;
            if (std::abs(currentY - westY) >= 64.0f) westY = currentY;
            if (std::abs(currentY - northWestY) >= 64.0f) northWestY = currentY;

            float shade = MapRenderState::ComputeTerrainShading(
                currentY, northY, westY, northWestY,
                slopeMode, depth, isCave,
                region->lightLevels[hIdx]
            );

            float fr = (region->colors[idx + 0] / 255.0f) * shade;
            float fg = (region->colors[idx + 1] / 255.0f) * shade;
            float fb = (region->colors[idx + 2] / 255.0f) * shade;

            MapRenderState::ApplyMapLightingPrecomputed(
                fr, fg, fb,
                region->lightLevels[hIdx],
                isCave,
                regDim,
                enableLighting,
                skyBright
            );
            MapRenderState::ApplyLightOverlay(fr, fg, fb, region->lightLevels[hIdx]);

            outBuffer[idx + 0] = (uint8_t)(std::clamp(fr, 0.0f, 1.0f) * 255.0f);
            outBuffer[idx + 1] = (uint8_t)(std::clamp(fg, 0.0f, 1.0f) * 255.0f);
            outBuffer[idx + 2] = (uint8_t)(std::clamp(fb, 0.0f, 1.0f) * 255.0f);
            outBuffer[idx + 3] = a;
        };

        // 1. 特殊处理边缘点 (0, 0)
        {
            float curY = (region->heights[0] != HEIGHT_UNKNOWN) ? (float)region->heights[0] : 64.0f;
            float nY = curY, wY = curY, nwY = curY;
            if (northRegion && northRegion->colors[(REGION_SIZE - 1) * REGION_SIZE * 4 + 3] >= 10 && northRegion->heights[(REGION_SIZE - 1) * REGION_SIZE] != HEIGHT_UNKNOWN)
                nY = (float)northRegion->heights[(REGION_SIZE - 1) * REGION_SIZE];
            if (westRegion && westRegion->colors[(REGION_SIZE - 1) * 4 + 3] >= 10 && westRegion->heights[REGION_SIZE - 1] != HEIGHT_UNKNOWN)
                wY = (float)westRegion->heights[REGION_SIZE - 1];
            if (northWestRegion && northWestRegion->colors[(REGION_SIZE * REGION_SIZE - 1) * 4 + 3] >= 10 && northWestRegion->heights[REGION_SIZE * REGION_SIZE - 1] != HEIGHT_UNKNOWN)
                nwY = (float)northWestRegion->heights[REGION_SIZE * REGION_SIZE - 1];
            shadePixel(0, 0, nY, wY, nwY);
        }

        // 2. 特殊处理顶行 z = 0 (x = 1..255)
        for (int x = 1; x < REGION_SIZE; ++x) {
            float curY = (region->heights[x] != HEIGHT_UNKNOWN) ? (float)region->heights[x] : 64.0f;
            float nY = curY, wY = curY, nwY = curY;
            if (northRegion && northRegion->colors[((REGION_SIZE - 1) * REGION_SIZE + x) * 4 + 3] >= 10 && northRegion->heights[(REGION_SIZE - 1) * REGION_SIZE + x] != HEIGHT_UNKNOWN)
                nY = (float)northRegion->heights[(REGION_SIZE - 1) * REGION_SIZE + x];
            int wIdx = x - 1;
            if (region->colors[wIdx * 4 + 3] >= 10 && region->heights[wIdx] != HEIGHT_UNKNOWN)
                wY = (float)region->heights[wIdx];
            if (northRegion && northRegion->colors[((REGION_SIZE - 1) * REGION_SIZE + (x - 1)) * 4 + 3] >= 10 && northRegion->heights[(REGION_SIZE - 1) * REGION_SIZE + (x - 1)] != HEIGHT_UNKNOWN)
                nwY = (float)northRegion->heights[(REGION_SIZE - 1) * REGION_SIZE + (x - 1)];
            shadePixel(x, 0, nY, wY, nwY);
        }

        // 3. 特殊处理左列 x = 0 (z = 1..255)
        for (int z = 1; z < REGION_SIZE; ++z) {
            int hIdx = z * REGION_SIZE;
            float curY = (region->heights[hIdx] != HEIGHT_UNKNOWN) ? (float)region->heights[hIdx] : 64.0f;
            float nY = curY, wY = curY, nwY = curY;
            int nIdx = (z - 1) * REGION_SIZE;
            if (region->colors[nIdx * 4 + 3] >= 10 && region->heights[nIdx] != HEIGHT_UNKNOWN)
                nY = (float)region->heights[nIdx];
            if (westRegion && westRegion->colors[(z * REGION_SIZE + (REGION_SIZE - 1)) * 4 + 3] >= 10 && westRegion->heights[z * REGION_SIZE + (REGION_SIZE - 1)] != HEIGHT_UNKNOWN)
                wY = (float)westRegion->heights[z * REGION_SIZE + (REGION_SIZE - 1)];
            if (westRegion && westRegion->colors[((z - 1) * REGION_SIZE + (REGION_SIZE - 1)) * 4 + 3] >= 10 && westRegion->heights[(z - 1) * REGION_SIZE + (REGION_SIZE - 1)] != HEIGHT_UNKNOWN)
                nwY = (float)westRegion->heights[(z - 1) * REGION_SIZE + (REGION_SIZE - 1)];
            shadePixel(0, z, nY, wY, nwY);
        }

        // 4. 极速内部直出循环 (z = 1..255, x = 1..255，占 99.2% 的像素)：
        // 彻底消灭边缘跨区域查找与复杂分支判断，全内存连续寻址向量化
        for (int z = 1; z < REGION_SIZE; ++z) {
            int prevRow = (z - 1) * REGION_SIZE;
            int curRow = z * REGION_SIZE;
            for (int x = 1; x < REGION_SIZE; ++x) {
                int idx = (curRow + x) * 4;
                uint8_t a = region->colors[idx + 3];
                if (a < 10) {
                    outBuffer[idx + 0] = 0;
                    outBuffer[idx + 1] = 0;
                    outBuffer[idx + 2] = 0;
                    outBuffer[idx + 3] = 0;
                    continue;
                }

                int hIdx = curRow + x;
                int16_t h = region->heights[hIdx];
                float currentY = (h != HEIGHT_UNKNOWN) ? (float)h : 64.0f;

                int nIdx = prevRow + x;
                int wIdx = curRow + (x - 1);
                int nwIdx = prevRow + (x - 1);

                float northY = (region->colors[nIdx * 4 + 3] >= 10 && region->heights[nIdx] != HEIGHT_UNKNOWN) ? (float)region->heights[nIdx] : currentY;
                float westY = (region->colors[wIdx * 4 + 3] >= 10 && region->heights[wIdx] != HEIGHT_UNKNOWN) ? (float)region->heights[wIdx] : currentY;
                float northWestY = (region->colors[nwIdx * 4 + 3] >= 10 && region->heights[nwIdx] != HEIGHT_UNKNOWN) ? (float)region->heights[nwIdx] : currentY;

                if (std::abs(currentY - northY) >= 64.0f) northY = currentY;
                if (std::abs(currentY - westY) >= 64.0f) westY = currentY;
                if (std::abs(currentY - northWestY) >= 64.0f) northWestY = currentY;

                if (layerMode == 1) {
                    float fr = 0.0f, fg = 0.0f, fb = 0.0f;
                    getTopoColor(currentY, fr, fg, fb);
                    int band = (int)std::floor(currentY / 8.0f);
                    if (band != (int)std::floor(northY / 8.0f) || band != (int)std::floor(westY / 8.0f)) {
                        fr *= 0.62f; fg *= 0.62f; fb *= 0.62f;
                    } else if ((int)std::floor(currentY) != (int)std::floor(northY) || (int)std::floor(currentY) != (int)std::floor(westY)) {
                        fr *= 0.88f; fg *= 0.88f; fb *= 0.88f;
                    }
                    outBuffer[idx + 0] = (uint8_t)(std::clamp(fr, 0.0f, 1.0f) * 255.0f);
                    outBuffer[idx + 1] = (uint8_t)(std::clamp(fg, 0.0f, 1.0f) * 255.0f);
                    outBuffer[idx + 2] = (uint8_t)(std::clamp(fb, 0.0f, 1.0f) * 255.0f);
                    outBuffer[idx + 3] = a;
                    continue;
                }
                if (layerMode == 2) {
                    int bcx = x / BIOME_CELL_SIZE;
                    int bcz = z / BIOME_CELL_SIZE;
                    uint8_t bi = region->biomeCells[bcz * BIOME_CELLS_PER_REGION + bcx];
                    std::string bName = (bi != BIOME_INDEX_UNKNOWN && bi < region->biomeTable.size()) ? region->biomeTable[bi] : "";
                    float fr = 0.0f, fg = 0.0f, fb = 0.0f;
                    getBiomeColor(bName, fr, fg, fb);
                    if (region->biomeCells[bcz * BIOME_CELLS_PER_REGION + ((x - 1) / BIOME_CELL_SIZE)] != bi ||
                        region->biomeCells[((z - 1) / BIOME_CELL_SIZE) * BIOME_CELLS_PER_REGION + bcx] != bi) {
                        fr *= 0.65f; fg *= 0.65f; fb *= 0.65f;
                    }
                    outBuffer[idx + 0] = (uint8_t)(std::clamp(fr, 0.0f, 1.0f) * 255.0f);
                    outBuffer[idx + 1] = (uint8_t)(std::clamp(fg, 0.0f, 1.0f) * 255.0f);
                    outBuffer[idx + 2] = (uint8_t)(std::clamp(fb, 0.0f, 1.0f) * 255.0f);
                    outBuffer[idx + 3] = a;
                    continue;
                }

                float shade = MapRenderState::ComputeTerrainShading(
                    currentY, northY, westY, northWestY,
                    slopeMode, depth, isCave,
                    region->lightLevels[hIdx]
                );

                float fr = (region->colors[idx + 0] / 255.0f) * shade;
                float fg = (region->colors[idx + 1] / 255.0f) * shade;
                float fb = (region->colors[idx + 2] / 255.0f) * shade;

                MapRenderState::ApplyMapLightingPrecomputed(
                    fr, fg, fb,
                    region->lightLevels[hIdx],
                    isCave,
                    regDim,
                    enableLighting,
                    skyBright
                );
                MapRenderState::ApplyLightOverlay(fr, fg, fb, region->lightLevels[hIdx]);

                outBuffer[idx + 0] = (uint8_t)(std::clamp(fr, 0.0f, 1.0f) * 255.0f);
                outBuffer[idx + 1] = (uint8_t)(std::clamp(fg, 0.0f, 1.0f) * 255.0f);
                outBuffer[idx + 2] = (uint8_t)(std::clamp(fb, 0.0f, 1.0f) * 255.0f);
                outBuffer[idx + 3] = a;
            }
        }
    }

    bool FetchRegionTextureData(uint64_t hash, uint8_t* outBuffer, bool forceCopy) {
        std::unique_lock<std::mutex> lock(g_cacheMutex, std::try_to_lock);
        if (!lock.owns_lock()) return false;
        auto it = g_loadedRegions.find(hash);
        if (it == g_loadedRegions.end()) {
            if (s_existingRegionFiles.contains(hash)) {
                if (g_loadQueue.size() < 256) {
                    g_loadedRegions[hash] = nullptr;
                    g_loadQueue.push_back(hash);
                }
            }
            return false;
        } else {
            RegionData* region = it->second;
            if (region) {
                region->lastAccessTick = g_accessTickCounter.fetch_add(1, std::memory_order_relaxed);
                if (forceCopy || region->textureDirty) {
                    int rx, rz;
                    DecodeRegionHash(hash, rx, rz);
                    bool isCave = IsCaveHash(hash);
                    ShadeRegionBuffer(region, outBuffer, rx, rz, isCave, false);
                    region->textureDirty = false;
                    s_dirtyTextureHashes.erase(hash);
                    return true;
                } else {
                    s_dirtyTextureHashes.erase(hash);
                }
            }
        }
        return false;
    }

    void MarkBranchPyramidDirtyForRegion(int rx, int rz, bool isCave) {
        std::lock_guard<std::mutex> lock(g_cacheMutex);
        MarkBranchPyramidDirtyForRegionUnlocked(rx, rz, isCave);
    }

    bool IsBranchPyramidDirty(uint64_t branchHash) {
        std::unique_lock<std::mutex> lock(g_cacheMutex, std::try_to_lock);
        if (!lock.owns_lock()) return false;
        auto it = s_branchDirtyMap.find(branchHash);
        if (it == s_branchDirtyMap.end()) return true;
        return it->second;
    }

    uint32_t GetBranchDirtyVersion() {
        return s_branchDirtyVersion.load(std::memory_order_relaxed);
    }

    void GetDirtyBranchSet(std::unordered_set<uint64_t>& outSet, uint32_t& outVersion) {
        std::unique_lock<std::mutex> lock(g_cacheMutex, std::try_to_lock);
        if (!lock.owns_lock()) return;
        outSet.clear();
        for (const auto& pair : s_branchDirtyMap) {
            if (pair.second) {
                outSet.insert(pair.first);
            }
        }
        outVersion = s_branchDirtyVersion.load(std::memory_order_relaxed);
    }

    bool FetchBranchPyramidTextureData(uint64_t branchHash, uint8_t* outBuffer, bool forceCopy) {
        if (!outBuffer) return false;
        int level = 1, brx = 0, brz = 0;
        bool isCave = false;
        DecodeBranchHash(branchHash, level, brx, brz, isCave);
        if (level < 1 || level > 2) return false;

        int span = (1 << level); // Level 1 -> 2x2, Level 2 -> 4x4
        int subTileSize = REGION_SIZE / span; // 128 or 64

        // 无论何种情况，首先无条件清零输出缓冲区！彻底杜绝静态缓冲区残留污染导致的地图块重复/叠影 Bug！
        std::memset(outBuffer, 0, REGION_SIZE * REGION_SIZE * 4);

        std::unique_lock<std::mutex> lock(g_cacheMutex, std::try_to_lock);
        if (!lock.owns_lock()) return false;
        bool branchDirty = true;
        auto dirtyIt = s_branchDirtyMap.find(branchHash);
        if (dirtyIt != s_branchDirtyMap.end()) {
            branchDirty = dirtyIt->second;
        }

        if (!forceCopy && !branchDirty) {
            return false;
        }

        // 检查所有子叶子区域：
        // 统计该分支在磁盘上真实存在的文件总数，以及当前内存中已完成加载的就绪数量
        int existingCount = 0;
        int loadedCount = 0;
        RegionData* childPtrs[16] = {nullptr};

        for (int dz = 0; dz < span; ++dz) {
            for (int dx = 0; dx < span; ++dx) {
                int rx = brx * span + dx;
                int rz = brz * span + dz;
                uint64_t childHash = GetRegionHash(rx, rz, isCave);
                if (s_existingRegionFiles.contains(childHash)) {
                    existingCount++;
                    auto it = g_loadedRegions.find(childHash);
                    if (it != g_loadedRegions.end() && it->second != nullptr) {
                        it->second->lastAccessTick = g_accessTickCounter.fetch_add(1, std::memory_order_relaxed);
                        childPtrs[dz * span + dx] = it->second;
                        loadedCount++;
                    } else {
                        // 磁盘存在但尚未加载到内存中，异步排队加载
                        if (it == g_loadedRegions.end()) {
                            if (g_loadQueue.size() < 2048) {
                                g_loadedRegions[childHash] = nullptr;
                                g_loadQueue.push_back(childHash);
                            }
                        }
                    }
                }
            }
        }

        // 1. 若该分支覆盖范围内在磁盘上没有任何已探索区域文件：
        if (existingCount == 0) {
            s_branchDirtyMap[branchHash] = false;
            s_branchDirtyVersion.fetch_add(1, std::memory_order_relaxed);
            return true;
        }

        // 2. 关键防护：只要该分支仍有子区域尚未从磁盘加载进内存，暂不烘焙残缺分支纹理，
        // 避免将未就绪的子区域置零成黑色块覆盖原有正常地形，等待 IOWorker 全部加载后再烘焙。
        if (loadedCount == 0 || loadedCount < existingCount) {
            return false;
        }

        alignas(8) static uint8_t s_childShaded[REGION_SIZE * REGION_SIZE * 4];
        for (int dz = 0; dz < span; ++dz) {
            for (int dx = 0; dx < span; ++dx) {
                RegionData* childReg = childPtrs[dz * span + dx];
                if (!childReg) continue;

                int rx = brx * span + dx;
                int rz = brz * span + dz;
                ShadeRegionBuffer(childReg, s_childShaded, rx, rz, isCave, false);

                int dstOffsetX = dx * subTileSize;
                int dstOffsetZ = dz * subTileSize;
                for (int sz = 0; sz < subTileSize; ++sz) {
                    int srcBaseZ = sz * span;
                    for (int sx = 0; sx < subTileSize; ++sx) {
                        int srcBaseX = sx * span;
                        uint32_t sumR = 0, sumG = 0, sumB = 0, sumA = 0, validCount = 0;
                        for (int kz = 0; kz < span; ++kz) {
                            int rowOffset = ((srcBaseZ + kz) * REGION_SIZE + srcBaseX) * 4;
                            for (int kx = 0; kx < span; ++kx) {
                                int pIdx = rowOffset + kx * 4;
                                uint8_t pa = s_childShaded[pIdx + 3];
                                if (pa >= 10) {
                                    sumR += s_childShaded[pIdx + 0];
                                    sumG += s_childShaded[pIdx + 1];
                                    sumB += s_childShaded[pIdx + 2];
                                    sumA += pa;
                                    validCount++;
                                }
                            }
                        }
                        if (validCount > 0) {
                            int dstIdx = ((dstOffsetZ + sz) * REGION_SIZE + (dstOffsetX + sx)) * 4;
                            outBuffer[dstIdx + 0] = (uint8_t)(sumR / validCount);
                            outBuffer[dstIdx + 1] = (uint8_t)(sumG / validCount);
                            outBuffer[dstIdx + 2] = (uint8_t)(sumB / validCount);
                            outBuffer[dstIdx + 3] = (uint8_t)(sumA / (uint32_t)(span * span));
                        }
                    }
                }
            }
        }

        s_branchDirtyMap[branchHash] = false;
        s_branchDirtyVersion.fetch_add(1, std::memory_order_relaxed);
        return true;
    }

    void MarkTextureDirty(uint64_t hash) {
        std::lock_guard<std::mutex> lock(g_cacheMutex);
        auto it = g_loadedRegions.find(hash);
        if (it != g_loadedRegions.end() && it->second) {
            it->second->textureDirty = true;
            s_dirtyTextureHashes.insert(hash);
            int rx, rz;
            DecodeRegionHash(hash, rx, rz);
            MarkBranchPyramidDirtyForRegionUnlocked(rx, rz, IsCaveHash(hash));
        }
    }

    void MarkAllLoadedRegionsDirty() {
        std::lock_guard<std::mutex> lock(g_cacheMutex);
        for (auto& pair : g_loadedRegions) {
            if (pair.second) {
                pair.second->textureDirty = true;
                s_dirtyTextureHashes.insert(pair.first);
                int rx, rz;
                DecodeRegionHash(pair.first, rx, rz);
                MarkBranchPyramidDirtyForRegionUnlocked(rx, rz, IsCaveHash(pair.first));
            }
        }
        for (auto& bpair : s_branchDirtyMap) {
            bpair.second = true;
        }
        s_branchDirtyVersion.fetch_add(1, std::memory_order_relaxed);
    }

    bool HasRegionOnDisk(uint64_t hash) {
        std::lock_guard<std::mutex> lock(g_cacheMutex);
        return s_existingRegionFiles.contains(hash) || g_loadedRegions.contains(hash);
    }

    void GetExistingRegionHashesInView(int minRx, int maxRx, int minRz, int maxRz, bool isCave, std::vector<uint64_t>& outHashes) {
        std::lock_guard<std::mutex> lock(g_cacheMutex);
        outHashes.clear();
        for (uint64_t hash : s_existingRegionFiles) {
            if (IsCaveHash(hash) != isCave) continue;
            int rx, rz;
            DecodeRegionHash(hash, rx, rz);
            if (rx >= minRx && rx <= maxRx && rz >= minRz && rz <= maxRz) {
                outHashes.push_back(hash);
            }
        }
    }

    void GetExistingBranchHashesInView(int minRx, int maxRx, int minRz, int maxRz, int pyramidLevel, bool isCave, std::vector<uint64_t>& outBranchHashes) {
        std::lock_guard<std::mutex> lock(g_cacheMutex);
        outBranchHashes.clear();
        std::unordered_set<uint64_t> uniqueBranches;
        for (uint64_t hash : s_existingRegionFiles) {
            if (IsCaveHash(hash) != isCave) continue;
            int rx, rz;
            DecodeRegionHash(hash, rx, rz);
            if (rx >= minRx && rx <= maxRx && rz >= minRz && rz <= maxRz) {
                int brx = rx >> pyramidLevel;
                int brz = rz >> pyramidLevel;
                uniqueBranches.insert(GetBranchHash(pyramidLevel, brx, brz, isCave));
            }
        }
        outBranchHashes.assign(uniqueBranches.begin(), uniqueBranches.end());
    }

    void PopDirtyTextureHashes(std::vector<uint64_t>& outHashes, size_t maxCount) {
        std::lock_guard<std::mutex> lock(g_cacheMutex);
        outHashes.clear();
        for (auto it = s_dirtyTextureHashes.begin(); it != s_dirtyTextureHashes.end() && outHashes.size() < maxCount; ) {
            uint64_t hash = *it;
            auto regIt = g_loadedRegions.find(hash);
            if (regIt == g_loadedRegions.end() || regIt->second == nullptr) {
                it = s_dirtyTextureHashes.erase(it);
            } else {
                outHashes.push_back(hash);
                ++it;
            }
        }
    }

    static void FlushDirtyRegionsUnlocked() {
        if (g_cacheDir.empty() || s_cacheLockedByAnotherProcess.load()) return;
        for (auto& pair : g_loadedRegions) {
            if (pair.second && pair.second->dirty) {
                int rx, rz;
                DecodeRegionHash(pair.first, rx, rz);
                std::string dir = pair.second->saveDir.empty()
                    ? (g_cacheDir + GetRegionSubdir(IsCaveHash(pair.first)))
                    : pair.second->saveDir;
                int regDim = pair.second->dimId >= 0 ? pair.second->dimId : s_currentLoadedDimId;
                bool safeToSave = true;
                if (regDim == 0 && (dir.find("dim_1") != std::string::npos || dir.find("dim_2") != std::string::npos)) safeToSave = false;
                if (regDim == 1 && (dir.find("dim_0") != std::string::npos || dir.find("dim_2") != std::string::npos)) safeToSave = false;
                if (regDim == 2 && (dir.find("dim_0") != std::string::npos || dir.find("dim_1") != std::string::npos)) safeToSave = false;
                if (safeToSave && !dir.empty()) {
                    std::string filePath = dir + "region_" + std::to_string(rx) + "_" + std::to_string(rz) + ".bin";
                    if (WriteRegionFileAtomic(filePath, *pair.second)) {
                        pair.second->dirty = false;
                    }
                }
            }
        }
    }

    int ReloadAllRegions() {
        int reloadedCount = 0;
        {
            std::lock_guard<std::mutex> lock(g_cacheMutex);
            if (g_cacheDir.empty()) return 0;
            // 显式重载全部区域时不再将旧锁状态写回磁盘
            for (auto& pair : g_loadedRegions) {
                if (pair.second) {
                    std::fill(std::begin(pair.second->renderedChunks), std::end(pair.second->renderedChunks), 0ULL);
                    pair.second->dirty = true;
                }
            }
            FlushDirtyRegionsUnlocked();
            for (auto& pair : g_loadedRegions) {
                if (pair.second) delete pair.second;
            }
            g_loadedRegions.clear();
            g_loadQueue.clear();
            s_branchDirtyMap.clear();
            s_branchDirtyVersion.fetch_add(1, std::memory_order_relaxed);

            std::filesystem::path cacheDir(g_cacheDir);
            size_t maxPreload = (size_t)std::clamp(MapRenderState::g_maxLoadedRegions, 64, 4096);
            auto preloadDir = [&](const std::string& subdir, bool isCave) {
                auto fullDir = cacheDir / subdir;
                std::error_code ec;
                if (!std::filesystem::is_directory(fullDir, ec)) return;
                for (auto const& entry : std::filesystem::directory_iterator(fullDir, ec)) {
                    if (!entry.is_regular_file()) continue;
                    std::string filename = entry.path().filename().string();
                    if (filename.rfind("region_", 0) != 0) continue;
                    int rx = 0, rz = 0;
                    if (filename.size() > 8 && filename.compare(0, 7, "region_") == 0) {
                        size_t pos = 7;
                        bool negX = false;
                        if (pos < filename.size() && filename[pos] == '-') { negX = true; pos++; }
                        while (pos < filename.size() && filename[pos] >= '0' && filename[pos] <= '9') {
                            rx = rx * 10 + (filename[pos] - '0'); pos++;
                        }
                        if (negX) rx = -rx;
                        if (pos < filename.size() && filename[pos] == '_') {
                            pos++;
                            bool negZ = false;
                            if (pos < filename.size() && filename[pos] == '-') { negZ = true; pos++; }
                            while (pos < filename.size() && filename[pos] >= '0' && filename[pos] <= '9') {
                                rz = rz * 10 + (filename[pos] - '0'); pos++;
                            }
                            if (negZ) rz = -rz;
                        } else { continue; }
                        reloadedCount++;
                        uint64_t hash = GetRegionHash(rx, rz, isCave);
                        s_existingRegionFiles.insert(hash);
                        if (g_loadedRegions.size() < maxPreload) {
                            if (g_loadedRegions.find(hash) == g_loadedRegions.end()) {
                                g_loadedRegions[hash] = nullptr;
                                g_loadQueue.push_back(hash);
                            }
                        }
                    }
                }
            };
            preloadDir("", false);
            preloadDir("cave", true);
        }
        MapRenderState::clearGPUCache.store(true);
        MapRenderState::forceRescan.store(true);
        InvalidateExportPreview();
        return reloadedCount;
    }

    int ReloadViewedRegions(int minRx, int maxRx, int minRz, int maxRz, bool isCave) {
        if (minRx > maxRx) std::swap(minRx, maxRx);
        if (minRz > maxRz) std::swap(minRz, maxRz);
        // 限制单次视野重载跨度防止极端缩小时卡顿
        if (maxRx - minRx > 32) { int mid = (minRx + maxRx) / 2; minRx = mid - 16; maxRx = mid + 16; }
        if (maxRz - minRz > 32) { int mid = (minRz + maxRz) / 2; minRz = mid - 16; maxRz = mid + 16; }

        int reloadedCount = 0;
        {
            std::lock_guard<std::mutex> lock(g_cacheMutex);
            if (g_cacheDir.empty()) return 0;
            FlushDirtyRegionsUnlocked();
            std::string dir = g_cacheDir + GetRegionSubdir(isCave);
            for (int rz = minRz; rz <= maxRz; ++rz) {
                for (int rx = minRx; rx <= maxRx; ++rx) {
                    uint64_t hash = GetRegionHash(rx, rz, isCave);
                    std::string filePath = dir + "region_" + std::to_string(rx) + "_" + std::to_string(rz) + ".bin";
                    std::error_code ec;
                    bool fileExists = std::filesystem::exists(filePath, ec);
                    if (fileExists) {
                        s_existingRegionFiles.insert(hash);
                    }
                    auto it = g_loadedRegions.find(hash);
                    if (it != g_loadedRegions.end() && it->second != nullptr) {
                        if (fileExists) {
                            LoadRegionFromFile(filePath, *(it->second), isCave);
                        }
                        // 显式重载视野区域时解除区块渲染锁，确保 PlayerHook 能真正重新采样并写回新颜色
                        std::fill(std::begin(it->second->renderedChunks), std::end(it->second->renderedChunks), 0ULL);
                        it->second->dirty = true;
                        it->second->textureDirty = true;
                        s_dirtyTextureHashes.insert(hash);
                        it->second->lastAccessTick = g_accessTickCounter.fetch_add(1, std::memory_order_relaxed);
                        MarkBranchPyramidDirtyForRegionUnlocked(rx, rz, isCave);
                        reloadedCount++;
                    } else if (fileExists) {
                        if (it == g_loadedRegions.end()) {
                            g_loadedRegions[hash] = nullptr;
                            g_loadQueue.push_back(hash);
                        }
                        MarkBranchPyramidDirtyForRegionUnlocked(rx, rz, isCave);
                        reloadedCount++;
                    }
                }
            }
        }
        MapRenderState::forceRescan.store(true);
        InvalidateExportPreview();
        return reloadedCount;
    }

    bool ConvertAllRegionsToMap(std::string& outNewMapId, std::string& outNewMapName, int& outCopiedFiles) {
        outCopiedFiles = 0;
        if (MapRenderState::currentWorldId.empty()) return false;

        std::string worldId = MapRenderState::currentWorldId;
        std::string srcMapId = MultiworldManager::GetActiveMapId();
        {
            std::lock_guard<std::mutex> lock(g_cacheMutex);
            FlushDirtyRegionsUnlocked();
        }

        // 生成唯一的转换副本名称与 ID (例如 cm_converted_1)
        auto existingMaps = MultiworldManager::GetMapList();
        int convIndex = (int)existingMaps.size();
        for (int attempt = 0; attempt < 1000; ++attempt) {
            std::string candidateName = "cm_converted_" + std::to_string(convIndex + attempt);
            std::string candidateId = "cm_converted_" + std::to_string(convIndex + attempt);
            bool conflict = false;
            for (const auto& m : existingMaps) {
                if (m.name == candidateName || m.id == candidateId) {
                    conflict = true;
                    break;
                }
            }
            if (!conflict) {
                outNewMapName = candidateName;
                outNewMapId = candidateId;
                break;
            }
        }
        if (outNewMapId.empty() || !MultiworldManager::CreateMap(outNewMapName, outNewMapId)) {
            return false;
        }

        // 完整复制所有维度 (dim_0, dim_1, dim_2) 的地表与洞穴 region_*.bin 缓存文件到新的独立地图实例
        for (int dim = 0; dim <= 2; ++dim) {
            std::filesystem::path srcDimDir = MultiworldManager::GetMapCacheDir(worldId, srcMapId, dim);
            std::filesystem::path dstDimDir = MultiworldManager::GetMapCacheDir(worldId, outNewMapId, dim);
            std::error_code ec;
            if (!std::filesystem::is_directory(srcDimDir, ec)) continue;

            std::filesystem::create_directories(dstDimDir, ec);
            std::filesystem::create_directories(dstDimDir / "cave", ec);

            auto copySubdir = [&](const std::filesystem::path& sDir, const std::filesystem::path& dDir) {
                std::error_code ecSub;
                if (!std::filesystem::is_directory(sDir, ecSub)) return;
                for (const auto& entry : std::filesystem::directory_iterator(sDir, ecSub)) {
                    if (!entry.is_regular_file()) continue;
                    std::string fn = entry.path().filename().string();
                    if (fn.rfind("region_", 0) == 0 && fn.ends_with(".bin")) {
                        std::filesystem::copy_file(
                            entry.path(),
                            dDir / fn,
                            std::filesystem::copy_options::overwrite_existing,
                            ecSub
                        );
                        if (!ecSub) outCopiedFiles++;
                    }
                }
            };
            copySubdir(srcDimDir, dstDimDir);
            copySubdir(srcDimDir / "cave", dstDimDir / "cave");
        }

        return true;
    }

    size_t GetLoadedRegionCount() {
        std::lock_guard<std::mutex> lock(g_cacheMutex);
        size_t count = 0;
        for (const auto& pair : g_loadedRegions) {
            if (pair.second != nullptr) count++;
        }
        return count;
    }

    bool HasAnyRegionData() {
        std::lock_guard<std::mutex> lock(g_cacheMutex);
        return !s_existingRegionFiles.empty();
    }

    bool IsCacheLockedByAnotherProcess() {
        return s_cacheLockedByAnotherProcess.load();
    }

    int16_t GetCachedSurfaceHeight(int worldX, int worldZ, bool isCave) {
        std::lock_guard<std::mutex> lock(g_cacheMutex);
        if (g_cacheDir.empty()) return HEIGHT_UNKNOWN;
        int rx = (worldX < 0 ? (worldX + 1) / REGION_SIZE - 1 : worldX / REGION_SIZE);
        int rz = (worldZ < 0 ? (worldZ + 1) / REGION_SIZE - 1 : worldZ / REGION_SIZE);
        uint64_t hash = GetRegionHash(rx, rz, isCave);

        auto it = g_loadedRegions.find(hash);
        if (it == g_loadedRegions.end() || it->second == nullptr) {
            std::string dir = g_cacheDir + GetRegionSubdir(isCave);
            std::string filePath = dir + "region_" + std::to_string(rx) + "_" + std::to_string(rz) + ".bin";
            RegionData* newRegion = new RegionData();
            if (LoadRegionFromFile(filePath, *newRegion, isCave)) {
                newRegion->textureDirty = true;
                newRegion->dimId = s_currentLoadedDimId;
                newRegion->saveDir = dir;
                newRegion->lastAccessTick = g_accessTickCounter.fetch_add(1, std::memory_order_relaxed);
                g_loadedRegions[hash] = newRegion;
                s_existingRegionFiles.insert(hash);
                s_dirtyTextureHashes.insert(hash);
                it = g_loadedRegions.find(hash);
            } else {
                delete newRegion;
                if (it == g_loadedRegions.end() && s_existingRegionFiles.contains(hash)) {
                    g_loadedRegions[hash] = nullptr;
                    g_loadQueue.push_back(hash);
                }
                return HEIGHT_UNKNOWN;
            }
        }

        RegionData* region = it->second;
        if (!region) return HEIGHT_UNKNOWN;
        int localX = worldX - (rx * REGION_SIZE);
        int localZ = worldZ - (rz * REGION_SIZE);
        int colorIndex = (localZ * REGION_SIZE + localX) * 4;

        // [严谨有效性检查]
        // 1. 若该像素未渲染/完全透明 (a < 10)，绝对无有效高度，杜绝未渲染区域误判为有缓存
        if (region->colors[colorIndex + 3] < 10) {
            return HEIGHT_UNKNOWN;
        }

        int16_t h = region->heights[localZ * REGION_SIZE + localX];

        // [水域检测与水面高度校正]
        // 若当前像素为地表水体（海洋/河流/沼泽或水色像素）：
        // 在老存档或旧缓存中，水域可能错误记录了海床高度 (h < 63)。
        // 主世界地表水域标准海平面水面高度为 63 (脚部位于水面上方)，因此当检测到水域且 h < 63 时，自动校正返回水面高度 63。
        if (!isCave) {
            uint8_t r = region->colors[colorIndex + 0];
            uint8_t g = region->colors[colorIndex + 1];
            uint8_t b = region->colors[colorIndex + 2];
            bool isWater = false;

            int cellX = localX / BIOME_CELL_SIZE;
            int cellZ = localZ / BIOME_CELL_SIZE;
            int biomeCellIdx = cellZ * BIOME_CELLS_PER_REGION + cellX;
            if (biomeCellIdx >= 0 && biomeCellIdx < (int)sizeof(region->biomeCells)) {
                uint8_t bidx = region->biomeCells[biomeCellIdx];
                if (bidx != BIOME_INDEX_UNKNOWN && bidx < region->biomeTable.size()) {
                    std::string const& bname = region->biomeTable[bidx];
                    if (bname.find("ocean") != std::string::npos ||
                        bname.find("river") != std::string::npos ||
                        bname.find("swamp") != std::string::npos) {
                        isWater = true;
                    }
                }
            }
            if (!isWater && b > r + 20 && b > g && b >= 90) {
                isWater = true;
            }

            if (isWater) {
                if (h <= -64 || h == HEIGHT_UNKNOWN || h < 63) {
                    return 63;
                }
            }
        }

        if (h <= -64 || h >= 320 || h == HEIGHT_UNKNOWN) {
            return HEIGHT_UNKNOWN;
        }

        return h;
    }

    // ==========================================
    // [生物群系缓存写入] 从扫描数据批量写入 biomeCells + biomeTable
    // 线程安全：单次锁获取，处理所有条目
    // ==========================================
    void UpdateBiomesFromScan(int targetDim, const std::vector<BiomeEntry>& entries) {
        std::lock_guard<std::mutex> lock(g_cacheMutex);
        if (g_cacheDir.empty()) return;
        // [严格维度防护] 拒绝写入不属于当前加载维度或玩家物理维度的群系数据，彻底阻断跨维度污染
        if (targetDim != s_currentLoadedDimId || targetDim != MapRenderState::currentDimensionId) return;
        if (s_currentLoadedDimId != MapRenderState::currentDimensionId) return;
        if (s_currentLoadedMapId != MultiworldManager::GetActiveMapId()) return;
        std::string expectedDimStr = "dim_" + std::to_string(targetDim);
        if (g_cacheDir.find(expectedDimStr) == std::string::npos) return;
        uint64_t lastHash = (uint64_t)-1;
        RegionData* lastRegion = nullptr;
        int lastRx = -999999, lastRz = -999999;
        std::string lastBiomeName = "";
        uint8_t lastBiomeIdx = BIOME_INDEX_UNKNOWN;

        for (const auto& e : entries) {
            // [群系合法性防护] 严格核实生物群系是否属于该维度，绝不将主世界群系写入下界/末地
            if (!IsValidBiomeForDimension(targetDim, e.name)) continue;

            // 世界单元格坐标 → region 坐标
            int blockX = e.cellWorldX * BIOME_CELL_SIZE;
            int blockZ = e.cellWorldZ * BIOME_CELL_SIZE;
            int rx = (blockX < 0 ? (blockX + 1) / REGION_SIZE - 1 : blockX / REGION_SIZE);
            int rz = (blockZ < 0 ? (blockZ + 1) / REGION_SIZE - 1 : blockZ / REGION_SIZE);
            uint64_t hash = GetRegionHash(rx, rz);

            if (hash != lastHash) {
                lastHash = hash;
                lastRx = rx;
                lastRz = rz;
                auto it = g_loadedRegions.find(hash);
                lastRegion = (it != g_loadedRegions.end()) ? it->second : nullptr;
                lastBiomeName.clear();
                lastBiomeIdx = BIOME_INDEX_UNKNOWN;
            }

            if (!lastRegion) continue;

            int localCellX = (blockX - rx * REGION_SIZE) / BIOME_CELL_SIZE;
            int localCellZ = (blockZ - rz * REGION_SIZE) / BIOME_CELL_SIZE;
            if (localCellX < 0 || localCellX >= BIOME_CELLS_PER_REGION ||
                localCellZ < 0 || localCellZ >= BIOME_CELLS_PER_REGION) continue;

            // 查找或插入 biomeTable (结合上一单元格缓存)
            uint8_t idx = BIOME_INDEX_UNKNOWN;
            if (!lastBiomeName.empty() && e.name == lastBiomeName && lastBiomeIdx != BIOME_INDEX_UNKNOWN) {
                idx = lastBiomeIdx;
            } else {
                for (size_t i = 0; i < lastRegion->biomeTable.size() && i < 255; i++) {
                    if (lastRegion->biomeTable[i] == e.name) { idx = (uint8_t)i; break; }
                }
                if (idx == BIOME_INDEX_UNKNOWN) {
                    if (lastRegion->biomeTable.size() >= 255) continue; // 表满，跳过（极少见）
                    lastRegion->biomeTable.push_back(e.name);
                    idx = (uint8_t)(lastRegion->biomeTable.size() - 1);
                }
                lastBiomeName = e.name;
                lastBiomeIdx = idx;
            }
            lastRegion->biomeCells[localCellZ * BIOME_CELLS_PER_REGION + localCellX] = idx;
            lastRegion->dirty = true;
        }
    }

    // ==========================================
    // [生物群系缓存查询] 供大地图悬停显示调用
    // 已扫描区域即使区块卸载也能命中（核心修复点）
    // ==========================================
    bool GetCachedBiomeName(int worldX, int worldZ, std::string& outName) {
        std::unique_lock<std::mutex> lock(g_cacheMutex, std::try_to_lock);
        if (!lock.owns_lock()) return false;
        int rx = (worldX < 0 ? (worldX + 1) / REGION_SIZE - 1 : worldX / REGION_SIZE);
        int rz = (worldZ < 0 ? (worldZ + 1) / REGION_SIZE - 1 : worldZ / REGION_SIZE);
        uint64_t hash = GetRegionHash(rx, rz);

        auto it = g_loadedRegions.find(hash);
        if (it == g_loadedRegions.end()) {
            // 区域未加载 → 若磁盘存在则排队异步加载，下次查询可命中
            if (s_existingRegionFiles.contains(hash) && g_loadQueue.size() < 256) {
                g_loadedRegions[hash] = nullptr;
                g_loadQueue.push_back(hash);
            }
            return false;
        }
        if (it->second == nullptr) return false;  // 已排队但尚未加载完成

        RegionData* region = it->second;
        int localCellX = (worldX - rx * REGION_SIZE) / BIOME_CELL_SIZE;
        int localCellZ = (worldZ - rz * REGION_SIZE) / BIOME_CELL_SIZE;
        if (localCellX < 0 || localCellX >= BIOME_CELLS_PER_REGION ||
            localCellZ < 0 || localCellZ >= BIOME_CELLS_PER_REGION) return false;

        uint8_t idx = region->biomeCells[localCellZ * BIOME_CELLS_PER_REGION + localCellX];
        if (idx == BIOME_INDEX_UNKNOWN || idx >= region->biomeTable.size()) return false;
        outName = region->biomeTable[idx];
        return !outName.empty();
    }

    // ==========================================
    // [缓存水域检测] 判断某世界坐标是否为地表水体
    // ==========================================
    bool IsCachedWater(int worldX, int worldZ, bool isCave) {
        if (isCave) return false;
        std::lock_guard<std::mutex> lock(g_cacheMutex);
        if (g_cacheDir.empty()) return false;
        int rx = (worldX < 0 ? (worldX + 1) / REGION_SIZE - 1 : worldX / REGION_SIZE);
        int rz = (worldZ < 0 ? (worldZ + 1) / REGION_SIZE - 1 : worldZ / REGION_SIZE);
        uint64_t hash = GetRegionHash(rx, rz, isCave);

        auto it = g_loadedRegions.find(hash);
        if (it == g_loadedRegions.end() || it->second == nullptr) {
            return false;
        }

        RegionData* region = it->second;
        int localX = worldX - (rx * REGION_SIZE);
        int localZ = worldZ - (rz * REGION_SIZE);
        int colorIndex = (localZ * REGION_SIZE + localX) * 4;
        if (region->colors[colorIndex + 3] < 10) return false;

        uint8_t r = region->colors[colorIndex + 0];
        uint8_t g = region->colors[colorIndex + 1];
        uint8_t b = region->colors[colorIndex + 2];

        int cellX = localX / BIOME_CELL_SIZE;
        int cellZ = localZ / BIOME_CELL_SIZE;
        int biomeCellIdx = cellZ * BIOME_CELLS_PER_REGION + cellX;
        if (biomeCellIdx >= 0 && biomeCellIdx < (int)sizeof(region->biomeCells)) {
            uint8_t bidx = region->biomeCells[biomeCellIdx];
            if (bidx != BIOME_INDEX_UNKNOWN && bidx < region->biomeTable.size()) {
                std::string const& bname = region->biomeTable[bidx];
                if (bname.find("ocean") != std::string::npos ||
                    bname.find("river") != std::string::npos ||
                    bname.find("swamp") != std::string::npos) {
                    return true;
                }
            }
        }
        if (b > r + 20 && b > g && b >= 90) {
            return true;
        }
        return false;
    }

    // ==========================================
    // [小地图极速装载与防黑块核心] 从缓存预填充 513x513 小地图网格
    // ==========================================
    void PrefillMapGrid(int centerX, int centerZ, 
                        mce::Color outColors[MAP_DATA_SIZE][MAP_DATA_SIZE], 
                        float outHeights[MAP_DATA_SIZE][MAP_DATA_SIZE], 
                        bool isCave, 
                        bool onlyIfMissing,
                        uint8_t* outTextureData,
                        uint8_t (*outLights)[MAP_DATA_SIZE]) {
        std::lock_guard<std::mutex> lock(g_cacheMutex);
        if (g_cacheDir.empty()) {
            if (!onlyIfMissing) {
                std::memset(outColors, 0, sizeof(mce::Color) * MAP_DATA_SIZE * MAP_DATA_SIZE);
                std::memset(outHeights, 0, sizeof(float) * MAP_DATA_SIZE * MAP_DATA_SIZE);
                if (outLights) {
                    std::memset(outLights, 0xF0, MAP_DATA_SIZE * MAP_DATA_SIZE);
                }
                if (outTextureData) {
                    std::memset(outTextureData, 0, MAP_DATA_SIZE * MAP_DATA_SIZE * 4);
                }
            }
            return;
        }

        int startX = centerX - MAP_DATA_RADIUS;
        int endX   = centerX + MAP_DATA_RADIUS;
        int startZ = centerZ - MAP_DATA_RADIUS;
        int endZ   = centerZ + MAP_DATA_RADIUS;

        int minRX = (startX < 0 ? (startX + 1) / REGION_SIZE - 1 : startX / REGION_SIZE);
        int maxRX = (endX   < 0 ? (endX   + 1) / REGION_SIZE - 1 : endX   / REGION_SIZE);
        int minRZ = (startZ < 0 ? (startZ + 1) / REGION_SIZE - 1 : startZ / REGION_SIZE);
        int maxRZ = (endZ   < 0 ? (endZ   + 1) / REGION_SIZE - 1 : endZ   / REGION_SIZE);

        if (!onlyIfMissing) {
            std::memset(outColors, 0, sizeof(mce::Color) * MAP_DATA_SIZE * MAP_DATA_SIZE);
            std::memset(outHeights, 0, sizeof(float) * MAP_DATA_SIZE * MAP_DATA_SIZE);
            if (outLights) {
                std::memset(outLights, 0xF0, MAP_DATA_SIZE * MAP_DATA_SIZE);
            }
            if (outTextureData) {
                std::memset(outTextureData, 0, MAP_DATA_SIZE * MAP_DATA_SIZE * 4);
            }
        }

        for (int rx = minRX; rx <= maxRX; ++rx) {
            for (int rz = minRZ; rz <= maxRZ; ++rz) {
                uint64_t hash = GetRegionHash(rx, rz, isCave);
                auto it = g_loadedRegions.find(hash);
                RegionData* region = (it != g_loadedRegions.end()) ? it->second : nullptr;

                // 若内存中尚未加载，且磁盘存在该区域文件，则极速就地加载
                if (!region) {
                    std::string dir = g_cacheDir + GetRegionSubdir(isCave);
                    std::string filePath = dir + "region_" + std::to_string(rx) + "_" + std::to_string(rz) + ".bin";
                    RegionData* newRegion = new RegionData();
                    if (LoadRegionFromFile(filePath, *newRegion, isCave)) {
                        newRegion->textureDirty = true;
                        newRegion->dimId = s_currentLoadedDimId;
                        newRegion->saveDir = dir;
                        newRegion->lastAccessTick = g_accessTickCounter.fetch_add(1, std::memory_order_relaxed);
                        g_loadedRegions[hash] = newRegion;
                        s_existingRegionFiles.insert(hash);
                        s_dirtyTextureHashes.insert(hash);
                        region = newRegion;
                    } else {
                        delete newRegion;
                    }
                }

                if (!region) continue;

                // 计算该 Region 与当前 513x513 地图网格的相交矩形
                int regMinX = rx * REGION_SIZE;
                int regMaxX = regMinX + REGION_SIZE - 1;
                int regMinZ = rz * REGION_SIZE;
                int regMaxZ = regMinZ + REGION_SIZE - 1;

                int boxMinX = std::max(startX, regMinX);
                int boxMaxX = std::min(endX, regMaxX);
                int boxMinZ = std::max(startZ, regMinZ);
                int boxMaxZ = std::min(endZ, regMaxZ);

                if (boxMinX > boxMaxX || boxMinZ > boxMaxZ) continue;

                int regDim = (region->dimId >= 0) ? region->dimId : s_currentLoadedDimId;
                bool enableLighting = MapRenderState::mapLighting;
                float skyBright = MapRenderState::ComputeSkyLightBrightness(MapRenderState::g_gameTimeTicks.load(), regDim, false);

                for (int wz = boxMinZ; wz <= boxMaxZ; ++wz) {
                    int arrZ = wz - startZ;
                    int localZ = wz - regMinZ;
                    int regRowOffset = localZ * REGION_SIZE;
                    int texRowOffset = arrZ * MAP_DATA_SIZE;
                    for (int wx = boxMinX; wx <= boxMaxX; ++wx) {
                        int arrX = wx - startX;
                        int localX = wx - regMinX;

                        if (onlyIfMissing && outColors[arrX][arrZ].a > 0.01f) {
                            continue;
                        }

                        int hIdx = regRowOffset + localX;
                        int regColorIdx = hIdx * 4;
                        uint8_t a = region->colors[regColorIdx + 3];
                        if (a >= 10) {
                            uint8_t r = region->colors[regColorIdx + 0];
                            uint8_t g = region->colors[regColorIdx + 1];
                            uint8_t b = region->colors[regColorIdx + 2];
                            int16_t h = region->heights[hIdx];
                            uint8_t packedLight = region->lightLevels[hIdx];
                            float currentY = (h != HEIGHT_UNKNOWN) ? (float)h : 64.0f;
                            outHeights[arrX][arrZ] = currentY;
                            if (outLights) {
                                outLights[arrX][arrZ] = packedLight;
                            }

                            // 缓存严格存储未阴影基础色，直接输出纯净色彩供 BakingWorkerFunc 统一动态光影渲染
                            outColors[arrX][arrZ] = mce::Color(r / 255.0f, g / 255.0f, b / 255.0f, a / 255.0f);

                            if (outTextureData) {
                                float northY = currentY, westY = currentY, northWestY = currentY;
                                if (localZ > 0) {
                                    int16_t nh = region->heights[(localZ - 1) * REGION_SIZE + localX];
                                    if (nh != HEIGHT_UNKNOWN && std::abs(currentY - (float)nh) < 64.0f) northY = (float)nh;
                                }
                                if (localX > 0) {
                                    int16_t wh = region->heights[regRowOffset + (localX - 1)];
                                    if (wh != HEIGHT_UNKNOWN && std::abs(currentY - (float)wh) < 64.0f) westY = (float)wh;
                                }
                                if (localX > 0 && localZ > 0) {
                                    int16_t nwh = region->heights[(localZ - 1) * REGION_SIZE + (localX - 1)];
                                    if (nwh != HEIGHT_UNKNOWN && std::abs(currentY - (float)nwh) < 64.0f) northWestY = (float)nwh;
                                }
                                float shade = MapRenderState::ComputeTerrainShading(
                                    currentY, northY, westY, northWestY,
                                    MapRenderState::terrainSlopes,
                                    MapRenderState::terrainDepth,
                                    isCave,
                                    packedLight
                                );
                                float fr = (r / 255.0f) * shade;
                                float fg = (g / 255.0f) * shade;
                                float fb = (b / 255.0f) * shade;
                                MapRenderState::ApplyMapLightingPrecomputed(
                                    fr, fg, fb,
                                    packedLight,
                                    isCave,
                                    regDim,
                                    enableLighting,
                                    skyBright
                                );
                                int texIdx = (texRowOffset + arrX) * 4;
                                outTextureData[texIdx + 0] = (uint8_t)(std::clamp(fr, 0.0f, 1.0f) * 255.0f);
                                outTextureData[texIdx + 1] = (uint8_t)(std::clamp(fg, 0.0f, 1.0f) * 255.0f);
                                outTextureData[texIdx + 2] = (uint8_t)(std::clamp(fb, 0.0f, 1.0f) * 255.0f);
                                outTextureData[texIdx + 3] = a;
                            }
                        }
                    }
                }
            }
        }
    }


    // ==========================================
    // [PNG导出] 使用 Windows WIC 编码 RGBA 缓冲区为 PNG 文件
    // ==========================================
    static bool SaveRGBAToPNG(const std::filesystem::path& filePath, const uint8_t* rgbaData, int width, int height) {
        if (!rgbaData || width <= 0 || height <= 0) return false;

        HRESULT hrCo = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        bool needUninit = SUCCEEDED(hrCo);

        IWICImagingFactory* pFactory = nullptr;
        HRESULT hr = CoCreateInstance(
            CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
            IID_PPV_ARGS(&pFactory)
        );
        if (FAILED(hr) || !pFactory) {
            if (needUninit) CoUninitialize();
            return false;
        }

        IWICStream* pStream = nullptr;
        IWICBitmapEncoder* pEncoder = nullptr;
        IWICBitmapFrameEncode* pFrame = nullptr;
        IPropertyBag2* pPropBag = nullptr;
        bool success = false;

        do {
            hr = pFactory->CreateStream(&pStream);
            if (FAILED(hr) || !pStream) break;

            hr = pStream->InitializeFromFilename(filePath.wstring().c_str(), GENERIC_WRITE);
            if (FAILED(hr)) break;

            hr = pFactory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &pEncoder);
            if (FAILED(hr) || !pEncoder) break;

            hr = pEncoder->Initialize(pStream, WICBitmapEncoderNoCache);
            if (FAILED(hr)) break;

            hr = pEncoder->CreateNewFrame(&pFrame, &pPropBag);
            if (FAILED(hr) || !pFrame) break;

            hr = pFrame->Initialize(pPropBag);
            if (FAILED(hr)) break;

            hr = pFrame->SetSize((UINT)width, (UINT)height);
            if (FAILED(hr)) break;

            WICPixelFormatGUID formatGUID = GUID_WICPixelFormat32bppBGRA;
            hr = pFrame->SetPixelFormat(&formatGUID);
            if (FAILED(hr)) break;

            // 将 RGBA 转换为 BGRA 供 WIC 32bppBGRA 写入
            size_t totalPixels = (size_t)width * (size_t)height;
            std::vector<uint8_t> bgra(totalPixels * 4);
            for (size_t i = 0; i < totalPixels; ++i) {
                bgra[i * 4 + 0] = rgbaData[i * 4 + 2]; // B
                bgra[i * 4 + 1] = rgbaData[i * 4 + 1]; // G
                bgra[i * 4 + 2] = rgbaData[i * 4 + 0]; // R
                bgra[i * 4 + 3] = rgbaData[i * 4 + 3]; // A
            }

            UINT stride = (UINT)(width * 4);
            UINT bufferSize = (UINT)(totalPixels * 4);
            hr = pFrame->WritePixels((UINT)height, stride, bufferSize, bgra.data());
            if (FAILED(hr)) break;

            hr = pFrame->Commit();
            if (FAILED(hr)) break;

            hr = pEncoder->Commit();
            if (FAILED(hr)) break;

            success = true;
        } while (false);

        if (pPropBag) pPropBag->Release();
        if (pFrame) pFrame->Release();
        if (pEncoder) pEncoder->Release();
        if (pStream) pStream->Release();
        pFactory->Release();
        if (needUninit) CoUninitialize();

        return success;
    }

    // ==========================================
    // [PNG导出] 自动计算最大化无损整数像素倍率 (1方块 = SxS 像素，最高达 32x32 像素/方块)
    // 使导出的每一张 PNG 图片在看图软件中放到最大时，效果与游戏内全屏大地图缩放到最大完全一致
    // ==========================================
    static int ComputeAutoLosslessPixelScale(int areaW, int areaH, bool multipleImages, int scaleDownSquare) {
        int maxDim = std::max(1, std::max(areaW, areaH));
        if (multipleImages) {
            // 多张无缩放分片模式：每个分片最大 256x256 方块，自动以 8x (即 2048x2048 像素/张) 无损放大
            // 8x 下每个方块拥有 8x8 = 64 个纯色像素，看图软件缩放时极度锐利，同时保存速度大幅提升
            int s = 2048 / maxDim;
            return std::clamp(s, 2, 8);
        }

        // 单张图像模式：根据单张图像最大尺寸设置自动最大化整数像素倍率 (最高 32x，与游戏内大地图最大缩放一致)
        long long maxSidePx = (scaleDownSquare <= 0)
                                  ? 16384LL
                                  : std::clamp((long long)scaleDownSquare * 512LL, 1024LL, 16384LL);
        maxSidePx = std::min(maxSidePx, 16384LL);

        int s = (int)(maxSidePx / (long long)maxDim);
        s = std::clamp(s, 1, 32);
        while (s > 1 && ((long long)areaW * s > 16384LL || (long long)areaH * s > 16384LL)) {
            s--;
        }
        return std::max(1, s);
    }

    // ==========================================
    // [PNG导出] 计算导出范围与实时预览信息 (极速剪枝 + 缓存加速，彻底消除每帧计算卡顿)
    // ==========================================
    static ExportPreviewInfo s_cachedExportPreview{};
    static bool s_hasCachedPreview = false;
    static bool s_exportPreviewDirty = true;
    static bool s_lastForceFull = false;
    static bool s_lastMulti = false;
    static int  s_lastScaleDown = -1;
    static bool s_lastHasSel = false;
    static int  s_lastSelMinX = 0, s_lastSelMaxX = 0, s_lastSelMinZ = 0, s_lastSelMaxZ = 0;
    static int  s_lastViewMinX = 0, s_lastViewMaxX = 0, s_lastViewMinZ = 0, s_lastViewMaxZ = 0;
    static int  s_lastDimId = -999;
    static bool s_lastCave = false;

    void InvalidateExportPreview() {
        s_exportPreviewDirty = true;
    }

    ExportPreviewInfo GetExportPreviewInfo() {
        if (g_cacheDir.empty()) return {};

        int viewDim = MapRenderState::GetEffectiveViewDimensionId();
        int currentDim = MapRenderState::currentDimensionId;
        bool isCave = (viewDim == 1) || (viewDim == 0 && MapRenderState::bigMapOverworldCave);

        if (s_hasCachedPreview && !s_exportPreviewDirty &&
            MapRenderState::exportForceFullMap == s_lastForceFull &&
            MapRenderState::exportMultipleImages == s_lastMulti &&
            MapRenderState::exportScaleDownSquare == s_lastScaleDown &&
            MapRenderState::hasExportSelection == s_lastHasSel &&
            MapRenderState::exportSelMinX == s_lastSelMinX &&
            MapRenderState::exportSelMaxX == s_lastSelMaxX &&
            MapRenderState::exportSelMinZ == s_lastSelMinZ &&
            MapRenderState::exportSelMaxZ == s_lastSelMaxZ &&
            MapRenderState::exportViewMinX == s_lastViewMinX &&
            MapRenderState::exportViewMaxX == s_lastViewMaxX &&
            MapRenderState::exportViewMinZ == s_lastViewMinZ &&
            MapRenderState::exportViewMaxZ == s_lastViewMaxZ &&
            viewDim == s_lastDimId &&
            isCave == s_lastCave)
        {
            return s_cachedExportPreview;
        }

        ExportPreviewInfo info{};
        int fullMinX = INT_MAX, fullMaxX = INT_MIN;
        int fullMinZ = INT_MAX, fullMaxZ = INT_MIN;

        {
            std::lock_guard<std::mutex> lock(g_cacheMutex);
            for (const auto& pair : g_loadedRegions) {
                if (IsCaveHash(pair.first) != isCave) continue;
                int rx, rz;
                DecodeRegionHash(pair.first, rx, rz);
                if (pair.second != nullptr) {
                    // 1. 快速 64 位无序空域探测（若全透明，直接跳过）
                    const uint64_t* ptr64 = reinterpret_cast<const uint64_t*>(pair.second->colors);
                    bool hasPixel = false;
                    for (int i = 0; i < (REGION_SIZE * REGION_SIZE * 4) / 8; ++i) {
                        if (ptr64[i] != 0) {
                            hasPixel = true;
                            break;
                        }
                    }
                    if (!hasPixel) continue;

                    // 2. 双向剪枝采样：快速确定该 Region 的有效像素包围盒
                    const uint32_t* c32 = reinterpret_cast<const uint32_t*>(pair.second->colors);
                    int rMinLx = REGION_SIZE, rMaxLx = -1;
                    int rMinLz = REGION_SIZE, rMaxLz = -1;

                    // 从上到下查找第一个有效行
                    for (int lz = 0; lz < REGION_SIZE; ++lz) {
                        const uint32_t* row = c32 + lz * REGION_SIZE;
                        for (int lx = 0; lx < REGION_SIZE; ++lx) {
                            if ((row[lx] >> 24) >= 10) { rMinLz = lz; break; }
                        }
                        if (rMinLz != REGION_SIZE) break;
                    }

                    // 从下到上查找最后一个有效行
                    for (int lz = REGION_SIZE - 1; lz >= rMinLz; --lz) {
                        const uint32_t* row = c32 + lz * REGION_SIZE;
                        for (int lx = 0; lx < REGION_SIZE; ++lx) {
                            if ((row[lx] >> 24) >= 10) { rMaxLz = lz; break; }
                        }
                        if (rMaxLz != -1) break;
                    }

                    if (rMinLz <= rMaxLz) {
                        for (int lz = rMinLz; lz <= rMaxLz; ++lz) {
                            const uint32_t* row = c32 + lz * REGION_SIZE;
                            for (int lx = 0; lx < REGION_SIZE; ++lx) {
                                if ((row[lx] >> 24) >= 10) {
                                    if (lx < rMinLx) rMinLx = lx;
                                    break;
                                }
                            }
                            for (int lx = REGION_SIZE - 1; lx >= 0; --lx) {
                                if ((row[lx] >> 24) >= 10) {
                                    if (lx > rMaxLx) rMaxLx = lx;
                                    break;
                                }
                            }
                        }

                        int curMinX = rx * REGION_SIZE + rMinLx;
                        int curMaxX = rx * REGION_SIZE + rMaxLx;
                        int curMinZ = rz * REGION_SIZE + rMinLz;
                        int curMaxZ = rz * REGION_SIZE + rMaxLz;
                        if (curMinX < fullMinX) fullMinX = curMinX;
                        if (curMaxX > fullMaxX) fullMaxX = curMaxX;
                        if (curMinZ < fullMinZ) fullMinZ = curMinZ;
                        if (curMaxZ > fullMaxZ) fullMaxZ = curMaxZ;
                    }
                } else {
                    int rMinX = rx * REGION_SIZE;
                    int rMaxX = rMinX + REGION_SIZE - 1;
                    int rMinZ = rz * REGION_SIZE;
                    int rMaxZ = rMinZ + REGION_SIZE - 1;
                    if (rMinX < fullMinX) fullMinX = rMinX;
                    if (rMaxX > fullMaxX) fullMaxX = rMaxX;
                    if (rMinZ < fullMinZ) fullMinZ = rMinZ;
                    if (rMaxZ > fullMaxZ) fullMaxZ = rMaxZ;
                }
            }
        }

        if (fullMinX > fullMaxX || fullMinZ > fullMaxZ) {
            s_cachedExportPreview = info;
            s_hasCachedPreview = true;
            s_exportPreviewDirty = false;
            return info;
        }

        fullMinX = (fullMinX >> 4) << 4;
        fullMinZ = (fullMinZ >> 4) << 4;
        fullMaxX = ((fullMaxX >> 4) << 4) + 15;
        fullMaxZ = ((fullMaxZ >> 4) << 4) + 15;

        int targetMinX = fullMinX, targetMaxX = fullMaxX;
        int targetMinZ = fullMinZ, targetMaxZ = fullMaxZ;

        // [功能 1] 强制全图导出 (Force Full Map):
        // - 关 (false): 导出用户在全屏大地图框选的区域，或当前大地图屏幕视野范围 (与已探索全图求交集)
        // - 开 (true):  忽略当前视野/框选范围，强制导出整个已探索世界的所有区块
        if (!MapRenderState::exportForceFullMap) {
            int clipMinX = MapRenderState::hasExportSelection ? MapRenderState::exportSelMinX : MapRenderState::exportViewMinX;
            int clipMaxX = MapRenderState::hasExportSelection ? MapRenderState::exportSelMaxX : MapRenderState::exportViewMaxX;
            int clipMinZ = MapRenderState::hasExportSelection ? MapRenderState::exportSelMinZ : MapRenderState::exportViewMinZ;
            int clipMaxZ = MapRenderState::hasExportSelection ? MapRenderState::exportSelMaxZ : MapRenderState::exportViewMaxZ;
            if (clipMinX > clipMaxX) std::swap(clipMinX, clipMaxX);
            if (clipMinZ > clipMaxZ) std::swap(clipMinZ, clipMaxZ);

            clipMinX = (clipMinX >> 4) << 4;
            clipMinZ = (clipMinZ >> 4) << 4;
            clipMaxX = ((clipMaxX >> 4) << 4) + 15;
            clipMaxZ = ((clipMaxZ >> 4) << 4) + 15;

            int interMinX = std::max(fullMinX, clipMinX);
            int interMaxX = std::min(fullMaxX, clipMaxX);
            int interMinZ = std::max(fullMinZ, clipMinZ);
            int interMaxZ = std::min(fullMaxZ, clipMaxZ);

            if (interMinX <= interMaxX && interMinZ <= interMaxZ) {
                targetMinX = interMinX;
                targetMaxX = interMaxX;
                targetMinZ = interMinZ;
                targetMaxZ = interMaxZ;
            }
        }

        info.minBlockX = targetMinX;
        info.maxBlockX = targetMaxX;
        info.minBlockZ = targetMinZ;
        info.maxBlockZ = targetMaxZ;
        info.areaW = std::max(1, targetMaxX - targetMinX + 1);
        info.areaH = std::max(1, targetMaxZ - targetMinZ + 1);
        info.hasValidPixels = true;

        if (MapRenderState::exportMultipleImages) {
            int span = REGION_SIZE; // 256x256 区域切片
            if (info.areaW <= REGION_SIZE && info.areaH <= REGION_SIZE) {
                span = std::max(64, std::min(info.areaW, info.areaH) / 2);
            }
            info.tileSpan = span;
            int tx = (info.areaW + span - 1) / span;
            int tz = (info.areaH + span - 1) / span;
            info.tileCount = std::max(1, tx * tz);
            int tileBlockW = std::min(info.areaW, span);
            int tileBlockH = std::min(info.areaH, span);
            int s = ComputeAutoLosslessPixelScale(tileBlockW, tileBlockH, true, MapRenderState::exportScaleDownSquare);
            info.effectivePixelScale = s;
            info.outW = tileBlockW * s;
            info.outH = tileBlockH * s;
        } else {
            info.tileCount = 1;
            int s = ComputeAutoLosslessPixelScale(info.areaW, info.areaH, false, MapRenderState::exportScaleDownSquare);
            info.effectivePixelScale = s;
            info.outW = info.areaW * s;
            info.outH = info.areaH * s;
        }

        s_lastForceFull = MapRenderState::exportForceFullMap;
        s_lastMulti = MapRenderState::exportMultipleImages;
        s_lastScaleDown = MapRenderState::exportScaleDownSquare;
        s_lastHasSel = MapRenderState::hasExportSelection;
        s_lastSelMinX = MapRenderState::exportSelMinX;
        s_lastSelMaxX = MapRenderState::exportSelMaxX;
        s_lastSelMinZ = MapRenderState::exportSelMinZ;
        s_lastSelMaxZ = MapRenderState::exportSelMaxZ;
        s_lastViewMinX = MapRenderState::exportViewMinX;
        s_lastViewMaxX = MapRenderState::exportViewMaxX;
        s_lastViewMinZ = MapRenderState::exportViewMinZ;
        s_lastViewMaxZ = MapRenderState::exportViewMaxZ;
        s_lastDimId = viewDim;
        s_lastCave = isCave;
        s_exportPreviewDirty = false;
        s_hasCachedPreview = true;
        s_cachedExportPreview = info;

        return s_cachedExportPreview;
    }

    static void ExecuteExportPNG() {
        try {
            if (g_cacheDir.empty()) {
                MapRenderState::exportResultType.store(2); // NOT_PREPARED
                MapRenderState::exportStage.store(2);
                return;
            }

            int viewDim = MapRenderState::GetEffectiveViewDimensionId();
            int currentDim = MapRenderState::currentDimensionId;
            bool isCave = (viewDim == 1) || (viewDim == 0 && MapRenderState::bigMapOverworldCave);
            bool forceFull = MapRenderState::exportForceFullMap;
            bool multipleImages = MapRenderState::exportMultipleImages;
            bool exportNight = MapRenderState::exportNighttime;
            bool openFolder = MapRenderState::exportOpenFolder;
            int scaleDownSquare = MapRenderState::exportScaleDownSquare;

            struct ExportRegionItem {
                int rx;
                int rz;
                std::vector<uint8_t> colors;
            };
            std::vector<ExportRegionItem> regions;

            // 1. 收集所有已加载及磁盘上的 region 数据
            {
                std::lock_guard<std::mutex> lock(g_cacheMutex);
                std::string dir = g_cacheDir + GetRegionSubdir(isCave);

                std::unordered_map<uint64_t, bool> seenHashes;
                for (const auto& pair : g_loadedRegions) {
                    if (IsCaveHash(pair.first) != isCave) continue;
                    if (pair.second != nullptr) {
                        int rx, rz;
                        DecodeRegionHash(pair.first, rx, rz);
                        bool hasPixel = false;
                        for (int i = 0; i < REGION_SIZE * REGION_SIZE; ++i) {
                            if (pair.second->colors[i * 4 + 3] >= 10) { hasPixel = true; break; }
                        }
                        if (hasPixel) {
                            ExportRegionItem item;
                            item.rx = rx;
                            item.rz = rz;
                            item.colors.resize(REGION_SIZE * REGION_SIZE * 4, 0);
                            ShadeRegionBuffer(pair.second, item.colors.data(), rx, rz, isCave, exportNight);
                            regions.push_back(std::move(item));
                        }
                        seenHashes[pair.first] = true;
                    }
                }

                // 同步补充磁盘上尚未完成异步加载的 region_*.bin
                if (std::filesystem::exists(dir)) {
                    for (const auto& entry : std::filesystem::directory_iterator(dir)) {
                        if (!entry.is_regular_file()) continue;
                        std::string filename = entry.path().filename().string();
                        if (filename.find("region_") != 0 || filename.find(".bin") == std::string::npos) continue;

                        int rx = 0, rz = 0;
                        size_t pos = 7;
                        bool negX = false;
                        if (pos < filename.size() && filename[pos] == '-') { negX = true; pos++; }
                        while (pos < filename.size() && filename[pos] >= '0' && filename[pos] <= '9') {
                            rx = rx * 10 + (filename[pos] - '0'); pos++;
                        }
                        if (negX) rx = -rx;
                        if (pos >= filename.size() || filename[pos] != '_') continue;
                        pos++;
                        bool negZ = false;
                        if (pos < filename.size() && filename[pos] == '-') { negZ = true; pos++; }
                        while (pos < filename.size() && filename[pos] >= '0' && filename[pos] <= '9') {
                            rz = rz * 10 + (filename[pos] - '0'); pos++;
                        }
                        if (negZ) rz = -rz;

                        uint64_t hash = GetRegionHash(rx, rz, isCave);
                        if (seenHashes.find(hash) != seenHashes.end()) continue;

                        RegionData tempRegion;
                        tempRegion.dimId = viewDim;
                        if (LoadRegionFromFile(entry.path().string(), tempRegion, isCave)) {
                            bool hasPixel = false;
                            for (int i = 0; i < REGION_SIZE * REGION_SIZE; ++i) {
                                if (tempRegion.colors[i * 4 + 3] >= 10) { hasPixel = true; break; }
                            }
                            if (hasPixel) {
                                ExportRegionItem item;
                                item.rx = rx;
                                item.rz = rz;
                                item.colors.resize(REGION_SIZE * REGION_SIZE * 4, 0);
                                ShadeRegionBuffer(&tempRegion, item.colors.data(), rx, rz, isCave, exportNight);
                                regions.push_back(std::move(item));
                            }
                        }
                    }
                }
            }

            if (regions.empty()) {
                MapRenderState::exportResultType.store(1); // EMPTY
                MapRenderState::exportStage.store(2);
                return;
            }

            // 2. 计算完整已探索世界包围盒
            int fullMinX = INT_MAX, fullMaxX = INT_MIN;
            int fullMinZ = INT_MAX, fullMaxZ = INT_MIN;
            for (const auto& reg : regions) {
                for (int lz = 0; lz < REGION_SIZE; ++lz) {
                    for (int lx = 0; lx < REGION_SIZE; ++lx) {
                        if (reg.colors[(lz * REGION_SIZE + lx) * 4 + 3] >= 10) {
                            int wx = reg.rx * REGION_SIZE + lx;
                            int wz = reg.rz * REGION_SIZE + lz;
                            if (wx < fullMinX) fullMinX = wx;
                            if (wx > fullMaxX) fullMaxX = wx;
                            if (wz < fullMinZ) fullMinZ = wz;
                            if (wz > fullMaxZ) fullMaxZ = wz;
                        }
                    }
                }
            }

            if (fullMinX > fullMaxX || fullMinZ > fullMaxZ) {
                MapRenderState::exportResultType.store(1); // EMPTY
                MapRenderState::exportStage.store(2);
                return;
            }

            fullMinX = (fullMinX >> 4) << 4;
            fullMinZ = (fullMinZ >> 4) << 4;
            fullMaxX = ((fullMaxX >> 4) << 4) + 15;
            fullMaxZ = ((fullMaxZ >> 4) << 4) + 15;

            int minBlockX = fullMinX, maxBlockX = fullMaxX;
            int minBlockZ = fullMinZ, maxBlockZ = fullMaxZ;

            // 强制全图导出: 关 -> 裁剪至当前框选区域或当前大地图视野范围
            if (!forceFull) {
                int clipMinX = MapRenderState::hasExportSelection ? MapRenderState::exportSelMinX : MapRenderState::exportViewMinX;
                int clipMaxX = MapRenderState::hasExportSelection ? MapRenderState::exportSelMaxX : MapRenderState::exportViewMaxX;
                int clipMinZ = MapRenderState::hasExportSelection ? MapRenderState::exportSelMinZ : MapRenderState::exportViewMinZ;
                int clipMaxZ = MapRenderState::hasExportSelection ? MapRenderState::exportSelMaxZ : MapRenderState::exportViewMaxZ;
                if (clipMinX > clipMaxX) std::swap(clipMinX, clipMaxX);
                if (clipMinZ > clipMaxZ) std::swap(clipMinZ, clipMaxZ);

                clipMinX = (clipMinX >> 4) << 4;
                clipMinZ = (clipMinZ >> 4) << 4;
                clipMaxX = ((clipMaxX >> 4) << 4) + 15;
                clipMaxZ = ((clipMaxZ >> 4) << 4) + 15;

                int interMinX = std::max(fullMinX, clipMinX);
                int interMaxX = std::min(fullMaxX, clipMaxX);
                int interMinZ = std::max(fullMinZ, clipMinZ);
                int interMaxZ = std::min(fullMaxZ, clipMaxZ);

                if (interMinX <= interMaxX && interMinZ <= interMaxZ) {
                    minBlockX = interMinX;
                    maxBlockX = interMaxX;
                    minBlockZ = interMinZ;
                    maxBlockZ = interMaxZ;
                }
            }

            long long fullW = (long long)maxBlockX - (long long)minBlockX + 1;
            long long fullH = (long long)maxBlockZ - (long long)minBlockZ + 1;
            if (fullW <= 0 || fullH <= 0) {
                MapRenderState::exportResultType.store(1);
                MapRenderState::exportStage.store(2);
                return;
            }

            // 构建 region 快速查找表
            std::unordered_map<uint64_t, size_t> regLookup;
            for (size_t i = 0; i < regions.size(); ++i) {
                regLookup[GetRegionHash(regions[i].rx, regions[i].rz, false)] = i;
            }

            auto sampleRawWorldPixel = [&](int wx, int wz, uint8_t& outR, uint8_t& outG, uint8_t& outB, uint8_t& outA) {
                int rx = (wx < 0 ? (wx + 1) / REGION_SIZE - 1 : wx / REGION_SIZE);
                int rz = (wz < 0 ? (wz + 1) / REGION_SIZE - 1 : wz / REGION_SIZE);
                auto it = regLookup.find(GetRegionHash(rx, rz, false));
                if (it == regLookup.end()) {
                    outR = outG = outB = outA = 0;
                    return;
                }
                const auto& reg = regions[it->second];
                int lx = wx - rx * REGION_SIZE;
                int lz = wz - rz * REGION_SIZE;
                int idx = (lz * REGION_SIZE + lx) * 4;
                outR = reg.colors[idx + 0];
                outG = reg.colors[idx + 1];
                outB = reg.colors[idx + 2];
                outA = reg.colors[idx + 3];
            };

            // 自动计算最大化无损整数像素倍率 (1方块 = pixelScale x pixelScale 像素，最高达 32x32 像素/方块)
            int pixelScale = ComputeAutoLosslessPixelScale((int)fullW, (int)fullH, multipleImages, scaleDownSquare);

            // 生成时间戳
            auto now = std::chrono::system_clock::now();
            std::time_t now_c = std::chrono::system_clock::to_time_t(now);
            std::tm tm_buf{};
            localtime_s(&tm_buf, &now_c);
            std::ostringstream tsStream;
            tsStream << std::put_time(&tm_buf, "%Y-%m-%d_%H.%M.%S");
            std::string timestamp = tsStream.str();

            std::filesystem::path exportRoot = std::filesystem::path("mods/ChiyanMap/data/export");
            std::filesystem::create_directories(exportRoot);

            if (!multipleImages) {
                if (fullW > 16384LL || fullH > 16384LL) {
                    MapRenderState::exportResultType.store(3); // TOO_BIG
                    MapRenderState::exportStage.store(2);
                    return;
                }

                int outW = 0;
                int outH = 0;
                std::vector<uint8_t> outBuf;
                while (pixelScale >= 1) {
                    long long w64 = fullW * (long long)pixelScale;
                    long long h64 = fullH * (long long)pixelScale;
                    if (w64 <= 16384LL && h64 <= 16384LL && w64 * h64 <= 268435456LL) {
                        try {
                            outBuf.resize((size_t)w64 * (size_t)h64 * 4);
                            outW = (int)w64;
                            outH = (int)h64;
                            break;
                        } catch (const std::bad_alloc&) {
                            outBuf.clear();
                            outBuf.shrink_to_fit();
                        }
                    }
                    pixelScale--;
                }

                if (outW <= 0 || outH <= 0 || outBuf.empty()) {
                    MapRenderState::exportResultType.store(4); // OUT_OF_MEMORY
                    MapRenderState::exportStage.store(2);
                    return;
                }

                // 使用与游戏内全屏大地图完全一致的深色背景 RGB(20, 20, 20, 255)，消除看图软件放大时的透明边缘色晕
                uint32_t* buf32 = reinterpret_cast<uint32_t*>(outBuf.data());
                size_t totalPixels = (size_t)outW * (size_t)outH;
                std::fill(buf32, buf32 + totalPixels, 0xFF141414u);

                // 将每个世界方块以最近邻整数倍无损填充为 pixelScale x pixelScale 的纯色像素块
                bool exportHighlights = MapRenderState::exportIncludeHighlights;
                bool exportSlime = exportHighlights && MapRenderState::showSlimeChunks && (viewDim == 0);
                bool exportGrid = exportHighlights && MapRenderState::showChunkGrid;
                for (int lz = 0; lz < (int)fullH; ++lz) {
                    int wz = minBlockZ + lz;
                    int chZ = (wz < 0 ? (wz + 1) / 16 - 1 : wz / 16);
                    bool isChunkEdgeZ = exportGrid && (((wz % 16) + 16) % 16 == 0);
                    for (int lx = 0; lx < (int)fullW; ++lx) {
                        int wx = minBlockX + lx;
                        uint8_t r, g, b, a;
                        sampleRawWorldPixel(wx, wz, r, g, b, a);
                        if (a >= 10) {
                            if (exportSlime) {
                                int chX = (wx < 0 ? (wx + 1) / 16 - 1 : wx / 16);
                                if (ChiyanMap::WorldGen::BedrockStructureFinder::IsSlimeChunk({static_cast<std::int64_t>(chX), static_cast<std::int64_t>(chZ)})) {
                                    r = (uint8_t)(r * 0.65f + 105.0f * 0.35f);
                                    g = (uint8_t)(g * 0.65f + 214.0f * 0.35f);
                                    b = (uint8_t)(b * 0.65f + 99.0f * 0.35f);
                                }
                            }
                            uint32_t rgba = (uint32_t)r | ((uint32_t)g << 8) | ((uint32_t)b << 16) | 0xFF000000u;
                            int basePx = lx * pixelScale;
                            int basePz = lz * pixelScale;
                            for (int sz = 0; sz < pixelScale; ++sz) {
                                uint32_t* rowPtr = buf32 + (size_t)(basePz + sz) * (size_t)outW + (size_t)basePx;
                                std::fill(rowPtr, rowPtr + pixelScale, rgba);
                            }
                            if (exportGrid) {
                                bool isChunkEdgeX = (((wx % 16) + 16) % 16 == 0);
                                if (isChunkEdgeZ) {
                                    uint32_t* edgeRow = buf32 + (size_t)basePz * (size_t)outW + (size_t)basePx;
                                    for (int sx = 0; sx < pixelScale; ++sx) {
                                        uint32_t px = edgeRow[sx];
                                        uint8_t er = (uint8_t)(((px) & 0xFF) * 0.55f + 255.0f * 0.45f);
                                        uint8_t eg = (uint8_t)(((px >> 8) & 0xFF) * 0.55f + 255.0f * 0.45f);
                                        uint8_t eb = (uint8_t)(((px >> 16) & 0xFF) * 0.55f + 255.0f * 0.45f);
                                        edgeRow[sx] = (uint32_t)er | ((uint32_t)eg << 8) | ((uint32_t)eb << 16) | 0xFF000000u;
                                    }
                                }
                                if (isChunkEdgeX) {
                                    for (int sz = 0; sz < pixelScale; ++sz) {
                                        uint32_t& px = buf32[(size_t)(basePz + sz) * (size_t)outW + (size_t)basePx];
                                        uint8_t er = (uint8_t)(((px) & 0xFF) * 0.55f + 255.0f * 0.45f);
                                        uint8_t eg = (uint8_t)(((px >> 8) & 0xFF) * 0.55f + 255.0f * 0.45f);
                                        uint8_t eb = (uint8_t)(((px >> 16) & 0xFF) * 0.55f + 255.0f * 0.45f);
                                        px = (uint32_t)er | ((uint32_t)eg << 8) | ((uint32_t)eb << 16) | 0xFF000000u;
                                    }
                                }
                            }
                        }
                    }
                }

                std::string modeTag = forceFull ? "_full" : "_view";
                std::string baseName = timestamp + modeTag + "_x" + std::to_string(minBlockX) + "_z" + std::to_string(minBlockZ) +
                                       "_" + std::to_string(outW) + "x" + std::to_string(outH);
                std::filesystem::path outPath = exportRoot / (baseName + ".png");
                int suffix = 1;
                while (std::filesystem::exists(outPath)) {
                    suffix++;
                    outPath = exportRoot / (baseName + "_" + std::to_string(suffix) + ".png");
                }

                if (!SaveRGBAToPNG(outPath, outBuf.data(), outW, outH)) {
                    MapRenderState::exportResultType.store(5); // IO_EXCEPTION
                    MapRenderState::exportStage.store(2);
                    return;
                }

                std::filesystem::path absFolder = std::filesystem::absolute(exportRoot);
                {
                    std::lock_guard<std::mutex> lk(MapRenderState::exportResultMutex);
                    MapRenderState::exportResultPath = outPath.string();
                }
                MapRenderState::exportResultType.store(0); // SUCCESS
                MapRenderState::exportStage.store(2);
                if (openFolder && !s_exportAbort.load()) {
                    ShellExecuteW(nullptr, L"open", absFolder.wstring().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                }
            } else {
                // 多张无缩放图像模式 (Multiple Unscaled Images) + 多线程并行急速导出 + 支持终止与清空
                std::filesystem::path multiFolder = exportRoot / timestamp;
                int folderSuffix = 1;
                while (std::filesystem::exists(multiFolder)) {
                    folderSuffix++;
                    multiFolder = exportRoot / (timestamp + "_" + std::to_string(folderSuffix));
                }
                std::filesystem::create_directories(multiFolder);

                int tileSpan = REGION_SIZE;
                if (fullW <= REGION_SIZE && fullH <= REGION_SIZE) {
                    tileSpan = std::max(64, (int)std::min(fullW, fullH) / 2);
                }
                int tilesX = (int)((fullW + tileSpan - 1) / tileSpan);
                int tilesZ = (int)((fullH + tileSpan - 1) / tileSpan);

                struct ActiveTileTask {
                    int tx, tz;
                    int tileMinX, tileMinZ;
                    int tileW, tileH;
                };
                std::vector<ActiveTileTask> activeTasks;

                // 1. 预扫描分片：筛选出所有实际包含已探索像素的分片任务
                for (int tz = 0; tz < tilesZ && !s_exportAbort.load(); ++tz) {
                    for (int tx = 0; tx < tilesX && !s_exportAbort.load(); ++tx) {
                        int tileMinX = minBlockX + tx * tileSpan;
                        int tileMinZ = minBlockZ + tz * tileSpan;
                        int tileW = (int)std::min<long long>(tileSpan, (long long)maxBlockX - tileMinX + 1);
                        int tileH = (int)std::min<long long>(tileSpan, (long long)maxBlockZ - tileMinZ + 1);
                        if (tileW <= 0 || tileH <= 0) continue;

                        bool tileHasPixels = false;
                        for (int lz = 0; lz < tileH && !tileHasPixels; ++lz) {
                            for (int lx = 0; lx < tileW; ++lx) {
                                uint8_t r, g, b, a;
                                sampleRawWorldPixel(tileMinX + lx, tileMinZ + lz, r, g, b, a);
                                if (a >= 10) {
                                    tileHasPixels = true;
                                    break;
                                }
                            }
                        }
                        if (tileHasPixels) {
                            activeTasks.push_back({tx, tz, tileMinX, tileMinZ, tileW, tileH});
                        }
                    }
                }

                if (activeTasks.empty()) {
                    std::error_code ec;
                    std::filesystem::remove_all(multiFolder, ec);
                    MapRenderState::exportResultType.store(1); // EMPTY
                    MapRenderState::exportStage.store(2);
                    return;
                }

                // 2. 初始化进度条原子计数器
                MapRenderState::exportTotalTiles.store((int)activeTasks.size());
                MapRenderState::exportCompletedTiles.store(0);

                // 3. 多线程并行导出分片图片，大幅加快导出速度
                unsigned int hwThreads = std::thread::hardware_concurrency();
                int numWorkers = std::clamp((int)hwThreads, 2, 6);
                if (numWorkers > (int)activeTasks.size()) numWorkers = (int)activeTasks.size();

                std::atomic<size_t> nextTaskIdx{0};
                std::atomic<int> exportedCount{0};

                auto workerFunc = [&]() {
                    while (!MapRenderState::exportCancelRequested.load() && !s_exportAbort.load()) {
                        size_t taskIdx = nextTaskIdx.fetch_add(1);
                        if (taskIdx >= activeTasks.size()) break;
                        const auto& task = activeTasks[taskIdx];

                        int tileScale = ComputeAutoLosslessPixelScale(task.tileW, task.tileH, true, scaleDownSquare);
                        int tileOutW = 0;
                        int tileOutH = 0;
                        std::vector<uint8_t> tileBuf;
                        while (tileScale >= 1) {
                            long long w64 = (long long)task.tileW * tileScale;
                            long long h64 = (long long)task.tileH * tileScale;
                            if (w64 <= 16384LL && h64 <= 16384LL) {
                                try {
                                    tileBuf.resize((size_t)w64 * (size_t)h64 * 4);
                                    tileOutW = (int)w64;
                                    tileOutH = (int)h64;
                                    break;
                                } catch (const std::bad_alloc&) {
                                    tileBuf.clear();
                                    tileBuf.shrink_to_fit();
                                }
                            }
                            tileScale--;
                        }

                        if (tileOutW > 0 && tileOutH > 0 && !tileBuf.empty()) {
                            uint32_t* tileBuf32 = reinterpret_cast<uint32_t*>(tileBuf.data());
                            std::fill(tileBuf32, tileBuf32 + (size_t)tileOutW * (size_t)tileOutH, 0xFF141414u);

                            for (int lz = 0; lz < task.tileH; ++lz) {
                                for (int lx = 0; lx < task.tileW; ++lx) {
                                    uint8_t r, g, b, a;
                                    sampleRawWorldPixel(task.tileMinX + lx, task.tileMinZ + lz, r, g, b, a);
                                    if (a >= 10) {
                                        uint32_t rgba = (uint32_t)r | ((uint32_t)g << 8) | ((uint32_t)b << 16) | 0xFF000000u;
                                        int basePx = lx * tileScale;
                                        int basePz = lz * tileScale;
                                        for (int sz = 0; sz < tileScale; ++sz) {
                                            uint32_t* rowPtr = tileBuf32 + (size_t)(basePz + sz) * (size_t)tileOutW + (size_t)basePx;
                                            std::fill(rowPtr, rowPtr + tileScale, rgba);
                                        }
                                    }
                                }
                            }

                            if (!MapRenderState::exportCancelRequested.load()) {
                                std::string tileFile = std::to_string(task.tx) + "_" + std::to_string(task.tz) +
                                                       "_x" + std::to_string(task.tileMinX) + "_z" + std::to_string(task.tileMinZ) + ".png";
                                if (SaveRGBAToPNG(multiFolder / tileFile, tileBuf.data(), tileOutW, tileOutH)) {
                                    exportedCount.fetch_add(1);
                                }
                            }
                        }

                        MapRenderState::exportCompletedTiles.fetch_add(1);
                    }
                };

                std::vector<std::thread> workers;
                workers.reserve(numWorkers);
                for (int w = 0; w < numWorkers; ++w) {
                    workers.emplace_back(workerFunc);
                }
                for (auto& th : workers) {
                    if (th.joinable()) th.join();
                }

                // [退出崩溃修复] 退出阶段直接收尾，不删除已导出的图片目录
                if (s_exportAbort.load()) {
                    MapRenderState::exportStage.store(2);
                    return;
                }

                // 4. 若导出过程中玩家点击了“终止并清空”，立即清空刚刚导出的图片并删除文件夹
                if (MapRenderState::exportCancelRequested.load()) {
                    std::error_code ec;
                    std::filesystem::remove_all(multiFolder, ec);
                    MapRenderState::exportResultType.store(6); // 6 = CANCELED
                    MapRenderState::exportStage.store(2);
                    return;
                }

                if (exportedCount.load() == 0) {
                    std::error_code ec;
                    std::filesystem::remove_all(multiFolder, ec);
                    MapRenderState::exportResultType.store(5); // IO_EXCEPTION
                    MapRenderState::exportStage.store(2);
                    return;
                }

                std::filesystem::path absFolder = std::filesystem::absolute(multiFolder);
                {
                    std::lock_guard<std::mutex> lk(MapRenderState::exportResultMutex);
                    MapRenderState::exportResultPath = multiFolder.string() + " (" + std::to_string(exportedCount.load()) + " PNGs)";
                }
                MapRenderState::exportResultType.store(0); // SUCCESS
                MapRenderState::exportStage.store(2);
                if (openFolder && !s_exportAbort.load()) {
                    ShellExecuteW(nullptr, L"open", absFolder.wstring().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                }
            }
        } catch (const std::bad_alloc&) {
            MapRenderState::exportResultType.store(4); // OUT_OF_MEMORY
            MapRenderState::exportStage.store(2);
        } catch (...) {
            MapRenderState::exportResultType.store(5); // IO_EXCEPTION
            MapRenderState::exportStage.store(2);
        }
    }

    void TriggerExportMapToPNG() {
        if (s_exportAbort.load() || MapRenderState::g_isShuttingDown.load()) return;
        int stage = MapRenderState::exportStage.load();
        if (stage == 1) return; // 已经在导出中
        MapRenderState::exportCancelRequested.store(false);
        MapRenderState::exportTotalTiles.store(0);
        MapRenderState::exportCompletedTiles.store(0);
        MapRenderState::exportStage.store(1);
        MapRenderState::exportResultType.store(-1);

        // [退出崩溃修复] 保留线程句柄供 Shutdown() join，不再 detach。
        std::lock_guard<std::mutex> lk(s_exportThreadMutex);
        if (s_exportThread) {
            if (s_exportThread->joinable()) s_exportThread->join();
            s_exportThread = nullptr;
        }
        s_exportThread = new std::thread(ExecuteExportPNG);
    }
}
