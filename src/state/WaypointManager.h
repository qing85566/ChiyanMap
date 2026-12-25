#pragma once
#include <string>
#include <vector>
#include <set>
#include <mutex>
#include <cstdint>
#include <mc/deps/core/math/Color.h>

struct Waypoint {
    std::string id;      // 内部唯一 ID
    std::string name;    // 玩家自定义名称
    int x;
    int y;
    int z;
    float r, g, b;       // 颜色 (0.0~1.0)
    bool enabled;        // 是否在地图上显示
    int dimId;           // 维度: 0=主世界 1=下界 2=末地
    bool pinned = false; // 是否置顶
    bool isTemporary = false; // 是否为临时路径点 (全局唯一，每次新建覆盖旧的)
    std::string folder = ""; // 所属文件夹（空表示未分类）
    std::string set = "gui.chiyan_default"; // [P3] 所属集合 (默认 "gui.chiyan_default")
    uint64_t createdAt = 0;  // 创建时间戳（毫秒）
    int order = 0;           // 手动排序次序
    mutable int8_t isCave = -1; // 主世界层级: -1=自动判定, 0=地表之上, 1=洞穴内
    bool showBeaconBeam = true; // 是否单独显示该路径点的 3D 信标光柱

    // 构造函数
    Waypoint() : x(0), y(0), z(0), r(1.f), g(1.f), b(1.f), enabled(true), dimId(0), pinned(false), isTemporary(false), folder(""), set("gui.chiyan_default"), createdAt(0), order(0), isCave(-1), showBeaconBeam(true) {}
};

namespace WaypointManager {
    extern std::vector<Waypoint> g_waypoints;
    extern std::set<std::string> g_customFolders;
    extern std::set<std::string> g_customSets;
    extern std::mutex g_wpMutex;
    extern Waypoint g_lastDeletedWaypoint;
    extern bool g_hasDeletedWaypoint;
    extern std::vector<Waypoint> g_deletedWaypoints;

    void Init();
    void SaveWaypoints();
    void LoadWaypoints();

    // 增删查改接口
    std::string AddWaypoint(const std::string& name, int x, int y, int z, float r, float g, float b, int dimId = -1, bool pinned = false, const std::string& folder = "", int8_t isCave = -1, const std::string& set = "gui.chiyan_default", bool showBeaconBeam = true);
    void RemoveWaypoint(const std::string& id);
    void RemoveWaypoints(const std::set<std::string>& ids);
    void ToggleWaypoint(const std::string& id);
    void ToggleWaypointPin(const std::string& id);
    void SetAllWaypointsEnabled(bool enabled, const std::vector<std::string>& targetIds = {});
    void SetWaypointsEnabled(bool enabled, const std::set<std::string>& targetIds);
    void UpdateWaypoint(const std::string& id, const std::string& name, int x, int y, int z, float r, float g, float b, bool enabled, bool pinned = false, const std::string& folder = "", int8_t isCave = -1, int dimId = -1, const std::string& set = "gui.chiyan_default", bool showBeaconBeam = true);
    bool RestoreLastDeletedWaypoint();
    int GetDeletedWaypointCount();
    std::string GetLastDeletedWaypointName();
    int GetWaypointCount();

    // 临时路径点接口 (单例临时路径点，重复设置自动更新)
    std::string SetTemporaryWaypoint(int x, int y, int z, int dimId = -1, int8_t isCave = -1);
    void ClearTemporaryWaypoint();
    bool HasTemporaryWaypoint();

    // 手动排序接口
    void SwapWaypointOrder(const std::string& id1, const std::string& id2);
    void MoveWaypointToIndex(const std::string& srcId, const std::string& targetId);

    // 文件夹管理接口
    std::vector<std::string> GetFolders();
    void AddFolder(const std::string& folderName);
    void RenameFolder(const std::string& oldName, const std::string& newName);
    void DeleteFolder(const std::string& folderName);

    // [P3] 路径点集合管理接口 (Waypoint Sets System)
    std::vector<std::string> GetWaypointSets();
    void AddWaypointSet(const std::string& setName);
    void RenameWaypointSet(const std::string& oldName, const std::string& newName);
    void DeleteWaypointSet(const std::string& setName);
    int ClearWaypointSet(const std::string& setName);
    int TransferWaypointsToSet(const std::string& fromSet, const std::string& toSet, const std::set<std::string>& ids = {});
    int ScaleWaypointsInSet(const std::string& setName, int dimFilter, bool multiply);
    struct ParsedSharedWaypoint {
        std::string name;
        int x = 0;
        int y = 64;
        int z = 0;
        int dimId = -1;
        size_t matchStart = std::string::npos;
        size_t matchEnd = std::string::npos;
    };
    bool ParseSharedWaypoint(const std::string& text, ParsedSharedWaypoint& out);
    bool ParseAndAddSharedWaypoint(const std::string& text, std::string& outName);
    void CycleNextWaypointSet();
    std::string GetCurrentWaypointSet();
    void SetCurrentWaypointSet(const std::string& setName);
    std::string GetWaypointSetDisplayName(const std::string& setName);

    // [新增] 跨界热重载引擎
    void SwitchWorld(const std::string& worldId, int dimensionId);
    // [新增] 多世界地图实例切换
    void SwitchMap(const std::string& mapId);
    std::string GetCurrentMapId();
}

