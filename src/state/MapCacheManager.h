#pragma once
#include <cstdint>
#include <string>
#include <unordered_map>
#include <mutex>
#include <thread>
#include <atomic>
#include <vector>
#include <semaphore>
#include <algorithm>
#include "state/MapRenderState.h"
#include <mc/deps/core/math/Color.h>

namespace MapCacheManager {
    constexpr int REGION_SIZE = 256;

    // [生物群系单元格] 4x4 方块为一个生物群系单元格 (与基岩版 biome 数据分辨率一致)
    constexpr int BIOME_CELL_SIZE = 4;
    constexpr int BIOME_CELLS_PER_REGION = REGION_SIZE / BIOME_CELL_SIZE; // 64
    constexpr uint8_t BIOME_INDEX_UNKNOWN = 255;
    constexpr int16_t HEIGHT_UNKNOWN = -32000;

    struct RegionData {
        uint8_t colors[REGION_SIZE * REGION_SIZE * 4] = {0};
        int16_t heights[REGION_SIZE * REGION_SIZE];              // 地表Y缓存, 供传送时查询
        uint8_t lightLevels[REGION_SIZE * REGION_SIZE];          // 打包光照缓存: (skyLight << 4) | blockLight
        std::vector<std::string> biomeTable;                    // 生物群系名称表 (去重)
        uint8_t biomeCells[BIOME_CELLS_PER_REGION * BIOME_CELLS_PER_REGION] = {0}; // 生物群系索引
        uint64_t renderedChunks[4] = {0, 0, 0, 0};               // 256 bits: 已准确渲染并锁定的 16x16 区块位图 (16x16 区块/区域)
        bool dirty = false;
        bool textureDirty = true;
        int dimId = -1;                                         // 所属维度 ID (0=Overworld, 1=Nether, 2=End)
        std::string saveDir = "";                               // 所属持久化目录 (带尾部分隔符)
        uint64_t lastAccessTick = 0;                            // 最近访问逻辑时钟 (供 Max Loaded Regions LRU 内存淘汰使用)

        RegionData() {
            std::fill(std::begin(heights), std::end(heights), HEIGHT_UNKNOWN);
            std::fill(std::begin(lightLevels), std::end(lightLevels), (uint8_t)0xF0);
        }

        bool IsChunkRendered(int localCx, int localCz) const {
            if (localCx < 0 || localCx >= 16 || localCz < 0 || localCz >= 16) return false;
            int bit = localCz * 16 + localCx;
            return (renderedChunks[bit >> 6] & (1ULL << (bit & 63))) != 0;
        }

        void SetChunkRendered(int localCx, int localCz, bool rendered) {
            if (localCx < 0 || localCx >= 16 || localCz < 0 || localCz >= 16) return;
            int bit = localCz * 16 + localCx;
            if (rendered) {
                renderedChunks[bit >> 6] |= (1ULL << (bit & 63));
            } else {
                renderedChunks[bit >> 6] &= ~(1ULL << (bit & 63));
            }
        }
    };

    // [生物群系条目] 扫描时采集, 批量写入缓存
    struct BiomeEntry {
        int cellWorldX;
        int cellWorldZ;
        std::string name;
    };

    // [洞穴隔离] 用最高位(bit63)区分地表/洞穴, 同一区域在两种模式下
    // 使用独立的缓存条目与独立磁盘文件(surface/ 与 cave/), 避免相互污染。
    // rx 被限制为 31 位 (bits 0-30, 符号位=bit30), 支持到 ±2^30 区域坐标,
    // 远超 Minecraft 最大 ±117000 区域需求, 不会与 bit63 冲突。
    inline uint64_t GetRegionHash(int rx, int rz, bool isCave = false) {
        uint64_t h = ((uint64_t)((uint32_t)rx & 0x7FFFFFFFu) << 32) | (uint32_t)rz;
        if (isCave) h |= 0x8000000000000000ULL;
        return h;
    }
    inline bool IsCaveHash(uint64_t h) {
        return (h & 0x8000000000000000ULL) != 0;
    }
    // 从哈希还原 (rx,rz)，并清除洞穴位(bit63)
    inline void DecodeRegionHash(uint64_t h, int& rx, int& rz) {
        uint32_t rx_raw = (uint32_t)((h >> 32) & 0x7FFFFFFFu);
        if (rx_raw & 0x40000000u) rx_raw |= 0x80000000u; // 符号扩展 31→32 位
        rx = (int)(int32_t)rx_raw;
        rz = (int)(int32_t)(uint32_t)(h & 0xFFFFFFFFu);
    }

    // [四叉树多级金字塔 BranchLeveledRegion]
    // level=1: 2x2 区域合并 (512x512 方块 -> 256x256 纹理)
    // level=2: 4x4 区域合并 (1024x1024 方块 -> 256x256 纹理)
    inline uint64_t GetBranchHash(int level, int brx, int brz, bool isCave = false) {
        uint64_t h = ((uint64_t)((uint32_t)brx & 0x1FFFFFFFu) << 32) | (uint32_t)brz;
        h |= ((uint64_t)(level & 0x3) << 61);
        if (isCave) h |= 0x8000000000000000ULL;
        return h;
    }
    inline void DecodeBranchHash(uint64_t h, int& level, int& brx, int& brz, bool& isCave) {
        isCave = (h & 0x8000000000000000ULL) != 0;
        level = (int)((h >> 61) & 0x3);
        uint32_t rx_raw = (uint32_t)((h >> 32) & 0x1FFFFFFFu);
        if (rx_raw & 0x10000000u) rx_raw |= 0xE0000000u; // 符号扩展 29→32 位
        brx = (int)(int32_t)rx_raw;
        brz = (int)(int32_t)(uint32_t)(h & 0xFFFFFFFFu);
    }

    extern std::unordered_map<uint64_t, RegionData*> g_loadedRegions;
    extern std::vector<uint64_t> g_loadQueue; // [性能核心] 异步加载请求队列
    extern std::mutex g_cacheMutex;
    extern std::atomic<bool> g_running;
    extern std::atomic<uint64_t> g_accessTickCounter;
    extern std::thread* g_ioThread;
    extern std::binary_semaphore g_ioDone;
    extern std::string g_cacheDir;

    // 构造 region 文件所在子目录：
    //   - 所有维度的地表 (非 cave): 直接存放在 dim_<n>/ 下 (region_*.bin 位于 dim_<n>/)
    //     主世界历史文件即已按此布局，迁移/读取统一走 dim_<n>/ 以避免旧地表地图失效
    //   - 洞穴: 存放在 dim_<n>/cave/ 下
    inline std::string GetRegionSubdir(bool isCave) {
        return isCave ? "cave/" : "";
    }

    // [生物群系合法性检查] 严格核实该生物群系是否属于指定维度，防止跨维度写入污染
    inline bool IsValidBiomeForDimension(int dimId, const std::string& rawBiomeName) {
        std::string name = rawBiomeName;
        size_t colon = name.find(':');
        if (colon != std::string::npos) name = name.substr(colon + 1);

        if (dimId == 1) { // 下界
            return (name == "nether_wastes" || name == "hell" ||
                    name == "crimson_forest" || name == "warped_forest" ||
                    name == "soulsand_valley" || name == "basalt_deltas");
        } else if (dimId == 2) { // 末地
            return (name == "the_end" || name == "end_highlands" ||
                    name == "end_medium_island" || name == "end_low_island" ||
                    name == "end_barrens" || name == "small_end_islands");
        } else if (dimId == 0) { // 主世界
            if (name == "nether_wastes" || name == "hell" ||
                name == "crimson_forest" || name == "warped_forest" ||
                name == "soulsand_valley" || name == "basalt_deltas" ||
                name == "the_end" || name == "end_highlands" ||
                name == "end_medium_island" || name == "end_low_island" ||
                name == "end_barrens" || name == "small_end_islands") {
                return false;
            }
            return true;
        }
        return true;
    }

    void Init();
    void Shutdown();
    void UpdateFromScan(int targetDim, int centerX, int centerZ, mce::Color scanColors[MAP_DATA_SIZE][MAP_DATA_SIZE], float scanHeights[MAP_DATA_SIZE][MAP_DATA_SIZE], bool isCave = false, uint8_t (*scanLights)[MAP_DATA_SIZE] = nullptr, const std::vector<uint64_t>* completedChunks = nullptr);
    bool IsChunkLocked(int chunkX, int chunkZ, bool isCave);
    void UnlockChunksNearBlock(int worldX, int worldZ);
    // [解除全部已加载区域区块锁] 切换花草/染色玻璃/色彩模式/群系过渡/高度图等影响采样结果的设置时调用
    void UnlockAllLoadedChunks();
    bool FetchRegionTextureData(uint64_t hash, uint8_t* outBuffer, bool forceCopy = false);

    // [四叉树多级金字塔] 检查并烘焙降采样分支纹理 (Level 1 = 2x2 区域, Level 2 = 4x4 区域)
    bool IsBranchPyramidDirty(uint64_t branchHash);
    uint32_t GetBranchDirtyVersion();
    void GetDirtyBranchSet(std::unordered_set<uint64_t>& outSet, uint32_t& outVersion);
    bool FetchBranchPyramidTextureData(uint64_t branchHash, uint8_t* outBuffer, bool forceCopy = false);
    void MarkBranchPyramidDirtyForRegion(int rx, int rz, bool isCave);

    // [大地图渲染极速优化核心]
    // 检查指定区域在磁盘上或当前内存中是否真实存在
    bool HasRegionOnDisk(uint64_t hash);
    // 快速获取视口范围内真实存在的所有区域哈希
    void GetExistingRegionHashesInView(int minRx, int maxRx, int minRz, int maxRz, bool isCave, std::vector<uint64_t>& outHashes);
    // 快速获取视口范围内真实存在的分支哈希集合
    void GetExistingBranchHashesInView(int minRx, int maxRx, int minRz, int maxRz, int pyramidLevel, bool isCave, std::vector<uint64_t>& outBranchHashes);
    // 提取待更新到 GPU 显存的脏区域哈希列表
    void PopDirtyTextureHashes(std::vector<uint64_t>& outHashes, size_t maxCount = 16);

    // [新增] 当 GPU 繁忙时，退回纹理更新请求
    void MarkTextureDirty(uint64_t hash);
    // [新增] 当光影/昼夜参数变化时，标记所有已加载区域重新烘焙纹理
    void MarkAllLoadedRegionsDirty();

    // [区域重载与转换操作]
    // 重载所有区域 (MapFullReloader): 从磁盘重新加载当前维度的所有区域并触发重新扫描与烘焙
    int ReloadAllRegions();
    // 重载当前视野区域 (Reload Viewed Regions): 重新从磁盘加载当前大地图视口范围内的区域并触发重扫
    int ReloadViewedRegions(int minRx, int maxRx, int minRz, int maxRz, bool isCave);
    // 转换/另存所有区域为独立地图副本 (Convert All Regions -> cm_converted)
    bool ConvertAllRegionsToMap(std::string& outNewMapId, std::string& outNewMapName, int& outCopiedFiles);

    // [文件存储与合并接口] 供外部模块(如世界存档扫描器)读取和持久化独立 RegionData
    bool LoadRegionFromFile(const std::string& filePath, RegionData& reg, bool isCave);
    bool SaveRegionToFile(const std::string& filePath, const RegionData& reg);
    void RegisterExternalSavedRegion(uint64_t hash, int rx, int rz, bool isCave, const RegionData* updatedData = nullptr);

    // [多级缓存架构统计与跨进程文件锁状态]
    size_t GetLoadedRegionCount();
    bool HasAnyRegionData();
    bool IsCacheLockedByAnotherProcess();

    // [新增] 跨界热重载引擎
    void SwitchWorld(const std::string& worldId, int dimensionId, const std::string& targetMapId = "");

    // [新增] 多世界/子世界地图实例管理切换
    void SwitchMap(const std::string& mapId);
    std::string GetCurrentLoadedMapId();

    // [新增] 获取当前正在加载/浏览的维度 ID
    int GetLoadedDimensionId();

    // [新增] 切换浏览维度 (专供全屏大地图快速切换不同维度)
    void SwitchViewDimension(int dimensionId);

    // [新增] 生物群系缓存写入 (从扫描数据批量写入)
    void UpdateBiomesFromScan(int targetDim, const std::vector<BiomeEntry>& entries);

    // [新增] 地表Y缓存查询 (供传送时使用)
    // isCave=true 时查询洞穴/下界缓存数据 (dim_<n>/cave/)
    int16_t GetCachedSurfaceHeight(int worldX, int worldZ, bool isCave = false);

    // [新增] 缓存水域检测 (供传送/标点判定水面使用)
    bool IsCachedWater(int worldX, int worldZ, bool isCave = false);

    // [新增] 生物群系缓存查询 (供大地图悬停显示)
    bool GetCachedBiomeName(int worldX, int worldZ, std::string& outName);

    // [小地图极速装载与防黑块核心] 从缓存预填充 513x513 小地图网格
    // centerX, centerZ: 小地图中心世界坐标
    // outColors: 目标颜色网格 (mce::Color)
    // outHeights: 目标高度网格 (float)
    // isCave: 是否为洞穴/下界模式
    // onlyIfMissing: 若为 true，仅填充未探索/透明像素 (alpha <= 0.01f)，保留已有数据
    // outTextureData: 可选，直接预填充 DX11 纹理字节缓冲 (RGBA8)，实现 0 延迟秒开
    // outLights: 可选，同步预填充光照网格
    void PrefillMapGrid(int centerX, int centerZ, 
                        mce::Color outColors[MAP_DATA_SIZE][MAP_DATA_SIZE], 
                        float outHeights[MAP_DATA_SIZE][MAP_DATA_SIZE], 
                        bool isCave, 
                        bool onlyIfMissing = false,
                        uint8_t* outTextureData = nullptr,
                        uint8_t (*outLights)[MAP_DATA_SIZE] = nullptr);

    // [PNG导出] 实时预览计算结果 (供 ImGui 面板动态展示无损放大倍率与输出尺寸)
    struct ExportPreviewInfo {
        int minBlockX = 0, maxBlockX = 0;
        int minBlockZ = 0, maxBlockZ = 0;
        int areaW = 0, areaH = 0;
        int effectivePixelScale = 4; // 实际生效的单方块无损像素倍率 (1方块 = SxS像素)
        int outW = 0, outH = 0;      // 输出总像素宽高 (单图模式) 或 单张分片最大像素宽高 (多图模式)
        int tileCount = 1;
        int tileSpan = 256;
        bool hasValidPixels = false;
    };
    ExportPreviewInfo GetExportPreviewInfo();

    // [PNG导出] 刷新/失效预览参数计算缓存
    void InvalidateExportPreview();

    // [PNG导出] 异步导出当前世界/维度地图为 PNG
    void TriggerExportMapToPNG();
}
