#pragma once
#include <windows.h>
#include <ctime>
#include <vector>
#include <filesystem>
// 定义这些宏，避免与 LeviLamina 中的重复定义冲突
#define D3D12_FEATURE_DATA_D3D12_OPTIONS  D3D12_FEATURE_DATA_D3D12_OPTIONS_LEGACY
#define D3D12_FEATURE_DATA_ARCHITECTURE  D3D12_FEATURE_DATA_ARCHITECTURE_LEGACY
#define D3D12_RAYTRACING_GEOMETRY_DESC  D3D12_RAYTRACING_GEOMETRY_DESC_LEGACY
// 包含我们需要的 DX 头文件
#include <d3d11.h>
#include <d3d12.h>
#include <d3d11on12.h>
#include <dxgi1_4.h>
// 取消这些宏定义，避免后续问题
#undef D3D12_FEATURE_DATA_D3D12_OPTIONS
#undef D3D12_FEATURE_DATA_ARCHITECTURE
#undef D3D12_RAYTRACING_GEOMETRY_DESC
// 现在包含其他头文件
#include <imgui.h>
#include <imgui_internal.h>
#include <backends/imgui_impl_win32.h>
#include <backends/imgui_impl_dx11.h>
#include <ll/api/memory/Hook.h>
#include <MinHook.h>
#include <safetyhook.hpp>
#include <atomic>
#include <cstdint>
#include <new>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <unordered_map>
#include <vector>
#include <fstream>
#include <regex>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <filesystem>
#include "hooks/PlayerHook.h"
#include "render/EmbeddedMinecraftFont.h"
#include "state/MapCacheManager.h"
#include "state/WaypointManager.h"
#include "state/DeathPointManager.h"
#include "state/LanguageManager.h"
#include "state/SeedMapIconAtlas.h"
#include "state/SeedMapManager.h"
#include "render/EntityIconManager.h"
#include "state/MultiworldManager.h"
#include "worldgen/BedrockBiomeValidator.h"
#include "state/AnarchyManager.h"
#include "worldsave/WorldSaveScanner.h"
#include "state/DrawingManager.h"
#include "state/SpecialGridManager.h"
#include "state/DatabaseManager.h"
#include "hooks/InputIMEHelper.h"
#include "input/NativeHotkeys.h"
#include <mc/client/gui/GuiData.h>
#include <mc/client/gui/GuiMessage.h>

#pragma comment(lib, "d3d12.lib")
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace DX11Hook {
    
    // 【全局 UI 缩放】基准样式与状态缓存
    inline ImGuiStyle g_baseImGuiStyle;
    inline bool g_baseStyleSaved = false;
    inline float g_lastAppliedUIScale = -1.0f;

    // 【极致平滑引擎】供全局调用的亚像素平滑坐标
    inline float g_smoothPX = 0.0f;
    inline float g_smoothPZ = 0.0f;
    inline float g_smoothPY = 0.0f;

    // 大地图转到坐标输入与靶心标记状态
    inline char s_gotoXBuf[64] = "";
    inline char s_gotoZBuf[64] = "";
    inline bool s_gotoTargetActive = false;
    inline float s_gotoTargetX = 0.0f;
    inline float s_gotoTargetZ = 0.0f;
    inline int s_gotoTargetDim = 0;
    inline float s_gotoTargetTimer = 0.0f;

    void HopCameraTo(int targetDim, float targetWx, float targetWz, float smoothPX, float smoothPZ, int targetIsCave = -1, bool isFollowingPlayer = false);
    void CenterCameraOnViewDimensionSmooth(float smoothPX, float smoothPZ);

    inline bool ParseGotoCoords(const char* xStr, const char* zStr, float& outX, float& outZ) {
        auto extractNums = [](const char* s) {
            std::vector<float> res;
            if (!s) return res;
            const char* p = s;
            while (*p) {
                if ((*p >= '0' && *p <= '9') || (*p == '-' && (p[1] >= '0' && p[1] <= '9'))) {
                    char* endPtr = nullptr;
                    float val = std::strtof(p, &endPtr);
                    if (endPtr > p) {
                        res.push_back(val);
                        p = endPtr;
                        continue;
                    }
                }
                p++;
            }
            return res;
        };

        std::vector<float> xNums = extractNums(xStr);
        std::vector<float> zNums = extractNums(zStr);

        // 情况1：X 输入框中粘贴了多个数字（例如 "100 200" 或 "100 64 200" 或 "/tp 100 64 200"）
        if (xNums.size() >= 2) {
            outX = xNums[0];
            outZ = (xNums.size() >= 3) ? xNums[2] : xNums[1];
            return true;
        }

        // 情况2：常规输入，两框各有数字或至少一个框有有效输入
        if (!xNums.empty() && !zNums.empty()) {
            outX = xNums[0];
            outZ = zNums[0];
            return true;
        }

        if (!xNums.empty() && zNums.empty()) {
            outX = xNums[0];
            outZ = 0.0f;
            return true;
        }

        if (xNums.empty() && !zNums.empty()) {
            outX = 0.0f;
            outZ = zNums[0];
            return true;
        }

        return false;
    }

    inline ImVec4 OreColor(int r, int g, int b, int a = 255) {
        return ImVec4(r / 255.0f, g / 255.0f, b / 255.0f, a / 255.0f);
    }

    enum class OreButtonKind { Default, Primary, Success, Warning, Danger };

    inline void PushOreButtonStyle(OreButtonKind kind) {
        ImVec4 base = OreColor(58, 63, 67);
        ImVec4 hover = OreColor(74, 81, 86);
        ImVec4 active = OreColor(48, 53, 57);
        if (kind == OreButtonKind::Primary) { base = OreColor(40, 122, 173); hover = OreColor(54, 146, 199); active = OreColor(30, 96, 140); }
        else if (kind == OreButtonKind::Success) { base = OreColor(56, 139, 80); hover = OreColor(68, 166, 96); active = OreColor(43, 112, 64); }
        else if (kind == OreButtonKind::Warning) { base = OreColor(158, 118, 38); hover = OreColor(188, 143, 50); active = OreColor(130, 95, 28); }
        else if (kind == OreButtonKind::Danger) { base = OreColor(168, 58, 56); hover = OreColor(202, 72, 69); active = OreColor(132, 42, 41); }
        ImGui::PushStyleColor(ImGuiCol_Button, base);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, hover);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, active);
    }

    inline void PopOreButtonStyle() {
        ImGui::PopStyleColor(3);
    }

    inline void OreTag(const char* text, ImVec4 color) {
        ImGui::PushStyleColor(ImGuiCol_Text, color);
        ImGui::Text("[%s]", text);
        ImGui::PopStyleColor();
    }

    inline std::string FormatDeathTime(long long timestamp) {
        std::time_t raw = static_cast<std::time_t>(timestamp);
        std::tm tm{};
        if (localtime_s(&tm, &raw) != 0) return "-";
        char buf[32];
        std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &tm);
        return buf;
    }

    inline const char* DimensionText(int dimensionId) {
        switch (dimensionId) {
        case 0: return LanguageManager::GetText("DIM_OVERWORLD");
        case 1: return LanguageManager::GetText("DIM_NETHER");
        case 2: return LanguageManager::GetText("DIM_END");
        default: return LanguageManager::GetText("DIM_UNKNOWN");
        }
    }

    inline bool IsDeathPointConverted(const DeathPoint& point) {
        std::lock_guard<std::mutex> lock(WaypointManager::g_wpMutex);
        // 已记录转换路径点 ID 时，以该路径点是否仍存在为准：
        // 路径点被删除（含批量删除）后自动恢复“转为路径点”按钮；若撤销删除恢复，按钮重新禁用
        if (point.converted && !point.convertedWaypointId.empty()) {
            for (const auto& wp : WaypointManager::g_waypoints) {
                if (wp.id == point.convertedWaypointId) return true;
            }
            return false;
        }
        // 兼容旧存档（无关联 ID）：按命名前缀 + 坐标 + 维度动态匹配
        std::string expectedName = std::string(LanguageManager::GetText("DEATH_POINT_WP_PREFIX")) + " " + FormatDeathTime(point.timestamp);
        for (const auto& wp : WaypointManager::g_waypoints) {
            if (wp.dimId == point.dimensionId && wp.x == point.x && wp.y == point.y && wp.z == point.z) {
                if (wp.name == expectedName) {
                    return true;
                }
            }
        }
        return false;
    }

    inline void DbgLog(const char* msg, HRESULT hr = 0) {
        std::ofstream out("MapMod_Debug.txt", std::ios::app);
        if (hr != 0) {
            char hexBuf[32]; snprintf(hexBuf, sizeof(hexBuf), " (HR: 0x%08X)", hr);
            out << msg << hexBuf << "\n";
        } else {
            out << msg << "\n";
        }
    }

    typedef HRESULT(__stdcall* Present_t)(IDXGISwapChain*, UINT, UINT);
    typedef HRESULT(__stdcall* Present1_t)(IDXGISwapChain1*, UINT, UINT, const DXGI_PRESENT_PARAMETERS*);
    typedef HRESULT(__stdcall* ResizeBuffers_t)(IDXGISwapChain*, UINT, UINT, UINT, DXGI_FORMAT, UINT);
    typedef HRESULT(__stdcall* ResizeBuffers1_t)(IDXGISwapChain3*, UINT, UINT, UINT, DXGI_FORMAT, UINT, const UINT*, IUnknown* const*);
    typedef void(__stdcall* ExecuteCommandLists_t)(ID3D12CommandQueue*, UINT, ID3D12CommandList* const*);
    typedef HRESULT(__stdcall* CreateSwapChain_t)(IDXGIFactory*, IUnknown*, DXGI_SWAP_CHAIN_DESC*, IDXGISwapChain**);
    typedef HRESULT(__stdcall* CreateSwapChainForHwnd_t)(IDXGIFactory2*, IUnknown*, HWND, const DXGI_SWAP_CHAIN_DESC1*, const DXGI_SWAP_CHAIN_FULLSCREEN_DESC*, IDXGIOutput*, IDXGISwapChain1**);
    typedef HRESULT(__stdcall* CreateSwapChainForCoreWindow_t)(IDXGIFactory2*, IUnknown*, IUnknown*, const DXGI_SWAP_CHAIN_DESC1*, IDXGIOutput*, IDXGISwapChain1**);

    struct PermanentHook {
        alignas(safetyhook::InlineHook) uint8_t m_storage[sizeof(safetyhook::InlineHook)]{};
        bool m_initialized = false;

        PermanentHook() = default;
        // 刻意空析构：退出时不调用 InlineHook::~InlineHook() / reset()，
        // 避免在进程终止阶段回写机器码破坏已卸载代码页或链式 hook。
        // 本 DLL 已被 GET_MODULE_HANDLE_EX_FLAG_PIN 钉在进程中，
        // 跳板与钩子函数在退出全程均驻留内存并直通 (pass-through) 原函数。
        ~PermanentHook() = default;

        PermanentHook(const PermanentHook&) = delete;
        PermanentHook& operator=(const PermanentHook&) = delete;

        PermanentHook& operator=(safetyhook::InlineHook&& h) noexcept {
            // 已安装的钩子永不重置：退出期 InlineHook::reset() 会把安装时读到的
            // 原始机器码写回 D3D12Core / DXGI 代码页，抹掉后装的 arke / BRD 链式
            // hook 序言。重复安装时让临时 hook 自行析构撤销它刚写入的字节即可。
            if (m_initialized) {
                return *this;
            }
            // create_inline 失败时返回无效 hook，不把它当成已安装的跳板。
            if (!h) {
                return *this;
            }
            new (m_storage) safetyhook::InlineHook(std::move(h));
            m_initialized = true;
            return *this;
        }

        template <typename RetType = void, typename... Args>
        RetType call(Args... args) {
            return reinterpret_cast<safetyhook::InlineHook*>(m_storage)->call<RetType>(args...);
        }

        explicit operator bool() const noexcept { return m_initialized; }
    };

    inline PermanentHook g_hookPresent;
    inline PermanentHook g_hookPresent1;
    inline PermanentHook g_hookResizeBuffers;
    inline PermanentHook g_hookResizeBuffers1;
    inline PermanentHook g_hookExecuteCommandLists;
    inline PermanentHook g_hookCreateSwapChain;
    inline PermanentHook g_hookCreateSwapChainForHwnd;
    inline PermanentHook g_hookCreateSwapChainForCoreWindow;
    inline std::atomic<bool> g_isResizingSwapChain{false};

    inline ID3D11Device* g_pd3dDevice = nullptr;
    inline ID3D11DeviceContext* g_pd3dDeviceContext = nullptr;
    inline ID3D11On12Device* g_d3d11On12Device = nullptr;
    // 由任意渲染线程在 hkExecuteCommandLists 中写入、由主线程在 shutdown() 中取走并
    // Release，必须原子化：重复 AddRef 会让退出期引用计数无法归零，使游戏 D3D12
    // 命令队列在 arke.dll 静态析构时仍处于半绑定状态。
    inline std::atomic<ID3D12CommandQueue*> g_pGameCommandQueue{nullptr};
    inline ID3D12Device* g_pBoundD3D12Device = nullptr;
    inline IDXGISwapChain* g_pTargetSwapChain = nullptr;
    inline ID3D11SamplerState* g_pPointSampler = nullptr;
    inline ID3D11SamplerState* g_pLinearSampler = nullptr;

    // 精确记录 CreateSwapChain* 绑定的 (IDXGISwapChain* -> ID3D12CommandQueue*)，
    // 以及 hkExecuteCommandLists 兜底观察到的最近 DIRECT 队列（无额外 AddRef，仅在匹配成功后 AddRef）。
    inline std::mutex g_swapChainQueueMutex;
    inline std::unordered_map<IDXGISwapChain*, ID3D12CommandQueue*> g_swapChainQueues;
    inline thread_local ID3D12CommandQueue* tl_lastDirectQueue = nullptr;
    inline constexpr size_t MAX_RECENT_DIRECT_QUEUES = 8;
    inline std::atomic<ID3D12CommandQueue*> g_recentDirectQueues[MAX_RECENT_DIRECT_QUEUES] = {};
    inline std::atomic<size_t> g_recentDirectQueueCursor{0};

    inline void RecordSwapChainCommandQueue(IUnknown* pDeviceOrQueue, IDXGISwapChain* pSwapChain) {
        if (!pDeviceOrQueue || !pSwapChain) return;
        ID3D12CommandQueue* pQueue = nullptr;
        if (SUCCEEDED(pDeviceOrQueue->QueryInterface(__uuidof(ID3D12CommandQueue), (void**)&pQueue)) && pQueue) {
            D3D12_COMMAND_QUEUE_DESC desc = pQueue->GetDesc();
            if (desc.Type == D3D12_COMMAND_LIST_TYPE_DIRECT) {
                std::lock_guard<std::mutex> lock(g_swapChainQueueMutex);
                auto it = g_swapChainQueues.find(pSwapChain);
                if (it != g_swapChainQueues.end()) {
                    if (it->second == pQueue) {
                        pQueue->Release();
                        return;
                    }
                    if (it->second) it->second->Release();
                    it->second = pQueue; // 转移 QueryInterface 的引用
                } else {
                    g_swapChainQueues.emplace(pSwapChain, pQueue); // 转移 QueryInterface 的引用
                }
                return;
            }
            pQueue->Release();
        }
    }

    inline bool IsQueueFromDevice(ID3D12CommandQueue* pQueue, ID3D12Device* pTargetDevice) {
        if (!pQueue || !pTargetDevice) return false;
        ID3D12Device* pQueueDevice = nullptr;
        bool match = false;
        if (SUCCEEDED(pQueue->GetDevice(__uuidof(ID3D12Device), (void**)&pQueueDevice)) && pQueueDevice) {
            match = (pQueueDevice == pTargetDevice);
            pQueueDevice->Release();
        }
        return match;
    }

    inline ID3D12CommandQueue* ResolveSwapChainCommandQueue(IDXGISwapChain* pSwapChain, ID3D12Device* pTargetDevice) {
        if (!pSwapChain || !pTargetDevice) return nullptr;

        // 1. 优先使用 CreateSwapChain* 时精确捕获的队列
        {
            std::lock_guard<std::mutex> lock(g_swapChainQueueMutex);
            auto it = g_swapChainQueues.find(pSwapChain);
            if (it != g_swapChainQueues.end() && it->second && IsQueueFromDevice(it->second, pTargetDevice)) {
                it->second->AddRef();
                return it->second;
            }
        }

        // 2. 其次使用当前渲染线程在 Present 之前刚刚提交命令的 DIRECT 队列
        if (ID3D12CommandQueue* tlQueue = tl_lastDirectQueue) {
            if (IsQueueFromDevice(tlQueue, pTargetDevice)) {
                tlQueue->AddRef();
                return tlQueue;
            }
        }

        // 3. 回退到全局最近观察到的同设备 DIRECT 队列
        size_t cursor = g_recentDirectQueueCursor.load(std::memory_order_acquire);
        for (size_t i = 0; i < MAX_RECENT_DIRECT_QUEUES; ++i) {
            size_t idx = (cursor + MAX_RECENT_DIRECT_QUEUES - 1 - i) % MAX_RECENT_DIRECT_QUEUES;
            ID3D12CommandQueue* q = g_recentDirectQueues[idx].load(std::memory_order_acquire);
            if (q && IsQueueFromDevice(q, pTargetDevice)) {
                q->AddRef();
                return q;
            }
        }
        return nullptr;
    }

    inline HWND g_hWnd = nullptr;
    inline std::atomic<bool> g_bigMapFocusLostReset{false};
    inline int g_bigMapHoverChunkX = 0;
    inline int g_bigMapHoverChunkZ = 0;
    inline WNDPROC oWndProc = nullptr;
    inline bool g_imguiInitialized = false;

    // 原生键位注册接管「框选导出」长按时，由 KeyHandle 的 down/up 回调维护这个状态。
    inline std::atomic<bool> g_nativeSelectExportHeld{false};

    // [性能·核心优化] D3D11On12 包装资源缓存
    // 原实现每帧调用 CreateWrappedResource + CreateRenderTargetView，这两个是极其昂贵的
    // GPU 内存操作（各约 0.1-0.5ms），且伴随内核态切换。在双缓冲/三缓冲交换链下，
    // 后备缓冲索引在 0..N-1 间循环，因此缓存每个索引对应的包装资源 + RTV，
    // 仅在首次遇到或 ResizeBuffers 后重建，消除 99%+ 的每帧创建开销。
    // 同时缓存 IDXGISwapChain3 指针，避免每帧 QueryInterface。
    inline IDXGISwapChain3* g_cachedSwapChain3 = nullptr;
    inline ID3D11Resource* g_cachedWrappedBuffers[8] = {};
    inline ID3D11RenderTargetView* g_cachedRTVs[8] = {};
    inline UINT g_cachedBufferCount = 0;
    inline void InvalidateCachedWrappedResources() {
        for (UINT i = 0; i < 8; ++i) {
            if (g_cachedRTVs[i]) { g_cachedRTVs[i]->Release(); g_cachedRTVs[i] = nullptr; }
            if (g_cachedWrappedBuffers[i]) { g_cachedWrappedBuffers[i]->Release(); g_cachedWrappedBuffers[i] = nullptr; }
        }
        g_cachedBufferCount = 0;
        if (g_cachedSwapChain3) { g_cachedSwapChain3->Release(); g_cachedSwapChain3 = nullptr; }
    }

    inline ID3D11Texture2D* g_mapTexture = nullptr;
    inline ID3D11ShaderResourceView* g_mapTextureView = nullptr;

    inline std::unordered_map<uint64_t, ID3D11Texture2D*> g_regionTextures;
    inline std::unordered_map<uint64_t, ID3D11ShaderResourceView*> g_regionSRVs;
    inline std::unordered_map<uint64_t, ID3D11Texture2D*> g_branchTextures;
    inline std::unordered_map<uint64_t, ID3D11ShaderResourceView*> g_branchSRVs;

    // ==========================================
    // [另辟蹊径] Windows Raw Input 硬件级欺骗器
    // ==========================================
    typedef UINT(WINAPI* PGETRAWINPUTDATA_HOOK)(HRAWINPUT, UINT, LPVOID, PUINT, UINT);
    inline PGETRAWINPUTDATA_HOOK oGetRawInputData = nullptr;
    #ifndef QWORD
    typedef unsigned __int64 QWORD;
    #endif
    #undef NEXTRAWINPUTBLOCK
    #define NEXTRAWINPUTBLOCK(ptr) ((PRAWINPUT)((((uintptr_t)(ptr)) + ((PRAWINPUT)(ptr))->header.dwSize + sizeof(uintptr_t) - 1) & ~(sizeof(uintptr_t) - 1)))

    inline UINT WINAPI hkGetRawInputData(HRAWINPUT hRawInput, UINT uiCommand, LPVOID pData, PUINT pcbSize, UINT cbSizeHeader) {
        if (MapRenderState::g_isShuttingDown.load()) {
            if (oGetRawInputData) return oGetRawInputData(hRawInput, uiCommand, pData, pcbSize, cbSizeHeader);
            return 0;
        }
        if (MapRenderState::IsUIActive()) {
            if (oGetRawInputData) {
                UINT res = oGetRawInputData(hRawInput, uiCommand, pData, pcbSize, cbSizeHeader);
                if (res != (UINT)-1 && pData && uiCommand == RID_INPUT) {
                    RAWINPUT* raw = static_cast<RAWINPUT*>(pData);
                    if (raw->header.dwType == RIM_TYPEMOUSE) {
                        raw->data.mouse.lLastX = 0;
                        raw->data.mouse.lLastY = 0;
                        raw->data.mouse.ulButtons = 0;
                        raw->data.mouse.ulRawButtons = 0;
                    }
                }
                return res;
            }
            return 0;
        }
        if (oGetRawInputData) return oGetRawInputData(hRawInput, uiCommand, pData, pcbSize, cbSizeHeader);
        return 0;
    }

    // ==========================================
    // [终极防御] 拦截 GetRawInputBuffer 与异步按键状态 (杀灭侧键)
    // ==========================================
    typedef UINT(WINAPI* PGETRAWINPUTBUFFER_HOOK)(PRAWINPUT, PUINT, UINT);
    inline PGETRAWINPUTBUFFER_HOOK oGetRawInputBuffer = nullptr;
    inline UINT WINAPI hkGetRawInputBuffer(PRAWINPUT pData, PUINT pcbSize, UINT cbSizeHeader) {
        if (MapRenderState::g_isShuttingDown.load()) {
            if (oGetRawInputBuffer) return oGetRawInputBuffer(pData, pcbSize, cbSizeHeader);
            return 0;
        }
        if (MapRenderState::IsUIActive()) {
            if (oGetRawInputBuffer) {
                UINT count = oGetRawInputBuffer(pData, pcbSize, cbSizeHeader);
                if (count != (UINT)-1 && count > 0 && pData) {
                    PRAWINPUT pri = pData;
                    for (UINT i = 0; i < count; ++i) {
                        if (pri->header.dwType == RIM_TYPEMOUSE) {
                            pri->data.mouse.lLastX = 0;
                            pri->data.mouse.lLastY = 0;
                            pri->data.mouse.ulButtons = 0;
                            pri->data.mouse.ulRawButtons = 0;
                        }
                        pri = NEXTRAWINPUTBLOCK(pri);
                    }
                }
                return count;
            }
            return 0;
        }
        if (oGetRawInputBuffer) return oGetRawInputBuffer(pData, pcbSize, cbSizeHeader);
        return 0;
    }

    typedef SHORT(WINAPI* PGETASYNCKEYSTATE_HOOK)(int);
    inline PGETASYNCKEYSTATE_HOOK oGetAsyncKeyState = nullptr;
    typedef SHORT(WINAPI* PGETKEYSTATE_HOOK)(int);
    inline PGETKEYSTATE_HOOK oGetKeyState = nullptr;

    // 获取底层真实物理按键状态 (直接调用未挂钩的原生 API，彻底避开 UI 激活时的输入屏蔽)
    inline SHORT ReadPhysicalKeyState(int vKey) {
        if (oGetAsyncKeyState) {
            SHORT s = oGetAsyncKeyState(vKey);
            if (s & 0x8000) return s;
        }
        if (oGetKeyState) {
            SHORT s = oGetKeyState(vKey);
            if (s & 0x8000) return s;
        }
        SHORT s = GetAsyncKeyState(vKey);
        if (s & 0x8000) return s;
        return GetKeyState(vKey);
    }

    inline SHORT WINAPI hkGetAsyncKeyState(int vKey) {
        if (MapRenderState::g_isShuttingDown.load()) {
            if (oGetAsyncKeyState) return oGetAsyncKeyState(vKey);
            return 0;
        }
        // 快捷键重绑监听状态下，放行修饰键检测
        if (MapRenderState::g_listeningHotkey != nullptr) {
            if (vKey == VK_CONTROL || vKey == VK_LCONTROL || vKey == VK_RCONTROL ||
                vKey == VK_SHIFT   || vKey == VK_LSHIFT   || vKey == VK_RSHIFT   ||
                vKey == VK_MENU    || vKey == VK_LMENU    || vKey == VK_RMENU) {
                if (oGetAsyncKeyState) return oGetAsyncKeyState(vKey);
                return 0;
            }
        }
        if (MapRenderState::IsUIActive() && vKey != VK_F11) {
            int holdKey = ::ChiyanMap::Input::GetEffectiveHotkey(::ChiyanMap::Input::HotkeyAction::HoldEntities).key;
            if (holdKey == 0 || vKey != holdKey) {
                return 0;
            }
        }
        if (oGetAsyncKeyState) return oGetAsyncKeyState(vKey);
        return 0;
    }

    inline SHORT WINAPI hkGetKeyState(int vKey) {
        if (MapRenderState::g_isShuttingDown.load()) {
            if (oGetKeyState) return oGetKeyState(vKey);
            return 0;
        }
        // 快捷键重绑监听状态下，放行修饰键检测
        if (MapRenderState::g_listeningHotkey != nullptr) {
            if (vKey == VK_CONTROL || vKey == VK_LCONTROL || vKey == VK_RCONTROL ||
                vKey == VK_SHIFT   || vKey == VK_LSHIFT   || vKey == VK_RSHIFT   ||
                vKey == VK_MENU    || vKey == VK_LMENU    || vKey == VK_RMENU) {
                if (oGetKeyState) return oGetKeyState(vKey);
                return 0;
            }
        }
        if (MapRenderState::IsUIActive() && vKey != VK_F11) {
            int holdKey = ::ChiyanMap::Input::GetEffectiveHotkey(::ChiyanMap::Input::HotkeyAction::HoldEntities).key;
            if (holdKey == 0 || vKey != holdKey) {
                return 0;
            }
        }
        if (oGetKeyState) return oGetKeyState(vKey);
        return 0;
    }

    inline void RefreshRadarEntitySnapshot(
        std::vector<RadarEntity>& cachedEntities,
        std::string& cachedLocalPlayerUuid,
        uint64_t& cachedGeneration
    ) {
        const uint64_t publishedGeneration = g_radarGeneration.load(std::memory_order_acquire);
        if (publishedGeneration == cachedGeneration) return;
        std::lock_guard<std::mutex> lock(g_radarMutex);
        cachedEntities = g_radarEntities;
        cachedLocalPlayerUuid = g_localPlayerUuid;
        cachedGeneration = publishedGeneration;
    }

    typedef BOOL(WINAPI* PGETCURSORPOS_HOOK)(LPPOINT);
    inline PGETCURSORPOS_HOOK oGetCursorPos = nullptr;
    inline BOOL WINAPI hkGetCursorPos(LPPOINT lpPoint) {
        if (oGetCursorPos) return oGetCursorPos(lpPoint);
        return FALSE;
    }

    typedef BOOL(WINAPI* PSETCURSORPOS_HOOK)(int, int);
    inline PSETCURSORPOS_HOOK oSetCursorPos = nullptr;
    inline std::atomic<bool> g_allowInternalSetCursorPos{false};

    inline void SafeSetCursorPosInternal(int X, int Y) {
        g_allowInternalSetCursorPos.store(true);
        if (oSetCursorPos) {
            oSetCursorPos(X, Y);
        } else {
            SetCursorPos(X, Y);
        }
        g_allowInternalSetCursorPos.store(false);
    }

    inline BOOL WINAPI hkSetCursorPos(int X, int Y) {
        if (MapRenderState::g_isShuttingDown.load()) {
            if (oSetCursorPos) return oSetCursorPos(X, Y);
            return FALSE;
        }
        if (g_allowInternalSetCursorPos.load()) {
            if (oSetCursorPos) return oSetCursorPos(X, Y);
            return FALSE;
        }
        // 【修复大地图鼠标横跳】UI 激活时，游戏底层仍会用 raw input 持续把光标
        // 锁回屏幕中心 (SetCursorPos 到中心)，这会生成 WM_MOUSEMOVE 使 ImGui 的
        // io.MousePos 在「用户真实位置」与「屏幕中心」之间反复横跳，表现为鼠标乱晃。
        // 此时 UI 已吞掉所有鼠标/键盘输入，游戏视角本就不会转动，故直接拦截该调用，
        // 让 ImGui 只接收用户真实移动，光标不再被强行拉回中心。
        if (MapRenderState::IsUIActive()) {
            return TRUE;
        }
        if (oSetCursorPos) return oSetCursorPos(X, Y);
        return FALSE;
    }

    typedef HCURSOR(WINAPI* PSETCURSOR_HOOK)(HCURSOR);
    inline PSETCURSOR_HOOK oSetCursor = nullptr;
    inline std::atomic<bool> g_allowInternalSetCursor{false};

    inline bool IsMinecraftNativeScreenOpen() {
        return CursorHelper::IsMinecraftNativeScreenOpen(g_clientInstance);
    }

    // [原版点击音效] 调用 ClientInstance::playUI("random.click")，SEH 保护防止状态切换瞬间空指针异常
    inline void SafePlayUISoundImpl(ClientInstance* ci, std::string const* soundName, float volume, float pitch) noexcept {
        __try {
            ci->playUI(*soundName, volume, pitch);
        } __except (EXCEPTION_EXECUTE_HANDLER) {}
    }

    inline bool g_suppressClickSoundThisFrame = false;

    inline void SuppressClickSoundThisFrame() noexcept {
        g_suppressClickSoundThisFrame = true;
    }

    inline void PlayVanillaClickSound(float volume = 0.8f, float pitch = 1.0f) noexcept {
        if (!MapRenderState::uiClickSound) return;
        if (!g_clientInstance) return;
        static const std::string kClickSound = "random.click";
        SafePlayUISoundImpl(g_clientInstance, &kClickSound, volume, pitch);
    }

    inline HCURSOR SafeSetCursorInternal(HCURSOR hCursor) {
        g_allowInternalSetCursor.store(true);
        HCURSOR old = nullptr;
        if (oSetCursor) {
            old = oSetCursor(hCursor);
        } else {
            old = SetCursor(hCursor);
        }
        g_allowInternalSetCursor.store(false);
        return old;
    }

    inline HCURSOR WINAPI hkSetCursor(HCURSOR hCursor) {
        if (MapRenderState::g_isShuttingDown.load()) {
            if (oSetCursor) return oSetCursor(hCursor);
            return NULL;
        }
        if (g_allowInternalSetCursor.load()) {
            if (oSetCursor) return oSetCursor(hCursor);
            return NULL;
        }
        // 【修复大地图鼠标高频闪烁】当模组界面激活时，彻底拦截将光标置空的尝试。
        // 游戏处于第一人称视角时每帧都会强行调用 SetCursor 置空试图抹去硬件光标。
        // 这会导致游戏主线程与 Windows 消息循环高频交替修改光标可见性，
        // 在屏幕上表现为光标在消失与出现之间迅速跳变。
        // 处于纯游玩视角时正常放行 SetCursor 置空，确保游戏进入第一人称时系统光标能被顺利隐藏。
        if (MapRenderState::IsUIActive() || IsMinecraftNativeScreenOpen()) {
            if (hCursor == NULL) {
                static HCURSOR s_defaultArrow = LoadCursor(NULL, IDC_ARROW);
                return s_defaultArrow;
            }
        }
        if (oSetCursor) return oSetCursor(hCursor);
        return NULL;
    }

    typedef int(WINAPI* PSHOWCURSOR_HOOK)(BOOL);
    inline PSHOWCURSOR_HOOK oShowCursor = nullptr;
    inline std::atomic<bool> g_allowInternalShowCursor{false};

    inline int SafeShowCursorInternal(BOOL bShow) {
        g_allowInternalShowCursor.store(true);
        int res = 0;
        if (oShowCursor) {
            res = oShowCursor(bShow);
        } else {
            res = ShowCursor(bShow);
        }
        g_allowInternalShowCursor.store(false);
        return res;
    }

    inline int WINAPI hkShowCursor(BOOL bShow) {
        if (MapRenderState::g_isShuttingDown.load()) {
            if (oShowCursor) return oShowCursor(bShow);
            return 0;
        }
        if (g_allowInternalShowCursor.load()) {
            if (oShowCursor) return oShowCursor(bShow);
            return 0;
        }
        // 【杜绝死循环卡死与隐藏计数干扰】当模组 UI 激活时，若外部传入 FALSE 试图扣减显示计数：
        // 绝不能返回非负数，否则外部判定隐藏完成的循环代码会陷入永久死循环导致游戏彻底卡死。
        // 此处直接返回 -1 告知调用方光标已隐藏，使其立即正常退出循环；
        // 同时绝不实际调用底层的原始隐藏逻辑，确保系统的硬件光标真实显示计数不被扣减，光标保持完全可见。
        if ((MapRenderState::IsUIActive() || IsMinecraftNativeScreenOpen()) && !bShow) {
            return -1;
        }
        if (oShowCursor) return oShowCursor(bShow);
        return 0;
    }

    typedef BOOL(WINAPI* PCLIPCURSOR_HOOK)(const RECT*);
    inline PCLIPCURSOR_HOOK oClipCursor = nullptr;
    inline std::atomic<bool> g_allowInternalClipCursor{false};
    inline std::atomic<bool> g_hasClippedCursor{false};

    inline BOOL SafeClipCursorInternal(const RECT* lpRect) {
        g_allowInternalClipCursor.store(true);
        BOOL res = FALSE;
        if (oClipCursor) {
            res = oClipCursor(lpRect);
        } else {
            res = ClipCursor(lpRect);
        }
        g_allowInternalClipCursor.store(false);
        if (lpRect == nullptr) {
            g_hasClippedCursor.store(false);
        } else if (res) {
            g_hasClippedCursor.store(true);
        }
        return res;
    }

    inline BOOL WINAPI hkClipCursor(const RECT* lpRect) {
        if (MapRenderState::g_isShuttingDown.load()) {
            if (oClipCursor) return oClipCursor(lpRect);
            return FALSE;
        }
        if (g_allowInternalClipCursor.load()) {
            if (oClipCursor) return oClipCursor(lpRect);
            return FALSE;
        }
        // 【杜绝光标锁定与边缘受限】当模组 UI 激活时，若外部传入非空矩形试图锁定或限制光标区域，
        // 直接返回 TRUE 表示操作成功，而不将光标限制在局部矩形内，保障用户在全屏大地图上光标能全屏自由无拘束移动。
        if (MapRenderState::IsUIActive() && lpRect != nullptr) {
            return TRUE;
        }
        // 当处于第一人称准心游玩且我们已对光标加锁时，阻断外部（游戏底层或其它模块）传入的 NULL 解锁调用，
        // 防止游玩过程中光标被意外解开并漂移至窗口右上角或任务栏
        if (g_hasClippedCursor.load() && lpRect == nullptr && !MapRenderState::IsUIActive() && (g_hasPlayer && g_localPlayer != nullptr) && !IsMinecraftNativeScreenOpen()) {
            return TRUE;
        }
        if (oClipCursor) return oClipCursor(lpRect);
        return FALSE;
    }

    // [性能] 持久化烘焙线程变量声明 (必须在 StopBackgroundThreads 之前声明)
    inline std::atomic<bool> g_textureBaking{false};
    inline std::mutex g_bakingMutex;
    inline std::condition_variable g_bakingCV;
    inline std::atomic<bool> g_bakingRequest{false};
    inline std::atomic<bool> g_bakingExit{false};
    inline std::thread* g_bakingThread = nullptr;

    // [退出崩溃修复] 记录是否有一帧正在 RenderImGui 中，供 shutdown() 精确等待在飞回调
    inline std::atomic<bool> g_renderingFrame{false};

    inline void SafeDestroyImGuiContext() {
        // 三段彼此独立地保护：任何一个后端在拆卸期抛异常，也不能跳过
        // 其余两步，否则 GImGui / WndProc 后端会残留半销毁状态。
        __try { ImGui_ImplDX11_Shutdown(); } __except (EXCEPTION_EXECUTE_HANDLER) {}
        __try { ImGui_ImplWin32_Shutdown(); } __except (EXCEPTION_EXECUTE_HANDLER) {}
        __try { ImGui::DestroyContext(); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    }

    // [退出崩溃修复] 只负责停止并 join 持久化烘焙线程。
    // 堆内存（STL 容器、ImGui 上下文对象等）在退出阶段刻意泄漏：这些对象混合由
    // LeviLamina allocator 与 CRT 堆分配，在 LdrShutdownProcess / CRT 静态析构阶段
    // 集中 delete 会破坏堆块链表，使随后游戏全局对象析构时 _free_base ->
    // RtlFreeHeap 读到失效的 LIST_ENTRY（历史崩溃 0xC0000005, mov rax,[r15]）。
    // 注意：这只适用于堆内存。D3D COM 对象走 IUnknown::Release，不经过该堆，
    // 反而必须在退出前完整释放（见下方 shutdown() 的 Arke 兼容性说明）。
    inline void StopBackgroundThreads() {
        if (g_bakingThread) {
            g_bakingExit.store(true);
            g_bakingCV.notify_one();
            if (g_bakingThread->joinable()) g_bakingThread->join();
            // 故意不 delete：避免在拆卸阶段调用跨 DLL allocator 的 operator delete
            g_bakingThread = nullptr;
        }
        g_bakingExit.store(false);
        g_bakingRequest.store(false);
        g_textureBaking.store(false);
    }

    // 【关闭期冻结】由 ChiyanMap::disable() 在其它后台线程全部停止之后调用。
    // 职责：(1) 精确等待仍在 RenderImGui 中的最后一帧退出；(2) 恢复游戏原始 WndProc；
    // (3) 停止并 join 烘焙线程；(4) 完整、有序释放本模组持有的 D3D COM 资源。
    // MinHook / SafetyHook 跳板保持不卸载（主动回写机器码会破坏 LeviLamina、
    // BetterRenderDragon 与 arke 的链式 hook）；ChiyanMap::enable() 已把本 DLL 钉在
    // 进程内，保证跳板在整个退出流程中始终有效，配合 g_isShuttingDown 直接 pass-through。
    inline void shutdown() {
        // 退出流程可能被 LeviLamina 触发多次；重复 Release COM 对象会直接破坏
        // D3D12 驱动内部引用计数。
        static std::atomic<bool> s_shutdownDone{false};
        if (s_shutdownDone.exchange(true)) return;

        // 等待在飞帧自然退出（最多 200ms），取代原先固定 Sleep(30) 的猜测式等待。
        for (int i = 0; i < 200 && g_renderingFrame.load(); ++i) {
            Sleep(1);
        }

        // 恢复游戏原始窗口过程；oWndProc 刻意不清空，
        // 这样窗口销毁期间万一仍有残留的 WndProcHook 被调用，也能正确转发消息，
        // 不会退化到 DefWindowProc 或访问已销毁的 ImGui 上下文。
        if (oWndProc && g_hWnd && IsWindow(g_hWnd)) {
            SetWindowLongPtr(g_hWnd, GWLP_WNDPROC, (LONG_PTR)oWndProc);
        }

        StopBackgroundThreads();

        // [退出与 Arke 等 D3D12 模组协同修复]
        // 必须完整、有序地释放 D3D11On12、D3D11 上下文与关联的 DirectX 资源，解除对底层 D3D12 设备与
        // 命令队列的绑定。此前因误判堆损坏根因而刻意泄漏 D3D 资源，导致进程退出阶段（LdrShutdownProcess）
        // d3d11on12.dll 先于 arke.dll 被操作系统卸载，使 AMD 显卡驱动内部设备状态损坏，
        // 最终使 arke.dll 析构释放其自身的 ID3D12Resource 时在 amdxc64.dll 触发 0xC0000005 -> 0xC0000409 崩溃。
        InvalidateCachedWrappedResources();

        for (auto& p : g_regionSRVs) {
            if (p.second) {
                p.second->Release();
                p.second = nullptr;
            }
        }
        for (auto& p : g_regionTextures) {
            if (p.second) {
                p.second->Release();
                p.second = nullptr;
            }
        }
        for (auto& p : g_branchSRVs) {
            if (p.second) {
                p.second->Release();
                p.second = nullptr;
            }
        }
        for (auto& p : g_branchTextures) {
            if (p.second) {
                p.second->Release();
                p.second = nullptr;
            }
        }
        EntityIconManager::ReleaseAll();

        if (g_mapTextureView) {
            g_mapTextureView->Release();
            g_mapTextureView = nullptr;
        }
        if (g_mapTexture) {
            g_mapTexture->Release();
            g_mapTexture = nullptr;
        }
        if (g_pPointSampler) {
            g_pPointSampler->Release();
            g_pPointSampler = nullptr;
        }
        if (g_pLinearSampler) {
            g_pLinearSampler->Release();
            g_pLinearSampler = nullptr;
        }

        if (g_imguiInitialized) {
            SafeDestroyImGuiContext();
            g_imguiInitialized = false;
        }

        if (g_pd3dDeviceContext) {
            ID3D11RenderTargetView* nullRTV = nullptr;
            g_pd3dDeviceContext->OMSetRenderTargets(1, &nullRTV, NULL);
            g_pd3dDeviceContext->ClearState();
            g_pd3dDeviceContext->Flush();
        }

        if (g_d3d11On12Device) {
            g_d3d11On12Device->Release();
            g_d3d11On12Device = nullptr;
        }

        if (g_pd3dDeviceContext) {
            g_pd3dDeviceContext->Release();
            g_pd3dDeviceContext = nullptr;
        }
        if (g_pd3dDevice) {
            g_pd3dDevice->Release();
            g_pd3dDevice = nullptr;
        }

        // 一次性取走并释放游戏 DIRECT 队列引用：确保 AddRef/Release 严格配对，
        // 且之后的 hkExecuteCommandLists 绝不会再看到一个半释放的队列指针。
        if (auto* queue = g_pGameCommandQueue.exchange(nullptr, std::memory_order_acq_rel)) {
            queue->Release();
        }
        if (g_pBoundD3D12Device) {
            g_pBoundD3D12Device->Release();
            g_pBoundD3D12Device = nullptr;
        }
        g_pTargetSwapChain = nullptr;
        {
            std::lock_guard<std::mutex> lock(g_swapChainQueueMutex);
            for (auto& kv : g_swapChainQueues) {
                if (kv.second) kv.second->Release();
            }
            g_swapChainQueues.clear();
        }
    }

    inline HRESULT __stdcall hkCreateSwapChain(IDXGIFactory* pFactory, IUnknown* pDevice, DXGI_SWAP_CHAIN_DESC* pDesc, IDXGISwapChain** ppSwapChain) {
        HRESULT hr = g_hookCreateSwapChain.call<HRESULT>(pFactory, pDevice, pDesc, ppSwapChain);
        if (SUCCEEDED(hr) && ppSwapChain && *ppSwapChain && !MapRenderState::g_isShuttingDown.load()) {
            RecordSwapChainCommandQueue(pDevice, *ppSwapChain);
        }
        return hr;
    }

    inline HRESULT __stdcall hkCreateSwapChainForHwnd(IDXGIFactory2* pFactory, IUnknown* pDevice, HWND hWnd, const DXGI_SWAP_CHAIN_DESC1* pDesc, const DXGI_SWAP_CHAIN_FULLSCREEN_DESC* pFullscreenDesc, IDXGIOutput* pRestrictToOutput, IDXGISwapChain1** ppSwapChain) {
        HRESULT hr = g_hookCreateSwapChainForHwnd.call<HRESULT>(pFactory, pDevice, hWnd, pDesc, pFullscreenDesc, pRestrictToOutput, ppSwapChain);
        if (SUCCEEDED(hr) && ppSwapChain && *ppSwapChain && !MapRenderState::g_isShuttingDown.load()) {
            RecordSwapChainCommandQueue(pDevice, *ppSwapChain);
        }
        return hr;
    }

    inline HRESULT __stdcall hkCreateSwapChainForCoreWindow(IDXGIFactory2* pFactory, IUnknown* pDevice, IUnknown* pWindow, const DXGI_SWAP_CHAIN_DESC1* pDesc, IDXGIOutput* pRestrictToOutput, IDXGISwapChain1** ppSwapChain) {
        HRESULT hr = g_hookCreateSwapChainForCoreWindow.call<HRESULT>(pFactory, pDevice, pWindow, pDesc, pRestrictToOutput, ppSwapChain);
        if (SUCCEEDED(hr) && ppSwapChain && *ppSwapChain && !MapRenderState::g_isShuttingDown.load()) {
            RecordSwapChainCommandQueue(pDevice, *ppSwapChain);
        }
        return hr;
    }

    // 在 ResizeBuffers / ResizeBuffers1 之前彻底排空 D3D11On12 命令与延迟销毁队列，
    // 确保交换链后备缓冲引用计数归零，防止全屏/窗口切换 (F11) 时 ResizeBuffers 返回
    // DXGI_ERROR_INVALID_CALL 触发游戏 abort() (0xC0000409)。
    inline void DrainD3D11On12ForResize() {
        InvalidateCachedWrappedResources();
        if (!g_imguiInitialized || !g_pd3dDeviceContext) return;

        ID3D11RenderTargetView* nullRTV = nullptr;
        g_pd3dDeviceContext->OMSetRenderTargets(1, &nullRTV, NULL);
        g_pd3dDeviceContext->ClearState();
        g_pd3dDeviceContext->Flush();

        if (g_d3d11On12Device) {
            ID3D12CommandQueue* pQueue = g_pGameCommandQueue.load(std::memory_order_acquire);
            ID3D12Device* pDevice = g_pBoundD3D12Device;
            if (pQueue && pDevice) {
                ID3D12Fence* pFence = nullptr;
                if (SUCCEEDED(pDevice->CreateFence(0, D3D12_FENCE_FLAG_NONE, __uuidof(ID3D12Fence), (void**)&pFence)) && pFence) {
                    HANDLE hEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
                    if (hEvent) {
                        if (SUCCEEDED(pQueue->Signal(pFence, 1))) {
                            if (pFence->GetCompletedValue() < 1) {
                                if (SUCCEEDED(pFence->SetEventOnCompletion(1, hEvent))) {
                                    WaitForSingleObject(hEvent, 2000);
                                }
                            }
                        }
                        CloseHandle(hEvent);
                    }
                    pFence->Release();
                }
                // GPU Fence 完成后再次 Flush，促使 D3D11On12 释放延迟销毁列表中的底层 ID3D12Resource 引用
                g_pd3dDeviceContext->Flush();
            }
        }
    }

    inline HRESULT __stdcall hkResizeBuffers(IDXGISwapChain* pSwapChain, UINT BufferCount, UINT Width, UINT Height, DXGI_FORMAT NewFormat, UINT SwapChainFlags) {
        if (MapRenderState::g_isShuttingDown.load()) {
            return g_hookResizeBuffers.call<HRESULT>(pSwapChain, BufferCount, Width, Height, NewFormat, SwapChainFlags);
        }
        if (g_pTargetSwapChain && pSwapChain != g_pTargetSwapChain) {
            return g_hookResizeBuffers.call<HRESULT>(pSwapChain, BufferCount, Width, Height, NewFormat, SwapChainFlags);
        }

        static thread_local int tl_resizeDepth = 0;
        if (tl_resizeDepth > 0) {
            return g_hookResizeBuffers.call<HRESULT>(pSwapChain, BufferCount, Width, Height, NewFormat, SwapChainFlags);
        }
        struct ResizeGuard {
            int& depth;
            ResizeGuard(int& d) : depth(d) { ++depth; g_isResizingSwapChain.store(true, std::memory_order_release); }
            ~ResizeGuard() { --depth; if (depth == 0) g_isResizingSwapChain.store(false, std::memory_order_release); }
        } resizeGuard(tl_resizeDepth);

        for (int i = 0; i < 200 && g_renderingFrame.load(std::memory_order_acquire); ++i) {
            Sleep(1);
        }

        DrainD3D11On12ForResize();
        return g_hookResizeBuffers.call<HRESULT>(pSwapChain, BufferCount, Width, Height, NewFormat, SwapChainFlags);
    }

    inline HRESULT __stdcall hkResizeBuffers1(IDXGISwapChain3* pSwapChain, UINT BufferCount, UINT Width, UINT Height, DXGI_FORMAT NewFormat, UINT SwapChainFlags, const UINT* pCreationNodeMask, IUnknown* const* ppPresentQueue) {
        if (MapRenderState::g_isShuttingDown.load()) {
            return g_hookResizeBuffers1.call<HRESULT>(pSwapChain, BufferCount, Width, Height, NewFormat, SwapChainFlags, pCreationNodeMask, ppPresentQueue);
        }
        if (g_pTargetSwapChain && static_cast<IDXGISwapChain*>(pSwapChain) != g_pTargetSwapChain) {
            return g_hookResizeBuffers1.call<HRESULT>(pSwapChain, BufferCount, Width, Height, NewFormat, SwapChainFlags, pCreationNodeMask, ppPresentQueue);
        }

        static thread_local int tl_resize1Depth = 0;
        if (tl_resize1Depth > 0) {
            return g_hookResizeBuffers1.call<HRESULT>(pSwapChain, BufferCount, Width, Height, NewFormat, SwapChainFlags, pCreationNodeMask, ppPresentQueue);
        }
        struct Resize1Guard {
            int& depth;
            Resize1Guard(int& d) : depth(d) { ++depth; g_isResizingSwapChain.store(true, std::memory_order_release); }
            ~Resize1Guard() { --depth; if (depth == 0) g_isResizingSwapChain.store(false, std::memory_order_release); }
        } resizeGuard(tl_resize1Depth);

        for (int i = 0; i < 200 && g_renderingFrame.load(std::memory_order_acquire); ++i) {
            Sleep(1);
        }

        DrainD3D11On12ForResize();
        return g_hookResizeBuffers1.call<HRESULT>(pSwapChain, BufferCount, Width, Height, NewFormat, SwapChainFlags, pCreationNodeMask, ppPresentQueue);
    }

    inline void __stdcall hkExecuteCommandLists(ID3D12CommandQueue* pQueue, UINT NumCommandLists, ID3D12CommandList* const* ppCommandLists) {
        if (MapRenderState::g_isShuttingDown.load()) {
            return g_hookExecuteCommandLists.call<void>(pQueue, NumCommandLists, ppCommandLists);
        }
        if (!g_imguiInitialized && pQueue) {
            D3D12_COMMAND_QUEUE_DESC desc = pQueue->GetDesc();
            if (desc.Type == D3D12_COMMAND_LIST_TYPE_DIRECT) {
                tl_lastDirectQueue = pQueue;
                bool alreadyRecorded = false;
                for (size_t i = 0; i < MAX_RECENT_DIRECT_QUEUES; ++i) {
                    if (g_recentDirectQueues[i].load(std::memory_order_relaxed) == pQueue) {
                        alreadyRecorded = true;
                        break;
                    }
                }
                if (!alreadyRecorded) {
                    size_t slot = g_recentDirectQueueCursor.fetch_add(1, std::memory_order_relaxed) % MAX_RECENT_DIRECT_QUEUES;
                    g_recentDirectQueues[slot].store(pQueue, std::memory_order_release);
                }
            }
        }
        return g_hookExecuteCommandLists.call<void>(pQueue, NumCommandLists, ppCommandLists);
    }

    namespace NativeIME = InputIMEHelper;
    using InputIMEHelper::InputTextWithIME;

    inline ImGuiKey VirtualKeyToImGuiKey(int vk) {
        if (vk >= '0' && vk <= '9') return (ImGuiKey)(ImGuiKey_0 + (vk - '0'));
        if (vk >= 'A' && vk <= 'Z') return (ImGuiKey)(ImGuiKey_A + (vk - 'A'));
        if (vk >= VK_F1 && vk <= VK_F12) return (ImGuiKey)(ImGuiKey_F1 + (vk - VK_F1));
        switch (vk) {
            case VK_SPACE: return ImGuiKey_Space;
            case VK_HOME: return ImGuiKey_Home;
            case VK_END: return ImGuiKey_End;
            case VK_PRIOR: return ImGuiKey_PageUp;
            case VK_NEXT: return ImGuiKey_PageDown;
            case VK_RETURN: return ImGuiKey_Enter;
            case VK_ESCAPE: return ImGuiKey_Escape;
            case VK_TAB: return ImGuiKey_Tab;
            case VK_BACK: return ImGuiKey_Backspace;
            case VK_INSERT: return ImGuiKey_Insert;
            case VK_DELETE: return ImGuiKey_Delete;
            case VK_LEFT: return ImGuiKey_LeftArrow;
            case VK_RIGHT: return ImGuiKey_RightArrow;
            case VK_UP: return ImGuiKey_UpArrow;
            case VK_DOWN: return ImGuiKey_DownArrow;
            case VK_OEM_3: return ImGuiKey_GraveAccent;
            case VK_OEM_MINUS: return ImGuiKey_Minus;
            case VK_OEM_PLUS: return ImGuiKey_Equal;
            case VK_OEM_4: return ImGuiKey_LeftBracket;
            case VK_OEM_6: return ImGuiKey_RightBracket;
            case VK_OEM_5: return ImGuiKey_Backslash;
            case VK_OEM_1: return ImGuiKey_Semicolon;
            case VK_OEM_7: return ImGuiKey_Apostrophe;
            case VK_OEM_COMMA: return ImGuiKey_Comma;
            case VK_OEM_PERIOD: return ImGuiKey_Period;
            case VK_OEM_2: return ImGuiKey_Slash;
            default: return ImGuiKey_None;
        }
    }

    using CursorHelper::SafeReleaseClientMouse;
    using CursorHelper::SafeGrabClientMouse;

    inline void SafeHideHardwareCursor() {
        int guard = 0;
        while (SafeShowCursorInternal(FALSE) >= 0 && ++guard < 20);
    }

    inline void SafeShowHardwareCursor() {
        int guard = 0;
        while (SafeShowCursorInternal(TRUE) < 0 && ++guard < 20);
        SafeSetCursorInternal(LoadCursor(NULL, IDC_ARROW));
    }

    using ::ChiyanMap::Input::HotkeyAction;
    using ::ChiyanMap::Input::HotkeyDispatchResult;

    // 原生键位注册接管该动作时，旧版 WndProc / 帧轮询路径必须全部让路，避免双重触发。
    inline bool ShouldUseLegacyHotkey(HotkeyAction action) {
        return !::ChiyanMap::Input::IsNativeHotkeyManaged(action);
    }

    inline void SyncMouseCaptureForHotkey() {
        if (MapRenderState::IsUIActive() || IsMinecraftNativeScreenOpen()) {
            SafeReleaseClientMouse();
            SafeClipCursorInternal(NULL);
            SafeShowHardwareCursor();
        } else {
            SafeGrabClientMouse();
            SafeHideHardwareCursor();
        }
    }

    // ==========================================
    // 热键动作统一执行器
    // WndProcHook 与 LeviLamina KeyHandle 回调共用同一份逻辑，杜绝两套实现漂移。
    // ==========================================
    inline HotkeyDispatchResult DispatchHotkeyAction(HotkeyAction action, bool isDown) {
        if (MapRenderState::g_isShuttingDown.load()) return HotkeyDispatchResult::NotHandled;
        // 抬起事件必须始终放行，否则退出世界时长按状态会卡住；动作触发则必须有玩家在场。
        if (isDown && !g_hasPlayer) return HotkeyDispatchResult::NotHandled;

        bool const isTyping = NativeIME::isTyping.load()
            || (ImGui::GetCurrentContext() && ImGui::GetIO().WantTextInput);
        if (isDown && isTyping) return HotkeyDispatchResult::NotHandled;
        if (isDown && IsMinecraftNativeScreenOpen() && !MapRenderState::IsUIActive()) {
            return HotkeyDispatchResult::NotHandled;
        }

        // 长按类动作：按下/抬起都要维护状态
        if (action == HotkeyAction::HoldEntities) {
            if (isDown) {
                if (ImGui::GetCurrentContext() && MapRenderState::showBigMap &&
                    !MapRenderState::showWaypointUI && !MapRenderState::showDeathPointUI &&
                    !MapRenderState::showBigMapSettings && !MapRenderState::showMiniMapSettings &&
                    !MapRenderState::showHotkeySettings && !MapRenderState::showCaveSettings &&
                    !MapRenderState::showExportPNGScreen && !MapRenderState::showSeedMap &&
                    !MapRenderState::showAnarchySettings && !MapRenderState::showUnifiedSettings) {
                    ImGui::ClearActiveID();
                }
                bool const wasHeld = g_tabHeld.exchange(true);
                if (!wasHeld && MapRenderState::showBigMap) {
                    MapRenderState::bigMapShowEntities = !MapRenderState::bigMapShowEntities;
                    LanguageManager::SaveConfig();
                }
            } else {
                g_tabHeld = false;
            }
            return HotkeyDispatchResult::Handled;
        }
        if (action == HotkeyAction::EnlargeMinimap) {
            if (MapRenderState::enlargeMinimapToggle) {
                if (isDown) MapRenderState::g_enlargeToggled = !MapRenderState::g_enlargeToggled;
            } else {
                MapRenderState::g_enlargeHeld.store(isDown);
            }
            return HotkeyDispatchResult::Handled;
        }
        if (action == HotkeyAction::SelectExportArea) {
            g_nativeSelectExportHeld.store(isDown);
            return HotkeyDispatchResult::Handled;
        }

        // 其余动作只在按下时触发
        if (!isDown) return HotkeyDispatchResult::NotHandled;

        switch (action) {
            case HotkeyAction::OpenBigMap: { // 大地图
                NativeIME::Close();
                MapRenderState::showBigMap = !MapRenderState::showBigMap;
                MapRenderState::bigMapHideUI = false;
                if (MapRenderState::showBigMap) {
                    MapRenderState::bigMapViewDimensionId = -999;
                    if (MapRenderState::bigMapFollowPlayer) {
                        MapRenderState::bigMapOffsetX = 0;
                        MapRenderState::bigMapOffsetZ = 0;
                    }
                }
                break;
            }
            case HotkeyAction::OpenWaypointMgr: // 路径点
                NativeIME::Close();
                MapRenderState::showWaypointUI = !MapRenderState::showWaypointUI;
                break;
            case HotkeyAction::QuickCreateWaypoint: // 快捷新建路径点
                NativeIME::Close();
                MapRenderState::addWaypointFromBigMap = false;
                MapRenderState::triggerAddWaypoint = true;
                MapRenderState::showWaypointUI = true;
                break;
            case HotkeyAction::OpenDeathPointMgr: // 死亡记录
                NativeIME::Close();
                MapRenderState::showDeathPointUI = !MapRenderState::showDeathPointUI;
                break;
            case HotkeyAction::ToggleMinimap: // 小地图开关
                MapRenderState::showMiniMap = !MapRenderState::showMiniMap;
                LanguageManager::SaveConfig();
                break;
            case HotkeyAction::ToggleMinimapShape: // 小地图形状
                if (!MapRenderState::showMiniMap) return HotkeyDispatchResult::PassThrough;
                MapRenderState::isSquareMap = !MapRenderState::isSquareMap;
                LanguageManager::SaveConfig();
                break;
            case HotkeyAction::ToggleMinimapRot: // 旋转
                if (!MapRenderState::showMiniMap) return HotkeyDispatchResult::PassThrough;
                MapRenderState::rotateMiniMap = !MapRenderState::rotateMiniMap;
                LanguageManager::SaveConfig();
                break;
            case HotkeyAction::TogglePreferOwWaypoints: // 切换优先主世界路径点
                MapRenderState::preferOverworldWaypoints = !MapRenderState::preferOverworldWaypoints;
                MapRenderState::TriggerMinimapToast(MapRenderState::preferOverworldWaypoints ?
                    LanguageManager::GetText("TOAST_PREFER_OW_WP_ON") :
                    LanguageManager::GetText("TOAST_PREFER_OW_WP_OFF"));
                LanguageManager::SaveConfig();
                break;
            case HotkeyAction::Toggle3DWaypoints: // 切换游戏内 3D 路径点
                MapRenderState::show3DWaypoints = !MapRenderState::show3DWaypoints;
                MapRenderState::TriggerMinimapToast(MapRenderState::show3DWaypoints ?
                    LanguageManager::GetText("TOAST_3D_WAYPOINTS_ON") :
                    LanguageManager::GetText("TOAST_3D_WAYPOINTS_OFF"));
                LanguageManager::SaveConfig();
                break;
            case HotkeyAction::ToggleDoubleMinZoom: // 切换小地图最小变焦翻倍
                MapRenderState::minimapDoubleMinZoom = !MapRenderState::minimapDoubleMinZoom;
                MapRenderState::TriggerMinimapToast(MapRenderState::minimapDoubleMinZoom ?
                    LanguageManager::GetText("TOAST_DOUBLE_MIN_ZOOM_ON") :
                    LanguageManager::GetText("TOAST_DOUBLE_MIN_ZOOM_OFF"));
                LanguageManager::SaveConfig();
                break;
            case HotkeyAction::ToggleTransBg: // 切换未加载区块透明化
                MapRenderState::transparentMinimapBackground = !MapRenderState::transparentMinimapBackground;
                MapRenderState::TriggerMinimapToast(MapRenderState::transparentMinimapBackground ?
                    LanguageManager::GetText("TOAST_TRANS_BG_ON") :
                    LanguageManager::GetText("TOAST_TRANS_BG_OFF"));
                LanguageManager::SaveConfig();
                break;
            case HotkeyAction::ToggleViewDistance: // 切换视距覆盖层
                SpecialGridManager::showViewDistance = !SpecialGridManager::showViewDistance;
                MapRenderState::TriggerMinimapToast(SpecialGridManager::showViewDistance ?
                    LanguageManager::GetText("TOAST_VIEW_DIST_ON") :
                    LanguageManager::GetText("TOAST_VIEW_DIST_OFF"));
                LanguageManager::SaveConfig();
                break;
            case HotkeyAction::ToggleSimulationDistance: // 切换模拟距离覆盖层
                SpecialGridManager::showSimulationDistance = !SpecialGridManager::showSimulationDistance;
                MapRenderState::TriggerMinimapToast(SpecialGridManager::showSimulationDistance ?
                    LanguageManager::GetText("TOAST_SIM_DIST_ON") :
                    LanguageManager::GetText("TOAST_SIM_DIST_OFF"));
                LanguageManager::SaveConfig();
                break;
            case HotkeyAction::MinimapZoomIn: // 小地图视野放大
                MapRenderState::miniMapZoomRadius = std::max(10.0f, MapRenderState::miniMapZoomRadius - 10.0f);
                LanguageManager::SaveConfig();
                break;
            case HotkeyAction::MinimapZoomOut: // 小地图视野缩小
                {
                    float maxR = MapRenderState::minimapDoubleMinZoom ? 400.0f : 200.0f;
                    MapRenderState::miniMapZoomRadius = std::min(maxR, MapRenderState::miniMapZoomRadius + 10.0f);
                }
                LanguageManager::SaveConfig();
                break;
            case HotkeyAction::ToggleSlimeChunks: // 切换史莱姆区块
                MapRenderState::showSlimeChunks = !MapRenderState::showSlimeChunks;
                LanguageManager::SaveConfig();
                break;
            case HotkeyAction::ToggleLightOverlay: // 切换光照叠加层
                MapRenderState::lightOverlayEnabled = !MapRenderState::lightOverlayEnabled;
                g_mapDataUpdated.store(true);
                MapCacheManager::MarkAllLoadedRegionsDirty();
                MapRenderState::TriggerMinimapToast(
                    LanguageManager::GetText(MapRenderState::lightOverlayEnabled ? "TOAST_LIGHT_OVERLAY_ON" : "TOAST_LIGHT_OVERLAY_OFF")
                );
                LanguageManager::SaveConfig();
                break;
            case HotkeyAction::BigMapZoomIn: // 大地图放大
                if (MapRenderState::showBigMap) {
                    float oldZoom = MapRenderState::bigMapZoom;
                    bool ctrlDown = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
                    float zoomFactor = ctrlDown ? 1.40f : 1.20f;
                    float newZoom = std::min(oldZoom * zoomFactor, MapRenderState::GetBigMapMaxZoom());
                    if (newZoom != oldZoom) {
                        float k = newZoom / oldZoom;
                        MapRenderState::bigMapZoom = newZoom;
                        MapRenderState::bigMapOffsetX *= k;
                        MapRenderState::bigMapOffsetZ *= k;
                    }
                } else {
                    return HotkeyDispatchResult::PassThrough;
                }
                break;
            case HotkeyAction::BigMapZoomOut: // 大地图缩小
                if (MapRenderState::showBigMap) {
                    float oldZoom = MapRenderState::bigMapZoom;
                    bool ctrlDown = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
                    float zoomFactor = ctrlDown ? 1.40f : 1.20f;
                    float newZoom = std::max(oldZoom / zoomFactor, MapRenderState::GetBigMapMinZoom());
                    if (newZoom != oldZoom) {
                        float k = newZoom / oldZoom;
                        MapRenderState::bigMapZoom = newZoom;
                        MapRenderState::bigMapOffsetX *= k;
                        MapRenderState::bigMapOffsetZ *= k;
                    }
                } else {
                    return HotkeyDispatchResult::PassThrough;
                }
                break;
            case HotkeyAction::ToggleBigMapDimension: // 大地图切换浏览维度 (Shift 反向)
                if (MapRenderState::showBigMap) {
                    int curView = MapRenderState::GetEffectiveViewDimensionId();
                    if (curView < 0 || curView > 2) curView = 0;
                    bool reverse = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
                    int nextView = reverse ? ((curView + 2) % 3) : ((curView + 1) % 3);
                    if (nextView != curView) {
                        MapRenderState::SaveDimCamera(curView, g_smoothPX, g_smoothPZ);
                        MapRenderState::bigMapViewDimensionId = nextView;
                        MapRenderState::RestoreDimCamera(nextView, curView, g_smoothPX, g_smoothPZ);
                        MapRenderState::clearGPUCache.store(true);
                        MapRenderState::hoverBiomeAlpha = 0.0f;
                        MapRenderState::hoverBiomeTargetAlpha = 0.0f;
                        MapRenderState::hoverBiomeHasValidResult = false;
                        MapCacheManager::SwitchViewDimension(nextView);
                    }
                } else {
                    return HotkeyDispatchResult::PassThrough;
                }
                break;
            case HotkeyAction::SwitchWaypointSet: // 循环切换路径点集合
                WaypointManager::CycleNextWaypointSet();
                LanguageManager::SaveConfig();
                break;
            case HotkeyAction::ToggleSeedMap: // 种子地图
                NativeIME::Close();
                if (!MapRenderState::showBigMap) {
                    MapRenderState::showBigMap = true;
                    MapRenderState::bigMapViewDimensionId = -999;
                    MapRenderState::bigMapOffsetX = 0;
                    MapRenderState::bigMapOffsetZ = 0;
                    MapRenderState::showSeedMap = true;
                } else {
                    MapRenderState::showSeedMap = !MapRenderState::showSeedMap;
                }
                break;
            case HotkeyAction::ToggleHighways: // 主干道开关
                MapRenderState::anarchyHighways = !MapRenderState::anarchyHighways;
                LanguageManager::SaveConfig();
                break;
            case HotkeyAction::ToggleAnarchySettings: // 无规则探测设置
                NativeIME::Close();
                if (MapRenderState::showUnifiedSettings && MapRenderState::settingsActiveTab == (int)MapRenderState::SettingsTab::Anarchy) {
                    MapRenderState::CloseUnifiedSettings();
                } else {
                    MapRenderState::OpenUnifiedSettings(MapRenderState::SettingsTab::Anarchy);
                }
                break;
            case HotkeyAction::ToggleDrawingMode: // 涂鸦标注模式
                if (!MapRenderState::showBigMap) {
                    NativeIME::Close();
                    MapRenderState::showBigMap = true;
                    MapRenderState::bigMapViewDimensionId = -999;
                    MapRenderState::bigMapOffsetX = 0;
                    MapRenderState::bigMapOffsetZ = 0;
                    DrawingManager::s_drawingMode = true;
                } else {
                    DrawingManager::ToggleDrawingMode();
                }
                break;
            case HotkeyAction::EnlargeMinimap: // 放大小地图 (切换模式)
                MapRenderState::g_enlargeToggled = !MapRenderState::g_enlargeToggled;
                break;
            case HotkeyAction::CenterCamera: // 回到玩家位置并锁定跟随
                if (!MapRenderState::showBigMap) return HotkeyDispatchResult::NotHandled;
                MapRenderState::bigMapFollowPlayer = true;
                MapRenderState::CenterCameraOnViewDimension(g_smoothPX, g_smoothPZ);
                LanguageManager::SaveConfig();
                MapRenderState::TriggerMinimapToast(LanguageManager::GetText("TOAST_BIGMAP_FOLLOW_ON"));
                break;
            case HotkeyAction::ToggleFollowPlayer: // 切换锁定跟随
                if (!MapRenderState::showBigMap) return HotkeyDispatchResult::NotHandled;
                MapRenderState::bigMapFollowPlayer = !MapRenderState::bigMapFollowPlayer;
                if (MapRenderState::bigMapFollowPlayer) {
                    MapRenderState::CenterCameraOnViewDimension(g_smoothPX, g_smoothPZ);
                }
                LanguageManager::SaveConfig();
                MapRenderState::TriggerMinimapToast(MapRenderState::bigMapFollowPlayer ?
                    LanguageManager::GetText("TOAST_BIGMAP_FOLLOW_ON") :
                    LanguageManager::GetText("TOAST_BIGMAP_FOLLOW_OFF"));
                break;
            case HotkeyAction::ToggleBigMapUI: // 隐藏/恢复大地图全套界面
                if (!MapRenderState::showBigMap) return HotkeyDispatchResult::NotHandled;
                MapRenderState::bigMapHideUI = !MapRenderState::bigMapHideUI;
                MapRenderState::TriggerMinimapToast(MapRenderState::bigMapHideUI ?
                    LanguageManager::GetText("TOAST_BIGMAP_HIDE_UI_ON") :
                    LanguageManager::GetText("TOAST_BIGMAP_HIDE_UI_OFF"));
                break;
            default:
                return HotkeyDispatchResult::NotHandled;
        }

        SyncMouseCaptureForHotkey();
        return HotkeyDispatchResult::Handled;
    }

    // 静态初始化阶段把执行器交给原生键位模块（只在一个 TU 中包含本头文件，无重复注册风险）。
    inline bool const g_hotkeyHandlerRegistered = [] {
        ::ChiyanMap::Input::SetHotkeyActionHandler(&DispatchHotkeyAction);
        return true;
    }();

    inline LRESULT __stdcall WndProcHook(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
        if (MapRenderState::g_isShuttingDown.load()) {
            if (oWndProc) return CallWindowProc(oWndProc, hWnd, uMsg, wParam, lParam);
            return DefWindowProc(hWnd, uMsg, wParam, lParam);
        }
        // 【硬核硬件光标守护】游戏底层维护了一个负数的隐藏层级，导致脱离小框后鼠标在游戏画面上彻底隐形。
        // 这里我们在主线程通过 ShowCursor(TRUE) 将层级强制拉回 >=0 的可见状态！
        bool isNativeTyping = NativeIME::isTyping.load();
        static bool s_wasNativeTyping = false;
        static int s_cursorForceCount = 0;
        if (isNativeTyping && !s_wasNativeTyping) {
            s_wasNativeTyping = true;
            s_cursorForceCount = 0;
            int currentCount = ShowCursor(TRUE);
            s_cursorForceCount++;
            int guard = 0;
            while (currentCount < 0 && ++guard < 20) {
                currentCount = ShowCursor(TRUE);
                s_cursorForceCount++;
            }
        } else if (!isNativeTyping && s_wasNativeTyping) {
            s_wasNativeTyping = false;
            while (s_cursorForceCount > 0) {
                ShowCursor(FALSE);
                s_cursorForceCount--;
            }
        }

        // 【防暂停黑科技】欺骗游戏底层，防止因为唤出原生的中文输入窗口导致游戏自动暂停！
        if (isNativeTyping) {
            // 当用户在当前输入框之外点击鼠标时，立即关闭原生输入控件并解除焦点脱离光标
            if (uMsg == WM_LBUTTONDOWN || uMsg == WM_RBUTTONDOWN || uMsg == WM_MBUTTONDOWN) {
                POINT pt = { (short)LOWORD(lParam), (short)HIWORD(lParam) };
                ClientToScreen(hWnd, &pt);
                int tx = NativeIME::targetX.load();
                int ty = NativeIME::targetY.load();
                int tw = NativeIME::targetW.load();
                int th = NativeIME::targetH.load();
                if (pt.x < tx || pt.x > tx + tw || pt.y < ty || pt.y > ty + th) {
                    NativeIME::Close();
                    isNativeTyping = false;
                }
            } else if (uMsg == WM_NCLBUTTONDOWN || uMsg == WM_NCRBUTTONDOWN || uMsg == WM_NCMBUTTONDOWN) {
                NativeIME::Close();
                isNativeTyping = false;
            }

            if (uMsg == WM_ACTIVATE && LOWORD(wParam) == WA_INACTIVE) return 0;
            if (uMsg == WM_ACTIVATEAPP && wParam == FALSE) return 0;
            if (uMsg == WM_KILLFOCUS) return 0;
        }

        // 焦点与窗口激活状态切换：确保失焦时解除 ClipCursor，重置拖拽交互状态，并在 UI 激活时保障硬件光标立即可见
        if (uMsg == WM_KILLFOCUS || (uMsg == WM_ACTIVATE && LOWORD(wParam) == WA_INACTIVE) || (uMsg == WM_ACTIVATEAPP && wParam == FALSE)) {
            SafeClipCursorInternal(NULL);
            g_tabHeld = false;
            g_bigMapFocusLostReset.store(true, std::memory_order_relaxed);
        } else if (uMsg == WM_SETFOCUS || (uMsg == WM_ACTIVATE && LOWORD(wParam) != WA_INACTIVE) || (uMsg == WM_ACTIVATEAPP && wParam != FALSE)) {
            g_bigMapFocusLostReset.store(true, std::memory_order_relaxed);
            if (MapRenderState::IsUIActive() || IsMinecraftNativeScreenOpen()) {
                SafeClipCursorInternal(NULL);
                SafeReleaseClientMouse();
                CURSORINFO curInfo = { sizeof(CURSORINFO) };
                if (GetCursorInfo(&curInfo) && !(curInfo.flags & CURSOR_SHOWING)) {
                    int guard = 0;
                    while (ShowCursor(TRUE) < 0 && ++guard < 20);
                }
                ImGuiMouseCursor cursor = ImGui::GetCurrentContext() ? ImGui::GetMouseCursor() : ImGuiMouseCursor_Arrow;
                LPCTSTR win32Cursor = IDC_ARROW;
                if (MapRenderState::IsUIActive()) {
                    switch (cursor) {
                        case ImGuiMouseCursor_Arrow:        win32Cursor = IDC_ARROW; break;
                        case ImGuiMouseCursor_TextInput:    win32Cursor = IDC_IBEAM; break;
                        case ImGuiMouseCursor_ResizeAll:    win32Cursor = IDC_SIZEALL; break;
                        case ImGuiMouseCursor_ResizeEW:     win32Cursor = IDC_SIZEWE; break;
                        case ImGuiMouseCursor_ResizeNS:     win32Cursor = IDC_SIZENS; break;
                        case ImGuiMouseCursor_ResizeNESW:   win32Cursor = IDC_SIZENESW; break;
                        case ImGuiMouseCursor_ResizeNWSE:   win32Cursor = IDC_SIZENWSE; break;
                        case ImGuiMouseCursor_Hand:         win32Cursor = IDC_HAND; break;
                        case ImGuiMouseCursor_NotAllowed:   win32Cursor = IDC_NO; break;
                        default:                            win32Cursor = IDC_ARROW; break;
                    }
                }
                SetCursor(LoadCursor(NULL, win32Cursor));
            } else {
                SafeGrabClientMouse();
                SafeHideHardwareCursor();
            }
        }

        if (!MapRenderState::IsUIActive() && !IsMinecraftNativeScreenOpen()) {
            if (uMsg == WM_LBUTTONDOWN || uMsg == WM_RBUTTONDOWN) {
                CURSORINFO curInfo = { sizeof(CURSORINFO) };
                if (GetCursorInfo(&curInfo) && (curInfo.flags & CURSOR_SHOWING)) {
                    SafeHideHardwareCursor();
                    SafeGrabClientMouse();
                }
            }
        }

        if (g_imguiInitialized && g_hasPlayer) {
            bool wasTextInputActive = NativeIME::isTyping.load() || (ImGui::GetCurrentContext() && ImGui::GetIO().WantTextInput);
            const auto holdHk = ::ChiyanMap::Input::GetEffectiveHotkey(HotkeyAction::HoldEntities);
            bool isHoldDown = (!holdHk.IsEmpty() && (uMsg == WM_KEYDOWN || uMsg == WM_SYSKEYDOWN) && wParam == (WPARAM)holdHk.key);

            // 当用户在全屏大地图按下实体头像热键（如 Tab）时：
            // 若此时并没有打开模态子窗口（如路径点管理、死亡点管理等），即使跳转坐标输入框曾被鼠标点击聚焦，
            // 也立即解除输入框聚焦，避免将光标锁定在坐标框中，确保热键能无阻碍切换大地图生物头像显示
            if (isHoldDown && MapRenderState::showBigMap && !MapRenderState::showWaypointUI && 
                !MapRenderState::showDeathPointUI && !MapRenderState::showBigMapSettings && 
                !MapRenderState::showMiniMapSettings && !MapRenderState::showHotkeySettings && 
                !MapRenderState::showCaveSettings && !MapRenderState::showExportPNGScreen && 
                !MapRenderState::showSeedMap && !MapRenderState::showAnarchySettings && !MapRenderState::showUnifiedSettings) {
                if (ImGui::GetCurrentContext()) {
                    ImGui::ClearActiveID();
                }
                wasTextInputActive = false;
            }

            ImGui_ImplWin32_WndProcHandler(hWnd, uMsg, wParam, lParam);
            
            bool isTextInputActive = wasTextInputActive;
            bool isTyping = isTextInputActive;
            if (::ChiyanMap::Input::IsNativeHotkeyManaged(HotkeyAction::HoldEntities) && !MapRenderState::IsUIActive()) {
                // 界面未激活时由原生键位注册负责 g_tabHeld 的按下/松开；界面激活时按键被 WndProc 吞噬，由下方逻辑接管。
            } else if (!holdHk.IsEmpty()) {
                if ((uMsg == WM_KEYDOWN || uMsg == WM_SYSKEYDOWN) && wParam == (WPARAM)holdHk.key) {
                    if (!isTextInputActive && MapRenderState::g_listeningHotkey == nullptr) {
                        uint8_t currentMods = 0;
                        if ((ReadPhysicalKeyState(VK_CONTROL) & 0x8000) != 0 || (ReadPhysicalKeyState(VK_LCONTROL) & 0x8000) != 0 || (ReadPhysicalKeyState(VK_RCONTROL) & 0x8000) != 0) currentMods |= MapRenderState::Hotkey::HK_MOD_CTRL;
                        if ((ReadPhysicalKeyState(VK_SHIFT) & 0x8000) != 0   || (ReadPhysicalKeyState(VK_LSHIFT) & 0x8000) != 0   || (ReadPhysicalKeyState(VK_RSHIFT) & 0x8000) != 0)   currentMods |= MapRenderState::Hotkey::HK_MOD_SHIFT;
                        if ((ReadPhysicalKeyState(VK_MENU) & 0x8000) != 0    || (ReadPhysicalKeyState(VK_LMENU) & 0x8000) != 0    || (ReadPhysicalKeyState(VK_RMENU) & 0x8000) != 0)    currentMods |= MapRenderState::Hotkey::HK_MOD_ALT;
                        if (uMsg == WM_SYSKEYDOWN) currentMods |= MapRenderState::Hotkey::HK_MOD_ALT;
                        if (ImGui::GetCurrentContext()) {
                            if (ImGui::GetIO().KeyCtrl)  currentMods |= MapRenderState::Hotkey::HK_MOD_CTRL;
                            if (ImGui::GetIO().KeyShift) currentMods |= MapRenderState::Hotkey::HK_MOD_SHIFT;
                            if (ImGui::GetIO().KeyAlt)   currentMods |= MapRenderState::Hotkey::HK_MOD_ALT;
                        }
                        if (currentMods == holdHk.modifiers) {
                            g_tabHeld = true;
                            if (MapRenderState::showBigMap) {
                                MapRenderState::bigMapShowEntities = !MapRenderState::bigMapShowEntities;
                                LanguageManager::SaveConfig();
                            }
                        }
                    }
                }
                if ((uMsg == WM_KEYUP || uMsg == WM_SYSKEYUP) && (wParam == (WPARAM)holdHk.key ||
                    (wParam == VK_CONTROL && (holdHk.modifiers & MapRenderState::Hotkey::HK_MOD_CTRL)) ||
                    (wParam == VK_SHIFT   && (holdHk.modifiers & MapRenderState::Hotkey::HK_MOD_SHIFT)) ||
                    (wParam == VK_MENU    && (holdHk.modifiers & MapRenderState::Hotkey::HK_MOD_ALT)))) {
                    g_tabHeld = false;
                }
            } else {
                g_tabHeld = false;
            }
            if (uMsg == WM_KILLFOCUS) {
                g_tabHeld = false;
            }

            // [快捷键重绑捕获] 当用户在快捷键设置面板点击某个按键后，捕获单键或多键组合
            // 只要处于监听状态，无条件优先捕获键盘输入，必须在 IsUIActive() 吞噬逻辑之前执行
            if ((uMsg == WM_KEYDOWN || uMsg == WM_SYSKEYDOWN) && MapRenderState::g_listeningHotkey != nullptr &&
                (MapRenderState::showHotkeySettings || MapRenderState::showUnifiedSettings)) {
                if (wParam == VK_ESCAPE) {
                    // Esc 取消重绑
                    MapRenderState::g_listeningHotkey = nullptr;
                    MapRenderState::g_listeningModifiers = 0;
                    return 1;
                } else if (wParam == VK_F11) {
                    // F11 (全屏切换) 透传，不作为可绑定按键
                    return CallWindowProc(oWndProc, hWnd, uMsg, wParam, lParam);
                } else if (wParam == VK_CONTROL || wParam == VK_LCONTROL || wParam == VK_RCONTROL) {
                    MapRenderState::g_listeningModifiers |= MapRenderState::Hotkey::HK_MOD_CTRL;
                    return 1;
                } else if (wParam == VK_SHIFT || wParam == VK_LSHIFT || wParam == VK_RSHIFT) {
                    MapRenderState::g_listeningModifiers |= MapRenderState::Hotkey::HK_MOD_SHIFT;
                    return 1;
                } else if (wParam == VK_MENU || wParam == VK_LMENU || wParam == VK_RMENU) {
                    MapRenderState::g_listeningModifiers |= MapRenderState::Hotkey::HK_MOD_ALT;
                    return 1;
                } else {
                    // 用户按下了组合主键！汇总修饰键
                    uint8_t mods = MapRenderState::g_listeningModifiers;
                    if ((ReadPhysicalKeyState(VK_CONTROL) & 0x8000) != 0 || (ReadPhysicalKeyState(VK_LCONTROL) & 0x8000) != 0 || (ReadPhysicalKeyState(VK_RCONTROL) & 0x8000) != 0) mods |= MapRenderState::Hotkey::HK_MOD_CTRL;
                    if ((ReadPhysicalKeyState(VK_SHIFT) & 0x8000) != 0   || (ReadPhysicalKeyState(VK_LSHIFT) & 0x8000) != 0   || (ReadPhysicalKeyState(VK_RSHIFT) & 0x8000) != 0)   mods |= MapRenderState::Hotkey::HK_MOD_SHIFT;
                    if ((ReadPhysicalKeyState(VK_MENU) & 0x8000) != 0    || (ReadPhysicalKeyState(VK_LMENU) & 0x8000) != 0    || (ReadPhysicalKeyState(VK_RMENU) & 0x8000) != 0)    mods |= MapRenderState::Hotkey::HK_MOD_ALT;
                    if (uMsg == WM_SYSKEYDOWN) mods |= MapRenderState::Hotkey::HK_MOD_ALT;
                    if (ImGui::GetCurrentContext()) {
                        if (ImGui::GetIO().KeyCtrl)  mods |= MapRenderState::Hotkey::HK_MOD_CTRL;
                        if (ImGui::GetIO().KeyShift) mods |= MapRenderState::Hotkey::HK_MOD_SHIFT;
                        if (ImGui::GetIO().KeyAlt)   mods |= MapRenderState::Hotkey::HK_MOD_ALT;
                    }

                    if (MapRenderState::g_listeningHotkey == &MapRenderState::g_hotkeys.openBigMap && (int)wParam == 0) {
                        // 严禁将 openBigMap 置为空
                    } else {
                        MapRenderState::g_listeningHotkey->key = (int)wParam;
                        MapRenderState::g_listeningHotkey->modifiers = mods;
                        LanguageManager::SaveConfig();
                    }
                    MapRenderState::g_listeningHotkey = nullptr;
                    MapRenderState::g_listeningModifiers = 0;
                }
                return 1;
            }
            // 监听状态下吸收修饰键松开消息，更新修饰键状态并防止误穿透
            // 若用户未按下其他按键而直接松开修饰键，则视为将该修饰键独立绑定为目标快捷键
            if ((uMsg == WM_KEYUP || uMsg == WM_SYSKEYUP) && MapRenderState::g_listeningHotkey != nullptr &&
                (MapRenderState::showHotkeySettings || MapRenderState::showUnifiedSettings)) {
                if (wParam == VK_CONTROL || wParam == VK_LCONTROL || wParam == VK_RCONTROL) {
                    uint8_t remainingMods = MapRenderState::g_listeningModifiers & ~MapRenderState::Hotkey::HK_MOD_CTRL;
                    if (MapRenderState::g_listeningHotkey != nullptr) {
                        MapRenderState::g_listeningHotkey->key = VK_CONTROL;
                        MapRenderState::g_listeningHotkey->modifiers = remainingMods;
                        LanguageManager::SaveConfig();
                        MapRenderState::g_listeningHotkey = nullptr;
                        MapRenderState::g_listeningModifiers = 0;
                        return 1;
                    }
                } else if (wParam == VK_SHIFT || wParam == VK_LSHIFT || wParam == VK_RSHIFT) {
                    uint8_t remainingMods = MapRenderState::g_listeningModifiers & ~MapRenderState::Hotkey::HK_MOD_SHIFT;
                    if (MapRenderState::g_listeningHotkey != nullptr) {
                        MapRenderState::g_listeningHotkey->key = VK_SHIFT;
                        MapRenderState::g_listeningHotkey->modifiers = remainingMods;
                        LanguageManager::SaveConfig();
                        MapRenderState::g_listeningHotkey = nullptr;
                        MapRenderState::g_listeningModifiers = 0;
                        return 1;
                    }
                } else if (wParam == VK_MENU || wParam == VK_LMENU || wParam == VK_RMENU) {
                    uint8_t remainingMods = MapRenderState::g_listeningModifiers & ~MapRenderState::Hotkey::HK_MOD_ALT;
                    if (MapRenderState::g_listeningHotkey != nullptr) {
                        MapRenderState::g_listeningHotkey->key = VK_MENU;
                        MapRenderState::g_listeningHotkey->modifiers = remainingMods;
                        LanguageManager::SaveConfig();
                        MapRenderState::g_listeningHotkey = nullptr;
                        MapRenderState::g_listeningModifiers = 0;
                        return 1;
                    }
                }
            }

            // [快捷键增强] Ctrl+Z 撤销与 Ctrl+Y / Ctrl+Shift+Z 重做：
            // 1. 涂鸦标注模式打开时优先撤销/重做涂鸦图元；
            // 2. 快捷键设置面板打开且非监听态时，撤销快捷键修改；
            // 3. 路径点管理器或全屏大地图打开时，恢复最近删除的路径点。
            if ((uMsg == WM_KEYDOWN || uMsg == WM_SYSKEYDOWN)) {
                bool ctrlDownF = (ReadPhysicalKeyState(VK_CONTROL) & 0x8000) != 0 || (ReadPhysicalKeyState(VK_LCONTROL) & 0x8000) != 0 || (ReadPhysicalKeyState(VK_RCONTROL) & 0x8000) != 0;
                bool shiftDownF = (ReadPhysicalKeyState(VK_SHIFT) & 0x8000) != 0 || (ReadPhysicalKeyState(VK_LSHIFT) & 0x8000) != 0 || (ReadPhysicalKeyState(VK_RSHIFT) & 0x8000) != 0;
                if (ctrlDownF && !shiftDownF && wParam == 'F' &&
                    MapRenderState::showUnifiedSettings && MapRenderState::g_listeningHotkey == nullptr) {
                    MapRenderState::settingsFocusSearchRequested = true;
                    return 1;
                }
            }
            if (!isTyping && (uMsg == WM_KEYDOWN || uMsg == WM_SYSKEYDOWN)) {
                bool ctrlDown = (ReadPhysicalKeyState(VK_CONTROL) & 0x8000) != 0 || (ReadPhysicalKeyState(VK_LCONTROL) & 0x8000) != 0 || (ReadPhysicalKeyState(VK_RCONTROL) & 0x8000) != 0;
                bool shiftDown = (ReadPhysicalKeyState(VK_SHIFT) & 0x8000) != 0 || (ReadPhysicalKeyState(VK_LSHIFT) & 0x8000) != 0 || (ReadPhysicalKeyState(VK_RSHIFT) & 0x8000) != 0;
                if (ctrlDown && (wParam == 'Z' || wParam == 'Y')) {
                    if (MapRenderState::showBigMap && DrawingManager::s_drawingMode) {
                        // 涂鸦标注模式下优先处理：Ctrl+Z 撤销，Ctrl+Y 或 Ctrl+Shift+Z 重做
                        if (wParam == 'Y' || (wParam == 'Z' && shiftDown)) {
                            if (DrawingManager::CanRedo()) {
                                DrawingManager::Redo();
                            }
                            return 1;
                        } else if (wParam == 'Z' && !shiftDown) {
                            if (DrawingManager::CanUndo()) {
                                DrawingManager::Undo();
                            }
                            return 1;
                        }
                    } else if ((MapRenderState::showHotkeySettings || (MapRenderState::showUnifiedSettings && MapRenderState::settingsActiveTab == (int)MapRenderState::SettingsTab::Hotkeys)) && MapRenderState::g_listeningHotkey == nullptr) {
                        if (wParam == 'Z' && !shiftDown) {
                            MapRenderState::g_hotkeyUndoRequested.store(true);
                            return 1;
                        }
                    } else if ((MapRenderState::showWaypointUI || MapRenderState::showBigMap) && WaypointManager::GetDeletedWaypointCount() > 0) {
                        if (wParam == 'Z' && !shiftDown) {
                            MapRenderState::g_waypointRestoreRequested.store(true);
                            return 1;
                        }
                    }
                }
            }

            // 热键触发 (打字状态下失效，同时不影响原生聊天栏输入，支持多键组合)
            if (!isTyping && (uMsg == WM_KEYDOWN || uMsg == WM_SYSKEYDOWN)) {
                // 【修复聊天框内误触快捷键】热键仅在「准心游玩画面」生效：当游戏处于聊天栏、
                // 容器、暂停菜单等原生界面时 isInGameInputEnabled() 为 false，此时让按键直接
                // 穿透给游戏，不再触发打开大地图等热键，避免输入指令时误开地图。
                // 模组自身界面激活时仍允许热键响应，例如再次按 M 键关闭大地图。
                bool nativeScreenOpen = IsMinecraftNativeScreenOpen();
                if (nativeScreenOpen && !MapRenderState::IsUIActive()) {
                    return CallWindowProc(oWndProc, hWnd, uMsg, wParam, lParam);
                }

                uint8_t currentMods = 0;
                if ((ReadPhysicalKeyState(VK_CONTROL) & 0x8000) != 0 || (ReadPhysicalKeyState(VK_LCONTROL) & 0x8000) != 0 || (ReadPhysicalKeyState(VK_RCONTROL) & 0x8000) != 0) currentMods |= MapRenderState::Hotkey::HK_MOD_CTRL;
                if ((ReadPhysicalKeyState(VK_SHIFT) & 0x8000) != 0   || (ReadPhysicalKeyState(VK_LSHIFT) & 0x8000) != 0   || (ReadPhysicalKeyState(VK_RSHIFT) & 0x8000) != 0)   currentMods |= MapRenderState::Hotkey::HK_MOD_SHIFT;
                if ((ReadPhysicalKeyState(VK_MENU) & 0x8000) != 0    || (ReadPhysicalKeyState(VK_LMENU) & 0x8000) != 0    || (ReadPhysicalKeyState(VK_RMENU) & 0x8000) != 0)    currentMods |= MapRenderState::Hotkey::HK_MOD_ALT;
                if (uMsg == WM_SYSKEYDOWN) currentMods |= MapRenderState::Hotkey::HK_MOD_ALT;
                if (ImGui::GetCurrentContext()) {
                    if (ImGui::GetIO().KeyCtrl)  currentMods |= MapRenderState::Hotkey::HK_MOD_CTRL;
                    if (ImGui::GetIO().KeyShift) currentMods |= MapRenderState::Hotkey::HK_MOD_SHIFT;
                    if (ImGui::GetIO().KeyAlt)   currentMods |= MapRenderState::Hotkey::HK_MOD_ALT;
                }

                auto matches = [&](HotkeyAction candidate) {
                    // 原生注册的动作：界面未激活时由 KeyRegistry 回调处理（此处跳过避免双重触发）；
                    // 但界面激活时按键会被 WndProc 吞噬、原生回调收不到，因此改由 WndProc 补发，
                    // 否则“再次按下关闭界面”会失效（原版键位只在界面外生效）。
                    if (!ShouldUseLegacyHotkey(candidate) && !MapRenderState::IsUIActive()) return false;
                    const auto hk = ::ChiyanMap::Input::GetEffectiveHotkey(candidate);
                    return !hk.IsEmpty() && hk.key == (int)wParam && hk.modifiers == currentMods;
                };

                HotkeyAction action = HotkeyAction::Count;
                auto tryMatch = [&](HotkeyAction candidate) {
                    if (action == HotkeyAction::Count && matches(candidate)) action = candidate;
                };

                // 与旧版 if/else 链保持一致的优先级；被原生键位注册接管的动作在 matches() 中跳过。
                tryMatch(HotkeyAction::OpenBigMap);
                tryMatch(HotkeyAction::OpenWaypointMgr);
                tryMatch(HotkeyAction::QuickCreateWaypoint);
                tryMatch(HotkeyAction::OpenDeathPointMgr);
                tryMatch(HotkeyAction::ToggleMinimap);
                tryMatch(HotkeyAction::ToggleMinimapShape);
                tryMatch(HotkeyAction::ToggleMinimapRot);
                tryMatch(HotkeyAction::TogglePreferOwWaypoints);
                tryMatch(HotkeyAction::Toggle3DWaypoints);
                tryMatch(HotkeyAction::ToggleDoubleMinZoom);
                tryMatch(HotkeyAction::ToggleTransBg);
                tryMatch(HotkeyAction::ToggleViewDistance);
                tryMatch(HotkeyAction::ToggleSimulationDistance);
                tryMatch(HotkeyAction::MinimapZoomIn);
                tryMatch(HotkeyAction::MinimapZoomOut);
                tryMatch(HotkeyAction::ToggleSlimeChunks);
                tryMatch(HotkeyAction::ToggleLightOverlay);
                tryMatch(HotkeyAction::SwitchWaypointSet);
                tryMatch(HotkeyAction::ToggleSeedMap);
                tryMatch(HotkeyAction::ToggleHighways);
                tryMatch(HotkeyAction::ToggleAnarchySettings);
                tryMatch(HotkeyAction::ToggleDrawingMode);
                if (MapRenderState::enlargeMinimapToggle) tryMatch(HotkeyAction::EnlargeMinimap);
                if (MapRenderState::showBigMap) {
                    // CenterCamera / ToggleFollowPlayer 在绘制循环里用 ImGui::IsKeyPressed 处理，
                    // 这里不再重复匹配，避免原生键位下与绘制循环双重触发。
                    tryMatch(HotkeyAction::ToggleBigMapUI);
                    tryMatch(HotkeyAction::BigMapZoomIn);
                    tryMatch(HotkeyAction::BigMapZoomOut);
                    tryMatch(HotkeyAction::ToggleBigMapDimension);
                    // 兼容旧版硬编码的 Home / F1 兜底（无修饰键时）
                    if (action == HotkeyAction::Count && currentMods == 0) {
                        if ((int)wParam == VK_HOME) action = HotkeyAction::CenterCamera;
                        else if ((int)wParam == VK_F1) action = HotkeyAction::ToggleBigMapUI;
                    }
                }

                if (action != HotkeyAction::Count) {
                    auto res = DispatchHotkeyAction(action, true);
                    if (res == HotkeyDispatchResult::PassThrough) {
                        return CallWindowProc(oWndProc, hWnd, uMsg, wParam, lParam);
                    }
                    if (res == HotkeyDispatchResult::Handled) return 1;
                }
            }

            // 模组 UI 激活时的拦截器（净化所有多余逻辑，安全防穿透）
            if (MapRenderState::IsUIActive()) {
                ClipCursor(NULL);
                if (uMsg == WM_KEYDOWN && wParam == VK_ESCAPE) {
                    NativeIME::Close();

                    // 1. 如果当前有任何 ImGui 弹窗（右键菜单、模态弹窗等）处于开启状态，
                    // 仅关闭该弹窗/菜单，不关闭任何外层面板和大地图。
                    // ImGui 内部已通过 WndProcHandler 收到 Escape 键事件，在此仅阻断穿透。
                    if (ImGui::GetCurrentContext() && ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup)) {
                        return 1;
                    }

                    // 2. 如果当前有子窗口/面板处于开启状态，优先逐层关闭子窗口
                    if (MapRenderState::showTeleportNotConnectedWarning) {
                        MapRenderState::showTeleportNotConnectedWarning = false;
                    } else if (MapRenderState::showNewMapModal) {
                        MapRenderState::showNewMapModal = false;
                    } else if (MapRenderState::showRenameMapModal) {
                        MapRenderState::showRenameMapModal = false;
                    } else if (MapRenderState::showConnectMapModal) {
                        MapRenderState::showConnectMapModal = false;
                    } else if (MapRenderState::showMapSelectionUI) {
                        MapRenderState::showMapSelectionUI = false;
                    } else if (MapRenderState::showUnifiedSettings) {
                        MapRenderState::CloseUnifiedSettings();
                    } else if (MapRenderState::showHotkeySettings) {
                        MapRenderState::showHotkeySettings = false;
                        MapRenderState::g_listeningHotkey = nullptr;
                    } else if (MapRenderState::showMiniMapPosSettings) {
                        MapRenderState::showMiniMapPosSettings = false;
                        MapRenderState::showBigMap = true;
                        if (MapRenderState::settingsReturnOnClose) {
                            MapRenderState::ReturnToSettingsIfNeeded();
                        } else {
                            MapRenderState::OpenUnifiedSettings(MapRenderState::SettingsTab::MiniMap);
                        }
                    } else if (MapRenderState::showMiniMapSettings) {
                        MapRenderState::showMiniMapSettings = false;
                    } else if (MapRenderState::showBigMapSettings) {
                        MapRenderState::showBigMapSettings = false;
                    } else if (MapRenderState::showCaveSettings) {
                        MapRenderState::showCaveSettings = false;
                    } else if (MapRenderState::showAnarchySettings) {
                        MapRenderState::showAnarchySettings = false;
                    } else if (MapRenderState::showExportPNGScreen) {
                        if (MapRenderState::exportStage.load() != 1) {
                            MapRenderState::showExportPNGScreen = false;
                        }
                    } else if (MapRenderState::showSeedMap) {
                        MapRenderState::showSeedMap = false;
                        MapRenderState::ReturnToSettingsIfNeeded();
                    } else if (MapRenderState::showWaypointUI) {
                        MapRenderState::showWaypointUI = false;
                        MapRenderState::addWaypointFromBigMap = false;
                    } else if (MapRenderState::showDeathPointUI) {
                        MapRenderState::showDeathPointUI = false;
                    } else if (MapRenderState::showBigMap) {
                        if (MapRenderState::hasExportSelection) {
                            MapRenderState::hasExportSelection = false;
                        } else if (MapRenderState::bigMapHideUI) {
                            MapRenderState::bigMapHideUI = false;
                            MapRenderState::TriggerMinimapToast(LanguageManager::GetText("TOAST_BIGMAP_HIDE_UI_OFF"));
                        } else {
                            // 3. 只有在没有任何子窗口和菜单时，才关闭全屏大地图
                            MapRenderState::showBigMap = false;
                        }
                    }
                    if (!MapRenderState::IsUIActive()) {
                        if (IsMinecraftNativeScreenOpen()) {
                            SafeReleaseClientMouse();
                            SafeClipCursorInternal(NULL);
                            SafeShowHardwareCursor();
                        } else {
                            SafeGrabClientMouse();
                            SafeHideHardwareCursor();
                        }
                    }
                    return 1;
                }
                
                // 【彻底杜绝内核句柄泄漏】若不将 WM_INPUT 转交 DefWindowProc，系统无法释放 HRAWINPUT 内核结构，会导致原始输入缓冲区溢出与消息队列积压卡顿；转交 DefWindowProcW 既完成排空释放，又不传给游戏 oWndProc
                if (uMsg == WM_INPUT || uMsg == WM_INPUT_DEVICE_CHANGE) {
                    return DefWindowProcW(hWnd, uMsg, wParam, lParam);
                }
                if (uMsg >= WM_MOUSEFIRST && uMsg <= WM_MOUSELAST) return 1;
                if (uMsg >= 0x0240 && uMsg <= 0x0253) return 1; // WM_POINTERFIRST ~ WM_POINTERLAST (WM_POINTERDOWN 等)

                // 键盘“按下”仍吞噬，防止游戏内人物移动/触发动作；
                // 但“抬起”必须放行给游戏——否则游戏的 Keymapping 会卡在“按下”状态，
                // 下一次物理按下被当成自动重复而不触发回调，表现为需要连按两次才能开关界面。
                if (uMsg >= WM_KEYFIRST && uMsg <= WM_KEYLAST && uMsg != WM_KEYUP && uMsg != WM_SYSKEYUP && wParam != VK_F11) {
                    if (isTyping) {
                        return DefWindowProcW(hWnd, uMsg, wParam, lParam);
                    }
                    return 1;
                }
                
                if (uMsg == WM_SETCURSOR && LOWORD(lParam) == HTCLIENT) {
                    SafeShowHardwareCursor();
                    ImGuiMouseCursor cursor = ImGui::GetCurrentContext() ? ImGui::GetMouseCursor() : ImGuiMouseCursor_Arrow;
                    LPCTSTR win32Cursor = IDC_ARROW;
                    switch (cursor) {
                        case ImGuiMouseCursor_Arrow:        win32Cursor = IDC_ARROW; break;
                        case ImGuiMouseCursor_TextInput:    win32Cursor = IDC_IBEAM; break;
                        case ImGuiMouseCursor_ResizeAll:    win32Cursor = IDC_SIZEALL; break;
                        case ImGuiMouseCursor_ResizeEW:     win32Cursor = IDC_SIZEWE; break;
                        case ImGuiMouseCursor_ResizeNS:     win32Cursor = IDC_SIZENS; break;
                        case ImGuiMouseCursor_ResizeNESW:   win32Cursor = IDC_SIZENESW; break;
                        case ImGuiMouseCursor_ResizeNWSE:   win32Cursor = IDC_SIZENWSE; break;
                        case ImGuiMouseCursor_Hand:         win32Cursor = IDC_HAND; break;
                        case ImGuiMouseCursor_NotAllowed:   win32Cursor = IDC_NO; break;
                        default:                            win32Cursor = IDC_ARROW; break;
                    }
                    SafeSetCursorInternal(LoadCursor(NULL, win32Cursor));
                    return TRUE;
                }
            }
        }
        return CallWindowProc(oWndProc, hWnd, uMsg, wParam, lParam);
    }

    inline int g_appliedUiFontMode = -1;
    inline bool g_appliedForceUnicodeFont = false;
    inline std::string g_appliedUiLang = "";
    inline bool g_loadedPixelFont = false;
    inline std::string g_loadedPixelFontName = "";
    // 仅在纯英文/拉丁语系且未开启“强制 Unicode”时非空：用于含中文/非拉丁字符的单个文本框、路径点与标签实时切换为 GNU Unifont
    inline ImFont* g_pixelUnicodeFont = nullptr;

    inline bool TextNeedsUnicodePixelFont(const char* text) {
        if (!text) return false;
        const unsigned char* p = reinterpret_cast<const unsigned char*>(text);
        while (*p) {
            if (*p >= 0xC2) {
                unsigned int cp = 0;
                if ((*p & 0xE0) == 0xC0 && (p[1] & 0xC0) == 0x80) {
                    cp = ((*p & 0x1F) << 6) | (p[1] & 0x3F);
                    p += 2;
                } else if ((*p & 0xF0) == 0xE0 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80) {
                    cp = ((*p & 0x0F) << 12) | ((p[1] & 0x3F) << 6) | (p[2] & 0x3F);
                    p += 3;
                } else if ((*p & 0xF8) == 0xF0 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80 && (p[3] & 0xC0) == 0x80) {
                    cp = ((*p & 0x07) << 18) | ((p[1] & 0x3F) << 12) | ((p[2] & 0x3F) << 6) | (p[3] & 0x3F);
                    p += 4;
                } else {
                    ++p;
                    continue;
                }
                if (cp >= 0x0100 && cp != 0x0178 && !(cp >= 0x0391 && cp <= 0x03C9)) {
                    return true;
                }
            } else {
                ++p;
            }
        }
        return false;
    }

    inline ImFont* PickFontForText(const char* text) {
        if (g_pixelUnicodeFont != nullptr && TextNeedsUnicodePixelFont(text)) {
            return g_pixelUnicodeFont;
        }
        return ImGui::GetFont();
    }

    inline bool IsMixedOrNonLatinLanguage(const std::string& lang) {
        return lang == "zh_CN" || lang == "zh_TW" || lang == "ja" || lang == "ko" ||
               lang == "th" || lang == "ru" || lang == "uk" || lang == "vi";
    }

    inline void InitImGuiFonts(ImGuiIO& io) {
        io.Fonts->Clear();

        ImFontConfig config;
        config.OversampleH = 1;
        config.OversampleV = 1;

        g_loadedPixelFont = false;
        g_loadedPixelFontName.clear();
        g_pixelUnicodeFont = nullptr;
        InputIMEHelper::g_pickFontForText = nullptr;
        g_appliedUiFontMode = std::clamp(MapRenderState::uiFontMode, 0, 1);
        g_appliedForceUnicodeFont = MapRenderState::forceUnicodeFont;
        g_appliedUiLang = LanguageManager::g_currentLanguage;

        bool loadedBase = false;
        if (g_appliedUiFontMode == 0) {
            const auto& unifontData = EmbeddedMinecraftFont::GetUnifontData();
            const auto& mojangData  = EmbeddedMinecraftFont::GetMojangData();
            bool useUnifontForAscii = g_appliedForceUnicodeFont || IsMixedOrNonLatinLanguage(g_appliedUiLang);

            ImFontConfig pxCfg;
            pxCfg.OversampleH = 1;
            pxCfg.OversampleV = 1;
            pxCfg.PixelSnapH = true;
            pxCfg.FontDataOwnedByAtlas = false; // 静态缓存持有内存，避免 ImGui 重复释放

            if (!useUnifontForAscii && !mojangData.empty()) {
                // 纯英文/拉丁语系且未开启“强制 Unicode”：英文等字符使用 Mojang-Regular.ttf
                ImFont* base = io.Fonts->AddFontFromMemoryTTF(
                    const_cast<uint8_t*>(mojangData.data()), (int)mojangData.size(),
                    18.0f, &pxCfg, io.Fonts->GetGlyphRangesDefault()
                );
                if (base != nullptr) {
                    pxCfg.MergeMode = true;
                    // 中文等非 ASCII 字符回退使用 gnu-unifont-16px-square.ttf（MergeMode 不覆盖基础字库已有的英文字符）
                    if (!unifontData.empty()) {
                        io.Fonts->AddFontFromMemoryTTF(
                            const_cast<uint8_t*>(unifontData.data()), (int)unifontData.size(),
                            18.0f, &pxCfg, io.Fonts->GetGlyphRangesCyrillic()
                        );
                        io.Fonts->AddFontFromMemoryTTF(
                            const_cast<uint8_t*>(unifontData.data()), (int)unifontData.size(),
                            18.0f, &pxCfg, io.Fonts->GetGlyphRangesVietnamese()
                        );
                        io.Fonts->AddFontFromMemoryTTF(
                            const_cast<uint8_t*>(unifontData.data()), (int)unifontData.size(),
                            18.0f, &pxCfg, io.Fonts->GetGlyphRangesChineseFull()
                        );
                    }
                    g_loadedPixelFont = true;
                    g_loadedPixelFontName = "Mojang + Unifont";
                    loadedBase = true;
                    config.MergeMode = true;

                    // 额外构建一份纯 GNU Unifont 字库，供英文界面下含中文/非拉丁字符的单个文本框、路径点名称与标签实时切换
                    if (!unifontData.empty()) {
                        ImFontConfig uniCfg;
                        uniCfg.OversampleH = 1;
                        uniCfg.OversampleV = 1;
                        uniCfg.PixelSnapH = true;
                        uniCfg.FontDataOwnedByAtlas = false;
                        g_pixelUnicodeFont = io.Fonts->AddFontFromMemoryTTF(
                            const_cast<uint8_t*>(unifontData.data()), (int)unifontData.size(),
                            18.0f, &uniCfg, io.Fonts->GetGlyphRangesCyrillic()
                        );
                        if (g_pixelUnicodeFont != nullptr) {
                            uniCfg.MergeMode = true;
                            io.Fonts->AddFontFromMemoryTTF(
                                const_cast<uint8_t*>(unifontData.data()), (int)unifontData.size(),
                                18.0f, &uniCfg, io.Fonts->GetGlyphRangesVietnamese()
                            );
                            io.Fonts->AddFontFromMemoryTTF(
                                const_cast<uint8_t*>(unifontData.data()), (int)unifontData.size(),
                                18.0f, &uniCfg, io.Fonts->GetGlyphRangesChineseFull()
                            );
                            InputIMEHelper::g_pickFontForText = &PickFontForText;
                        }
                    }
                }
            }

            if (!loadedBase && !unifontData.empty()) {
                // 强制 Unicode 或中英混排语系：统一使用 gnu-unifont-16px-square.ttf
                ImFont* base = io.Fonts->AddFontFromMemoryTTF(
                    const_cast<uint8_t*>(unifontData.data()), (int)unifontData.size(),
                    18.0f, &pxCfg, io.Fonts->GetGlyphRangesCyrillic()
                );
                if (base != nullptr) {
                    pxCfg.MergeMode = true;
                    io.Fonts->AddFontFromMemoryTTF(
                        const_cast<uint8_t*>(unifontData.data()), (int)unifontData.size(),
                        18.0f, &pxCfg, io.Fonts->GetGlyphRangesVietnamese()
                    );
                    io.Fonts->AddFontFromMemoryTTF(
                        const_cast<uint8_t*>(unifontData.data()), (int)unifontData.size(),
                        18.0f, &pxCfg, io.Fonts->GetGlyphRangesChineseFull()
                    );
                    g_loadedPixelFont = true;
                    g_loadedPixelFontName = EmbeddedMinecraftFont::kUnifontDisplayName;
                    loadedBase = true;
                    config.MergeMode = true;
                }
            }
        }

        std::string baseFont = "c:\\Windows\\Fonts\\segoeui.ttf";
        if (!std::filesystem::exists(baseFont)) baseFont = "c:\\Windows\\Fonts\\arial.ttf";

        if (!loadedBase) {
            if (std::filesystem::exists(baseFont)) {
                io.Fonts->AddFontFromFileTTF(baseFont.c_str(), 18.0f, &config, io.Fonts->GetGlyphRangesCyrillic());
                config.MergeMode = true;
                io.Fonts->AddFontFromFileTTF(baseFont.c_str(), 18.0f, &config, io.Fonts->GetGlyphRangesVietnamese());
            } else {
                io.Fonts->AddFontDefault();
                config.MergeMode = true;
            }
        }

        std::string cnHan = "c:\\Windows\\Fonts\\msyh.ttc";
        if (std::filesystem::exists(cnHan)) {
            config.MergeMode = true;
            io.Fonts->AddFontFromFileTTF(cnHan.c_str(), 18.0f, &config, io.Fonts->GetGlyphRangesChineseFull());
        }

        std::string jpFont = "c:\\Windows\\Fonts\\meiryo.ttc";
        if (!std::filesystem::exists(jpFont)) jpFont = "c:\\Windows\\Fonts\\msgothic.ttc";
        if (std::filesystem::exists(jpFont)) {
            config.MergeMode = true;
            io.Fonts->AddFontFromFileTTF(jpFont.c_str(), 18.0f, &config, io.Fonts->GetGlyphRangesJapanese());
        }

        std::string koFont = "c:\\Windows\\Fonts\\malgun.ttf";
        if (std::filesystem::exists(koFont)) {
            config.MergeMode = true;
            io.Fonts->AddFontFromFileTTF(koFont.c_str(), 18.0f, &config, io.Fonts->GetGlyphRangesKorean());
        }

        std::string thFont = "c:\\Windows\\Fonts\\leelawdb.ttf";
        if (std::filesystem::exists(thFont)) {
            config.MergeMode = true;
            io.Fonts->AddFontFromFileTTF(thFont.c_str(), 18.0f, &config, io.Fonts->GetGlyphRangesThai());
        }

        std::string symbolFont = "c:\\Windows\\Fonts\\seguisym.ttf";
        if (std::filesystem::exists(symbolFont)) {
            // 包含 Arrows 块 (U+2190-U+21FF，用于 ↺ 重置按钮)、Miscellaneous Symbols 块 (U+2600-U+26FF) 与 Dingbats 块 (U+2700-U+27BF)
            static const ImWchar symbolRanges[] = { 0x2190, 0x21FF, 0x2600, 0x26FF, 0x2700, 0x27BF, 0 };
            config.MergeMode = true;
            io.Fonts->AddFontFromFileTTF(symbolFont.c_str(), 18.0f, &config, symbolRanges);
        }
    }

    inline void InitMapTexture() {
        if (!g_pd3dDevice) return;
        D3D11_TEXTURE2D_DESC desc;
        ZeroMemory(&desc, sizeof(desc));
        desc.Width = MAP_DATA_SIZE; desc.Height = MAP_DATA_SIZE;
        desc.MipLevels = 1; desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.SampleDesc.Count = 1; desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE; desc.CPUAccessFlags = 0;

        if (SUCCEEDED(g_pd3dDevice->CreateTexture2D(&desc, NULL, &g_mapTexture))) {
            D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc;
            ZeroMemory(&srvDesc, sizeof(srvDesc));
            srvDesc.Format = desc.Format; srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
            srvDesc.Texture2D.MipLevels = desc.MipLevels;
            if (FAILED(g_pd3dDevice->CreateShaderResourceView(g_mapTexture, &srvDesc, &g_mapTextureView))) {
                g_mapTexture->Release(); g_mapTexture = nullptr;
            }
        }
    }

    inline void BakingWorkerFunc() {
        // [性能] 使用 static 局部变量避免栈溢出 (缓冲合计约 6.3MB, 远超默认 1MB 栈大小)
        // 仅有一个持久化 worker 线程, 不会并发访问, static 安全。
        static mce::Color localColors[MAP_DATA_SIZE][MAP_DATA_SIZE];
        static float localHeights[MAP_DATA_SIZE][MAP_DATA_SIZE];
        static uint8_t localLights[MAP_DATA_SIZE][MAP_DATA_SIZE];
        static uint8_t bakedData[MAP_DATA_SIZE * MAP_DATA_SIZE * 4];

        while (true) {
            {
                std::unique_lock<std::mutex> lock(g_bakingMutex);
                g_bakingCV.wait(lock, [] { return g_bakingRequest.load() || g_bakingExit.load(); });
                if (g_bakingExit.load()) return;
                g_bakingRequest.store(false);
            }

            if (MapRenderState::g_isShuttingDown.load()) {
                g_textureBaking.store(false);
                continue;
            }

            float centerX, centerZ;
            uint64_t bakeGen = 0;
            {
                std::lock_guard<std::mutex> lock(g_mapDataMutex);
                std::memcpy(localColors, g_mapColors, sizeof(localColors));
                std::memcpy(localHeights, g_mapHeights, sizeof(localHeights));
                std::memcpy(localLights, g_mapLights, sizeof(localLights));
                centerX = static_cast<float>(g_lastRenderX);
                centerZ = static_cast<float>(g_lastRenderZ);
                bakeGen = g_bakeGeneration.load(std::memory_order_relaxed);
            }

            bool isCave = (MapRenderState::currentDimensionId == 1 || MapRenderState::g_caveModeActive);
            int curDim = MapRenderState::currentDimensionId;
            bool enableLighting = MapRenderState::mapLighting;
            float skyBright = MapRenderState::ComputeSkyLightBrightness(MapRenderState::g_gameTimeTicks.load(), curDim, false);

            for (int z = 0; z < MAP_DATA_SIZE; z++) {
                int rowOffset = z * MAP_DATA_SIZE;
                for (int x = 0; x < MAP_DATA_SIZE; x++) {
                    int index = (rowOffset + x) * 4;
                    mce::Color col = localColors[x][z];

                    if (col.a > 0.01f) {
                        float currentY = localHeights[x][z];
                        float northY = currentY, westY = currentY, northWestY = currentY;
                        if (z > 0 && localColors[x][z - 1].a > 0.01f && std::abs(currentY - localHeights[x][z - 1]) < 64.0f) northY = localHeights[x][z - 1];
                        if (x > 0 && localColors[x - 1][z].a > 0.01f && std::abs(currentY - localHeights[x - 1][z]) < 64.0f) westY = localHeights[x - 1][z];
                        if (x > 0 && z > 0 && localColors[x - 1][z - 1].a > 0.01f && std::abs(currentY - localHeights[x - 1][z - 1]) < 64.0f) northWestY = localHeights[x - 1][z - 1];

                        float shade = MapRenderState::ComputeTerrainShading(
                            currentY, northY, westY, northWestY,
                            MapRenderState::terrainSlopes,
                            MapRenderState::terrainDepth,
                            isCave,
                            localLights[x][z]
                        );
                        float fr = std::clamp(col.r * shade, 0.0f, 1.0f);
                        float fg = std::clamp(col.g * shade, 0.0f, 1.0f);
                        float fb = std::clamp(col.b * shade, 0.0f, 1.0f);
                        MapRenderState::ApplyMapLightingPrecomputed(fr, fg, fb, localLights[x][z], isCave, curDim, enableLighting, skyBright);
                        MapRenderState::ApplyLightOverlay(fr, fg, fb, localLights[x][z]);

                        bakedData[index]     = (uint8_t)(std::clamp(fr, 0.0f, 1.0f) * 255.0f);
                        bakedData[index + 1] = (uint8_t)(std::clamp(fg, 0.0f, 1.0f) * 255.0f);
                        bakedData[index + 2] = (uint8_t)(std::clamp(fb, 0.0f, 1.0f) * 255.0f);
                        bakedData[index + 3] = (uint8_t)(col.a * 255.0f);
                    } else {
                        bakedData[index] = bakedData[index+1] = bakedData[index+2] = bakedData[index+3] = 0;
                    }
                }
            }

            {
                std::lock_guard<std::mutex> lock(g_mapDataMutex);
                if (g_bakeGeneration.load(std::memory_order_relaxed) == bakeGen) {
                    std::memcpy(g_textureData, bakedData, sizeof(bakedData));
                    g_textureCenterX = centerX;
                    g_textureCenterZ = centerZ;
                    g_textureReadyToUpload.store(true);
                }
            }
            g_textureBaking.store(false);
        }
    }

    inline void UpdateMapTexture() {
        if (!g_pd3dDeviceContext || !g_mapTexture) return;

        // [关闭期安全] 烘焙线程在 shutdown() 50ms 等待窗口内可能仍在运行；若退出阶段已开始，
        // 不再启动新烘焙任务（防止 Detached 线程在进程静态析构阶段访问全局静态缓冲）。
        if (MapRenderState::g_isShuttingDown.load()) return;

        static int s_lastMinimapLightStep = -1;
        static bool s_lastMinimapLighting = true;
        int curLightStep = MapRenderState::GetCurrentLightStep(MapRenderState::currentDimensionId);
        if (curLightStep != s_lastMinimapLightStep || s_lastMinimapLighting != MapRenderState::mapLighting) {
            s_lastMinimapLightStep = curLightStep;
            s_lastMinimapLighting = MapRenderState::mapLighting;
            g_mapDataUpdated.store(true);
        }

        if (g_mapDataUpdated.load() && !g_textureBaking.load()) {
            g_textureBaking.store(true);
            g_mapDataUpdated.store(false);

            // [性能] 懒启动持久化烘焙线程，后续仅通过条件变量唤醒
            if (!g_bakingThread) {
                g_bakingThread = new std::thread(BakingWorkerFunc);
            }
            g_bakingRequest.store(true);
            g_bakingCV.notify_one();
        }

        if (g_textureReadyToUpload.load()) {
            std::lock_guard<std::mutex> lock(g_mapDataMutex);
            g_pd3dDeviceContext->UpdateSubresource(g_mapTexture, 0, NULL, g_textureData, MAP_DATA_SIZE * 4, 0);
            g_textureReadyToUpload.store(false);
        }
    }

    // [主世界路径点洞穴归属判定]
    // 判定路径点是否位于主世界洞穴内 (wp.dimId == 0)：
    // 1. 若显式指定 (wp.isCave == 0 为地表，1 为洞穴)，直接返回对应结果；
    // 2. 若自动判定 (wp.isCave == -1)，优先查询实时区块地表高度，其次查询缓存地表高度；
    //    若 wp.y < 地表站立高度 - 1，判定为洞穴内部；
    // 3. 未探索/无缓存区域启发式预估 (wp.y < 55 为洞穴)。命中准确高度后将结果固化至 wp.isCave。
    inline bool IsOverworldWaypointInCave(const Waypoint& wp) {
        if (wp.dimId != 0) return false;
        if (wp.isCave == 0) return false; // 显式地表
        if (wp.isCave == 1) return true;  // 显式洞穴

        // wp.isCave == -1 (自动判定)
        // 优先级 1: 实时已加载区块查询精确站立地表高度
        if (g_clientInstance && MapRenderState::currentDimensionId == 0) {
            BlockSource* region = g_clientInstance->getRegion();
            if (region) {
                short liveY = SafeGetSurfaceY(*region, wp.x, wp.z);
                if (liveY > -64 && liveY < 319) {
                    bool inCave = (wp.y < (int)liveY - 1);
                    wp.isCave = inCave ? 1 : 0;
                    return inCave;
                }
            }
        }

        // 优先级 2: 查询主世界地表缓存高度
        int16_t cachedY = MapCacheManager::GetCachedSurfaceHeight(wp.x, wp.z, false);
        if (cachedY != MapCacheManager::HEIGHT_UNKNOWN && cachedY > -64 && cachedY < 319) {
            bool inCave = (wp.y < (int)cachedY - 1);
            wp.isCave = inCave ? 1 : 0;
            return inCave;
        }

        // 优先级 3: 尚未探索/无缓存区域的启发式预估 (主世界海平面一般为 62/63，低于 55 判定为深层洞穴)
        // 此时不固化 wp.isCave，待探索加载生成缓存后自愈刷新
        return (wp.y < 55);
    }

    // [聊天栏分享路径点] 格式化包含名称、XYZ 坐标与维度（及主世界地表/洞穴层级）的分享文本，
    // 自动复制到系统剪贴板并发送至游戏聊天栏
    inline void ShareWaypointInChat(const Waypoint& wp) {
        char dimInfo[64];
        if (wp.dimId == 0) {
            bool inCave = IsOverworldWaypointInCave(wp);
            const char* layerLabel = LanguageManager::GetText(inCave ? "DIM_CAVE" : "DIM_SURFACE");
            std::snprintf(dimInfo, sizeof(dimInfo), "%s·%s", DimensionText(0), layerLabel);
        } else {
            std::snprintf(dimInfo, sizeof(dimInfo), "%s", DimensionText(wp.dimId));
        }

        char baseMsg[256];
        const char* fmt = LanguageManager::GetText("CHAT_SHARE_WAYPOINT");
        std::snprintf(baseMsg, sizeof(baseMsg), fmt, wp.name.c_str(), wp.x, wp.y, wp.z);

        char fullMsg[320];
        std::snprintf(fullMsg, sizeof(fullMsg), "%s (%s)", baseMsg, dimInfo);

        ImGui::SetClipboardText(fullMsg);
        if (g_localPlayer) {
            std::string cmd = "say " + std::string(fullMsg);
            SendServerCommand(*g_localPlayer, cmd);
        }
    }

    struct WaypointLabelAABB {
        ImVec2 min;
        ImVec2 max;
    };

    inline bool CheckLabelAABBOverlap(const WaypointLabelAABB& a, const WaypointLabelAABB& b) {
        return (a.min.x < b.max.x && a.max.x > b.min.x && a.min.y < b.max.y && a.max.y > b.min.y);
    }

    inline WaypointLabelAABB CalcWaypointLabelAABB(ImVec2 center, const std::string& name, float size, float uiScale, const std::string& extraSubText = "") {
        (void)uiScale;
        ImFont* font = PickFontForText(name.c_str());
        float fontSize = ImGui::GetFontSize() / std::max(0.01f, ImGui::GetIO().FontGlobalScale);
        ImVec2 textSize = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, name.c_str());
        float padX = 5.0f;
        float padY = 2.0f;
        float textTopY = center.y + size + 3.0f;
        float leftX = center.x - textSize.x * 0.5f - padX;
        float rightX = center.x + textSize.x * 0.5f + padX;
        float topY = textTopY - padY;
        float botY = textTopY + textSize.y + padY;

        if (!extraSubText.empty()) {
            float subFontSize = fontSize * 0.82f;
            ImVec2 subSize = font->CalcTextSizeA(subFontSize, FLT_MAX, 0.0f, extraSubText.c_str());
            float subLeft = center.x - subSize.x * 0.5f - padX;
            float subRight = center.x + subSize.x * 0.5f + padX;
            leftX = std::min(leftX, subLeft);
            rightX = std::max(rightX, subRight);
            botY += subSize.y + 2.0f;
        }

        leftX = std::min(leftX, center.x - size - 2.0f);
        rightX = std::max(rightX, center.x + size + 2.0f);
        topY = std::min(topY, center.y - size - 2.0f);

        return { ImVec2(leftX, topY), ImVec2(rightX, botY) };
    }

    inline void DrawWaypointIcon(ImDrawList* draw_list, ImVec2 center, mce::Color color, const std::string& name, bool isEdge = false, float scaleMult = 1.0f, bool isTemp = false, bool isEnabled = true, const std::string& extraSubText = "", bool showLabel = true, int clusterCount = 1) {
        float size = (isEdge ? 5.5f : 8.0f) * scaleMult;
        float wpOpacity = std::clamp(MapRenderState::waypointOpacityOnMap, 0.15f, 1.0f);
        int alpha = (int)((isEnabled ? 255.0f : 110.0f) * wpOpacity);
        int bgAlphaMain = (int)((isEnabled ? 155.0f : 75.0f) * wpOpacity);
        int bgAlphaSub = (int)((isEnabled ? 140.0f : 65.0f) * wpOpacity);
        int shadowAlphaMain = (int)((isEnabled ? 200.0f : 90.0f) * wpOpacity);
        int shadowAlphaSub = (int)((isEnabled ? 180.0f : 80.0f) * wpOpacity);
        ImU32 col32 = IM_COL32((int)(color.r * 255.0f), (int)(color.g * 255.0f), (int)(color.b * 255.0f), alpha);
        ImU32 outline = isTemp ? IM_COL32(255, 230, 80, alpha) : IM_COL32(0, 0, 0, alpha); 
        
        ImVec2 pts[4] = {
            ImVec2(center.x, center.y - size),
            ImVec2(center.x + size, center.y),
            ImVec2(center.x, center.y + size),
            ImVec2(center.x - size, center.y)
        };
        
        draw_list->AddConvexPolyFilled(pts, 4, col32);
        draw_list->AddPolyline(pts, 4, outline, ImDrawFlags_Closed, isTemp ? 2.2f : 1.5f);

        // [密集聚合徽章] 当当前屏幕位置重叠了多个路径点时，在图标右上角标注聚合数（不受全局 UI 缩放影响）
        if (!isEdge && clusterCount > 1) {
            char badgeBuf[16];
            snprintf(badgeBuf, sizeof(badgeBuf), "+%d", clusterCount - 1);
            ImFont* font = ImGui::GetFont();
            float bFontSize = 10.0f;
            ImVec2 bTextSz = font->CalcTextSizeA(bFontSize, FLT_MAX, 0.0f, badgeBuf);
            float bPadX = 3.5f;
            float bPadY = 1.0f;
            float badgeCenterX = center.x + size * 0.75f + 3.0f;
            float badgeCenterY = center.y - size * 0.75f - 2.0f;
            ImVec2 bMin(badgeCenterX - bTextSz.x * 0.5f - bPadX, badgeCenterY - bTextSz.y * 0.5f - bPadY);
            ImVec2 bMax(badgeCenterX + bTextSz.x * 0.5f + bPadX, badgeCenterY + bTextSz.y * 0.5f + bPadY);
            draw_list->AddRectFilled(bMin, bMax, IM_COL32(16, 20, 28, 225), 4.0f);
            draw_list->AddRect(bMin, bMax, IM_COL32(255, 215, 80, 230), 4.0f, 0, 1.0f);
            draw_list->AddText(font, bFontSize, ImVec2(badgeCenterX - bTextSz.x * 0.5f, badgeCenterY - bTextSz.y * 0.5f), IM_COL32(255, 235, 120, 255), badgeBuf);
        }
        
        if (!isEdge && !name.empty() && showLabel) {
            ImFont* font = PickFontForText(name.c_str());
            float fontSize = ImGui::GetFontSize() / std::max(0.01f, ImGui::GetIO().FontGlobalScale);
            ImVec2 textSize = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, name.c_str());
            ImVec2 textPos(center.x - textSize.x / 2.0f, center.y + size + 3.0f);
            if (MapRenderState::renderWaypointBackgrounds) {
                float padX = 4.0f;
                float padY = 1.5f;
                float rounding = 3.5f;
                ImU32 bgCol = IM_COL32(12, 14, 18, bgAlphaMain);
                draw_list->AddRectFilled(
                    ImVec2(textPos.x - padX, textPos.y - padY),
                    ImVec2(textPos.x + textSize.x + padX, textPos.y + textSize.y + padY),
                    bgCol, rounding);
            }
            draw_list->AddText(font, fontSize, ImVec2(textPos.x + 1, textPos.y + 1), IM_COL32(0, 0, 0, shadowAlphaMain), name.c_str(), NULL, 0.0f, NULL); 
            draw_list->AddText(font, fontSize, textPos, isTemp ? IM_COL32(100, 230, 255, alpha) : IM_COL32(255, 255, 255, alpha), name.c_str(), NULL, 0.0f, NULL); 

            if (!extraSubText.empty()) {
                float subFontSize = fontSize * 0.82f;
                ImVec2 subSize = font->CalcTextSizeA(subFontSize, FLT_MAX, 0.0f, extraSubText.c_str());
                ImVec2 subPos(center.x - subSize.x / 2.0f, textPos.y + textSize.y + (MapRenderState::renderWaypointBackgrounds ? 2.5f : 1.0f));
                if (MapRenderState::renderWaypointBackgrounds) {
                    float padX = 3.5f;
                    float padY = 1.0f;
                    float rounding = 3.0f;
                    ImU32 bgCol = IM_COL32(12, 14, 18, bgAlphaSub);
                    draw_list->AddRectFilled(
                        ImVec2(subPos.x - padX, subPos.y - padY),
                        ImVec2(subPos.x + subSize.x + padX, subPos.y + subSize.y + padY),
                        bgCol, rounding);
                }
                draw_list->AddText(font, subFontSize, ImVec2(subPos.x + 1, subPos.y + 1), IM_COL32(0, 0, 0, shadowAlphaSub), extraSubText.c_str(), NULL, 0.0f, NULL);
                draw_list->AddText(font, subFontSize, subPos, IM_COL32(200, 230, 255, alpha), extraSubText.c_str(), NULL, 0.0f, NULL);
            }
        }
    }

    inline void DrawDeathPointIcon(ImDrawList* draw_list, ImVec2 center, const std::string& name, bool isEdge = false) {
        float size = isEdge ? 6.0f : 8.5f; 
        
        // 绘制高对比度红叉 ❌：外层黑色底线描边，内层鲜红实线
        draw_list->AddLine(ImVec2(center.x - size, center.y - size), ImVec2(center.x + size, center.y + size), IM_COL32(0, 0, 0, 255), 4.5f);
        draw_list->AddLine(ImVec2(center.x - size, center.y + size), ImVec2(center.x + size, center.y - size), IM_COL32(0, 0, 0, 255), 4.5f);
        draw_list->AddLine(ImVec2(center.x - size, center.y - size), ImVec2(center.x + size, center.y + size), IM_COL32(235, 45, 45, 255), 2.5f);
        draw_list->AddLine(ImVec2(center.x - size, center.y + size), ImVec2(center.x + size, center.y - size), IM_COL32(235, 45, 45, 255), 2.5f);
        
        if (!isEdge && !name.empty()) {
            ImFont* font = PickFontForText(name.c_str());
            float fontSize = ImGui::GetFontSize() / std::max(0.01f, ImGui::GetIO().FontGlobalScale);
            ImVec2 textSize = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, name.c_str());
            ImVec2 textPos(center.x - textSize.x / 2.0f, center.y + size + 3.0f);
            if (MapRenderState::renderWaypointBackgrounds) {
                float padX = 4.0f;
                float padY = 1.5f;
                float rounding = 3.5f;
                draw_list->AddRectFilled(
                    ImVec2(textPos.x - padX, textPos.y - padY),
                    ImVec2(textPos.x + textSize.x + padX, textPos.y + textSize.y + padY),
                    IM_COL32(12, 14, 18, 165), rounding);
            }
            draw_list->AddText(font, fontSize, ImVec2(textPos.x + 1, textPos.y + 1), IM_COL32(0, 0, 0, 220), name.c_str(), NULL, 0.0f, NULL); 
            draw_list->AddText(font, fontSize, textPos, IM_COL32(255, 120, 120, 255), name.c_str(), NULL, 0.0f, NULL); 
        }
    }

    // ==========================================
    // 【游戏内 3D 航点与贯天信标光柱渲染引擎】
    // ==========================================
    struct CameraProjectionState {
        glm::vec3 camPos{0.0f};
        glm::vec3 camForward{0.0f, 0.0f, 1.0f};
        glm::vec3 camRight{1.0f, 0.0f, 0.0f};
        glm::vec3 camUp{0.0f, 1.0f, 0.0f};
        float fovRad = 1.2217f; // ~70 deg
        float aspect = 16.0f / 9.0f;
        float fx = 0.0f;        // 投影矩阵水平焦距
        float fy = 0.0f;        // 投影矩阵垂直焦距
        bool hasProjMatrix = false;
        bool valid = false;
    };

    inline bool IsClientScreenBusy() {
        if (!g_clientInstance) return false;
        __try {
            if (g_clientInstance->isShowingLoadingScreen() ||
                g_clientInstance->isShowingProgressScreen() ||
                g_clientInstance->isShowingWorldProgressScreen() ||
                g_clientInstance->isShowingDeathScreen()) {
                return true;
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return true;
        }
        return false;
    }

    inline CameraProjectionState GetCurrentCameraState(float screenW, float screenH) {
        CameraProjectionState state;
        state.aspect = (screenH > 0.0f) ? (screenW / screenH) : (16.0f / 9.0f);
        state.fovRad = 70.0f * (3.141592653589793f / 180.0f);

        // 1. 优先使用渲染管线实时捕获的原版摄像机状态 (与信标光柱渲染 100% 同步)
        const auto& cap = MapRenderState::g_worldCameraCapture;
        if (cap.frameId > 0 && (cap.fwdX * cap.fwdX + cap.fwdY * cap.fwdY + cap.fwdZ * cap.fwdZ) > 0.01f) {
            state.camPos = glm::vec3(cap.posX, cap.posY, cap.posZ);
            state.camForward = glm::vec3(cap.fwdX, cap.fwdY, cap.fwdZ);
            state.camRight = glm::vec3(cap.rgtX, cap.rgtY, cap.rgtZ);
            state.camUp = glm::vec3(cap.upX, cap.upY, cap.upZ);
            state.aspect = cap.aspect;
            state.fovRad = cap.fovRad;
            state.fx = cap.fx;
            state.fy = cap.fy;
            state.hasProjMatrix = cap.hasProj;
            state.valid = true;
            return state;
        }

        // 2. 备用: 直接从 ClientInstance 获取活跃摄像机
        if (g_clientInstance) {
            __try {
                mce::Camera& cam = g_clientInstance->getCamera();
                glm::vec3 pos = cam.mPosition;
                glm::vec3 fwd = cam.mForward;
                glm::vec3 rgt = cam.mRight;
                glm::vec3 up  = cam.mUp;

                if (glm::dot(fwd, fwd) > 0.01f && glm::dot(rgt, rgt) > 0.01f) {
                    state.camPos = pos;
                    state.camForward = glm::normalize(fwd);
                    state.camRight = glm::normalize(rgt);
                    state.camUp = (glm::dot(up, up) > 0.01f) ? glm::normalize(up) : glm::normalize(glm::cross(state.camRight, state.camForward));
                    if (cam.mAspectRatio > 0.01f) {
                        state.aspect = (float)cam.mAspectRatio;
                    }
                    float fovVal = cam.mFov;
                    if (fovVal > 3.14159f) {
                        state.fovRad = fovVal * (3.141592653589793f / 180.0f);
                    } else if (fovVal > 0.1f) {
                        state.fovRad = fovVal;
                    }
                    if (!cam.projectionMatrixStack->stack->empty()) {
                        glm::mat4x4 const& P = *cam.projectionMatrixStack->top()._m;
                        float p00 = std::abs(P[0][0]);
                        float p11 = std::abs(P[1][1]);
                        if (p00 > 0.01f && p11 > 0.01f) {
                            state.fx = p00;
                            state.fy = p11;
                            state.hasProjMatrix = true;
                        }
                    }
                    state.valid = true;
                    return state;
                }
            } __except (EXCEPTION_EXECUTE_HANDLER) {}
        }

        // 3. 最终回退机制 (仅当引擎摄像机完全未初始化时)
        float curYaw = g_playerYaw;
        float curPitch = g_playerPitch;
        float curEyeY = g_playerY + 1.62f;
        state.camPos = glm::vec3(g_playerX, curEyeY, g_playerZ);

        float pitchRad = curPitch * (3.141592653589793f / 180.0f);
        float yawRad = curYaw * (3.141592653589793f / 180.0f);

        state.camForward.x = -std::sin(yawRad) * std::cos(pitchRad);
        state.camForward.y = -std::sin(pitchRad);
        state.camForward.z = std::cos(yawRad) * std::cos(pitchRad);
        state.camForward = glm::normalize(state.camForward);

        state.camRight.x = -std::cos(yawRad);
        state.camRight.y = 0.0f;
        state.camRight.z = -std::sin(yawRad);
        state.camRight = glm::normalize(state.camRight);

        state.camUp = glm::normalize(glm::cross(state.camRight, state.camForward));
        state.valid = true;
        return state;
    }

    struct ProjectedPoint {
        ImVec2 screenPos{0.0f, 0.0f};
        float depth = 0.0f;       // 沿视线方向的深度距离
        float distance3D = 0.0f;  // 3D 欧氏距离 (格/米)
        bool inFront = false;     // 是否在摄像机前方视锥
        bool onScreen = false;    // 是否位于视口屏幕内
        ImVec2 edgePos{0.0f, 0.0f}; // 屏幕边缘吸附位置
        float edgeAngle = 0.0f;   // 边缘朝向外指方位角 (弧度)
    };

    inline ProjectedPoint ProjectWorldToScreen(const glm::vec3& worldPos, const CameraProjectionState& cam, float screenW, float screenH, float edgePad = 38.0f) {
        ProjectedPoint result;
        glm::vec3 delta = worldPos - cam.camPos;
        result.distance3D = glm::length(delta);
        if (result.distance3D < 0.0001f) {
            result.screenPos = ImVec2(screenW * 0.5f, screenH * 0.5f);
            result.inFront = true;
            result.onScreen = true;
            return result;
        }

        float zCam = glm::dot(delta, cam.camForward);
        float xCam = glm::dot(delta, cam.camRight);
        float yCam = glm::dot(delta, cam.camUp);
        result.depth = zCam;
        result.inFront = (zCam > 0.05f);

        if (result.inFront) {
            float ndcX = 0.0f;
            float ndcY = 0.0f;
            if (cam.hasProjMatrix && cam.fx > 0.0001f && cam.fy > 0.0001f) {
                ndcX = (xCam * cam.fx) / zCam;
                ndcY = (yCam * cam.fy) / zCam;
            } else {
                float tanHalfFovX = std::tan(cam.fovRad * 0.5f);
                float tanHalfFovY = tanHalfFovX / std::max(0.1f, cam.aspect);
                ndcX = xCam / (zCam * tanHalfFovX);
                ndcY = yCam / (zCam * tanHalfFovY);
            }
            result.screenPos.x = (screenW * 0.5f) + ndcX * (screenW * 0.5f);
            result.screenPos.y = (screenH * 0.5f) - ndcY * (screenH * 0.5f);
            result.onScreen = (result.screenPos.x >= 0.0f && result.screenPos.x <= screenW &&
                               result.screenPos.y >= 0.0f && result.screenPos.y <= screenH);
        } else {
            result.onScreen = false;
        }

        // 屏幕边缘贴边吸附与方位角计算 (处于视锥外或玩家身后时生效)
        float dirX = xCam;
        float dirY = -yCam;
        if (!result.inFront) {
            dirX = (std::abs(xCam) > 0.001f) ? (xCam > 0.0f ? 1.0f : -1.0f) : 0.0f;
            dirY = 1.0f; // 处于玩家身后时吸附于屏幕底边
        }
        float dirLen = std::sqrt(dirX * dirX + dirY * dirY);
        if (dirLen < 0.0001f) {
            dirX = 0.0f;
            dirY = 1.0f;
        } else {
            dirX /= dirLen;
            dirY /= dirLen;
        }

        float cx = screenW * 0.5f;
        float cy = screenH * 0.5f;
        float halfW = (screenW * 0.5f) - edgePad;
        float halfH = (screenH * 0.5f) - edgePad;
        if (halfW < 10.0f) halfW = 10.0f;
        if (halfH < 10.0f) halfH = 10.0f;

        float scaleX = (std::abs(dirX) > 0.0001f) ? (halfW / std::abs(dirX)) : 1e9f;
        float scaleY = (std::abs(dirY) > 0.0001f) ? (halfH / std::abs(dirY)) : 1e9f;
        float scale = std::min(scaleX, scaleY);

        result.edgePos.x = cx + dirX * scale;
        result.edgePos.y = cy + dirY * scale;
        result.edgeAngle = std::atan2(dirY, dirX);

        return result;
    }

    struct Waypoint3DEntry {
        std::string name;
        glm::vec3 worldPos;
        mce::Color color;
        bool isDeathPoint = false;
        bool isTemporary = false;
        ProjectedPoint proj;
        float alpha = 1.0f;
    };

    inline void RenderSingle3DWaypointMarker(ImDrawList* drawList, const Waypoint3DEntry& entry, float uiScale, float screenW, float screenH) {
        if (entry.alpha <= 0.001f) return;

        ImFont* font = PickFontForText(entry.name.c_str());
        // 3D 悬浮标签不受全局 UI 缩放 (io.FontGlobalScale / globalUIScale) 影响
        float baseFontSize = ImGui::GetFontSize() / std::max(0.01f, ImGui::GetIO().FontGlobalScale);
        int cr = (int)(entry.color.r * 255.0f);
        int cg = (int)(entry.color.g * 255.0f);
        int cb = (int)(entry.color.b * 255.0f);
        int alpha255 = std::clamp((int)(entry.alpha * 255.0f), 0, 255);

        // 距离文字格式化
        char distBuf[32];
        if (entry.proj.distance3D < 1000.0f) {
            snprintf(distBuf, sizeof(distBuf), "%.0fm", entry.proj.distance3D);
        } else {
            snprintf(distBuf, sizeof(distBuf), "%.1fkm", entry.proj.distance3D / 1000.0f);
        }

        if (entry.proj.inFront && entry.proj.onScreen) {
            // 【视野范围内屏幕投影】
            ImVec2 center = entry.proj.screenPos;

            // 悬浮文字标牌与距离 (居中定位在从地面起第二格)
            bool hideByAngle = false;
            if (MapRenderState::waypoint3DAutoHideLabel) {
                float dcx = std::abs(center.x - screenW * 0.5f);
                float dcy = std::abs(center.y - screenH * 0.5f);
                float thrX = screenW * 0.5f * ((float)std::clamp(MapRenderState::waypoint3DAutoHideAngleX, 2, 45) / 45.0f);
                float thrY = screenH * 0.5f * ((float)std::clamp(MapRenderState::waypoint3DAutoHideAngleY, 2, 45) / 45.0f);
                if (dcx <= thrX && dcy <= thrY) hideByAngle = true;
            }
            bool showLabel = MapRenderState::show3DWaypointLabels && !entry.name.empty() && !hideByAngle;
            bool showDist = MapRenderState::show3DWaypointDistance && !hideByAngle;
            if (showLabel || showDist) {
                float nameFontSize = baseFontSize * 1.08f * uiScale;
                float distFontSize = baseFontSize * 1.15f * uiScale;
                ImVec2 nameSz = showLabel ? font->CalcTextSizeA(nameFontSize, FLT_MAX, 0.0f, entry.name.c_str()) : ImVec2(0.0f, 0.0f);
                ImVec2 distSz = showDist  ? font->CalcTextSizeA(distFontSize, FLT_MAX, 0.0f, distBuf) : ImVec2(0.0f, 0.0f);

                float pillW = std::max(nameSz.x, distSz.x) + 16.0f * uiScale;
                float pillH = (showLabel ? nameSz.y : 0.0f) + (showDist ? distSz.y : 0.0f) + (showLabel && showDist ? 3.0f * uiScale : 0.0f) + 8.0f * uiScale;

                // 将标牌中心严格居中对齐在从地面起第二格的中心投影点 center
                float pillX = center.x - pillW * 0.5f;
                float pillY = center.y - pillH * 0.5f;

                ImVec2 pMin(pillX, pillY);
                ImVec2 pMax(pillX + pillW, pillY + pillH);

                // 圆角半透明深黑底板与细外边框
                ImU32 borderCol = entry.isTemporary ? IM_COL32(255, 230, 80, (int)(entry.alpha * 220.0f)) : IM_COL32(cr, cg, cb, (int)(entry.alpha * 165.0f));
                drawList->AddRectFilled(pMin, pMax, IM_COL32(10, 14, 20, (int)(entry.alpha * 205.0f)), 5.0f * uiScale);
                drawList->AddRect(pMin, pMax, borderCol, 5.0f * uiScale, 0, 1.2f * uiScale);

                float curY = pillY + 4.0f * uiScale;
                // 绘制名称 (可选跟随路径点自身颜色 + 阴影)
                if (showLabel) {
                    ImVec2 namePos(center.x - nameSz.x * 0.5f, curY);
                    ImU32 nameCol = entry.isDeathPoint
                        ? IM_COL32(255, 120, 120, alpha255)
                        : (MapRenderState::waypoint3DLabelUseColor ? IM_COL32(cr, cg, cb, alpha255) : IM_COL32(255, 255, 255, alpha255));
                    drawList->AddText(font, nameFontSize, ImVec2(namePos.x + 1.0f, namePos.y + 1.0f), IM_COL32(0, 0, 0, (int)(alpha255 * 0.90f)), entry.name.c_str());
                    drawList->AddText(font, nameFontSize, namePos, nameCol, entry.name.c_str());
                    curY += nameSz.y + 3.0f * uiScale;
                }

                // 绘制距离 (高亮暖金琥珀色 + 阴影，确保任何光影下清晰可读)
                if (showDist) {
                    ImVec2 distPos(center.x - distSz.x * 0.5f, curY);
                    drawList->AddText(font, distFontSize, ImVec2(distPos.x + 1.2f, distPos.y + 1.2f), IM_COL32(0, 0, 0, (int)(alpha255 * 0.95f)), distBuf);
                    drawList->AddText(font, distFontSize, distPos, IM_COL32(255, 225, 105, alpha255), distBuf);
                }
            }
        } else if (MapRenderState::waypoint3DClampToScreen) {
            // 【视野外屏幕边缘贴边吸附与方向指引】
            ImVec2 edgePos = entry.proj.edgePos;
            float angle = entry.proj.edgeAngle;

            // 绘制外指小三角箭头
            float arrowLen = 16.0f * uiScale;
            float arrowWing = 11.0f * uiScale;
            ImVec2 tip(edgePos.x + std::cos(angle) * arrowLen, edgePos.y + std::sin(angle) * arrowLen);
            ImVec2 left(edgePos.x + std::cos(angle + 2.45f) * arrowWing, edgePos.y + std::sin(angle + 2.45f) * arrowWing);
            ImVec2 right(edgePos.x + std::cos(angle - 2.45f) * arrowWing, edgePos.y + std::sin(angle - 2.45f) * arrowWing);

            ImVec2 arrowPts[3] = { tip, left, right };
            drawList->AddConvexPolyFilled(arrowPts, 3, IM_COL32(cr, cg, cb, alpha255));
            drawList->AddPolyline(arrowPts, 3, IM_COL32(0, 0, 0, alpha255), ImDrawFlags_Closed, 1.8f * uiScale);

            // 绘制边缘便签气泡 (指示名称与距离)
            std::string labelText = "";
            if (MapRenderState::show3DWaypointLabels && !entry.name.empty()) {
                labelText = entry.name;
                if (MapRenderState::show3DWaypointDistance) {
                    labelText += " [";
                    labelText += distBuf;
                    labelText += "]";
                }
            } else if (MapRenderState::show3DWaypointDistance) {
                labelText = distBuf;
            }

            if (!labelText.empty()) {
                float eFontSize = baseFontSize * 0.95f * uiScale;
                ImVec2 eTextSz = font->CalcTextSizeA(eFontSize, FLT_MAX, 0.0f, labelText.c_str());

                float bubbleW = eTextSz.x + 14.0f * uiScale;
                float bubbleH = eTextSz.y + 6.0f * uiScale;
                // 沿箭头反向向屏幕内偏移
                ImVec2 bubbleCenter(
                    edgePos.x - std::cos(angle) * (bubbleW * 0.5f + 16.0f * uiScale),
                    edgePos.y - std::sin(angle) * (bubbleH * 0.5f + 16.0f * uiScale)
                );
                bubbleCenter.x = std::clamp(bubbleCenter.x, bubbleW * 0.5f + 6.0f, screenW - bubbleW * 0.5f - 6.0f);
                bubbleCenter.y = std::clamp(bubbleCenter.y, bubbleH * 0.5f + 6.0f, screenH - bubbleH * 0.5f - 6.0f);

                ImVec2 bMin(bubbleCenter.x - bubbleW * 0.5f, bubbleCenter.y - bubbleH * 0.5f);
                ImVec2 bMax(bubbleCenter.x + bubbleW * 0.5f, bubbleCenter.y + bubbleH * 0.5f);

                drawList->AddRectFilled(bMin, bMax, IM_COL32(10, 14, 20, (int)(entry.alpha * 205.0f)), 4.0f * uiScale);
                drawList->AddRect(bMin, bMax, IM_COL32(cr, cg, cb, (int)(entry.alpha * 170.0f)), 4.0f * uiScale, 0, 1.2f * uiScale);

                ImVec2 tPos(bubbleCenter.x - eTextSz.x * 0.5f, bubbleCenter.y - eTextSz.y * 0.5f);
                drawList->AddText(font, eFontSize, ImVec2(tPos.x + 1.0f, tPos.y + 1.0f), IM_COL32(0, 0, 0, (int)(alpha255 * 0.85f)), labelText.c_str());
                drawList->AddText(font, eFontSize, tPos, entry.isDeathPoint ? IM_COL32(255, 130, 130, alpha255) : IM_COL32(255, 235, 140, alpha255), labelText.c_str());
            }
        }
    }

    // ==================== 聊天消息坐标高亮与快捷添加路径点 ====================
    inline void UpdateChatWaypointsAndRenderBar(float curScale) {
        if (!g_clientInstance) return;
        struct RecentChatWp {
            std::string name;
            int x = 0, y = 64, z = 0;
            int dimId = -1;
        };
        static std::vector<RecentChatWp> s_recentChatWps;
        static size_t s_lastMsgCount = 0;
        static std::string s_lastMsgTail;
        static bool s_chatBarDismissed = false;

        try {
            auto guiDataPtr = g_clientInstance->getGuiData();
            GuiData* guiData = guiDataPtr.get();
            if (!guiData) return;

            auto& msgs = guiData->mGuiMessages.get();
            size_t count = msgs.size();
            std::string tail = (count > 0) ? msgs.back().mFullString.get() : "";

            if (count != s_lastMsgCount || tail != s_lastMsgTail) {
                s_lastMsgCount = count;
                s_lastMsgTail = tail;

                size_t scanFrom = (count > 20) ? (count - 20) : 0;
                bool foundNew = false;
                for (size_t i = scanFrom; i < count; ++i) {
                    auto& msg = msgs[i];
                    std::string& fullStr = msg.mFullString.get();
                    std::string& bodyStr = msg.mMessage.get();
                    if (fullStr.find("\xC2\xA7" "b\xC2\xA7" "l") != std::string::npos) continue; // 已高亮标记

                    WaypointManager::ParsedSharedWaypoint parsed;
                    if (!WaypointManager::ParseSharedWaypoint(bodyStr.empty() ? fullStr : bodyStr, parsed)) {
                        if (!WaypointManager::ParseSharedWaypoint(fullStr, parsed)) continue;
                    }

                    // 1. 原版聊天栏用亮青色加粗 (§b§l...§r) 高亮坐标片段
                    auto highlightString = [&](std::string& target) {
                        WaypointManager::ParsedSharedWaypoint p;
                        if (WaypointManager::ParseSharedWaypoint(target, p) &&
                            p.matchStart != std::string::npos &&
                            p.matchEnd <= target.size() &&
                            p.matchEnd > p.matchStart) {
                            target.insert(p.matchEnd, "\xC2\xA7" "r");
                            target.insert(p.matchStart, "\xC2\xA7" "b\xC2\xA7" "l");
                        }
                    };
                    if (!bodyStr.empty() && bodyStr.find("\xC2\xA7" "b\xC2\xA7" "l") == std::string::npos) {
                        highlightString(bodyStr);
                    }
                    if (!fullStr.empty() && fullStr.find("\xC2\xA7" "b\xC2\xA7" "l") == std::string::npos) {
                        highlightString(fullStr);
                    }

                    // 2. 加入近期可点击列表（去重，最多保留 3 条）
                    bool dup = false;
                    for (const auto& r : s_recentChatWps) {
                        if (r.x == parsed.x && r.y == parsed.y && r.z == parsed.z) { dup = true; break; }
                    }
                    if (!dup) {
                        s_recentChatWps.insert(s_recentChatWps.begin(), RecentChatWp{ parsed.name, parsed.x, parsed.y, parsed.z, parsed.dimId });
                        if (s_recentChatWps.size() > 3) s_recentChatWps.resize(3);
                        foundNew = true;
                    }
                }
                if (foundNew) {
                    s_chatBarDismissed = false;
                }
                if (!msgs.empty()) s_lastMsgTail = msgs.back().mFullString.get();
            }

            // 仅在聊天界面打开且存在近期坐标时显示可点击快捷条
            std::string screenName = g_clientInstance->getScreenName();
            bool isChatOpen = (screenName.find("chat") != std::string::npos);
            if (!isChatOpen || s_recentChatWps.empty() || s_chatBarDismissed || MapRenderState::IsUIActive()) {
                return;
            }

            ImGuiIO& io = ImGui::GetIO();
            ImGui::SetNextWindowPos(ImVec2(12.0f * curScale, io.DisplaySize.y - 72.0f * curScale), ImGuiCond_Always, ImVec2(0.0f, 1.0f));
            ImGui::SetNextWindowBgAlpha(0.82f);
            ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_AlwaysAutoResize |
                                     ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing;
            if (ImGui::Begin("##ChatWaypointBar", nullptr, flags)) {
                ImGui::TextColored(ImVec4(0.33f, 1.0f, 1.0f, 1.0f), "%s", LanguageManager::GetText("CHAT_WP_DETECTED"));
                ImGui::SameLine();
                if (ImGui::SmallButton("X##CloseChatWpBar")) {
                    s_chatBarDismissed = true;
                }
                for (size_t i = 0; i < s_recentChatWps.size(); ++i) {
                    const auto& item = s_recentChatWps[i];
                    char btnBuf[192];
                    snprintf(btnBuf, sizeof(btnBuf), "%s  X:%d Y:%d Z:%d  [%s]##ChatWp%zu",
                        item.name.c_str(), item.x, item.y, item.z,
                        LanguageManager::GetText("CHAT_WP_ADD_BTN"), i);
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.10f, 0.36f, 0.42f, 0.90f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.16f, 0.52f, 0.60f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.08f, 0.28f, 0.34f, 1.0f));
                    if (ImGui::Button(btnBuf)) {
                        MapRenderState::addWaypointX = item.x;
                        MapRenderState::addWaypointY = item.y;
                        MapRenderState::addWaypointZ = item.z;
                        MapRenderState::addWaypointDim = item.dimId;
                        MapRenderState::addWaypointFromBigMap = false;
                        MapRenderState::showWaypointUI = true;
                        MapRenderState::triggerAddWaypoint = true;
                    }
                    ImGui::PopStyleColor(3);
                }
            }
            ImGui::End();
        } catch (...) {}
    }

    inline void Render3DWaypoints(ImDrawList* drawList) {
        if (!MapRenderState::show3DWaypoints) return;
        if (!g_hasPlayer) return;
        if (MapRenderState::showBigMap) return;
        if (IsClientScreenBusy()) return;
        if (IsMinecraftNativeScreenOpen()) return;

        ImGuiIO& io = ImGui::GetIO();
        float screenW = io.DisplaySize.x;
        float screenH = io.DisplaySize.y;
        if (screenW <= 10.0f || screenH <= 10.0f) return;

        CameraProjectionState cam = GetCurrentCameraState(screenW, screenH);
        if (!cam.valid) return;

        int currentDim = MapRenderState::currentDimensionId;
        std::string curSet = WaypointManager::GetCurrentWaypointSet();
        // 3D 悬浮标签仅受独立的 3D 标签缩放 (waypoint3DScale) 控制，不受全局 UI 缩放影响
        float uiScale = std::clamp(MapRenderState::waypoint3DScale, 0.25f, 3.0f);
        float edgePad = 38.0f * uiScale;

        static std::vector<Waypoint3DEntry> s_3dEntries;
        s_3dEntries.clear();
        auto& entries = s_3dEntries;

        // 收集常规路径点
        {
            std::lock_guard<std::mutex> lock(WaypointManager::g_wpMutex);
            entries.reserve(WaypointManager::g_waypoints.size() + 2);
            for (const auto& wp : WaypointManager::g_waypoints) {
                if (!wp.enabled) continue;
                bool isCrossDim = false;
                if (wp.dimId == currentDim) {
                    // 主世界地表与洞穴层级过滤 (同小地图逻辑一致)
                    if (currentDim == 0) {
                        bool wpInCave = IsOverworldWaypointInCave(wp);
                        if (MapRenderState::g_caveModeActive && !wpInCave) continue;
                        if (!MapRenderState::g_caveModeActive && wpInCave) continue;
                    }
                } else if (currentDim == 1 && wp.dimId == 0 && MapRenderState::preferOverworldWaypoints) {
                    isCrossDim = true;
                } else {
                    continue;
                }
                if (MapRenderState::onlyShowCurrentWaypointSet && !curSet.empty() && wp.set != curSet) continue;

                Waypoint3DEntry e;
                if (isCrossDim) {
                    e.name = wp.name + " " + LanguageManager::GetText("WP_TAG_OVERWORLD");
                    e.worldPos = glm::vec3(((float)wp.x + 0.5f) / 8.0f, (float)wp.y, ((float)wp.z + 0.5f) / 8.0f);
                } else {
                    e.name = wp.name;
                    e.worldPos = glm::vec3((float)wp.x + 0.5f, (float)wp.y, (float)wp.z + 0.5f);
                }
                e.color = mce::Color(wp.r, wp.g, wp.b, 1.0f);
                e.isTemporary = wp.isTemporary;
                e.isDeathPoint = false;
                entries.push_back(std::move(e));
            }
        }

        // 收集死亡点 (若启用)
        if (MapRenderState::show3DDeathpoints) {
            std::lock_guard<std::mutex> lock(DeathPointManager::g_deathMutex);
            for (const auto& dp : DeathPointManager::g_deathPoints) {
                if (dp.dimensionId != currentDim) continue;
                Waypoint3DEntry e;
                e.name = LanguageManager::GetText("GUI_DEATHPOINT");
                if (e.name.empty()) e.name = "死亡地点";
                e.worldPos = glm::vec3((float)dp.x + 0.5f, (float)dp.y, (float)dp.z + 0.5f);
                e.color = mce::Color(1.0f, 0.22f, 0.22f, 1.0f);
                e.isDeathPoint = true;
                entries.push_back(std::move(e));
            }
        }

        if (entries.empty()) return;

        // 计算投影与近距隐藏 / 最小与最大距离淡出
        int maxDist = MapRenderState::waypoint3DMaxDistance;
        int minDist = MapRenderState::waypoint3DMinDistance;
        for (auto& entry : entries) {
            // 当玩家已位于路径点附近时（开启原版信标光柱时除外），隐藏其 3D 悬浮名称标签、距离与屏幕边缘方位指示
            if (!MapRenderState::useNativeBeaconBeams) {
                float pdx = g_playerX - entry.worldPos.x;
                float pdy = std::abs(g_playerY - entry.worldPos.y);
                float pdz = g_playerZ - entry.worldPos.z;
                if ((pdx * pdx + pdz * pdz) <= 2.25f && pdy <= 2.5f) {
                    entry.alpha = 0.0f;
                    continue;
                }
            }
            // 从地面起第二格的中心高度为 +1.5f (第一格为 [0, 1]，第二格为 [1, 2])
            entry.proj = ProjectWorldToScreen(entry.worldPos + glm::vec3(0.0f, 1.5f, 0.0f), cam, screenW, screenH, edgePad);
            float d = entry.proj.distance3D;
            if (minDist > 0 && d < (float)minDist) {
                entry.alpha = 0.0f;
                continue;
            }
            if (maxDist > 0 && d > (float)maxDist) {
                entry.alpha = 0.0f;
                continue;
            }
            if (maxDist > 0 && d > (float)maxDist * 0.8f) {
                float t = (d - (float)maxDist * 0.8f) / ((float)maxDist * 0.2f);
                entry.alpha = 1.0f - std::clamp(t, 0.0f, 1.0f);
            } else {
                entry.alpha = 1.0f;
            }
        }

        // 沿视线距离由远到近排序 (后方物体先绘制，确保遮挡层级自然)
        std::sort(entries.begin(), entries.end(), [](const Waypoint3DEntry& a, const Waypoint3DEntry& b) {
            return a.proj.distance3D > b.proj.distance3D;
        });

        // 绘制 3D 航点浮空标牌、距离计数与边缘指示 (前景层)
        for (const auto& entry : entries) {
            if (entry.alpha <= 0.001f) continue;
            RenderSingle3DWaypointMarker(drawList, entry, uiScale, screenW, screenH);
        }
    }

    inline ImU32 GetPlayerArrowColor(float alpha = 1.0f) {
        int a = (int)(255.0f * std::clamp(alpha, 0.0f, 1.0f));
        switch (MapRenderState::playerArrowColor) {
            case 1: return IM_COL32(245, 245, 245, a); // White
            case 2: return IM_COL32(50, 220, 60, a);   // Green
            case 3: return IM_COL32(50, 150, 255, a);  // Blue
            case 4: return IM_COL32(255, 220, 40, a);  // Yellow
            case 5: return IM_COL32(185, 75, 255, a);  // Purple
            case 6: return IM_COL32(40, 40, 40, a);    // Black
            case 7: return IM_COL32(40, 235, 225, a);  // Cyan
            case 0:
            default: return IM_COL32(220, 20, 20, a);  // Red
        }
    }

    template <typename RotateFn>
    inline void DrawPlayerMarker(ImDrawList* drawList, float centerX, float centerY, RotateFn&& rotate) {
        float aScale = MapRenderState::playerArrowScale;
        float op = std::clamp(MapRenderState::playerArrowOpacity, 0.15f, 1.0f);
        ImU32 mainCol = GetPlayerArrowColor(op);
        ImU32 outlineCol = IM_COL32(0, 0, 0, (int)(255.0f * op));

        switch (MapRenderState::mainEntityAs) {
            case 1: { // 圆点 (Dot)
                float outerR = 6.5f * aScale;
                float innerR = 4.8f * aScale;
                drawList->AddCircleFilled(ImVec2(centerX, centerY), outerR, outlineCol, 24);
                drawList->AddCircleFilled(ImVec2(centerX, centerY), innerR, mainCol, 24);
                break;
            }
            case 2: { // 十字准星 (Crosshair)
                float arm = 8.0f * aScale;
                float gap = 2.0f * aScale;
                float outerThick = std::max(3.0f, 3.2f * aScale);
                float innerThick = std::max(1.5f, 1.6f * aScale);
                auto drawLine = [&](float x1, float y1, float x2, float y2) {
                    ImVec2 p1 = rotate(x1, y1);
                    ImVec2 p2 = rotate(x2, y2);
                    drawList->AddLine(p1, p2, outlineCol, outerThick);
                    drawList->AddLine(p1, p2, mainCol, innerThick);
                };
                drawLine(0.0f, -arm, 0.0f, -gap);
                drawLine(0.0f, gap, 0.0f, arm);
                drawLine(-arm, 0.0f, -gap, 0.0f);
                drawLine(gap, 0.0f, arm, 0.0f);
                drawList->AddCircleFilled(ImVec2(centerX, centerY), std::max(1.0f, 1.2f * aScale), mainCol, 12);
                break;
            }
            case 0:
            default: { // 箭头 (Arrow)
                drawList->AddTriangleFilled(rotate(0, -10.0f * aScale), rotate(-7.0f * aScale, 10.0f * aScale), rotate(7.0f * aScale, 10.0f * aScale), outlineCol);
                drawList->AddTriangleFilled(rotate(0, -8.0f * aScale), rotate(-5.0f * aScale, 8.0f * aScale), rotate(5.0f * aScale, 8.0f * aScale), mainCol);
                break;
            }
        }
    }

    inline void PointSamplerCallback(const ImDrawList* parent_list, const ImDrawCmd* cmd) {
        if (!g_pd3dDeviceContext) return;
        if (!g_pPointSampler && g_pd3dDevice) {
            D3D11_SAMPLER_DESC desc;
            ZeroMemory(&desc, sizeof(desc));
            desc.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
            desc.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
            desc.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
            desc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
            desc.MipLODBias = 0.0f;
            desc.MaxAnisotropy = 1;
            desc.ComparisonFunc = D3D11_COMPARISON_ALWAYS;
            desc.MinLOD = 0.0f;
            desc.MaxLOD = D3D11_FLOAT32_MAX;
            g_pd3dDevice->CreateSamplerState(&desc, &g_pPointSampler);
        }
        if (g_pPointSampler) {
            g_pd3dDeviceContext->PSSetSamplers(0, 1, &g_pPointSampler);
        }
    }

    inline void LinearSamplerCallback(const ImDrawList* parent_list, const ImDrawCmd* cmd) {
        if (!g_pd3dDeviceContext) return;
        if (!g_pLinearSampler && g_pd3dDevice) {
            D3D11_SAMPLER_DESC desc;
            ZeroMemory(&desc, sizeof(desc));
            desc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
            desc.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
            desc.AddressV = D3D11_TEXTURE_ADDRESS_WRAP;
            desc.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
            desc.MipLODBias = 0.0f;
            desc.MaxAnisotropy = 1;
            desc.ComparisonFunc = D3D11_COMPARISON_ALWAYS;
            desc.MinLOD = 0.0f;
            desc.MaxLOD = D3D11_FLOAT32_MAX;
            g_pd3dDevice->CreateSamplerState(&desc, &g_pLinearSampler);
        }
        if (g_pLinearSampler) {
            g_pd3dDeviceContext->PSSetSamplers(0, 1, &g_pLinearSampler);
        }
    }

    // ==========================================
    // 【极致平滑引擎】更新核心航位推测坐标
    // ==========================================
    inline void UpdateSmoothCamera() {
        static float s_lastSeenX = g_playerX;
        static float s_lastSeenZ = g_playerZ;
        static float s_velX = 0.0f;
        static float s_velZ = 0.0f;
        static auto s_lastUpdateTime = std::chrono::steady_clock::now();
        static auto s_lastFrameTime = std::chrono::steady_clock::now();

        // 当底层逻辑坐标更新时，计算真实物理速度
        if (std::abs(g_playerX - s_lastSeenX) > 0.001f || std::abs(g_playerZ - s_lastSeenZ) > 0.001f) {
            auto now = std::chrono::steady_clock::now();
            float dt = std::chrono::duration_cast<std::chrono::duration<float>>(now - s_lastUpdateTime).count();
            if (dt > 0.005f && dt < 1.0f) { // 过滤异常时间跳变
                s_velX = (g_playerX - s_lastSeenX) / dt;
                s_velZ = (g_playerZ - s_lastSeenZ) / dt;
            }
            s_lastSeenX = g_playerX;
            s_lastSeenZ = g_playerZ;
            s_lastUpdateTime = now;
        }

        // 超过 150ms 没收到坐标更新，判定玩家已彻底停下，强制阻断速度消除滑步
        auto now = std::chrono::steady_clock::now();
        if (std::chrono::duration_cast<std::chrono::duration<float>>(now - s_lastUpdateTime).count() > 0.15f) {
            s_velX = 0.0f;
            s_velZ = 0.0f;
        }

        // [性能] 用 chrono 计算 delta time，不再依赖 ImGui::GetIO().DeltaTime，
        // 使此函数可在 ImGui 帧外调用（无 UI 时跳过整个 ImGui 渲染管线）。
        float frameDt = std::chrono::duration_cast<std::chrono::duration<float>>(now - s_lastFrameTime).count();
        s_lastFrameTime = now;
        if (frameDt > 0.1f) frameDt = 0.1f;

        // 初始化兜底
        if (g_smoothPX == 0.0f && g_smoothPZ == 0.0f) {
            g_smoothPX = g_playerX;
            g_smoothPZ = g_playerZ;
            g_smoothPY = g_playerY;
        }

        // 1. 根据物理速度连续推测坐标 (完全脱离 20Hz 阶梯感)
        g_smoothPX += s_velX * frameDt;
        g_smoothPZ += s_velZ * frameDt;

        // 2. 软弹簧纠偏：微弱拉向真实坐标，防止漂移误差累积
        g_smoothPX += (g_playerX - g_smoothPX) * 12.0f * frameDt;
        g_smoothPZ += (g_playerZ - g_smoothPZ) * 12.0f * frameDt;
        g_smoothPY += (g_playerY - g_smoothPY) * 16.0f * frameDt;

        // 3. 传送/死亡瞬间断层强行复位
        if (std::abs(g_playerX - g_smoothPX) > 10.0f || std::abs(g_playerZ - g_smoothPZ) > 10.0f || std::abs(g_playerY - g_smoothPY) > 10.0f) {
            g_smoothPX = g_playerX;
            g_smoothPZ = g_playerZ;
            g_smoothPY = g_playerY;
            s_velX = 0.0f;
            s_velZ = 0.0f;
        }
    }

    // ==========================================
    // [小地图 UI 渲染引擎]
    // ==========================================
    inline void RenderImGuiMiniMap() {
        if (!MapRenderState::showMiniMap) return; 

        // 【原生界面避让系统】如果原生界面处于开启状态，如聊天栏、背包、暂停菜单等，
        // 此时主动隐藏小地图以避免阻碍视线。采用高效严密的状态判定，不再依赖系统光标检测。
        bool nativeScreenOpen = IsMinecraftNativeScreenOpen();
        if (!MapRenderState::IsUIActive() && nativeScreenOpen && MapRenderState::hideMinimapUnderScreen) {
            return;
        }

        if (!g_mapTextureView) return;

        // [小地图独立刷新率限制] (Minimap FPS Limiter)
        if (MapRenderState::minimapFpsLimit > 0) {
            static auto s_lastMinimapUpdateTime = std::chrono::steady_clock::now();
            auto now = std::chrono::steady_clock::now();
            double targetIntervalMs = 1000.0 / (double)MapRenderState::minimapFpsLimit;
            auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(now - s_lastMinimapUpdateTime).count();
            if (elapsedMs >= targetIntervalMs) {
                s_lastMinimapUpdateTime = now;
                UpdateMapTexture();
            }
        } else {
            UpdateMapTexture();
        }

        ImDrawList* draw_list = ImGui::GetBackgroundDrawList();
        
        bool isEnlarged = !MapRenderState::IsUIActive() && (MapRenderState::enlargeMinimapToggle ? MapRenderState::g_enlargeToggled : MapRenderState::g_enlargeHeld.load());

        // 乘以小地图大小缩放因子，动态调整地图尺寸 (临时放大时半径乘以 1.75 并限制在屏幕以内)
        float displayW = ImGui::GetIO().DisplaySize.x;
        float displayH = ImGui::GetIO().DisplaySize.y;
        float fontSize = ImGui::GetFontSize();
        float IM_MAP_R = std::floor(135.0f * MapRenderState::miniMapScale * (isEnlarged ? 1.75f : 1.0f)); 
        IM_MAP_R = std::min(IM_MAP_R, std::min(displayW, displayH) * 0.45f);
        float IM_MAP_MARGIN = 20.0f;
        
        // 计算原生基础中心点
        float base_cx = std::floor(displayW - IM_MAP_MARGIN - IM_MAP_R);
        float base_cy = std::floor(IM_MAP_MARGIN + IM_MAP_R);
        
        // 应用偏移量 (放大时若开启居中则置于屏幕正中)
        float cx = (isEnlarged && MapRenderState::centeredEnlarged) ? std::floor(displayW * 0.5f) : (base_cx + MapRenderState::miniMapOffsetX);
        float cy = (isEnlarged && MapRenderState::centeredEnlarged) ? std::floor(displayH * 0.5f) : (base_cy + MapRenderState::miniMapOffsetY);

        // 【屏幕越界保护系统】计算边界并强行将地图锁死在屏幕内
        float min_cx = IM_MAP_MARGIN + IM_MAP_R;
        float max_cx = displayW - IM_MAP_MARGIN - IM_MAP_R;
        float min_cy = IM_MAP_MARGIN + IM_MAP_R;
        float max_cy = displayH - IM_MAP_MARGIN - IM_MAP_R;

        if (cx < min_cx) cx = min_cx;
        if (cx > max_cx) cx = max_cx;
        if (cy < min_cy) cy = min_cy;
        if (cy > max_cy) cy = max_cy;

        // 非放大状态下，反写回真实限制过的偏移值，确保拖动条数值与实际物理边界完美同步
        if (!isEnlarged) {
            MapRenderState::miniMapOffsetX = cx - base_cx;
            MapRenderState::miniMapOffsetY = cy - base_cy;
        }

        // [PushBox HUD 避让推挤系统]
        // 1. Boss 血条位于屏幕顶部中央 -> 当出现血条时平滑向下推移避让 (targetPushY > 0)
        // 2. 药水状态效果位于屏幕右侧边缘 -> 当激活药水时平滑向左推移避让 (targetPushX < 0)，避免遮挡右侧药水栏且杜绝错误下移！
        float targetPushY = 0.0f;
        float targetPushX = 0.0f;
        if (!MapRenderState::showMiniMapPosSettings && !isEnlarged) {
            // Boss 血条避让计算 (Boss 血条固定位于屏幕顶部中央)
            if (MapRenderState::pushboxBossHealth > 0 && MapRenderState::g_hasActiveBoss.load()) {
                bool isUpperScreen = (cy - IM_MAP_R < displayH * 0.45f);
                if (isUpperScreen) {
                    if (MapRenderState::pushboxBossHealth == 2) {
                        targetPushY += 46.0f * MapRenderState::globalUIScale;
                    } else if (MapRenderState::pushboxBossHealth == 1) {
                        // 常规避让：检测小地图水平范围是否与中央 Boss 血条（约 370px 宽度）发生遮挡碰撞
                        float bossBarHalfW = 185.0f * MapRenderState::globalUIScale;
                        float screenMidX = displayW * 0.5f;
                        if (cx + IM_MAP_R > screenMidX - bossBarHalfW && cx - IM_MAP_R < screenMidX + bossBarHalfW) {
                            targetPushY += 46.0f * MapRenderState::globalUIScale;
                        }
                    }
                }
            }

            // 药水状态效果避让计算 (基岩版药水状态图标固定位于屏幕右侧边缘)
            if (MapRenderState::pushboxPotionEffects > 0 && MapRenderState::g_activeEffectCount.load() > 0) {
                float potionZoneW = 56.0f * MapRenderState::globalUIScale; // 基岩版右侧药水栏宽度与间距
                float potionEdgeX = displayW - potionZoneW;

                if (MapRenderState::pushboxPotionEffects == 2) {
                    // 整屏/持续避让：只要小地图位于屏幕右半侧，就平滑向左推移避开药水栏
                    if (cx > displayW * 0.5f) {
                        targetPushX -= (potionZoneW + 10.0f * MapRenderState::globalUIScale);
                    }
                } else if (MapRenderState::pushboxPotionEffects == 1) {
                    // 常规避让：检测小地图右边缘是否侵入右侧药水区域发生遮挡
                    float mapRightEdge = cx + IM_MAP_R + 6.0f * MapRenderState::globalUIScale;
                    if (mapRightEdge > potionEdgeX) {
                        float overlap = mapRightEdge - potionEdgeX;
                        targetPushX -= (overlap + 12.0f * MapRenderState::globalUIScale);
                    }
                }
            }
        } else {
            MapRenderState::g_currentPushOffsetX = 0.0f;
            MapRenderState::g_currentPushOffsetY = 0.0f;
        }

        // 丝滑双轴插值推挤动画
        float dtPush = ImGui::GetIO().DeltaTime;
        if (dtPush <= 0.0f || dtPush > 0.1f) dtPush = 1.0f / 60.0f;
        float pushLerpAlpha = 1.0f - std::exp(-12.0f * dtPush);

        MapRenderState::g_currentPushOffsetX += (targetPushX - MapRenderState::g_currentPushOffsetX) * pushLerpAlpha;
        if (std::abs(targetPushX - MapRenderState::g_currentPushOffsetX) < 0.2f) {
            MapRenderState::g_currentPushOffsetX = targetPushX;
        }

        MapRenderState::g_currentPushOffsetY += (targetPushY - MapRenderState::g_currentPushOffsetY) * pushLerpAlpha;
        if (std::abs(targetPushY - MapRenderState::g_currentPushOffsetY) < 0.2f) {
            MapRenderState::g_currentPushOffsetY = targetPushY;
        }

        // 应用平滑推挤偏移量
        cx = std::clamp(cx + MapRenderState::g_currentPushOffsetX, min_cx, max_cx);
        cy = std::clamp(cy + MapRenderState::g_currentPushOffsetY, min_cy, max_cy);
        
        // 强制向下取整，防止 ImGui 渲染到亚像素网格导致 DX11 采样边缘发毛
        cx = std::floor(cx);
        cy = std::floor(cy);

        // [小地图可视化拖拽吸附系统] 处于“调整小地图布局”状态时，允许玩家直接按住鼠标左键在屏幕任意位置拖拽小地图
        static bool s_isDraggingMinimap = false;
        static ImVec2 s_dragStartMouse;
        static float s_dragStartOffsetX = 0.0f;
        static float s_dragStartOffsetY = 0.0f;

        if (MapRenderState::showMiniMapPosSettings) {
            ImGuiIO& io = ImGui::GetIO();
            float mDx = io.MousePos.x - cx;
            float mDy = io.MousePos.y - cy;
            float mDist = std::sqrt(mDx * mDx + mDy * mDy);

            // 绘制拖拽指示外光晕
            draw_list->AddCircle(ImVec2(cx, cy), IM_MAP_R + 6.0f, IM_COL32(80, 200, 255, 220), 48, 2.5f);
            draw_list->AddCircle(ImVec2(cx, cy), IM_MAP_R + 10.0f, IM_COL32(80, 200, 255, 100), 48, 1.2f);

            if (io.MouseDown[0]) {
                if (!s_isDraggingMinimap) {
                    if (mDist <= IM_MAP_R + 12.0f && !ImGui::IsAnyItemHovered() && !ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow)) {
                        s_isDraggingMinimap = true;
                        s_dragStartMouse = io.MousePos;
                        s_dragStartOffsetX = MapRenderState::miniMapOffsetX;
                        s_dragStartOffsetY = MapRenderState::miniMapOffsetY;
                    }
                } else {
                    float deltaX = io.MousePos.x - s_dragStartMouse.x;
                    float deltaY = io.MousePos.y - s_dragStartMouse.y;
                    MapRenderState::miniMapOffsetX = s_dragStartOffsetX + deltaX;
                    MapRenderState::miniMapOffsetY = s_dragStartOffsetY + deltaY;
                }
            } else {
                s_isDraggingMinimap = false;
            }
        } else {
            s_isDraggingMinimap = false;
        }

        float pX = g_smoothPX;
        float pZ = g_smoothPZ;

        // 【极致防撕裂核心】UV 偏移只以最新的同步 Texture 中心为基准运算！
        float dx = pX - g_textureCenterX;
        float dz = pZ - g_textureCenterZ;

        float playerYaw = g_playerYaw;
        bool shouldRotate = MapRenderState::rotateMiniMap && (!isEnlarged || MapRenderState::keepEnlargedMinimapRotation);
        // 算出地图需要旋转的弧度：如果要将玩家朝向置于正北，则地图需反向旋转其 yaw 角
        float mapRotateRad = shouldRotate ? -(playerYaw + 180.0f) * (3.14159265f / 180.0f) : 0.0f;
        float c_rot = std::cos(mapRotateRad);
        float s_rot = std::sin(mapRotateRad);

        // 运行时夹取为安全区间 [10, 500]，支持最小变焦翻倍 (2x 广角视野)、临时放大拉远与洞穴模式自动推近
        float zoomMult = ((isEnlarged && MapRenderState::zoomedOutEnlarged) ? 1.75f : 1.0f) * (MapRenderState::minimapDoubleMinZoom ? 2.0f : 1.0f);
        float caveZoomDiv = ((MapRenderState::g_caveModeActive || MapRenderState::currentDimensionId == 1) && MapRenderState::caveZoom > 1.0f)
            ? std::clamp(MapRenderState::caveZoom, 1.0f, 3.0f)
            : 1.0f;
        float ZOOM_RADIUS = std::clamp((MapRenderState::miniMapZoomRadius * zoomMult) / caveZoomDiv, 10.0f, 500.0f);
        float uvR = ZOOM_RADIUS / (float)MAP_DATA_SIZE;

        float drawRadius = IM_MAP_R;
        float uvDrawR = uvR;
        // 对于方形地图，如果开启旋转，为了避免边角露馅，渲染内容必须扩大 1.415 倍（正方形对角线长度）
        if (MapRenderState::isSquareMap && shouldRotate) {
            drawRadius = IM_MAP_R * 1.415f;
            uvDrawR = uvR * 1.415f;
        }
        // 采样窗口半宽不能超过纹理半径, 否则按几何比例缩放绘制半径，保证像素物理尺度与雷达标记 100% 精确吻合
        float actualDrawRadius = drawRadius;
        if (uvDrawR > 0.5f) {
            actualDrawRadius = drawRadius * (0.5f / uvDrawR);
            uvDrawR = 0.5f;
        }

        // [防越界条纹] 跑图时小地图出现"东西向移动 → 横条纹、南北向移动 → 竖条纹"的整屏伪影,
        // 根因是: 玩家跑图时扫描中心 (g_textureCenterX/Z, 上一次完成扫描的中心) 大幅滞后,
        // 玩家距离纹理中心超过 (MAP_DATA_RADIUS - ZOOM_RADIUS) 后, UV 采样窗口越出纹理 [0,1] 区间,
        // POINT 采样器的 CLAMP 寻址把纹理边缘"一列/一行"拉伸铺满整个小地图:
        //   - 东西向移动 → u 越界 → 边缘列 (南北向地形线) 拉伸 → 横条纹;
        //   - 南北向移动 → v 越界 → 边缘行 (东西向地形线) 拉伸 → 竖条纹。
        // (扫描侧已通过 ShiftScanGrid 跟随平移根治滞后; 此处钳制为最后防线。)
        // 修复: 将采样窗口中心钳制在 [uvDrawR, 1-uvDrawR], 保证窗口完整落在纹理内;
        // 同时推算"视图有效中心" (viewPX/viewPZ, 钳制后窗口中心对应的真实世界坐标),
        // 供雷达/路径点/玩家标记定位, 保证窗口被钳制时标记仍然地理精确。
        float maxOff = 0.5f - uvDrawR;
        float uOff = std::clamp(dx / (float)MAP_DATA_SIZE, -maxOff, maxOff);
        float vOff = std::clamp(dz / (float)MAP_DATA_SIZE, -maxOff, maxOff);
        float u = 0.5f + uOff;
        float v = 0.5f + vOff;
        float viewPX = g_textureCenterX + uOff * (float)MAP_DATA_SIZE;
        float viewPZ = g_textureCenterZ + vOff * (float)MAP_DATA_SIZE;

        ImVec2 uv0(u - uvDrawR, v - uvDrawR);
        ImVec2 uv1(u + uvDrawR, v + uvDrawR);
        ImVec2 drawMin(cx - actualDrawRadius, cy - actualDrawRadius);
        ImVec2 drawMax(cx + actualDrawRadius, cy + actualDrawRadius);
        ImVec2 mapMin(cx - IM_MAP_R, cy - IM_MAP_R);
        ImVec2 mapMax(cx + IM_MAP_R, cy + IM_MAP_R);

        // 如果是方形地图，直接利用 ImGui 的底层 DrawList 屏幕空间裁剪实现 Mask 遮罩
        if (MapRenderState::isSquareMap) draw_list->PushClipRect(mapMin, mapMax, true);
        
        int vtxStart = draw_list->VtxBuffer.Size;
        int mapAlphaByte = (int)std::clamp(MapRenderState::miniMapOpacity * 255.0f + 0.5f, 0.0f, 255.0f);
        ImU32 mapBgCol = IM_COL32(20, 20, 20, mapAlphaByte);
        ImU32 mapImgCol = IM_COL32(255, 255, 255, mapAlphaByte);

        if (MapRenderState::isSquareMap) {
            if (!MapRenderState::transparentMinimapBackground) {
                draw_list->AddRectFilled(ImVec2(cx - drawRadius, cy - drawRadius), ImVec2(cx + drawRadius, cy + drawRadius), mapBgCol);
            }
            draw_list->AddCallback(PointSamplerCallback, nullptr);
            draw_list->AddImage((void*)g_mapTextureView, drawMin, drawMax, uv0, uv1, mapImgCol);
            draw_list->AddCallback(LinearSamplerCallback, nullptr);
        } else {
            if (!MapRenderState::transparentMinimapBackground) {
                draw_list->AddCircleFilled(ImVec2(cx, cy), drawRadius, mapBgCol, 64);
            }
            draw_list->AddCallback(PointSamplerCallback, nullptr);
            draw_list->AddImageRounded((void*)g_mapTextureView, drawMin, drawMax, uv0, uv1, mapImgCol, actualDrawRadius);
            draw_list->AddCallback(LinearSamplerCallback, nullptr);
        }

        // 强行在提交前对绘制顶点进行矩阵旋转
        if (shouldRotate) {
            for (int i = vtxStart; i < draw_list->VtxBuffer.Size; i++) {
                ImVec2& p = draw_list->VtxBuffer[i].pos;
                float p_dx = p.x - cx;
                float p_dy = p.y - cy;
                p.x = cx + p_dx * c_rot - p_dy * s_rot;
                p.y = cy + p_dx * s_rot + p_dy * c_rot;
            }
        }

        if (MapRenderState::isSquareMap) draw_list->PopClipRect();

        // 绘制物理外边框
        if (MapRenderState::miniMapFrameStyle != 3) {
            ImU32 frameCol = IM_COL32(30, 30, 30, mapAlphaByte);
            float frameThick = 2.0f;
            if (MapRenderState::miniMapFrameStyle == 1) { // 纯色粗框 (4px)
                frameThick = 4.0f;
                frameCol = ImGui::ColorConvertFloat4ToU32(ImVec4(
                    MapRenderState::miniMapFrameColor[0], MapRenderState::miniMapFrameColor[1],
                    MapRenderState::miniMapFrameColor[2], MapRenderState::miniMapFrameColor[3]));
            } else if (MapRenderState::miniMapFrameStyle == 2) { // 纯色细框 (2px)
                frameThick = 2.0f;
                frameCol = ImGui::ColorConvertFloat4ToU32(ImVec4(
                    MapRenderState::miniMapFrameColor[0], MapRenderState::miniMapFrameColor[1],
                    MapRenderState::miniMapFrameColor[2], MapRenderState::miniMapFrameColor[3]));
            }
            if (MapRenderState::isSquareMap) {
                draw_list->AddRect(mapMin, mapMax, frameCol, 0.0f, 0, frameThick);
            } else {
                draw_list->AddCircle(ImVec2(cx, cy), IM_MAP_R, frameCol, 64, frameThick);
            }
        }

        ImFont* font = ImGui::GetFont();

        // ==========================================
        // [小地图多行 HUD 信息显示系统]
        // ==========================================
        struct InfoLine {
            char text[128];
            ImU32 color;
        };
        InfoLine hudLines[16];
        int hudLineCount = 0;

        auto addHudLine = [&](const char* str, ImU32 col) {
            if (hudLineCount < 16 && str && str[0] != '\0') {
                strncpy_s(hudLines[hudLineCount].text, sizeof(hudLines[hudLineCount].text), str, _TRUNCATE);
                hudLines[hudLineCount].color = col;
                hudLineCount++;
            }
        };

        // 1. 坐标与下界/主世界双向换算
        if (MapRenderState::infoShowCoords) {
            char coordBuf[128];
            int curDim = MapRenderState::currentDimensionId;
            if (MapRenderState::infoShowNetherCoords && curDim == 0) {
                // 主世界 -> 显示当前坐标并附带下界对应坐标
                snprintf(coordBuf, sizeof(coordBuf), "%d, %d, %d (%s: %d, %d)",
                    g_playerBlockX, (int)std::floor(g_playerY), g_playerBlockZ,
                    LanguageManager::GetText("LABEL_NETHER"),
                    g_playerBlockX / 8, g_playerBlockZ / 8);
            } else if (MapRenderState::infoShowNetherCoords && curDim == 1) {
                // 下界 -> 显示当前坐标并附带主世界对应坐标
                snprintf(coordBuf, sizeof(coordBuf), "%d, %d, %d (%s: %d, %d)",
                    g_playerBlockX, (int)std::floor(g_playerY), g_playerBlockZ,
                    LanguageManager::GetText("LABEL_OVERWORLD"),
                    g_playerBlockX * 8, g_playerBlockZ * 8);
            } else {
                snprintf(coordBuf, sizeof(coordBuf), "%d, %d, %d",
                    g_playerBlockX, (int)std::floor(g_playerY), g_playerBlockZ);
            }
            addHudLine(coordBuf, IM_COL32(255, 255, 255, 255));
        }

        // 1.5. 区块局部坐标与区块索引
        if (MapRenderState::infoShowChunkCoords) {
            int cxIdx = g_playerBlockX >> 4;
            int czIdx = g_playerBlockZ >> 4;
            int lx = g_playerBlockX & 15;
            int lz = g_playerBlockZ & 15;
            char chunkBuf[96];
            snprintf(chunkBuf, sizeof(chunkBuf), "%s: [%d, %d] in [%d, %d]",
                LanguageManager::GetText("LABEL_CHUNK"), lx, lz, cxIdx, czIdx);
            addHudLine(chunkBuf, IM_COL32(200, 225, 255, 255));
        }

        // 1.6. 当前维度显示
        if (MapRenderState::infoShowDimension) {
            const char* dimKey = (MapRenderState::currentDimensionId == 1) ? "DIM_NETHER"
                : ((MapRenderState::currentDimensionId == 2) ? "DIM_END" : "DIM_OVERWORLD");
            char dimBuf[96];
            snprintf(dimBuf, sizeof(dimBuf), "%s: %s",
                LanguageManager::GetText("LABEL_DIMENSION"), LanguageManager::GetText(dimKey));
            addHudLine(dimBuf, IM_COL32(235, 210, 255, 255));
        }

        // 2. 玩家朝向及轴向与角度
        if (MapRenderState::infoShowFacing) {
            float normYaw = std::fmod(playerYaw, 360.0f);
            if (normYaw < -180.0f) normYaw += 360.0f;
            else if (normYaw > 180.0f) normYaw -= 360.0f;

            const char* dirStr = "";
            const char* axisStr = "";
            const char* N = LanguageManager::GetText("COMPASS_N");
            const char* S = LanguageManager::GetText("COMPASS_S");
            const char* E = LanguageManager::GetText("COMPASS_E");
            const char* W = LanguageManager::GetText("COMPASS_W");
            const char* NE = LanguageManager::GetText("DIR_NE");
            const char* NW = LanguageManager::GetText("DIR_NW");
            const char* SE = LanguageManager::GetText("DIR_SE");
            const char* SW = LanguageManager::GetText("DIR_SW");

            if (normYaw >= -22.5f && normYaw < 22.5f) {
                dirStr = S;
                axisStr = "+Z";
            } else if (normYaw >= 22.5f && normYaw < 67.5f) {
                dirStr = SW;
                axisStr = "-X +Z";
            } else if (normYaw >= 67.5f && normYaw < 112.5f) {
                dirStr = W;
                axisStr = "-X";
            } else if (normYaw >= 112.5f && normYaw < 157.5f) {
                dirStr = NW;
                axisStr = "-X -Z";
            } else if (normYaw >= -67.5f && normYaw < -22.5f) {
                dirStr = SE;
                axisStr = "+X +Z";
            } else if (normYaw >= -112.5f && normYaw < -67.5f) {
                dirStr = E;
                axisStr = "+X";
            } else if (normYaw >= -157.5f && normYaw < -112.5f) {
                dirStr = NE;
                axisStr = "+X -Z";
            } else {
                dirStr = N;
                axisStr = "-Z";
            }

            char facingBuf[96];
            snprintf(facingBuf, sizeof(facingBuf), "%s: %s (%s) (%.1f\xc2\xb0)",
                LanguageManager::GetText("LABEL_FACING"), dirStr, axisStr, normYaw);
            addHudLine(facingBuf, IM_COL32(230, 230, 255, 255));
        }

        // 2.5. 精准视线角度 (水平偏航角 Yaw 与 垂直俯仰角 Pitch)
        if (MapRenderState::infoShowAngles) {
            float normYaw = std::fmod(playerYaw, 360.0f);
            if (normYaw < -180.0f) normYaw += 360.0f;
            else if (normYaw > 180.0f) normYaw -= 360.0f;
            float normPitch = std::clamp(g_playerPitch, -90.0f, 90.0f);

            char angleBuf[96];
            snprintf(angleBuf, sizeof(angleBuf), "%s: %.1f\xc2\xb0 / %.1f\xc2\xb0",
                LanguageManager::GetText("LABEL_ANGLES"), normYaw, normPitch);
            addHudLine(angleBuf, IM_COL32(230, 230, 255, 255));
        }

        // 3. 生物群系 (直接显示群系名称，不带前缀)
        if (MapRenderState::infoShowBiome && !MapRenderState::translatedBiomeName.empty()) {
            addHudLine(MapRenderState::translatedBiomeName.c_str(), IM_COL32(200, 240, 200, 255));
        }

        // 3.2. 实时天气状态 (晴天 / 降雨 / 降雪 / 雷暴)
        if (MapRenderState::infoShowWeather) {
            const char* weatherStr = "";
            ImU32 weatherCol = IM_COL32(255, 250, 205, 255);
            if (MapRenderState::currentDimensionId != 0) {
                weatherStr = LanguageManager::GetText("WEATHER_CLEAR");
                weatherCol = IM_COL32(220, 220, 220, 255);
            } else {
                float rain = MapRenderState::g_weatherRainLevel.load();
                float lightning = MapRenderState::g_weatherLightningLevel.load();
                bool rainAllowed = MapRenderState::g_isCurrentPosRainAllowed.load();
                if (lightning > 0.15f) {
                    weatherStr = LanguageManager::GetText("WEATHER_THUNDER");
                    weatherCol = IM_COL32(255, 215, 64, 255);
                } else if (rain > 0.15f && rainAllowed) {
                    if (MapRenderState::g_isCurrentPosSnowing.load()) {
                        weatherStr = LanguageManager::GetText("WEATHER_SNOW");
                        weatherCol = IM_COL32(210, 235, 255, 255);
                    } else {
                        weatherStr = LanguageManager::GetText("WEATHER_RAIN");
                        weatherCol = IM_COL32(135, 206, 250, 255);
                    }
                } else {
                    weatherStr = LanguageManager::GetText("WEATHER_CLEAR");
                    weatherCol = IM_COL32(255, 250, 205, 255);
                }
            }
            char weatherBuf[96];
            snprintf(weatherBuf, sizeof(weatherBuf), "%s: %s",
                LanguageManager::GetText("LABEL_WEATHER"), weatherStr);
            addHudLine(weatherBuf, weatherCol);
        }

        // 3.5. 实时光照等级 (方块光照 / 天空光照)
        if (MapRenderState::infoShowLight) {
            int bl = MapRenderState::g_blockLight.load();
            int sl = MapRenderState::g_skyLight.load();
            if (bl >= 0 && sl >= 0) {
                int totalL = std::max(bl, sl);
                char lightBuf[96];
                snprintf(lightBuf, sizeof(lightBuf), "%s: %d (%s: %d, %s: %d)",
                    LanguageManager::GetText("LABEL_LIGHT"), totalL,
                    LanguageManager::GetText("LABEL_BLOCK_LIGHT"), bl,
                    LanguageManager::GetText("LABEL_SKY_LIGHT"), sl);
                ImU32 lightCol = (totalL <= 0) ? IM_COL32(255, 120, 100, 255) : IM_COL32(255, 235, 140, 255);
                addHudLine(lightBuf, lightCol);
            }
        }

        // 4. 游戏时间与本地时间
        if (MapRenderState::infoShowTime) {
            time_t rawtime;
            time(&rawtime);
            struct tm timeinfo = {};
            char realTimeBuf[32] = {0};
            if (localtime_s(&timeinfo, &rawtime) == 0) {
                if (MapRenderState::timeFormat24h) {
                    snprintf(realTimeBuf, sizeof(realTimeBuf), "%02d:%02d", timeinfo.tm_hour, timeinfo.tm_min);
                } else {
                    int rHour = timeinfo.tm_hour % 12;
                    if (rHour == 0) rHour = 12;
                    const char* rAmpm = (timeinfo.tm_hour < 12) ? "AM" : "PM";
                    snprintf(realTimeBuf, sizeof(realTimeBuf), "%02d:%02d %s", rHour, timeinfo.tm_min, rAmpm);
                }
            } else {
                snprintf(realTimeBuf, sizeof(realTimeBuf), "--:--");
            }

            int gameTicks = MapRenderState::g_gameTimeTicks.load();
            char timeBuf[96] = {0};
            if (gameTicks >= 0) {
                int day = gameTicks / 24000;
                int timeOfDay = (gameTicks + 6000) % 24000;
                if (timeOfDay < 0) timeOfDay += 24000;
                int gameHour = timeOfDay / 1000;
                int gameMin = (int)((timeOfDay % 1000) * 60 / 1000);

                char dayBuf[32] = {0};
                snprintf(dayBuf, sizeof(dayBuf), LanguageManager::GetText("DAY_COUNT"), day);

                if (MapRenderState::timeFormat24h) {
                    snprintf(timeBuf, sizeof(timeBuf), "%s, %02d:%02d (%s)", dayBuf, gameHour, gameMin, realTimeBuf);
                } else {
                    int gHour = gameHour % 12;
                    if (gHour == 0) gHour = 12;
                    const char* gAmpm = (gameHour < 12) ? "AM" : "PM";
                    snprintf(timeBuf, sizeof(timeBuf), "%s, %02d:%02d %s (%s)", dayBuf, gHour, gameMin, gAmpm, realTimeBuf);
                }
            } else {
                snprintf(timeBuf, sizeof(timeBuf), "%s", realTimeBuf);
            }
            addHudLine(timeBuf, IM_COL32(255, 240, 180, 255));
        }

        // 5. 区域坐标 (Region)
        if (MapRenderState::infoShowRegionCoords) {
            int bx = (int)std::floor(g_playerX);
            int bz = (int)std::floor(g_playerZ);
            int rx = (bx < 0 ? (bx + 1) / 256 - 1 : bx / 256);
            int rz = (bz < 0 ? (bz + 1) / 256 - 1 : bz / 256);
            char regBuf[48];
            snprintf(regBuf, sizeof(regBuf), "R: %d, %d", rx, rz);
            addHudLine(regBuf, IM_COL32(180, 220, 255, 255));
        }

        // 6. 月相
        if (MapRenderState::infoShowMoonPhase) {
            int gameTicks = MapRenderState::g_gameTimeTicks.load();
            if (gameTicks >= 0) {
                int phase = (gameTicks / 24000) % 8;
                static const char* kMoonKeys[8] = {
                    "MOON_PHASE_FULL", "MOON_PHASE_WANING_GIBBOUS", "MOON_PHASE_THIRD_QUARTER", "MOON_PHASE_WANING_CRESCENT",
                    "MOON_PHASE_NEW", "MOON_PHASE_WAXING_CRESCENT", "MOON_PHASE_FIRST_QUARTER", "MOON_PHASE_WAXING_GIBBOUS"
                };
                char moonBuf[64];
                snprintf(moonBuf, sizeof(moonBuf), "%s: %s", LanguageManager::GetText("MOON_PHASE_LABEL"), LanguageManager::GetText(kMoonKeys[phase]));
                addHudLine(moonBuf, IM_COL32(215, 210, 255, 255));
            }
        }

        // 7. 实时 FPS
        if (MapRenderState::infoShowFps) {
            char fpsBuf[32];
            snprintf(fpsBuf, sizeof(fpsBuf), "FPS: %.0f", ImGui::GetIO().Framerate);
            addHudLine(fpsBuf, IM_COL32(165, 255, 165, 255));
        }

        // 统一绘制 HUD 文本（不受全局整体 UI 缩放 io.FontGlobalScale 影响）
        if (hudLineCount > 0) {
            float hudBaseFontSize = fontSize / std::max(0.01f, ImGui::GetIO().FontGlobalScale);
            bool inUpperHalf = (cy <= displayH * 0.5f);
            float availableH = inUpperHalf ? (displayH - (cy + IM_MAP_R + 14.0f) - 8.0f)
                                           : (cy - IM_MAP_R - 14.0f - 8.0f);
            float maxFitFontSize = (availableH > 20.0f) ? (availableH / (hudLineCount * 1.25f)) : hudBaseFontSize;
            float hudFontSize = std::clamp(hudBaseFontSize, 11.0f, std::max(11.0f, maxFitFontSize));

            float lineSpacing = hudFontSize * 1.25f;
            float totalTextHeight = (hudLineCount - 1) * lineSpacing + hudFontSize;

            // 检查小地图下方是否能容纳全部文本信息
            float textTopBelow = cy + IM_MAP_R + 12.0f + hudFontSize;
            float textBottomBelow = textTopBelow + totalTextHeight + 4.0f;

            // 仅当小地图位于屏幕下半区且下方空间不足时，才转至小地图上方渲染；上半区绝不翻转到负坐标
            bool renderAbove = !inUpperHalf && (textBottomBelow > displayH - 8.0f);

            float lineY;
            if (!renderAbove) {
                // 空间充裕，在小地图下方正常绘制
                lineY = textTopBelow;
            } else {
                // 下方空间不足，将所有文本移至小地图上方（从上至下排列）
                float bottomLineY = cy - IM_MAP_R - 12.0f - hudFontSize;
                lineY = bottomLineY - (hudLineCount - 1) * lineSpacing;
                if (lineY < 6.0f) lineY = 6.0f; // 顶部安全防溢出边界
            }

            for (int i = 0; i < hudLineCount; ++i) {
                const auto& item = hudLines[i];
                ImVec2 txtSize = font->CalcTextSizeA(hudFontSize, FLT_MAX, 0.0f, item.text);
                float padX = std::clamp(6.0f * (hudFontSize / 18.0f), 5.0f, 12.0f);
                float padY = std::clamp(2.0f * (hudFontSize / 18.0f), 1.0f, 4.0f);
                float lineX = cx - txtSize.x * 0.5f;
                if (MapRenderState::minimapTextAlign == 0) {
                    lineX = cx - IM_MAP_R + padX;
                } else if (MapRenderState::minimapTextAlign == 2) {
                    lineX = cx + IM_MAP_R - txtSize.x - padX;
                }

                // 屏幕左右边缘防溢出安全保护，保证全部长文本（如区块、光照、坐标等）100% 完整显示在屏幕内
                if (lineX + txtSize.x + padX > displayW - 4.0f) {
                    lineX = displayW - 4.0f - padX - txtSize.x;
                }
                if (lineX - padX < 4.0f) {
                    lineX = 4.0f + padX;
                }

                ImVec2 txtPos(lineX, lineY);
                if (MapRenderState::infoShowBackground) {
                    draw_list->AddRectFilled(
                        ImVec2(txtPos.x - padX, txtPos.y - padY),
                        ImVec2(txtPos.x + txtSize.x + padX, txtPos.y + txtSize.y + padY),
                        IM_COL32(15, 15, 15, 140), 4.0f);
                }
                draw_list->AddText(font, hudFontSize, ImVec2(txtPos.x + 1.0f, txtPos.y + 1.0f), IM_COL32(0, 0, 0, 220), item.text);
                draw_list->AddText(font, hudFontSize, txtPos, item.color, item.text);
                lineY += lineSpacing;
            }
        }

        // 绘制正向的指南针东南西北（根据 compassOverWaypoints 决定位于路径点之下或之上）
        auto drawMinimapCompass = [&]() {
        if (MapRenderState::showCompass) {
            float curCompScale = std::clamp(MapRenderState::compassScale, 0.8f, 2.0f);
            float compassFontSize = std::clamp(16.5f * (IM_MAP_R / 135.0f) * curCompScale, 10.0f * curCompScale, 24.0f * curCompScale);
            // compassLocation: 0=地图内侧（On Map），1=边框圆环上（On Frame，隔离于外侧安全边距）
            float framePad = (MapRenderState::miniMapFrameStyle == 1) ? 2.0f : 0.0f;
            float textDist = (MapRenderState::compassLocation == 1)
                ? (IM_MAP_R + (10.0f + framePad) * curCompScale)
                : (IM_MAP_R - 14.0f * curCompScale);

            // northCompassColorMode: 0=经典鲜红, 1=跟随边框色, 2=自定义颜色
            ImU32 northCol = IM_COL32(255, 75, 75, 255);
            if (MapRenderState::northCompassColorMode == 1) {
                northCol = ImGui::ColorConvertFloat4ToU32(ImVec4(
                    MapRenderState::miniMapFrameColor[0], MapRenderState::miniMapFrameColor[1],
                    MapRenderState::miniMapFrameColor[2], MapRenderState::miniMapFrameColor[3]));
            } else if (MapRenderState::northCompassColorMode == 2) {
                northCol = ImGui::ColorConvertFloat4ToU32(ImVec4(
                    MapRenderState::northCompassCustomColor[0], MapRenderState::northCompassCustomColor[1],
                    MapRenderState::northCompassCustomColor[2], MapRenderState::northCompassCustomColor[3]));
            }

            auto drawRotatedText = [&](const char* text, float offX, float offY, ImU32 textCol = IM_COL32(220, 220, 255, 255)) {
                float rotX = offX * c_rot - offY * s_rot;
                float rotY = offX * s_rot + offY * c_rot;
                
                // 如果是方形地图且在旋转，文字会因为距离固定而跑到地图框内部。
                // 这里将其动态投影到方形外边框上，确保方向字母始终在方形外部平移。
                if (MapRenderState::isSquareMap) {
                    float maxAxis = std::max(std::abs(rotX), std::abs(rotY));
                    if (maxAxis > 0.001f) {
                        rotX = (rotX / maxAxis) * textDist;
                        rotY = (rotY / maxAxis) * textDist;
                    }
                }
                
                ImVec2 ts = font->CalcTextSizeA(compassFontSize, FLT_MAX, 0.0f, text);
                ImVec2 pos(cx + rotX - ts.x / 2.0f, cy + rotY - ts.y / 2.0f);

                // [地图内侧黑色背景] 当罗盘字标位于地图内侧时，绘制半透明黑色背景框，
                // 彻底避免与地图明亮地形（草地、沙滩、雪地）颜色融合导致看不清
                if (MapRenderState::compassLocation == 0) {
                    float boxHalfW = std::max((ts.x * 0.5f) + 3.0f * curCompScale, (ts.y * 0.5f) + 1.5f * curCompScale);
                    float boxHalfH = (ts.y * 0.5f) + 1.5f * curCompScale;
                    
                    // 屏幕边缘安全保护，严防背景框被屏幕裁剪
                    float padLeft = boxHalfW - ts.x * 0.5f;
                    float padTop = boxHalfH - ts.y * 0.5f;
                    if (pos.x - padLeft < 1.0f) pos.x = 1.0f + padLeft;
                    if (pos.x + ts.x + padLeft > displayW - 1.5f) pos.x = displayW - 1.5f - ts.x - padLeft;
                    if (pos.y - padTop < 1.0f) pos.y = 1.0f + padTop;
                    if (pos.y + ts.y + padTop > displayH - 1.5f) pos.y = displayH - 1.5f - ts.y - padTop;

                    ImVec2 centerPos(pos.x + ts.x * 0.5f, pos.y + ts.y * 0.5f);
                    ImVec2 bgMin(centerPos.x - boxHalfW, centerPos.y - boxHalfH);
                    ImVec2 bgMax(centerPos.x + boxHalfW, centerPos.y + boxHalfH);
                    draw_list->AddRectFilled(bgMin, bgMax, IM_COL32(0, 0, 0, 165), 3.0f * curCompScale);
                } else {
                    // 屏幕边缘安全保护，严防任何角度旋转或边界拉伸时指南针字符被裁切
                    if (pos.x < 1.0f) pos.x = 1.0f;
                    if (pos.x + ts.x > displayW - 1.5f) pos.x = displayW - 1.5f - ts.x;
                    if (pos.y < 1.0f) pos.y = 1.0f;
                    if (pos.y + ts.y > displayH - 1.5f) pos.y = displayH - 1.5f - ts.y;
                }

                ImU32 compassShadowCol = ImGui::ColorConvertFloat4ToU32(ImVec4(
                    MapRenderState::compassShadowColor[0], MapRenderState::compassShadowColor[1],
                    MapRenderState::compassShadowColor[2], MapRenderState::compassShadowColor[3]));
                draw_list->AddText(font, compassFontSize, ImVec2(pos.x + 1, pos.y + 1), compassShadowCol, text, NULL, 0.0f, NULL);
                draw_list->AddText(font, compassFontSize, pos, textCol, text, NULL, 0.0f, NULL);
            };
            drawRotatedText(LanguageManager::GetText("COMPASS_N"), 0.0f, -textDist, northCol);
            drawRotatedText(LanguageManager::GetText("COMPASS_S"), 0.0f, textDist, IM_COL32(220, 220, 255, 255));
            drawRotatedText(LanguageManager::GetText("COMPASS_E"), textDist, 0.0f, IM_COL32(220, 220, 255, 255));
            drawRotatedText(LanguageManager::GetText("COMPASS_W"), -textDist, 0.0f, IM_COL32(220, 220, 255, 255));
        }
        };
        if (!MapRenderState::compassOverWaypoints) {
            drawMinimapCompass();
        }

        float scale = IM_MAP_R / ZOOM_RADIUS;

        // [小地图史莱姆区块覆盖层] (仅在主世界生效)
        // 在主世界视口内以半透明绿色高亮渲染史莱姆区块与边框
        if (MapRenderState::showSlimeChunks && MapRenderState::currentDimensionId == 0) {
            constexpr float CHUNK_SIZE = 16.0f;
            float coverR = ZOOM_RADIUS * ((MapRenderState::isSquareMap && shouldRotate) ? 1.42f : 1.0f);

            int firstChunkX = (int)std::floor((viewPX - coverR) / CHUNK_SIZE);
            int lastChunkX  = (int)std::ceil ((viewPX + coverR) / CHUNK_SIZE);
            int firstChunkZ = (int)std::floor((viewPZ - coverR) / CHUNK_SIZE);
            int lastChunkZ  = (int)std::ceil ((viewPZ + coverR) / CHUNK_SIZE);

            const ImU32 slimeFillCol   = IM_COL32(105, 214, 99, 58);
            const ImU32 slimeBorderCol = IM_COL32(105, 214, 99, 170);
            float rSq = IM_MAP_R * IM_MAP_R;

            if (MapRenderState::isSquareMap) draw_list->PushClipRect(mapMin, mapMax, true);

            for (int chZ = firstChunkZ; chZ <= lastChunkZ; ++chZ) {
                for (int chX = firstChunkX; chX <= lastChunkX; ++chX) {
                    if (!ChiyanMap::WorldGen::BedrockStructureFinder::IsSlimeChunk({static_cast<std::int64_t>(chX), static_cast<std::int64_t>(chZ)})) continue;

                    float lx0 = ((float)(chX * 16)      - viewPX) * scale;
                    float lx1 = ((float)(chX * 16 + 16) - viewPX) * scale;
                    float lz0 = ((float)(chZ * 16)      - viewPZ) * scale;
                    float lz1 = ((float)(chZ * 16 + 16) - viewPZ) * scale;

                    ImVec2 p0(cx + lx0 * c_rot - lz0 * s_rot, cy + lx0 * s_rot + lz0 * c_rot);
                    ImVec2 p1(cx + lx1 * c_rot - lz0 * s_rot, cy + lx1 * s_rot + lz0 * c_rot);
                    ImVec2 p2(cx + lx1 * c_rot - lz1 * s_rot, cy + lx1 * s_rot + lz1 * c_rot);
                    ImVec2 p3(cx + lx0 * c_rot - lz1 * s_rot, cy + lx0 * s_rot + lz1 * c_rot);

                    if (MapRenderState::isSquareMap) {
                        draw_list->AddQuadFilled(p0, p1, p2, p3, slimeFillCol);
                        draw_list->AddLine(p0, p1, slimeBorderCol, 1.4f);
                        draw_list->AddLine(p1, p2, slimeBorderCol, 1.4f);
                        draw_list->AddLine(p2, p3, slimeBorderCol, 1.4f);
                        draw_list->AddLine(p3, p0, slimeBorderCol, 1.4f);
                    } else {
                        // 圆形小地图：通过 4x4 细分测试保证与圆形边缘平滑贴合，不溢出圆外
                        float d0 = (p0.x - cx) * (p0.x - cx) + (p0.y - cy) * (p0.y - cy);
                        float d1 = (p1.x - cx) * (p1.x - cx) + (p1.y - cy) * (p1.y - cy);
                        float d2 = (p2.x - cx) * (p2.x - cx) + (p2.y - cy) * (p2.y - cy);
                        float d3 = (p3.x - cx) * (p3.x - cx) + (p3.y - cy) * (p3.y - cy);

                        if (d0 <= rSq && d1 <= rSq && d2 <= rSq && d3 <= rSq) {
                            draw_list->AddQuadFilled(p0, p1, p2, p3, slimeFillCol);
                        } else {
                            // 边缘交界区块：细分为 4x4 子格，中心在圆内则绘制
                            constexpr int SUB = 4;
                            float stepX = (lx1 - lx0) / (float)SUB;
                            float stepZ = (lz1 - lz0) / (float)SUB;
                            for (int sz = 0; sz < SUB; ++sz) {
                                float slz0 = lz0 + sz * stepZ;
                                float slz1 = slz0 + stepZ;
                                for (int sx = 0; sx < SUB; ++sx) {
                                    float slx0 = lx0 + sx * stepX;
                                    float slx1 = slx0 + stepX;
                                    float midX = (slx0 + slx1) * 0.5f;
                                    float midZ = (slz0 + slz1) * 0.5f;
                                    float rmidX = midX * c_rot - midZ * s_rot;
                                    float rmidY = midX * s_rot + midZ * c_rot;
                                    if (rmidX * rmidX + rmidY * rmidY <= rSq) {
                                        ImVec2 sp0(cx + slx0 * c_rot - slz0 * s_rot, cy + slx0 * s_rot + slz0 * c_rot);
                                        ImVec2 sp1(cx + slx1 * c_rot - slz0 * s_rot, cy + slx1 * s_rot + slz0 * c_rot);
                                        ImVec2 sp2(cx + slx1 * c_rot - slz1 * s_rot, cy + slx1 * s_rot + slz1 * c_rot);
                                        ImVec2 sp3(cx + slx0 * c_rot - slz1 * s_rot, cy + slx0 * s_rot + slz1 * c_rot);
                                        draw_list->AddQuadFilled(sp0, sp1, sp2, sp3, slimeFillCol);
                                    }
                                }
                            }
                        }

                        // 史莱姆区块边框（使用圆形解析裁剪绘制线段）
                        auto drawSlimeLine = [&](float x0, float z0, float x1, float z1) {
                            float r0x = x0 * c_rot - z0 * s_rot;
                            float r0y = x0 * s_rot + z0 * c_rot;
                            float r1x = x1 * c_rot - z1 * s_rot;
                            float r1y = x1 * s_rot + z1 * c_rot;
                            ImVec2 pA(cx + r0x, cy + r0y);
                            ImVec2 pB(cx + r1x, cy + r1y);
                            float dxL = pB.x - pA.x, dyL = pB.y - pA.y;
                            float fxL = pA.x - cx, fyL = pA.y - cy;
                            float aL = dxL * dxL + dyL * dyL;
                            if (aL < 0.0001f) return;
                            float bqL = 2.0f * (fxL * dxL + fyL * dyL);
                            float cqL = fxL * fxL + fyL * fyL - rSq;
                            float discL = bqL * bqL - 4.0f * aL * cqL;
                            if (discL < 0.0f) return;
                            float sqL = std::sqrt(discL);
                            float t0L = std::clamp((-bqL - sqL) / (2.0f * aL), 0.0f, 1.0f);
                            float t1L = std::clamp((-bqL + sqL) / (2.0f * aL), 0.0f, 1.0f);
                            if (t0L < t1L) {
                                draw_list->AddLine(ImVec2(pA.x + dxL * t0L, pA.y + dyL * t0L),
                                                   ImVec2(pA.x + dxL * t1L, pA.y + dyL * t1L), slimeBorderCol, 1.4f);
                            }
                        };
                        drawSlimeLine(lx0, lz0, lx1, lz0);
                        drawSlimeLine(lx1, lz0, lx1, lz1);
                        drawSlimeLine(lx1, lz1, lx0, lz1);
                        drawSlimeLine(lx0, lz1, lx0, lz0);
                    }
                }
            }

            if (MapRenderState::isSquareMap) draw_list->PopClipRect();
        }

        // [小地图区块网格] 每 16 格绘制一条区块边界，与地形一同旋转；
        // 方形地图用矩形裁剪，圆形地图将每条线段解析裁剪到圆内
        if (MapRenderState::showChunkGrid) {
            constexpr float CHUNK_SIZE = 16.0f;
            const ImU32 gridLineCol = IM_COL32(255, 255, 255, 55);
            // 方形 + 旋转时视野需覆盖到正方形角点（对角线半径）
            float coverR = ZOOM_RADIUS * ((MapRenderState::isSquareMap && shouldRotate) ? 1.42f : 1.0f);
            float coverPx = coverR * scale;

            if (MapRenderState::isSquareMap) draw_list->PushClipRect(mapMin, mapMax, true);


            // 输入未旋转的局部屏幕坐标，旋转后按地图形状裁剪并画线（可指定颜色/线宽）
            auto drawGridLine = [&](float lx0, float lz0, float lx1, float lz1,
                                    ImU32 lineCol = 0, float lineThick = -1.0f) {
                if (lineCol == 0) lineCol = gridLineCol;
                if (lineThick < 0.0f) lineThick = std::clamp(MapRenderState::chunkGridLineWidth, 0.5f, 4.0f);
                float r0x = lx0 * c_rot - lz0 * s_rot;
                float r0y = lx0 * s_rot + lz0 * c_rot;
                float r1x = lx1 * c_rot - lz1 * s_rot;
                float r1y = lx1 * s_rot + lz1 * c_rot;
                ImVec2 p0(cx + r0x, cy + r0y);
                ImVec2 p1(cx + r1x, cy + r1y);

                if (MapRenderState::isSquareMap) {
                    draw_list->AddLine(p0, p1, lineCol, lineThick);
                    return;
                }
                // 线段与圆形地图求交：|f + t*d|^2 = r^2，取圆内参数区间
                float dx = p1.x - p0.x, dy = p1.y - p0.y;
                float fx = p0.x - cx, fy = p0.y - cy;
                float a = dx * dx + dy * dy;
                if (a < 0.0001f) return;
                float bq = 2.0f * (fx * dx + fy * dy);
                float cq = fx * fx + fy * fy - IM_MAP_R * IM_MAP_R;
                float disc = bq * bq - 4.0f * a * cq;
                if (disc < 0.0f) return;
                float sq = std::sqrt(disc);
                float t0 = std::clamp((-bq - sq) / (2.0f * a), 0.0f, 1.0f);
                float t1 = std::clamp((-bq + sq) / (2.0f * a), 0.0f, 1.0f);
                if (t0 < t1) {
                    draw_list->AddLine(ImVec2(p0.x + dx * t0, p0.y + dy * t0),
                                       ImVec2(p0.x + dx * t1, p0.y + dy * t1), lineCol, lineThick);
                }
            };

            // 纵向区块边界（世界 X = 16k，线段沿 Z 方向）
            int firstB = (int)std::floor((viewPX - coverR) / CHUNK_SIZE) * 16;
            int lastB  = (int)std::ceil ((viewPX + coverR) / CHUNK_SIZE) * 16;
            for (int b = firstB; b <= lastB; b += 16) {
                float lx = ((float)b - viewPX) * scale;
                drawGridLine(lx, -coverPx, lx, coverPx);
            }
            // 横向区块边界（世界 Z = 16k，线段沿 X 方向）
            firstB = (int)std::floor((viewPZ - coverR) / CHUNK_SIZE) * 16;
            lastB  = (int)std::ceil ((viewPZ + coverR) / CHUNK_SIZE) * 16;
            for (int b = firstB; b <= lastB; b += 16) {
                float lz = ((float)b - viewPZ) * scale;
                drawGridLine(-coverPx, lz, coverPx, lz);
            }

            // [玩家所在区块高亮] 四条网格边换色加粗，随地形一同旋转
            {
                const ImU32 chunkEdgeCol = IM_COL32(255, 205, 70, 235);

                int pcx = (int)std::floor(viewPX / CHUNK_SIZE);
                int pcz = (int)std::floor(viewPZ / CHUNK_SIZE);
                float hx0 = ((float)(pcx * 16)      - viewPX) * scale;
                float hx1 = ((float)(pcx * 16 + 16) - viewPX) * scale;
                float hz0 = ((float)(pcz * 16)      - viewPZ) * scale;
                float hz1 = ((float)(pcz * 16 + 16) - viewPZ) * scale;

                // 四条网格边换为金色加粗重绘（drawGridLine 内部已处理圆形/方形裁剪）
                drawGridLine(hx0, hz0, hx1, hz0, chunkEdgeCol, 1.6f);
                drawGridLine(hx1, hz0, hx1, hz1, chunkEdgeCol, 1.6f);
                drawGridLine(hx1, hz1, hx0, hz1, chunkEdgeCol, 1.6f);
                drawGridLine(hx0, hz1, hx0, hz0, chunkEdgeCol, 1.6f);
            }

            if (MapRenderState::isSquareMap) draw_list->PopClipRect();
        }

        // [无规则区块历史与通用主干道] 小地图叠加层
        AnarchyManager::RenderMiniMapOverlays(draw_list, cx, cy, scale, c_rot, s_rot, viewPX, viewPZ, ZOOM_RADIUS, MapRenderState::isSquareMap, mapMin, mapMax, MapRenderState::currentDimensionId);

        // [地图涂鸦与标注系统] 小地图叠加层
        if (MapRenderState::showDrawingsOnMinimap) {
            DrawingManager::RenderMinimapDrawings(draw_list, cx, cy, scale, c_rot, s_rot, viewPX, viewPZ, ZOOM_RADIUS, MapRenderState::isSquareMap, mapMin, mapMax, MapRenderState::currentDimensionId);
        }

        // [特殊辅助网格与边界覆盖层] 小地图叠加层
        SpecialGridManager::RenderMinimapOverlays(draw_list, ImVec2(cx, cy), IM_MAP_R, scale, mapRotateRad, viewPX, viewPZ, MapRenderState::isSquareMap, mapMin, mapMax, MapRenderState::currentDimensionId);

        // [小地图雷达] 开启或按住Tab时绘制周围实体头像与标记
        if (MapRenderState::showRadar || g_tabHeld) {
            EntityIconManager::ClearPlayerHeadTexturesIfRequested();
            static std::vector<RadarEntity> s_cachedEntities;
            static std::string s_cachedLocalPlayerUuid;
            static uint64_t s_cachedMinimapGeneration = 0;
            RefreshRadarEntitySnapshot(s_cachedEntities, s_cachedLocalPlayerUuid, s_cachedMinimapGeneration);

            for (size_t eIdx = 0; eIdx < s_cachedEntities.size(); ++eIdx) {
                const auto& ent = MapRenderState::reverseEntityRadar
                    ? s_cachedEntities[s_cachedEntities.size() - 1 - eIdx]
                    : s_cachedEntities[eIdx];
                if (ent.type == 0 && !s_cachedLocalPlayerUuid.empty() && ent.uuid == s_cachedLocalPlayerUuid) {
                    continue;
                }
                bool isItemFrame = (ent.typeName.find("item_frame") != std::string::npos);
                if (isItemFrame && !MapRenderState::radarItemFrames) continue;
                if (!isItemFrame) {
                    if (ent.type == 0 && !MapRenderState::radarShowPlayers) continue;
                    if (ent.type == 1 && !MapRenderState::radarShowHostile) continue;
                    if (ent.type == 2 && !MapRenderState::radarShowFriendly) continue;
                    if (ent.type == 3 && !MapRenderState::radarShowItems) continue;
                }

                // [P4] 通配符包含/排除规则高级过滤 + 自定义实体雷达类别匹配
                if (!RadarUtils::PassesRadarFilter(ent.typeName, ent.nameTag, MapRenderState::radarFilterInclude, MapRenderState::radarFilterExclude)) {
                    continue;
                }
                const auto* customCat = RadarUtils::FindCustomRadarCategory(ent.typeName, ent.nameTag);
                if (customCat && !customCat->enabled) {
                    continue;
                }

                float localPlayerY = (g_playerY > -9000.0f) ? g_playerY : 64.0f;
                float dy = ent.y - localPlayerY;

                // 垂直高度限制过滤 (超出高度限制的实体不显示)
                if (MapRenderState::entityHeightLimit > 0 && std::abs(dy) > (float)MapRenderState::entityHeightLimit) {
                    continue;
                }

                // 以"视图有效中心"为基准定位, 窗口被钳制时实体位置仍地理精确
                float edx = ent.x - viewPX;
                float edz = ent.z - viewPZ;
                
                // 应用相对雷达坐标的矩阵旋转
                float rotDx = edx * c_rot - edz * s_rot;
                float rotDz = edx * s_rot + edz * c_rot;
                
                float ex = cx + rotDx * scale;
                float ez = cy + rotDz * scale;

                float hs = 6.0f * (IM_MAP_R / 135.0f);
                if (ent.type == 0) hs *= 1.3f;
                if (g_tabHeld) hs *= 2.0f;

                bool inBounds = false;
                if (MapRenderState::isSquareMap) {
                    inBounds = (std::abs(rotDx * scale) <= IM_MAP_R && std::abs(rotDz * scale) <= IM_MAP_R);
                } else {
                    float distSq = (ex - cx) * (ex - cx) + (ez - cy) * (ez - cy);
                    inBounds = (distSq <= IM_MAP_R * IM_MAP_R);
                }

                bool isOverFrame = false;
                float dirX = 0.0f, dirZ = 0.0f;

                if (!inBounds) {
                    // [P4] 雷达越界吸附边框: 0=关闭, 1=全部实体, 2=仅敌对生物, 3=仅其他玩家, 4=仅按住Tab时
                    bool canClamp = false;
                    if (MapRenderState::radarOverFrameMode == 1) {
                        canClamp = true;
                    } else if (MapRenderState::radarOverFrameMode == 2) {
                        canClamp = (ent.type == 1);
                    } else if (MapRenderState::radarOverFrameMode == 3) {
                        canClamp = (ent.type == 0);
                    } else if (MapRenderState::radarOverFrameMode == 4) {
                        canClamp = g_tabHeld.load();
                    }

                    if (!canClamp) continue;

                    isOverFrame = true;
                    float pad = 3.5f;
                    if (MapRenderState::isSquareMap) {
                        float sqDx = rotDx * scale;
                        float sqDz = rotDz * scale;
                        float maxCoord = std::max(std::abs(sqDx), std::abs(sqDz));
                        if (maxCoord > 0.001f) {
                            float clampLimit = std::max(10.0f, IM_MAP_R - hs - pad);
                            float factor = clampLimit / maxCoord;
                            ex = cx + sqDx * factor;
                            ez = cy + sqDz * factor;
                        }
                        float dist = std::sqrt(sqDx * sqDx + sqDz * sqDz);
                        if (dist > 0.001f) {
                            dirX = sqDx / dist;
                            dirZ = sqDz / dist;
                        } else {
                            dirZ = -1.0f;
                        }
                    } else {
                        float offX = ex - cx;
                        float offZ = ez - cy;
                        float dist = std::sqrt(offX * offX + offZ * offZ);
                        if (dist > 0.001f) {
                            dirX = offX / dist;
                            dirZ = offZ / dist;
                            float clampR = std::max(10.0f, IM_MAP_R - hs - pad);
                            ex = cx + dirX * clampR;
                            ez = cy + dirZ * clampR;
                        } else {
                            dirZ = -1.0f;
                        }
                    }
                }

                ID3D11ShaderResourceView* texSRV = nullptr;
                if (!customCat || customCat->showIcon) {
                    if (ent.type == 0 && g_pd3dDevice) {
                        texSRV = EntityIconManager::GetOrCreatePlayerHeadTexture(g_pd3dDevice, ent.uuid);
                    } else if (ent.type != 3 && g_pd3dDevice) {
                        texSRV = EntityIconManager::GetEntityHeadTexture(g_pd3dDevice, ent.typeName, ent.nameTag);
                    }
                }

                // [P4] 显示实体深度：根据可配置的起始高度差淡化暗化
                float depthFactor = 1.0f;
                if (MapRenderState::entityDepth && dy < -MapRenderState::radarDepthFadeStart) {
                    float depthDiff = dy + MapRenderState::radarDepthFadeStart;
                    depthFactor = std::clamp(1.0f + (depthDiff / 30.0f) * 0.45f, 0.45f, 1.0f);
                }

                // [P4] 已驯服生物专属荧光绿光环高亮
                bool isTamedHighlighted = (ent.isTamed && MapRenderState::radarHighlightTamed);
                if (isTamedHighlighted) {
                    draw_list->AddRect(ImVec2(ex - hs - 2.0f, ez - hs - 2.0f), ImVec2(ex + hs + 2.0f, ez + hs + 2.0f), IM_COL32(50, 255, 100, 180), 2.5f, 0, 2.0f);
                    draw_list->AddRect(ImVec2(ex - hs - 1.0f, ez - hs - 1.0f), ImVec2(ex + hs + 1.0f, ez + hs + 1.0f), IM_COL32(110, 255, 150, 240), 1.5f, 0, 1.2f);
                }

                if (texSRV) {
                    ImU32 tintCol = IM_COL32((int)(255 * depthFactor), (int)(255 * depthFactor), (int)(255 * depthFactor), 255);
                    draw_list->AddImage((ImTextureID)texSRV, ImVec2(ex - hs, ez - hs), ImVec2(ex + hs, ez + hs), ImVec2(0, 0), ImVec2(1, 1), tintCol);
                } else {
                    ImU32 col;
                    if (customCat) {
                        col = IM_COL32(
                            (int)(customCat->dotColor[0] * 255.0f * depthFactor),
                            (int)(customCat->dotColor[1] * 255.0f * depthFactor),
                            (int)(customCat->dotColor[2] * 255.0f * depthFactor),
                            (int)(std::clamp(customCat->dotColor[3], 0.0f, 1.0f) * 255.0f));
                    } else if (ent.type == 2 && !ent.isTamed) {
                        col = IM_COL32(
                            (int)(MapRenderState::untamedColor[0] * 255.0f * depthFactor),
                            (int)(MapRenderState::untamedColor[1] * 255.0f * depthFactor),
                            (int)(MapRenderState::untamedColor[2] * 255.0f * depthFactor),
                            (int)(std::clamp(MapRenderState::untamedColor[3], 0.0f, 1.0f) * 255.0f));
                    } else if (ent.type == 0) col = IM_COL32((int)(255 * depthFactor), (int)(255 * depthFactor), (int)(255 * depthFactor), 255);
                    else if (ent.type == 1) col = IM_COL32((int)(255 * depthFactor), (int)(50 * depthFactor), (int)(50 * depthFactor), 255);
                    else if (ent.type == 2) col = IM_COL32((int)(50 * depthFactor), (int)(255 * depthFactor), (int)(50 * depthFactor), 255);
                    else col = IM_COL32((int)(255 * depthFactor), (int)(255 * depthFactor), (int)(50 * depthFactor), 255);
                    float dotR = (ent.type == 0) ? 3.0f : 2.0f;
                    if (g_tabHeld) dotR *= 2.0f;
                    draw_list->AddRectFilled(ImVec2(ex - dotR, ez - dotR), ImVec2(ex + dotR, ez + dotR), col);
                    hs = dotR;
                    if (MapRenderState::entityIconNameFallback && (!customCat || customCat->showName)) {
                        std::string fallbackName = !ent.nameTag.empty() ? ent.nameTag : ent.typeName;
                        size_t colonPos = fallbackName.find(':');
                        if (colonPos != std::string::npos) fallbackName = fallbackName.substr(colonPos + 1);
                        if (!fallbackName.empty()) {
                            float fbFontSz = std::clamp(fontSize * 0.65f, 8.0f * MapRenderState::globalUIScale, 14.0f * MapRenderState::globalUIScale);
                            ImVec2 fbSz = font->CalcTextSizeA(fbFontSz, FLT_MAX, 0.0f, fallbackName.c_str());
                            draw_list->AddText(font, fbFontSz, ImVec2(ex - fbSz.x * 0.5f + 1.0f, ez + dotR + 2.0f), IM_COL32(0, 0, 0, 210), fallbackName.c_str());
                            draw_list->AddText(font, fbFontSz, ImVec2(ex - fbSz.x * 0.5f, ez + dotR + 1.0f), IM_COL32(255, 255, 255, 235), fallbackName.c_str());
                        }
                    }
                }

                if (isOverFrame) {
                    // [P4] 越界吸附边框外指指示箭头（类似 FPS 雷达）
                    float perpX = -dirZ;
                    float perpZ = dirX;
                    float arrowDist = hs + 1.0f;
                    ImVec2 pTip(ex + dirX * (arrowDist + 4.5f), ez + dirZ * (arrowDist + 4.5f));
                    ImVec2 pL(ex + dirX * arrowDist + perpX * 3.5f, ez + dirZ * arrowDist + perpZ * 3.5f);
                    ImVec2 pR(ex + dirX * arrowDist - perpX * 3.5f, ez + dirZ * arrowDist - perpZ * 3.5f);

                    ImU32 arrowCol = IM_COL32(255, 255, 255, 255);
                    if (ent.type == 1) arrowCol = IM_COL32(255, 60, 60, 255);
                    else if (ent.type == 2) arrowCol = IM_COL32(80, 255, 100, 255);
                    else if (ent.type == 3) arrowCol = IM_COL32(255, 220, 50, 255);
                    else if (ent.type == 0) arrowCol = IM_COL32(100, 200, 255, 255);

                    draw_list->AddTriangle(pTip, pL, pR, IM_COL32(0, 0, 0, 220), 1.5f);
                    draw_list->AddTriangleFilled(pTip, pL, pR, arrowCol);
                } else {
                    // 正常在视野内的实体：高低差指示箭头 (▲ / ▼)
                    if (MapRenderState::radarHeightIndicators) {
                        if (dy > 2.5f) {
                            // 实体在玩家上方 -> 向上箭头 ▲
                            float arrowTop = ez - hs - 2.0f;
                            ImVec2 p0(ex, arrowTop - 4.5f);
                            ImVec2 p1(ex - 3.5f, arrowTop);
                            ImVec2 p2(ex + 3.5f, arrowTop);
                            draw_list->AddTriangle(p0, p1, p2, IM_COL32(0, 0, 0, 240), 1.5f);
                            draw_list->AddTriangleFilled(p0, p1, p2, IM_COL32(255, 255, 255, 250));
                        } else if (dy < -2.5f) {
                            // 实体在玩家下方 -> 向下箭头 ▼
                            float arrowBottom = ez + hs + 2.0f;
                            ImVec2 p0(ex, arrowBottom + 4.5f);
                            ImVec2 p1(ex - 3.5f, arrowBottom);
                            ImVec2 p2(ex + 3.5f, arrowBottom);
                            draw_list->AddTriangle(p0, p1, p2, IM_COL32(0, 0, 0, 240), 1.5f);
                            draw_list->AddTriangleFilled(p0, p1, p2, IM_COL32(255, 255, 255, 250));
                        }
                    }

                    // 命名牌实体始终显示名称（按住 Tab 放大小地图生物头像时，未命名生物不显示名称，仅命名牌生物显示）
                    bool showThisName = !ent.nameTag.empty() && (MapRenderState::alwaysShowNametags || g_tabHeld) && (!customCat || customCat->showName);
                    if (showThisName) {
                        std::string displayName = ent.nameTag;
                        ImU32 nameCol = IM_COL32(255, 255, 255, 235);
                        if (isTamedHighlighted) {
                            displayName = "\xE2\x99\xA5 " + displayName; // ♥ 绿色爱心前缀
                            nameCol = IM_COL32(110, 255, 140, 255);       // 专属荧光绿文字高亮
                        }
                        float tagFontSize = std::clamp(fontSize * 0.72f, 9.0f * MapRenderState::globalUIScale, 16.0f * MapRenderState::globalUIScale);
                        ImVec2 nameSz = font->CalcTextSizeA(tagFontSize, FLT_MAX, 0.0f, displayName.c_str());
                        float tagY = ez + hs + ((dy < -2.5f && MapRenderState::radarHeightIndicators) ? 7.0f * MapRenderState::globalUIScale : 2.0f * MapRenderState::globalUIScale);
                        ImVec2 tagPos(ex - nameSz.x * 0.5f, tagY);
                        draw_list->AddText(font, tagFontSize, ImVec2(tagPos.x + 1.0f, tagPos.y + 1.0f), IM_COL32(0, 0, 0, 220), displayName.c_str(), NULL, 0.0f, NULL);
                        draw_list->AddText(font, tagFontSize, tagPos, nameCol, displayName.c_str(), NULL, 0.0f, NULL);
                    }
                }
            }
        }

        // [Task 2] 小地图路径点显示开关：关闭时不绘制路径点
        if (MapRenderState::showWaypointsOnMinimap) {
            std::lock_guard<std::mutex> lock(WaypointManager::g_wpMutex);

            struct MiniMapWpItem {
                const Waypoint* wp = nullptr;
                ImVec2 pos;
                bool inMap = false;
                std::string distStr;
                std::string displayName;
                float physicalDist = 0.0f;
                bool isPinned = false;
                bool isTemp = false;
                bool showLabel = true;
                int clusterCount = 1;
                WaypointLabelAABB labelBox;
            };

            static std::vector<MiniMapWpItem> s_miniMapItems;
            s_miniMapItems.clear();
            auto& items = s_miniMapItems;
            items.reserve(WaypointManager::g_waypoints.size());

            for (const auto& wp : WaypointManager::g_waypoints) {
                if (!wp.enabled) continue;
                bool isCrossDim = false;
                float effX = (float)wp.x;
                float effY = (float)wp.y;
                float effZ = (float)wp.z;
                std::string displayName = wp.name;

                if (wp.dimId == MapRenderState::currentDimensionId) {
                    // [主世界地表与洞穴层级隔离]
                    if (MapRenderState::currentDimensionId == 0) {
                        bool wpInCave = IsOverworldWaypointInCave(wp);
                        if (MapRenderState::g_caveModeActive && !wpInCave) continue;
                        if (!MapRenderState::g_caveModeActive && wpInCave) continue;
                    }
                } else if (MapRenderState::currentDimensionId == 1 && wp.dimId == 0 && MapRenderState::preferOverworldWaypoints) {
                    isCrossDim = true;
                    effX = (float)wp.x / 8.0f;
                    effZ = (float)wp.z / 8.0f;
                    displayName = wp.name + " " + LanguageManager::GetText("WP_TAG_OVERWORLD");
                } else {
                    continue;
                }
                std::string wpSet = wp.set.empty() ? "gui.chiyan_default" : wp.set;
                if (MapRenderState::onlyShowCurrentWaypointSet && wpSet != WaypointManager::GetCurrentWaypointSet()) continue;
                
                // 以"视图有效中心"为基准定位, 窗口被钳制时路径点位置仍地理精确
                float wDx = effX - viewPX;
                float wDz = effZ - viewPZ;
                float physicalDist = std::sqrt(wDx * wDx + wDz * wDz);
                if (physicalDist < 0.001f) physicalDist = 0.001f;

                float rotDx = wDx * c_rot - wDz * s_rot;
                float rotDz = wDx * s_rot + wDz * c_rot;

                float ex = cx + rotDx * scale;
                float ez = cy + rotDz * scale;
                
                bool inMap = false;
                float edgeX = cx, edgeZ = cy;

                if (MapRenderState::isSquareMap) {
                    if (std::abs(rotDx * scale) <= IM_MAP_R && std::abs(rotDz * scale) <= IM_MAP_R) {
                        inMap = true;
                    } else {
                        float maxDist = std::max(std::abs(rotDx), std::abs(rotDz));
                        edgeX = cx + (rotDx / maxDist) * IM_MAP_R;
                        edgeZ = cy + (rotDz / maxDist) * IM_MAP_R;
                    }
                } else {
                    if (physicalDist <= ZOOM_RADIUS) {
                        inMap = true;
                    } else {
                        edgeX = cx + (rotDx / physicalDist) * IM_MAP_R;
                        edgeZ = cy + (rotDz / physicalDist) * IM_MAP_R;
                    }
                }

                std::string distStr = "";
                if (MapRenderState::showWaypointDistance) {
                    float dy = effY - g_playerY;
                    float d3d = std::sqrt(wDx * wDx + dy * dy + wDz * wDz);
                    char distBuf[32];
                    if (d3d >= 1000.0f) {
                        snprintf(distBuf, sizeof(distBuf), "%.1fkm", d3d / 1000.0f);
                    } else {
                        snprintf(distBuf, sizeof(distBuf), "%dm", (int)std::round(d3d));
                    }
                    distStr = distBuf;
                }

                MiniMapWpItem item;
                item.wp = &wp;
                item.inMap = inMap;
                item.pos = inMap ? ImVec2(ex, ez) : ImVec2(edgeX, edgeZ);
                item.distStr = distStr;
                item.displayName = displayName;
                item.physicalDist = physicalDist;
                item.isPinned = wp.pinned;
                item.isTemp = wp.isTemporary;
                if (inMap) {
                    item.labelBox = CalcWaypointLabelAABB(item.pos, displayName, 8.0f, MapRenderState::globalUIScale, distStr);
                }
                items.push_back(std::move(item));
            }

            // 针对在小地图视野内的点进行防重叠 / 近邻聚合处理
            if (MapRenderState::declutterWaypointLabels) {
                // 近距离轻量聚合
                float clusterThreshSq = (8.0f * MapRenderState::globalUIScale) * (8.0f * MapRenderState::globalUIScale);
                static std::vector<uint8_t> s_merged;
                s_merged.assign(items.size(), 0);
                auto& merged = s_merged;
                for (size_t i = 0; i < items.size(); ++i) {
                    if (!items[i].inMap || merged[i]) continue;
                    for (size_t j = i + 1; j < items.size(); ++j) {
                        if (!items[j].inMap || merged[j]) continue;
                        float cdx = items[i].pos.x - items[j].pos.x;
                        float cdy = items[i].pos.y - items[j].pos.y;
                        if ((cdx * cdx + cdy * cdy) <= clusterThreshSq) {
                            items[i].clusterCount++;
                            if (items[j].isPinned) items[i].isPinned = true;
                            merged[j] = true;
                        }
                    }
                }

                // 排序优先级 (置顶 > 临时 > 距离玩家近)
                std::vector<size_t> order;
                for (size_t i = 0; i < items.size(); ++i) {
                    if (!merged[i]) order.push_back(i);
                }
                std::stable_sort(order.begin(), order.end(), [&](size_t aIdx, size_t bIdx) {
                    const auto& a = items[aIdx];
                    const auto& b = items[bIdx];
                    if (a.isPinned != b.isPinned) return a.isPinned > b.isPinned;
                    if (a.isTemp != b.isTemp) return a.isTemp > b.isTemp;
                    return a.physicalDist < b.physicalDist;
                });

                std::vector<WaypointLabelAABB> occupiedBoxes;
                for (size_t idx : order) {
                    auto& it = items[idx];
                    if (!it.inMap) continue;
                    if (it.isPinned) {
                        it.showLabel = true;
                        occupiedBoxes.push_back(it.labelBox);
                    } else {
                        bool collided = false;
                        for (const auto& occ : occupiedBoxes) {
                            if (CheckLabelAABBOverlap(it.labelBox, occ)) {
                                collided = true;
                                break;
                            }
                        }
                        if (collided) {
                            it.showLabel = false;
                        } else {
                            it.showLabel = true;
                            occupiedBoxes.push_back(it.labelBox);
                        }
                    }
                }

                // 渲染已排序/聚合项
                for (size_t idx : order) {
                    const auto& it = items[idx];
                    const auto& wp = *it.wp;
                    if (it.inMap) {
                        DrawWaypointIcon(draw_list, it.pos, mce::Color(wp.r, wp.g, wp.b, 1.0f), it.displayName, false, 1.0f, wp.isTemporary, wp.enabled, it.distStr, it.showLabel, it.clusterCount);
                    } else {
                        DrawWaypointIcon(draw_list, it.pos, mce::Color(wp.r, wp.g, wp.b, 1.0f), "", true, 1.0f, wp.isTemporary, wp.enabled);
                    }
                }
            } else {
                for (const auto& it : items) {
                    const auto& wp = *it.wp;
                    if (it.inMap) {
                        DrawWaypointIcon(draw_list, it.pos, mce::Color(wp.r, wp.g, wp.b, 1.0f), it.displayName, false, 1.0f, wp.isTemporary, wp.enabled, it.distStr);
                    } else {
                        DrawWaypointIcon(draw_list, it.pos, mce::Color(wp.r, wp.g, wp.b, 1.0f), "", true, 1.0f, wp.isTemporary, wp.enabled);
                    }
                }
            }
        }

        // 小地图死亡点显示 (红叉 ❌，超出视野钳制在边框上指向死亡点)
        // 与路径点共用"小地图显示标记"开关：关闭时路径点与死亡点均不绘制
        if (MapRenderState::showWaypointsOnMinimap) {
            std::lock_guard<std::mutex> lock(DeathPointManager::g_deathMutex);
            for (const auto& dp : DeathPointManager::g_deathPoints) {
                if (dp.dimensionId != MapRenderState::currentDimensionId) continue;
                
                float wDx = (float)dp.x + 0.5f - viewPX;
                float wDz = (float)dp.z + 0.5f - viewPZ;
                float physicalDist = std::sqrt(wDx * wDx + wDz * wDz);
                if (physicalDist < 0.001f) physicalDist = 0.001f;

                float rotDx = wDx * c_rot - wDz * s_rot;
                float rotDz = wDx * s_rot + wDz * c_rot;

                float ex = cx + rotDx * scale;
                float ez = cy + rotDz * scale;
                
                bool inMap = false;
                float edgeX = cx, edgeZ = cy;

                if (MapRenderState::isSquareMap) {
                    if (std::abs(rotDx * scale) <= IM_MAP_R && std::abs(rotDz * scale) <= IM_MAP_R) {
                        inMap = true;
                    } else {
                        float maxDist = std::max(std::abs(rotDx), std::abs(rotDz));
                        edgeX = cx + (rotDx / maxDist) * IM_MAP_R;
                        edgeZ = cy + (rotDz / maxDist) * IM_MAP_R;
                    }
                } else {
                    if (physicalDist <= ZOOM_RADIUS) {
                        inMap = true;
                    } else {
                        edgeX = cx + (rotDx / physicalDist) * IM_MAP_R;
                        edgeZ = cy + (rotDz / physicalDist) * IM_MAP_R;
                    }
                }

                if (inMap) {
                    DrawDeathPointIcon(draw_list, ImVec2(ex, ez), LanguageManager::GetText("DEATH_POINT_WP_PREFIX"), false);
                } else {
                    DrawDeathPointIcon(draw_list, ImVec2(edgeX, edgeZ), "", true);
                }
            }
        }

        if (MapRenderState::compassOverWaypoints) {
            drawMinimapCompass();
        }

        // 绘制玩家朝向指示器。如果地图旋转开启，指示器永远朝上 (角度 0)。
        // 位置按玩家真实坐标相对"视图有效中心"换算: 正常情况两者重合 (箭头居中),
        // 跑图脱离扫描数据范围时 (窗口被钳制), 箭头沿行进方向滑向地图边缘并钉在边内。
        float yawRad = shouldRotate ? 0.0f : (playerYaw + 180.0f) * (3.14159265f / 180.0f);
        float cosY = std::cos(yawRad);
        float sinY = std::sin(yawRad);
        float pOffX = (pX - viewPX) * scale;
        float pOffZ = (pZ - viewPZ) * scale;
        float pRotX = pOffX * c_rot - pOffZ * s_rot;
        float pRotY = pOffX * s_rot + pOffZ * c_rot;
        float pDist = std::sqrt(pRotX * pRotX + pRotY * pRotY);
        float pMaxDist = IM_MAP_R - 14.0f;
        if (pDist > pMaxDist) {
            float k = pMaxDist / pDist;
            pRotX *= k;
            pRotY *= k;
        }
        float ax = cx + pRotX;
        float ay = cy + pRotY;
        auto rotate = [&](float x, float y) -> ImVec2 { return ImVec2(ax + (x * cosY - y * sinY), ay + (x * sinY + y * cosY)); };

        // [玩家足迹追踪] 小地图渲染足迹点
        if (MapRenderState::showFootsteps) {
            std::lock_guard<std::mutex> lock(MapRenderState::g_footstepsMutex);
            static auto s_startEpoch = std::chrono::steady_clock::now();
            float curTime = std::chrono::duration<float>(std::chrono::steady_clock::now() - s_startEpoch).count();
            size_t count = MapRenderState::g_footsteps.size();
            for (size_t i = 0; i < count; ++i) {
                const auto& step = MapRenderState::g_footsteps[i];
                if (step.dimId != MapRenderState::currentDimensionId) continue;
                float age = curTime - step.timestamp;
                if (age > 600.0f) continue;

                float fOffX = (step.x - viewPX) * scale;
                float fOffZ = (step.z - viewPZ) * scale;
                float fRotX = fOffX * c_rot - fOffZ * s_rot;
                float fRotY = fOffX * s_rot + fOffZ * c_rot;
                float fDist = std::sqrt(fRotX * fRotX + fRotY * fRotY);
                if (fDist > IM_MAP_R - 5.0f) continue;

                float fx = cx + fRotX;
                float fy = cy + fRotY;
                float progress = (float)(i + 1) / (float)(count + 1);
                float alpha = std::clamp(progress * 0.80f, 0.18f, 0.80f);
                if (age > 300.0f) alpha *= (1.0f - (age - 300.0f) / 300.0f);

                float r = std::clamp(2.0f * MapRenderState::globalUIScale, 1.2f, 3.2f);
                draw_list->AddCircleFilled(ImVec2(fx, fy), r + 0.6f, IM_COL32(0, 0, 0, (int)(150 * alpha)));
                draw_list->AddCircleFilled(ImVec2(fx, fy), r, IM_COL32(255, 235, 120, (int)(230 * alpha)));
            }
        }

        DrawPlayerMarker(draw_list, cx, cy, rotate);
    }

    inline void UpdateRegionTexture(uint64_t hash, int& texCount, int maxTex = 8) {
        if (!g_pd3dDevice || !g_pd3dDeviceContext) return;
        
        bool isKnown = (g_regionTextures.find(hash) != g_regionTextures.end());
        if ((!isKnown || g_regionTextures[hash] == nullptr) && texCount >= maxTex) return;

        // 内存对齐以支持极速 64 位空域探测
        alignas(8) static uint8_t tempBuffer[256 * 256 * 4];
        std::memset(tempBuffer, 0, sizeof(tempBuffer));
        if (MapCacheManager::FetchRegionTextureData(hash, tempBuffer, !isKnown)) {
            
            // 透明区块免疫技术：如果这片区域完全没探索过，彻底免渲染
            bool isEmpty = true;
            uint64_t* ptr64 = (uint64_t*)tempBuffer;
            for (int i = 0; i < (256 * 256 * 4) / 8; ++i) {
                if (ptr64[i] != 0) { isEmpty = false; break; }
            }

            // 若原本未知，或原本是空贴图但现在有了数据
            if (!isKnown || (isKnown && g_regionTextures[hash] == nullptr && !isEmpty)) {
                if (isEmpty) {
                    // 标记为空贴图，不占用显存，极大幅度缩减绘制调用数量
                    g_regionTextures[hash] = nullptr;
                    g_regionSRVs[hash] = nullptr;
                } else {
                    texCount++;
                    D3D11_TEXTURE2D_DESC desc = {};
                    desc.Width = 256; desc.Height = 256;
                    desc.MipLevels = 1; desc.ArraySize = 1;
                    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
                    desc.SampleDesc.Count = 1; desc.Usage = D3D11_USAGE_DEFAULT;
                    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
                    
                    D3D11_SUBRESOURCE_DATA initData = {};
                    initData.pSysMem = tempBuffer;
                    initData.SysMemPitch = 256 * 4;
                    
                    ID3D11Texture2D* tex = nullptr;
                    ID3D11ShaderResourceView* srv = nullptr;
                    
                    if (SUCCEEDED(g_pd3dDevice->CreateTexture2D(&desc, &initData, &tex))) {
                        g_pd3dDevice->CreateShaderResourceView(tex, NULL, &srv);
                        g_regionTextures[hash] = tex;
                        g_regionSRVs[hash] = srv;
                    }
                }
            } else if (g_regionTextures[hash] != nullptr && !isEmpty) {
                texCount++;
                g_pd3dDeviceContext->UpdateSubresource(g_regionTextures[hash], 0, NULL, tempBuffer, 256 * 4, 0);
            }
        }
    }

    // 四叉树多级金字塔：构建或更新 Level 1 与 Level 2 合并纹理
    inline void UpdateBranchTexture(uint64_t branchHash, int& texCount, int maxTex = 4) {
        if (!g_pd3dDevice || !g_pd3dDeviceContext) return;

        bool isKnown = (g_branchTextures.find(branchHash) != g_branchTextures.end());
        if (isKnown && !MapCacheManager::IsBranchPyramidDirty(branchHash)) {
            return;
        }
        if ((!isKnown || g_branchTextures[branchHash] == nullptr) && texCount >= maxTex) return;

        alignas(8) static uint8_t tempBranchBuffer[256 * 256 * 4];
        std::memset(tempBranchBuffer, 0, sizeof(tempBranchBuffer));
        if (MapCacheManager::FetchBranchPyramidTextureData(branchHash, tempBranchBuffer, !isKnown)) {
            bool isEmpty = true;
            uint64_t* ptr64 = (uint64_t*)tempBranchBuffer;
            for (int i = 0; i < (256 * 256 * 4) / 8; ++i) {
                if (ptr64[i] != 0) { isEmpty = false; break; }
            }

            if (!isKnown || (isKnown && g_branchTextures[branchHash] == nullptr && !isEmpty)) {
                if (isEmpty) {
                    g_branchTextures[branchHash] = nullptr;
                    g_branchSRVs[branchHash] = nullptr;
                } else {
                    texCount++;
                    D3D11_TEXTURE2D_DESC desc = {};
                    desc.Width = 256; desc.Height = 256;
                    desc.MipLevels = 1; desc.ArraySize = 1;
                    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
                    desc.SampleDesc.Count = 1; desc.Usage = D3D11_USAGE_DEFAULT;
                    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

                    D3D11_SUBRESOURCE_DATA initData = {};
                    initData.pSysMem = tempBranchBuffer;
                    initData.SysMemPitch = 256 * 4;

                    ID3D11Texture2D* tex = nullptr;
                    ID3D11ShaderResourceView* srv = nullptr;
                    if (SUCCEEDED(g_pd3dDevice->CreateTexture2D(&desc, &initData, &tex))) {
                        g_pd3dDevice->CreateShaderResourceView(tex, NULL, &srv);
                        g_branchTextures[branchHash] = tex;
                        g_branchSRVs[branchHash] = srv;
                    }
                }
            } else if (g_branchTextures[branchHash] != nullptr && !isEmpty) {
                texCount++;
                g_pd3dDeviceContext->UpdateSubresource(g_branchTextures[branchHash], 0, NULL, tempBranchBuffer, 256 * 4, 0);
            }
        }
    }

    // ==========================================
    // 提取公共重命名模态弹窗组件
    // ==========================================
    // ==========================================
    // [调整小地图布局] 面板 (切换到小地图游戏画面中渲染)
    // ==========================================
    inline void RenderMiniMapPosSettings() {
        static float origX = 0.0f;
        static float origY = 0.0f;
        static float origScale = 1.0f;
        static float origZoomRadius = 50.0f;
        static bool initialized = false;

        if (!MapRenderState::showMiniMapPosSettings) {
            if (initialized) {
                // 窗口异常关闭时的状态还原
                MapRenderState::miniMapOffsetX = origX;
                MapRenderState::miniMapOffsetY = origY;
                MapRenderState::miniMapScale = origScale;
                MapRenderState::miniMapZoomRadius = origZoomRadius;
                initialized = false;
            }
            return;
        }

        if (!initialized) {
            origX = MapRenderState::miniMapOffsetX;
            origY = MapRenderState::miniMapOffsetY;
            origScale = MapRenderState::miniMapScale;
            origZoomRadius = MapRenderState::miniMapZoomRadius;
            initialized = true;
        }

        // 窗口正居中显示
        float curScale = std::clamp(MapRenderState::globalUIScale, 0.25f, 4.0f);
        float displayX = ImGui::GetIO().DisplaySize.x;
        float displayY = ImGui::GetIO().DisplaySize.y;
        ImGui::SetNextWindowPos(ImVec2(displayX * 0.5f, displayY * 0.5f), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(ImVec2(480.0f * curScale, 0), ImGuiCond_Appearing);

        // Lamium 风格统一直角暗绿配色
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
        ImGui::PushStyleColor(ImGuiCol_WindowBg,        ImVec4(0.086f, 0.102f, 0.110f, 0.92f));
        ImGui::PushStyleColor(ImGuiCol_TitleBg,         ImVec4(0.110f, 0.125f, 0.133f, 0.96f));
        ImGui::PushStyleColor(ImGuiCol_TitleBgActive,   ImVec4(0.110f, 0.125f, 0.133f, 0.98f));
        ImGui::PushStyleColor(ImGuiCol_Border,          ImVec4(0.373f, 0.400f, 0.424f, 0.86f));
        ImGui::PushStyleColor(ImGuiCol_FrameBg,         ImVec4(0.047f, 0.059f, 0.067f, 0.92f));
        ImGui::PushStyleColor(ImGuiCol_FrameBgHovered,  ImVec4(0.110f, 0.133f, 0.141f, 0.95f));
        ImGui::PushStyleColor(ImGuiCol_Button,          ImVec4(0.165f, 0.180f, 0.196f, 0.92f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered,   ImVec4(0.227f, 0.259f, 0.275f, 0.96f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive,    ImVec4(0.133f, 0.204f, 0.149f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_SliderGrab,      ImVec4(0.345f, 0.769f, 0.322f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_SliderGrabActive,ImVec4(0.400f, 0.831f, 0.337f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_Separator,       ImVec4(0.227f, 0.251f, 0.267f, 0.85f));

        if (ImGui::Begin(LanguageManager::GetText("EDIT_MINIMAP_POS"), &MapRenderState::showMiniMapPosSettings, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize)) {
            
            float availWidth = ImGui::GetContentRegionAvail().x;
            float btnSize = ImGui::GetFrameHeight();
            float inputWidth = 55.0f * curScale;
            float spacing = ImGui::GetStyle().ItemSpacing.x;
            float labelWidth = std::max({
                ImGui::CalcTextSize(LanguageManager::GetText("X_OFFSET")).x,
                ImGui::CalcTextSize(LanguageManager::GetText("MINIMAP_SCALE")).x,
                ImGui::CalcTextSize(LanguageManager::GetText("MINIMAP_ZOOM_RADIUS")).x
            });
            float sliderWidth = availWidth - labelWidth - (btnSize * 3.0f) - inputWidth - (spacing * 5.0f) - 15.0f * curScale;

            float IM_MAP_R = std::floor(135.0f * MapRenderState::miniMapScale);
            float IM_MAP_MARGIN = 20.0f;
            // 动态计算绝对边界范围（拉满可直达屏幕底部，文本不足时会自动移至小地图上方）
            float minOffsetX = 2.0f * (IM_MAP_MARGIN + IM_MAP_R) - displayX;
            float maxOffsetX = 0.0f;
            float minOffsetY = 0.0f;
            float maxOffsetY = displayY - 2.0f * (IM_MAP_MARGIN + IM_MAP_R);

            auto drawRow = [&](const char* label, const char* idSlider, const char* idSub, const char* idInput, const char* idAdd, const char* idReset, float& value, float minVal, float maxVal, float step, const char* format, float resetValue) {
                ImGui::Text("%s", label);
                ImGui::SameLine(labelWidth + 15.0f * curScale);

                ImGui::PushItemWidth(sliderWidth);
                ImGui::SliderFloat(idSlider, &value, minVal, maxVal, format);
                ImGui::PopItemWidth();

                ImGui::SameLine();
                if (ImGui::ArrowButton(idSub, ImGuiDir_Left)) value -= step;

                ImGui::SameLine();
                ImGui::PushItemWidth(inputWidth);
                ImGui::InputFloat(idInput, &value, 0.0f, 0.0f, format);
                ImGui::PopItemWidth();

                ImGui::SameLine();
                if (ImGui::ArrowButton(idAdd, ImGuiDir_Right)) value += step;

                ImGui::SameLine();
                if (ImGui::Button(idReset, ImVec2(btnSize, btnSize))) value = resetValue;
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", LanguageManager::GetText("RESET"));
            };

            drawRow(LanguageManager::GetText("X_OFFSET"), "##XSlider", "##XSub", "##XInput", "##XAdd", "\u21BA##XReset", MapRenderState::miniMapOffsetX, minOffsetX, maxOffsetX, 5.0f, "%.0f", 0.0f);
            drawRow(LanguageManager::GetText("Y_OFFSET"), "##YSlider", "##YSub", "##YInput", "##YAdd", "\u21BA##YReset", MapRenderState::miniMapOffsetY, minOffsetY, maxOffsetY, 5.0f, "%.0f", 0.0f);
            drawRow(LanguageManager::GetText("MINIMAP_SCALE"), "##ScaleSlider", "##ScaleSub", "##ScaleInput", "##ScaleAdd", "\u21BA##ScaleReset", MapRenderState::miniMapScale, 0.2f, 2.5f, 0.1f, "%.2f", 1.0f);
            float maxZoomRadius = MapRenderState::minimapDoubleMinZoom ? 400.0f : 200.0f;
            drawRow(LanguageManager::GetText("MINIMAP_ZOOM_RADIUS"), "##ZoomSlider", "##ZoomSub", "##ZoomInput", "##ZoomAdd", "\u21BA##ZoomReset", MapRenderState::miniMapZoomRadius, 10.0f, maxZoomRadius, 5.0f, "%.0f", 50.0f);

            // 输入框/箭头按钮不受 Slider 边界限制，手动夹取为安全区间防御越界
            if (MapRenderState::miniMapScale < 0.2f) MapRenderState::miniMapScale = 0.2f;
            if (MapRenderState::miniMapScale > 2.5f) MapRenderState::miniMapScale = 2.5f;
            if (MapRenderState::miniMapZoomRadius < 10.0f) MapRenderState::miniMapZoomRadius = 10.0f;
            if (MapRenderState::miniMapZoomRadius > maxZoomRadius) MapRenderState::miniMapZoomRadius = maxZoomRadius;

            if (ImGui::Checkbox(LanguageManager::GetText("MINIMAP_DOUBLE_MIN_ZOOM"), &MapRenderState::minimapDoubleMinZoom)) {
                LanguageManager::SaveConfig();
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("%s", LanguageManager::GetText("MINIMAP_DOUBLE_MIN_ZOOM_DESC"));
            }
            if (MapRenderState::minimapDoubleMinZoom) {
                ImGui::SameLine();
                ImGui::TextColored(ImVec4(0.4f, 0.85f, 0.45f, 1.0f), "%s", LanguageManager::GetText("MINIMAP_DOUBLE_MIN_ZOOM_BADGE"));
            }

            if (ImGui::Checkbox(LanguageManager::GetText("TRANSPARENT_MINIMAP_BG"), &MapRenderState::transparentMinimapBackground)) {
                LanguageManager::SaveConfig();
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("%s", LanguageManager::GetText("TRANSPARENT_MINIMAP_BG_DESC"));
            }

            ImGui::Spacing();
            ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "%s:", LanguageManager::GetText("PRESET_POSITIONS"));
            
            float pBtnW = (availWidth - spacing * 2.0f) / 3.0f;
            float current_R = std::floor(135.0f * MapRenderState::miniMapScale);
            float spanX = displayX - (IM_MAP_MARGIN + current_R) * 2.0f;
            float spanY = displayY - (IM_MAP_MARGIN + current_R) * 2.0f;

            if (ImGui::Button(LanguageManager::GetText("PRESET_TOP_LEFT"), ImVec2(pBtnW, 0))) {
                MapRenderState::miniMapOffsetX = -spanX;
                MapRenderState::miniMapOffsetY = 0.0f;
            }
            ImGui::SameLine();
            if (ImGui::Button(LanguageManager::GetText("PRESET_CENTER"), ImVec2(pBtnW, 0))) {
                MapRenderState::miniMapOffsetX = -spanX * 0.5f;
                MapRenderState::miniMapOffsetY = spanY * 0.5f;
            }
            ImGui::SameLine();
            if (ImGui::Button(LanguageManager::GetText("PRESET_TOP_RIGHT"), ImVec2(pBtnW, 0))) {
                MapRenderState::miniMapOffsetX = 0.0f;
                MapRenderState::miniMapOffsetY = 0.0f;
            }

            if (ImGui::Button(LanguageManager::GetText("PRESET_BOTTOM_LEFT"), ImVec2(pBtnW, 0))) {
                MapRenderState::miniMapOffsetX = -spanX;
                MapRenderState::miniMapOffsetY = spanY;
            }
            ImGui::SameLine();
            if (ImGui::Button(LanguageManager::GetText("DEFAULT_POS"), ImVec2(pBtnW, 0))) {
                MapRenderState::miniMapOffsetX = 0.0f;
                MapRenderState::miniMapOffsetY = 0.0f;
                MapRenderState::miniMapScale = 1.0f;
                MapRenderState::miniMapZoomRadius = 50.0f;
            }
            ImGui::SameLine();
            if (ImGui::Button(LanguageManager::GetText("PRESET_BOTTOM_RIGHT"), ImVec2(pBtnW, 0))) {
                MapRenderState::miniMapOffsetX = 0.0f;
                MapRenderState::miniMapOffsetY = spanY;
            }

            // [HUD 编辑模式快捷键] C=居中吸附, F=镜像翻转 (偏左/右时水平翻转，已在水平正中时垂直翻转)
            auto applyFlip = [&]() {
                float safeSpanX = std::max(0.0f, spanX);
                float safeSpanY = std::max(0.0f, spanY);
                float midX = -safeSpanX * 0.5f;
                if (safeSpanX > 1.0f && std::abs(MapRenderState::miniMapOffsetX - midX) > 10.0f) {
                    MapRenderState::miniMapOffsetX = std::clamp(-safeSpanX - MapRenderState::miniMapOffsetX, -safeSpanX, 0.0f);
                } else if (safeSpanY > 1.0f) {
                    MapRenderState::miniMapOffsetY = std::clamp(safeSpanY - MapRenderState::miniMapOffsetY, 0.0f, safeSpanY);
                }
            };
            if (!ImGui::GetIO().WantTextInput) {
                if (ImGui::IsKeyPressed(ImGuiKey_C, false)) {
                    MapRenderState::miniMapOffsetX = -std::max(0.0f, spanX) * 0.5f;
                }
                if (ImGui::IsKeyPressed(ImGuiKey_F, false)) {
                    applyFlip();
                }
            }

            ImGui::Spacing();
            {
                float halfW = (availWidth - spacing) * 0.5f;
                if (ImGui::Button(LanguageManager::GetText("HUD_EDIT_CENTER_C"), ImVec2(halfW, 0))) {
                    MapRenderState::miniMapOffsetX = -std::max(0.0f, spanX) * 0.5f;
                }
                ImGui::SameLine();
                if (ImGui::Button(LanguageManager::GetText("HUD_EDIT_FLIP_F"), ImVec2(halfW, 0))) {
                    applyFlip();
                }
            }
            ImGui::TextDisabled("%s", LanguageManager::GetText("MINIMAP_DRAG_HINT"));
            ImGui::TextDisabled("%s", LanguageManager::GetText("HUD_EDIT_HOTKEY_HINT"));
            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();

            float btnWidth = (availWidth - spacing) / 2.0f;
            ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0.227f, 0.455f, 0.212f, 0.88f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.282f, 0.565f, 0.263f, 0.96f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive,  ImVec4(0.184f, 0.376f, 0.173f, 1.00f));
            if (ImGui::Button(LanguageManager::GetText("SAVE_AND_EXIT"), ImVec2(btnWidth, 0))) {
                LanguageManager::SaveConfig();
                MapRenderState::showMiniMapPosSettings = false;
                MapRenderState::showBigMap = true;
                if (MapRenderState::settingsReturnOnClose) {
                    MapRenderState::ReturnToSettingsIfNeeded();
                } else {
                    MapRenderState::OpenUnifiedSettings(MapRenderState::SettingsTab::MiniMap);
                }
                initialized = false;
            }
            ImGui::PopStyleColor(3);
            ImGui::SameLine();
            if (ImGui::Button(LanguageManager::GetText("DONT_SAVE"), ImVec2(btnWidth, 0))) {
                MapRenderState::miniMapOffsetX = origX;
                MapRenderState::miniMapOffsetY = origY;
                MapRenderState::miniMapScale = origScale;
                MapRenderState::miniMapZoomRadius = origZoomRadius;
                MapRenderState::showMiniMapPosSettings = false;
                MapRenderState::showBigMap = true;
                if (MapRenderState::settingsReturnOnClose) {
                    MapRenderState::ReturnToSettingsIfNeeded();
                } else {
                    MapRenderState::OpenUnifiedSettings(MapRenderState::SettingsTab::MiniMap);
                }
                initialized = false;
            }
        }
        ImGui::End();
        ImGui::PopStyleColor(12);
        ImGui::PopStyleVar(4);
        if (!MapRenderState::showMiniMapPosSettings) {
            MapRenderState::showBigMap = true;
            if (MapRenderState::settingsReturnOnClose) {
                MapRenderState::ReturnToSettingsIfNeeded();
            } else if (!MapRenderState::showUnifiedSettings) {
                MapRenderState::OpenUnifiedSettings(MapRenderState::SettingsTab::MiniMap);
            }
        }
    }

    // [P4] 设置项搜索匹配辅助函数 (不区分大小写，支持多关键词及中英文匹配)
    inline bool MatchSettingFilter(const char* filter, std::initializer_list<const char*> keywords) {
        if (!filter || filter[0] == '\0') return true;

        std::string lowerFilter;
        for (const char* p = filter; *p; ++p) {
            lowerFilter += (char)std::tolower((unsigned char)*p);
        }
        while (!lowerFilter.empty() && (lowerFilter.front() == ' ' || lowerFilter.front() == '\t')) {
            lowerFilter.erase(lowerFilter.begin());
        }
        while (!lowerFilter.empty() && (lowerFilter.back() == ' ' || lowerFilter.back() == '\t')) {
            lowerFilter.pop_back();
        }
        if (lowerFilter.empty()) return true;

        for (const char* kw : keywords) {
            if (!kw || kw[0] == '\0') continue;
            std::string lowerKw;
            for (const char* p = kw; *p; ++p) {
                lowerKw += (char)std::tolower((unsigned char)*p);
            }
            if (lowerKw.find(lowerFilter) != std::string::npos) {
                return true;
            }
        }
        return false;
    }

    // ==========================================
    // [小地图设置] 面板 (在大地图内渲染)
    // ==========================================
    inline void RenderMiniMapSettings() {
        if (!MapRenderState::showMiniMapSettings) return;

        float curScale = std::clamp(MapRenderState::globalUIScale, 0.25f, 4.0f);
        float displayX = ImGui::GetIO().DisplaySize.x;
        float displayY = ImGui::GetIO().DisplaySize.y;
        ImGui::SetNextWindowPos(ImVec2(displayX * 0.5f, displayY * 0.5f), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSizeConstraints(ImVec2(380.0f * curScale, 100.0f * curScale), ImVec2(520.0f * curScale, displayY * 0.95f));
        ImGui::SetNextWindowSize(ImVec2(420.0f * curScale, 0), ImGuiCond_Appearing);

        ImGuiWindowFlags winFlags = ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_AlwaysAutoResize;
        if (ImGui::Begin(LanguageManager::GetText("MINIMAP_SETTINGS"), &MapRenderState::showMiniMapSettings, winFlags)) {

            static char s_miniMapSearch[64] = "";
            bool hasSearch = (s_miniMapSearch[0] != '\0');
            int matchCount = 0;

            // 搜索栏与全局重置
            {
                float availW = ImGui::GetContentRegionAvail().x;
                float resetBtnW = ImGui::CalcTextSize(LanguageManager::GetText("RESET_ALL_SETTINGS")).x + 18.0f * curScale;
                float iconBtnW = ImGui::GetFrameHeight();
                float spacing = ImGui::GetStyle().ItemSpacing.x;
                float searchW = availW - resetBtnW - spacing;
                if (hasSearch) searchW -= (iconBtnW + spacing);

                ImGui::SetNextItemWidth(std::max(searchW, 80.0f * curScale));
                InputTextWithIME("##MiniMapSearch", s_miniMapSearch, sizeof(s_miniMapSearch), LanguageManager::GetText("SEARCH_SETTINGS_HINT"));

                if (hasSearch) {
                    ImGui::SameLine();
                    PushOreButtonStyle(OreButtonKind::Default);
                    if (ImGui::Button("\xe2\x9c\x95##ClearMiniMapSearch", ImVec2(iconBtnW, iconBtnW))) {
                        s_miniMapSearch[0] = '\0';
                    }
                    PopOreButtonStyle();
                    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", LanguageManager::GetText("CLEAR_SEARCH"));
                }

                ImGui::SameLine();
                if (ImGui::Button(LanguageManager::GetText("RESET_ALL_SETTINGS"), ImVec2(resetBtnW, 0))) {
                    ImGui::OpenPopup("ConfirmResetModal##MiniMap");
                }
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("%s", LanguageManager::GetText("RESET_ALL_SETTINGS_DESC"));
                }
            }

            if (hasSearch) {
                ImGui::Spacing();
            }

            if (ImGui::BeginPopupModal("ConfirmResetModal##MiniMap", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
                ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.3f, 1.0f), "%s", LanguageManager::GetText("CONFIRM_RESET_TITLE"));
                ImGui::Separator();
                ImGui::Spacing();
                ImGui::Text("%s", LanguageManager::GetText("CONFIRM_RESET_PROMPT"));
                ImGui::Spacing();
                ImGui::Separator();
                ImGui::Spacing();

                float btnW = 130.0f * curScale;
                PushOreButtonStyle(OreButtonKind::Danger);
                if (ImGui::Button(LanguageManager::GetText("RESET_SCOPE_ALL"), ImVec2(btnW, 0))) {
                    MapRenderState::ResetAllSettingsToDefaults();
                    LanguageManager::SaveConfig();
                    ImGui::CloseCurrentPopup();
                }
                PopOreButtonStyle();
                ImGui::SameLine();
                if (ImGui::Button(LanguageManager::GetText("RESET_SCOPE_CURRENT"), ImVec2(btnW, 0))) {
                    MapRenderState::ResetMiniMapSettingsToDefaults();
                    LanguageManager::SaveConfig();
                    ImGui::CloseCurrentPopup();
                }
                ImGui::SameLine();
                if (ImGui::Button(LanguageManager::GetText("WP_CANCEL"), ImVec2(btnW * 0.7f, 0))) {
                    ImGui::CloseCurrentPopup();
                }
                ImGui::EndPopup();
            }

            // 调整小地图布局 (置于小地图设置顶部，点击后切换到显示小地图的布局调整界面)
            bool showEditPos = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("EDIT_MINIMAP_POS"), "layout", "布局", "位置", "pos", "offset" });
            if (showEditPos) {
                matchCount++;
                if (ImGui::Button(LanguageManager::GetText("EDIT_MINIMAP_POS"), ImVec2(-1, 0))) {
                    MapRenderState::showMiniMapPosSettings = true;
                    MapRenderState::showBigMap = false;
                    MapRenderState::showMiniMapSettings = false;
                }
                ImGui::Spacing();
                ImGui::Separator();
                ImGui::Spacing();
            }

            // 1. 小地图基础开关
            bool m_showMiniMap = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("SHOW_MINIMAP"), "show", "显示", "minimap" });
            bool m_squareMap = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("SQUARE_MINIMAP"), "square", "方形", "形状", "shape" });
            bool m_rotMap = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("ROTATE_MINIMAP"), "rotate", "旋转", "视角" });
            bool m_slimeChunks = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("SHOW_SLIME_CHUNKS"), LanguageManager::GetText("SHOW_SLIME_CHUNKS_DESC"), "slime", "史莱姆", "chunk", "区块" });
            bool m_showWp = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("SHOW_WAYPOINTS_MINIMAP"), "waypoint", "路径点", "标记", "marker" });
            bool m_wpDist = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("SHOW_WAYPOINT_DISTANCE"), "distance", "距离" });
            bool m_wpBg = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("RENDER_WAYPOINT_BG"), "background", "背景", "底板", "bg" });
            bool m_wpDeclutter = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("DECLUTTER_WAYPOINTS"), LanguageManager::GetText("DECLUTTER_WAYPOINTS_DESC"), "declutter", "防遮挡", "重叠", "聚合" });
            bool m_radar = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("SHOW_RADAR"), "radar", "雷达", "生物" });
            bool m_compass = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("SHOW_COMPASS"), LanguageManager::GetText("COMPASS_SCALE"), "compass", "指南针", "方位", "scale" });
            bool m_pArrow = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("PLAYER_ARROW_SCALE"), "arrow", "player", "箭头", "玩家", "scale" });
            bool m_drawings = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("SHOW_DRAWINGS_MINIMAP"), LanguageManager::GetText("SHOW_DRAWINGS_MINIMAP_DESC"), "drawing", "涂鸦", "标注", "layer" });
            bool m_doubleMinZoom = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("MINIMAP_DOUBLE_MIN_ZOOM"), LanguageManager::GetText("MINIMAP_DOUBLE_MIN_ZOOM_DESC"), "zoom", "变焦", "翻倍", "double" });
            bool m_transBg = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("TRANSPARENT_MINIMAP_BG"), LanguageManager::GetText("TRANSPARENT_MINIMAP_BG_DESC"), "transparent", "透明", "未加载", "区块", "background", "bg" });
            bool m_preferOwWp = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("PREFER_OVERWORLD_WAYPOINTS"), LanguageManager::GetText("PREFER_OVERWORLD_WAYPOINTS_DESC"), "overworld", "nether", "主世界", "下界", "优先", "prefer" });
            bool cat1Match = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("MINIMAP_DISPLAY_SETTINGS"), "display", "基础", "显示" });

            if (cat1Match || m_showMiniMap || m_squareMap || m_rotMap || m_doubleMinZoom || m_transBg || m_slimeChunks || m_showWp || m_preferOwWp || m_radar || m_compass || m_pArrow || m_drawings) {
                ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "%s", LanguageManager::GetText("MINIMAP_DISPLAY_SETTINGS"));
                ImGui::Separator();
                if (cat1Match || m_showMiniMap) {
                    matchCount++;
                    if (ImGui::Checkbox(LanguageManager::GetText("SHOW_MINIMAP"), &MapRenderState::showMiniMap)) {
                        LanguageManager::SaveConfig();
                    }
                }
                if (cat1Match || m_squareMap) {
                    matchCount++;
                    if (ImGui::Checkbox(LanguageManager::GetText("SQUARE_MINIMAP"), &MapRenderState::isSquareMap)) {
                        LanguageManager::SaveConfig();
                    }
                }
                if (cat1Match || m_rotMap) {
                    matchCount++;
                    if (ImGui::Checkbox(LanguageManager::GetText("ROTATE_MINIMAP"), &MapRenderState::rotateMiniMap)) {
                        LanguageManager::SaveConfig();
                    }
                }
                if (cat1Match || m_doubleMinZoom) {
                    matchCount++;
                    if (ImGui::Checkbox(LanguageManager::GetText("MINIMAP_DOUBLE_MIN_ZOOM"), &MapRenderState::minimapDoubleMinZoom)) {
                        LanguageManager::SaveConfig();
                    }
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s", LanguageManager::GetText("MINIMAP_DOUBLE_MIN_ZOOM_DESC"));
                    }
                }
                if (cat1Match || m_transBg) {
                    matchCount++;
                    if (ImGui::Checkbox(LanguageManager::GetText("TRANSPARENT_MINIMAP_BG"), &MapRenderState::transparentMinimapBackground)) {
                        LanguageManager::SaveConfig();
                    }
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s", LanguageManager::GetText("TRANSPARENT_MINIMAP_BG_DESC"));
                    }
                }
                if (cat1Match || m_slimeChunks) {
                    matchCount++;
                    if (ImGui::Checkbox(LanguageManager::GetText("SHOW_SLIME_CHUNKS"), &MapRenderState::showSlimeChunks)) {
                        LanguageManager::SaveConfig();
                    }
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s", LanguageManager::GetText("SHOW_SLIME_CHUNKS_DESC"));
                    }
                }
                if (cat1Match || m_showWp || m_wpDist || m_wpBg || m_wpDeclutter) {
                    if (cat1Match || m_showWp) {
                        matchCount++;
                        if (ImGui::Checkbox(LanguageManager::GetText("SHOW_WAYPOINTS_MINIMAP"), &MapRenderState::showWaypointsOnMinimap)) {
                            LanguageManager::SaveConfig();
                        }
                    }
                    if (MapRenderState::showWaypointsOnMinimap) {
                        ImGui::Indent(18.0f * curScale);
                        if (cat1Match || m_wpDist) {
                            matchCount++;
                            if (ImGui::Checkbox(LanguageManager::GetText("SHOW_WAYPOINT_DISTANCE"), &MapRenderState::showWaypointDistance)) {
                                LanguageManager::SaveConfig();
                            }
                        }
                        if (cat1Match || m_wpBg) {
                            matchCount++;
                            if (ImGui::Checkbox(LanguageManager::GetText("RENDER_WAYPOINT_BG"), &MapRenderState::renderWaypointBackgrounds)) {
                                LanguageManager::SaveConfig();
                            }
                        }
                        if (cat1Match || m_wpDeclutter) {
                            matchCount++;
                            if (ImGui::Checkbox(LanguageManager::GetText("DECLUTTER_WAYPOINTS"), &MapRenderState::declutterWaypointLabels)) {
                                LanguageManager::SaveConfig();
                            }
                            if (ImGui::IsItemHovered()) {
                                ImGui::SetTooltip("%s", LanguageManager::GetText("DECLUTTER_WAYPOINTS_DESC"));
                            }
                        }
                        if (cat1Match || m_preferOwWp) {
                            matchCount++;
                            if (ImGui::Checkbox(LanguageManager::GetText("PREFER_OVERWORLD_WAYPOINTS"), &MapRenderState::preferOverworldWaypoints)) {
                                LanguageManager::SaveConfig();
                            }
                            if (ImGui::IsItemHovered()) {
                                ImGui::SetTooltip("%s", LanguageManager::GetText("PREFER_OVERWORLD_WAYPOINTS_DESC"));
                            }
                        }
                        ImGui::Unindent(18.0f * curScale);
                    }
                }
                bool m_3dWp = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("GUI_3D_WAYPOINTS"), LanguageManager::GetText("GUI_3D_WAYPOINTS_DESC"), "3d", "航点", "信标" });
                if (cat1Match || m_3dWp) {
                    matchCount++;
                    if (ImGui::Checkbox(LanguageManager::GetText("GUI_3D_WAYPOINTS"), &MapRenderState::show3DWaypoints)) {
                        LanguageManager::SaveConfig();
                    }
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s", LanguageManager::GetText("GUI_3D_WAYPOINTS_DESC"));
                    }
                }
                if (cat1Match || m_drawings) {
                    matchCount++;
                    if (ImGui::Checkbox(LanguageManager::GetText("SHOW_DRAWINGS_MINIMAP"), &MapRenderState::showDrawingsOnMinimap)) {
                        LanguageManager::SaveConfig();
                    }
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s", LanguageManager::GetText("SHOW_DRAWINGS_MINIMAP_DESC"));
                    }
                }
                if (cat1Match || m_radar) {
                    matchCount++;
                    if (ImGui::Checkbox(LanguageManager::GetText("SHOW_RADAR"), &MapRenderState::showRadar)) {
                        LanguageManager::SaveConfig();
                    }
                }
                if (cat1Match || m_compass) {
                    matchCount++;
                    if (ImGui::Checkbox(LanguageManager::GetText("SHOW_COMPASS"), &MapRenderState::showCompass)) {
                        LanguageManager::SaveConfig();
                    }
                    if (MapRenderState::showCompass) {
                        float btnSize = ImGui::GetFrameHeight();
                        float totalAvail = ImGui::GetContentRegionAvail().x;
                        float labelW = ImGui::CalcTextSize(LanguageManager::GetText("COMPASS_SCALE")).x;
                        float sliderW = std::clamp(totalAvail - labelW - btnSize - 16.0f * curScale, 110.0f * curScale, 180.0f * curScale);

                        float cScale = MapRenderState::compassScale;
                        ImGui::SetNextItemWidth(sliderW);
                        if (ImGui::SliderFloat("##CompassScaleSlider", &cScale, 0.8f, 2.0f, "%.2fx")) {
                            MapRenderState::compassScale = cScale;
                            LanguageManager::SaveConfig();
                        }
                        ImGui::SameLine();
                        if (ImGui::Button("\u21BA##CompassScaleReset", ImVec2(btnSize, btnSize))) {
                            MapRenderState::compassScale = 1.0f;
                            LanguageManager::SaveConfig();
                        }
                        if (ImGui::IsItemHovered()) {
                            ImGui::SetTooltip("%s (1.00x)", LanguageManager::GetText("RESET"));
                        }
                        ImGui::SameLine();
                        ImGui::Text("%s", LanguageManager::GetText("COMPASS_SCALE"));
                    }
                }
                if (cat1Match || m_pArrow) {
                    matchCount++;
                    float btnSize = ImGui::GetFrameHeight();
                    float totalAvail = ImGui::GetContentRegionAvail().x;
                    float labelW = ImGui::CalcTextSize(LanguageManager::GetText("PLAYER_ARROW_SCALE")).x;
                    float sliderW = std::clamp(totalAvail - labelW - btnSize - 16.0f * curScale, 110.0f * curScale, 180.0f * curScale);

                    float pScale = MapRenderState::playerArrowScale;
                    ImGui::SetNextItemWidth(sliderW);
                    if (ImGui::SliderFloat("##PlayerArrowScaleMiniSlider", &pScale, 0.5f, 2.0f, "%.2fx")) {
                        MapRenderState::playerArrowScale = pScale;
                        LanguageManager::SaveConfig();
                    }
                    ImGui::SameLine();
                    if (ImGui::Button("\u21BA##PlayerArrowScaleMiniReset", ImVec2(btnSize, btnSize))) {
                        MapRenderState::playerArrowScale = 1.0f;
                        LanguageManager::SaveConfig();
                    }
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s (1.00x)", LanguageManager::GetText("RESET"));
                    }
                    ImGui::SameLine();
                    ImGui::Text("%s", LanguageManager::GetText("PLAYER_ARROW_SCALE"));
                }

                ImGui::Spacing();
                ImGui::Separator();
                ImGui::Spacing();
            }

            // 边框与罗盘个性化样式设置
            bool m_frameStyle = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("MINIMAP_FRAME_STYLE"), LanguageManager::GetText("MINIMAP_FRAME_COLOR"), "frame", "border", "边框", "style" });
            bool m_compassLoc = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("COMPASS_LOCATION"), "compass", "罗盘", "方位", "location" });
            bool m_northColor = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("NORTH_COMPASS_COLOR_MODE"), LanguageManager::GetText("NORTH_COMPASS_CUSTOM_COLOR"), "north", "北", "color" });
            bool m_keepRot    = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("KEEP_ENLARGED_ROTATION"), LanguageManager::GetText("KEEP_ENLARGED_ROTATION_DESC"), "rotate", "rotation", "enlarge", "旋转", "放大" });
            bool catFrameMatch = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("FRAME_AND_COMPASS_SETTINGS"), "frame", "compass", "边框", "罗盘" });

            if (catFrameMatch || m_frameStyle || m_compassLoc || m_northColor || m_keepRot) {
                ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "%s", LanguageManager::GetText("FRAME_AND_COMPASS_SETTINGS"));
                ImGui::Separator();

                if (catFrameMatch || m_frameStyle) {
                    matchCount++;
                    const char* frameStyleNames[4] = {
                        LanguageManager::GetText("FRAME_STYLE_DEFAULT"),
                        LanguageManager::GetText("FRAME_STYLE_COLORED_THICK"),
                        LanguageManager::GetText("FRAME_STYLE_COLORED_THIN"),
                        LanguageManager::GetText("FRAME_STYLE_NONE")
                    };
                    int curStyle = std::clamp(MapRenderState::miniMapFrameStyle, 0, 3);
                    ImGui::SetNextItemWidth(160.0f * curScale);
                    if (ImGui::BeginCombo("##MinimapFrameStyleCombo", frameStyleNames[curStyle])) {
                        for (int i = 0; i < 4; ++i) {
                            bool isSel = (curStyle == i);
                            if (ImGui::Selectable(frameStyleNames[i], isSel)) {
                                MapRenderState::miniMapFrameStyle = i;
                                LanguageManager::SaveConfig();
                            }
                        }
                        ImGui::EndCombo();
                    }
                    ImGui::SameLine();
                    ImGui::Text("%s", LanguageManager::GetText("MINIMAP_FRAME_STYLE"));

                    if (MapRenderState::miniMapFrameStyle == 1 || MapRenderState::miniMapFrameStyle == 2) {
                        ImGui::SetNextItemWidth(160.0f * curScale);
                        if (ImGui::ColorEdit4("##MinimapFrameColorEdit", MapRenderState::miniMapFrameColor, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar)) {
                            LanguageManager::SaveConfig();
                        }
                        ImGui::SameLine();
                        ImGui::Text("%s", LanguageManager::GetText("MINIMAP_FRAME_COLOR"));
                    }
                }

                if (catFrameMatch || m_compassLoc) {
                    matchCount++;
                    const char* compassLocNames[2] = {
                        LanguageManager::GetText("COMPASS_LOC_ON_MAP"),
                        LanguageManager::GetText("COMPASS_LOC_ON_FRAME")
                    };
                    int curLoc = std::clamp(MapRenderState::compassLocation, 0, 1);
                    ImGui::SetNextItemWidth(160.0f * curScale);
                    if (ImGui::BeginCombo("##CompassLocCombo", compassLocNames[curLoc])) {
                        for (int i = 0; i < 2; ++i) {
                            bool isSel = (curLoc == i);
                            if (ImGui::Selectable(compassLocNames[i], isSel)) {
                                MapRenderState::compassLocation = i;
                                LanguageManager::SaveConfig();
                            }
                        }
                        ImGui::EndCombo();
                    }
                    ImGui::SameLine();
                    ImGui::Text("%s", LanguageManager::GetText("COMPASS_LOCATION"));
                }

                if (catFrameMatch || m_northColor) {
                    matchCount++;
                    const char* northColorNames[3] = {
                        LanguageManager::GetText("NORTH_COLOR_CLASSIC_RED"),
                        LanguageManager::GetText("NORTH_COLOR_FOLLOW_FRAME"),
                        LanguageManager::GetText("NORTH_COLOR_CUSTOM")
                    };
                    int curMode = std::clamp(MapRenderState::northCompassColorMode, 0, 2);
                    ImGui::SetNextItemWidth(160.0f * curScale);
                    if (ImGui::BeginCombo("##NorthColorModeCombo", northColorNames[curMode])) {
                        for (int i = 0; i < 3; ++i) {
                            bool isSel = (curMode == i);
                            if (ImGui::Selectable(northColorNames[i], isSel)) {
                                MapRenderState::northCompassColorMode = i;
                                LanguageManager::SaveConfig();
                            }
                        }
                        ImGui::EndCombo();
                    }
                    ImGui::SameLine();
                    ImGui::Text("%s", LanguageManager::GetText("NORTH_COMPASS_COLOR_MODE"));

                    if (MapRenderState::northCompassColorMode == 2) {
                        ImGui::SetNextItemWidth(160.0f * curScale);
                        if (ImGui::ColorEdit4("##NorthCustomColorEdit", MapRenderState::northCompassCustomColor, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar)) {
                            LanguageManager::SaveConfig();
                        }
                        ImGui::SameLine();
                        ImGui::Text("%s", LanguageManager::GetText("NORTH_COMPASS_CUSTOM_COLOR"));
                    }
                }

                if (catFrameMatch || m_keepRot) {
                    matchCount++;
                    if (ImGui::Checkbox(LanguageManager::GetText("KEEP_ENLARGED_ROTATION"), &MapRenderState::keepEnlargedMinimapRotation)) {
                        LanguageManager::SaveConfig();
                    }
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s", LanguageManager::GetText("KEEP_ENLARGED_ROTATION_DESC"));
                    }
                }

                ImGui::Spacing();
                ImGui::Separator();
                ImGui::Spacing();
            }

            // 2. HUD 实时信息栏选项
            bool m_infoBg = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("INFO_SHOW_BG"), "background", "背景", "底板", "hud" });
            bool m_infoCoords = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("INFO_SHOW_COORDS"), "coord", "coords", "坐标", "xyz" });
            bool m_infoNether = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("INFO_SHOW_NETHER_COORDS"), "nether", "下界", "换算" });
            bool m_infoFacing = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("INFO_SHOW_FACING"), "facing", "朝向", "yaw" });
            bool m_infoAngles = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("INFO_SHOW_ANGLES"), "angle", "angles", "pitch", "yaw", "角度", "视角", "俯仰" });
            bool m_infoBiome = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("INFO_SHOW_BIOME"), "biome", "生物群系", "群系" });
            bool m_infoWeather = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("INFO_SHOW_WEATHER"), "weather", "天气", "晴天", "下雨", "降雨", "降雪", "雷暴" });
            bool m_infoTime = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("INFO_SHOW_TIME"), LanguageManager::GetText("TIME_FORMAT_24H"), "time", "时间", "clock", "24h" });
            bool m_infoLight = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("INFO_SHOW_LIGHT"), "light", "光照", "亮度" });
            bool m_infoChunk = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("INFO_SHOW_CHUNK_COORDS"), "chunk", "区块" });
            bool cat2Match = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("MINIMAP_INFO_SETTINGS"), "hud", "info", "信息", "实时" });

            if (cat2Match || m_infoBg || m_infoCoords || m_infoNether || m_infoFacing || m_infoAngles || m_infoBiome || m_infoWeather || m_infoTime || m_infoLight || m_infoChunk) {
                ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "%s", LanguageManager::GetText("MINIMAP_INFO_SETTINGS"));
                ImGui::Separator();
                if (cat2Match || m_infoBg) {
                    matchCount++;
                    if (ImGui::Checkbox(LanguageManager::GetText("INFO_SHOW_BG"), &MapRenderState::infoShowBackground)) {
                        LanguageManager::SaveConfig();
                    }
                }
                if (cat2Match || m_infoCoords) {
                    matchCount++;
                    if (ImGui::Checkbox(LanguageManager::GetText("INFO_SHOW_COORDS"), &MapRenderState::infoShowCoords)) {
                        LanguageManager::SaveConfig();
                    }
                }
                if (cat2Match || m_infoNether) {
                    matchCount++;
                    if (ImGui::Checkbox(LanguageManager::GetText("INFO_SHOW_NETHER_COORDS"), &MapRenderState::infoShowNetherCoords)) {
                        LanguageManager::SaveConfig();
                    }
                }
                if (cat2Match || m_infoFacing) {
                    matchCount++;
                    if (ImGui::Checkbox(LanguageManager::GetText("INFO_SHOW_FACING"), &MapRenderState::infoShowFacing)) {
                        LanguageManager::SaveConfig();
                    }
                }
                if (cat2Match || m_infoAngles) {
                    matchCount++;
                    if (ImGui::Checkbox(LanguageManager::GetText("INFO_SHOW_ANGLES"), &MapRenderState::infoShowAngles)) {
                        LanguageManager::SaveConfig();
                    }
                }
                if (cat2Match || m_infoBiome) {
                    matchCount++;
                    if (ImGui::Checkbox(LanguageManager::GetText("INFO_SHOW_BIOME"), &MapRenderState::infoShowBiome)) {
                        LanguageManager::SaveConfig();
                    }
                }
                if (cat2Match || m_infoWeather) {
                    matchCount++;
                    if (ImGui::Checkbox(LanguageManager::GetText("INFO_SHOW_WEATHER"), &MapRenderState::infoShowWeather)) {
                        LanguageManager::SaveConfig();
                    }
                }
                if (cat2Match || m_infoTime) {
                    matchCount++;
                    if (ImGui::Checkbox(LanguageManager::GetText("INFO_SHOW_TIME"), &MapRenderState::infoShowTime)) {
                        LanguageManager::SaveConfig();
                    }
                    if (MapRenderState::infoShowTime) {
                        ImGui::Indent(18.0f * curScale);
                        if (ImGui::Checkbox(LanguageManager::GetText("TIME_FORMAT_24H"), &MapRenderState::timeFormat24h)) {
                            LanguageManager::SaveConfig();
                        }
                        ImGui::Unindent(18.0f * curScale);
                    }
                }
                if (cat2Match || m_infoLight) {
                    matchCount++;
                    if (ImGui::Checkbox(LanguageManager::GetText("INFO_SHOW_LIGHT"), &MapRenderState::infoShowLight)) {
                        LanguageManager::SaveConfig();
                    }
                }
                if (cat2Match || m_infoChunk) {
                    matchCount++;
                    if (ImGui::Checkbox(LanguageManager::GetText("INFO_SHOW_CHUNK_COORDS"), &MapRenderState::infoShowChunkCoords)) {
                        LanguageManager::SaveConfig();
                    }
                }

                ImGui::Spacing();
                ImGui::Separator();
                ImGui::Spacing();
            }

            // 3. 雷达与实体高低差设置
            bool m_rHeight = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("RADAR_HEIGHT_INDICATORS"), "height", "arrow", "高低差", "指示" });
            bool m_rDepth = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("ENTITY_DEPTH"), "depth", "深度", "渐变" });
            bool m_rDepthStart = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("RADAR_DEPTH_START"), "fade", "distance", "景深", "起始", "高度差" });
            bool m_rNametag = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("ALWAYS_SHOW_NAMETAGS"), "nametag", "命名牌", "名字", "名称" });
            bool m_rTamed = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("RADAR_HIGHLIGHT_TAMED"), "tame", "pet", "驯服", "宠物", "爱心" });
            bool m_rLimit = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("ENTITY_HEIGHT_LIMIT"), "limit", "高度限制", "垂直" });
            bool m_rOverFrame = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("RADAR_OVER_FRAME"), "frame", "clamp", "越界", "边框", "吸附" });
            bool m_rFilterInc = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("RADAR_FILTER_INCLUDE"), "include", "pattern", "rule", "包含", "规则" });
            bool m_rFilterExc = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("RADAR_FILTER_EXCLUDE"), "exclude", "pattern", "rule", "排除", "过滤" });
            bool m_rPlayers = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("RADAR_SHOW_PLAYERS"), "player", "玩家" });
            bool m_rHostile = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("RADAR_SHOW_HOSTILE"), "hostile", "敌对", "怪物" });
            bool m_rFriendly = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("RADAR_SHOW_FRIENDLY"), "friendly", "友好", "动物", "被动" });
            bool m_rItems = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("RADAR_SHOW_ITEMS"), "item", "掉落物", "物品", "载具" });
            bool cat3Match = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("RADAR_SETTINGS"), LanguageManager::GetText("RADAR_CATEGORIES"), "radar", "雷达", "生物", "实体" });

            if (cat3Match || m_rHeight || m_rDepth || m_rDepthStart || m_rNametag || m_rTamed || m_rLimit || m_rOverFrame || m_rFilterInc || m_rFilterExc || m_rPlayers || m_rHostile || m_rFriendly || m_rItems) {
                ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "%s", LanguageManager::GetText("RADAR_SETTINGS"));
                ImGui::Separator();
                if (cat3Match || m_rHeight) {
                    matchCount++;
                    if (ImGui::Checkbox(LanguageManager::GetText("RADAR_HEIGHT_INDICATORS"), &MapRenderState::radarHeightIndicators)) {
                        LanguageManager::SaveConfig();
                    }
                }
                if (cat3Match || m_rDepth) {
                    matchCount++;
                    if (ImGui::Checkbox(LanguageManager::GetText("ENTITY_DEPTH"), &MapRenderState::entityDepth)) {
                        LanguageManager::SaveConfig();
                    }
                }
                if (cat3Match || m_rDepthStart) {
                    matchCount++;
                    float btnSize = ImGui::GetFrameHeight();
                    float totalAvail = ImGui::GetContentRegionAvail().x;
                    float labelW = ImGui::CalcTextSize(LanguageManager::GetText("RADAR_DEPTH_START")).x;
                    float sliderW = std::clamp(totalAvail - labelW - btnSize - 16.0f * curScale, 110.0f * curScale, 180.0f * curScale);

                    float depthVal = MapRenderState::radarDepthFadeStart;
                    char depthBuf[64];
                    snprintf(depthBuf, sizeof(depthBuf), "%.1f", depthVal);

                    ImGui::SetNextItemWidth(sliderW);
                    if (ImGui::SliderFloat("##RadarDepthStartSlider", &depthVal, 1.0f, 30.0f, depthBuf)) {
                        MapRenderState::radarDepthFadeStart = depthVal;
                        LanguageManager::SaveConfig();
                    }
                    ImGui::SameLine();
                    if (ImGui::Button("\u21BA##RadarDepthStartReset", ImVec2(btnSize, btnSize))) {
                        MapRenderState::radarDepthFadeStart = 1.5f;
                        LanguageManager::SaveConfig();
                    }
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s (1.5)", LanguageManager::GetText("RESET"));
                    }
                    ImGui::SameLine();
                    ImGui::Text("%s", LanguageManager::GetText("RADAR_DEPTH_START"));
                }
                if (cat3Match || m_rNametag) {
                    matchCount++;
                    if (ImGui::Checkbox(LanguageManager::GetText("ALWAYS_SHOW_NAMETAGS"), &MapRenderState::alwaysShowNametags)) {
                        LanguageManager::SaveConfig();
                    }
                }
                if (cat3Match || m_rTamed) {
                    matchCount++;
                    if (ImGui::Checkbox(LanguageManager::GetText("RADAR_HIGHLIGHT_TAMED"), &MapRenderState::radarHighlightTamed)) {
                        LanguageManager::SaveConfig();
                    }
                }
                if (cat3Match || m_rLimit) {
                    matchCount++;
                    float btnSize = ImGui::GetFrameHeight();
                    float totalAvail = ImGui::GetContentRegionAvail().x;
                    float labelW = ImGui::CalcTextSize(LanguageManager::GetText("ENTITY_HEIGHT_LIMIT")).x;
                    float sliderW = std::clamp(totalAvail - labelW - btnSize - 16.0f * curScale, 110.0f * curScale, 180.0f * curScale);

                    int limit = MapRenderState::entityHeightLimit;
                    char limitBuf[64];
                    if (limit == 0) snprintf(limitBuf, sizeof(limitBuf), "%s", LanguageManager::GetText("ENTITY_HEIGHT_LIMIT_UNLIMITED"));
                    else snprintf(limitBuf, sizeof(limitBuf), "%d", limit);

                    ImGui::SetNextItemWidth(sliderW);
                    if (ImGui::SliderInt("##EntityHeightLimitSlider", &limit, 0, 128, limitBuf)) {
                        MapRenderState::entityHeightLimit = limit;
                        LanguageManager::SaveConfig();
                    }
                    ImGui::SameLine();
                    if (ImGui::Button("\u21BA##EntityHeightLimitReset", ImVec2(btnSize, btnSize))) {
                        MapRenderState::entityHeightLimit = 0;
                        LanguageManager::SaveConfig();
                    }
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s (%s)", LanguageManager::GetText("RESET"), LanguageManager::GetText("ENTITY_HEIGHT_LIMIT_UNLIMITED"));
                    }
                    ImGui::SameLine();
                    ImGui::Text("%s", LanguageManager::GetText("ENTITY_HEIGHT_LIMIT"));
                }
                if (cat3Match || m_rOverFrame) {
                    matchCount++;
                    float btnSize = ImGui::GetFrameHeight();
                    float totalAvail = ImGui::GetContentRegionAvail().x;
                    float labelW = ImGui::CalcTextSize(LanguageManager::GetText("RADAR_OVER_FRAME")).x;
                    float comboW = std::clamp(totalAvail - labelW - btnSize - 16.0f * curScale, 120.0f * curScale, 190.0f * curScale);

                    const char* overFrameNames[5] = {
                        LanguageManager::GetText("RADAR_OVER_FRAME_OFF"),
                        LanguageManager::GetText("RADAR_OVER_FRAME_ALL"),
                        LanguageManager::GetText("RADAR_OVER_FRAME_HOSTILE"),
                        LanguageManager::GetText("RADAR_OVER_FRAME_PLAYERS"),
                        LanguageManager::GetText("RADAR_OVER_FRAME_TAB")
                    };
                    int curOverFrame = std::clamp(MapRenderState::radarOverFrameMode, 0, 4);
                    ImGui::SetNextItemWidth(comboW);
                    if (ImGui::BeginCombo("##RadarOverFrameCombo", overFrameNames[curOverFrame])) {
                        for (int i = 0; i < 5; ++i) {
                            bool isSelected = (curOverFrame == i);
                            if (ImGui::Selectable(overFrameNames[i], isSelected)) {
                                MapRenderState::radarOverFrameMode = i;
                                LanguageManager::SaveConfig();
                            }
                            if (isSelected) ImGui::SetItemDefaultFocus();
                        }
                        ImGui::EndCombo();
                    }
                    ImGui::SameLine();
                    if (ImGui::Button("\u21BA##RadarOverFrameReset", ImVec2(btnSize, btnSize))) {
                        MapRenderState::radarOverFrameMode = 0;
                        LanguageManager::SaveConfig();
                    }
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s (%s)", LanguageManager::GetText("RESET"), LanguageManager::GetText("RADAR_OVER_FRAME_OFF"));
                    }
                    ImGui::SameLine();
                    ImGui::Text("%s", LanguageManager::GetText("RADAR_OVER_FRAME"));
                }
                if (cat3Match || m_rFilterInc) {
                    matchCount++;
                    float btnSize = ImGui::GetFrameHeight();
                    float spacing = ImGui::GetStyle().ItemSpacing.x;
                    float totalAvail = ImGui::GetContentRegionAvail().x;
                    float labelW = ImGui::CalcTextSize(LanguageManager::GetText("RADAR_FILTER_INCLUDE")).x;
                    float inputW = std::clamp(totalAvail - labelW - btnSize - spacing - 16.0f * curScale, 110.0f * curScale, 260.0f * curScale);

                    ImGui::SetNextItemWidth(inputW);
                    if (InputTextWithIME("##RadarFilterInclude", MapRenderState::radarFilterInclude, sizeof(MapRenderState::radarFilterInclude), LanguageManager::GetText("RADAR_FILTER_INCLUDE_HINT"))) {
                        LanguageManager::SaveConfig();
                    }

                    ImGui::SameLine();
                    PushOreButtonStyle(OreButtonKind::Default);
                    if (ImGui::Button("\xe2\x9c\x95##RadarFilterIncClear", ImVec2(btnSize, btnSize))) {
                        MapRenderState::radarFilterInclude[0] = '\0';
                        LanguageManager::SaveConfig();
                    }
                    PopOreButtonStyle();
                    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", LanguageManager::GetText("CLEAR_SEARCH"));

                    ImGui::SameLine();
                    ImGui::Text("%s", LanguageManager::GetText("RADAR_FILTER_INCLUDE"));
                }
                if (cat3Match || m_rFilterExc) {
                    matchCount++;
                    float btnSize = ImGui::GetFrameHeight();
                    float spacing = ImGui::GetStyle().ItemSpacing.x;
                    float totalAvail = ImGui::GetContentRegionAvail().x;
                    float labelW = ImGui::CalcTextSize(LanguageManager::GetText("RADAR_FILTER_EXCLUDE")).x;
                    float inputW = std::clamp(totalAvail - labelW - btnSize - spacing - 16.0f * curScale, 110.0f * curScale, 260.0f * curScale);

                    ImGui::SetNextItemWidth(inputW);
                    if (InputTextWithIME("##RadarFilterExclude", MapRenderState::radarFilterExclude, sizeof(MapRenderState::radarFilterExclude), LanguageManager::GetText("RADAR_FILTER_EXCLUDE_HINT"))) {
                        LanguageManager::SaveConfig();
                    }

                    ImGui::SameLine();
                    PushOreButtonStyle(OreButtonKind::Default);
                    if (ImGui::Button("\xe2\x9c\x95##RadarFilterExcClear", ImVec2(btnSize, btnSize))) {
                        MapRenderState::radarFilterExclude[0] = '\0';
                        LanguageManager::SaveConfig();
                    }
                    PopOreButtonStyle();
                    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", LanguageManager::GetText("CLEAR_SEARCH"));

                    ImGui::SameLine();
                    ImGui::Text("%s", LanguageManager::GetText("RADAR_FILTER_EXCLUDE"));
                }

                if (cat3Match || m_rPlayers || m_rHostile || m_rFriendly || m_rItems) {
                    ImGui::Spacing();
                    ImGui::TextColored(ImVec4(0.35f, 0.75f, 0.95f, 1.0f), "%s", LanguageManager::GetText("RADAR_CATEGORIES"));
                    if (cat3Match || m_rPlayers) {
                        matchCount++;
                        if (ImGui::Checkbox(LanguageManager::GetText("RADAR_SHOW_PLAYERS"), &MapRenderState::radarShowPlayers)) {
                            LanguageManager::SaveConfig();
                        }
                    }
                    if (cat3Match || m_rHostile) {
                        matchCount++;
                        if (ImGui::Checkbox(LanguageManager::GetText("RADAR_SHOW_HOSTILE"), &MapRenderState::radarShowHostile)) {
                            LanguageManager::SaveConfig();
                        }
                    }
                    if (cat3Match || m_rFriendly) {
                        matchCount++;
                        if (ImGui::Checkbox(LanguageManager::GetText("RADAR_SHOW_FRIENDLY"), &MapRenderState::radarShowFriendly)) {
                            LanguageManager::SaveConfig();
                        }
                    }
                    if (cat3Match || m_rItems) {
                        matchCount++;
                        if (ImGui::Checkbox(LanguageManager::GetText("RADAR_SHOW_ITEMS"), &MapRenderState::radarShowItems)) {
                            LanguageManager::SaveConfig();
                        }
                    }
                }

                ImGui::Spacing();
                ImGui::Separator();
                ImGui::Spacing();
            }

            // 4. 探索与交互设置
            bool m_deathRemove = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("AUTO_REMOVE_DEATHPOINTS"), "death", "死亡点", "remove" });
            bool m_enlargeToggle = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("ENLARGE_MINIMAP_TOGGLE"), "enlarge", "放大", "toggle" });
            bool cat4Match = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("EXPLORATION_SETTINGS"), "explore", "探索", "交互" });

            if (cat4Match || m_deathRemove || m_enlargeToggle) {
                ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "%s", LanguageManager::GetText("EXPLORATION_SETTINGS"));
                ImGui::Separator();
                if (cat4Match || m_deathRemove) {
                    matchCount++;
                    if (ImGui::Checkbox(LanguageManager::GetText("AUTO_REMOVE_DEATHPOINTS"), &MapRenderState::autoRemoveDeathpoints)) {
                        LanguageManager::SaveConfig();
                    }
                }
                if (cat4Match || m_enlargeToggle) {
                    matchCount++;
                    if (ImGui::Checkbox(LanguageManager::GetText("ENLARGE_MINIMAP_TOGGLE"), &MapRenderState::enlargeMinimapToggle)) {
                        LanguageManager::SaveConfig();
                    }
                }
                ImGui::Spacing();
            }

            // 5. HUD 避让与防遮挡设置 (PushBox)
            bool m_pbBoss = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("PUSHBOX_BOSS_HEALTH"), LanguageManager::GetText("PUSHBOX_BOSS_HEALTH_DESC"), "boss", "pushbox", "血条", "避让", "推挤" });
            bool m_pbPotion = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("PUSHBOX_POTION_EFFECTS"), LanguageManager::GetText("PUSHBOX_POTION_EFFECTS_DESC"), "potion", "effect", "药水", "状态", "避让", "推挤" });
            bool cat5Match = MatchSettingFilter(s_miniMapSearch, { LanguageManager::GetText("PUSHBOX_SETTINGS"), "pushbox", "hud", "collision", "遮挡", "避让" });

            if (cat5Match || m_pbBoss || m_pbPotion) {
                ImGui::Spacing();
                ImGui::Separator();
                ImGui::Spacing();
                ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "%s", LanguageManager::GetText("PUSHBOX_SETTINGS"));
                ImGui::Separator();

                const char* pushModes[] = {
                    LanguageManager::GetText("PUSHBOX_OFF"),
                    LanguageManager::GetText("PUSHBOX_NORMAL"),
                    LanguageManager::GetText("PUSHBOX_FULL_WIDTH")
                };

                if (cat5Match || m_pbBoss) {
                    matchCount++;
                    int currentBoss = std::clamp(MapRenderState::pushboxBossHealth, 0, 2);
                    ImGui::SetNextItemWidth(140.0f * curScale);
                    if (ImGui::Combo(LanguageManager::GetText("PUSHBOX_BOSS_HEALTH"), &currentBoss, pushModes, 3)) {
                        MapRenderState::pushboxBossHealth = currentBoss;
                        LanguageManager::SaveConfig();
                    }
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s", LanguageManager::GetText("PUSHBOX_BOSS_HEALTH_DESC"));
                    }
                }

                if (cat5Match || m_pbPotion) {
                    matchCount++;
                    int currentPotion = std::clamp(MapRenderState::pushboxPotionEffects, 0, 2);
                    ImGui::SetNextItemWidth(140.0f * curScale);
                    if (ImGui::Combo(LanguageManager::GetText("PUSHBOX_POTION_EFFECTS"), &currentPotion, pushModes, 3)) {
                        MapRenderState::pushboxPotionEffects = currentPotion;
                        LanguageManager::SaveConfig();
                    }
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s", LanguageManager::GetText("PUSHBOX_POTION_EFFECTS_DESC"));
                    }
                }
                ImGui::Spacing();
            }

            // 搜索结果统计与无结果提示
            if (hasSearch) {
                if (matchCount > 0) {
                    ImGui::Separator();
                    ImGui::TextColored(ImVec4(0.45f, 0.85f, 0.55f, 0.85f), LanguageManager::GetText("SEARCH_MATCH_COUNT"), matchCount);
                } else {
                    ImGui::Spacing();
                    ImGui::TextColored(ImVec4(0.95f, 0.65f, 0.25f, 1.0f), "%s", LanguageManager::GetText("SEARCH_NO_RESULTS"));
                    ImGui::Spacing();
                    if (ImGui::Button(LanguageManager::GetText("CLEAR_SEARCH"))) {
                        s_miniMapSearch[0] = '\0';
                    }
                }
                ImGui::Spacing();
            }
        }
        ImGui::End();
    }

    // ==========================================
    // [全屏大地图设置] 面板 (在大地图内渲染)
    // ==========================================
    inline void RenderBigMapSettings() {
        if (!MapRenderState::showBigMapSettings) return;

        float curScale = std::clamp(MapRenderState::globalUIScale, 0.25f, 4.0f);
        float displayX = ImGui::GetIO().DisplaySize.x;
        float displayY = ImGui::GetIO().DisplaySize.y;
        ImGui::SetNextWindowPos(ImVec2(displayX * 0.5f, displayY * 0.5f), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSizeConstraints(ImVec2(380.0f * curScale, 100.0f * curScale), ImVec2(540.0f * curScale, displayY * 0.95f));
        ImGui::SetNextWindowSize(ImVec2(440.0f * curScale, 0), ImGuiCond_Appearing);

        ImGuiWindowFlags winFlags = ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_AlwaysAutoResize;
        if (ImGui::Begin(LanguageManager::GetText("BIGMAP_SETTINGS"), &MapRenderState::showBigMapSettings, winFlags)) {

            static char s_bigMapSearch[64] = "";
            bool hasSearch = (s_bigMapSearch[0] != '\0');
            int matchCount = 0;

            // 搜索栏与全局重置
            {
                float availW = ImGui::GetContentRegionAvail().x;
                float resetBtnW = ImGui::CalcTextSize(LanguageManager::GetText("RESET_ALL_SETTINGS")).x + 18.0f * curScale;
                float iconBtnW = ImGui::GetFrameHeight();
                float spacing = ImGui::GetStyle().ItemSpacing.x;
                float searchW = availW - resetBtnW - spacing;
                if (hasSearch) searchW -= (iconBtnW + spacing);

                ImGui::SetNextItemWidth(std::max(searchW, 80.0f * curScale));
                InputTextWithIME("##BigMapSearch", s_bigMapSearch, sizeof(s_bigMapSearch), LanguageManager::GetText("SEARCH_SETTINGS_HINT"));

                if (hasSearch) {
                    ImGui::SameLine();
                    PushOreButtonStyle(OreButtonKind::Default);
                    if (ImGui::Button("\xe2\x9c\x95##ClearBigMapSearch", ImVec2(iconBtnW, iconBtnW))) {
                        s_bigMapSearch[0] = '\0';
                    }
                    PopOreButtonStyle();
                    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", LanguageManager::GetText("CLEAR_SEARCH"));
                }

                ImGui::SameLine();
                if (ImGui::Button(LanguageManager::GetText("RESET_ALL_SETTINGS"), ImVec2(resetBtnW, 0))) {
                    ImGui::OpenPopup("ConfirmResetModal##BigMap");
                }
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("%s", LanguageManager::GetText("RESET_ALL_SETTINGS_DESC"));
                }
            }

            if (hasSearch) {
                ImGui::Spacing();
            }

            if (ImGui::BeginPopupModal("ConfirmResetModal##BigMap", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
                ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.3f, 1.0f), "%s", LanguageManager::GetText("CONFIRM_RESET_TITLE"));
                ImGui::Separator();
                ImGui::Spacing();
                ImGui::Text("%s", LanguageManager::GetText("CONFIRM_RESET_PROMPT"));
                ImGui::Spacing();
                ImGui::Separator();
                ImGui::Spacing();

                float btnW = 130.0f * curScale;
                PushOreButtonStyle(OreButtonKind::Danger);
                if (ImGui::Button(LanguageManager::GetText("RESET_SCOPE_ALL"), ImVec2(btnW, 0))) {
                    MapRenderState::ResetAllSettingsToDefaults();
                    LanguageManager::SaveConfig();
                    ImGui::CloseCurrentPopup();
                }
                PopOreButtonStyle();
                ImGui::SameLine();
                if (ImGui::Button(LanguageManager::GetText("RESET_SCOPE_CURRENT"), ImVec2(btnW, 0))) {
                    MapRenderState::ResetBigMapSettingsToDefaults();
                    LanguageManager::SaveConfig();
                    ImGui::CloseCurrentPopup();
                }
                ImGui::SameLine();
                if (ImGui::Button(LanguageManager::GetText("WP_CANCEL"), ImVec2(btnW * 0.7f, 0))) {
                    ImGui::CloseCurrentPopup();
                }
                ImGui::EndPopup();
            }

            // 1. 大地图显示选项
            bool m_bHover = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("SHOW_BIGMAP_HOVER_BOX"), "hover", "悬停", "信息框" });
            bool m_bEntities = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("SHOW_BIGMAP_ENTITIES"), "entity", "实体", "雷达" });
            bool m_bPlayers = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("RADAR_SHOW_PLAYERS"), "player", "玩家" });
            bool m_bHostile = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("RADAR_SHOW_HOSTILE"), "hostile", "敌对", "怪物" });
            bool m_bFriendly = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("RADAR_SHOW_FRIENDLY"), "friendly", "友好", "动物" });
            bool m_bItems = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("RADAR_SHOW_ITEMS"), "item", "物品", "掉落物" });
            bool m_bEntScale = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("BIGMAP_ENTITY_SCALE"), "scale", "实体图标", "大小" });

            bool m_bMarkers = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("SHOW_BIGMAP_MARKERS"), "marker", "waypoint", "路径点", "标记" });
            bool m_bWpDist = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("SHOW_WAYPOINT_DISTANCE"), "distance", "距离" });
            bool m_bWpBg = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("RENDER_WAYPOINT_BG"), "background", "背景", "底板" });
            bool m_bWpDeclutter = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("DECLUTTER_WAYPOINTS"), LanguageManager::GetText("DECLUTTER_WAYPOINTS_DESC"), "declutter", "防遮挡", "聚合" });
            bool m_bWpAutoHide = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("AUTO_HIDE_LABELS_FAR_ZOOM"), LanguageManager::GetText("AUTO_HIDE_LABELS_FAR_ZOOM_DESC"), "zoom", "hide", "隐藏", "远景" });
            bool m_bDisabledWp = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("SHOW_DISABLED_WAYPOINTS"), "disabled", "已禁用", "隐藏路径点" });
            bool m_bPreferOwWp = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("PREFER_OVERWORLD_WAYPOINTS"), LanguageManager::GetText("PREFER_OVERWORLD_WAYPOINTS_DESC"), "overworld", "nether", "主世界", "下界", "优先", "prefer" });
            bool m_bWpScale = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("BIGMAP_WAYPOINT_SCALE"), "scale", "路径点大小", "图标大小" });
            bool m_bMinZoom = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("MIN_ZOOM_LOCAL_WAYPOINTS"), LanguageManager::GetText("MIN_ZOOM_LOCAL_WAYPOINTS_DESC"), "zoom", "近处", "缩放级别" });
            bool m_bGrid = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("SHOW_CHUNK_GRID"), "chunk", "grid", "区块", "网格" });
            bool m_bFootsteps = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("SHOW_FOOTSTEPS"), "footsteps", "轨迹", "足迹", "脚印" });
            bool m_bZoomBtns = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("SHOW_ZOOM_BUTTONS"), "zoom", "button", "缩放按钮" });
            bool m_bArrowCol = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("ARROW_COLOR"), "arrow", "color", "颜色", "箭头" });
            bool m_bArrowScale = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("PLAYER_ARROW_SCALE"), "arrow", "scale", "大小", "箭头" });
            bool m_bHideUI = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("BIGMAP_HIDE_UI"), LanguageManager::GetText("BIGMAP_HIDE_UI_DESC"), "hide", "ui", "界面", "隐藏", "纯净", "f1" });
            bool m_bFollowPlayer = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("BIGMAP_FOLLOW_PLAYER"), LanguageManager::GetText("BIGMAP_FOLLOW_PLAYER_DESC"), "follow", "player", "锁定", "跟随", "玩家", "居中" });
            bool cat1Match = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("BIGMAP_DISPLAY_SETTINGS"), "display", "大地图", "显示" });

            bool anyCat1 = cat1Match || m_bHideUI || m_bFollowPlayer || m_bHover || m_bEntities || m_bPlayers || m_bHostile || m_bFriendly || m_bItems || m_bEntScale ||
                           m_bMarkers || m_bWpDist || m_bWpBg || m_bWpDeclutter || m_bWpAutoHide || m_bDisabledWp || m_bPreferOwWp || m_bWpScale ||
                           m_bMinZoom || m_bGrid || m_bFootsteps || m_bZoomBtns || m_bArrowCol || m_bArrowScale;

            if (anyCat1) {
                ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "%s", LanguageManager::GetText("BIGMAP_DISPLAY_SETTINGS"));
                ImGui::Separator();
                if (cat1Match || m_bHideUI) {
                    matchCount++;
                    if (ImGui::Checkbox(LanguageManager::GetText("BIGMAP_HIDE_UI"), &MapRenderState::bigMapHideUI)) {
                        LanguageManager::SaveConfig();
                    }
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s", LanguageManager::GetText("BIGMAP_HIDE_UI_DESC"));
                    }
                }
                if (cat1Match || m_bFollowPlayer) {
                    matchCount++;
                    if (ImGui::Checkbox(LanguageManager::GetText("BIGMAP_FOLLOW_PLAYER"), &MapRenderState::bigMapFollowPlayer)) {
                        LanguageManager::SaveConfig();
                        if (MapRenderState::bigMapFollowPlayer) {
                            CenterCameraOnViewDimensionSmooth(g_smoothPX, g_smoothPZ);
                            MapRenderState::TriggerMinimapToast(LanguageManager::GetText("TOAST_BIGMAP_FOLLOW_ON"));
                        } else {
                            MapRenderState::TriggerMinimapToast(LanguageManager::GetText("TOAST_BIGMAP_FOLLOW_OFF"));
                        }
                    }
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s", LanguageManager::GetText("BIGMAP_FOLLOW_PLAYER_DESC"));
                    }
                }
                if (cat1Match || m_bHover) {
                    matchCount++;
                    if (ImGui::Checkbox(LanguageManager::GetText("SHOW_BIGMAP_HOVER_BOX"), &MapRenderState::bigMapShowHoverBox)) {
                        LanguageManager::SaveConfig();
                    }
                }
                if (cat1Match || m_bEntities || m_bPlayers || m_bHostile || m_bFriendly || m_bItems || m_bEntScale) {
                    if (cat1Match || m_bEntities) {
                        matchCount++;
                        if (ImGui::Checkbox(LanguageManager::GetText("SHOW_BIGMAP_ENTITIES"), &MapRenderState::bigMapShowEntities)) {
                            LanguageManager::SaveConfig();
                        }
                    }
                    if (MapRenderState::bigMapShowEntities) {
                        ImGui::Indent(15.0f * curScale);
                        ImGui::TextColored(ImVec4(0.35f, 0.75f, 0.95f, 1.0f), "%s", LanguageManager::GetText("RADAR_CATEGORIES"));
                        if (cat1Match || m_bPlayers) {
                            matchCount++;
                            if (ImGui::Checkbox(LanguageManager::GetText("RADAR_SHOW_PLAYERS"), &MapRenderState::radarShowPlayers)) {
                                LanguageManager::SaveConfig();
                            }
                        }
                        if (cat1Match || m_bHostile) {
                            matchCount++;
                            if (ImGui::Checkbox(LanguageManager::GetText("RADAR_SHOW_HOSTILE"), &MapRenderState::radarShowHostile)) {
                                LanguageManager::SaveConfig();
                            }
                        }
                        if (cat1Match || m_bFriendly) {
                            matchCount++;
                            if (ImGui::Checkbox(LanguageManager::GetText("RADAR_SHOW_FRIENDLY"), &MapRenderState::radarShowFriendly)) {
                                LanguageManager::SaveConfig();
                            }
                        }
                        if (cat1Match || m_bItems) {
                            matchCount++;
                            if (ImGui::Checkbox(LanguageManager::GetText("RADAR_SHOW_ITEMS"), &MapRenderState::radarShowItems)) {
                                LanguageManager::SaveConfig();
                            }
                        }
                        if (cat1Match || m_bEntScale) {
                            matchCount++;
                            float btnSize = ImGui::GetFrameHeight();
                            float totalAvail = ImGui::GetContentRegionAvail().x;
                            float labelW = ImGui::CalcTextSize(LanguageManager::GetText("BIGMAP_ENTITY_SCALE")).x;
                            float sliderW = std::clamp(totalAvail - labelW - btnSize - 16.0f * curScale, 110.0f * curScale, 180.0f * curScale);

                            float entScale = MapRenderState::bigMapEntityScale;
                            ImGui::SetNextItemWidth(sliderW);
                            if (ImGui::SliderFloat("##BigMapEntityScaleSlider", &entScale, 0.5f, 2.5f, "%.2fx")) {
                                MapRenderState::bigMapEntityScale = entScale;
                                LanguageManager::SaveConfig();
                            }
                            ImGui::SameLine();
                            if (ImGui::Button("\u21BA##BigMapEntityScaleReset", ImVec2(btnSize, btnSize))) {
                                MapRenderState::bigMapEntityScale = 1.0f;
                                LanguageManager::SaveConfig();
                            }
                            if (ImGui::IsItemHovered()) {
                                ImGui::SetTooltip("%s (1.00x)", LanguageManager::GetText("RESET"));
                            }
                            ImGui::SameLine();
                            ImGui::Text("%s", LanguageManager::GetText("BIGMAP_ENTITY_SCALE"));
                        }
                        ImGui::Unindent(15.0f * curScale);
                    }
                }
                if (cat1Match || m_bMarkers || m_bWpDist || m_bWpBg || m_bWpDeclutter || m_bWpAutoHide) {
                    if (cat1Match || m_bMarkers) {
                        matchCount++;
                        if (ImGui::Checkbox(LanguageManager::GetText("SHOW_BIGMAP_MARKERS"), &MapRenderState::bigMapShowMarkers)) {
                            LanguageManager::SaveConfig();
                        }
                    }
                    if (MapRenderState::bigMapShowMarkers) {
                        ImGui::Indent(15.0f * curScale);
                        if (cat1Match || m_bWpDist) {
                            matchCount++;
                            if (ImGui::Checkbox(LanguageManager::GetText("SHOW_WAYPOINT_DISTANCE"), &MapRenderState::showWaypointDistance)) {
                                LanguageManager::SaveConfig();
                            }
                        }
                        if (cat1Match || m_bWpBg) {
                            matchCount++;
                            if (ImGui::Checkbox(LanguageManager::GetText("RENDER_WAYPOINT_BG"), &MapRenderState::renderWaypointBackgrounds)) {
                                LanguageManager::SaveConfig();
                            }
                        }
                        if (cat1Match || m_bWpDeclutter) {
                            matchCount++;
                            if (ImGui::Checkbox(LanguageManager::GetText("DECLUTTER_WAYPOINTS"), &MapRenderState::declutterWaypointLabels)) {
                                LanguageManager::SaveConfig();
                            }
                            if (ImGui::IsItemHovered()) {
                                ImGui::SetTooltip("%s", LanguageManager::GetText("DECLUTTER_WAYPOINTS_DESC"));
                            }
                        }
                        if (cat1Match || m_bWpAutoHide) {
                            matchCount++;
                            if (ImGui::Checkbox(LanguageManager::GetText("AUTO_HIDE_LABELS_FAR_ZOOM"), &MapRenderState::autoHideLabelsOnFarZoom)) {
                                LanguageManager::SaveConfig();
                            }
                            if (ImGui::IsItemHovered()) {
                                ImGui::SetTooltip("%s", LanguageManager::GetText("AUTO_HIDE_LABELS_FAR_ZOOM_DESC"));
                            }
                        }
                        ImGui::Unindent(15.0f * curScale);
                    }
                }
                if (cat1Match || m_bDisabledWp) {
                    matchCount++;
                    if (ImGui::Checkbox(LanguageManager::GetText("SHOW_DISABLED_WAYPOINTS"), &MapRenderState::bigMapShowDisabledWaypoints)) {
                        LanguageManager::SaveConfig();
                    }
                }
                if (cat1Match || m_bPreferOwWp) {
                    matchCount++;
                    if (ImGui::Checkbox(LanguageManager::GetText("PREFER_OVERWORLD_WAYPOINTS"), &MapRenderState::preferOverworldWaypoints)) {
                        LanguageManager::SaveConfig();
                    }
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s", LanguageManager::GetText("PREFER_OVERWORLD_WAYPOINTS_DESC"));
                    }
                }
                if (cat1Match || m_bWpScale) {
                    matchCount++;
                    float btnSize = ImGui::GetFrameHeight();
                    float totalAvail = ImGui::GetContentRegionAvail().x;
                    float labelW = ImGui::CalcTextSize(LanguageManager::GetText("BIGMAP_WAYPOINT_SCALE")).x;
                    float sliderW = std::clamp(totalAvail - labelW - btnSize - 16.0f * curScale, 110.0f * curScale, 180.0f * curScale);

                    float wpScale = MapRenderState::bigMapWaypointScale;
                    ImGui::SetNextItemWidth(sliderW);
                    if (ImGui::SliderFloat("##BigMapWaypointScaleSlider", &wpScale, 0.5f, 2.5f, "%.2fx")) {
                        MapRenderState::bigMapWaypointScale = wpScale;
                        LanguageManager::SaveConfig();
                    }
                    ImGui::SameLine();
                    if (ImGui::Button("\u21BA##BigMapWaypointScaleReset", ImVec2(btnSize, btnSize))) {
                        MapRenderState::bigMapWaypointScale = 1.0f;
                        LanguageManager::SaveConfig();
                    }
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s (1.00x)", LanguageManager::GetText("RESET"));
                    }
                    ImGui::SameLine();
                    ImGui::Text("%s", LanguageManager::GetText("BIGMAP_WAYPOINT_SCALE"));
                }
                if (cat1Match || m_bMinZoom) {
                    matchCount++;
                    float btnSize = ImGui::GetFrameHeight();
                    float totalAvail = ImGui::GetContentRegionAvail().x;
                    float labelW = ImGui::CalcTextSize(LanguageManager::GetText("MIN_ZOOM_LOCAL_WAYPOINTS")).x;
                    float sliderW = std::clamp(totalAvail - labelW - btnSize - 16.0f * curScale, 110.0f * curScale, 180.0f * curScale);

                    float minZoom = MapRenderState::minZoomForLocalWaypoints;
                    char minZoomBuf[64];
                    if (minZoom <= 0.001f) {
                        snprintf(minZoomBuf, sizeof(minZoomBuf), "%s", LanguageManager::GetText("MIN_ZOOM_LOCAL_WAYPOINTS_OFF"));
                    } else {
                        snprintf(minZoomBuf, sizeof(minZoomBuf), "%.2fx", minZoom);
                    }

                    ImGui::SetNextItemWidth(sliderW);
                    if (ImGui::SliderFloat("##MinZoomLocalWpSlider", &minZoom, 0.0f, 2.0f, minZoomBuf)) {
                        MapRenderState::minZoomForLocalWaypoints = minZoom;
                        LanguageManager::SaveConfig();
                    }
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s", LanguageManager::GetText("MIN_ZOOM_LOCAL_WAYPOINTS_DESC"));
                    }
                    ImGui::SameLine();
                    if (ImGui::Button("\u21BA##MinZoomLocalWpReset", ImVec2(btnSize, btnSize))) {
                        MapRenderState::minZoomForLocalWaypoints = 0.0f;
                        LanguageManager::SaveConfig();
                    }
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s (%s)", LanguageManager::GetText("RESET"), LanguageManager::GetText("MIN_ZOOM_LOCAL_WAYPOINTS_OFF"));
                    }
                    ImGui::SameLine();
                    ImGui::Text("%s", LanguageManager::GetText("MIN_ZOOM_LOCAL_WAYPOINTS"));
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s", LanguageManager::GetText("MIN_ZOOM_LOCAL_WAYPOINTS_DESC"));
                    }
                }
                if (cat1Match || m_bGrid) {
                    matchCount++;
                    if (ImGui::Checkbox(LanguageManager::GetText("SHOW_CHUNK_GRID"), &MapRenderState::showChunkGrid)) {
                        LanguageManager::SaveConfig();
                    }
                }
                if (cat1Match || m_bFootsteps) {
                    matchCount++;
                    if (ImGui::Checkbox(LanguageManager::GetText("SHOW_FOOTSTEPS"), &MapRenderState::showFootsteps)) {
                        LanguageManager::SaveConfig();
                    }
                }
                if (cat1Match || m_bZoomBtns) {
                    matchCount++;
                    if (ImGui::Checkbox(LanguageManager::GetText("SHOW_ZOOM_BUTTONS"), &MapRenderState::showZoomButtons)) {
                        LanguageManager::SaveConfig();
                    }
                }
                if (cat1Match || m_bArrowCol) {
                    matchCount++;
                    const char* arrowColors[] = {
                        LanguageManager::GetText("COLOR_RED"),
                        LanguageManager::GetText("COLOR_WHITE"),
                        LanguageManager::GetText("COLOR_GREEN"),
                        LanguageManager::GetText("COLOR_BLUE"),
                        LanguageManager::GetText("COLOR_YELLOW"),
                        LanguageManager::GetText("COLOR_PURPLE"),
                        LanguageManager::GetText("COLOR_BLACK"),
                        LanguageManager::GetText("COLOR_CYAN")
                    };
                    int curArrowCol = std::clamp(MapRenderState::playerArrowColor, 0, 7);
                    float btnSize = ImGui::GetFrameHeight();
                    float totalAvail = ImGui::GetContentRegionAvail().x;
                    float labelW = ImGui::CalcTextSize(LanguageManager::GetText("ARROW_COLOR")).x;
                    float comboW = std::clamp(totalAvail - labelW - btnSize - 16.0f * curScale, 110.0f * curScale, 180.0f * curScale);

                    ImGui::SetNextItemWidth(comboW);
                    if (ImGui::Combo("##PlayerArrowColorCombo", &curArrowCol, arrowColors, 8)) {
                        MapRenderState::playerArrowColor = curArrowCol;
                        LanguageManager::SaveConfig();
                    }
                    ImGui::SameLine();
                    if (ImGui::Button("\u21BA##PlayerArrowColorReset", ImVec2(btnSize, btnSize))) {
                        MapRenderState::playerArrowColor = 0;
                        LanguageManager::SaveConfig();
                    }
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s (%s)", LanguageManager::GetText("RESET"), LanguageManager::GetText("COLOR_RED"));
                    }
                    ImGui::SameLine();
                    ImGui::Text("%s", LanguageManager::GetText("ARROW_COLOR"));
                }
                if (cat1Match || m_bArrowScale) {
                    matchCount++;
                    float btnSize = ImGui::GetFrameHeight();
                    float totalAvail = ImGui::GetContentRegionAvail().x;
                    float labelW = ImGui::CalcTextSize(LanguageManager::GetText("PLAYER_ARROW_SCALE")).x;
                    float sliderW = std::clamp(totalAvail - labelW - btnSize - 16.0f * curScale, 110.0f * curScale, 180.0f * curScale);

                    float pScale = MapRenderState::playerArrowScale;
                    ImGui::SetNextItemWidth(sliderW);
                    if (ImGui::SliderFloat("##PlayerArrowScaleBigSlider", &pScale, 0.5f, 2.0f, "%.2fx")) {
                        MapRenderState::playerArrowScale = pScale;
                        LanguageManager::SaveConfig();
                    }
                    ImGui::SameLine();
                    if (ImGui::Button("\u21BA##PlayerArrowScaleBigReset", ImVec2(btnSize, btnSize))) {
                        MapRenderState::playerArrowScale = 1.0f;
                        LanguageManager::SaveConfig();
                    }
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s (1.00x)", LanguageManager::GetText("RESET"));
                    }
                    ImGui::SameLine();
                    ImGui::Text("%s", LanguageManager::GetText("PLAYER_ARROW_SCALE"));
                }

                ImGui::Spacing();
                ImGui::Separator();
                ImGui::Spacing();
            }

            // 2. 地图光影与地形渲染设置 (3D 浮雕 / 坡度 / 深度)
            bool m_sSlopes = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("TERRAIN_SLOPES"), "slope", "坡度", "3d", "浮雕" });
            bool m_sDepth = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("TERRAIN_DEPTH"), "depth", "深度", "高差" });
            bool m_sShortBlocks = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("ADJUST_HEIGHT_SHORT_BLOCKS"), "short", "矮方块", "高度" });
            bool m_sBlockColors = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("BLOCK_COLORS"), "block", "color", "方块颜色" });
            bool m_sBiomeVanilla = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("BIOME_COLORS_IN_VANILLA"), "biome", "群系", "原版" });
            bool m_sLighting = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("MAP_LIGHTING"), "lighting", "光照", "光影" });
            bool m_sGlass = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("DISPLAY_STAINED_GLASS"), "glass", "stained", "染色玻璃" });
            bool m_sFlowers = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("LOAD_FLOWERS"), "flower", "flowers", "花卉", "植物" });
            bool m_sBlending = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("BIOME_BLENDING"), "blend", "blending", "群系过渡", "平滑" });
            bool m_sAnim = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("OPENING_ANIMATION"), "animation", "动画", "过渡" });
            bool cat2Match = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("MAP_SHADING_SETTINGS"), "shading", "terrain", "地形", "光影", "渲染" });

            bool anyCat2 = cat2Match || m_sSlopes || m_sDepth || m_sShortBlocks || m_sBlockColors ||
                           m_sBiomeVanilla || m_sLighting || m_sGlass || m_sFlowers || m_sBlending || m_sAnim;

            if (anyCat2) {
                ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "%s", LanguageManager::GetText("MAP_SHADING_SETTINGS"));
                ImGui::Separator();

                if (cat2Match || m_sSlopes) {
                    matchCount++;
                    const char* slopeModes[] = {
                        LanguageManager::GetText("TERRAIN_SLOPES_DEFAULT_2D"),
                        LanguageManager::GetText("TERRAIN_SLOPES_LEGACY"),
                        LanguageManager::GetText("TERRAIN_SLOPES_DEFAULT_3D")
                    };
                    int curSlopeMode = std::clamp(MapRenderState::terrainSlopes, 0, 2);
                    float btnSize = ImGui::GetFrameHeight();
                    float totalAvail = ImGui::GetContentRegionAvail().x;
                    float labelW = ImGui::CalcTextSize(LanguageManager::GetText("TERRAIN_SLOPES")).x;
                    float comboW = std::clamp(totalAvail - labelW - btnSize - 16.0f * curScale, 120.0f * curScale, 190.0f * curScale);

                    ImGui::SetNextItemWidth(comboW);
                    if (ImGui::Combo("##TerrainSlopesCombo", &curSlopeMode, slopeModes, 3)) {
                        MapRenderState::terrainSlopes = curSlopeMode;
                        MapRenderState::clearGPUCache.store(true);
                        g_mapDataUpdated.store(true);
                        LanguageManager::SaveConfig();
                    }
                    ImGui::SameLine();
                    if (ImGui::Button("\u21BA##TerrainSlopesReset", ImVec2(btnSize, btnSize))) {
                        MapRenderState::terrainSlopes = 2;
                        MapRenderState::clearGPUCache.store(true);
                        g_mapDataUpdated.store(true);
                        LanguageManager::SaveConfig();
                    }
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s (%s)", LanguageManager::GetText("RESET"), LanguageManager::GetText("TERRAIN_SLOPES_DEFAULT_3D"));
                    }
                    ImGui::SameLine();
                    ImGui::Text("%s", LanguageManager::GetText("TERRAIN_SLOPES"));
                }

                if (cat2Match || m_sDepth) {
                    matchCount++;
                    if (ImGui::Checkbox(LanguageManager::GetText("TERRAIN_DEPTH"), &MapRenderState::terrainDepth)) {
                        MapRenderState::clearGPUCache.store(true);
                        g_mapDataUpdated.store(true);
                        LanguageManager::SaveConfig();
                    }
                }

                if (cat2Match || m_sShortBlocks) {
                    matchCount++;
                    if (ImGui::Checkbox(LanguageManager::GetText("ADJUST_HEIGHT_SHORT_BLOCKS"), &MapRenderState::adjustHeightForShortBlocks)) {
                        MapRenderState::clearGPUCache.store(true);
                        g_mapDataUpdated.store(true);
                        LanguageManager::SaveConfig();
                    }
                }

                if (cat2Match || m_sBlockColors || m_sBiomeVanilla) {
                    if (cat2Match || m_sBlockColors) {
                        matchCount++;
                        const char* blockColorModes[] = {
                            LanguageManager::GetText("BLOCK_COLORS_ACCURATE"),
                            LanguageManager::GetText("BLOCK_COLORS_VANILLA")
                        };
                        int curBlockColorMode = std::clamp(MapRenderState::blockColorMode, 0, 1);
                        float btnSize = ImGui::GetFrameHeight();
                        float totalAvail = ImGui::GetContentRegionAvail().x;
                        float labelW = ImGui::CalcTextSize(LanguageManager::GetText("BLOCK_COLORS")).x;
                        float comboW = std::clamp(totalAvail - labelW - btnSize - 16.0f * curScale, 120.0f * curScale, 190.0f * curScale);

                        ImGui::SetNextItemWidth(comboW);
                        if (ImGui::Combo("##BlockColorsCombo", &curBlockColorMode, blockColorModes, 2)) {
                            MapRenderState::blockColorMode = curBlockColorMode;
                            MapRenderState::forceRescan.store(true);
                            LanguageManager::SaveConfig();
                        }
                        ImGui::SameLine();
                        if (ImGui::Button("\u21BA##BlockColorsReset", ImVec2(btnSize, btnSize))) {
                            MapRenderState::blockColorMode = 0;
                            MapRenderState::forceRescan.store(true);
                            LanguageManager::SaveConfig();
                        }
                        if (ImGui::IsItemHovered()) {
                            ImGui::SetTooltip("%s (%s)", LanguageManager::GetText("RESET"), LanguageManager::GetText("BLOCK_COLORS_ACCURATE"));
                        }
                        ImGui::SameLine();
                        ImGui::Text("%s", LanguageManager::GetText("BLOCK_COLORS"));
                    }

                    if (cat2Match || m_sBiomeVanilla) {
                        matchCount++;
                        ImGui::BeginDisabled(MapRenderState::blockColorMode != 1);
                        if (ImGui::Checkbox(LanguageManager::GetText("BIOME_COLORS_IN_VANILLA"), &MapRenderState::biomeColorsInVanilla)) {
                            MapRenderState::forceRescan.store(true);
                            LanguageManager::SaveConfig();
                        }
                        ImGui::EndDisabled();
                    }
                }

                if (cat2Match || m_sLighting) {
                    matchCount++;
                    if (ImGui::Checkbox(LanguageManager::GetText("MAP_LIGHTING"), &MapRenderState::mapLighting)) {
                        MapCacheManager::MarkAllLoadedRegionsDirty();
                        g_mapDataUpdated.store(true);
                        LanguageManager::SaveConfig();
                    }
                }

                if (cat2Match || m_sGlass) {
                    matchCount++;
                    if (ImGui::Checkbox(LanguageManager::GetText("DISPLAY_STAINED_GLASS"), &MapRenderState::displayStainedGlass)) {
                        MapRenderState::forceRescan.store(true);
                        LanguageManager::SaveConfig();
                    }
                }

                if (cat2Match || m_sFlowers) {
                    matchCount++;
                    if (ImGui::Checkbox(LanguageManager::GetText("LOAD_FLOWERS"), &MapRenderState::loadFlowers)) {
                        MapRenderState::forceRescan.store(true);
                        LanguageManager::SaveConfig();
                    }
                }

                if (cat2Match || m_sBlending) {
                    matchCount++;
                    if (ImGui::Checkbox(LanguageManager::GetText("BIOME_BLENDING"), &MapRenderState::biomeBlending)) {
                        MapRenderState::forceRescan.store(true);
                        LanguageManager::SaveConfig();
                    }
                }

                if (cat2Match || m_sAnim) {
                    matchCount++;
                    if (ImGui::Checkbox(LanguageManager::GetText("OPENING_ANIMATION"), &MapRenderState::openingAnimation)) {
                        LanguageManager::SaveConfig();
                    }
                }

                ImGui::Spacing();
                ImGui::Separator();
                ImGui::Spacing();
            }

            // 3. 地图数据源、读写控制与多级缓存架构
            bool m_cLoadChunks = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("LOAD_NEW_CHUNKS"), LanguageManager::GetText("LOAD_NEW_CHUNKS_DESC"), "load", "chunks", "读取新区块" });
            bool m_cUpdateChunks = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("UPDATE_CHUNKS"), LanguageManager::GetText("UPDATE_CHUNKS_DESC"), "update", "chunks", "更新区块" });
            bool m_cWriteDist = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("MAP_WRITING_DISTANCE"), LanguageManager::GetText("MAP_WRITING_DISTANCE_DESC"), "writing", "distance", "写入距离" });
            bool m_cHeightmaps = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("IGNORE_HEIGHTMAPS"), LanguageManager::GetText("IGNORE_HEIGHTMAPS_DESC"), "heightmap", "高度图" });
            bool m_cPyramid = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("MULTI_LEVEL_PYRAMID"), LanguageManager::GetText("MULTI_LEVEL_PYRAMID_DESC"), "pyramid", "多级金字塔", "金字塔" });
            bool m_cMaxRegions = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("MAX_LOADED_REGIONS"), LanguageManager::GetText("MAX_LOADED_REGIONS_DESC"), "max", "region", "驻留", "缓存上限" });
            bool m_cReloadBtns = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("RELOAD_ALL_REGIONS"), LanguageManager::GetText("RELOAD_VIEWED_REGIONS"), LanguageManager::GetText("CONVERT_ALL_REGIONS"), "reload", "convert", "重载", "转换" });
            bool m_syncSave = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("SYNC_WORLD_SAVE_REGIONS"), LanguageManager::GetText("SYNC_WORLD_SAVE_REGIONS_DESC"), "save", "sync", "leveldb", "world", "存档", "同步" });
            bool cat3Match = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("MAP_DATA_CACHE_SETTINGS"), "cache", "data", "数据", "缓存" });

            bool anyCat3 = cat3Match || m_cLoadChunks || m_cUpdateChunks || m_cWriteDist ||
                           m_cHeightmaps || m_cPyramid || m_cMaxRegions || m_cReloadBtns || m_syncSave;

            if (anyCat3) {
                ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "%s", LanguageManager::GetText("MAP_DATA_CACHE_SETTINGS"));
                ImGui::Separator();

                if (cat3Match || m_cLoadChunks) {
                    matchCount++;
                    if (ImGui::Checkbox(LanguageManager::GetText("LOAD_NEW_CHUNKS"), &MapRenderState::g_loadNewChunks)) {
                        LanguageManager::SaveConfig();
                    }
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s", LanguageManager::GetText("LOAD_NEW_CHUNKS_DESC"));
                    }
                }

                if (cat3Match || m_cUpdateChunks) {
                    matchCount++;
                    if (ImGui::Checkbox(LanguageManager::GetText("UPDATE_CHUNKS"), &MapRenderState::g_updateChunks)) {
                        LanguageManager::SaveConfig();
                    }
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s", LanguageManager::GetText("UPDATE_CHUNKS_DESC"));
                    }
                }

                if (cat3Match || m_cWriteDist) {
                    matchCount++;
                    float btnSize = ImGui::GetFrameHeight();
                    float totalAvail = ImGui::GetContentRegionAvail().x;
                    float labelW = ImGui::CalcTextSize(LanguageManager::GetText("MAP_WRITING_DISTANCE")).x;
                    float sliderW = std::clamp(totalAvail - labelW - btnSize - 16.0f * curScale, 110.0f * curScale, 180.0f * curScale);

                    int writeDist = std::clamp(MapRenderState::g_mapWritingDistance, 0, 32);
                    char writeDistFmt[64];
                    if (writeDist == 0) {
                        snprintf(writeDistFmt, sizeof(writeDistFmt), "%s", LanguageManager::GetText("ENTITY_HEIGHT_LIMIT_UNLIMITED"));
                    } else {
                        snprintf(writeDistFmt, sizeof(writeDistFmt), "%d Chunks (%dm)", writeDist, writeDist * 16);
                    }
                    ImGui::SetNextItemWidth(sliderW);
                    if (ImGui::SliderInt("##MapWritingDistSlider", &writeDist, 0, 32, writeDistFmt)) {
                        MapRenderState::g_mapWritingDistance = writeDist;
                        LanguageManager::SaveConfig();
                    }
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s", LanguageManager::GetText("MAP_WRITING_DISTANCE_DESC"));
                    }
                    ImGui::SameLine();
                    if (ImGui::Button("\u21BA##MapWritingDistReset", ImVec2(btnSize, btnSize))) {
                        MapRenderState::g_mapWritingDistance = 0;
                        LanguageManager::SaveConfig();
                    }
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s (%s)", LanguageManager::GetText("RESET"), LanguageManager::GetText("ENTITY_HEIGHT_LIMIT_UNLIMITED"));
                    }
                    ImGui::SameLine();
                    ImGui::Text("%s", LanguageManager::GetText("MAP_WRITING_DISTANCE"));
                }

                if (cat3Match || m_cHeightmaps) {
                    matchCount++;
                    if (ImGui::Checkbox(LanguageManager::GetText("IGNORE_HEIGHTMAPS"), &MapRenderState::g_ignoreHeightmaps)) {
                        MapRenderState::forceRescan.store(true);
                        LanguageManager::SaveConfig();
                    }
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s", LanguageManager::GetText("IGNORE_HEIGHTMAPS_DESC"));
                    }
                }

                if (cat3Match || m_cPyramid) {
                    matchCount++;
                    if (ImGui::Checkbox(LanguageManager::GetText("MULTI_LEVEL_PYRAMID"), &MapRenderState::g_multiLevelPyramid)) {
                        MapRenderState::clearGPUCache.store(true);
                        LanguageManager::SaveConfig();
                    }
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s", LanguageManager::GetText("MULTI_LEVEL_PYRAMID_DESC"));
                    }
                }

                if (cat3Match || m_cMaxRegions) {
                    matchCount++;
                    float btnSize = ImGui::GetFrameHeight();
                    float totalAvail = ImGui::GetContentRegionAvail().x;
                    float labelW = ImGui::CalcTextSize(LanguageManager::GetText("MAX_LOADED_REGIONS")).x;
                    float sliderW = std::clamp(totalAvail - labelW - btnSize - 16.0f * curScale, 110.0f * curScale, 180.0f * curScale);

                    int maxRegions = std::clamp(MapRenderState::g_maxLoadedRegions, 64, 4096);
                    ImGui::SetNextItemWidth(sliderW);
                    if (ImGui::SliderInt("##MaxLoadedRegionsSlider", &maxRegions, 64, 4096, "%d")) {
                        MapRenderState::g_maxLoadedRegions = maxRegions;
                        LanguageManager::SaveConfig();
                    }
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s", LanguageManager::GetText("MAX_LOADED_REGIONS_DESC"));
                    }
                    ImGui::SameLine();
                    if (ImGui::Button("\u21BA##MaxLoadedRegionsReset", ImVec2(btnSize, btnSize))) {
                        MapRenderState::g_maxLoadedRegions = 512;
                        LanguageManager::SaveConfig();
                    }
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s (512)", LanguageManager::GetText("RESET"));
                    }
                    ImGui::SameLine();
                    ImGui::Text("%s", LanguageManager::GetText("MAX_LOADED_REGIONS"));
                }

                // 实时显示当前驻留区域数与跨进程文件锁状态
                {
                    size_t loadedCount = MapCacheManager::GetLoadedRegionCount();
                    bool lockedByOther = MapCacheManager::IsCacheLockedByAnotherProcess();
                    ImGui::TextDisabled(
                        LanguageManager::GetText("CACHE_MEMORY_STATUS"),
                        (int)loadedCount,
                        MapRenderState::g_maxLoadedRegions,
                        lockedByOther ? LanguageManager::GetText("CACHE_LOCK_READONLY") : LanguageManager::GetText("CACHE_LOCK_ACTIVE")
                    );
                }

                ImGui::Spacing();
                if (cat3Match || m_cReloadBtns || m_syncSave) {
                    matchCount++;
                    float availW = ImGui::GetContentRegionAvail().x;
                    float spacing = ImGui::GetStyle().ItemSpacing.x;
                    float halfW = (availW - spacing) * 0.5f;
                    int viewDim = MapRenderState::GetEffectiveViewDimensionId();
                    bool viewIsCave = (viewDim == 1) || (viewDim == 0 && MapRenderState::bigMapOverworldCave);

                    if (ImGui::Button(LanguageManager::GetText("RELOAD_ALL_REGIONS"), ImVec2(halfW, 0))) {
                        int cnt = MapCacheManager::ReloadAllRegions();
                        char buf[256];
                        snprintf(buf, sizeof(buf), LanguageManager::GetText("RELOAD_ALL_REGIONS_DONE"), cnt);
                        MapRenderState::g_regionOpStatusText = buf;
                        MapRenderState::g_regionOpStatusTime = std::chrono::steady_clock::now();
                    }
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s", LanguageManager::GetText("RELOAD_ALL_REGIONS_DESC"));
                    }

                    ImGui::SameLine();
                    if (ImGui::Button(LanguageManager::GetText("RELOAD_VIEWED_REGIONS"), ImVec2(halfW, 0))) {
                        int cnt = MapCacheManager::ReloadViewedRegions(
                            MapRenderState::g_viewedMinRx,
                            MapRenderState::g_viewedMaxRx,
                            MapRenderState::g_viewedMinRz,
                            MapRenderState::g_viewedMaxRz,
                            viewIsCave
                        );
                        char buf[256];
                        snprintf(buf, sizeof(buf), LanguageManager::GetText("RELOAD_VIEWED_REGIONS_DONE"), cnt);
                        MapRenderState::g_regionOpStatusText = buf;
                        MapRenderState::g_regionOpStatusTime = std::chrono::steady_clock::now();
                    }
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s", LanguageManager::GetText("RELOAD_VIEWED_REGIONS_DESC"));
                    }

                    if (ImGui::Button(LanguageManager::GetText("CONVERT_ALL_REGIONS"), ImVec2(availW, 0))) {
                        std::string newId, newName;
                        int copiedFiles = 0;
                        if (MapCacheManager::ConvertAllRegionsToMap(newId, newName, copiedFiles)) {
                            char buf[256];
                            snprintf(buf, sizeof(buf), LanguageManager::GetText("CONVERT_ALL_REGIONS_DONE"), newName.c_str(), copiedFiles);
                            MapRenderState::g_regionOpStatusText = buf;
                            MapRenderState::g_regionOpStatusTime = std::chrono::steady_clock::now();
                        }
                    }
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s", LanguageManager::GetText("CONVERT_ALL_REGIONS_DESC"));
                    }

                    // [新增] 从世界存档同步已探索区域 (LevelDB)
                    auto syncProg = WorldSaveScanner::GetProgress();
                    if (!syncProg.isScanning) {
                        if (ImGui::Button(LanguageManager::GetText("SYNC_WORLD_SAVE_REGIONS"), ImVec2(availW, 0))) {
                            WorldSaveScanner::StartScan();
                        }
                        if (ImGui::IsItemHovered()) {
                            ImGui::SetTooltip("%s", LanguageManager::GetText("SYNC_WORLD_SAVE_REGIONS_DESC"));
                        }
                    } else {
                        float cancelW = 80.0f;
                        float barW = availW - cancelW - spacing;
                        char progBuf[128];
                        snprintf(progBuf, sizeof(progBuf), "%d / %d (%.1f%%)", syncProg.processedChunks, syncProg.totalChunks, syncProg.progressFraction * 100.0f);
                        ImGui::ProgressBar(syncProg.progressFraction, ImVec2(barW, 0), progBuf);
                        ImGui::SameLine();
                        if (ImGui::Button(LanguageManager::GetText("SYNC_WORLD_SAVE_CANCEL"), ImVec2(cancelW, 0))) {
                            WorldSaveScanner::CancelScan();
                        }
                    }

                    if (!syncProg.statusMessage.empty()) {
                        if (syncProg.isScanning) {
                            ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "%s (%.1fs)", syncProg.statusMessage.c_str(), syncProg.elapsedSeconds);
                        } else if (syncProg.isCompleted) {
                            ImGui::TextColored(ImVec4(0.35f, 0.95f, 0.45f, 1.0f), "%s", syncProg.statusMessage.c_str());
                        } else {
                            ImGui::TextColored(ImVec4(1.0f, 0.7f, 0.3f, 1.0f), "%s", syncProg.statusMessage.c_str());
                        }
                    }

                    if (!MapRenderState::g_regionOpStatusText.empty()) {
                        float elapsed = std::chrono::duration<float>(std::chrono::steady_clock::now() - MapRenderState::g_regionOpStatusTime).count();
                        if (elapsed < 6.0f) {
                            ImGui::TextColored(ImVec4(0.35f, 0.95f, 0.45f, 1.0f), "%s", MapRenderState::g_regionOpStatusText.c_str());
                        } else {
                            MapRenderState::g_regionOpStatusText.clear();
                        }
                    }
                }
                ImGui::Spacing();
            }

            // 4. 游戏内 3D 航点与信标光柱渲染
            bool m_3dWp = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("GUI_3D_WAYPOINTS"), LanguageManager::GetText("GUI_3D_WAYPOINTS_DESC"), "3d", "waypoint", "航点" });
            bool m_3dBeacons = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("GUI_3D_NATIVE_BEACONS"), LanguageManager::GetText("GUI_3D_NATIVE_BEACONS_DESC"), "beacon", "beam", "光柱", "信标" });
            bool m_3dLabels = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("GUI_3D_LABELS"), "label", "tag", "名称", "标签", "标牌" });
            bool m_3dDist = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("GUI_3D_DISTANCE"), "distance", "距离" });
            bool m_3dEdge = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("GUI_3D_EDGE_CLAMP"), LanguageManager::GetText("GUI_3D_EDGE_CLAMP_DESC"), "edge", "clamp", "边缘", "吸附", "方向" });
            bool m_3dMaxDist = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("GUI_3D_MAX_DIST"), "distance", "max", "最大距离" });
            bool m_3dScale = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("GUI_3D_SCALE"), "scale", "尺寸", "缩放" });
            bool m_3dDeath = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("GUI_3D_DEATHPOINTS"), "death", "死亡点" });
            bool cat4Match = MatchSettingFilter(s_bigMapSearch, { LanguageManager::GetText("GUI_3D_SETTINGS"), "3d", "航点", "信标" });

            bool anyCat4 = cat4Match || m_3dWp || m_3dBeacons || m_3dLabels || m_3dDist || m_3dEdge || m_3dMaxDist || m_3dScale || m_3dDeath;

            if (anyCat4) {
                ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "%s", LanguageManager::GetText("GUI_3D_SETTINGS"));
                ImGui::Separator();

                if (cat4Match || m_3dWp) {
                    matchCount++;
                    if (ImGui::Checkbox(LanguageManager::GetText("GUI_3D_WAYPOINTS"), &MapRenderState::show3DWaypoints)) {
                        LanguageManager::SaveConfig();
                    }
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s", LanguageManager::GetText("GUI_3D_WAYPOINTS_DESC"));
                    }
                }

                if (MapRenderState::show3DWaypoints) {
                    ImGui::Indent(15.0f * curScale);

                    if (cat4Match || m_3dBeacons) {
                        matchCount++;
                        if (ImGui::Checkbox(LanguageManager::GetText("GUI_3D_NATIVE_BEACONS"), &MapRenderState::useNativeBeaconBeams)) {
                            LanguageManager::SaveConfig();
                        }
                        if (ImGui::IsItemHovered()) {
                            ImGui::SetTooltip("%s", LanguageManager::GetText("GUI_3D_NATIVE_BEACONS_DESC"));
                        }
                    }


                    if (cat4Match || m_3dLabels) {
                        matchCount++;
                        if (ImGui::Checkbox(LanguageManager::GetText("GUI_3D_LABELS"), &MapRenderState::show3DWaypointLabels)) {
                            LanguageManager::SaveConfig();
                        }
                    }

                    if (cat4Match || m_3dDist) {
                        matchCount++;
                        if (ImGui::Checkbox(LanguageManager::GetText("GUI_3D_DISTANCE"), &MapRenderState::show3DWaypointDistance)) {
                            LanguageManager::SaveConfig();
                        }
                    }

                    if (cat4Match || m_3dEdge) {
                        matchCount++;
                        if (ImGui::Checkbox(LanguageManager::GetText("GUI_3D_EDGE_CLAMP"), &MapRenderState::waypoint3DClampToScreen)) {
                            LanguageManager::SaveConfig();
                        }
                        if (ImGui::IsItemHovered()) {
                            ImGui::SetTooltip("%s", LanguageManager::GetText("GUI_3D_EDGE_CLAMP_DESC"));
                        }
                    }

                    if (cat4Match || m_3dDeath) {
                        matchCount++;
                        if (ImGui::Checkbox(LanguageManager::GetText("GUI_3D_DEATHPOINTS"), &MapRenderState::show3DDeathpoints)) {
                            LanguageManager::SaveConfig();
                        }
                    }

                    if (cat4Match || m_3dMaxDist) {
                        matchCount++;
                        float btnSize = ImGui::GetFrameHeight();
                        float totalAvail = ImGui::GetContentRegionAvail().x;
                        float maxLabelW = std::max(ImGui::CalcTextSize(LanguageManager::GetText("GUI_3D_MAX_DIST")).x, ImGui::CalcTextSize(LanguageManager::GetText("GUI_3D_SCALE")).x);
                        float inputDistW = 54.0f * curScale;
                        float sliderW = std::clamp(totalAvail - maxLabelW - btnSize - inputDistW - 24.0f * curScale, 90.0f * curScale, 150.0f * curScale);

                        int maxDist = MapRenderState::waypoint3DMaxDistance;
                        bool distChanged = false;
                        static int s_bmWpDistInput = 5000;
                        static bool s_bmWpDistActive = false;
                        if (!s_bmWpDistActive) {
                            s_bmWpDistInput = maxDist;
                        }

                        char distFmt[64];
                        if (maxDist == 0) {
                            snprintf(distFmt, sizeof(distFmt), "%s", LanguageManager::GetText("GUI_3D_MAX_DIST_UNLIMITED"));
                        } else {
                            snprintf(distFmt, sizeof(distFmt), "%d m", maxDist);
                        }

                        ImGui::SetNextItemWidth(sliderW);
                        if (ImGui::SliderInt("##Waypoint3DMaxDistSlider", &maxDist, 0, 10000, distFmt)) {
                            s_bmWpDistInput = maxDist;
                            distChanged = true;
                        }
                        ImGui::SameLine();
                        ImGui::SetNextItemWidth(inputDistW);
                        ImGui::InputInt("##Waypoint3DMaxDistInput", &s_bmWpDistInput, 0, 0);
                        if (ImGui::IsItemHovered()) {
                            ImGui::SetTooltip("%s (0 - 10000m, 0 = %s)", LanguageManager::GetText("GUI_3D_MAX_DIST"), LanguageManager::GetText("GUI_3D_MAX_DIST_UNLIMITED"));
                        }
                        bool isDistActive = ImGui::IsItemActive();
                        bool isDistDeactivated = ImGui::IsItemDeactivated();
                        bool isDistEnter = ImGui::IsItemFocused() && (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter));
                        if (isDistActive) {
                            s_bmWpDistActive = true;
                        }
                        if ((s_bmWpDistActive && (isDistDeactivated || !isDistActive)) || isDistEnter) {
                            s_bmWpDistActive = false;
                            int clampedVal = std::clamp(s_bmWpDistInput, 0, 10000);
                            if (clampedVal != MapRenderState::waypoint3DMaxDistance) {
                                maxDist = clampedVal;
                                distChanged = true;
                            }
                            s_bmWpDistInput = maxDist;
                        }

                        ImGui::SameLine();
                        if (ImGui::Button("\u21BA##Waypoint3DMaxDistReset", ImVec2(btnSize, btnSize))) {
                            maxDist = 5000;
                            s_bmWpDistInput = maxDist;
                            distChanged = true;
                        }
                        if (ImGui::IsItemHovered()) {
                            ImGui::SetTooltip("%s (5000m)", LanguageManager::GetText("RESET"));
                        }
                        ImGui::SameLine();
                        ImGui::Text("%s", LanguageManager::GetText("GUI_3D_MAX_DIST"));

                        if (distChanged) {
                            MapRenderState::waypoint3DMaxDistance = maxDist;
                            LanguageManager::SaveConfig();
                        }
                    }

                    if (cat4Match || m_3dScale) {
                        matchCount++;
                        float btnSize = ImGui::GetFrameHeight();
                        float totalAvail = ImGui::GetContentRegionAvail().x;
                        float maxLabelW = std::max(ImGui::CalcTextSize(LanguageManager::GetText("GUI_3D_MAX_DIST")).x, ImGui::CalcTextSize(LanguageManager::GetText("GUI_3D_SCALE")).x);
                        float inputScaleW = 54.0f * curScale;
                        float sliderW = std::clamp(totalAvail - maxLabelW - btnSize - inputScaleW - 24.0f * curScale, 90.0f * curScale, 150.0f * curScale);

                        float wp3dScale = MapRenderState::waypoint3DScale;
                        bool scaleChanged = false;
                        static float s_bmWpScaleInput = 1.00f;
                        static bool s_bmWpScaleActive = false;
                        if (!s_bmWpScaleActive) {
                            s_bmWpScaleInput = wp3dScale;
                        }

                        ImGui::SetNextItemWidth(sliderW);
                        if (ImGui::SliderFloat("##Waypoint3DScaleSlider", &wp3dScale, 0.50f, 2.00f, "%.2fx")) {
                            s_bmWpScaleInput = wp3dScale;
                            scaleChanged = true;
                        }
                        ImGui::SameLine();
                        ImGui::SetNextItemWidth(inputScaleW);
                        ImGui::InputFloat("##Waypoint3DScaleInput", &s_bmWpScaleInput, 0.0f, 0.0f, "%.2f");
                        if (ImGui::IsItemHovered()) {
                            ImGui::SetTooltip("%s (0.50x - 2.00x)", LanguageManager::GetText("GUI_3D_SCALE"));
                        }
                        bool isScaleActive = ImGui::IsItemActive();
                        bool isScaleDeactivated = ImGui::IsItemDeactivated();
                        bool isScaleEnter = ImGui::IsItemFocused() && (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter));
                        if (isScaleActive) {
                            s_bmWpScaleActive = true;
                        }
                        if ((s_bmWpScaleActive && (isScaleDeactivated || !isScaleActive)) || isScaleEnter) {
                            s_bmWpScaleActive = false;
                            float clampedVal = std::clamp(s_bmWpScaleInput, 0.50f, 2.00f);
                            if (std::abs(clampedVal - MapRenderState::waypoint3DScale) > 0.001f) {
                                wp3dScale = clampedVal;
                                scaleChanged = true;
                            }
                            s_bmWpScaleInput = wp3dScale;
                        }

                        ImGui::SameLine();
                        if (ImGui::Button("\u21BA##Waypoint3DScaleReset", ImVec2(btnSize, btnSize))) {
                            wp3dScale = 1.00f;
                            s_bmWpScaleInput = wp3dScale;
                            scaleChanged = true;
                        }
                        if (ImGui::IsItemHovered()) {
                            ImGui::SetTooltip("%s (1.00x)", LanguageManager::GetText("RESET"));
                        }
                        ImGui::SameLine();
                        ImGui::Text("%s", LanguageManager::GetText("GUI_3D_SCALE"));

                        if (scaleChanged) {
                            MapRenderState::waypoint3DScale = wp3dScale;
                            LanguageManager::SaveConfig();
                        }
                    }

                    ImGui::Unindent(15.0f * curScale);
                }

                ImGui::Spacing();
                ImGui::Separator();
                ImGui::Spacing();
            }

            // 5. 特殊辅助网格与边界覆盖层
            SpecialGridManager::RenderSettingsCategory(matchCount, s_bigMapSearch, curScale);

            // 6. 底层数据持久化与细节体验
            DatabaseManager::RenderSettingsCategory(matchCount, s_bigMapSearch, curScale);

            // 搜索结果统计与无结果提示
            if (hasSearch) {
                if (matchCount > 0) {
                    ImGui::Separator();
                    ImGui::TextColored(ImVec4(0.45f, 0.85f, 0.55f, 0.85f), LanguageManager::GetText("SEARCH_MATCH_COUNT"), matchCount);
                } else {
                    ImGui::Spacing();
                    ImGui::TextColored(ImVec4(0.95f, 0.65f, 0.25f, 1.0f), "%s", LanguageManager::GetText("SEARCH_NO_RESULTS"));
                    ImGui::Spacing();
                    if (ImGui::Button(LanguageManager::GetText("CLEAR_SEARCH"))) {
                        s_bigMapSearch[0] = '\0';
                    }
                }
                ImGui::Spacing();
            }
        }
        ImGui::End();
    }

    struct WaypointColorPreset {
        const char* nameKey;
        float r, g, b;
    };

    inline void RenderWaypointColorPresets(const char* idPrefix, float col[3], int rgb[3], float curScale) {
        static const WaypointColorPreset kPresets[16] = {
            {"COLOR_RED",        0.95f, 0.25f, 0.25f},
            {"COLOR_ORANGE",     1.00f, 0.55f, 0.10f},
            {"COLOR_YELLOW",     1.00f, 0.88f, 0.15f},
            {"COLOR_LIME",       0.45f, 0.85f, 0.15f},
            {"COLOR_GREEN",      0.15f, 0.68f, 0.25f},
            {"COLOR_CYAN",       0.10f, 0.85f, 0.85f},
            {"COLOR_LIGHT_BLUE", 0.25f, 0.65f, 1.00f},
            {"COLOR_BLUE",       0.20f, 0.38f, 0.95f},
            {"COLOR_PURPLE",     0.65f, 0.25f, 0.92f},
            {"COLOR_MAGENTA",    0.90f, 0.25f, 0.80f},
            {"COLOR_PINK",       0.98f, 0.55f, 0.72f},
            {"COLOR_BROWN",      0.55f, 0.35f, 0.20f},
            {"COLOR_WHITE",      1.00f, 1.00f, 1.00f},
            {"COLOR_LIGHT_GRAY", 0.72f, 0.74f, 0.78f},
            {"COLOR_GRAY",       0.42f, 0.44f, 0.48f},
            {"COLOR_BLACK",      0.15f, 0.16f, 0.18f}
        };

        ImGui::Spacing();
        ImGui::Text("%s:", LanguageManager::GetText("WP_COLOR_PRESETS"));
        ImGui::SameLine();
        char randBtnId[64];
        snprintf(randBtnId, sizeof(randBtnId), "%s##%s_rand", LanguageManager::GetText("WP_COLOR_RANDOM"), idPrefix);
        PushOreButtonStyle(OreButtonKind::Default);
        if (ImGui::SmallButton(randBtnId)) {
            int rIdx = (int)(rand() % 16);
            col[0] = kPresets[rIdx].r;
            col[1] = kPresets[rIdx].g;
            col[2] = kPresets[rIdx].b;
            rgb[0] = (int)(col[0] * 255.0f);
            rgb[1] = (int)(col[1] * 255.0f);
            rgb[2] = (int)(col[2] * 255.0f);
        }
        PopOreButtonStyle();
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("%s", LanguageManager::GetText("WP_COLOR_RANDOM"));
        }

        float swatchSz = 22.0f * curScale;
        float swatchSpacing = 4.0f * curScale;
        ImDrawList* drawList = ImGui::GetWindowDrawList();

        for (int row = 0; row < 2; ++row) {
            for (int colIdx = 0; colIdx < 8; ++colIdx) {
                int idx = row * 8 + colIdx;
                const auto& p = kPresets[idx];
                if (colIdx > 0) ImGui::SameLine(0.0f, swatchSpacing);

                char btnId[64];
                snprintf(btnId, sizeof(btnId), "##%s_cp_%d", idPrefix, idx);

                float dr = std::abs(col[0] - p.r);
                float dg = std::abs(col[1] - p.g);
                float db = std::abs(col[2] - p.b);
                bool isCurrent = (dr < 0.04f && dg < 0.04f && db < 0.04f);

                if (ImGui::ColorButton(btnId, ImVec4(p.r, p.g, p.b, 1.0f), ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoAlpha, ImVec2(swatchSz, swatchSz))) {
                    col[0] = p.r;
                    col[1] = p.g;
                    col[2] = p.b;
                    rgb[0] = (int)(col[0] * 255.0f);
                    rgb[1] = (int)(col[1] * 255.0f);
                    rgb[2] = (int)(col[2] * 255.0f);
                }

                ImVec2 bMin = ImGui::GetItemRectMin();
                ImVec2 bMax = ImGui::GetItemRectMax();

                // 若当前选为此预设颜色，绘制醒目的高亮边框与中心对比圆点
                if (isCurrent) {
                    drawList->AddRect(ImVec2(bMin.x - 1.5f * curScale, bMin.y - 1.5f * curScale),
                                      ImVec2(bMax.x + 1.5f * curScale, bMax.y + 1.5f * curScale),
                                      IM_COL32(255, 255, 255, 255), 3.0f * curScale, 0, 2.0f * curScale);
                    drawList->AddRect(ImVec2(bMin.x - 2.5f * curScale, bMin.y - 2.5f * curScale),
                                      ImVec2(bMax.x + 2.5f * curScale, bMax.y + 2.5f * curScale),
                                      IM_COL32(0, 0, 0, 180), 3.0f * curScale, 0, 1.0f * curScale);
                    ImVec2 ctr((bMin.x + bMax.x) * 0.5f, (bMin.y + bMax.y) * 0.5f);
                    float lum = p.r * 0.299f + p.g * 0.587f + p.b * 0.114f;
                    ImU32 dotCol = (lum > 0.65f) ? IM_COL32(20, 20, 20, 240) : IM_COL32(255, 255, 255, 240);
                    drawList->AddCircleFilled(ctr, 2.8f * curScale, dotCol, 12);
                }

                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("%s\nRGB: %d, %d, %d",
                        LanguageManager::GetText(p.nameKey),
                        (int)(p.r * 255.0f), (int)(p.g * 255.0f), (int)(p.b * 255.0f));
                }
            }
        }
        ImGui::Spacing();
    }

    inline void RenderEditModal(const char* modalId, std::string& wpId, bool& trigger) {
        if (trigger) {
            ImGui::OpenPopup(modalId);
            trigger = false;
        }

        float curScale = MapRenderState::globalUIScale;
        if (curScale < 0.1f) curScale = 1.0f;

        bool isOpen = true;
        // 传入 &isOpen 以在右上角渲染出打叉关闭按钮
        if (ImGui::BeginPopupModal(modalId, &isOpen, ImGuiWindowFlags_AlwaysAutoResize)) {
            if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
                isOpen = false;
                ImGui::CloseCurrentPopup();
                NativeIME::Close();
            }
            static char nameBuf[256] = "";
            static int  pos[3]      = {0, 0, 0};
            static float col[3]     = {1.0f, 1.0f, 1.0f};
            static int  rgb[3]      = {255, 255, 255};
            static bool showOnMap   = true;
            static bool isPinned    = false;
            static bool showBeaconBeam = true;
            static char folderBuf[128] = "";
            static std::string setChoice = "gui.chiyan_default";
            static int  isCaveChoice = -1;
            static int  targetDimChoice = 0;
            static bool initialized = false;

            Waypoint targetWp;
            bool found = false;
            {
                std::lock_guard<std::mutex> lock(WaypointManager::g_wpMutex);
                for (auto& w : WaypointManager::g_waypoints) {
                    if (w.id == wpId) { targetWp = w; found = true; break; }
                }
            }

            if (!found) {
                ImGui::CloseCurrentPopup();
            } else {
                if (!initialized) {
                    snprintf(nameBuf, sizeof(nameBuf), "%s", targetWp.name.c_str());
                    pos[0] = targetWp.x; pos[1] = targetWp.y; pos[2] = targetWp.z;
                    col[0] = targetWp.r; col[1] = targetWp.g; col[2] = targetWp.b;
                    rgb[0] = (int)(col[0] * 255.0f);
                    rgb[1] = (int)(col[1] * 255.0f);
                    rgb[2] = (int)(col[2] * 255.0f);
                    showOnMap = targetWp.enabled;
                    isPinned = targetWp.pinned;
                    showBeaconBeam = targetWp.showBeaconBeam;
                    targetDimChoice = (targetWp.dimId >= 0 && targetWp.dimId < 3) ? targetWp.dimId : 0;
                    isCaveChoice = targetWp.isCave;
                    snprintf(folderBuf, sizeof(folderBuf), "%s", targetWp.folder.c_str());
                    setChoice = targetWp.set.empty() ? "gui.chiyan_default" : targetWp.set;
                    initialized = true;
                }

                ImGui::PushItemWidth(210.0f * curScale);
                InputTextWithIME("##EditWPInput", nameBuf, sizeof(nameBuf));
                ImGui::PopItemWidth();
                ImGui::SameLine();
                ImGui::Text("%s", LanguageManager::GetText("WP_NAME"));

                ImGui::InputInt3("X / Y / Z", pos);
                ImGui::SameLine();
                if (ImGui::Button(LanguageManager::GetText("WP_CONVERT_COORDS_8X"))) {
                    if (targetDimChoice == 1) {
                        pos[0] *= 8;
                        pos[2] *= 8;
                        targetDimChoice = 0;
                    } else if (targetDimChoice == 0) {
                        pos[0] /= 8;
                        pos[2] /= 8;
                        targetDimChoice = 1;
                        isCaveChoice = -1;
                    }
                }
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("%s", LanguageManager::GetText("WP_CONVERT_COORDS_8X_DESC"));
                }
                if (ImGui::ColorEdit3(LanguageManager::GetText("WP_COLOR"), col)) {
                    rgb[0] = (int)(col[0] * 255.0f);
                    rgb[1] = (int)(col[1] * 255.0f);
                    rgb[2] = (int)(col[2] * 255.0f);
                }
                if (ImGui::InputInt3("R / G / B", rgb)) {
                    rgb[0] = rgb[0] < 0 ? 0 : (rgb[0] > 255 ? 255 : rgb[0]);
                    rgb[1] = rgb[1] < 0 ? 0 : (rgb[1] > 255 ? 255 : rgb[1]);
                    rgb[2] = rgb[2] < 0 ? 0 : (rgb[2] > 255 ? 255 : rgb[2]);
                    col[0] = (float)rgb[0] / 255.0f;
                    col[1] = (float)rgb[1] / 255.0f;
                    col[2] = (float)rgb[2] / 255.0f;
                }
                RenderWaypointColorPresets("EditWP", col, rgb, curScale);

                // 文件夹输入与选择
                ImGui::PushItemWidth(210.0f * curScale);
                InputTextWithIME("##EditWPFolder", folderBuf, sizeof(folderBuf));
                ImGui::PopItemWidth();
                ImGui::SameLine();
                ImGui::Text("%s", LanguageManager::GetText("WP_FOLDER"));

                auto existingFolders = WaypointManager::GetFolders();
                if (!existingFolders.empty()) {
                    std::string fPreview = folderBuf[0] ? folderBuf : LanguageManager::GetText("WP_FOLDER_NONE");
                    ImGui::PushItemWidth(180.0f * curScale);
                    if (ImGui::BeginCombo("##EditWPFolderCombo", fPreview.c_str())) {
                        if (ImGui::Selectable(LanguageManager::GetText("WP_FOLDER_NONE"), folderBuf[0] == '\0')) {
                            folderBuf[0] = '\0';
                        }
                        for (const auto& ef : existingFolders) {
                            bool isSel = (ef == folderBuf);
                            if (ImGui::Selectable(ef.c_str(), isSel)) {
                                snprintf(folderBuf, sizeof(folderBuf), "%s", ef.c_str());
                            }
                        }
                        ImGui::EndCombo();
                    }
                    ImGui::PopItemWidth();
                }

                // 集合选择下拉框
                {
                    auto existingSets = WaypointManager::GetWaypointSets();
                    std::string setPreview = WaypointManager::GetWaypointSetDisplayName(setChoice);
                    ImGui::PushItemWidth(180.0f * curScale);
                    if (ImGui::BeginCombo("##EditWPSetCombo", setPreview.c_str())) {
                        for (const auto& s : existingSets) {
                            bool isSel = (s == setChoice);
                            std::string sDisp = WaypointManager::GetWaypointSetDisplayName(s);
                            if (ImGui::Selectable(sDisp.c_str(), isSel)) {
                                setChoice = s;
                            }
                        }
                        ImGui::EndCombo();
                    }
                    ImGui::PopItemWidth();
                    ImGui::SameLine();
                    ImGui::Text("%s", LanguageManager::GetText("WP_SET"));
                }

                ImGui::Checkbox(LanguageManager::GetText("WP_SHOW_ON_MAP"), &showOnMap);
                ImGui::SameLine(180.0f * curScale);
                ImGui::Checkbox(LanguageManager::GetText("WP_PIN"), &isPinned);

                // 维度选择下拉框 (主世界 / 下界 / 末地)
                const char* dimPreview = LanguageManager::GetText(
                    targetDimChoice == 1 ? "WP_TAB_NETHER" :
                    targetDimChoice == 2 ? "WP_TAB_END" : "WP_TAB_OVERWORLD");
                ImGui::PushItemWidth(180.0f * curScale);
                if (ImGui::BeginCombo("##EditWPDimCombo", dimPreview)) {
                    if (ImGui::Selectable(LanguageManager::GetText("WP_TAB_OVERWORLD"), targetDimChoice == 0)) {
                        targetDimChoice = 0;
                    }
                    if (ImGui::Selectable(LanguageManager::GetText("WP_TAB_NETHER"), targetDimChoice == 1)) {
                        targetDimChoice = 1;
                        isCaveChoice = -1;
                    }
                    if (ImGui::Selectable(LanguageManager::GetText("WP_TAB_END"), targetDimChoice == 2)) {
                        targetDimChoice = 2;
                        isCaveChoice = -1;
                    }
                    ImGui::EndCombo();
                }
                ImGui::PopItemWidth();
                ImGui::SameLine();
                ImGui::Text("%s", LanguageManager::GetText("SEED_MAP_DIMENSION"));

                // 主世界层级选择下拉框 (自动判定 / 地表地图 / 洞穴地图)
                if (targetDimChoice == 0) {
                    const char* layerPreview = LanguageManager::GetText(
                        isCaveChoice == 0 ? "WP_LAYER_SURFACE" :
                        isCaveChoice == 1 ? "WP_LAYER_CAVE" : "WP_LAYER_AUTO");
                    ImGui::PushItemWidth(180.0f * curScale);
                    if (ImGui::BeginCombo("##EditWPLayerCombo", layerPreview)) {
                        if (ImGui::Selectable(LanguageManager::GetText("WP_LAYER_AUTO"), isCaveChoice == -1)) {
                            isCaveChoice = -1;
                        }
                        if (ImGui::Selectable(LanguageManager::GetText("WP_LAYER_SURFACE"), isCaveChoice == 0)) {
                            isCaveChoice = 0;
                        }
                        if (ImGui::Selectable(LanguageManager::GetText("WP_LAYER_CAVE"), isCaveChoice == 1)) {
                            isCaveChoice = 1;
                        }
                        ImGui::EndCombo();
                    }
                    ImGui::PopItemWidth();
                    ImGui::SameLine();
                    ImGui::Text("%s", LanguageManager::GetText("WP_LAYER"));
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s", LanguageManager::GetText("WP_LAYER_TOOLTIP"));
                    }
                }

                ImGui::Checkbox(LanguageManager::GetText("WP_SHOW_BEACON_BEAM"), &showBeaconBeam);
                ImGui::Spacing();
                if (ImGui::Button(LanguageManager::GetText("WP_SAVE"), ImVec2(120.0f * curScale, 0))) {
                    int8_t finalCaveChoice = (targetDimChoice == 0) ? (int8_t)isCaveChoice : -1;
                    WaypointManager::UpdateWaypoint(wpId, nameBuf, pos[0], pos[1], pos[2], col[0], col[1], col[2], showOnMap, isPinned, folderBuf, finalCaveChoice, targetDimChoice, setChoice, showBeaconBeam);
                    ImGui::CloseCurrentPopup();
                    initialized = false;
                    NativeIME::Close();
                }
                ImGui::SameLine();
                if (ImGui::Button(LanguageManager::GetText("WP_CANCEL"), ImVec2(120.0f * curScale, 0))) {
                    ImGui::CloseCurrentPopup();
                    initialized = false;
                    NativeIME::Close();
                }
            }

            // 状态联动：如果玩家点击了右上角的 [X] 打叉按钮
            if (!isOpen) {
                ImGui::CloseCurrentPopup();
                initialized = false;
                NativeIME::Close();
            }

            ImGui::EndPopup();
        }
    }

    inline std::optional<ChiyanMap::WorldGen::BlockRect> g_seedMapVisibleBounds;
    inline std::optional<ChiyanMap::WorldGen::Dimension> g_seedMapVisibleDimension;

    inline const char* SeedMapDimensionText(ChiyanMap::WorldGen::Dimension dimension) {
        switch (dimension) {
        case ChiyanMap::WorldGen::Dimension::Overworld: return LanguageManager::GetText("DIM_OVERWORLD");
        case ChiyanMap::WorldGen::Dimension::Nether: return LanguageManager::GetText("DIM_NETHER");
        case ChiyanMap::WorldGen::Dimension::End: return LanguageManager::GetText("DIM_END");
        }
        return LanguageManager::GetText("DIM_UNKNOWN");
    }

    inline const char* SeedMapLayerTextKey(ChiyanMap::WorldGen::LayerId layer) {
        using ChiyanMap::WorldGen::LayerId;
        switch (layer) {
        case LayerId::Village: return "SEED_MAP_LAYER_VILLAGE";
        case LayerId::PillagerOutpost: return "SEED_MAP_LAYER_PILLAGER_OUTPOST";
        case LayerId::DesertPyramid: return "SEED_MAP_LAYER_DESERT_PYRAMID";
        case LayerId::JungleTemple: return "SEED_MAP_LAYER_JUNGLE_TEMPLE";
        case LayerId::SwampHut: return "SEED_MAP_LAYER_SWAMP_HUT";
        case LayerId::Igloo: return "SEED_MAP_LAYER_IGLOO";
        case LayerId::WoodlandMansion: return "SEED_MAP_LAYER_WOODLAND_MANSION";
        case LayerId::OceanMonument: return "SEED_MAP_LAYER_OCEAN_MONUMENT";
        case LayerId::OceanRuin: return "SEED_MAP_LAYER_OCEAN_RUIN";
        case LayerId::Shipwreck: return "SEED_MAP_LAYER_SHIPWRECK";
        case LayerId::BuriedTreasure: return "SEED_MAP_LAYER_BURIED_TREASURE";
        case LayerId::RuinedPortal: return "SEED_MAP_LAYER_RUINED_PORTAL";
        case LayerId::RuinedPortalNether: return "SEED_MAP_LAYER_RUINED_PORTAL_NETHER";
        case LayerId::Stronghold: return "SEED_MAP_LAYER_STRONGHOLD";
        case LayerId::Mineshaft: return "SEED_MAP_LAYER_MINESHAFT";
        case LayerId::AncientCity: return "SEED_MAP_LAYER_ANCIENT_CITY";
        case LayerId::TrailRuins: return "SEED_MAP_LAYER_TRAIL_RUINS";
        case LayerId::TrialChambers: return "SEED_MAP_LAYER_TRIAL_CHAMBERS";
        case LayerId::NetherFortress: return "SEED_MAP_LAYER_NETHER_FORTRESS";
        case LayerId::BastionRemnant: return "SEED_MAP_LAYER_BASTION_REMNANT";
        case LayerId::NetherFossil: return "SEED_MAP_LAYER_NETHER_FOSSIL";
        case LayerId::EndCity: return "SEED_MAP_LAYER_END_CITY";
        case LayerId::EndGateway: return "SEED_MAP_LAYER_END_GATEWAY";
        case LayerId::OverworldBiomes: return "SEED_MAP_LAYER_OVERWORLD_BIOMES";
        case LayerId::NetherBiomes: return "SEED_MAP_LAYER_NETHER_BIOMES";
        case LayerId::EndBiomes: return "SEED_MAP_LAYER_END_BIOMES";
        case LayerId::SlimeChunks: return "SEED_MAP_LAYER_SLIME_CHUNKS";
        case LayerId::OverworldOres: return "SEED_MAP_LAYER_OVERWORLD_ORES";
        case LayerId::NetherOres: return "SEED_MAP_LAYER_NETHER_ORES";
        case LayerId::OverworldUndergroundFeatures: return "SEED_MAP_LAYER_UNDERGROUND_FEATURES";
        case LayerId::DungeonSpawner: return "SEED_MAP_LAYER_DUNGEON_SPAWNER";
        case LayerId::WorldSpawn: return "SEED_MAP_LAYER_WORLD_SPAWN";
        case LayerId::MushroomFields: return "SEED_MAP_LAYER_MUSHROOM_FIELDS";
        case LayerId::CherryGrove: return "SEED_MAP_LAYER_CHERRY_GROVE";
        case LayerId::Badlands: return "SEED_MAP_LAYER_BADLANDS";
        case LayerId::IceSpikes: return "SEED_MAP_LAYER_ICE_SPIKES";
        case LayerId::MangroveSwamp: return "SEED_MAP_LAYER_MANGROVE_SWAMP";
        case LayerId::PaleGarden: return "SEED_MAP_LAYER_PALE_GARDEN";
        case LayerId::SoulSandValley: return "SEED_MAP_LAYER_SOUL_SAND_VALLEY";
        case LayerId::CrimsonForest: return "SEED_MAP_LAYER_CRIMSON_FOREST";
        case LayerId::WarpedForest: return "SEED_MAP_LAYER_WARPED_FOREST";
        case LayerId::BasaltDeltas: return "SEED_MAP_LAYER_BASALT_DELTAS";
        case LayerId::EndSmallIslands: return "SEED_MAP_LAYER_END_SMALL_ISLANDS";
        case LayerId::EndMidlands: return "SEED_MAP_LAYER_END_MIDLANDS";
        case LayerId::EndHighlands: return "SEED_MAP_LAYER_END_HIGHLANDS";
        case LayerId::EndBarrens: return "SEED_MAP_LAYER_END_BARRENS";
        case LayerId::AbandonedCamp: return "SEED_MAP_LAYER_ABANDONED_CAMP";
        case LayerId::SulfurCaves: return "SEED_MAP_LAYER_SULFUR_CAVES";
        case LayerId::DappledForest: return "SEED_MAP_LAYER_DAPPLED_FOREST";
        }
        return "SEED_MAP_UNKNOWN_LAYER";
    }

    inline const char* SeedMapLayerText(ChiyanMap::WorldGen::LayerId layer) {
        return LanguageManager::GetText(SeedMapLayerTextKey(layer));
    }

    inline const char* SeedMapLayerDetailTextKey(ChiyanMap::WorldGen::LayerId layer) {
        using ChiyanMap::WorldGen::LayerId;
        switch (layer) {
        case LayerId::Village:
            return "SEED_MAP_DETAIL_VILLAGE";
        case LayerId::DesertPyramid:
        case LayerId::JungleTemple:
        case LayerId::WoodlandMansion:
            return "SEED_MAP_DETAIL_SURFACE_HEIGHT";
        case LayerId::Stronghold:
            return "SEED_MAP_DETAIL_STRONGHOLD";
        case LayerId::Mineshaft:
            return "SEED_MAP_DETAIL_MINESHAFT";
        case LayerId::NetherFossil:
            return "SEED_MAP_DETAIL_NO_FIXTURE";
        case LayerId::EndGateway:
            return "SEED_MAP_DETAIL_END_GATEWAY";
        case LayerId::OverworldBiomes:
        case LayerId::NetherBiomes:
        case LayerId::EndBiomes:
            return "SEED_MAP_DETAIL_BIOME_NOISE";
        case LayerId::SlimeChunks:
            return "SEED_MAP_DETAIL_SLIME_CHUNKS";
        case LayerId::OverworldOres:
        case LayerId::NetherOres:
            return "SEED_MAP_DETAIL_ORES";
        case LayerId::OverworldUndergroundFeatures:
            return "SEED_MAP_DETAIL_UNDERGROUND";
        case LayerId::DungeonSpawner:
            return "SEED_MAP_DETAIL_DUNGEON";
        case LayerId::WorldSpawn:
            return "SEED_MAP_DETAIL_WORLD_SPAWN";
        case LayerId::MushroomFields:
        case LayerId::CherryGrove:
        case LayerId::Badlands:
        case LayerId::IceSpikes:
        case LayerId::MangroveSwamp:
        case LayerId::PaleGarden:
        case LayerId::SulfurCaves:
        case LayerId::DappledForest:
            return "SEED_MAP_DETAIL_RARE_BIOME";
        case LayerId::SoulSandValley:
        case LayerId::CrimsonForest:
        case LayerId::WarpedForest:
        case LayerId::BasaltDeltas:
            return "SEED_MAP_DETAIL_NETHER_BIOME";
        case LayerId::EndSmallIslands:
        case LayerId::EndMidlands:
        case LayerId::EndHighlands:
        case LayerId::EndBarrens:
            return "SEED_MAP_DETAIL_END_BIOME";
        default:
            return "SEED_MAP_DETAIL_AWAITS_FIXTURE";
        }
    }

    inline const char* SeedMapLayerDetailText(ChiyanMap::WorldGen::LayerId layer) {
        return LanguageManager::GetText(SeedMapLayerDetailTextKey(layer));
    }

    inline ImU32 SeedMapMarkerColor(ChiyanMap::WorldGen::LayerId layer) {
        if (const auto* icon = ChiyanMap::SeedMapIcons::FindIcon(layer)) {
            return IM_COL32(icon->accent.r, icon->accent.g, icon->accent.b, 255);
        }
        using ChiyanMap::WorldGen::LayerId;
        switch (layer) {
        case LayerId::OverworldBiomes:
        case LayerId::NetherBiomes:
        case LayerId::EndBiomes:
            return IM_COL32(64, 196, 112, 255);
        case LayerId::SlimeChunks:
            return IM_COL32(105, 214, 99, 255);
        case LayerId::OverworldOres:
        case LayerId::NetherOres:
            return IM_COL32(235, 186, 68, 255);
        case LayerId::OverworldUndergroundFeatures:
        case LayerId::DungeonSpawner:
            return IM_COL32(178, 112, 228, 255);
        case LayerId::WorldSpawn:
            return IM_COL32(240, 240, 240, 255);
        default:
            return IM_COL32(74, 146, 226, 255);
        }
    }

    inline ImVec4 SeedMapMarkerColorFloat(ChiyanMap::WorldGen::LayerId layer) {
        const ImVec4 color = ImGui::ColorConvertU32ToFloat4(SeedMapMarkerColor(layer));
        return ImVec4(color.x, color.y, color.z, 1.0f);
    }

    inline ImU32 SeedMapIconColor(ChiyanMap::SeedMapIcons::IconColor color) {
        return IM_COL32(color.r, color.g, color.b, 255);
    }

    inline void DrawSeedMapIcon(
        ImDrawList* drawList,
        ChiyanMap::WorldGen::LayerId layer,
        ImVec2 topLeft,
        float size
    ) {
        const auto* icon = ChiyanMap::SeedMapIcons::FindIcon(layer);
        if (icon == nullptr) {
            const float fallbackHalf = std::max(2.0f, size * 0.125f);
            const ImVec2 center(topLeft.x + size * 0.5f, topLeft.y + size * 0.5f);
            drawList->AddRectFilled(
                ImVec2(center.x - fallbackHalf, center.y - fallbackHalf),
                ImVec2(center.x + fallbackHalf, center.y + fallbackHalf),
                SeedMapMarkerColor(layer)
            );
            return;
        }

        const float pixelScale = size / static_cast<float>(ChiyanMap::SeedMapIcons::kIconSizePixels);
        for (const auto& pixel : icon->pixels) {
            const ImVec2 pixelMin(
                topLeft.x + static_cast<float>(pixel.x) * pixelScale,
                topLeft.y + static_cast<float>(pixel.y) * pixelScale
            );
            drawList->AddRectFilled(
                pixelMin,
                ImVec2(
                    pixelMin.x + static_cast<float>(pixel.width) * pixelScale,
                    pixelMin.y + static_cast<float>(pixel.height) * pixelScale
                ),
                SeedMapIconColor(pixel.color)
            );
        }
    }

    inline std::optional<ChiyanMap::WorldGen::BlockRect> MakeSeedMapVisibleBounds(
        float minX,
        float minZ,
        float maxX,
        float maxZ
    ) {
        if (!std::isfinite(minX) || !std::isfinite(minZ) || !std::isfinite(maxX) || !std::isfinite(maxZ)) {
            return std::nullopt;
        }

        const double floorX = std::floor(static_cast<double>(minX));
        const double floorZ = std::floor(static_cast<double>(minZ));
        const double ceilX = std::ceil(static_cast<double>(maxX));
        const double ceilZ = std::ceil(static_cast<double>(maxZ));
        constexpr double minInt64 = static_cast<double>(std::numeric_limits<std::int64_t>::min());
        constexpr double maxInt64 = static_cast<double>(std::numeric_limits<std::int64_t>::max());
        if (floorX < minInt64 || floorZ < minInt64 || ceilX >= maxInt64 || ceilZ >= maxInt64) return std::nullopt;

        ChiyanMap::WorldGen::BlockRect bounds{
            static_cast<std::int64_t>(floorX),
            static_cast<std::int64_t>(floorZ),
            static_cast<std::int64_t>(ceilX),
            static_cast<std::int64_t>(ceilZ)
        };
        return bounds.IsValid() ? std::optional{bounds} : std::nullopt;
    }

    inline void RenderSeedMapMarkers(
        ImDrawList* drawList,
        float cx,
        float cy,
        float minWorldX,
        float minWorldZ,
        float maxWorldX,
        float maxWorldZ,
        int viewDim
    ) {
        const auto currentDimension = SeedMapManager::DimensionFromGameDimensionId(viewDim);
        const auto visibleBounds = MakeSeedMapVisibleBounds(minWorldX, minWorldZ, maxWorldX, maxWorldZ);
        g_seedMapVisibleBounds = visibleBounds;
        g_seedMapVisibleDimension = currentDimension;
        if (!visibleBounds || !currentDimension) return;

        const auto settings = SeedMapManager::GetSettings();
        if (!settings.enabled || settings.targetDimension != *currentDimension) return;

        SeedMapManager::RequestVisibleMap(*visibleBounds);
        const auto markers = SeedMapManager::GetMarkersInBounds(*visibleBounds, *currentDimension);
        const auto selected = SeedMapManager::GetSelectedMarker();
        const ImVec2 mouse = ImGui::GetIO().MousePos;
        for (const auto& marker : markers) {
            const auto block = marker.Block();
            if (marker.Kind() == ChiyanMap::WorldGen::MarkerKind::ChunkRegion) {
                const auto chunk = marker.Chunk();
                const float minScreenX = cx + (static_cast<float>(chunk.x * 16) - g_smoothPX) * MapRenderState::bigMapZoom
                    + MapRenderState::bigMapOffsetX;
                const float minScreenY = cy + (static_cast<float>(chunk.z * 16) - g_smoothPZ) * MapRenderState::bigMapZoom
                    + MapRenderState::bigMapOffsetZ;
                const float maxScreenX = minScreenX + 16.0f * MapRenderState::bigMapZoom;
                const float maxScreenY = minScreenY + 16.0f * MapRenderState::bigMapZoom;
                const ImVec2 topLeft(std::min(minScreenX, maxScreenX), std::min(minScreenY, maxScreenY));
                const ImVec2 bottomRight(std::max(minScreenX, maxScreenX), std::max(minScreenY, maxScreenY));
                if (bottomRight.x < 0.0f || topLeft.x > ImGui::GetIO().DisplaySize.x
                    || bottomRight.y < 0.0f || topLeft.y > ImGui::GetIO().DisplaySize.y) {
                    continue;
                }

                const ImU32 accent = SeedMapMarkerColor(marker.Layer());
                drawList->AddRectFilled(topLeft, bottomRight, IM_COL32(105, 214, 99, 58));
                drawList->AddRect(topLeft, bottomRight, IM_COL32(105, 214, 99, 170));
                const bool isSelected = selected && ChiyanMap::WorldGen::GetMarkerKey(*selected)
                    == ChiyanMap::WorldGen::GetMarkerKey(marker);
                if (isSelected) drawList->AddRect(topLeft, bottomRight, IM_COL32(232, 168, 74, 255), 0.0f, 0, 2.0f);

                const bool hovered = mouse.x >= topLeft.x && mouse.x <= bottomRight.x
                    && mouse.y >= topLeft.y && mouse.y <= bottomRight.y;
                if (hovered) {
                    drawList->AddRect(ImVec2(topLeft.x - 1.0f, topLeft.y - 1.0f),
                                      ImVec2(bottomRight.x + 1.0f, bottomRight.y + 1.0f), accent, 0.0f, 0, 2.0f);
                    if (MapRenderState::showSeedMap && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                        SeedMapManager::SelectMarker(marker);
                    }
                }
                continue;
            }
            const float screenX = cx + (static_cast<float>(block.x) - g_smoothPX) * MapRenderState::bigMapZoom
                + MapRenderState::bigMapOffsetX;
            const float screenY = cy + (static_cast<float>(block.z) - g_smoothPZ) * MapRenderState::bigMapZoom
                + MapRenderState::bigMapOffsetZ;
            constexpr float referenceZoom = 3.0f;
            constexpr float referenceMarkerSize = 32.0f;
            const float markerSize = std::clamp(
                referenceMarkerSize * std::sqrt(std::max(MapRenderState::bigMapZoom, 0.0f) / referenceZoom),
                20.0f,
                64.0f
            );
            const float halfMarkerSize = markerSize * 0.5f;
            if (screenX < -halfMarkerSize || screenX > ImGui::GetIO().DisplaySize.x + halfMarkerSize
                || screenY < -halfMarkerSize || screenY > ImGui::GetIO().DisplaySize.y + halfMarkerSize) {
                continue;
            }

            const ImVec2 topLeft(screenX - halfMarkerSize, screenY - halfMarkerSize);
            const ImVec2 bottomRight(screenX + halfMarkerSize, screenY + halfMarkerSize);
            const ImU32 accent = SeedMapMarkerColor(marker.Layer());
            DrawSeedMapIcon(drawList, marker.Layer(), topLeft, markerSize);

            const bool isSelected = selected && ChiyanMap::WorldGen::GetMarkerKey(*selected)
                == ChiyanMap::WorldGen::GetMarkerKey(marker);
            if (isSelected) drawList->AddRect(topLeft, bottomRight, IM_COL32(232, 168, 74, 255), 0.0f, 0, 2.0f);

            const bool hovered = mouse.x >= topLeft.x && mouse.x <= bottomRight.x
                && mouse.y >= topLeft.y && mouse.y <= bottomRight.y;
            if (hovered) {
                drawList->AddRect(ImVec2(topLeft.x - 2.0f, topLeft.y - 2.0f),
                                  ImVec2(bottomRight.x + 2.0f, bottomRight.y + 2.0f), accent, 0.0f, 0, 1.0f);
                if (MapRenderState::showSeedMap && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                    SeedMapManager::SelectMarker(marker);
                }
            }
        }
    }

    [[nodiscard]] inline std::vector<ChiyanMap::WorldGen::LayerId> CollectEnabledSeedMapLayers(
        ChiyanMap::WorldGen::Dimension dimension
    ) {
        std::vector<ChiyanMap::WorldGen::LayerId> layers;
        const auto settings = SeedMapManager::GetSettings();
        if (!settings.enabled || settings.targetDimension != dimension) return layers;

        for (const auto& descriptor : ChiyanMap::WorldGen::LayerCatalog()) {
            const auto index = static_cast<std::size_t>(descriptor.id);
            if (descriptor.dimension != dimension
                || !ChiyanMap::WorldGen::IsMarkerEmissionAllowed(descriptor.support)
                || index >= settings.enabledLayers.size()
                || !settings.enabledLayers[index]) {
                continue;
            }
            layers.push_back(descriptor.id);
        }
        return layers;
    }

    struct SeedMapLegendLayout final {
        ImVec2 position{};
        ImVec2 size{};
    };

    [[nodiscard]] inline std::optional<SeedMapLegendLayout> MakeSeedMapLegendLayout(int viewDim) {
        if (MapRenderState::bigMapHideUI || MapRenderState::showExportPNGScreen) return std::nullopt;
        const auto dimension = SeedMapManager::DimensionFromGameDimensionId(viewDim);
        if (!dimension) return std::nullopt;
        const auto layers = CollectEnabledSeedMapLayers(*dimension);
        if (layers.empty()) return std::nullopt;

        const float curScale = std::clamp(MapRenderState::globalUIScale, 0.25f, 4.0f);
        const bool hasZoomButtons = MapRenderState::showZoomButtons && !MapRenderState::showExportPNGScreen && !MapRenderState::bigMapHideUI;
        const float zBtnSz = 32.0f * curScale;
        // 当缩放按钮存在时，避开右下角缩放按钮区域 (按钮尺寸 + 右边距 + 10px 间距)，平铺于缩放按钮左侧
        const float right = hasZoomButtons ? (20.0f * curScale + zBtnSz + 10.0f * curScale) : (20.0f * curScale);
        const float bottom = 20.0f * curScale;

        // 根据最长图层文本动态计算宽度，自适应多语言与字号，且限制最小与最大边界
        float maxTextW = ImGui::CalcTextSize(LanguageManager::GetText("SEED_MAP_LEGEND")).x;
        for (const auto layer : layers) {
            float tw = ImGui::CalcTextSize(SeedMapLayerText(layer)).x;
            if (tw > maxTextW) maxTextW = tw;
        }
        const float width = std::clamp(maxTextW + (24.0f + 7.0f + 32.0f) * curScale, 190.0f * curScale, 360.0f * curScale);

        const float rowHeight = 28.0f * curScale;
        const float headerHeight = 34.0f * curScale;
        const ImGuiIO& io = ImGui::GetIO();
        const float sidebarBottom = 20.0f * curScale + 175.0f * curScale + 15.0f * curScale;
        const float maximumHeight = std::max(80.0f * curScale, io.DisplaySize.y - bottom - sidebarBottom);
        const float height = std::min(maximumHeight, headerHeight + rowHeight * static_cast<float>(layers.size()));
        const float x = io.DisplaySize.x - width - right;
        const float y = std::max(sidebarBottom, io.DisplaySize.y - bottom - height);
        return SeedMapLegendLayout{ImVec2(x, y), ImVec2(width, height)};
    }

    [[nodiscard]] inline bool IsMouseOverSeedMapLegend(int viewDim) {
        const auto layout = MakeSeedMapLegendLayout(viewDim);
        if (!layout) return false;
        const ImVec2 mouse = ImGui::GetIO().MousePos;
        return mouse.x >= layout->position.x && mouse.x <= layout->position.x + layout->size.x
            && mouse.y >= layout->position.y && mouse.y <= layout->position.y + layout->size.y;
    }

    inline void RenderSeedMapLegend(int viewDim) {
        const auto layout = MakeSeedMapLegendLayout(viewDim);
        if (!layout) return;
        const auto dimension = SeedMapManager::DimensionFromGameDimensionId(viewDim);
        if (!dimension) return;
        const auto layers = CollectEnabledSeedMapLayers(*dimension);
        if (layers.empty()) return;

        const float curScale = std::clamp(MapRenderState::globalUIScale, 0.25f, 4.0f);
        ImGui::SetCursorScreenPos(layout->position);
        ImGui::PushStyleColor(ImGuiCol_ChildBg, OreColor(25, 25, 25, 235));
        ImGui::PushStyleColor(ImGuiCol_Border, OreColor(100, 100, 100));
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 4.0f * curScale);
        if (ImGui::BeginChild("##SeedMapLegend", layout->size, true, ImGuiWindowFlags_NoNavFocus)) {
            ImGui::TextColored(OreColor(234, 197, 79), "%s",
                               LanguageManager::GetText("SEED_MAP_LEGEND"));
            ImGui::Separator();
            for (const auto layer : layers) {
                ImGui::PushID(static_cast<int>(layer));
                const ImVec2 iconPosition = ImGui::GetCursorScreenPos();
                DrawSeedMapIcon(ImGui::GetWindowDrawList(), layer, iconPosition, 20.0f * curScale);
                ImGui::Dummy(ImVec2(24.0f * curScale, 20.0f * curScale));
                ImGui::SameLine(0.0f, 7.0f * curScale);
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(SeedMapLayerText(layer));
                ImGui::PopID();
            }
        }
        ImGui::EndChild();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(2);
    }

    // [UI辅助] 安全截断 UTF-8 文本并添加省略号，保证不超过指定像素宽度，不破坏多字节编码
    inline std::string TruncateTextToWidth(const std::string& text, float maxWidth, bool& wasTruncated) {
        wasTruncated = false;
        if (text.empty() || maxWidth <= 0.0f) return "";

        if (ImGui::CalcTextSize(text.c_str()).x <= maxWidth) {
            return text;
        }

        const char* ellipsis = "...";
        float ellipsisWidth = ImGui::CalcTextSize(ellipsis).x;
        float targetWidth = maxWidth - ellipsisWidth;
        if (targetWidth <= 0.0f) {
            wasTruncated = true;
            return ellipsis;
        }

        size_t lastValidBytePos = 0;
        size_t i = 0;
        while (i < text.size()) {
            size_t next = i + 1;
            while (next < text.size() && (static_cast<unsigned char>(text[next]) & 0xC0) == 0x80) {
                next++;
            }
            std::string sub = text.substr(0, next);
            if (ImGui::CalcTextSize(sub.c_str()).x > targetWidth) {
                break;
            }
            lastValidBytePos = next;
            i = next;
        }

        wasTruncated = true;
        if (lastValidBytePos == 0) return ellipsis;
        return text.substr(0, lastValidBytePos) + ellipsis;
    }

    // [全屏大地图多维度精确定位核心引擎]
    // 支持死亡记录、普通路径点、种子结构地图的跨维度与分层定位与无缝跳转。
    // 自动保存源维度视角，切换地图缓存目录至目标维度，彻底清理旧维度 GPU 贴图缓存，
    // 若定位主世界路径点，自动同步至对应地表/洞穴层级，精准居中目标坐标并记录目标维度视角，防止跨维度贴图与标记污染。
    inline void LocateBigMapOn(int targetDim, float targetWx, float targetWz, float smoothPX, float smoothPZ, int targetIsCave = -1) {
        if (targetDim < 0 || targetDim > 2) return;

        int oldViewDim = MapRenderState::GetEffectiveViewDimensionId();
        bool caveChanged = false;
        if (targetDim == 0) {
            if (targetIsCave >= 0) {
                bool wantCave = (targetIsCave == 1);
                if (MapRenderState::bigMapOverworldCave != wantCave) {
                    MapRenderState::bigMapOverworldCave = wantCave;
                    caveChanged = true;
                }
            }
        } else {
            if (MapRenderState::bigMapOverworldCave) {
                MapRenderState::bigMapOverworldCave = false;
                caveChanged = true;
            }
        }
        if (oldViewDim != targetDim || caveChanged) {
            MapRenderState::SaveDimCamera(oldViewDim, smoothPX, smoothPZ);
            if (MapCacheManager::GetLoadedDimensionId() != targetDim && !MapRenderState::currentWorldId.empty()) {
                MapCacheManager::SwitchViewDimension(targetDim);
            }
            MapRenderState::clearGPUCache.store(true);
        }

        MapRenderState::bigMapViewDimensionId = targetDim;
        MapRenderState::bigMapOffsetX = -(targetWx - smoothPX) * MapRenderState::bigMapZoom;
        MapRenderState::bigMapOffsetZ = -(targetWz - smoothPZ) * MapRenderState::bigMapZoom;
        MapRenderState::SaveDimCamera(targetDim, smoothPX, smoothPZ);
        MapRenderState::showBigMap = true;
        MapRenderState::hoverBiomeAlpha = 0.0f;
        MapRenderState::hoverBiomeTargetAlpha = 0.0f;
        MapRenderState::hoverBiomeHasValidResult = false;
        MapCacheManager::InvalidateExportPreview();
    }

    // [P1 一键平移对齐镜头与跨维度跳转核心引擎 (Camera Hopping / Pan Animation)]
    // 当在内嵌抽屉、大地图或列表点击路径点时调用：
    // 若跨维度，自动无缝切换大地图浏览维度与洞穴层级，重载缓存并初始化目标维度视口；
    // 随后以 Ease-Out 缓动平滑平移至目标坐标居中；并触发 5 秒脉冲聚焦准星特效。
    inline void HopCameraTo(int targetDim, float targetWx, float targetWz, float smoothPX, float smoothPZ, int targetIsCave, bool isFollowingPlayer) {
        if (targetDim < 0 || targetDim > 2) return;
        if (!isFollowingPlayer) {
            MapRenderState::bigMapFollowPlayer = false;
        }

        int oldViewDim = MapRenderState::GetEffectiveViewDimensionId();
        bool caveChanged = false;
        if (targetDim == 0) {
            if (targetIsCave >= 0) {
                bool wantCave = (targetIsCave == 1);
                if (MapRenderState::bigMapOverworldCave != wantCave) {
                    MapRenderState::bigMapOverworldCave = wantCave;
                    caveChanged = true;
                }
            }
        } else {
            if (MapRenderState::bigMapOverworldCave) {
                MapRenderState::bigMapOverworldCave = false;
                caveChanged = true;
            }
        }

        if (oldViewDim != targetDim || caveChanged) {
            MapRenderState::SaveDimCamera(oldViewDim, smoothPX, smoothPZ);
            if (MapCacheManager::GetLoadedDimensionId() != targetDim && !MapRenderState::currentWorldId.empty()) {
                MapCacheManager::SwitchViewDimension(targetDim);
            }
            MapRenderState::clearGPUCache.store(true);
            MapRenderState::bigMapViewDimensionId = targetDim;
            MapRenderState::RestoreDimCamera(targetDim, oldViewDim, smoothPX, smoothPZ);
        } else {
            MapRenderState::bigMapViewDimensionId = targetDim;
        }

        float targetOffsetX = -(targetWx - smoothPX) * MapRenderState::bigMapZoom;
        float targetOffsetZ = -(targetWz - smoothPZ) * MapRenderState::bigMapZoom;

        // 设置平滑对齐镜头动画参数 (Ease-Out Cubic 缓动，0.35 秒自然减速)
        MapRenderState::cameraHopStartOffsetX = MapRenderState::bigMapOffsetX;
        MapRenderState::cameraHopStartOffsetZ = MapRenderState::bigMapOffsetZ;
        MapRenderState::cameraHopTargetOffsetX = targetOffsetX;
        MapRenderState::cameraHopTargetOffsetZ = targetOffsetZ;
        MapRenderState::cameraHopStartTime = std::chrono::steady_clock::now();
        MapRenderState::cameraHopDuration = 0.35f;
        MapRenderState::cameraHopActive = true;

        // 触发靶心聚焦光圈特效
        s_gotoTargetActive = true;
        s_gotoTargetX = targetWx;
        s_gotoTargetZ = targetWz;
        s_gotoTargetDim = targetDim;
        s_gotoTargetTimer = 6.0f;

        MapRenderState::SaveDimCamera(targetDim, smoothPX, smoothPZ);
        MapRenderState::showBigMap = true;
        MapRenderState::hoverBiomeAlpha = 0.0f;
        MapRenderState::hoverBiomeTargetAlpha = 0.0f;
        MapRenderState::hoverBiomeHasValidResult = false;
        MapCacheManager::InvalidateExportPreview();
    }

    inline void CenterCameraOnViewDimensionSmooth(float smoothPX, float smoothPZ) {
        MapRenderState::bigMapFollowPlayer = true;
        int viewDim = MapRenderState::GetEffectiveViewDimensionId();
        float targetWx = smoothPX;
        float targetWz = smoothPZ;
        if (viewDim != MapRenderState::currentDimensionId) {
            if (MapRenderState::currentDimensionId == 0 && viewDim == 1) {
                targetWx = smoothPX / 8.0f;
                targetWz = smoothPZ / 8.0f;
            } else if (MapRenderState::currentDimensionId == 1 && viewDim == 0) {
                targetWx = smoothPX * 8.0f;
                targetWz = smoothPZ * 8.0f;
            } else if (viewDim == 0) {
                int spX = 0, spZ = 0;
                MapRenderState::GetWorldSpawnCoords(spX, spZ);
                targetWx = (float)spX;
                targetWz = (float)spZ;
            } else {
                targetWx = 0.0f;
                targetWz = 0.0f;
            }
        }
        HopCameraTo(viewDim, targetWx, targetWz, smoothPX, smoothPZ, -1, true);
    }

    inline void CenterSeedMapOnMarker(const ChiyanMap::WorldGen::SeedMapMarker& marker) {
        const auto block = marker.Block();
        int targetDim = static_cast<int>(marker.TargetDimension());
        HopCameraTo(targetDim, static_cast<float>(block.x) + 0.5f, static_cast<float>(block.z) + 0.5f, g_smoothPX, g_smoothPZ);
    }

    inline void SaveSeedMapMarkerWaypoint(const ChiyanMap::WorldGen::SeedMapMarker& marker) {
        const auto block = marker.Block();
        const auto clampCoordinate = [](std::int64_t value) {
            return static_cast<int>(std::clamp<std::int64_t>(
                value,
                static_cast<std::int64_t>(std::numeric_limits<int>::min()),
                static_cast<std::int64_t>(std::numeric_limits<int>::max())
            ));
        };
        const auto* descriptor = ChiyanMap::WorldGen::FindLayerDescriptor(marker.Layer());
        const std::string name = descriptor == nullptr
            ? std::string(LanguageManager::GetText("SEED_MAP_UNKNOWN_LAYER"))
            : std::string(SeedMapLayerText(marker.Layer()));
        const ImVec4 color = SeedMapMarkerColorFloat(marker.Layer());
        int targetDim = static_cast<int>(marker.TargetDimension());
        WaypointManager::AddWaypoint(
            name,
            clampCoordinate(block.x),
            (targetDim == 1) ? 64 : static_cast<int>(std::floor(g_playerY)),
            clampCoordinate(block.z),
            color.x,
            color.y,
            color.z,
            targetDim
        );
    }

    inline void RenderSeedMapLayerControls() {
        auto settings = SeedMapManager::GetSettings();
        ImGui::TextColored(OreColor(234, 197, 79), "%s", LanguageManager::GetText("SEED_MAP_LAYERS"));
        if (ImGui::Button(LanguageManager::GetText("SEED_MAP_CLEAR_ALL"), ImVec2(-1.0f, 0.0f))) {
            if (SeedMapManager::ClearAllLayers()) {
                LanguageManager::SaveConfig();
                settings = SeedMapManager::GetSettings();
            }
        }
        for (const auto& descriptor : ChiyanMap::WorldGen::LayerCatalog()) {
            if (descriptor.dimension != settings.targetDimension) continue;

            ImGui::PushID(static_cast<int>(descriptor.id));
            const bool queryable = ChiyanMap::WorldGen::IsMarkerEmissionAllowed(descriptor.support);
            bool enabled = SeedMapManager::IsLayerEnabled(descriptor.id);
            if (!queryable) ImGui::BeginDisabled();
            if (ImGui::Checkbox(SeedMapLayerText(descriptor.id), &enabled) && queryable) {
                SeedMapManager::SetLayerEnabled(descriptor.id, enabled);
                LanguageManager::SaveConfig();
            }
            if (!queryable) ImGui::EndDisabled();
            ImGui::SameLine();
            const char* supportLabel = descriptor.support == ChiyanMap::WorldGen::LayerSupportState::FixtureVerified
                ? LanguageManager::GetText("SEED_MAP_VERIFIED")
                : descriptor.support == ChiyanMap::WorldGen::LayerSupportState::CubiomesReference
                    ? LanguageManager::GetText("SEED_MAP_CUBIOMES_REFERENCE")
                    : descriptor.support == ChiyanMap::WorldGen::LayerSupportState::AlgorithmAwaitingFixture
                        ? LanguageManager::GetText("SEED_MAP_AWAITING_FIXTURE")
                        : LanguageManager::GetText("SEED_MAP_UNAVAILABLE_LAYER");
            ImGui::TextDisabled("%s", supportLabel);
            ImGui::PopID();
        }
    }

    inline void RenderSeedMapResults() {
        const auto settings = SeedMapManager::GetSettings();
        std::vector<ChiyanMap::WorldGen::SeedMapMarker> markers;
        if (settings.searchMode == SeedMapManager::SearchMode::Manual) {
            markers = SeedMapManager::GetManualMarkers();
        } else if (g_seedMapVisibleBounds && g_seedMapVisibleDimension
                   && settings.targetDimension == *g_seedMapVisibleDimension) {
            markers = SeedMapManager::GetMarkersInBounds(*g_seedMapVisibleBounds, *g_seedMapVisibleDimension);
        }

        ImGui::TextColored(OreColor(234, 197, 79), "%s", LanguageManager::GetText("SEED_MAP_RESULTS"));
        if (markers.empty()) {
            ImGui::TextDisabled("%s", LanguageManager::GetText("SEED_MAP_NO_RESULTS"));
            return;
        }

        const auto selected = SeedMapManager::GetSelectedMarker();
        ImGui::BeginChild("##SeedMapResults", ImVec2(0.0f, 112.0f * MapRenderState::globalUIScale), true, ImGuiWindowFlags_NoScrollbar);
        for (const auto& marker : markers) {
            const auto* descriptor = ChiyanMap::WorldGen::FindLayerDescriptor(marker.Layer());
            const char* label = descriptor == nullptr ? LanguageManager::GetText("SEED_MAP_UNKNOWN_LAYER")
                                                       : SeedMapLayerText(marker.Layer());
            const auto block = marker.Block();
            char row[192];
            snprintf(row, sizeof(row), "%s  X %lld  Z %lld", label,
                     static_cast<long long>(block.x), static_cast<long long>(block.z));
            const bool isSelected = selected && ChiyanMap::WorldGen::GetMarkerKey(*selected)
                == ChiyanMap::WorldGen::GetMarkerKey(marker);
            if (ImGui::Selectable(row, isSelected)) SeedMapManager::SelectMarker(marker);
        }
        ImGui::EndChild();
    }

    inline void RenderSeedMapDetail() {
        const auto marker = SeedMapManager::GetSelectedMarker();
        if (!marker) return;

        const auto* descriptor = ChiyanMap::WorldGen::FindLayerDescriptor(marker->Layer());
        const char* name = descriptor == nullptr ? LanguageManager::GetText("SEED_MAP_UNKNOWN_LAYER")
                                                 : SeedMapLayerText(marker->Layer());
        const auto block = marker->Block();
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::TextColored(SeedMapMarkerColorFloat(marker->Layer()), "%s", name);
        ImGui::TextDisabled("%s", descriptor != nullptr
                && descriptor->support == ChiyanMap::WorldGen::LayerSupportState::FixtureVerified
            ? LanguageManager::GetText("SEED_MAP_FIXTURE_LOCATION")
            : LanguageManager::GetText("SEED_MAP_SEED_PREDICTION"));
        if (descriptor != nullptr) ImGui::TextWrapped("%s", SeedMapLayerDetailText(descriptor->id));
        ImGui::Text("X %lld   Z %lld", static_cast<long long>(block.x), static_cast<long long>(block.z));

        if (ImGui::Button(LanguageManager::GetText("SEED_MAP_CENTER"), ImVec2(0.0f, 0.0f))) {
            CenterSeedMapOnMarker(*marker);
        }
        ImGui::SameLine();
        if (ImGui::Button(LanguageManager::GetText("SEED_MAP_SAVE_WAYPOINT"), ImVec2(0.0f, 0.0f))) {
            SaveSeedMapMarkerWaypoint(*marker);
        }
    }

    inline void RenderSeedMapPanel() {
        if (!MapRenderState::showSeedMap) return;

        ImGuiIO& io = ImGui::GetIO();
        float curScale = std::clamp(MapRenderState::globalUIScale, 0.25f, 4.0f);
        const float width = 340.0f * curScale;
        const float height = std::clamp(io.DisplaySize.y - 110.0f * curScale, 360.0f * curScale, 760.0f * curScale);
        ImGui::SetNextWindowPos(ImVec2(18.0f * curScale, 70.0f * curScale), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(width, height), ImGuiCond_Always);
        ImGui::PushStyleColor(ImGuiCol_WindowBg,        ImVec4(0.086f, 0.102f, 0.110f, 0.92f));
        ImGui::PushStyleColor(ImGuiCol_TitleBg,         ImVec4(0.110f, 0.125f, 0.133f, 0.96f));
        ImGui::PushStyleColor(ImGuiCol_TitleBgActive,   ImVec4(0.110f, 0.125f, 0.133f, 0.98f));
        ImGui::PushStyleColor(ImGuiCol_Border,          ImVec4(0.373f, 0.400f, 0.424f, 0.86f));
        ImGui::PushStyleColor(ImGuiCol_ChildBg,         ImVec4(0.068f, 0.082f, 0.090f, 0.88f));
        ImGui::PushStyleColor(ImGuiCol_FrameBg,         ImVec4(0.047f, 0.059f, 0.067f, 0.92f));
        ImGui::PushStyleColor(ImGuiCol_Button,          ImVec4(0.165f, 0.180f, 0.196f, 0.92f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered,   ImVec4(0.227f, 0.259f, 0.275f, 0.96f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive,    ImVec4(0.133f, 0.204f, 0.149f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_CheckMark,       ImVec4(0.345f, 0.769f, 0.322f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_Header,          ImVec4(0.227f, 0.455f, 0.212f, 0.62f));
        ImGui::PushStyleColor(ImGuiCol_HeaderHovered,   ImVec4(0.212f, 0.376f, 0.204f, 0.45f));
        ImGui::PushStyleColor(ImGuiCol_Separator,       ImVec4(0.227f, 0.251f, 0.267f, 0.85f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f * curScale, 12.0f * curScale));

        const char* windowName = LanguageManager::GetText("SEED_MAP_TITLE");
        if (ImGui::Begin(windowName, &MapRenderState::showSeedMap,
                         ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings)) {
            ImGui::TextColored(ImVec4(0.384f, 0.839f, 0.345f, 1.0f), "%s", LanguageManager::GetText("SEED_MAP_TITLE"));
            ImGui::SameLine();
            ImGui::TextDisabled("%s", LanguageManager::GetText("SEED_MAP_PROFILE"));
            ImGui::Separator();

            const auto status = SeedMapManager::GetStatus();
            ImGui::TextDisabled("%s", LanguageManager::GetText("SEED_MAP_AUTO_SEED"));
            ImGui::SameLine();
            if (status.seedAvailable) {
                if (status.isManual) {
                    ImGui::TextColored(OreColor(79, 195, 247), "%s", LanguageManager::GetText("SEED_MAP_CUSTOM_ACTIVE"));
                } else {
                    ImGui::TextColored(OreColor(33, 204, 76), "%s", LanguageManager::GetText("SEED_MAP_CAPTURED"));
                }
            } else {
                ImGui::TextColored(OreColor(221, 91, 91), "%s", LanguageManager::GetText("SEED_MAP_UNAVAILABLE"));
            }

            if (status.capturedSeedBits) {
                ImGui::TextDisabled("%s", LanguageManager::GetText("SEED_MAP_RAW_SEED"));
                ImGui::SameLine();
                int64_t signedSeed = static_cast<int64_t>(*status.capturedSeedBits);
                ImGui::Text("%lld (0x%016llX)",
                              static_cast<long long>(signedSeed),
                              static_cast<unsigned long long>(*status.capturedSeedBits));
            }

            // 手动种子输入框 + 应用按钮 + 恢复自动按钮
            static char s_manualSeedBuf[64] = "";
            float applyBtnW = 55.0f * curScale;
            float resetBtnW = status.isManual ? (68.0f * curScale) : 0.0f;
            float inputW = ImGui::GetContentRegionAvail().x - applyBtnW - (status.isManual ? (resetBtnW + 8.0f * curScale) : 4.0f * curScale);
            if (inputW > 100.0f) {
                ImGui::PushItemWidth(inputW);
                bool enterPressed = InputTextWithIME("##ManualSeedInput", s_manualSeedBuf, sizeof(s_manualSeedBuf), LanguageManager::GetText("SEED_MAP_INPUT_HINT"), ImGuiInputTextFlags_EnterReturnsTrue);
                ImGui::PopItemWidth();
                ImGui::SameLine();
                bool applyClicked = ImGui::Button(LanguageManager::GetText("SEED_MAP_APPLY_SEED"), ImVec2(applyBtnW, 0.0f));
                if (enterPressed || applyClicked) {
                    std::string inputStr = s_manualSeedBuf;
                    while (!inputStr.empty() && (inputStr.front() == ' ' || inputStr.front() == '\t')) inputStr.erase(inputStr.begin());
                    while (!inputStr.empty() && (inputStr.back() == ' ' || inputStr.back() == '\t')) inputStr.pop_back();
                    if (!inputStr.empty()) {
                        uint64_t seedVal = 0;
                        bool parsed = false;
                        try {
                            if (inputStr.rfind("0x", 0) == 0 || inputStr.rfind("0X", 0) == 0) {
                                seedVal = std::stoull(inputStr, nullptr, 16);
                                parsed = true;
                            } else if (inputStr[0] == '-') {
                                int64_t s64 = std::stoll(inputStr);
                                seedVal = static_cast<uint64_t>(s64);
                                parsed = true;
                            } else {
                                seedVal = std::stoull(inputStr);
                                parsed = true;
                            }
                        } catch (...) {
                            parsed = false;
                        }
                        if (!parsed) {
                            int64_t h = 0;
                            for (char ch : inputStr) {
                                h = 31 * h + static_cast<unsigned char>(ch);
                            }
                            seedVal = static_cast<uint64_t>(h);
                        }
                        SeedMapManager::SetManualSeed(seedVal);
                        LanguageManager::SaveConfig();
                        s_manualSeedBuf[0] = '\0';
                    }
                }
                if (status.isManual) {
                    ImGui::SameLine();
                    if (ImGui::Button(LanguageManager::GetText("SEED_MAP_RESET_AUTO"), ImVec2(resetBtnW, 0.0f))) {
                        SeedMapManager::ResetToAutoSeed();
                        LanguageManager::SaveConfig();
                    }
                }
            }

            ImGui::TextDisabled(LanguageManager::GetText("SEED_MAP_STATS_CANDIDATES"),
                                static_cast<unsigned long long>(status.cachedQueryStatistics.placementCandidates),
                                static_cast<unsigned long long>(status.cachedQueryStatistics.emittedMarkers));
            ImGui::TextDisabled(LanguageManager::GetText("SEED_MAP_STATS_REJECTED"),
                                static_cast<unsigned long long>(status.cachedQueryStatistics.biomeRejectedCandidates));

            auto settings = SeedMapManager::GetSettings();
            ImGui::TextDisabled("%s", LanguageManager::GetText("SEED_MAP_DIMENSION"));
            ImGui::SameLine();
            if (ImGui::BeginCombo("##SeedMapDimension", SeedMapDimensionText(settings.targetDimension))) {
                constexpr std::array dimensions{
                    ChiyanMap::WorldGen::Dimension::Overworld,
                    ChiyanMap::WorldGen::Dimension::Nether,
                    ChiyanMap::WorldGen::Dimension::End
                };
                for (const auto dimension : dimensions) {
                    const bool selected = dimension == settings.targetDimension;
                    if (ImGui::Selectable(SeedMapDimensionText(dimension), selected)) {
                        settings.targetDimension = dimension;
                        SeedMapManager::SetSettings(settings);
                        LanguageManager::SaveConfig();
                        settings = SeedMapManager::GetSettings();
                    }
                    if (selected) ImGui::SetItemDefaultFocus();
                }
                ImGui::EndCombo();
            }

            ImGui::Spacing();
            float btnW = (ImGui::GetContentRegionAvail().x - 6.0f * curScale) * 0.5f;
            bool isVis = (settings.searchMode == SeedMapManager::SearchMode::VisibleMap);
            if (isVis) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.23f, 0.45f, 0.85f, 1.0f));
            }
            if (ImGui::Button(LanguageManager::GetText("SEED_MAP_VISIBLE"), ImVec2(btnW, 28.0f * curScale))) {
                settings.searchMode = SeedMapManager::SearchMode::VisibleMap;
                SeedMapManager::SetSettings(settings);
                LanguageManager::SaveConfig();
                settings = SeedMapManager::GetSettings();
            }
            if (isVis) ImGui::PopStyleColor();

            ImGui::SameLine();
            bool isMan = (settings.searchMode == SeedMapManager::SearchMode::Manual);
            if (isMan) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.23f, 0.45f, 0.85f, 1.0f));
            }
            if (ImGui::Button(LanguageManager::GetText("SEED_MAP_MANUAL"), ImVec2(btnW, 28.0f * curScale))) {
                settings.searchMode = SeedMapManager::SearchMode::Manual;
                SeedMapManager::SetSettings(settings);
                LanguageManager::SaveConfig();
                settings = SeedMapManager::GetSettings();
            }
            if (isMan) ImGui::PopStyleColor();

            ImGui::Spacing();
            ImGui::BeginChild("##SeedMapControls", ImVec2(0.0f, (settings.searchMode == SeedMapManager::SearchMode::Manual ? 225.0f : 168.0f) * curScale), false);
            RenderSeedMapLayerControls();
            if (settings.searchMode == SeedMapManager::SearchMode::Manual) {
                ImGui::Separator();
                bool changed = false;
                changed |= ImGui::InputScalar(LanguageManager::GetText("SEED_MAP_SEARCH_X"), ImGuiDataType_S64,
                                              &settings.manualCenterX, nullptr, nullptr, "%lld");
                changed |= ImGui::InputScalar(LanguageManager::GetText("SEED_MAP_SEARCH_Z"), ImGuiDataType_S64,
                                              &settings.manualCenterZ, nullptr, nullptr, "%lld");
                changed |= ImGui::InputScalar(LanguageManager::GetText("SEED_MAP_RADIUS"), ImGuiDataType_S64,
                                              &settings.manualRadius, nullptr, nullptr, "%lld");
                if (changed) {
                    SeedMapManager::SetSettings(settings);
                    LanguageManager::SaveConfig();
                    settings = SeedMapManager::GetSettings();
                }
                if (ImGui::Button(LanguageManager::GetText("SEED_MAP_SEARCH"), ImVec2(-1.0f, 0.0f))) {
                    SeedMapManager::StartManualSearch(settings.manualCenterX, settings.manualCenterZ, settings.manualRadius);
                    LanguageManager::SaveConfig();
                }
            }
            ImGui::EndChild();

            const auto progress = SeedMapManager::GetManualSearchProgress();
            if (settings.searchMode == SeedMapManager::SearchMode::Manual && progress.requested) {
                char progressText[96];
                snprintf(progressText, sizeof(progressText), LanguageManager::GetText("SEED_MAP_PROGRESS"),
                         progress.completedTiles, progress.totalTiles);
                ImGui::TextDisabled("%s", progressText);
                const float fraction = progress.totalTiles == 0 ? 0.0f
                    : static_cast<float>(progress.completedTiles) / static_cast<float>(progress.totalTiles);
                ImGui::ProgressBar(fraction, ImVec2(-1.0f, 0.0f));
            } else if (settings.searchMode == SeedMapManager::SearchMode::VisibleMap) {
                ImGui::TextDisabled("%s", LanguageManager::GetText("SEED_MAP_WORKING"));
            }
            if (status.currentGameDimension && settings.targetDimension != *status.currentGameDimension) {
                ImGui::TextColored(OreColor(234, 197, 79), "%s", LanguageManager::GetText("SEED_MAP_DIMENSION_MISMATCH"));
            }

            ImGui::Separator();
            RenderSeedMapResults();
            RenderSeedMapDetail();
        }
        ImGui::End();
        ImGui::PopStyleVar(5);
        ImGui::PopStyleColor(13);
        if (!MapRenderState::showSeedMap) {
            MapRenderState::ReturnToSettingsIfNeeded();
        }
    }

    // ==========================================
    // [P1 内嵌折叠路径点抽屉 (In-Map Collapsible Waypoint Drawer)]
    // 在全屏大地图左侧提供可随心展开/折叠的高性能路径点抽屉。
    // 集成：名称/坐标实时过滤、当前/全维度过滤、带距离与显隐切换的列表项、
    // 一键平移对齐镜头 (Camera Hopping) 与跳转后自动收起功能。
    // ==========================================
    inline void RenderBigMapWaypointDrawer(
        ImGuiIO& io,
        ImDrawList* draw_list,
        float curScale,
        ImFont* mFont,
        float mFontSize,
        int viewDim,
        int currentDim,
        bool isCave,
        float drawerLeft,
        float drawerTop,
        float drawerWidth,
        float drawerHeight
    ) {
        if (!MapRenderState::bigMapWaypointDrawerOpen) {
            // [折叠状态] 渲染精致优雅的侧拉抽屉展开拉手按钮
            ImGui::SetNextWindowPos(ImVec2(drawerLeft, drawerTop));
            ImGui::SetNextWindowSize(ImVec2(0.0f, 0.0f));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
            ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
            if (ImGui::Begin("BigMapDrawerHandleWin", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings)) {
                char handleText[128];
                snprintf(handleText, sizeof(handleText), "\xe2\x9a\x91 %s \xe2\x96\xb8", LanguageManager::GetText("DRAWER_WAYPOINTS"));
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.086f, 0.102f, 0.110f, 0.92f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.212f, 0.376f, 0.204f, 0.95f));
                ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.184f, 0.376f, 0.173f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.92f, 0.95f, 0.94f, 1.0f));
                ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);
                ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
                ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10.0f * curScale, 5.0f * curScale));
                if (ImGui::Button(handleText)) {
                    MapRenderState::bigMapWaypointDrawerOpen = true;
                    LanguageManager::SaveConfig();
                }
                ImGui::PopStyleVar(3);
                ImGui::PopStyleColor(4);
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("%s", LanguageManager::GetText("DRAWER_TOGGLE_OPEN"));
                }
            }
            ImGui::End();
            ImGui::PopStyleColor();
            ImGui::PopStyleVar(2);
            return;
        }

        // [展开状态] 渲染抽屉主面板 (Lamium 风格统一直角暗绿主题)
        ImGui::SetNextWindowPos(ImVec2(drawerLeft, drawerTop));
        ImGui::SetNextWindowSize(ImVec2(drawerWidth, drawerHeight));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f * curScale, 10.0f * curScale));
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.086f, 0.102f, 0.110f, 0.92f));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.373f, 0.400f, 0.424f, 0.86f));

        if (ImGui::Begin("BigMapDrawerPanel", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings)) {
            // 1. 顶部标题栏与操作按钮
            float availWidth = ImGui::GetContentRegionAvail().x;
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(ImVec4(0.384f, 0.839f, 0.345f, 1.0f), "\xe2\x9a\x91 %s", LanguageManager::GetText("DRAWER_WAYPOINTS"));

            const char* manageText = LanguageManager::GetText("DRAWER_OPEN_MANAGER");
            float manageBtnW = ImGui::CalcTextSize(manageText).x + 14.0f * curScale;
            float closeBtnW = 22.0f * curScale;
            float rightBtnsWidth = manageBtnW + 4.0f * curScale + closeBtnW;

            if (availWidth - rightBtnsWidth > ImGui::GetCursorPosX()) {
                ImGui::SameLine(availWidth - rightBtnsWidth + ImGui::GetStyle().WindowPadding.x);
            } else {
                ImGui::SameLine();
            }

            // 打开完整管理器按钮 (直接进入统一设置面板的路径点分页)
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.165f, 0.180f, 0.196f, 0.92f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.227f, 0.455f, 0.212f, 0.90f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.184f, 0.376f, 0.173f, 1.00f));
            if (ImGui::Button(manageText, ImVec2(manageBtnW, 22.0f * curScale))) {
                MapRenderState::OpenUnifiedSettings(MapRenderState::SettingsTab::Waypoints);
            }
            ImGui::PopStyleColor(3);
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("%s", LanguageManager::GetText("WP_MANAGER_TITLE"));
            }

            ImGui::SameLine();

            // 收起抽屉按钮
            PushOreButtonStyle(OreButtonKind::Default);
            if (ImGui::Button("\xc2\xab##CollapseDrawerBtn", ImVec2(closeBtnW, 22.0f * curScale))) { // «
                MapRenderState::bigMapWaypointDrawerOpen = false;
                LanguageManager::SaveConfig();
            }
            PopOreButtonStyle();
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("%s", LanguageManager::GetText("DRAWER_TOGGLE_CLOSE"));
            }

            ImGui::Spacing();

            // 2. 跳转后自动收起配置选项
            if (ImGui::Checkbox(LanguageManager::GetText("DRAWER_CLOSE_AFTER_HOP"), &MapRenderState::bigMapCloseDrawerAfterHop)) {
                LanguageManager::SaveConfig();
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("%s", LanguageManager::GetText("DRAWER_CLOSE_AFTER_HOP_TIP"));
            }

            ImGui::Spacing();

            // 3. 搜索过滤框（支持中文与多语言直接输入）
            static char s_drawerFilter[128] = "";
            bool hasFilter = (s_drawerFilter[0] != '\0');
            float clearBtnW = hasFilter ? (22.0f * curScale) : 0.0f;
            float regexBtnW = 26.0f * curScale;
            float spacingW = 4.0f * curScale;
            float rightBtnsW = regexBtnW + spacingW + (hasFilter ? (clearBtnW + spacingW) : 0.0f);
            float inputW = ImGui::GetContentRegionAvail().x - rightBtnsW;

            ImGui::PushItemWidth(inputW);
            InputTextWithIME("##DrawerSearchInput", s_drawerFilter, sizeof(s_drawerFilter), LanguageManager::GetText("DRAWER_SEARCH_HINT"));
            ImGui::PopItemWidth();

            ImGui::SameLine(0.0f, spacingW);
            bool rxActive = MapRenderState::waypointSearchRegex;
            if (rxActive) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.50f, 0.72f, 0.95f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.26f, 0.60f, 0.85f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.16f, 0.42f, 0.60f, 1.0f));
            }
            if (ImGui::Button(".*##DrawerRegexToggle", ImVec2(regexBtnW, 0.0f))) {
                MapRenderState::waypointSearchRegex = !MapRenderState::waypointSearchRegex;
                LanguageManager::SaveConfig();
            }
            if (rxActive) ImGui::PopStyleColor(3);
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("%s", LanguageManager::GetText("WP_SEARCH_REGEX_TIP"));
            }

            if (hasFilter) {
                ImGui::SameLine(0.0f, spacingW);
                PushOreButtonStyle(OreButtonKind::Default);
                if (ImGui::Button("\xe2\x9c\x95##ClearDrawerSearch", ImVec2(clearBtnW, 0.0f))) { // ✕ 清除
                    s_drawerFilter[0] = '\0';
                }
                PopOreButtonStyle();
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("%s", LanguageManager::GetText("HOTKEY_CLEAR"));
                }
            }

            ImGui::Spacing();

            // 4. 维度筛选分段按钮：[当前视图] 与 [全部维度]
            static bool s_drawerAllDims = false;
            float segSpacing = 4.0f * curScale;
            float segW = (ImGui::GetContentRegionAvail().x - segSpacing) * 0.5f;

            auto renderSegBtn = [&](const char* label, bool active) -> bool {
                if (active) {
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.45f, 0.65f, 0.95f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.26f, 0.55f, 0.78f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.16f, 0.38f, 0.55f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
                } else {
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.12f, 0.14f, 0.17f, 0.80f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.18f, 0.22f, 0.28f, 0.90f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.14f, 0.18f, 0.22f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.75f, 0.75f, 0.80f, 0.90f));
                }
                bool clicked = ImGui::Button(label, ImVec2(segW, 22.0f * curScale));
                ImGui::PopStyleColor(4);
                return clicked;
            };

            if (renderSegBtn(LanguageManager::GetText("DRAWER_FILTER_CURRENT_DIM"), !s_drawerAllDims)) {
                s_drawerAllDims = false;
            }
            ImGui::SameLine(0.0f, segSpacing);
            if (renderSegBtn(LanguageManager::GetText("DRAWER_FILTER_ALL_DIMS"), s_drawerAllDims)) {
                s_drawerAllDims = true;
            }

            ImGui::Spacing();
            float batchBtnW = (ImGui::GetContentRegionAvail().x - segSpacing) * 0.5f;
            bool triggerDrawerEnableAll = false;
            bool triggerDrawerDisableAll = false;

            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.45f, 0.72f, 0.85f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.28f, 0.55f, 0.85f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.15f, 0.38f, 0.62f, 1.0f));
            if (ImGui::Button(LanguageManager::GetText("WP_ENABLE_ALL"), ImVec2(batchBtnW, 22.0f * curScale))) {
                triggerDrawerEnableAll = true;
            }
            ImGui::PopStyleColor(3);
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("%s", LanguageManager::GetText("WP_ENABLE_ALL_TIP"));
            }

            ImGui::SameLine(0.0f, segSpacing);

            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.26f, 0.28f, 0.32f, 0.85f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.34f, 0.36f, 0.40f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.20f, 0.22f, 0.26f, 1.0f));
            if (ImGui::Button(LanguageManager::GetText("WP_DISABLE_ALL"), ImVec2(batchBtnW, 22.0f * curScale))) {
                triggerDrawerDisableAll = true;
            }
            ImGui::PopStyleColor(3);
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("%s", LanguageManager::GetText("WP_DISABLE_ALL_TIP"));
            }

            ImGui::Spacing();
            ImGui::Separator();

            // 5. 路径点滚动列表
            ImGui::BeginChild("DrawerWaypointListChild", ImVec2(0.0f, 0.0f), false, ImGuiWindowFlags_AlwaysVerticalScrollbar);

            struct DrawerEntry {
                Waypoint wp;
                float dist;
            };
            std::vector<DrawerEntry> entries;

            std::string rawDrawerFilter = s_drawerFilter;
            bool drawerUseRegex = MapRenderState::waypointSearchRegex;
            if (rawDrawerFilter.rfind("regex:", 0) == 0) {
                drawerUseRegex = true;
                rawDrawerFilter = rawDrawerFilter.substr(6);
            }
            bool drawerRegexInvalid = false;
            std::regex drawerRegex;
            if (drawerUseRegex && !rawDrawerFilter.empty()) {
                try {
                    drawerRegex = std::regex(rawDrawerFilter, std::regex_constants::icase | std::regex_constants::ECMAScript);
                } catch (const std::regex_error&) {
                    drawerRegexInvalid = true;
                }
            }
            std::string filterLower = rawDrawerFilter;
            std::transform(filterLower.begin(), filterLower.end(), filterLower.begin(), [](unsigned char c) { return (char)::tolower(c); });

            {
                std::lock_guard<std::mutex> lock(WaypointManager::g_wpMutex);
                for (const auto& wp : WaypointManager::g_waypoints) {
                    bool isNetherCrossOw = (viewDim == 1 && wp.dimId == 0 && MapRenderState::preferOverworldWaypoints);
                    if (!s_drawerAllDims && wp.dimId != viewDim && !isNetherCrossOw) continue;
                    std::string wpSet = wp.set.empty() ? "gui.chiyan_default" : wp.set;
                    if (MapRenderState::onlyShowCurrentWaypointSet && wpSet != WaypointManager::GetCurrentWaypointSet()) continue;
                    if (!rawDrawerFilter.empty()) {
                        char cBuf[64]; snprintf(cBuf, sizeof(cBuf), "%d %d", wp.x, wp.z);
                        if (drawerUseRegex) {
                            if (drawerRegexInvalid) continue;
                            if (!std::regex_search(wp.name, drawerRegex) && !std::regex_search(std::string(cBuf), drawerRegex)) {
                                continue;
                            }
                        } else {
                            std::string nameLower = wp.name;
                            std::transform(nameLower.begin(), nameLower.end(), nameLower.begin(), [](unsigned char c) { return (char)::tolower(c); });
                            if (nameLower.find(filterLower) == std::string::npos && std::string(cBuf).find(filterLower) == std::string::npos) {
                                continue;
                            }
                        }
                    }
                    float dist = 1e9f;
                    if (wp.dimId == currentDim) {
                        float dx = (float)(wp.x - g_playerBlockX);
                        float dz = (float)(wp.z - g_playerBlockZ);
                        dist = std::sqrt(dx * dx + dz * dz);
                    } else if (currentDim == 1 && wp.dimId == 0 && MapRenderState::preferOverworldWaypoints) {
                        float effX = (float)wp.x / 8.0f;
                        float effZ = (float)wp.z / 8.0f;
                        float dx = effX - (float)g_playerBlockX;
                        float dz = effZ - (float)g_playerBlockZ;
                        dist = std::sqrt(dx * dx + dz * dz);
                    }
                    entries.push_back({wp, dist});
                }
            }

            if (triggerDrawerEnableAll || triggerDrawerDisableAll) {
                std::vector<std::string> drawerIds;
                drawerIds.reserve(entries.size());
                for (const auto& e : entries) {
                    drawerIds.push_back(e.wp.id);
                }
                bool targetState = triggerDrawerEnableAll;
                WaypointManager::SetAllWaypointsEnabled(targetState, drawerIds);
                MapRenderState::TriggerMinimapToast(LanguageManager::GetText(targetState ? "TOAST_WP_ALL_ENABLED" : "TOAST_WP_ALL_DISABLED"));
                for (auto& e : entries) {
                    e.wp.enabled = targetState;
                }
            }

            // 排序：启用的路径点始终排在禁用的路径点之前，同状态下置顶优先，同维度按玩家距离由近到远排序
            std::stable_sort(entries.begin(), entries.end(), [](const DrawerEntry& a, const DrawerEntry& b) {
                if (a.wp.enabled != b.wp.enabled) return a.wp.enabled > b.wp.enabled; // 启用状态始终优先排在禁用之前
                if (a.wp.pinned != b.wp.pinned) return a.wp.pinned > b.wp.pinned;
                if (std::abs(a.dist - b.dist) > 0.1f) return a.dist < b.dist;
                return a.wp.order < b.wp.order;
            });

            if (entries.empty()) {
                ImGui::Spacing(); ImGui::Spacing(); ImGui::Spacing();
                float emptyTextW = ImGui::CalcTextSize(LanguageManager::GetText("DRAWER_NO_WAYPOINTS")).x;
                ImGui::SetCursorPosX((ImGui::GetWindowWidth() - emptyTextW) * 0.5f);
                ImGui::TextDisabled("%s", LanguageManager::GetText("DRAWER_NO_WAYPOINTS"));
            } else {
                std::string toToggleId = "";
                std::string toHopId = "";
                Waypoint toHopWp;

                for (size_t i = 0; i < entries.size(); ++i) {
                    const auto& wp = entries[i].wp;
                    float dist = entries[i].dist;

                    // 首个禁用的路径点前绘制分割过渡线
                    if (i > 0 && !wp.enabled && entries[i - 1].wp.enabled) {
                        ImGui::Spacing();
                        ImGui::Separator();
                        ImGui::Spacing();
                    }

                    ImGui::PushID(wp.id.c_str());

                    float rowH = 40.0f * curScale;
                    float visBtnW = 24.0f * curScale;
                    float cardW = ImGui::GetContentRegionAvail().x - visBtnW - 4.0f * curScale;
                    ImVec2 startCursor = ImGui::GetCursorPos();

                    // 整行卡片可点击区域
                    char cardBtnId[64];
                    snprintf(cardBtnId, sizeof(cardBtnId), "##DrawerCard_%zu", i);
                    if (ImGui::Selectable(cardBtnId, false, ImGuiSelectableFlags_None, ImVec2(cardW, rowH))) {
                        toHopId = wp.id;
                        toHopWp = wp;
                    }

                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s: %s\nX: %d, Y: %d, Z: %d\n%s",
                            wp.name.c_str(),
                            LanguageManager::GetText("DRAWER_TOOLTIP_HOP"),
                            wp.x, wp.y, wp.z,
                            LanguageManager::GetText(wp.enabled ? "WP_LIST_SHOW" : "HOTKEY_DISABLED"));
                    }

                    ImDrawList* cDraw = ImGui::GetWindowDrawList();
                    ImVec2 cMin = ImGui::GetItemRectMin();
                    ImVec2 cMax = ImGui::GetItemRectMax();

                    // 左侧颜色圆点
                    ImVec2 dotPos(cMin.x + 10.0f * curScale, cMin.y + rowH * 0.5f);
                    ImU32 dotCol = IM_COL32((int)(wp.r * 255.0f), (int)(wp.g * 255.0f), (int)(wp.b * 255.0f), wp.enabled ? 255 : 120);
                    cDraw->AddCircleFilled(dotPos, 4.0f * curScale, dotCol);
                    cDraw->AddCircle(dotPos, 4.0f * curScale, IM_COL32(0, 0, 0, 180), 16, 1.0f);

                    // 名称第一行绘制
                    float textLeftX = dotPos.x + 10.0f * curScale;
                    float nameY = cMin.y + 4.0f * curScale;
                    float maxNameW = cMax.x - textLeftX - 6.0f * curScale;
                    bool nameTruncated = false;
                    std::string dispName = TruncateTextToWidth(wp.name, maxNameW, nameTruncated);

                    ImU32 nameCol = wp.pinned ? IM_COL32(255, 225, 90, 255)
                        : (wp.isTemporary ? IM_COL32(60, 240, 255, 255)
                        : (wp.enabled ? IM_COL32(235, 235, 240, 255) : IM_COL32(150, 150, 155, 180)));
                    cDraw->AddText(mFont, mFontSize * 0.95f, ImVec2(textLeftX, nameY), nameCol, dispName.c_str());

                    // 第二行：坐标 + 距离 + 维度徽章
                    float subY = nameY + mFontSize * 0.95f + 2.0f * curScale;
                    char subBuf[128];
                    char distBuf[32] = "";
                    if (dist < 1e8f) {
                        if (dist >= 1000.0f) snprintf(distBuf, sizeof(distBuf), " (%.1fkm)", dist / 1000.0f);
                        else snprintf(distBuf, sizeof(distBuf), " (%.0fm)", dist);
                    }
                    char dimBuf[64] = "";
                    if (wp.dimId == 0 && viewDim == 1 && MapRenderState::preferOverworldWaypoints) {
                        snprintf(dimBuf, sizeof(dimBuf), " [%s -> %d, %d]", LanguageManager::GetText("WP_TAG_OVERWORLD"), (int)std::floor((float)wp.x / 8.0f), (int)std::floor((float)wp.z / 8.0f));
                    } else if (s_drawerAllDims || wp.dimId != viewDim) {
                        const char* dName = (wp.dimId == 1) ? LanguageManager::GetText("WP_TAB_NETHER")
                            : ((wp.dimId == 2) ? LanguageManager::GetText("WP_TAB_END")
                            : (wp.isCave == 1 ? LanguageManager::GetText("DIM_CAVE") : LanguageManager::GetText("WP_TAB_OVERWORLD")));
                        snprintf(dimBuf, sizeof(dimBuf), " [%s]", dName);
                    }
                    if (MapRenderState::hideWaypointCoords) {
                        snprintf(subBuf, sizeof(subBuf), "***, ***%s%s", distBuf, dimBuf);
                    } else {
                        snprintf(subBuf, sizeof(subBuf), "%d, %d%s%s", wp.x, wp.z, distBuf, dimBuf);
                    }
                    cDraw->AddText(mFont, mFontSize * 0.80f, ImVec2(textLeftX, subY), IM_COL32(145, 155, 168, 220), subBuf);

                    // 右侧：眼睛显隐切换按钮
                    ImGui::SameLine();
                    ImGui::SetCursorPosY(startCursor.y + (rowH - 22.0f * curScale) * 0.5f);

                    const bool visOn = wp.enabled;
                    if (visOn) {
                        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.45f, 0.72f, 0.95f));
                        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.28f, 0.58f, 0.88f, 1.0f));
                        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.15f, 0.38f, 0.62f, 1.0f));
                    } else {
                        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.18f, 0.22f, 0.80f));
                        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.26f, 0.26f, 0.30f, 0.95f));
                        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.14f, 0.14f, 0.18f, 1.0f));
                    }
                    if (ImGui::Button("##DrawerVisToggle", ImVec2(visBtnW, 22.0f * curScale))) {
                        toToggleId = wp.id;
                    }
                    ImGui::PopStyleColor(3);

                    // 绘制小眼睛图标
                    {
                        ImVec2 eyeCtr;
                        eyeCtr.x = (ImGui::GetItemRectMin().x + ImGui::GetItemRectMax().x) * 0.5f;
                        eyeCtr.y = (ImGui::GetItemRectMin().y + ImGui::GetItemRectMax().y) * 0.5f;
                        ImU32 eyeCol = visOn ? IM_COL32(255, 255, 255, 255) : IM_COL32(140, 140, 140, 255);
                        cDraw->AddEllipse(eyeCtr, ImVec2(7.5f * curScale, 4.8f * curScale), eyeCol, 0.0f, 16, 1.4f * curScale);
                        cDraw->AddCircleFilled(eyeCtr, 2.4f * curScale, eyeCol, 16);
                        if (!visOn) {
                            cDraw->AddLine(ImVec2(eyeCtr.x - 6.5f * curScale, eyeCtr.y + 6.5f * curScale),
                                           ImVec2(eyeCtr.x + 6.5f * curScale, eyeCtr.y - 6.5f * curScale),
                                           IM_COL32(235, 95, 95, 255), 1.6f * curScale);
                        }
                    }

                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s", LanguageManager::GetText("WP_VIS_TOGGLE_TIP"));
                    }

                    ImGui::PopID();
                }

                if (!toToggleId.empty()) {
                    WaypointManager::ToggleWaypoint(toToggleId);
                    WaypointManager::SaveWaypoints();
                }

                if (!toHopId.empty()) {
                    if (viewDim == 1 && toHopWp.dimId == 0 && MapRenderState::preferOverworldWaypoints) {
                        float hopX = (float)toHopWp.x / 8.0f + 0.5f;
                        float hopZ = (float)toHopWp.z / 8.0f + 0.5f;
                        HopCameraTo(1, hopX, hopZ, g_smoothPX, g_smoothPZ, -1);
                    } else {
                        HopCameraTo(toHopWp.dimId, (float)toHopWp.x + 0.5f, (float)toHopWp.z + 0.5f, g_smoothPX, g_smoothPZ, toHopWp.isCave);
                    }
                    if (MapRenderState::bigMapCloseDrawerAfterHop) {
                        MapRenderState::bigMapWaypointDrawerOpen = false;
                        LanguageManager::SaveConfig();
                    }
                }
            }

            ImGui::EndChild();
        }
        ImGui::End();
        ImGui::PopStyleColor(2);
        ImGui::PopStyleVar(3);
    }

    inline void RenderImGuiBigMap() {
        static bool s_wasBigMapActiveLocal = false;
        static std::string s_lastRenderBigMapWorldId = "";
        bool worldChangedForBigMap = (s_lastRenderBigMapWorldId != MapRenderState::currentWorldId);
        if (worldChangedForBigMap) {
            s_lastRenderBigMapWorldId = MapRenderState::currentWorldId;
            MapRenderState::bigMapViewDimensionId = -999;
            MapRenderState::bigMapOffsetX = 0.0f;
            MapRenderState::bigMapOffsetZ = 0.0f;
            MapRenderState::cameraHopActive = false;
            MapRenderState::bigMapOverworldCave = false;
            s_gotoTargetActive = false;
            s_gotoTargetTimer = 0.0f;
        }

        if (!s_wasBigMapActiveLocal && MapRenderState::showBigMap) {
            if (!worldChangedForBigMap && MapRenderState::persistBigMapDimension && MapRenderState::lastViewedDimensionId >= 0 && MapRenderState::lastViewedDimensionId <= 2) {
                MapRenderState::bigMapViewDimensionId = MapRenderState::lastViewedDimensionId;
            }
            if (MapRenderState::bigMapFollowPlayer) {
                MapRenderState::CenterCameraOnViewDimension(g_smoothPX, g_smoothPZ);
            }
        }
        s_wasBigMapActiveLocal = MapRenderState::showBigMap;

        int currentDim = MapRenderState::currentDimensionId;
        int viewDim = MapRenderState::GetEffectiveViewDimensionId();

        // [自动维度同步与隔离] 若当前大地图查看维度与 MapCacheManager 加载的维度不一致，立即同步切换并清理旧维度 GPU 缓存
        if (MapCacheManager::GetLoadedDimensionId() != viewDim && !MapRenderState::currentWorldId.empty()) {
            MapCacheManager::SwitchViewDimension(viewDim);
            MapRenderState::clearGPUCache.store(true);
        }

        if (MapRenderState::clearGPUCache.load()) {
            for(auto& p : g_regionSRVs) if(p.second) p.second->Release();
            g_regionSRVs.clear();
            for(auto& p : g_regionTextures) if(p.second) p.second->Release();
            g_regionTextures.clear();
            for(auto& p : g_branchSRVs) if(p.second) p.second->Release();
            g_branchSRVs.clear();
            for(auto& p : g_branchTextures) if(p.second) p.second->Release();
            g_branchTextures.clear();
            MapRenderState::g_spatialCacheGen.fetch_add(1, std::memory_order_relaxed);
            MapRenderState::clearGPUCache.store(false);
        }

        // [昼夜与光照动态刷新] 当天空光照步进等级或地图光照开关变化时，标记已加载区域重新烘焙光照
        static int s_lastBigMapLightStep = -1;
        static bool s_lastBigMapLighting = true;
        int curBigMapLightStep = MapRenderState::GetCurrentLightStep(viewDim);
        if (curBigMapLightStep != s_lastBigMapLightStep || s_lastBigMapLighting != MapRenderState::mapLighting) {
            s_lastBigMapLightStep = curBigMapLightStep;
            s_lastBigMapLighting = MapRenderState::mapLighting;
            MapCacheManager::MarkAllLoadedRegionsDirty();
        }

        // [主世界地表与洞穴切换] 当查看主世界(viewDim == 0)时，由 bigMapOverworldCave 决定显示地表还是洞穴地图；
        // 下界(viewDim == 1)固定为洞穴模式(isCave = true)；末地(viewDim == 2)为常规地表(isCave = false)。
        bool isCave = (viewDim == 1) || (viewDim == 0 && MapRenderState::bigMapOverworldCave);

        ImGuiIO& io = ImGui::GetIO();

        ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
        ImGui::SetNextWindowSize(io.DisplaySize);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGuiWindowFlags window_flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | 
                                        ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | 
                                        ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus | 
                                        ImGuiWindowFlags_NoNavInputs | ImGuiWindowFlags_NoNav |
                                        ImGuiWindowFlags_NoBackground;
        
        ImGui::Begin("BigMapCanvas", nullptr, window_flags);
        ImDrawList* draw_list = ImGui::GetWindowDrawList();

        float curScale = std::clamp(MapRenderState::globalUIScale, 0.25f, 4.0f);
        ImFont* mFont = ImGui::GetFont();
        float mFontSize = ImGui::GetFontSize();

        float dimBarY = 20.0f * curScale + (mFontSize + 5.0f * curScale) * 2.0f + 6.0f * curScale;
        float gotoBarY = dimBarY + 25.0f * curScale + 6.0f * curScale;
        float drawerLeft = 20.0f * curScale;
        float drawerTop = gotoBarY + 34.0f * curScale;
        float drawerWidth = 280.0f * curScale;
        float drawerBottom = io.DisplaySize.y - 20.0f * curScale;
        float drawerHeight = drawerBottom - drawerTop;
        if (drawerHeight < 180.0f * curScale) {
            drawerHeight = 180.0f * curScale;
            drawerTop = io.DisplaySize.y - drawerHeight - 10.0f * curScale;
        }

        // [防穿透核心] 判定光标是否位于路径点抽屉面板或展开拉手上方，拦截画布拖拽与缩放
        bool isMouseOverDrawer = false;
        if (!MapRenderState::bigMapHideUI) {
            if (MapRenderState::bigMapWaypointDrawerOpen) {
                if (io.MousePos.x >= drawerLeft && io.MousePos.x <= (drawerLeft + drawerWidth) &&
                    io.MousePos.y >= drawerTop && io.MousePos.y <= (drawerTop + drawerHeight)) {
                    isMouseOverDrawer = true;
                }
            } else {
                float handleW = 96.0f * curScale;
                float handleH = 32.0f * curScale;
                if (io.MousePos.x >= drawerLeft && io.MousePos.x <= (drawerLeft + handleW) &&
                    io.MousePos.y >= drawerTop && io.MousePos.y <= (drawerTop + handleH)) {
                    isMouseOverDrawer = true;
                }
            }
        }

        // [Shift+左键框选高清PNG导出] 状态变量与浮动操作条防穿透检测
        static bool s_isDraggingMap = false;
        static bool s_isSelectingExportBox = false;
        static float s_exportDragStartX = 0.0f;
        static float s_exportDragStartZ = 0.0f;
        static std::chrono::steady_clock::time_point s_lastZoomTime{};

        float exportBarX = 0.0f, exportBarY = 0.0f, exportBarW = 0.0f, exportBarH = 0.0f;
        bool isMouseOverExportBar = false;
        if (MapRenderState::hasExportSelection && !MapRenderState::showExportPNGScreen && !MapRenderState::bigMapHideUI) {
            int sMinX = std::min(MapRenderState::exportSelMinX, MapRenderState::exportSelMaxX);
            int sMaxX = std::max(MapRenderState::exportSelMinX, MapRenderState::exportSelMaxX) + 1;
            int sMinZ = std::min(MapRenderState::exportSelMinZ, MapRenderState::exportSelMaxZ);
            int sMaxZ = std::max(MapRenderState::exportSelMinZ, MapRenderState::exportSelMaxZ) + 1;
            float e_cx = io.DisplaySize.x * 0.5f;
            float e_cy = io.DisplaySize.y * 0.5f;
            float e_sx0 = e_cx + MapRenderState::bigMapOffsetX + (sMinX - g_smoothPX) * MapRenderState::bigMapZoom;
            float e_sy0 = e_cy + MapRenderState::bigMapOffsetZ + (sMinZ - g_smoothPZ) * MapRenderState::bigMapZoom;
            float e_sx1 = e_cx + MapRenderState::bigMapOffsetX + (sMaxX - g_smoothPX) * MapRenderState::bigMapZoom;
            float e_sy1 = e_cy + MapRenderState::bigMapOffsetZ + (sMaxZ - g_smoothPZ) * MapRenderState::bigMapZoom;
            float boxMinX = std::min(e_sx0, e_sx1);
            float boxMaxX = std::max(e_sx0, e_sx1);
            float boxMinY = std::min(e_sy0, e_sy1);
            float boxMaxY = std::max(e_sy0, e_sy1);

            exportBarW = 270.0f * curScale;
            exportBarH = 32.0f * curScale;
            exportBarX = std::clamp((boxMinX + boxMaxX) * 0.5f - exportBarW * 0.5f, 15.0f * curScale, io.DisplaySize.x - exportBarW - 15.0f * curScale);
            exportBarY = boxMinY - exportBarH - 8.0f * curScale;
            if (exportBarY < 65.0f * curScale) exportBarY = boxMaxY + 8.0f * curScale;
            if (exportBarY + exportBarH > io.DisplaySize.y - 45.0f * curScale) exportBarY = io.DisplaySize.y - exportBarH - 45.0f * curScale;

            if (!s_isSelectingExportBox &&
                io.MousePos.x >= exportBarX - 4.0f * curScale && io.MousePos.x <= exportBarX + exportBarW + 4.0f * curScale &&
                io.MousePos.y >= exportBarY - 4.0f * curScale && io.MousePos.y <= exportBarY + exportBarH + 4.0f * curScale) {
                isMouseOverExportBar = true;
            }
        }

        const bool isHoveringLegend = !MapRenderState::bigMapHideUI && IsMouseOverSeedMapLegend(viewDim);
        bool isHoveringCanvas = ImGui::IsWindowHovered() && !isHoveringLegend && !isMouseOverDrawer && !isMouseOverExportBar && !MapRenderState::showExportPNGScreen;

        // [玩家锁定跟随模式 vs 自由浏览模式核心计算]
        static float s_prevBigMapPlayerX = g_smoothPX;
        static float s_prevBigMapPlayerZ = g_smoothPZ;
        static int   s_prevBigMapPlayerDim = currentDim;
        static std::string s_prevBigMapPlayerWorldId = "";
        static bool  s_prevBigMapPlayerValid = false;

        bool isWorldSwitch = (!s_prevBigMapPlayerValid || s_prevBigMapPlayerWorldId != MapRenderState::currentWorldId);
        if (isWorldSwitch || s_prevBigMapPlayerDim != currentDim) {
            s_prevBigMapPlayerX = g_smoothPX;
            s_prevBigMapPlayerZ = g_smoothPZ;
            s_prevBigMapPlayerDim = currentDim;
            s_prevBigMapPlayerWorldId = MapRenderState::currentWorldId;
            s_prevBigMapPlayerValid = true;
            if (isWorldSwitch) {
                MapRenderState::bigMapOffsetX = 0.0f;
                MapRenderState::bigMapOffsetZ = 0.0f;
                MapRenderState::cameraHopActive = false;
                s_isDraggingMap = false;
            }
        }

        if (MapRenderState::bigMapFollowPlayer) {
            // 跟随模式激活：镜头实时跟随玩家在游戏内的位移，允许用户手动拖拽平移大地图，平移后镜头仍相对玩家保持锁定跟随
            if (!MapRenderState::cameraHopActive) {
                if (viewDim != currentDim) {
                    float deltaPX = g_smoothPX - s_prevBigMapPlayerX;
                    float deltaPZ = g_smoothPZ - s_prevBigMapPlayerZ;
                    if (deltaPX != 0.0f || deltaPZ != 0.0f) {
                        if (currentDim == 0 && viewDim == 1) {
                            MapRenderState::bigMapOffsetX += deltaPX * (7.0f / 8.0f) * MapRenderState::bigMapZoom;
                            MapRenderState::bigMapOffsetZ += deltaPZ * (7.0f / 8.0f) * MapRenderState::bigMapZoom;
                        } else if (currentDim == 1 && viewDim == 0) {
                            MapRenderState::bigMapOffsetX -= deltaPX * 7.0f * MapRenderState::bigMapZoom;
                            MapRenderState::bigMapOffsetZ -= deltaPZ * 7.0f * MapRenderState::bigMapZoom;
                        } else {
                            MapRenderState::bigMapOffsetX += deltaPX * MapRenderState::bigMapZoom;
                            MapRenderState::bigMapOffsetZ += deltaPZ * MapRenderState::bigMapZoom;
                        }
                    }
                }
            }
        } else {
            // 自由浏览模式：大地图镜头固定于当前浏览的绝对世界坐标点。
            // 当玩家在游戏内移动时，自动调整 offset，使大地图地形与路径点保持绝对静止，玩家箭头在地图上自由移动
            if (!MapRenderState::cameraHopActive) {
                float deltaPX = g_smoothPX - s_prevBigMapPlayerX;
                float deltaPZ = g_smoothPZ - s_prevBigMapPlayerZ;
                if (deltaPX != 0.0f || deltaPZ != 0.0f) {
                    MapRenderState::bigMapOffsetX += deltaPX * MapRenderState::bigMapZoom;
                    MapRenderState::bigMapOffsetZ += deltaPZ * MapRenderState::bigMapZoom;
                }
            }
        }
        s_prevBigMapPlayerX = g_smoothPX;
        s_prevBigMapPlayerZ = g_smoothPZ;
        s_prevBigMapPlayerDim = currentDim;

        // [P1] 镜头平滑跳转对齐插值更新 (Camera Hopping / Pan Animation)
        if (MapRenderState::cameraHopActive) {
            if (s_isDraggingMap || (io.MouseWheel != 0.0f && isHoveringCanvas)) {
                MapRenderState::cameraHopActive = false;
            } else {
                auto now = std::chrono::steady_clock::now();
                float elapsed = std::chrono::duration<float>(now - MapRenderState::cameraHopStartTime).count();
                float t = elapsed / MapRenderState::cameraHopDuration;
                if (t >= 1.0f) {
                    MapRenderState::bigMapOffsetX = MapRenderState::cameraHopTargetOffsetX;
                    MapRenderState::bigMapOffsetZ = MapRenderState::cameraHopTargetOffsetZ;
                    MapRenderState::cameraHopActive = false;
                } else {
                    float ease = 1.0f - std::pow(1.0f - t, 3.0f); // Ease-Out Cubic
                    MapRenderState::bigMapOffsetX = MapRenderState::cameraHopStartOffsetX +
                        (MapRenderState::cameraHopTargetOffsetX - MapRenderState::cameraHopStartOffsetX) * ease;
                    MapRenderState::bigMapOffsetZ = MapRenderState::cameraHopStartOffsetZ +
                        (MapRenderState::cameraHopTargetOffsetZ - MapRenderState::cameraHopStartOffsetZ) * ease;
                }
            }
        }

        float curHoverWx = g_smoothPX + (io.MousePos.x - io.DisplaySize.x * 0.5f - MapRenderState::bigMapOffsetX) / MapRenderState::bigMapZoom;
        float curHoverWz = g_smoothPZ + (io.MousePos.y - io.DisplaySize.y * 0.5f - MapRenderState::bigMapOffsetZ) / MapRenderState::bigMapZoom;

        // [框选导出高清 PNG 快捷键检测]
        // 允许用户自定义单键（如默认 Shift）或组合键（如 Ctrl+Shift+X）。禁用或打字时不触发。
        const auto exportHk = ::ChiyanMap::Input::GetEffectiveHotkey(HotkeyAction::SelectExportArea);
        auto checkSelectExportAreaHeld = [&]() -> bool {
            bool isTyping = NativeIME::isTyping.load() || (ImGui::GetCurrentContext() && ImGui::GetIO().WantTextInput);
            if (isTyping || MapRenderState::g_listeningHotkey != nullptr) return false;

            // 原生键位注册接管后，界面未激活时由 KeyHandle 的 down/up 回调维护；界面激活时 WndProc 会吞掉按键，因此改由实时按键检测。
            if (::ChiyanMap::Input::IsNativeHotkeyManaged(HotkeyAction::SelectExportArea) && !MapRenderState::IsUIActive()) {
                return g_nativeSelectExportHeld.load(std::memory_order_relaxed);
            }

            const auto& hk = exportHk;
            if (hk.IsEmpty()) return false;

            bool isCtrlPhys = ((ReadPhysicalKeyState(VK_CONTROL) & 0x8000) != 0) || ((ReadPhysicalKeyState(VK_LCONTROL) & 0x8000) != 0) || ((ReadPhysicalKeyState(VK_RCONTROL) & 0x8000) != 0) || ((GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0) || io.KeyCtrl;
            bool isShiftPhys = ((ReadPhysicalKeyState(VK_SHIFT) & 0x8000) != 0) || ((ReadPhysicalKeyState(VK_LSHIFT) & 0x8000) != 0) || ((ReadPhysicalKeyState(VK_RSHIFT) & 0x8000) != 0) || ((GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0) || ((GetAsyncKeyState(VK_LSHIFT) & 0x8000) != 0) || ((GetAsyncKeyState(VK_RSHIFT) & 0x8000) != 0) || io.KeyShift;
            bool isAltPhys = ((ReadPhysicalKeyState(VK_MENU) & 0x8000) != 0) || ((ReadPhysicalKeyState(VK_LMENU) & 0x8000) != 0) || ((ReadPhysicalKeyState(VK_RMENU) & 0x8000) != 0) || ((GetAsyncKeyState(VK_MENU) & 0x8000) != 0) || io.KeyAlt;

            auto isKeyPhysDown = [&](int vk) -> bool {
                if (vk == 0) return false;
                if (vk == VK_SHIFT || vk == VK_LSHIFT || vk == VK_RSHIFT) return isShiftPhys;
                if (vk == VK_CONTROL || vk == VK_LCONTROL || vk == VK_RCONTROL) return isCtrlPhys;
                if (vk == VK_MENU || vk == VK_LMENU || vk == VK_RMENU) return isAltPhys;
                if ((ReadPhysicalKeyState(vk) & 0x8000) != 0) return true;
                if ((GetAsyncKeyState(vk) & 0x8000) != 0) return true;
                ImGuiKey imgKey = VirtualKeyToImGuiKey(vk);
                if (imgKey != ImGuiKey_None && ImGui::IsKeyDown(imgKey)) return true;
                return false;
            };

            if (!isKeyPhysDown(hk.key)) return false;

            bool reqCtrl  = (hk.modifiers & MapRenderState::Hotkey::HK_MOD_CTRL) != 0;
            bool reqShift = (hk.modifiers & MapRenderState::Hotkey::HK_MOD_SHIFT) != 0;
            bool reqAlt   = (hk.modifiers & MapRenderState::Hotkey::HK_MOD_ALT) != 0;

            bool ctrlMatch  = (hk.key == VK_CONTROL || hk.key == VK_LCONTROL || hk.key == VK_RCONTROL) ? true : (reqCtrl == isCtrlPhys);
            bool shiftMatch = (hk.key == VK_SHIFT   || hk.key == VK_LSHIFT   || hk.key == VK_RSHIFT)   ? true : (reqShift == isShiftPhys);
            bool altMatch   = (hk.key == VK_MENU    || hk.key == VK_LMENU    || hk.key == VK_RMENU)    ? true : (reqAlt == isAltPhys);

            return ctrlMatch && shiftMatch && altMatch;
        };
        bool isShiftHeld = checkSelectExportAreaHeld();
        if (isShiftHeld && (exportHk.key == VK_SHIFT || (exportHk.modifiers & MapRenderState::Hotkey::HK_MOD_SHIFT))) {
            io.KeyShift = true;
        }

        // 按住框选热键悬停在画布上时，呈现十字准星光标，提示可进行区域框选
        if (isHoveringCanvas && isShiftHeld) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
        }

        bool isTyping = NativeIME::isTyping.load() || (ImGui::GetCurrentContext() && ImGui::GetIO().WantTextInput);
        bool isSpaceHeld = !isTyping && (ImGui::IsKeyDown(ImGuiKey_Space) || ((ReadPhysicalKeyState(VK_SPACE) & 0x8000) != 0));

        // 涂鸦标注模式输入优先接管
        bool isDrawingConsumed = false;
        if (DrawingManager::s_drawingMode && !isSpaceHeld && !isShiftHeld) {
            isDrawingConsumed = DrawingManager::HandleBigMapCanvasInput(isHoveringCanvas, curHoverWx, curHoverWz, MapRenderState::bigMapZoom, isShiftHeld);
        }

        // 鼠标中键平移地图，或 Space+鼠标悬停平移手势
        static bool s_isMidDraggingMap = false;
        // 失焦/重新聚焦切回时，强制清除残留拖拽状态并忽略当帧异常 MouseDelta
        bool bigMapHwndForeground = (g_hWnd && GetForegroundWindow() == g_hWnd && !IsIconic(g_hWnd));
        if (g_bigMapFocusLostReset.exchange(false, std::memory_order_relaxed) || !bigMapHwndForeground) {
            s_isDraggingMap = false;
            s_isMidDraggingMap = false;
            s_isSelectingExportBox = false;
            io.MouseDelta = ImVec2(0.0f, 0.0f);
        }
        if (isHoveringCanvas) {
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Middle)) {
                s_isMidDraggingMap = true;
            }
            if (isSpaceHeld) {
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            }
        }
        if (s_isMidDraggingMap) {
            if (ImGui::IsMouseDown(ImGuiMouseButton_Middle)) {
                MapRenderState::bigMapOffsetX += io.MouseDelta.x;
                MapRenderState::bigMapOffsetZ += io.MouseDelta.y;
            } else {
                s_isMidDraggingMap = false;
            }
        }

        // 核心交互：鼠标左键按下触发
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && isHoveringCanvas) {
            if (isShiftHeld) {
                s_isSelectingExportBox = true;
                s_isDraggingMap = false;
                s_exportDragStartX = curHoverWx;
                s_exportDragStartZ = curHoverWz;
                int sx = (int)std::floor(curHoverWx);
                int sz = (int)std::floor(curHoverWz);
                MapRenderState::exportSelMinX = sx;
                MapRenderState::exportSelMaxX = sx;
                MapRenderState::exportSelMinZ = sz;
                MapRenderState::exportSelMaxZ = sz;
                MapRenderState::hasExportSelection = true;
            } else if (!isDrawingConsumed && (!DrawingManager::s_drawingMode || isSpaceHeld)) {
                s_isDraggingMap = true;
                s_isSelectingExportBox = false;
            }
        }

        // 动态接管：如果在按住左键拖拽地图过程中用户按下了 Shift，立即无缝转为框选模式
        if (s_isDraggingMap && isShiftHeld && !s_isSelectingExportBox) {
            s_isDraggingMap = false;
            s_isSelectingExportBox = true;
            s_exportDragStartX = curHoverWx;
            s_exportDragStartZ = curHoverWz;
            int sx = (int)std::floor(curHoverWx);
            int sz = (int)std::floor(curHoverWz);
            MapRenderState::exportSelMinX = sx;
            MapRenderState::exportSelMaxX = sx;
            MapRenderState::exportSelMinZ = sz;
            MapRenderState::exportSelMaxZ = sz;
            MapRenderState::hasExportSelection = true;
        }

        // 容错补充：只要按住左键且按住 Shift，若尚未处于框选状态且悬停在画布上，无条件启动框选（杜绝跳帧漏击）
        if (ImGui::IsMouseDown(ImGuiMouseButton_Left) && isShiftHeld && !s_isSelectingExportBox && isHoveringCanvas) {
            s_isSelectingExportBox = true;
            s_isDraggingMap = false;
            s_exportDragStartX = curHoverWx;
            s_exportDragStartZ = curHoverWz;
            int sx = (int)std::floor(curHoverWx);
            int sz = (int)std::floor(curHoverWz);
            MapRenderState::exportSelMinX = sx;
            MapRenderState::exportSelMaxX = sx;
            MapRenderState::exportSelMinZ = sz;
            MapRenderState::exportSelMaxZ = sz;
            MapRenderState::hasExportSelection = true;
        }

        if (s_isSelectingExportBox) {
            s_isDraggingMap = false;
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
            int curX = (int)std::floor(curHoverWx);
            int curZ = (int)std::floor(curHoverWz);
            int startX = (int)std::floor(s_exportDragStartX);
            int startZ = (int)std::floor(s_exportDragStartZ);
            MapRenderState::exportSelMinX = std::min(startX, curX);
            MapRenderState::exportSelMaxX = std::max(startX, curX);
            MapRenderState::exportSelMinZ = std::min(startZ, curZ);
            MapRenderState::exportSelMaxZ = std::max(startZ, curZ);
            MapRenderState::hasExportSelection = true;
        } else if (s_isDraggingMap && (!DrawingManager::s_drawingMode || isSpaceHeld)) {
            MapRenderState::bigMapOffsetX += io.MouseDelta.x;
            MapRenderState::bigMapOffsetZ += io.MouseDelta.y;
        }

        if (ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
            if (s_isSelectingExportBox) {
                s_isSelectingExportBox = false;
                int boxW = MapRenderState::exportSelMaxX - MapRenderState::exportSelMinX + 1;
                int boxH = MapRenderState::exportSelMaxZ - MapRenderState::exportSelMinZ + 1;
                float screenDx = (curHoverWx - s_exportDragStartX) * MapRenderState::bigMapZoom;
                float screenDz = (curHoverWz - s_exportDragStartZ) * MapRenderState::bigMapZoom;
                bool movedEnough = (screenDx * screenDx + screenDz * screenDz) >= 25.0f;
                if ((boxW >= 2 && boxH >= 2) || movedEnough) {
                    MapRenderState::hasExportSelection = true;
                    MapRenderState::exportForceFullMap = false; // 框选区域后自动以选区为主
                    LanguageManager::SaveConfig();
                    MapCacheManager::InvalidateExportPreview();
                    MapRenderState::OpenExportPNGScreen();
                } else {
                    MapRenderState::hasExportSelection = false;
                }
            }
            s_isDraggingMap = false;
        }
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            s_isDraggingMap = false;
            s_isSelectingExportBox = false;
        }

        // [方向键 16 格步进平移] 无文本输入时按 ↑/↓/←/→ 每次平移 1 个区块
        if (!isTyping && !MapRenderState::showExportPNGScreen && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId)) {
            float panStepPx = 16.0f * MapRenderState::bigMapZoom;
            bool panned = false;
            if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow, true))  { MapRenderState::bigMapOffsetX += panStepPx; panned = true; }
            if (ImGui::IsKeyPressed(ImGuiKey_RightArrow, true)) { MapRenderState::bigMapOffsetX -= panStepPx; panned = true; }
            if (ImGui::IsKeyPressed(ImGuiKey_UpArrow, true))    { MapRenderState::bigMapOffsetZ += panStepPx; panned = true; }
            if (ImGui::IsKeyPressed(ImGuiKey_DownArrow, true))  { MapRenderState::bigMapOffsetZ -= panStepPx; panned = true; }
            if (panned) {
                MapRenderState::bigMapFollowPlayer = false;
            }
        }

        if (io.MouseWheel != 0.0f && isHoveringCanvas) {
            s_lastZoomTime = std::chrono::steady_clock::now();
            float oldZoom = MapRenderState::bigMapZoom;
            float zoomRate = io.KeyCtrl ? 1.30f : 1.15f;
            float newZoom = std::clamp(oldZoom * std::pow(zoomRate, io.MouseWheel), MapRenderState::GetBigMapMinZoom(), MapRenderState::GetBigMapMaxZoom());
            if (newZoom != oldZoom) {
                float k = newZoom / oldZoom;
                MapRenderState::bigMapZoom = newZoom;
                float cx = io.DisplaySize.x * 0.5f + MapRenderState::bigMapOffsetX;
                float cy = io.DisplaySize.y * 0.5f + MapRenderState::bigMapOffsetZ;
                float dx = io.MousePos.x - cx;
                float dy = io.MousePos.y - cy;
                
                MapRenderState::bigMapOffsetX -= dx * (k - 1.0f);
                MapRenderState::bigMapOffsetZ -= dy * (k - 1.0f);
            }
        }

        draw_list->AddRectFilled(ImVec2(0, 0), io.DisplaySize, IM_COL32(20, 20, 20, 255));

        float cx = io.DisplaySize.x * 0.5f;
        float cy = io.DisplaySize.y * 0.5f;

        // 实时记录当前大地图真实视野范围，供 PNG 导出 (Force Full Map: 关) 使用
        float baseMinWx = g_smoothPX - (cx + MapRenderState::bigMapOffsetX) / MapRenderState::bigMapZoom;
        float baseMaxWx = g_smoothPX + (cx - MapRenderState::bigMapOffsetX) / MapRenderState::bigMapZoom;
        float baseMinWz = g_smoothPZ - (cy + MapRenderState::bigMapOffsetZ) / MapRenderState::bigMapZoom;
        float baseMaxWz = g_smoothPZ + (cy - MapRenderState::bigMapOffsetZ) / MapRenderState::bigMapZoom;
        MapRenderState::exportViewMinX = (int)std::floor(baseMinWx);
        MapRenderState::exportViewMaxX = (int)std::ceil(baseMaxWx);
        MapRenderState::exportViewMinZ = (int)std::floor(baseMinWz);
        MapRenderState::exportViewMaxZ = (int)std::ceil(baseMaxWz);

        // [打开地图过渡动画] 开启时，打开全屏大地图前 0.22 秒执行三次缓出平滑缩放过渡动画
        float savedBigMapZoom = MapRenderState::bigMapZoom;
        float savedBigMapOffsetX = MapRenderState::bigMapOffsetX;
        float savedBigMapOffsetZ = MapRenderState::bigMapOffsetZ;
        bool isOpeningAnim = false;
        if (MapRenderState::openingAnimation) {
            auto nowAnim = std::chrono::steady_clock::now();
            float elapsedSec = std::chrono::duration<float>(nowAnim - MapRenderState::g_bigMapOpenTime).count();
            constexpr float kAnimDuration = 0.22f;
            if (elapsedSec >= 0.0f && elapsedSec < kAnimDuration) {
                isOpeningAnim = true;
                float t = elapsedSec / kAnimDuration;
                float invT = 1.0f - t;
                float easeOutCubic = 1.0f - invT * invT * invT;
                float animScale = 0.72f + 0.28f * easeOutCubic;
                MapRenderState::bigMapZoom = savedBigMapZoom * animScale;
                MapRenderState::bigMapOffsetX = savedBigMapOffsetX * animScale;
                MapRenderState::bigMapOffsetZ = savedBigMapOffsetZ * animScale;
            }
        }

        float minWx = g_smoothPX - (cx + MapRenderState::bigMapOffsetX) / MapRenderState::bigMapZoom;
        float maxWx = g_smoothPX + (cx - MapRenderState::bigMapOffsetX) / MapRenderState::bigMapZoom;
        float minWz = g_smoothPZ - (cy + MapRenderState::bigMapOffsetZ) / MapRenderState::bigMapZoom;
        float maxWz = g_smoothPZ + (cy - MapRenderState::bigMapOffsetZ) / MapRenderState::bigMapZoom;

        int startRx = (int)std::floor(minWx / 256.0f);
        int endRx   = (int)std::floor(maxWx / 256.0f);
        int startRz = (int)std::floor(minWz / 256.0f);
        int endRz   = (int)std::floor(maxWz / 256.0f);

        // 记录当前视口覆盖的 Region 范围，供 Reload Viewed Regions 使用
        MapRenderState::g_viewedMinRx = startRx;
        MapRenderState::g_viewedMaxRx = endRx;
        MapRenderState::g_viewedMinRz = startRz;
        MapRenderState::g_viewedMaxRz = endRz;

        int texturesCreatedThisFrame = 0;

        // 运动状态检测：拖拽平移、快速滚轮缩放、UI缩放按钮、选区拖拽、镜头跳转动画或开启动画期间
        auto nowMotionTime = std::chrono::steady_clock::now();
        float zoomElapsedMs = std::chrono::duration<float, std::milli>(nowMotionTime - s_lastZoomTime).count();
        bool isActivelyZooming = (zoomElapsedMs < 250.0f);
        bool isMapInMotion = s_isDraggingMap || s_isMidDraggingMap || isActivelyZooming || s_isSelectingExportBox || MapRenderState::cameraHopActive || isOpeningAnim;

        // 时间预算控制：运动期间严格控制单帧构建耗时不超过 0.5ms，静止时放宽至 3.5ms
        auto tBuildStart = std::chrono::steady_clock::now();
        float maxBuildTimeMs = isMapInMotion ? 0.5f : 3.5f;
        auto isOverBudget = [&]() -> bool {
            return std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - tBuildStart).count() >= maxBuildTimeMs;
        };

        {
            // [统一渲染] 所有维度(地表/洞穴/下界/末地)均使用缓存区域纹理
            // 洞穴/下界扫描数据已通过 UpdateFromScan 写入缓存, 可显示所有已保存数据
            // UpdateMapTexture 仍为小地图提供实时纹理
            UpdateMapTexture();

            // 1. 显存 GC 智能保护：仅淘汰视野外部且最远离中心的过剩纹理，绝对禁止淘汰视口内正在可见的纹理！（运动中或窗口失焦时跳过以杜绝微卡顿）
            static int s_vramGcTimer = 0;
            if (bigMapHwndForeground && !isMapInMotion && ++s_vramGcTimer > 300) {
                s_vramGcTimer = 0;
                // 单区域高精纹理缓存门限：提升至 1024 个（约 256MB 显存），并严禁淘汰视口内部可见区域
                if (g_regionSRVs.size() > 1024) {
                    std::vector<std::pair<uint64_t, float>> candidates;
                    float viewCenterRx = (startRx + endRx) * 0.5f;
                    float viewCenterRz = (startRz + endRz) * 0.5f;
                    for (auto& p : g_regionSRVs) {
                        int rx, rz; MapCacheManager::DecodeRegionHash(p.first, rx, rz);
                        // 核心保护：若处于当前视口可见范围内，绝对禁止淘汰！
                        if (rx >= startRx && rx <= endRx && rz >= startRz && rz <= endRz) {
                            continue;
                        }
                        float dx = (float)rx - viewCenterRx;
                        float dz = (float)rz - viewCenterRz;
                        candidates.push_back({p.first, dx * dx + dz * dz});
                    }
                    std::sort(candidates.begin(), candidates.end(), [](const auto& a, const auto& b) {
                        return a.second > b.second;
                    });
                    size_t targetKeep = 1024;
                    if (g_regionSRVs.size() > targetKeep) {
                        size_t toRemove = std::min(g_regionSRVs.size() - targetKeep, candidates.size());
                        for (size_t i = 0; i < toRemove; ++i) {
                            uint64_t k = candidates[i].first;
                            if (g_regionSRVs[k]) g_regionSRVs[k]->Release();
                            g_regionSRVs.erase(k);
                            if (g_regionTextures[k]) g_regionTextures[k]->Release();
                            g_regionTextures.erase(k);
                            // 注意：严禁在此调用 MarkTextureDirty(k)！释放显存不等于磁盘数据改变，
                            // 否则会导致脏标记死循环和地貌反复变黑！
                        }
                    }
                }

                // 金字塔分支合并纹理门限：提升至 1024 个（约 256MB 显存），严禁淘汰当前视口分支
                if (g_branchSRVs.size() > 1024) {
                    std::vector<std::pair<uint64_t, float>> branchCandidates;
                    float viewCenterRx = (startRx + endRx) * 0.5f;
                    float viewCenterRz = (startRz + endRz) * 0.5f;
                    for (auto& p : g_branchSRVs) {
                        int bLevel = 1, brx = 0, brz = 0;
                        bool bCave = false;
                        MapCacheManager::DecodeBranchHash(p.first, bLevel, brx, brz, bCave);
                        int bSpan = (1 << bLevel);
                        int bMinRx = brx * bSpan;
                        int bMaxRx = bMinRx + bSpan - 1;
                        int bMinRz = brz * bSpan;
                        int bMaxRz = bMinRz + bSpan - 1;
                        // 核心保护：若分支与当前大地图视口有交集，绝对禁止淘汰！
                        if (!(bMaxRx < startRx || bMinRx > endRx || bMaxRz < startRz || bMinRz > endRz)) {
                            continue;
                        }
                        float brCenterX = (float)bMinRx + (float)bSpan * 0.5f;
                        float brCenterZ = (float)bMinRz + (float)bSpan * 0.5f;
                        float dx = brCenterX - viewCenterRx;
                        float dz = brCenterZ - viewCenterRz;
                        branchCandidates.push_back({p.first, dx * dx + dz * dz});
                    }
                    std::sort(branchCandidates.begin(), branchCandidates.end(), [](const auto& a, const auto& b) {
                        return a.second > b.second;
                    });
                    size_t targetKeep = 1024;
                    if (g_branchSRVs.size() > targetKeep) {
                        size_t toRemove = std::min(g_branchSRVs.size() - targetKeep, branchCandidates.size());
                        for (size_t i = 0; i < toRemove; ++i) {
                            uint64_t bk = branchCandidates[i].first;
                            if (g_branchSRVs[bk]) g_branchSRVs[bk]->Release();
                            g_branchSRVs.erase(bk);
                            if (g_branchTextures[bk]) g_branchTextures[bk]->Release();
                            g_branchTextures.erase(bk);
                        }
                    }
                }
            }

            // 2. 硬件采样器平滑设置：缩小时启用线性滤波，放大时启用点采样保持像素风格
            if (MapRenderState::bigMapZoom < 1.0f) {
                draw_list->AddCallback(LinearSamplerCallback, nullptr);
            } else {
                draw_list->AddCallback(PointSamplerCallback, nullptr);
            }

            // 3. 异步批量更新当前脏纹理，受单帧配额 8 严格限制（拖拽平移、快速缩放或窗口失焦期间暂停更新以确保极致流畅）
            if (bigMapHwndForeground && !isMapInMotion) {
                std::vector<uint64_t> dirtyHashes;
                MapCacheManager::PopDirtyTextureHashes(dirtyHashes, 8);
                for (uint64_t dHash : dirtyHashes) {
                    if (isOverBudget()) break;
                    UpdateRegionTexture(dHash, texturesCreatedThisFrame);
                }
            }

            // 4. 视口真实区域无锁直出与按需加载
            uint32_t curSpatialGen = MapRenderState::g_spatialCacheGen.load(std::memory_order_relaxed);
            static uint32_t s_localSpatialGen = 0xFFFFFFFFu;

            bool useBranchPyramid = MapRenderState::g_multiLevelPyramid && (MapRenderState::bigMapZoom < 0.5f);
            if (useBranchPyramid) {
                int pyramidLevel = (MapRenderState::bigMapZoom < 0.25f) ? 2 : 1;
                int span = (1 << pyramidLevel);
                float branchWorldSize = 256.0f * (float)span;

                // 带 Margin 边缘缓冲的分支空间缓存：拖拽平移过程中只要视口未移出 Margin 范围，完全跳过磁盘文件表遍历与锁竞争
                static int s_cachedBranchMinRx = 0, s_cachedBranchMaxRx = -1;
                static int s_cachedBranchMinRz = 0, s_cachedBranchMaxRz = -1;
                static int s_cachedPyramidLevel = -1;
                static bool s_cachedBranchCave = false;
                static std::vector<uint64_t> s_cachedBranchHashesInView;

                if (s_localSpatialGen != curSpatialGen) {
                    s_cachedBranchMaxRx = -1; // 强制失效缓存
                }

                int margin = span * 8; // 预留 8 个分支跨度的外扩缓冲，避免边缘拖拽时频繁重新空间查询
                bool branchCacheValid = (startRx >= s_cachedBranchMinRx && endRx <= s_cachedBranchMaxRx &&
                                         startRz >= s_cachedBranchMinRz && endRz <= s_cachedBranchMaxRz &&
                                         pyramidLevel == s_cachedPyramidLevel && isCave == s_cachedBranchCave);

                if (!branchCacheValid) {
                    s_cachedBranchMinRx = startRx - margin;
                    s_cachedBranchMaxRx = endRx + margin;
                    s_cachedBranchMinRz = startRz - margin;
                    s_cachedBranchMaxRz = endRz + margin;
                    s_cachedPyramidLevel = pyramidLevel;
                    s_cachedBranchCave = isCave;
                    MapCacheManager::GetExistingBranchHashesInView(s_cachedBranchMinRx, s_cachedBranchMaxRx, s_cachedBranchMinRz, s_cachedBranchMaxRz, pyramidLevel, isCave, s_cachedBranchHashesInView);
                }

                // 脏分支版本化零锁检测机制：单次原子读取版本号，仅当版本号变更时单次批量获取脏集合，彻底杜绝遍历几百个分支时的反复加锁竞争
                static std::unordered_set<uint64_t> s_dirtyBranchesInView;
                static uint32_t s_cachedDirtyBranchVersion = 0xFFFFFFFFu;
                uint32_t currentDirtyVer = MapCacheManager::GetBranchDirtyVersion();
                if (!isMapInMotion && s_cachedDirtyBranchVersion != currentDirtyVer) {
                    MapCacheManager::GetDirtyBranchSet(s_dirtyBranchesInView, s_cachedDirtyBranchVersion);
                }

                int branchesCreatedThisFrame = 0;
                float viewCenterWx = (minWx + maxWx) * 0.5f;
                float viewCenterWz = (minWz + maxWz) * 0.5f;
                float centerBrxF = viewCenterWx / branchWorldSize - 0.5f;
                float centerBrzF = viewCenterWz / branchWorldSize - 0.5f;

                // 维护距离视野中心最近的待构建分支候选列表（最多 8 个候选）
                struct BranchCandidate {
                    uint64_t hash;
                    float distSq;
                };
                BranchCandidate candidates[8];
                int candCount = 0;

                // 第一阶段：遍历视口分支并绘制已就绪分支纹理
                for (uint64_t bHash : s_cachedBranchHashesInView) {
                    int bLevel = 1, brx = 0, brz = 0;
                    bool bCave = false;
                    MapCacheManager::DecodeBranchHash(bHash, bLevel, brx, brz, bCave);

                    int bMinRx = brx * span;
                    int bMaxRx = bMinRx + span - 1;
                    int bMinRz = brz * span;
                    int bMaxRz = bMinRz + span - 1;
                    if (bMaxRx < startRx || bMinRx > endRx || bMaxRz < startRz || bMinRz > endRz) {
                        continue;
                    }

                    auto bIt = g_branchSRVs.find(bHash);
                    bool isKnown = (bIt != g_branchSRVs.end());
                    bool hasValidTexture = (isKnown && bIt->second != nullptr);
                    if (hasValidTexture) {
                        float sx_min = std::floor(cx + (brx * branchWorldSize - g_smoothPX) * MapRenderState::bigMapZoom + MapRenderState::bigMapOffsetX);
                        float sy_min = std::floor(cy + (brz * branchWorldSize - g_smoothPZ) * MapRenderState::bigMapZoom + MapRenderState::bigMapOffsetZ);
                        float sx_max = std::floor(cx + ((brx + 1) * branchWorldSize - g_smoothPX) * MapRenderState::bigMapZoom + MapRenderState::bigMapOffsetX);
                        float sy_max = std::floor(cy + ((brz + 1) * branchWorldSize - g_smoothPZ) * MapRenderState::bigMapZoom + MapRenderState::bigMapOffsetZ);
                        draw_list->AddImage((void*)bIt->second, ImVec2(sx_min, sy_min), ImVec2(sx_max, sy_max));
                    }

                    // 零锁脏检查：从版本化无锁快照比对，仅当分支未探知或明确脏时才加入构建候选队列
                    bool isDirty = isKnown && (s_dirtyBranchesInView.find(bHash) != s_dirtyBranchesInView.end());
                    if (!isKnown || isDirty) {
                        float dAx = (float)brx - centerBrxF;
                        float dAz = (float)brz - centerBrzF;
                        float distSq = dAx * dAx + dAz * dAz;
                        if (candCount < 8) {
                            candidates[candCount++] = { bHash, distSq };
                        } else {
                            int worstIdx = 0;
                            for (int ci = 1; ci < 8; ++ci) {
                                if (candidates[ci].distSq > candidates[worstIdx].distSq) worstIdx = ci;
                            }
                            if (distSq < candidates[worstIdx].distSq) {
                                candidates[worstIdx] = { bHash, distSq };
                            }
                        }
                    }
                }

                // 第二阶段：平滑回退绘制未就绪分支下的子叶子区域纹理
                // 关键优化：若子区域对应的父级分支在 g_branchSRVs 中已经拥有有效纹理（已在第一阶段绘制），
                // 则直接跳过该叶子区域的重复绘制！杜绝数百个多余的 DrawIndexed 与纹理绑定开销！
                for (const auto& [leafHash, srv] : g_regionSRVs) {
                    if (!srv) continue;
                    if (MapCacheManager::IsCaveHash(leafHash) != isCave) continue;
                    int rx = 0, rz = 0;
                    MapCacheManager::DecodeRegionHash(leafHash, rx, rz);
                    if (rx < startRx || rx > endRx || rz < startRz || rz > endRz) continue;

                    int brx = rx >> pyramidLevel;
                    int brz = rz >> pyramidLevel;
                    uint64_t parentBranchHash = MapCacheManager::GetBranchHash(pyramidLevel, brx, brz, isCave);
                    auto pIt = g_branchSRVs.find(parentBranchHash);
                    if (pIt != g_branchSRVs.end() && pIt->second != nullptr) {
                        continue;
                    }

                    float sx_min = std::floor(cx + (rx * 256.0f - g_smoothPX) * MapRenderState::bigMapZoom + MapRenderState::bigMapOffsetX);
                    float sy_min = std::floor(cy + (rz * 256.0f - g_smoothPZ) * MapRenderState::bigMapZoom + MapRenderState::bigMapOffsetZ);
                    float sx_max = std::floor(cx + ((rx + 1) * 256.0f - g_smoothPX) * MapRenderState::bigMapZoom + MapRenderState::bigMapOffsetX);
                    float sy_max = std::floor(cy + ((rz + 1) * 256.0f - g_smoothPZ) * MapRenderState::bigMapZoom + MapRenderState::bigMapOffsetZ);
                    draw_list->AddImage((void*)srv, ImVec2(sx_min, sy_min), ImVec2(sx_max, sy_max));
                }

                // 第三阶段：按距离视野中心由近及远构建分支纹理
                // 拖拽平移期间跳过同步多区域烘焙，确保拖动绝对丝滑；缩放等运动期间仅允许极小配额
                int branchQuota = (s_isDraggingMap || s_isMidDraggingMap) ? 0 : (isMapInMotion ? (pyramidLevel == 2 ? 0 : 1) : 3);
                if (candCount > 1) {
                    std::sort(candidates, candidates + candCount, [](const auto& a, const auto& b) {
                        return a.distSq < b.distSq;
                    });
                }
                for (int ci = 0; ci < candCount && branchesCreatedThisFrame < branchQuota; ++ci) {
                    if (isOverBudget()) break;
                    UpdateBranchTexture(candidates[ci].hash, branchesCreatedThisFrame, branchQuota);
                }
            } else {
                // 常规模式：带 Margin 边缘缓冲的真实区域空间缓存
                static int s_cachedRegionMinRx = 0, s_cachedRegionMaxRx = -1;
                static int s_cachedRegionMinRz = 0, s_cachedRegionMaxRz = -1;
                static bool s_cachedRegionCave = false;
                static std::vector<uint64_t> s_cachedExistingInView;

                if (s_localSpatialGen != curSpatialGen) {
                    s_cachedRegionMaxRx = -1; // 强制失效缓存
                }

                int margin = 8; // 预留 8 个 Region 外扩缓冲，平移时减少重复空间索引查询
                bool regionCacheValid = (startRx >= s_cachedRegionMinRx && endRx <= s_cachedRegionMaxRx &&
                                         startRz >= s_cachedRegionMinRz && endRz <= s_cachedRegionMaxRz &&
                                         isCave == s_cachedRegionCave);

                if (!regionCacheValid) {
                    s_cachedRegionMinRx = startRx - margin;
                    s_cachedRegionMaxRx = endRx + margin;
                    s_cachedRegionMinRz = startRz - margin;
                    s_cachedRegionMaxRz = endRz + margin;
                    s_cachedRegionCave = isCave;
                    MapCacheManager::GetExistingRegionHashesInView(s_cachedRegionMinRx, s_cachedRegionMaxRx, s_cachedRegionMinRz, s_cachedRegionMaxRz, isCave, s_cachedExistingInView);
                }

                std::vector<uint64_t> missingHashes;
                for (uint64_t hash : s_cachedExistingInView) {
                    int rx, rz; MapCacheManager::DecodeRegionHash(hash, rx, rz);
                    if (rx < startRx || rx > endRx || rz < startRz || rz > endRz) continue;

                    auto srvIt = g_regionSRVs.find(hash);
                    if (srvIt != g_regionSRVs.end() && srvIt->second != nullptr) {
                        float sx_min = std::floor(cx + (rx * 256.0f - g_smoothPX) * MapRenderState::bigMapZoom + MapRenderState::bigMapOffsetX);
                        float sy_min = std::floor(cy + (rz * 256.0f - g_smoothPZ) * MapRenderState::bigMapZoom + MapRenderState::bigMapOffsetZ);
                        float sx_max = std::floor(cx + ((rx + 1) * 256.0f - g_smoothPX) * MapRenderState::bigMapZoom + MapRenderState::bigMapOffsetX);
                        float sy_max = std::floor(cy + ((rz + 1) * 256.0f - g_smoothPZ) * MapRenderState::bigMapZoom + MapRenderState::bigMapOffsetZ);
                        draw_list->AddImage((void*)srvIt->second, ImVec2(sx_min, sy_min), ImVec2(sx_max, sy_max));
                    } else {
                        missingHashes.push_back(hash);
                    }
                }

                // 视口内缺失区域异步配额建图：拖拽平移期间暂停同步建图以杜绝卡顿，松手下一帧立即补全
                int regionQuota = (s_isDraggingMap || s_isMidDraggingMap) ? 0 : (isMapInMotion ? 1 : 4);
                if (!missingHashes.empty() && texturesCreatedThisFrame < regionQuota) {
                    float viewCenterWx = (minWx + maxWx) * 0.5f;
                    float viewCenterWz = (minWz + maxWz) * 0.5f;
                    float centerRxF = viewCenterWx / 256.0f - 0.5f;
                    float centerRzF = viewCenterWz / 256.0f - 0.5f;

                    size_t sortCount = std::min<size_t>((size_t)regionQuota, missingHashes.size());
                    std::partial_sort(missingHashes.begin(), missingHashes.begin() + sortCount, missingHashes.end(), [&](uint64_t a, uint64_t b) {
                        int ax, az; MapCacheManager::DecodeRegionHash(a, ax, az);
                        int bx, bz; MapCacheManager::DecodeRegionHash(b, bx, bz);
                        float dAx = (float)ax - centerRxF;
                        float dAz = (float)az - centerRzF;
                        float dBx = (float)bx - centerRxF;
                        float dBz = (float)bz - centerRzF;
                        return (dAx * dAx + dAz * dAz) < (dBx * dBx + dBz * dBz);
                    });

                    for (size_t i = 0; i < sortCount; ++i) {
                        if (isOverBudget()) break;
                        uint64_t mHash = missingHashes[i];
                        if (texturesCreatedThisFrame >= regionQuota) break;
                        UpdateRegionTexture(mHash, texturesCreatedThisFrame, regionQuota);
                        auto srvIt = g_regionSRVs.find(mHash);
                        if (srvIt != g_regionSRVs.end() && srvIt->second != nullptr) {
                            int rx, rz; MapCacheManager::DecodeRegionHash(mHash, rx, rz);
                            float sx_min = std::floor(cx + (rx * 256.0f - g_smoothPX) * MapRenderState::bigMapZoom + MapRenderState::bigMapOffsetX);
                            float sy_min = std::floor(cy + (rz * 256.0f - g_smoothPZ) * MapRenderState::bigMapZoom + MapRenderState::bigMapOffsetZ);
                            float sx_max = std::floor(cx + ((rx + 1) * 256.0f - g_smoothPX) * MapRenderState::bigMapZoom + MapRenderState::bigMapOffsetX);
                            float sy_max = std::floor(cy + ((rz + 1) * 256.0f - g_smoothPZ) * MapRenderState::bigMapZoom + MapRenderState::bigMapOffsetZ);
                            draw_list->AddImage((void*)srvIt->second, ImVec2(sx_min, sy_min), ImVec2(sx_max, sy_max));
                        }
                    }
                }
            }

            s_localSpatialGen = curSpatialGen;

            // [全屏大地图实时纹理融合] 将当前扫描所得的 513x513 动态实时纹理无缝覆叠在大地图底层区块纹理之上
            // 解决大地图区块持久化延迟导致的“大地图刷新滞后、破坏/放置方块数分钟才显示”的问题
            // 达到与小地图完全一致的毫秒级实时刷新响应，且仅增 1 个 DrawCall，0 性能开销，绝对不掉帧
            // 注意：仅当大地图当前查看层与实时扫描层一致时才进行覆叠（例如查看主世界洞穴时，玩家也必须在地下洞穴模式中）
            bool liveIsCave = MapRenderState::g_caveModeActive;
            if (MapRenderState::bigMapLayerMode == 0 && viewDim == currentDim && g_mapTextureView && (isCave == liveIsCave)) {
                float texMinX = g_textureCenterX - 256.0f;
                float texMinZ = g_textureCenterZ - 256.0f;
                float texMaxX = g_textureCenterX + 257.0f;
                float texMaxZ = g_textureCenterZ + 257.0f;

                float liveX0 = std::floor(cx + (texMinX - g_smoothPX) * MapRenderState::bigMapZoom + MapRenderState::bigMapOffsetX);
                float liveY0 = std::floor(cy + (texMinZ - g_smoothPZ) * MapRenderState::bigMapZoom + MapRenderState::bigMapOffsetZ);
                float liveX1 = std::floor(cx + (texMaxX - g_smoothPX) * MapRenderState::bigMapZoom + MapRenderState::bigMapOffsetX);
                float liveY1 = std::floor(cy + (texMaxZ - g_smoothPZ) * MapRenderState::bigMapZoom + MapRenderState::bigMapOffsetZ);

                if (liveX1 > 0.0f && liveX0 < io.DisplaySize.x && liveY1 > 0.0f && liveY0 < io.DisplaySize.y) {
                    draw_list->AddImage((void*)g_mapTextureView, ImVec2(liveX0, liveY0), ImVec2(liveX1, liveY1));
                }
            }

            draw_list->AddCallback(LinearSamplerCallback, nullptr);
        }

        // Seed predictions are composited after terrain but before the player,
        // entities, and waypoint overlays. The manager only returns markers
        // from pure cached worker results.
        RenderSeedMapMarkers(draw_list, cx, cy, minWx, minWz, maxWx, maxWz, viewDim);
        RenderSeedMapLegend(viewDim);

        float px = cx + MapRenderState::bigMapOffsetX;
        float py = cy + MapRenderState::bigMapOffsetZ;
        
        static std::string selectedWpId = "";
        static bool triggerWpMenu = false;
        static std::string selectedDeathPointId = "";
        static bool triggerDeathMenu = false;
        static RadarEntity selectedEntity;
        static bool triggerEntityMenu = false;

        // [全屏大地图实体雷达] 开启生物头像显示时，且当前查看维度与物理维度一致时，在大地图上显示周围实体与玩家头像
        if (viewDim == currentDim && MapRenderState::bigMapShowEntities) {
            EntityIconManager::ClearPlayerHeadTexturesIfRequested();
            static std::vector<RadarEntity> s_cachedBigMapEntities;
            static std::string s_cachedBigMapLocalUuid;
            static uint64_t s_cachedBigMapGeneration = 0;
            RefreshRadarEntitySnapshot(s_cachedBigMapEntities, s_cachedBigMapLocalUuid, s_cachedBigMapGeneration);

            for (size_t eIdx = 0; eIdx < s_cachedBigMapEntities.size(); ++eIdx) {
                const auto& ent = MapRenderState::reverseEntityRadar
                    ? s_cachedBigMapEntities[s_cachedBigMapEntities.size() - 1 - eIdx]
                    : s_cachedBigMapEntities[eIdx];
                if (ent.type == 0 && !s_cachedBigMapLocalUuid.empty() && ent.uuid == s_cachedBigMapLocalUuid) {
                    continue;
                }
                bool isItemFrame = (ent.typeName.find("item_frame") != std::string::npos);
                if (isItemFrame && !MapRenderState::radarItemFrames) continue;
                if (!isItemFrame) {
                    if (ent.type == 0 && !MapRenderState::radarShowPlayers) continue;
                    if (ent.type == 1 && !MapRenderState::radarShowHostile) continue;
                    if (ent.type == 2 && !MapRenderState::radarShowFriendly) continue;
                    if (ent.type == 3 && !MapRenderState::radarShowItems) continue;
                }

                // [P4] 通配符包含/排除规则高级过滤 + 自定义实体雷达类别匹配
                if (!RadarUtils::PassesRadarFilter(ent.typeName, ent.nameTag, MapRenderState::radarFilterInclude, MapRenderState::radarFilterExclude)) {
                    continue;
                }
                const auto* customCat = RadarUtils::FindCustomRadarCategory(ent.typeName, ent.nameTag);
                if (customCat && !customCat->enabled) {
                    continue;
                }

                // 计算实体在大地图屏幕上的像素坐标
                float ex = cx + (ent.x - g_smoothPX) * MapRenderState::bigMapZoom + MapRenderState::bigMapOffsetX;
                float ez = cy + (ent.z - g_smoothPZ) * MapRenderState::bigMapZoom + MapRenderState::bigMapOffsetZ;

                if (ex >= -50.0f && ex <= io.DisplaySize.x + 50.0f && ez >= -50.0f && ez <= io.DisplaySize.y + 50.0f) {
                    float localPlayerY = (g_playerY > -9000.0f) ? g_playerY : 64.0f;
                    float dy = ent.y - localPlayerY;

                    // 垂直高度限制过滤 (超出高度限制的实体不显示)
                    if (MapRenderState::entityHeightLimit > 0 && std::abs(dy) > (float)MapRenderState::entityHeightLimit) {
                        continue;
                    }

                    ID3D11ShaderResourceView* texSRV = nullptr;
                    if (!customCat || customCat->showIcon) {
                        if (ent.type == 0 && g_pd3dDevice) {
                            texSRV = EntityIconManager::GetOrCreatePlayerHeadTexture(g_pd3dDevice, ent.uuid);
                        } else if (ent.type != 3 && g_pd3dDevice) {
                            texSRV = EntityIconManager::GetEntityHeadTexture(g_pd3dDevice, ent.typeName, ent.nameTag);
                        }
                    }

                    float is = 8.0f * MapRenderState::bigMapEntityScale;
                    if (ent.type == 0) is *= 1.3f;

                    // [P4] 显示实体深度：根据可配置的起始高度差淡化暗化
                    float depthFactor = 1.0f;
                    if (MapRenderState::entityDepth && dy < -MapRenderState::radarDepthFadeStart) {
                        float depthDiff = dy + MapRenderState::radarDepthFadeStart;
                        depthFactor = std::clamp(1.0f + (depthDiff / 30.0f) * 0.45f, 0.45f, 1.0f);
                    }

                    // [P4] 已驯服生物专属荧光绿光环高亮
                    bool isTamedHighlighted = (ent.isTamed && MapRenderState::radarHighlightTamed);
                    if (isTamedHighlighted) {
                        draw_list->AddRect(ImVec2(ex - is - 2.0f, ez - is - 2.0f), ImVec2(ex + is + 2.0f, ez + is + 2.0f), IM_COL32(50, 255, 100, 180), 2.5f, 0, 2.0f);
                        draw_list->AddRect(ImVec2(ex - is - 1.0f, ez - is - 1.0f), ImVec2(ex + is + 1.0f, ez + is + 1.0f), IM_COL32(110, 255, 150, 240), 1.5f, 0, 1.2f);
                    }

                    if (texSRV) {
                        ImU32 tintCol = IM_COL32((int)(255 * depthFactor), (int)(255 * depthFactor), (int)(255 * depthFactor), 255);
                        draw_list->AddImage((ImTextureID)texSRV, ImVec2(ex - is, ez - is), ImVec2(ex + is, ez + is), ImVec2(0, 0), ImVec2(1, 1), tintCol);
                    } else {
                        ImU32 col;
                        if (customCat) {
                            col = IM_COL32(
                                (int)(customCat->dotColor[0] * 255.0f * depthFactor),
                                (int)(customCat->dotColor[1] * 255.0f * depthFactor),
                                (int)(customCat->dotColor[2] * 255.0f * depthFactor),
                                (int)(std::clamp(customCat->dotColor[3], 0.0f, 1.0f) * 255.0f));
                        } else if (ent.type == 2 && !ent.isTamed) {
                            col = IM_COL32(
                                (int)(MapRenderState::untamedColor[0] * 255.0f * depthFactor),
                                (int)(MapRenderState::untamedColor[1] * 255.0f * depthFactor),
                                (int)(MapRenderState::untamedColor[2] * 255.0f * depthFactor),
                                (int)(std::clamp(MapRenderState::untamedColor[3], 0.0f, 1.0f) * 255.0f));
                        } else if (ent.type == 0) col = IM_COL32((int)(255 * depthFactor), (int)(255 * depthFactor), (int)(255 * depthFactor), 255);
                        else if (ent.type == 1) col = IM_COL32((int)(255 * depthFactor), (int)(50 * depthFactor), (int)(50 * depthFactor), 255);
                        else if (ent.type == 2) col = IM_COL32((int)(50 * depthFactor), (int)(255 * depthFactor), (int)(50 * depthFactor), 255);
                        else col = IM_COL32((int)(255 * depthFactor), (int)(255 * depthFactor), (int)(50 * depthFactor), 255);
                        float dotR = 2.0f * MapRenderState::bigMapEntityScale;
                        draw_list->AddRectFilled(ImVec2(ex - dotR, ez - dotR), ImVec2(ex + dotR, ez + dotR), col);
                        is = dotR;
                    }

                    // 实体高低差指示箭头 (▲ / ▼)
                    if (MapRenderState::radarHeightIndicators) {
                        float arrowH = 4.5f * MapRenderState::bigMapEntityScale;
                        float arrowW = 3.5f * MapRenderState::bigMapEntityScale;
                        if (dy > 2.5f) {
                            float arrowTop = ez - is - 2.0f * MapRenderState::bigMapEntityScale;
                            ImVec2 p0(ex, arrowTop - arrowH);
                            ImVec2 p1(ex - arrowW, arrowTop);
                            ImVec2 p2(ex + arrowW, arrowTop);
                            draw_list->AddTriangle(p0, p1, p2, IM_COL32(0, 0, 0, 240), 1.5f);
                            draw_list->AddTriangleFilled(p0, p1, p2, IM_COL32(255, 255, 255, 250));
                        } else if (dy < -2.5f) {
                            float arrowBottom = ez + is + 2.0f * MapRenderState::bigMapEntityScale;
                            ImVec2 p0(ex, arrowBottom + arrowH);
                            ImVec2 p1(ex - arrowW, arrowBottom);
                            ImVec2 p2(ex + arrowW, arrowBottom);
                            draw_list->AddTriangle(p0, p1, p2, IM_COL32(0, 0, 0, 240), 1.5f);
                            draw_list->AddTriangleFilled(p0, p1, p2, IM_COL32(255, 255, 255, 250));
                        }
                    }

                    // 命名牌实体始终显示名称
                    if (MapRenderState::alwaysShowNametags && !ent.nameTag.empty() && (!customCat || customCat->showName)) {
                        std::string displayName = ent.nameTag;
                        ImU32 nameCol = IM_COL32(255, 255, 255, 235);
                        if (isTamedHighlighted) {
                            displayName = "\xE2\x99\xA5 " + displayName; // ♥ 绿色爱心前缀
                            nameCol = IM_COL32(110, 255, 140, 255);       // 专属荧光绿文字高亮
                        }
                        ImFont* bFont = ImGui::GetFont();
                        float bFontSize = ImGui::GetFontSize();
                        float tagScale = std::clamp(MapRenderState::globalUIScale, 0.5f, 2.5f);
                        float tagFontSize = std::clamp(bFontSize * 0.75f, 10.0f * tagScale, 16.0f * tagScale);
                        ImVec2 nameSz = bFont->CalcTextSizeA(tagFontSize, FLT_MAX, 0.0f, displayName.c_str());
                        float tagY = ez + is + ((dy < -2.5f && MapRenderState::radarHeightIndicators) ? (7.0f * MapRenderState::bigMapEntityScale) : (2.0f * MapRenderState::bigMapEntityScale));
                        ImVec2 tagPos(ex - nameSz.x * 0.5f, tagY);
                        draw_list->AddText(bFont, tagFontSize, ImVec2(tagPos.x + 1.0f, tagPos.y + 1.0f), IM_COL32(0, 0, 0, 220), displayName.c_str(), NULL, 0.0f, NULL);
                        draw_list->AddText(bFont, tagFontSize, tagPos, nameCol, displayName.c_str(), NULL, 0.0f, NULL);
                    }

                    // 鼠标悬停实体与点击交互
                    if (isHoveringCanvas && !MapRenderState::showExportPNGScreen) {
                        float mouseDistSq = (io.MousePos.x - ex) * (io.MousePos.x - ex) + (io.MousePos.y - ez) * (io.MousePos.y - ez);
                        float hitR = is + 4.0f * MapRenderState::bigMapEntityScale;
                        if (mouseDistSq <= hitR * hitR) {
                            double eDist = std::sqrt((double)(ent.x - g_playerBlockX) * (ent.x - g_playerBlockX) + (double)(ent.z - g_playerBlockZ) * (ent.z - g_playerBlockZ));
                            char distBuf[64];
                            if (viewDim == currentDim) {
                                if (eDist >= 1000.0) snprintf(distBuf, sizeof(distBuf), " (%.1fkm)", eDist / 1000.0);
                                else snprintf(distBuf, sizeof(distBuf), " (%.0fm)", eDist);
                            } else {
                                distBuf[0] = '\0';
                            }

                            std::string displayName;
                            const char* catTag = "";
                            if (ent.type == 0) {
                                catTag = LanguageManager::GetText("RADAR_CAT_PLAYER");
                                displayName = !ent.nameTag.empty() ? ent.nameTag : LanguageManager::GetText("RADAR_CAT_PLAYER");
                            } else if (ent.type == 1) {
                                catTag = LanguageManager::GetText("RADAR_CAT_HOSTILE");
                                displayName = LanguageManager::GetEntityDisplayName(ent.typeName, ent.nameTag);
                            } else if (ent.type == 2) {
                                catTag = LanguageManager::GetText("RADAR_CAT_FRIENDLY");
                                displayName = LanguageManager::GetEntityDisplayName(ent.typeName, ent.nameTag);
                            } else {
                                catTag = LanguageManager::GetText("RADAR_CAT_ITEM");
                                displayName = LanguageManager::GetEntityDisplayName(ent.typeName, ent.nameTag);
                            }

                            ImGui::SetTooltip("[%s] %s\nX: %.1f, Y: %.1f, Z: %.1f%s", catTag, displayName.c_str(), ent.x, ent.y, ent.z, distBuf);

                            if (ImGui::IsMouseClicked(ImGuiMouseButton_Right) || ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                                selectedEntity = ent;
                                triggerEntityMenu = true;
                                triggerWpMenu = false;
                                triggerDeathMenu = false;
                                s_isDraggingMap = false;
                            }
                        }
                    }
                }
            }
        }

        // [玩家足迹追踪] 大地图渲染足迹点 (Footstep / Breadcrumbs)
        if (MapRenderState::showFootsteps) {
            std::lock_guard<std::mutex> lock(MapRenderState::g_footstepsMutex);
            static auto s_startEpoch = std::chrono::steady_clock::now();
            float curTime = std::chrono::duration<float>(std::chrono::steady_clock::now() - s_startEpoch).count();
            size_t count = MapRenderState::g_footsteps.size();
            for (size_t i = 0; i < count; ++i) {
                const auto& step = MapRenderState::g_footsteps[i];
                if (step.dimId != viewDim) continue;
                float age = curTime - step.timestamp;
                if (age > 600.0f) continue;

                float fx = cx + (step.x - g_smoothPX) * MapRenderState::bigMapZoom + MapRenderState::bigMapOffsetX;
                float fz = cy + (step.z - g_smoothPZ) * MapRenderState::bigMapZoom + MapRenderState::bigMapOffsetZ;

                if (fx >= -20.0f && fx <= io.DisplaySize.x + 20.0f && fz >= -20.0f && fz <= io.DisplaySize.y + 20.0f) {
                    float progress = (float)(i + 1) / (float)(count + 1);
                    float alpha = std::clamp(progress * 0.85f, 0.18f, 0.85f);
                    if (age > 300.0f) alpha *= (1.0f - (age - 300.0f) / 300.0f);

                    float r = std::clamp(2.5f * MapRenderState::bigMapZoom, 1.8f, 4.5f);
                    draw_list->AddCircleFilled(ImVec2(fx, fz), r + 0.8f, IM_COL32(0, 0, 0, (int)(160 * alpha)));
                    draw_list->AddCircleFilled(ImVec2(fx, fz), r, IM_COL32(255, 235, 120, (int)(240 * alpha)));
                }
            }
        }

        if (viewDim == currentDim) {
            float yawRad = (g_playerYaw + 180.0f) * (3.14159265f / 180.0f); 
            float cosY = std::cos(yawRad);
            float sinY = std::sin(yawRad);
            auto rotate = [&](float x, float y) -> ImVec2 { 
                return ImVec2(px + (x * cosY - y * sinY), py + (x * sinY + y * cosY)); 
            };

            if (MapRenderState::bigMapRenderPlayerArrow) {
                DrawPlayerMarker(draw_list, px, py, rotate);
            }
        }

        // [Shift+左键框选高清PNG导出] 在大地图上绘制高亮选区框、CAD角标与实时HUD提示
        if (MapRenderState::hasExportSelection) {
            int sMinX = std::min(MapRenderState::exportSelMinX, MapRenderState::exportSelMaxX);
            int sMaxX = std::max(MapRenderState::exportSelMinX, MapRenderState::exportSelMaxX) + 1;
            int sMinZ = std::min(MapRenderState::exportSelMinZ, MapRenderState::exportSelMaxZ);
            int sMaxZ = std::max(MapRenderState::exportSelMinZ, MapRenderState::exportSelMaxZ) + 1;
            float sx0 = cx + MapRenderState::bigMapOffsetX + (sMinX - g_smoothPX) * MapRenderState::bigMapZoom;
            float sy0 = cy + MapRenderState::bigMapOffsetZ + (sMinZ - g_smoothPZ) * MapRenderState::bigMapZoom;
            float sx1 = cx + MapRenderState::bigMapOffsetX + (sMaxX - g_smoothPX) * MapRenderState::bigMapZoom;
            float sy1 = cy + MapRenderState::bigMapOffsetZ + (sMaxZ - g_smoothPZ) * MapRenderState::bigMapZoom;
            float boxMinX = std::min(sx0, sx1);
            float boxMaxX = std::max(sx0, sx1);
            float boxMinY = std::min(sy0, sy1);
            float boxMaxY = std::max(sy0, sy1);

            // 1. 半透明填充与外发光
            draw_list->AddRectFilled(ImVec2(boxMinX, boxMinY), ImVec2(boxMaxX, boxMaxY), IM_COL32(20, 150, 245, 45));
            draw_list->AddRect(ImVec2(boxMinX, boxMinY), ImVec2(boxMaxX, boxMaxY), IM_COL32(0, 180, 255, 80), 0.0f, 0, 4.0f * curScale);
            draw_list->AddRect(ImVec2(boxMinX, boxMinY), ImVec2(boxMaxX, boxMaxY), IM_COL32(85, 220, 255, 245), 0.0f, 0, 2.0f * curScale);

            // 2. 专业 CAD L型直角指示标记 (4个角标)
            float cLen = std::clamp(std::min(boxMaxX - boxMinX, boxMaxY - boxMinY) * 0.35f, 4.0f * curScale, 14.0f * curScale);
            if (boxMaxX - boxMinX > 6.0f && boxMaxY - boxMinY > 6.0f) {
                ImU32 cCol = IM_COL32(255, 255, 255, 255);
                float cThick = 2.5f * curScale;
                // 左上
                draw_list->AddLine(ImVec2(boxMinX, boxMinY), ImVec2(boxMinX + cLen, boxMinY), cCol, cThick);
                draw_list->AddLine(ImVec2(boxMinX, boxMinY), ImVec2(boxMinX, boxMinY + cLen), cCol, cThick);
                // 右上
                draw_list->AddLine(ImVec2(boxMaxX, boxMinY), ImVec2(boxMaxX - cLen, boxMinY), cCol, cThick);
                draw_list->AddLine(ImVec2(boxMaxX, boxMinY), ImVec2(boxMaxX, boxMinY + cLen), cCol, cThick);
                // 左下
                draw_list->AddLine(ImVec2(boxMinX, boxMaxY), ImVec2(boxMinX + cLen, boxMaxY), cCol, cThick);
                draw_list->AddLine(ImVec2(boxMinX, boxMaxY), ImVec2(boxMinX, boxMaxY - cLen), cCol, cThick);
                // 右下
                draw_list->AddLine(ImVec2(boxMaxX, boxMaxY), ImVec2(boxMaxX - cLen, boxMaxY), cCol, cThick);
                draw_list->AddLine(ImVec2(boxMaxX, boxMaxY), ImVec2(boxMaxX, boxMaxY - cLen), cCol, cThick);
            }

            int bW = sMaxX - sMinX;
            int bH = sMaxZ - sMinZ;
            int cW = (bW + 15) / 16;
            int cH = (bH + 15) / 16;

            // 3. 拖拽过程中的实时高亮跟随 HUD 标签
            if (s_isSelectingExportBox) {
                char tipBuf[256];
                snprintf(tipBuf, sizeof(tipBuf),
                    "[%s]\n%s: %d x %d (%d x %d %s)\nX: %d .. %d,  Z: %d .. %d\n%s",
                    LanguageManager::GetText("EXPORT_SELECTION_ACTIVE"),
                    LanguageManager::GetText("EXPORT_BOX_TITLE"),
                    bW, bH, cW, cH, LanguageManager::GetText("EXPORT_CHUNKS_UNIT"),
                    sMinX, sMaxX - 1, sMinZ, sMaxZ - 1,
                    LanguageManager::GetText("EXPORT_BOX_DRAG_HINT"));
                float tipPad = 8.0f * curScale;
                ImVec2 tipSz = mFont->CalcTextSizeA(mFontSize, FLT_MAX, 0.0f, tipBuf);
                ImVec2 tipPos = ImVec2(io.MousePos.x + 18.0f * curScale, io.MousePos.y + 18.0f * curScale);
                if (tipPos.x + tipSz.x + tipPad * 2.0f > io.DisplaySize.x) {
                    tipPos.x = io.MousePos.x - tipSz.x - tipPad * 2.0f - 10.0f * curScale;
                }
                if (tipPos.y + tipSz.y + tipPad * 2.0f > io.DisplaySize.y) {
                    tipPos.y = io.MousePos.y - tipSz.y - tipPad * 2.0f - 10.0f * curScale;
                }
                draw_list->AddRectFilled(tipPos, ImVec2(tipPos.x + tipSz.x + tipPad * 2.0f, tipPos.y + tipSz.y + tipPad * 2.0f), IM_COL32(15, 20, 28, 235), 6.0f * curScale);
                draw_list->AddRect(tipPos, ImVec2(tipPos.x + tipSz.x + tipPad * 2.0f, tipPos.y + tipSz.y + tipPad * 2.0f), IM_COL32(60, 180, 255, 200), 6.0f * curScale, 0, 1.5f * curScale);
                draw_list->AddText(mFont, mFontSize, ImVec2(tipPos.x + tipPad, tipPos.y + tipPad), IM_COL32(230, 245, 255, 255), tipBuf);
            } else if (!MapRenderState::showExportPNGScreen) {
                // 4. 框选完成后固定在选区顶部的轻量尺寸标签
                char boxLabel[128];
                snprintf(boxLabel, sizeof(boxLabel), "%d x %d %s (%d x %d %s)",
                    bW, bH, LanguageManager::GetText("EXPORT_BLOCKS_UNIT"),
                    cW, cH, LanguageManager::GetText("EXPORT_CHUNKS_UNIT"));
                ImVec2 lSz = mFont->CalcTextSizeA(mFontSize * 0.9f, FLT_MAX, 0.0f, boxLabel);
                float lPad = 4.0f * curScale;
                float lX = std::clamp(boxMinX, 10.0f, io.DisplaySize.x - lSz.x - lPad * 2.0f - 10.0f);
                float lY = boxMinY - lSz.y - lPad * 2.0f - 4.0f * curScale;
                if (lY < 30.0f * curScale) lY = boxMinY + 6.0f * curScale;
                draw_list->AddRectFilled(ImVec2(lX, lY), ImVec2(lX + lSz.x + lPad * 2.0f, lY + lSz.y + lPad * 2.0f), IM_COL32(12, 16, 24, 210), 4.0f * curScale);
                draw_list->AddRect(ImVec2(lX, lY), ImVec2(lX + lSz.x + lPad * 2.0f, lY + lSz.y + lPad * 2.0f), IM_COL32(60, 180, 255, 160), 4.0f * curScale, 0, 1.0f);
                draw_list->AddText(mFont, mFontSize * 0.9f, ImVec2(lX + lPad, lY + lPad), IM_COL32(180, 230, 255, 255), boxLabel);
            }
        }

        // [无规则区块历史与通用主干道] 全屏大地图叠加层
        AnarchyManager::RenderBigMapOverlays(draw_list, ImVec2(cx, cy), MapRenderState::bigMapZoom, g_smoothPX, g_smoothPZ, MapRenderState::bigMapOffsetX, MapRenderState::bigMapOffsetZ, io.DisplaySize, viewDim);

        // [地图涂鸦与标注系统] 全屏大地图图层渲染与实时绘制预览
        DrawingManager::RenderBigMapDrawings(draw_list, ImVec2(cx, cy), MapRenderState::bigMapZoom, g_smoothPX, g_smoothPZ, MapRenderState::bigMapOffsetX, MapRenderState::bigMapOffsetZ, io.DisplaySize, viewDim);

        // [特殊辅助网格与边界覆盖层] 全屏大地图叠加层
        SpecialGridManager::RenderBigMapOverlays(draw_list, ImVec2(cx, cy), MapRenderState::bigMapZoom, g_smoothPX, g_smoothPZ, MapRenderState::bigMapOffsetX, MapRenderState::bigMapOffsetZ, io.DisplaySize, viewDim);

        // [全屏大地图区块网格] 每 16 格一条边界，铺满当前可视区域；缩放过小（网格过密）时自动跳过
        if (MapRenderState::showChunkGrid && MapRenderState::bigMapZoom * 16.0f >= 4.0f) {
            constexpr float CHUNK_SIZE = 16.0f;
            const ImU32 gridLineCol = IM_COL32(255, 255, 255, 45);
            float zm = MapRenderState::bigMapZoom;
            // 由屏幕坐标反推可视世界范围（与路径点同一套映射公式）
            float wX0 = g_smoothPX - (cx + MapRenderState::bigMapOffsetX) / zm;
            float wX1 = g_smoothPX + (io.DisplaySize.x - cx - MapRenderState::bigMapOffsetX) / zm;
            float wZ0 = g_smoothPZ - (cy + MapRenderState::bigMapOffsetZ) / zm;
            float wZ1 = g_smoothPZ + (io.DisplaySize.y - cy - MapRenderState::bigMapOffsetZ) / zm;

            const float gridLineThick = std::clamp(MapRenderState::chunkGridLineWidth, 0.5f, 4.0f);
            for (int b = (int)std::floor(wX0 / CHUNK_SIZE) * 16; b <= (int)std::ceil(wX1 / CHUNK_SIZE) * 16; b += 16) {
                float lineX = cx + ((float)b - g_smoothPX) * zm + MapRenderState::bigMapOffsetX;
                draw_list->AddLine(ImVec2(lineX, 0.0f), ImVec2(lineX, io.DisplaySize.y), gridLineCol, gridLineThick);
            }
            for (int b = (int)std::floor(wZ0 / CHUNK_SIZE) * 16; b <= (int)std::ceil(wZ1 / CHUNK_SIZE) * 16; b += 16) {
                float lineY = cy + ((float)b - g_smoothPZ) * zm + MapRenderState::bigMapOffsetZ;
                draw_list->AddLine(ImVec2(0.0f, lineY), ImVec2(io.DisplaySize.x, lineY), gridLineCol, gridLineThick);
            }
        }

        // [鼠标悬停与右键选中区块框]
        // 1. 右键菜单打开时，在右键所在区块绘制红粉色选中框；
        // 2. 鼠标在画布上移动时，同时在当前悬停区块绘制柔亮白悬停框（与右键选中框不同区块时并存）
        bool isCtxMenuOpen = ImGui::IsPopupOpen("BigMapContextMenu");
        if (MapRenderState::bigMapShowHoverBox && !MapRenderState::bigMapHideUI) {
            float zm = MapRenderState::bigMapZoom;
            float borderW = std::max(1.0f, std::floor(zm + 0.5f));
            auto drawChunkBox = [&](int chX, int chZ, ImU32 fillCol, ImU32 borderCol) {
                float hx0 = std::floor(cx + ((float)(chX * 16)      - g_smoothPX) * zm + MapRenderState::bigMapOffsetX);
                float hx1 = std::floor(cx + ((float)(chX * 16 + 16) - g_smoothPX) * zm + MapRenderState::bigMapOffsetX);
                float hz0 = std::floor(cy + ((float)(chZ * 16)      - g_smoothPZ) * zm + MapRenderState::bigMapOffsetZ);
                float hz1 = std::floor(cy + ((float)(chZ * 16 + 16) - g_smoothPZ) * zm + MapRenderState::bigMapOffsetZ);
                draw_list->AddRectFilled(ImVec2(hx0, hz0), ImVec2(hx1, hz1), fillCol);
                draw_list->AddRectFilled(ImVec2(hx0 - borderW, hz0 - borderW), ImVec2(hx1 + borderW, hz0), borderCol); // 上
                draw_list->AddRectFilled(ImVec2(hx0 - borderW, hz1),           ImVec2(hx1 + borderW, hz1 + borderW), borderCol); // 下
                draw_list->AddRectFilled(ImVec2(hx0 - borderW, hz0),           ImVec2(hx0, hz1), borderCol); // 左
                draw_list->AddRectFilled(ImVec2(hx1,           hz0),           ImVec2(hx1 + borderW, hz1), borderCol); // 右
            };

            if (isCtxMenuOpen) {
                drawChunkBox(g_bigMapHoverChunkX, g_bigMapHoverChunkZ,
                             IM_COL32(255, 80, 80, 75), IM_COL32(160, 0, 0, 110));
            }

            bool mouseOnCanvasForHover = isHoveringCanvas || (isCtxMenuOpen && !isMouseOverDrawer && !isMouseOverExportBar && !isHoveringLegend && !MapRenderState::showExportPNGScreen);
            if (mouseOnCanvasForHover) {
                int curChX = (int)std::floor(curHoverWx / 16.0f);
                int curChZ = (int)std::floor(curHoverWz / 16.0f);
                if (!isCtxMenuOpen || curChX != g_bigMapHoverChunkX || curChZ != g_bigMapHoverChunkZ) {
                    if (!isCtxMenuOpen) {
                        g_bigMapHoverChunkX = curChX;
                        g_bigMapHoverChunkZ = curChZ;
                    }
                    drawChunkBox(curChX, curChZ,
                                 IM_COL32(255, 255, 255, 36), IM_COL32(0, 0, 0, 72));
                }
            }
        }

        // 路径点标记受底部“地图标记”总开关控制（关闭时不绘制、不响应点击）
        if (!MapRenderState::showExportPNGScreen && MapRenderState::bigMapShowMarkers) {
            std::lock_guard<std::mutex> lock(WaypointManager::g_wpMutex);

            struct BigMapWpItem {
                const Waypoint* wp = nullptr;
                std::string displayName;
                bool isCrossDim = false;
                float effX = 0.0f;
                float effZ = 0.0f;
                ImVec2 screenPos;
                std::string distStr;
                double distToPlayerSq = 0.0;
                bool isHovered = false;
                bool isPinned = false;
                bool isTemp = false;
                bool showLabel = true;
                int clusterCount = 1;
                std::vector<const Waypoint*> clusteredChildren;
                WaypointLabelAABB labelBox;
            };

            std::vector<BigMapWpItem> candidates;
            candidates.reserve(WaypointManager::g_waypoints.size());

            float wpScale = MapRenderState::bigMapWaypointScale;
            float hitRadius = 12.0f * wpScale;
            float hitRadiusSq = hitRadius * hitRadius;

            // 1. 筛选并收集视口范围内的可见路径点
            for (const auto& wp : WaypointManager::g_waypoints) {
                bool isNetherCrossOw = (viewDim == 1 && wp.dimId == 0 && MapRenderState::preferOverworldWaypoints);
                if (wp.dimId != viewDim && !isNetherCrossOw) continue; // 仅显示当前查看维度的路径点
                if (!wp.enabled && !MapRenderState::bigMapShowDisabledWaypoints) continue;
                std::string wpSet = wp.set.empty() ? "gui.chiyan_default" : wp.set;
                if (MapRenderState::onlyShowCurrentWaypointSet && wpSet != WaypointManager::GetCurrentWaypointSet()) continue;

                // [密集路径点最小缩放阈值] 当大地图缩放低于阈值时，隐藏普通局部路径点，仅保留置顶地标与临时标记
                if (MapRenderState::minZoomForLocalWaypoints > 0.001f &&
                    MapRenderState::bigMapZoom < MapRenderState::minZoomForLocalWaypoints &&
                    !wp.pinned && !wp.isTemporary) {
                    continue;
                }

                // [主世界地表与洞穴层级隔离]
                if (viewDim == 0) {
                    bool wpInCave = IsOverworldWaypointInCave(wp);
                    if (MapRenderState::bigMapOverworldCave && !wpInCave) continue;
                    if (!MapRenderState::bigMapOverworldCave && wpInCave) continue;
                }

                float effX = isNetherCrossOw ? ((float)wp.x / 8.0f) : (float)wp.x;
                float effZ = isNetherCrossOw ? ((float)wp.z / 8.0f) : (float)wp.z;

                float wx = cx + (effX - g_smoothPX) * MapRenderState::bigMapZoom + MapRenderState::bigMapOffsetX;
                float wz = cy + (effZ - g_smoothPZ) * MapRenderState::bigMapZoom + MapRenderState::bigMapOffsetZ;

                if (wx > -50.0f && wx < io.DisplaySize.x + 50.0f && wz > -50.0f && wz < io.DisplaySize.y + 50.0f) {
                    BigMapWpItem item;
                    item.wp = &wp;
                    item.effX = effX;
                    item.effZ = effZ;
                    item.isCrossDim = isNetherCrossOw;
                    if (isNetherCrossOw) {
                        item.displayName = std::string("[") + LanguageManager::GetText("WP_TAG_OVERWORLD") + "] " + wp.name;
                    } else {
                        item.displayName = wp.name;
                    }
                    item.screenPos = ImVec2(wx, wz);
                    item.isPinned = wp.pinned;
                    item.isTemp = wp.isTemporary;

                    double dDx = (double)effX - g_playerBlockX;
                    double dDy = (double)wp.y - g_playerY;
                    double dDz = (double)effZ - g_playerBlockZ;
                    bool isSameOrCross = (wp.dimId == MapRenderState::currentDimensionId) ||
                        (MapRenderState::currentDimensionId == 1 && isNetherCrossOw);
                    item.distToPlayerSq = isSameOrCross ? (dDx * dDx + dDy * dDy + dDz * dDz) : 1e18;

                    if (MapRenderState::showWaypointDistance && isSameOrCross) {
                        float d3d = (float)std::sqrt(dDx * dDx + dDy * dDy + dDz * dDz);
                        char distBuf[32];
                        if (d3d >= 1000.0f) {
                            snprintf(distBuf, sizeof(distBuf), "%.1fkm", d3d / 1000.0f);
                        } else {
                            snprintf(distBuf, sizeof(distBuf), "%dm", (int)std::round(d3d));
                        }
                        item.distStr = distBuf;
                    }

                    float mDx = io.MousePos.x - wx;
                    float mDz = io.MousePos.y - wz;
                    item.isHovered = (isHoveringCanvas && (mDx * mDx + mDz * mDz) <= hitRadiusSq);
                    item.labelBox = CalcWaypointLabelAABB(item.screenPos, item.displayName, 8.0f * wpScale, curScale, item.distStr);

                    // 如果鼠标悬停在文字包围盒内部，也算 hover
                    if (isHoveringCanvas && !item.isHovered &&
                        io.MousePos.x >= item.labelBox.min.x && io.MousePos.x <= item.labelBox.max.x &&
                        io.MousePos.y >= item.labelBox.min.y && io.MousePos.y <= item.labelBox.max.y) {
                        item.isHovered = true;
                    }

                    candidates.push_back(std::move(item));
                }
            }

            // 2. 密集聚合处理 (Clustering): 若两个路径点屏幕像素距离 <= 10.0f * curScale，则聚合为一个簇
            std::vector<bool> isClusteredMerged(candidates.size(), false);
            float clusterDistThreshold = 10.0f * curScale;
            float clusterDistThreshSq = clusterDistThreshold * clusterDistThreshold;

            for (size_t i = 0; i < candidates.size(); ++i) {
                if (isClusteredMerged[i]) continue;
                for (size_t j = i + 1; j < candidates.size(); ++j) {
                    if (isClusteredMerged[j]) continue;
                    float dx = candidates[i].screenPos.x - candidates[j].screenPos.x;
                    float dy = candidates[i].screenPos.y - candidates[j].screenPos.y;
                    if ((dx * dx + dy * dy) <= clusterDistThreshSq) {
                        candidates[i].clusterCount++;
                        candidates[i].clusteredChildren.push_back(candidates[j].wp);
                        if (candidates[j].isHovered) candidates[i].isHovered = true;
                        if (candidates[j].isPinned) candidates[i].isPinned = true;
                        isClusteredMerged[j] = true;
                    }
                }
            }

            // 3. 排序：确定标签渲染优先级 (Hover > 置顶 > 临时 > 距离近)
            std::vector<size_t> order;
            for (size_t i = 0; i < candidates.size(); ++i) {
                if (!isClusteredMerged[i]) order.push_back(i);
            }

            std::stable_sort(order.begin(), order.end(), [&](size_t aIdx, size_t bIdx) {
                const auto& a = candidates[aIdx];
                const auto& b = candidates[bIdx];
                if (a.isHovered != b.isHovered) return a.isHovered > b.isHovered;
                if (a.isPinned != b.isPinned) return a.isPinned > b.isPinned;
                if (a.isTemp != b.isTemp) return a.isTemp > b.isTemp;
                return a.distToPlayerSq < b.distToPlayerSq;
            });

            // 4. 远景自适应隐藏与防遮挡碰撞检测 (Decluttering & Auto Far Zoom Hide)
            bool isFarZoom = (MapRenderState::bigMapZoom < 0.35f);
            std::vector<WaypointLabelAABB> occupiedBoxes;
            occupiedBoxes.reserve(order.size());

            for (size_t idx : order) {
                auto& item = candidates[idx];

                // 远景全貌下：非置顶且未 Hover 的点，自动收起文字标签
                if (MapRenderState::autoHideLabelsOnFarZoom && isFarZoom && !item.isPinned && !item.isHovered) {
                    item.showLabel = false;
                    continue;
                }

                // 防碰撞遮挡 (Declutter)
                if (MapRenderState::declutterWaypointLabels) {
                    if (item.isHovered || item.isPinned) {
                        item.showLabel = true;
                        occupiedBoxes.push_back(item.labelBox);
                    } else {
                        bool collided = false;
                        for (const auto& occ : occupiedBoxes) {
                            if (CheckLabelAABBOverlap(item.labelBox, occ)) {
                                collided = true;
                                break;
                            }
                        }
                        if (collided) {
                            item.showLabel = false; // 碰撞时优雅降级为仅显示彩色图标
                        } else {
                            item.showLabel = true;
                            occupiedBoxes.push_back(item.labelBox);
                        }
                    }
                } else {
                    item.showLabel = true;
                }
            }

            // 5. 统一渲染与交互
            for (size_t idx : order) {
                const auto& item = candidates[idx];
                const Waypoint& wp = *item.wp;

                DrawWaypointIcon(draw_list, item.screenPos, mce::Color(wp.r, wp.g, wp.b, 1.0f), item.displayName,
                    false, wpScale, wp.isTemporary, wp.enabled, item.distStr, item.showLabel, item.clusterCount);

                if (item.isHovered) {
                    if (item.clusterCount > 1) {
                        // 密集聚合簇 Tooltip
                        char clusterHead[128];
                        snprintf(clusterHead, sizeof(clusterHead), LanguageManager::GetText("WAYPOINT_CLUSTER_TAG"), item.clusterCount);

                        std::string tooltipText = std::string("[") + clusterHead + "]\n";
                        std::string pfx = wp.pinned ? "★ " : "• ";
                        tooltipText += pfx + item.displayName + " (" + std::to_string(wp.x) + ", " + std::to_string(wp.z) + ")\n";
                        for (const auto* cWp : item.clusteredChildren) {
                            std::string cPfx = cWp->pinned ? "★ " : "• ";
                            std::string cName = (viewDim == 1 && cWp->dimId == 0) ? (std::string("[") + LanguageManager::GetText("WP_TAG_OVERWORLD") + "] " + cWp->name) : cWp->name;
                            tooltipText += cPfx + cName + " (" + std::to_string(cWp->x) + ", " + std::to_string(cWp->z) + ")\n";
                        }
                        if (!tooltipText.empty() && tooltipText.back() == '\n') tooltipText.pop_back();
                        ImGui::SetTooltip("%s", tooltipText.c_str());
                    } else {
                        // 单点 Tooltip
                        double dDist = std::sqrt(item.distToPlayerSq);
                        char distBuf[64] = "";
                        bool isSameOrCross = (wp.dimId == MapRenderState::currentDimensionId) ||
                            (MapRenderState::currentDimensionId == 1 && item.isCrossDim);
                        if (isSameOrCross && dDist < 1e8) {
                            if (dDist >= 1000.0) snprintf(distBuf, sizeof(distBuf), " (%.1fkm)", dDist / 1000.0);
                            else snprintf(distBuf, sizeof(distBuf), " (%.0fm)", dDist);
                        }
                        std::string prefixTag = "";
                        if (wp.pinned) {
                            prefixTag = "[★] ";
                        } else if (!wp.enabled) {
                            prefixTag = std::string("[") + LanguageManager::GetText("DISABLED_TAG") + "] ";
                        } else if (wp.isTemporary) {
                            prefixTag = std::string("[") + LanguageManager::GetText("TEMP_WAYPOINT_NAME") + "] ";
                        }
                        if (!MapRenderState::bigMapHideUI) {
                            if (MapRenderState::hideWaypointCoords) {
                                ImGui::SetTooltip("%s%s\nX: ***, Y: ***, Z: ***%s", prefixTag.c_str(), item.isCrossDim ? item.displayName.c_str() : wp.name.c_str(), distBuf);
                            } else if (item.isCrossDim) {
                                ImGui::SetTooltip("%s%s\n%s: X: %d, Y: %d, Z: %d\n%s: X: %d, Y: %d, Z: %d%s",
                                    prefixTag.c_str(), item.displayName.c_str(),
                                    LanguageManager::GetText("COORDS_OVERWORLD"), wp.x, wp.y, wp.z,
                                    LanguageManager::GetText("COORDS_NETHER_SCALED"), (int)std::floor(item.effX), wp.y, (int)std::floor(item.effZ),
                                    distBuf);
                            } else {
                                ImGui::SetTooltip("%s%s\nX: %d, Y: %d, Z: %d%s", prefixTag.c_str(), wp.name.c_str(), wp.x, wp.y, wp.z, distBuf);
                            }

                            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) || ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
                                selectedWpId = wp.id;
                                triggerWpMenu = true;
                                triggerDeathMenu = false;
                                triggerEntityMenu = false;
                                s_isDraggingMap = false;
                            }
                        }
                    }
                }
            }
        }

        // 大地图死亡点渲染与左键交互 (红叉 ❌)
        if (!MapRenderState::showExportPNGScreen) {
            std::lock_guard<std::mutex> lock(DeathPointManager::g_deathMutex);
            for (const auto& dp : DeathPointManager::g_deathPoints) {
                if (dp.dimensionId != viewDim) continue; // 仅显示当前查看维度的死亡点
                
                float dx = cx + (dp.x + 0.5f - g_smoothPX) * MapRenderState::bigMapZoom + MapRenderState::bigMapOffsetX;
                float dz = cy + (dp.z + 0.5f - g_smoothPZ) * MapRenderState::bigMapZoom + MapRenderState::bigMapOffsetZ;
                
                if (dx > -50.0f && dx < io.DisplaySize.x + 50.0f && dz > -50.0f && dz < io.DisplaySize.y + 50.0f) {
                    DrawDeathPointIcon(draw_list, ImVec2(dx, dz), LanguageManager::GetText("DEATH_POINT_WP_PREFIX"), false);
                    
                    if (!MapRenderState::bigMapHideUI) {
                        float distSq = (io.MousePos.x - dx) * (io.MousePos.x - dx) + (io.MousePos.y - dz) * (io.MousePos.y - dz);
                        if (distSq <= 196.0f) {
                            double dDist = std::sqrt((double)(dp.x - g_playerBlockX) * (dp.x - g_playerBlockX) + (double)(dp.z - g_playerBlockZ) * (dp.z - g_playerBlockZ));
                            char distBuf[64];
                            if (dp.dimensionId == MapRenderState::currentDimensionId) {
                                if (dDist >= 1000.0) snprintf(distBuf, sizeof(distBuf), " (%.1fkm)", dDist / 1000.0);
                                else snprintf(distBuf, sizeof(distBuf), " (%.0fm)", dDist);
                            } else {
                                distBuf[0] = '\0';
                            }
                            ImGui::SetTooltip("%s\nX: %d, Y: %d, Z: %d%s\n%s",
                                LanguageManager::GetText("DEATH_POINT_WP_PREFIX"),
                                dp.x, dp.y, dp.z, distBuf,
                                FormatDeathTime(dp.timestamp).c_str());
                            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) || ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
                                selectedDeathPointId = dp.id;
                                triggerDeathMenu = true;
                                triggerWpMenu = false;
                                triggerEntityMenu = false;
                                s_isDraggingMap = false;
                            }
                        }
                    }
                }
            }
        }


        static float s_lastValidHoverWx = 0.0f;
        static float s_lastValidHoverWz = 0.0f;
        bool isMousePosValidForMap = ImGui::IsMousePosValid(&io.MousePos) &&
            std::isfinite(io.MousePos.x) && std::isfinite(io.MousePos.y) &&
            io.MousePos.x >= 0.0f && io.MousePos.y >= 0.0f &&
            io.MousePos.x <= io.DisplaySize.x && io.MousePos.y <= io.DisplaySize.y;
        float hoverWx = s_lastValidHoverWx;
        float hoverWz = s_lastValidHoverWz;
        if (isMousePosValidForMap && MapRenderState::bigMapZoom > 0.0f) {
            hoverWx = g_smoothPX + (io.MousePos.x - cx - MapRenderState::bigMapOffsetX) / MapRenderState::bigMapZoom;
            hoverWz = g_smoothPZ + (io.MousePos.y - cy - MapRenderState::bigMapOffsetZ) / MapRenderState::bigMapZoom;
            if (std::isfinite(hoverWx) && std::isfinite(hoverWz)) {
                s_lastValidHoverWx = hoverWx;
                s_lastValidHoverWz = hoverWz;
            } else {
                hoverWx = s_lastValidHoverWx;
                hoverWz = s_lastValidHoverWz;
            }
        }

        curScale = std::clamp(MapRenderState::globalUIScale, 0.25f, 4.0f);
        mFont = ImGui::GetFont();
        mFontSize = ImGui::GetFontSize();
        
        if (!MapRenderState::bigMapHideUI) {
            char infoBuf[256];
            snprintf(infoBuf, sizeof(infoBuf), LanguageManager::GetText("BIGMAP_TITLE"), savedBigMapZoom);
            if (!MapRenderState::bigMapDisplayZoomLevel) {
                std::string titleStr = infoBuf;
                size_t barPos = titleStr.find('|');
                if (barPos != std::string::npos) {
                    while (barPos > 0 && titleStr[barPos - 1] == ' ') --barPos;
                    titleStr = titleStr.substr(0, barPos);
                }
                strncpy_s(infoBuf, titleStr.c_str(), sizeof(infoBuf) - 1);
            }
            if (MapRenderState::bigMapDisplayCaveTopY && isCave) {
                std::string titleStr = infoBuf;
                char topYBuf[64];
                if (MapRenderState::g_caveTopYAuto) {
                    snprintf(topYBuf, sizeof(topYBuf), " | %s", LanguageManager::GetText("BIGMAP_CAVE_TOP_Y_AUTO"));
                } else {
                    snprintf(topYBuf, sizeof(topYBuf), " | %s: %d", LanguageManager::GetText("BIGMAP_CAVE_TOP_Y"), MapRenderState::g_caveTopY);
                }
                titleStr += topYBuf;
                strncpy_s(infoBuf, titleStr.c_str(), sizeof(infoBuf) - 1);
            }
            draw_list->AddText(mFont, mFontSize, ImVec2(20.0f * curScale, 20.0f * curScale), IM_COL32(255, 200, 50, 255), infoBuf, NULL, 0.0f, NULL);
            draw_list->AddText(mFont, mFontSize, ImVec2(20.0f * curScale, 20.0f * curScale + mFontSize + 5.0f * curScale), IM_COL32(200, 200, 200, 255), LanguageManager::GetText("BIGMAP_HELP"), NULL, 0.0f, NULL);
        }

        // ==========================================
        // [转到坐标] 靶心与标注渲染 (高亮显示定位目标)
        // ==========================================
        if (s_gotoTargetActive && !MapRenderState::bigMapHideUI) {
            s_gotoTargetTimer -= io.DeltaTime;
            if (s_gotoTargetTimer <= 0.0f) {
                s_gotoTargetActive = false;
            } else if (s_gotoTargetDim == viewDim && !MapRenderState::showExportPNGScreen) {
                float gtx = cx + (s_gotoTargetX + 0.5f - g_smoothPX) * MapRenderState::bigMapZoom + MapRenderState::bigMapOffsetX;
                float gtz = cy + (s_gotoTargetZ + 0.5f - g_smoothPZ) * MapRenderState::bigMapZoom + MapRenderState::bigMapOffsetZ;

                if (gtx > -100.0f && gtx < io.DisplaySize.x + 100.0f && gtz > -100.0f && gtz < io.DisplaySize.y + 100.0f) {
                    float alpha = (s_gotoTargetTimer < 1.0f) ? std::clamp(s_gotoTargetTimer, 0.0f, 1.0f) : 1.0f;
                    float pulse = (std::sin((float)ImGui::GetTime() * 6.0f) + 1.0f) * 0.5f;
                    float r = 14.0f + pulse * 4.0f;

                    ImU32 cBorder = IM_COL32(0, 220, 255, (int)(230.0f * alpha));
                    ImU32 cShadow = IM_COL32(0, 0, 0, (int)(180.0f * alpha));
                    ImU32 cFill   = IM_COL32(0, 200, 255, (int)(45.0f * alpha));

                    // 1. 半透明填充与光圈
                    draw_list->AddCircleFilled(ImVec2(gtx, gtz), r, cFill);
                    draw_list->AddCircle(ImVec2(gtx, gtz), r + 1.0f, cShadow, 32, 2.5f);
                    draw_list->AddCircle(ImVec2(gtx, gtz), r, cBorder, 32, 2.0f);

                    // 2. 十字准星标线
                    float tickLen = 6.0f;
                    auto drawTick = [&](ImVec2 p1, ImVec2 p2) {
                        draw_list->AddLine(ImVec2(p1.x + 0.5f, p1.y + 0.5f), ImVec2(p2.x + 0.5f, p2.y + 0.5f), cShadow, 2.5f);
                        draw_list->AddLine(p1, p2, cBorder, 1.5f);
                    };
                    drawTick(ImVec2(gtx, gtz - r - tickLen), ImVec2(gtx, gtz - r + 2.0f));
                    drawTick(ImVec2(gtx, gtz + r - 2.0f), ImVec2(gtx, gtz + r + tickLen));
                    drawTick(ImVec2(gtx - r - tickLen, gtz), ImVec2(gtx - r + 2.0f, gtz));
                    drawTick(ImVec2(gtx + r - 2.0f, gtz), ImVec2(gtx + r + tickLen, gtz));

                    // 3. 中心圆点
                    draw_list->AddCircleFilled(ImVec2(gtx, gtz), 3.0f, cBorder);
                    draw_list->AddCircle(ImVec2(gtx, gtz), 3.5f, cShadow, 16, 1.0f);

                    // 4. 坐标气泡标签
                    char tagBuf[64];
                    if (std::floor(s_gotoTargetX) == s_gotoTargetX && std::floor(s_gotoTargetZ) == s_gotoTargetZ) {
                        snprintf(tagBuf, sizeof(tagBuf), "X: %d, Z: %d", (int)s_gotoTargetX, (int)s_gotoTargetZ);
                    } else {
                        snprintf(tagBuf, sizeof(tagBuf), "X: %.1f, Z: %.1f", s_gotoTargetX, s_gotoTargetZ);
                    }
                    ImVec2 tagSz = mFont->CalcTextSizeA(mFontSize * 0.85f, FLT_MAX, 0.0f, tagBuf);
                    float tagPadX = 6.0f * curScale;
                    float tagPadY = 3.0f * curScale;
                    float tagX = gtx - tagSz.x * 0.5f;
                    float tagY = gtz + r + 8.0f * curScale;

                    draw_list->AddRectFilled(ImVec2(tagX - tagPadX, tagY - tagPadY),
                                             ImVec2(tagX + tagSz.x + tagPadX, tagY + tagSz.y + tagPadY),
                                             IM_COL32(15, 20, 25, (int)(220.0f * alpha)), 4.0f * curScale);
                    draw_list->AddRect(ImVec2(tagX - tagPadX, tagY - tagPadY),
                                       ImVec2(tagX + tagSz.x + tagPadX, tagY + tagSz.y + tagPadY),
                                       IM_COL32(0, 220, 255, (int)(160.0f * alpha)), 4.0f * curScale, 0, 1.0f);
                    draw_list->AddText(mFont, mFontSize * 0.85f, ImVec2(tagX, tagY),
                                       IM_COL32(235, 245, 255, (int)(255.0f * alpha)), tagBuf);
                }
            }
        }

        // 还原打开地图过渡动画前的真实缩放与偏移状态，确保按钮操作与配置保存不受动画缩放影响
        MapRenderState::bigMapZoom = savedBigMapZoom;
        MapRenderState::bigMapOffsetX = savedBigMapOffsetX;
        MapRenderState::bigMapOffsetZ = savedBigMapOffsetZ;
        
        // ==========================================
        // [维度快捷切换按钮] 供玩家快速切换浏览主世界/下界/末地大地图
        // ==========================================
        dimBarY = 20.0f * curScale + (mFontSize + 5.0f * curScale) * 2.0f + 6.0f * curScale;
        if (!MapRenderState::showExportPNGScreen && !MapRenderState::bigMapHideUI) {
            ImGui::SetCursorPos(ImVec2(20.0f * curScale, dimBarY));
            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f * curScale);
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6.0f * curScale, 0.0f));
            ImGui::BeginGroup();

            // 1. 主世界地表
            {
                bool isSelected = (viewDim == 0 && !MapRenderState::bigMapOverworldCave);
                bool isPhysical = (currentDim == 0 && !MapRenderState::g_caveModeActive);
                const char* dimLabel = LanguageManager::GetText("WP_TAB_OVERWORLD");

                ImVec4 bgCol, bgHover, bgActive;
                if (isSelected) {
                    bgCol    = ImVec4(0.18f, 0.50f, 0.22f, 0.95f);
                    bgHover  = ImVec4(0.24f, 0.62f, 0.28f, 1.0f);
                    bgActive = ImVec4(0.14f, 0.42f, 0.18f, 1.0f);
                } else {
                    bgCol    = ImVec4(0.12f, 0.12f, 0.15f, 0.75f);
                    bgHover  = ImVec4(0.25f, 0.25f, 0.30f, 0.90f);
                    bgActive = ImVec4(0.35f, 0.35f, 0.40f, 1.0f);
                }

                ImGui::PushStyleColor(ImGuiCol_Button, bgCol);
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, bgHover);
                ImGui::PushStyleColor(ImGuiCol_ButtonActive, bgActive);
                ImGui::PushStyleColor(ImGuiCol_Text, isSelected ? ImVec4(1.0f, 1.0f, 1.0f, 1.0f) : ImVec4(0.80f, 0.80f, 0.85f, 0.90f));

                char btnId[64];
                snprintf(btnId, sizeof(btnId), "%s###DimBtn_0", dimLabel);
                if (ImGui::Button(btnId, ImVec2(0.0f, 25.0f * curScale))) {
                    bool needReload = (viewDim != 0) || MapRenderState::bigMapOverworldCave;
                    if (viewDim != 0) {
                        MapRenderState::SaveDimCamera(viewDim, g_smoothPX, g_smoothPZ);
                        MapCacheManager::SwitchViewDimension(0);
                        MapRenderState::RestoreDimCamera(0, viewDim, g_smoothPX, g_smoothPZ);
                        MapRenderState::bigMapViewDimensionId = 0;
                    }
                    if (needReload) {
                        MapRenderState::bigMapOverworldCave = false;
                        MapRenderState::clearGPUCache.store(true);
                        MapRenderState::hoverBiomeAlpha = 0.0f;
                        MapRenderState::hoverBiomeTargetAlpha = 0.0f;
                        MapRenderState::hoverBiomeHasValidResult = false;
                        MapCacheManager::InvalidateExportPreview();
                    }
                }
                ImGui::PopStyleColor(4);

                if (ImGui::IsItemHovered()) {
                    char tipBuf[256];
                    if (isPhysical) {
                        snprintf(tipBuf, sizeof(tipBuf), "%s %s", dimLabel, LanguageManager::GetText("DIM_CURRENT_HINT"));
                    } else {
                        snprintf(tipBuf, sizeof(tipBuf), LanguageManager::GetText("DIM_SWITCH_TOOLTIP"), dimLabel);
                    }
                    ImGui::SetTooltip("%s", tipBuf);
                }
            }

            // 2. 主世界洞穴
            ImGui::SameLine();
            {
                bool isSelected = (viewDim == 0 && MapRenderState::bigMapOverworldCave);
                bool isPhysical = (currentDim == 0 && MapRenderState::g_caveModeActive);
                const char* dimLabel = LanguageManager::GetText("DIM_CAVE");

                ImVec4 bgCol, bgHover, bgActive;
                if (isSelected) {
                    bgCol    = ImVec4(0.16f, 0.38f, 0.46f, 0.95f);
                    bgHover  = ImVec4(0.22f, 0.48f, 0.58f, 1.0f);
                    bgActive = ImVec4(0.12f, 0.30f, 0.38f, 1.0f);
                } else {
                    bgCol    = ImVec4(0.12f, 0.12f, 0.15f, 0.75f);
                    bgHover  = ImVec4(0.25f, 0.25f, 0.30f, 0.90f);
                    bgActive = ImVec4(0.35f, 0.35f, 0.40f, 1.0f);
                }

                ImGui::PushStyleColor(ImGuiCol_Button, bgCol);
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, bgHover);
                ImGui::PushStyleColor(ImGuiCol_ButtonActive, bgActive);
                ImGui::PushStyleColor(ImGuiCol_Text, isSelected ? ImVec4(1.0f, 1.0f, 1.0f, 1.0f) : ImVec4(0.80f, 0.80f, 0.85f, 0.90f));

                char btnId[64];
                snprintf(btnId, sizeof(btnId), "%s###DimBtn_Cave", dimLabel);
                if (ImGui::Button(btnId, ImVec2(0.0f, 25.0f * curScale))) {
                    bool needReload = (viewDim != 0) || !MapRenderState::bigMapOverworldCave;
                    if (viewDim != 0) {
                        MapRenderState::SaveDimCamera(viewDim, g_smoothPX, g_smoothPZ);
                        MapCacheManager::SwitchViewDimension(0);
                        MapRenderState::RestoreDimCamera(0, viewDim, g_smoothPX, g_smoothPZ);
                        MapRenderState::bigMapViewDimensionId = 0;
                    }
                    if (needReload) {
                        MapRenderState::bigMapOverworldCave = true;
                        MapRenderState::clearGPUCache.store(true);
                        MapRenderState::hoverBiomeAlpha = 0.0f;
                        MapRenderState::hoverBiomeTargetAlpha = 0.0f;
                        MapRenderState::hoverBiomeHasValidResult = false;
                        MapCacheManager::InvalidateExportPreview();
                    }
                }
                ImGui::PopStyleColor(4);

                if (ImGui::IsItemHovered()) {
                    char tipBuf[256];
                    if (isPhysical) {
                        snprintf(tipBuf, sizeof(tipBuf), "%s %s", dimLabel, LanguageManager::GetText("DIM_CURRENT_HINT"));
                    } else {
                        snprintf(tipBuf, sizeof(tipBuf), "%s", LanguageManager::GetText("DIM_SWITCH_TOOLTIP_CAVE"));
                    }
                    ImGui::SetTooltip("%s", tipBuf);
                }
            }

            // 3. 下界 & 4. 末地
            for (int d = 1; d <= 2; ++d) {
                ImGui::SameLine();
                bool isSelected = (viewDim == d);
                bool isPhysical = (currentDim == d);
                const char* dimLabel = LanguageManager::GetText(d == 1 ? "WP_TAB_NETHER" : "WP_TAB_END");

                ImVec4 bgCol, bgHover, bgActive;
                if (isSelected) {
                    if (d == 1) { // 下界: 地狱深红
                        bgCol    = ImVec4(0.65f, 0.18f, 0.18f, 0.95f);
                        bgHover  = ImVec4(0.78f, 0.24f, 0.24f, 1.0f);
                        bgActive = ImVec4(0.52f, 0.14f, 0.14f, 1.0f);
                    } else { // 末地: 终界幽紫
                        bgCol    = ImVec4(0.42f, 0.18f, 0.60f, 0.95f);
                        bgHover  = ImVec4(0.54f, 0.24f, 0.74f, 1.0f);
                        bgActive = ImVec4(0.34f, 0.14f, 0.48f, 1.0f);
                    }
                } else {
                    bgCol    = ImVec4(0.12f, 0.12f, 0.15f, 0.75f);
                    bgHover  = ImVec4(0.25f, 0.25f, 0.30f, 0.90f);
                    bgActive = ImVec4(0.35f, 0.35f, 0.40f, 1.0f);
                }

                ImGui::PushStyleColor(ImGuiCol_Button, bgCol);
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, bgHover);
                ImGui::PushStyleColor(ImGuiCol_ButtonActive, bgActive);
                ImGui::PushStyleColor(ImGuiCol_Text, isSelected ? ImVec4(1.0f, 1.0f, 1.0f, 1.0f) : ImVec4(0.80f, 0.80f, 0.85f, 0.90f));

                char btnId[64];
                snprintf(btnId, sizeof(btnId), "%s###DimBtn_%d", dimLabel, d);
                if (ImGui::Button(btnId, ImVec2(0.0f, 25.0f * curScale))) {
                    if (viewDim != d) {
                        MapRenderState::SaveDimCamera(viewDim, g_smoothPX, g_smoothPZ);
                        MapCacheManager::SwitchViewDimension(d);
                        MapRenderState::clearGPUCache.store(true);
                        MapRenderState::RestoreDimCamera(d, viewDim, g_smoothPX, g_smoothPZ);
                        MapRenderState::bigMapViewDimensionId = d;
                        MapRenderState::hoverBiomeAlpha = 0.0f;
                        MapRenderState::hoverBiomeTargetAlpha = 0.0f;
                        MapRenderState::hoverBiomeHasValidResult = false;
                        MapCacheManager::InvalidateExportPreview();
                    }
                }

                ImGui::PopStyleColor(4);

                if (ImGui::IsItemHovered()) {
                    char tipBuf[256];
                    if (isPhysical) {
                        snprintf(tipBuf, sizeof(tipBuf), "%s %s", dimLabel, LanguageManager::GetText("DIM_CURRENT_HINT"));
                    } else {
                        snprintf(tipBuf, sizeof(tipBuf), LanguageManager::GetText("DIM_SWITCH_TOOLTIP"), dimLabel);
                    }
                    ImGui::SetTooltip("%s", tipBuf);
                }
            }

            // 5. 地图实例快捷选择按钮
            ImGui::SameLine();
            ImGui::Spacing();
            ImGui::SameLine();

            std::string viewedMapName = MultiworldManager::GetViewedMapName();
            char mapBtnText[128];
            snprintf(mapBtnText, sizeof(mapBtnText), "%s \xe2\x96\xbc###CurMapSelectBtn", viewedMapName.c_str());

            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.32f, 0.45f, 0.85f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.28f, 0.42f, 0.58f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.16f, 0.24f, 0.35f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.95f, 0.95f, 1.0f, 1.0f));
            if (ImGui::Button(mapBtnText, ImVec2(0.0f, 25.0f * curScale))) {
                ImGui::OpenPopup("QuickMapSelectPopup");
            }
            ImGui::PopStyleColor(4);

            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("%s", LanguageManager::GetText("MAP_SELECTION_TITLE"));
            }

            if (ImGui::BeginPopup("QuickMapSelectPopup")) {
                ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "%s", LanguageManager::GetText("MAP_SELECTION_TITLE"));
                ImGui::Separator();
                std::string viewedId = MultiworldManager::GetViewedMapId();
                auto maps = MultiworldManager::GetMapList();
                for (const auto& m : maps) {
                    bool isViewed = (m.id == viewedId);
                    char itemLabel[128];
                    snprintf(itemLabel, sizeof(itemLabel), "%s %s", isViewed ? "\xe2\x9c\x93" : "  ", m.name.c_str());
                    if (ImGui::MenuItem(itemLabel, nullptr, isViewed)) {
                        if (!isViewed) {
                            MultiworldManager::SetViewedMapId(m.id);
                            MapCacheManager::SwitchMap(m.id);
                            WaypointManager::SwitchMap(m.id);
                        }
                    }
                }
                ImGui::Separator();
                if (ImGui::MenuItem(LanguageManager::GetText("CREATE_NEW_MAP"))) {
                    MapRenderState::newMapNameInput[0] = '\0';
                    MapRenderState::showNewMapModal = true;
                }
                if (ImGui::MenuItem(LanguageManager::GetText("MANAGE_MAPS"))) {
                    MapRenderState::showMapSelectionUI = true;
                }
                ImGui::EndPopup();
            }

            // [大地图视图模式切换] 常规 / 地形等高线 / 纯生物群系
            ImGui::SameLine(0.0f, 8.0f * curScale);
            auto drawLayerBtn = [&](int mode, const char* labelKey) {
                bool active = (MapRenderState::bigMapLayerMode == mode);
                if (active) {
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.48f, 0.72f, 0.92f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.24f, 0.58f, 0.85f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.14f, 0.40f, 0.62f, 1.0f));
                } else {
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.16f, 0.20f, 0.82f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.22f, 0.26f, 0.32f, 0.95f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.16f, 0.20f, 0.25f, 1.0f));
                }
                if (ImGui::Button(LanguageManager::GetText(labelKey), ImVec2(0.0f, 25.0f * curScale)) && !active) {
                    MapRenderState::bigMapLayerMode = mode;
                    MapCacheManager::MarkAllLoadedRegionsDirty();
                    MapRenderState::clearGPUCache.store(true);
                    LanguageManager::SaveConfig();
                }
                ImGui::PopStyleColor(3);
            };
            drawLayerBtn(0, "BIGMAP_LAYER_NORMAL");
            ImGui::SameLine(0.0f, 3.0f * curScale);
            drawLayerBtn(1, "BIGMAP_LAYER_TOPO");
            ImGui::SameLine(0.0f, 3.0f * curScale);
            drawLayerBtn(2, "BIGMAP_LAYER_BIOME");

            // [垂直洞穴层切片] 洞穴视图下支持按 16 格（1 个垂直区块）上下步进 Top Y
            if (isCave) {
                ImGui::SameLine(0.0f, 8.0f * curScale);
                if (ImGui::Button("\xe2\x96\xb2##CaveSliceUp", ImVec2(24.0f * curScale, 25.0f * curScale))) {
                    MapRenderState::g_caveTopYAuto = false;
                    MapRenderState::g_caveTopY = std::clamp(MapRenderState::g_caveTopY + 16, -64, 319);
                    MapRenderState::forceRescan.store(true);
                    LanguageManager::SaveConfig();
                }
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("%s", LanguageManager::GetText("CAVE_SLICE_UP_TIP"));
                }
                ImGui::SameLine(0.0f, 2.0f * curScale);
                if (ImGui::Button("\xe2\x96\xbc##CaveSliceDown", ImVec2(24.0f * curScale, 25.0f * curScale))) {
                    MapRenderState::g_caveTopYAuto = false;
                    MapRenderState::g_caveTopY = std::clamp(MapRenderState::g_caveTopY - 16, -64, 319);
                    MapRenderState::forceRescan.store(true);
                    LanguageManager::SaveConfig();
                }
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("%s", LanguageManager::GetText("CAVE_SLICE_DOWN_TIP"));
                }
            }

            ImGui::EndGroup();
            ImGui::PopStyleVar(2);
        }

        // ==========================================
        // [转到坐标控件] 支持输入 X/Z 坐标按回车或点击按钮定位大地图
        // ==========================================
        if (!MapRenderState::showExportPNGScreen && !MapRenderState::bigMapHideUI) {
            gotoBarY = dimBarY + 25.0f * curScale + 6.0f * curScale;
            ImGui::SetCursorPos(ImVec2(20.0f * curScale, gotoBarY));
            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f * curScale);
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.0f * curScale, 3.0f * curScale));
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(5.0f * curScale, 0.0f));
            ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.12f, 0.12f, 0.15f, 0.75f));
            ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(0.18f, 0.18f, 0.22f, 0.90f));
            ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(0.22f, 0.22f, 0.28f, 1.0f));

            ImGui::BeginGroup();

            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(ImVec4(0.75f, 0.75f, 0.80f, 0.95f), "%s:", LanguageManager::GetText("BIGMAP_GOTO_TITLE"));
            ImGui::SameLine();

            float inputW = 60.0f * curScale;

            ImGui::PushTabStop(false);

            // X 坐标输入框
            ImGui::SetNextItemWidth(inputW);
            bool enterX = InputTextWithIME("##GotoX", s_gotoXBuf, sizeof(s_gotoXBuf), "X", ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_EscapeClearsAll);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", LanguageManager::GetText("BIGMAP_GOTO_TIP"));

            ImGui::SameLine();

            // Z 坐标输入框
            ImGui::SetNextItemWidth(inputW);
            bool enterZ = InputTextWithIME("##GotoZ", s_gotoZBuf, sizeof(s_gotoZBuf), "Z", ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_EscapeClearsAll);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", LanguageManager::GetText("BIGMAP_GOTO_TIP"));

            ImGui::SameLine();

            // 转到按钮
            PushOreButtonStyle(OreButtonKind::Primary);
            bool clickGo = ImGui::Button(LanguageManager::GetText("BIGMAP_GOTO_BTN"), ImVec2(0.0f, 0.0f));
            PopOreButtonStyle();
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", LanguageManager::GetText("BIGMAP_GOTO_TIP"));

            ImGui::PopTabStop();

            if (enterX || enterZ || clickGo) {
                if (ImGui::GetCurrentContext()) {
                    ImGui::ClearActiveID();
                }
                float tx = 0.0f, tz = 0.0f;
                if (ParseGotoCoords(s_gotoXBuf, s_gotoZBuf, tx, tz)) {
                    if (std::floor(tx) == tx && std::abs(tx) < 1e7f) {
                        snprintf(s_gotoXBuf, sizeof(s_gotoXBuf), "%d", (int)tx);
                    } else {
                        snprintf(s_gotoXBuf, sizeof(s_gotoXBuf), "%.2f", tx);
                    }
                    if (std::floor(tz) == tz && std::abs(tz) < 1e7f) {
                        snprintf(s_gotoZBuf, sizeof(s_gotoZBuf), "%d", (int)tz);
                    } else {
                        snprintf(s_gotoZBuf, sizeof(s_gotoZBuf), "%.2f", tz);
                    }
                    HopCameraTo(viewDim, tx + 0.5f, tz + 0.5f, g_smoothPX, g_smoothPZ);
                    s_gotoTargetActive = true;
                    s_gotoTargetX = tx;
                    s_gotoTargetZ = tz;
                    s_gotoTargetDim = viewDim;
                    s_gotoTargetTimer = 8.0f;
                }
            }

            // 清除定位标记按钮 (仅在标记活跃且位于当前维度时显示)
            if (s_gotoTargetActive && s_gotoTargetDim == viewDim) {
                ImGui::SameLine();
                PushOreButtonStyle(OreButtonKind::Default);
                if (ImGui::Button("✕##ClearGoto", ImVec2(0.0f, 0.0f))) {
                    s_gotoTargetActive = false;
                    s_gotoTargetTimer = 0.0f;
                }
                PopOreButtonStyle();
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("✕");
                }
            }

            ImGui::SameLine();
            PushOreButtonStyle(OreButtonKind::Default);
            ImGui::Button("?##BigMapHelp", ImVec2(0.0f, 0.0f));
            PopOreButtonStyle();
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("%s:\n• %s\n• %s\n• %s\n• %s\n• %s",
                    LanguageManager::GetText("BIGMAP_CONTROLS_HELP"),
                    LanguageManager::GetText("HELP_DRAG_ZOOM"),
                    LanguageManager::GetText("HELP_RIGHT_CLICK"),
                    LanguageManager::GetText("HELP_SPACE_CENTER"),
                    LanguageManager::GetText("HELP_SHIFT_DRAG_EXPORT"),
                    LanguageManager::GetText("HELP_GOTO_COORDS"));
            }

            ImGui::EndGroup();
            ImGui::PopStyleColor(3);
            ImGui::PopStyleVar(3);
        }

        // [P1] 渲染大地图内嵌折叠路径点抽屉 (In-Map Collapsible Waypoint Drawer)
        if (!MapRenderState::showExportPNGScreen && !MapRenderState::bigMapHideUI) {
            RenderBigMapWaypointDrawer(io, draw_list, curScale, mFont, mFontSize, viewDim, currentDim, isCave, drawerLeft, drawerTop, drawerWidth, drawerHeight);
        }

        // [Shift+左键框选高清PNG导出] 浮动操作面板 (导出高清PNG / 清除选区)
        if (MapRenderState::hasExportSelection && !s_isSelectingExportBox && !MapRenderState::showExportPNGScreen && !MapRenderState::bigMapHideUI) {
            ImGui::SetCursorPos(ImVec2(exportBarX, exportBarY));
            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f * curScale);
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f * curScale, 4.0f * curScale));
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6.0f * curScale, 0.0f));

            ImGui::BeginGroup();
            draw_list->AddRectFilled(
                ImVec2(exportBarX - 4.0f * curScale, exportBarY - 3.0f * curScale),
                ImVec2(exportBarX + exportBarW + 4.0f * curScale, exportBarY + exportBarH + 3.0f * curScale),
                IM_COL32(16, 20, 28, 235),
                6.0f * curScale
            );
            draw_list->AddRect(
                ImVec2(exportBarX - 4.0f * curScale, exportBarY - 3.0f * curScale),
                ImVec2(exportBarX + exportBarW + 4.0f * curScale, exportBarY + exportBarH + 3.0f * curScale),
                IM_COL32(65, 180, 255, 210),
                6.0f * curScale,
                0,
                1.5f * curScale
            );

            // 按钮 1: 导出高清PNG
            PushOreButtonStyle(OreButtonKind::Primary);
            if (ImGui::Button(LanguageManager::GetText("EXPORT_SELECTED_PNG"), ImVec2(165.0f * curScale, exportBarH))) {
                MapRenderState::exportForceFullMap = false;
                LanguageManager::SaveConfig();
                MapCacheManager::InvalidateExportPreview();
                MapRenderState::OpenExportPNGScreen();
            }
            PopOreButtonStyle();

            ImGui::SameLine();

            // 按钮 2: 清除选区
            PushOreButtonStyle(OreButtonKind::Default);
            if (ImGui::Button(LanguageManager::GetText("CLEAR_EXPORT_SELECTION"), ImVec2(95.0f * curScale, exportBarH))) {
                MapRenderState::hasExportSelection = false;
            }
            PopOreButtonStyle();
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("Esc");
            }

            ImGui::EndGroup();
            ImGui::PopStyleVar(3);
        }
        
        if (!MapRenderState::bigMapHideUI && std::isfinite(hoverWx) && std::isfinite(hoverWz) && (MapRenderState::bigMapShowCursorCoords || (MapRenderState::bigMapDisplayDistances && viewDim == currentDim))) {
            char infoBuf[256] = "";
            char distSuffix[48] = "";
            if (MapRenderState::bigMapDisplayDistances && viewDim == currentDim) {
                double ddx = (double)hoverWx - (double)g_playerBlockX;
                double ddz = (double)hoverWz - (double)g_playerBlockZ;
                double dDist = std::sqrt(ddx * ddx + ddz * ddz);
                int kmThresh = MapRenderState::waypointDistanceKmThreshold;
                int kmPrec = std::clamp(MapRenderState::bigMapDistancePrecision, 0, 2);
                if (kmThresh > 0 && dDist >= (double)kmThresh) {
                    char fmtBuf[24];
                    snprintf(fmtBuf, sizeof(fmtBuf), " | %%.%dfkm", kmPrec);
                    snprintf(distSuffix, sizeof(distSuffix), fmtBuf, dDist / 1000.0);
                } else {
                    snprintf(distSuffix, sizeof(distSuffix), " | %.0fm", dDist);
                }
            }
            if (MapRenderState::bigMapShowCursorCoords) {
                char baseCursorBuf[160];
                snprintf(baseCursorBuf, sizeof(baseCursorBuf), LanguageManager::GetText("CURSOR_POS"), (int)std::floor(hoverWx), (int)std::floor(hoverWz));
                if (MapRenderState::bigMapCrossDimCoords && viewDim == 0) {
                    snprintf(infoBuf, sizeof(infoBuf), "%s (%s: %d, %d)%s",
                        baseCursorBuf, LanguageManager::GetText("LABEL_NETHER"),
                        (int)std::floor(hoverWx / 8.0f), (int)std::floor(hoverWz / 8.0f), distSuffix);
                } else if (MapRenderState::bigMapCrossDimCoords && viewDim == 1) {
                    snprintf(infoBuf, sizeof(infoBuf), "%s (%s: %d, %d)%s",
                        baseCursorBuf, LanguageManager::GetText("LABEL_OVERWORLD"),
                        (int)std::floor(hoverWx * 8.0f), (int)std::floor(hoverWz * 8.0f), distSuffix);
                } else {
                    snprintf(infoBuf, sizeof(infoBuf), "%s%s", baseCursorBuf, distSuffix);
                }
            } else {
                const char* trimmed = (distSuffix[0] == ' ' && distSuffix[1] == '|' && distSuffix[2] == ' ') ? (distSuffix + 3) : distSuffix;
                snprintf(infoBuf, sizeof(infoBuf), "%s", trimmed);
            }
            ImVec2 textSize = mFont->CalcTextSizeA(mFontSize, FLT_MAX, 0.0f, infoBuf);
            float padH = 15.0f * curScale;
            float padV = 8.0f * curScale;
            float boxY = io.DisplaySize.y - textSize.y - padV * 2.0f - 10.0f * curScale;
            draw_list->AddRectFilled(ImVec2(io.DisplaySize.x / 2 - textSize.x / 2 - padH, boxY), 
                                     ImVec2(io.DisplaySize.x / 2 + textSize.x / 2 + padH, io.DisplaySize.y - 10.0f * curScale), 
                                     IM_COL32(0, 0, 0, 180), 5.0f * curScale);
            draw_list->AddText(mFont, mFontSize, ImVec2(io.DisplaySize.x / 2 - textSize.x / 2, boxY + padV), IM_COL32(255, 255, 255, 255), infoBuf, NULL, 0.0f, NULL);
        }

        // ==========================================
        // [大地图鼠标悬停生物群系显示] 替换原玩家当前生物群系显示
        // 仅在鼠标悬停于已渲染区域时显示，未渲染/未加载/地狱维度 → 淡出
        // alpha lerp 实现帧率无关的平滑过渡
        // ==========================================
        {
            // 大地图刚打开时重置状态，实现淡入
            static bool wasBigMapOpen = false;
            if (!wasBigMapOpen && MapRenderState::showBigMap) {
                MapRenderState::hoverBiomeAlpha = 0.0f;
                MapRenderState::hoverBiomeTargetAlpha = 0.0f;
                MapRenderState::hoverBiomeHasValidResult = false;
                MapRenderState::hoverBiomeFrameCounter = 6;
            }
            wasBigMapOpen = MapRenderState::showBigMap;

            // 前置条件：开启悬停群系显示、鼠标悬停画布且未处于拖拽/缩放运动中（避免拖动期间频繁加锁查询生物群系导致卡顿）
            bool canQuery = MapRenderState::bigMapShowHoveredBiome && isHoveringCanvas && !isMapInMotion;
            MapRenderState::hoverBiomeFrameCounter++;
            bool frameThrottle = (MapRenderState::hoverBiomeFrameCounter >= 6);
            float dxh = hoverWx - MapRenderState::hoverBiomeLastQueryX;
            float dzh = hoverWz - MapRenderState::hoverBiomeLastQueryZ;
            bool movedEnough = (dxh * dxh + dzh * dzh) > 16.0f;  // 鼠标世界位移 >4 格

            if (canQuery && (frameThrottle || (movedEnough && MapRenderState::hoverBiomeFrameCounter >= 2))) {
                MapRenderState::hoverBiomeFrameCounter = 0;
                int bx = (int)std::floor(hoverWx);
                int bz = (int)std::floor(hoverWz);
                int rx = (int)std::floor(hoverWx / 256.0f);
                int rz = (int)std::floor(hoverWz / 256.0f);
                uint64_t hash = MapCacheManager::GetRegionHash(rx, rz, isCave);

                // region 渲染检查：g_regionSRVs 中存在非空 SRV 表示该区域已渲染
                bool regionRendered = false;
                auto srvIt = g_regionSRVs.find(hash);
                if (srvIt != g_regionSRVs.end() && srvIt->second) regionRendered = true;

                if (regionRendered) {
                    std::string rawName;
                    bool ok = false;
                    // [优先级1] 缓存生物群系（持久化显示核心）
                    // 玩家抵达过的区域，生物群系已由扫描采集并持久化到 region_*.bin
                    // 即使区块已卸载（玩家离开），仍可从缓存读取并显示
                    if (MapCacheManager::GetCachedBiomeName(bx, bz, rawName)) {
                        ok = true;
                    }
                    // [优先级2] 实时查询（仅对当前已加载区块有效，刚进入尚未扫描的新区域，且仅物理维度有效）
                    // 窗口失焦或暂停菜单/原生界面打开期间跳过实时 BlockSource 探测，避免 SEH 异常导致的拖动卡顿
                    if (!ok && bigMapHwndForeground && !IsMinecraftNativeScreenOpen() && g_clientInstance && (viewDim == currentDim) && (currentDim != 1)) {
                        BlockSource* region = g_clientInstance->getRegion();
                        if (region) {
                            // 区块加载探测：SafeGetSurfaceY 返回有效 Y 表示区块已加载
                            //  - 返回 > -64 且 < 319：区块已加载，有真实地表
                            //  - 返回 ≤ -64：区块完全未加载（哨兵）
                            //  - 返回 -32000：部分加载触发 AV（SEH __except 捕获）
                            short liveY = SafeGetSurfaceY(*region, bx, bz);
                            if (liveY > -64 && liveY < 319) {
                                // 区块已加载 → 在地表 Y 实时查询生物群系（Y 精确）
                                ok = SafeGetBiomeName(*region, bx, (int)liveY, bz, rawName);
                            }
                        }
                    }
                    if (ok) {
                        // 剥离命名空间前缀
                        std::string displayRaw = rawName;
                        size_t colonPos = displayRaw.find(":");
                        if (colonPos != std::string::npos) displayRaw = displayRaw.substr(colonPos + 1);
                        MapRenderState::hoverBiomeRawName = displayRaw;
                        MapRenderState::hoverBiomeTranslatedName = TranslateBiomeName(rawName);
                        MapRenderState::hoverBiomeHasValidResult = true;
                        MapRenderState::hoverBiomeLastQueryX = hoverWx;
                        MapRenderState::hoverBiomeLastQueryZ = hoverWz;
                        MapRenderState::hoverBiomeTargetAlpha = 1.0f;
                    } else {
                        // 无缓存且区块未加载 → 淡出
                        MapRenderState::hoverBiomeTargetAlpha = 0.0f;
                        MapRenderState::hoverBiomeHasValidResult = false;
                    }
                } else {
                    // 未渲染 region → 不显示
                    MapRenderState::hoverBiomeTargetAlpha = 0.0f;
                    MapRenderState::hoverBiomeHasValidResult = false;
                }
            } else if (!canQuery) {
                // 鼠标离开画布或地狱维度 → 淡出
                MapRenderState::hoverBiomeTargetAlpha = 0.0f;
                MapRenderState::hoverBiomeHasValidResult = false;
            }

            // alpha 平滑过渡（帧率无关）
            float dt = ImGui::GetIO().DeltaTime;
            if (dt > 0.1f) dt = 0.1f;  // 防止切窗后大跳变
            float lerpF = std::clamp(12.0f * dt, 0.0f, 1.0f);
            MapRenderState::hoverBiomeAlpha +=
                (MapRenderState::hoverBiomeTargetAlpha - MapRenderState::hoverBiomeAlpha) * lerpF;

            // 绘制（仅 alpha 足够且有有效结果时）
            if (!MapRenderState::bigMapHideUI && MapRenderState::hoverBiomeAlpha > 0.01f && MapRenderState::hoverBiomeHasValidResult) {
                std::string combined = MapRenderState::hoverBiomeRawName + " (" +
                                       MapRenderState::hoverBiomeTranslatedName + ")";
                char biomeBuf[512];
                snprintf(biomeBuf, sizeof(biomeBuf), LanguageManager::GetText("BIOME_LABEL"), combined.c_str());
                ImVec2 biomeTextSize = ImGui::CalcTextSize(biomeBuf);
                ImU32 bgCol = IM_COL32(0, 0, 0, (ImU32)(180 * MapRenderState::hoverBiomeAlpha));
                ImU32 textCol = IM_COL32(180, 255, 180, (ImU32)(255 * MapRenderState::hoverBiomeAlpha));
                draw_list->AddRectFilled(
                    ImVec2(io.DisplaySize.x / 2 - biomeTextSize.x / 2 - 20.0f * curScale, 15.0f * curScale),
                    ImVec2(io.DisplaySize.x / 2 + biomeTextSize.x / 2 + 20.0f * curScale, 15.0f * curScale + biomeTextSize.y + 15.0f * curScale),
                    bgCol, 5.0f * curScale);
                draw_list->AddText(mFont, mFontSize,
                    ImVec2(io.DisplaySize.x / 2 - biomeTextSize.x / 2, 22.0f * curScale), textCol, biomeBuf, NULL, 0.0f, NULL);
            }
        }

        if (!MapRenderState::bigMapHideUI) {
            float sidebarWidth = 270.0f * curScale;
            float sidebarHeight = 175.0f * curScale;
            ImGui::SetCursorPos(ImVec2(io.DisplaySize.x - sidebarWidth - 20.0f * curScale, 20.0f * curScale));
            ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.0f, 0.0f, 0.0f, 0.6f));
            ImGui::BeginChild("MapSidebar", ImVec2(sidebarWidth, sidebarHeight), true, ImGuiWindowFlags_NoScrollbar);
        
        ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), LanguageManager::GetText("SIDEBAR_PLAYER_STATUS"));
        ImGui::Separator();
        ImGui::Text(LanguageManager::GetText("PLAYER_POS_X"), g_playerBlockX);
        ImGui::Text(LanguageManager::GetText("PLAYER_POS_Y"), (int)std::floor(g_playerY));
        ImGui::Text(LanguageManager::GetText("PLAYER_POS_Z"), g_playerBlockZ);
        
        ImGui::Spacing();

        // 按钮分行排布 (两行布局，大尺寸清晰易点选，每行水平居中)
        // 第 1 行：[⛶ 视角回中]、[👤 生物头像]、[◈ 种子地图]、[☠ 死亡记录]、[👁 地图标记] (共 5 个)
        // 第 2 行：[▦ 区块网格]、[🔲 悬停选框]、[✎ 涂鸦模式]、[⚙ 齿轮设置] (共 4 个)
        float btnWidth = 30.0f * curScale;
        float btnSpacing = 6.0f * curScale;

        constexpr int row1Count = 5;
        float totalRow1W = btnWidth * row1Count + btnSpacing * (row1Count - 1);
        ImGui::SetCursorPosX((ImGui::GetWindowWidth() - totalRow1W) * 0.5f);
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(btnSpacing, ImGui::GetStyle().ItemSpacing.y));
        
        // [视角回中与锁定跟随按钮]
        bool followActive = MapRenderState::bigMapFollowPlayer;
        if (followActive) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.12f, 0.45f, 0.65f, 0.95f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.18f, 0.55f, 0.78f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.10f, 0.38f, 0.55f, 1.0f));
        }

        if (ImGui::Button("\xe2\x9b\xb6##ToggleFollowBtn", ImVec2(btnWidth, btnWidth))) { // U+26F6 (Square with crosshairs)
            if (MapRenderState::bigMapFollowPlayer) {
                MapRenderState::bigMapFollowPlayer = false;
                LanguageManager::SaveConfig();
                MapRenderState::TriggerMinimapToast(LanguageManager::GetText("TOAST_BIGMAP_FOLLOW_OFF"));
            } else {
                MapRenderState::bigMapFollowPlayer = true;
                CenterCameraOnViewDimensionSmooth(g_smoothPX, g_smoothPZ);
                LanguageManager::SaveConfig();
                MapRenderState::TriggerMinimapToast(LanguageManager::GetText("TOAST_BIGMAP_FOLLOW_ON"));
            }
        }

        if (followActive) {
            draw_list->AddRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), IM_COL32(70, 200, 255, 230), ImGui::GetStyle().FrameRounding, 0, 1.5f);
            ImGui::PopStyleColor(3);
        }

        if (ImGui::IsItemHovered()) {
            const char* tip = followActive
                ? LanguageManager::GetText("BIGMAP_FOLLOW_PLAYER_ACTIVE_TIP")
                : LanguageManager::GetText("CENTER_CAMERA");
            ImGui::SetTooltip("%s", tip);
        }
        
        ImGui::SameLine();

        // [生物头像显示开关图标按钮] 点击切换开启/关闭
        bool showEnts = MapRenderState::bigMapShowEntities;
        if (showEnts) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.55f, 0.28f, 0.95f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.24f, 0.68f, 0.35f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.14f, 0.45f, 0.22f, 1.0f));
        }

        if (ImGui::Button("\xe2\x98\xbb##ToggleEntityHeads", ImVec2(btnWidth, btnWidth))) { // U+263B ☻ (Black Smiling Face)
            MapRenderState::bigMapShowEntities = !MapRenderState::bigMapShowEntities;
            LanguageManager::SaveConfig();
        }

        if (showEnts) {
            draw_list->AddRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), IM_COL32(80, 255, 120, 230), ImGui::GetStyle().FrameRounding, 0, 1.5f);
            ImGui::PopStyleColor(3);
        }

        if (ImGui::IsItemHovered()) {
            const char* tip = showEnts 
                ? LanguageManager::GetText("BIGMAP_ENTITIES_TOGGLE_OFF") 
                : LanguageManager::GetText("BIGMAP_ENTITIES_TOGGLE_ON");
            ImGui::SetTooltip("%s", tip);
        }

        ImGui::SameLine();

        // [种子地图开关图标按钮] 点击切换开启/关闭种子地图控制面板
        bool seedMapActive = MapRenderState::showSeedMap;
        if (seedMapActive) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.42f, 0.72f, 0.95f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.24f, 0.52f, 0.85f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.14f, 0.35f, 0.62f, 1.0f));
        }

        if (ImGui::Button("\xe2\x97\x88##ToggleSeedMapBtn", ImVec2(btnWidth, btnWidth))) { // U+25C8 ◈
            MapRenderState::showSeedMap = !MapRenderState::showSeedMap;
        }

        if (seedMapActive) {
            draw_list->AddRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), IM_COL32(80, 175, 255, 230), ImGui::GetStyle().FrameRounding, 0, 1.5f);
            ImGui::PopStyleColor(3);
        }

        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("%s", LanguageManager::GetText("SEED_MAP_TITLE"));
        }

        ImGui::SameLine();

        // [死亡记录开关图标按钮] 点击切换开启/关闭死亡记录面板
        bool deathActive = MapRenderState::showDeathPointUI;
        if (deathActive) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.65f, 0.22f, 0.22f, 0.95f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.78f, 0.28f, 0.28f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.52f, 0.18f, 0.18f, 1.0f));
        }

        if (ImGui::Button("\xe2\x98\xa0##ToggleDeathBtn", ImVec2(btnWidth, btnWidth))) { // U+2620 ☠
            MapRenderState::showDeathPointUI = !MapRenderState::showDeathPointUI;
        }

        if (deathActive) {
            draw_list->AddRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), IM_COL32(255, 90, 90, 230), ImGui::GetStyle().FrameRounding, 0, 1.5f);
            ImGui::PopStyleColor(3);
        }

        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("%s", LanguageManager::GetText("MODERN_DEATH_MANAGER"));
        }

        ImGui::SameLine();

        // [地图标记开关图标按钮] 控制路径点与死亡点在大地图上的显隐，状态持久化
        bool markersOn = MapRenderState::bigMapShowMarkers;
        if (markersOn) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.75f, 0.55f, 0.15f, 0.95f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.88f, 0.66f, 0.22f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.62f, 0.44f, 0.10f, 1.0f));
        }

        if (ImGui::Button("##ToggleMarkersBtn", ImVec2(btnWidth, btnWidth))) {
            MapRenderState::bigMapShowMarkers = !MapRenderState::bigMapShowMarkers;
            LanguageManager::SaveConfig();
        }

        // 在按钮上绘制眼睛图标（睁眼=显示；闭眼红斜杠=隐藏）
        {
            ImVec2 eyeCtr;
            eyeCtr.x = (ImGui::GetItemRectMin().x + ImGui::GetItemRectMax().x) * 0.5f;
            eyeCtr.y = (ImGui::GetItemRectMin().y + ImGui::GetItemRectMax().y) * 0.5f;
            ImU32 eyeCol = markersOn ? IM_COL32(255, 255, 255, 255) : IM_COL32(170, 170, 170, 255);
            draw_list->AddEllipse(eyeCtr, ImVec2(10.0f * curScale, 6.5f * curScale), eyeCol, 0.0f, 20, 1.7f * curScale);
            draw_list->AddCircleFilled(eyeCtr, 3.0f * curScale, eyeCol, 20);
            if (!markersOn) {
                draw_list->AddLine(ImVec2(eyeCtr.x - 8.0f * curScale, eyeCtr.y + 8.0f * curScale),
                                   ImVec2(eyeCtr.x + 8.0f * curScale, eyeCtr.y - 8.0f * curScale),
                                   IM_COL32(235, 95, 95, 255), 2.2f * curScale);
            }
        }

        if (markersOn) {
            draw_list->AddRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), IM_COL32(255, 200, 80, 230), ImGui::GetStyle().FrameRounding, 0, 1.5f);
            ImGui::PopStyleColor(3);
        }

        if (ImGui::IsItemHovered()) {
            const char* tip = markersOn
                ? LanguageManager::GetText("BIGMAP_MARKERS_TOGGLE_OFF")
                : LanguageManager::GetText("BIGMAP_MARKERS_TOGGLE_ON");
            ImGui::SetTooltip("%s", tip);
        }

        ImGui::PopStyleVar();
        ImGui::Spacing();

        // 第 2 行：[▦ 区块网格]、[🔲 悬停选框]、[✎ 涂鸦模式] 与 [⚙ 齿轮设置] (共 4 个按钮，水平居中)
        constexpr int row2Count = 4;
        float totalRow2W = btnWidth * row2Count + btnSpacing * (row2Count - 1);
        ImGui::SetCursorPosX((ImGui::GetWindowWidth() - totalRow2W) * 0.5f);
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(btnSpacing, ImGui::GetStyle().ItemSpacing.y));

        // [区块网格开关图标按钮] 同时控制小地图与大地图的 16 格区块边界显示，状态持久化
        bool gridOn = MapRenderState::showChunkGrid;
        if (gridOn) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.42f, 0.32f, 0.72f, 0.95f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.52f, 0.40f, 0.85f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.34f, 0.25f, 0.60f, 1.0f));
        }

        if (ImGui::Button("##ToggleChunkGridBtn", ImVec2(btnWidth, btnWidth))) {
            MapRenderState::showChunkGrid = !MapRenderState::showChunkGrid;
            LanguageManager::SaveConfig();
        }

        // 在按钮上绘制 2x2 网格图标（外框 + 十字分隔线）
        {
            ImVec2 gMin = ImGui::GetItemRectMin();
            ImVec2 gMax = ImGui::GetItemRectMax();
            ImU32 gridIconCol = gridOn ? IM_COL32(255, 255, 255, 255) : IM_COL32(200, 200, 200, 255);
            const float inset = 9.0f * curScale;
            ImVec2 fMin(gMin.x + inset, gMin.y + inset);
            ImVec2 fMax(gMax.x - inset, gMax.y - inset);
            draw_list->AddRect(fMin, fMax, gridIconCol, 2.0f * curScale, 0, 1.6f * curScale);
            draw_list->AddLine(ImVec2((fMin.x + fMax.x) * 0.5f, fMin.y), ImVec2((fMin.x + fMax.x) * 0.5f, fMax.y), gridIconCol, 1.6f * curScale);
            draw_list->AddLine(ImVec2(fMin.x, (fMin.y + fMax.y) * 0.5f), ImVec2(fMax.x, (fMin.y + fMax.y) * 0.5f), gridIconCol, 1.6f * curScale);
        }

        if (gridOn) {
            draw_list->AddRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), IM_COL32(180, 150, 255, 230), ImGui::GetStyle().FrameRounding, 0, 1.5f);
            ImGui::PopStyleColor(3);
        }

        if (ImGui::IsItemHovered()) {
            const char* tip = gridOn
                ? LanguageManager::GetText("CHUNK_GRID_TOGGLE_OFF")
                : LanguageManager::GetText("CHUNK_GRID_TOGGLE_ON");
            ImGui::SetTooltip("%s", tip);
        }

        ImGui::SameLine();

        // [鼠标悬停选框开关图标按钮] 控制全屏大地图鼠标悬停位置半透明白色框的显示，状态持久化
        bool hoverBoxOn = MapRenderState::bigMapShowHoverBox;
        if (hoverBoxOn) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.45f, 0.65f, 0.95f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.28f, 0.55f, 0.78f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.15f, 0.38f, 0.55f, 1.0f));
        }

        if (ImGui::Button("##ToggleHoverBoxBtn", ImVec2(btnWidth, btnWidth))) {
            MapRenderState::bigMapShowHoverBox = !MapRenderState::bigMapShowHoverBox;
            LanguageManager::SaveConfig();
        }

        // 在按钮上绘制单个悬停区块框图标（半透明填充矩形 + 描边）
        {
            ImVec2 gMin = ImGui::GetItemRectMin();
            ImVec2 gMax = ImGui::GetItemRectMax();
            const float inset = 7.0f * curScale;
            ImVec2 fMin(gMin.x + inset, gMin.y + inset);
            ImVec2 fMax(gMax.x - inset, gMax.y - inset);
            if (hoverBoxOn) {
                draw_list->AddRectFilled(fMin, fMax, IM_COL32(255, 255, 255, 70));
                draw_list->AddRect(fMin, fMax, IM_COL32(255, 255, 255, 255), 2.0f * curScale, 0, 1.6f * curScale);
            } else {
                draw_list->AddRect(fMin, fMax, IM_COL32(160, 160, 160, 200), 2.0f * curScale, 0, 1.4f * curScale);
                draw_list->AddLine(ImVec2(fMin.x - 1.0f * curScale, fMax.y + 1.0f * curScale), ImVec2(fMax.x + 1.0f * curScale, fMin.y - 1.0f * curScale), IM_COL32(235, 95, 95, 255), 2.0f * curScale);
            }
        }

        if (hoverBoxOn) {
            draw_list->AddRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), IM_COL32(120, 200, 255, 230), ImGui::GetStyle().FrameRounding, 0, 1.5f);
            ImGui::PopStyleColor(3);
        }

        if (ImGui::IsItemHovered()) {
            const char* tip = hoverBoxOn
                ? LanguageManager::GetText("BIGMAP_HOVER_BOX_TOGGLE_OFF")
                : LanguageManager::GetText("BIGMAP_HOVER_BOX_TOGGLE_ON");
            ImGui::SetTooltip("%s", tip);
        }

        ImGui::SameLine();

        // [涂鸦标注模式开关图标按钮]
        bool drawingOn = DrawingManager::s_drawingMode;
        if (drawingOn) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.85f, 0.45f, 0.15f, 0.95f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.95f, 0.55f, 0.25f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.75f, 0.35f, 0.10f, 1.0f));
        }

        if (ImGui::Button("##ToggleDrawingModeBtn", ImVec2(btnWidth, btnWidth))) {
            DrawingManager::ToggleDrawingMode();
        }

        // 在按钮上绘制画笔/涂鸦图标 (斜向铅笔/毛笔)
        {
            ImVec2 gMin = ImGui::GetItemRectMin();
            ImVec2 gMax = ImGui::GetItemRectMax();
            ImU32 penCol = drawingOn ? IM_COL32(255, 255, 255, 255) : IM_COL32(220, 200, 180, 220);
            const float inset = 7.5f * curScale;
            // 笔尖 (左下) 到笔尾 (右上)
            ImVec2 tip(gMin.x + inset, gMax.y - inset);
            ImVec2 tail(gMax.x - inset, gMin.y + inset);
            draw_list->AddLine(tip, tail, penCol, 2.2f * curScale);
            // 笔头细节
            draw_list->AddCircleFilled(tip, 1.5f * curScale, penCol);
            draw_list->AddCircleFilled(tail, 2.2f * curScale, penCol);
        }

        if (drawingOn) {
            draw_list->AddRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), IM_COL32(255, 180, 80, 230), ImGui::GetStyle().FrameRounding, 0, 1.5f);
            ImGui::PopStyleColor(3);
        }

        if (ImGui::IsItemHovered()) {
            const char* tip = drawingOn
                ? LanguageManager::GetText("DRAWING_MODE_TOGGLE_OFF")
                : LanguageManager::GetText("DRAWING_MODE_TOGGLE_ON");
            ImGui::SetTooltip("%s", tip);
        }

        ImGui::SameLine();

        if (ImGui::Button("\xe2\x9a\x99", ImVec2(btnWidth, btnWidth))) { // U+2699 (Gear)
            MapRenderState::OpenUnifiedSettings(MapRenderState::SettingsTab::All);
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("%s", LanguageManager::GetText("SETTINGS_TOOLTIP"));
        }
        ImGui::PopStyleVar();
        
            ImGui::EndChild();
            ImGui::PopStyleColor();
        }


        // [Space / 自定义快捷键快速重置视角] 快速回到玩家位置并锁定跟随
        bool triggerCenter = false;
        bool triggerToggleFollow = false;
        if (!io.WantTextInput) {
            // 原生键位注册接管时，界面外由 KeyHandle 回调触发；界面激活时按键被吞噬、原生回调收不到，
            // 因此这里在界面激活时也接管，保证大地图内的居中/跟随仍可响应。
            if (ShouldUseLegacyHotkey(HotkeyAction::CenterCamera) || MapRenderState::IsUIActive()) {
                const auto hk = ::ChiyanMap::Input::GetEffectiveHotkey(HotkeyAction::CenterCamera);
                if (!hk.IsEmpty()) {
                    bool ctrlMatch = ((hk.modifiers & MapRenderState::Hotkey::HK_MOD_CTRL) != 0) == io.KeyCtrl;
                    bool shiftMatch = ((hk.modifiers & MapRenderState::Hotkey::HK_MOD_SHIFT) != 0) == io.KeyShift;
                    bool altMatch = ((hk.modifiers & MapRenderState::Hotkey::HK_MOD_ALT) != 0) == io.KeyAlt;
                    if (ctrlMatch && shiftMatch && altMatch) {
                        ImGuiKey igk = VirtualKeyToImGuiKey(hk.key);
                        if (igk != ImGuiKey_None && ImGui::IsKeyPressed(igk)) triggerCenter = true;
                    }
                }
                if (ImGui::IsKeyPressed(ImGuiKey_Home)) triggerCenter = true;
            }

            if (ShouldUseLegacyHotkey(HotkeyAction::ToggleFollowPlayer) || MapRenderState::IsUIActive()) {
                const auto hkFollow = ::ChiyanMap::Input::GetEffectiveHotkey(HotkeyAction::ToggleFollowPlayer);
                if (!hkFollow.IsEmpty()) {
                    bool ctrlMatch = ((hkFollow.modifiers & MapRenderState::Hotkey::HK_MOD_CTRL) != 0) == io.KeyCtrl;
                    bool shiftMatch = ((hkFollow.modifiers & MapRenderState::Hotkey::HK_MOD_SHIFT) != 0) == io.KeyShift;
                    bool altMatch = ((hkFollow.modifiers & MapRenderState::Hotkey::HK_MOD_ALT) != 0) == io.KeyAlt;
                    if (ctrlMatch && shiftMatch && altMatch) {
                        ImGuiKey igk = VirtualKeyToImGuiKey(hkFollow.key);
                        if (igk != ImGuiKey_None && ImGui::IsKeyPressed(igk)) triggerToggleFollow = true;
                    }
                }
            }
        }
        if (triggerCenter) {
            MapRenderState::bigMapFollowPlayer = true;
            CenterCameraOnViewDimensionSmooth(g_smoothPX, g_smoothPZ);
            LanguageManager::SaveConfig();
            MapRenderState::TriggerMinimapToast(LanguageManager::GetText("TOAST_BIGMAP_FOLLOW_ON"));
        } else if (triggerToggleFollow) {
            MapRenderState::bigMapFollowPlayer = !MapRenderState::bigMapFollowPlayer;
            if (MapRenderState::bigMapFollowPlayer) {
                CenterCameraOnViewDimensionSmooth(g_smoothPX, g_smoothPZ);
            }
            LanguageManager::SaveConfig();
            MapRenderState::TriggerMinimapToast(MapRenderState::bigMapFollowPlayer ?
                LanguageManager::GetText("TOAST_BIGMAP_FOLLOW_ON") :
                LanguageManager::GetText("TOAST_BIGMAP_FOLLOW_OFF"));
        }

        static float rcWorldX = 0.0f;
        static float rcWorldZ = 0.0f;
        static int   rcWorldY = 64;
        static bool  rcIsExplored = false;

        if (ImGui::IsMouseClicked(ImGuiMouseButton_Right) && !MapRenderState::showExportPNGScreen && !MapRenderState::bigMapHideUI && !triggerWpMenu && !triggerDeathMenu && !triggerEntityMenu) {
            rcWorldX = hoverWx;
            rcWorldZ = hoverWz;
            g_bigMapHoverChunkX = (int)std::floor(rcWorldX / 16.0f);
            g_bigMapHoverChunkZ = (int)std::floor(rcWorldZ / 16.0f);
            int bx = (int)std::floor(rcWorldX);
            int bz = (int)std::floor(rcWorldZ);

            // [地表直达] 全屏大地图添加地标/传送时，获取真正的底层地形表面高度
            // 在右键点击瞬间仅计算一次，避免每帧重复计算与跨线程冲突
            int by = 320; 
            rcIsExplored = false;

            if (viewDim == 1) {
                // [下界环境] 下界拥有顶层基岩，绝不使用 SafeGetSurfaceY（会命中 Y=127/128 基岩顶层）
                // 渲染线程严禁遍历非线程安全的 BlockSource 列进行深层方块查询（会导致跨线程竞争及堆损坏 0xC0000374）
                // 探测优先级：大地图缓存洞穴高度 [33, 100] > 默认安全中层 64
                int16_t cachedY = MapCacheManager::GetCachedSurfaceHeight(bx, bz, true);
                if (cachedY != MapCacheManager::HEIGHT_UNKNOWN && cachedY >= 33 && cachedY <= 100) {
                    by = (int)cachedY + 1;
                    rcIsExplored = true;
                } else {
                    by = 64; // 下界未探索或未知高度显示默认 64
                    rcIsExplored = false;
                }
            } else {
                if (g_clientInstance && (viewDim == currentDim)) {
                    BlockSource* region = g_clientInstance->getRegion();
                    if (region) {
                        short topY = SafeGetSurfaceY(*region, bx, bz);
                        if (topY > -64 && topY < 319) {
                            by = (int)topY; // topY 已经是地表站立高度 (水面空气格/方块上方格)
                            rcIsExplored = true;
                        }
                    }
                }
                // 实时未命中 → 查询缓存高度图（可识别已扫描但已卸载的区域）
                if (!rcIsExplored) {
                    int16_t cachedY = MapCacheManager::GetCachedSurfaceHeight(bx, bz, isCave);
                    if (cachedY != MapCacheManager::HEIGHT_UNKNOWN && cachedY > -64 && cachedY < 319) {
                        by = (int)cachedY;
                        rcIsExplored = true;
                    }
                }
                // 水域安全强化：主世界水体在未加载或历史旧缓存时，确保高度为水面高度 (>=63)
                if (rcIsExplored && viewDim == 0 && MapCacheManager::IsCachedWater(bx, bz, isCave)) {
                    if (by < 63) by = 63;
                }
                if (by >= 320 || by < -64) {
                    by = 64;
                    rcIsExplored = false;
                }
            }
            rcWorldY = by;
            ImGui::OpenPopup("BigMapContextMenu");
        }

        ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0.12f, 0.12f, 0.12f, 0.95f));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.6f, 0.6f, 0.6f, 1.0f));
        if (ImGui::BeginPopup("BigMapContextMenu")) {
            int bx = (int)std::floor(rcWorldX);
            int bz = (int)std::floor(rcWorldZ);
            int by = rcWorldY;

            ImVec2 titleSize = ImGui::CalcTextSize(LanguageManager::GetText("CONTEXT_TITLE"));
            ImGui::SetCursorPosX((ImGui::GetWindowWidth() - titleSize.x) * 0.5f);
            ImGui::Text("%s", LanguageManager::GetText("CONTEXT_TITLE"));
            ImGui::Separator();

            char chunkBuf[64]; snprintf(chunkBuf, sizeof(chunkBuf), LanguageManager::GetText("CHUNK_POS"), bx >> 4, bz >> 4);
            ImGui::SetCursorPosX((ImGui::GetWindowWidth() - ImGui::CalcTextSize(chunkBuf).x) * 0.5f);
            ImGui::TextDisabled("%s", chunkBuf);

            char blockBuf[64]; snprintf(blockBuf, sizeof(blockBuf), LanguageManager::GetText("BLOCK_POS"), bx, by, bz);
            ImGui::SetCursorPosX((ImGui::GetWindowWidth() - ImGui::CalcTextSize(blockBuf).x) * 0.5f);
            ImGui::TextDisabled("%s", blockBuf);
            ImGui::Separator();

            if (ImGui::Selectable(LanguageManager::GetText("COPY_COORDS"))) {
                char buf[128]; snprintf(buf, sizeof(buf), "%d %d %d", bx, by, bz);
                ImGui::SetClipboardText(buf);
            }

            if (ImGui::Selectable(LanguageManager::GetText("SHARE_LOCATION_CHAT"))) {
                if (g_localPlayer) {
                    char msg[256];
                    const char* dName = DimensionText(viewDim);
                    const char* fmt = LanguageManager::GetText("CHAT_SHARE_LOCATION");
                    std::snprintf(msg, sizeof(msg), fmt, bx, by, bz, dName);
                    std::string cmd = "say " + std::string(msg);
                    SendServerCommand(*g_localPlayer, cmd);
                }
            }
            
            ImGui::Separator();
            
            if (viewDim == 1 && MapRenderState::preferOverworldWaypoints) {
                if (ImGui::Selectable(LanguageManager::GetText("CREATE_OVERWORLD_WAYPOINT"))) {
                    MapRenderState::addWaypointX = bx * 8;
                    MapRenderState::addWaypointY = (by >= 33 && by <= 100) ? by : 64;
                    MapRenderState::addWaypointZ = bz * 8;
                    MapRenderState::addWaypointDim = 0;
                    MapRenderState::addWaypointIsCave = 0;
                    MapRenderState::triggerAddWaypoint = true;
                    MapRenderState::addWaypointFromBigMap = true;
                    MapRenderState::showWaypointUI = true;
                }
                if (ImGui::Selectable(LanguageManager::GetText("CREATE_NETHER_WAYPOINT"))) {
                    MapRenderState::addWaypointX = bx;
                    MapRenderState::addWaypointY = (by >= 33 && by <= 100) ? by : 64;
                    MapRenderState::addWaypointZ = bz;
                    MapRenderState::addWaypointDim = 1;
                    MapRenderState::addWaypointIsCave = -1;
                    MapRenderState::triggerAddWaypoint = true;
                    MapRenderState::addWaypointFromBigMap = true;
                    MapRenderState::showWaypointUI = true;
                }
            } else {
                if (ImGui::Selectable(LanguageManager::GetText("CREATE_WAYPOINT"))) {
                    MapRenderState::addWaypointX = bx;
                    MapRenderState::addWaypointY = (viewDim == 1) ? ((by >= 33 && by <= 100) ? by : 64) : by;
                    MapRenderState::addWaypointZ = bz;
                    MapRenderState::addWaypointDim = viewDim;
                    MapRenderState::addWaypointIsCave = (viewDim == 0) ? (isCave ? 1 : 0) : -1;
                    MapRenderState::triggerAddWaypoint = true;
                    MapRenderState::addWaypointFromBigMap = true;
                    MapRenderState::showWaypointUI = true;
                }
            }

            int8_t tempCave = (viewDim == 0) ? (isCave ? 1 : 0) : -1;
            if (WaypointManager::HasTemporaryWaypoint()) {
                if (ImGui::Selectable(LanguageManager::GetText("SET_TEMP_WAYPOINT"))) {
                    int tempY = (viewDim == 1) ? ((by >= 33 && by <= 100) ? by : 64) : by;
                    WaypointManager::SetTemporaryWaypoint(bx, tempY, bz, viewDim, tempCave);
                }
                if (ImGui::Selectable(LanguageManager::GetText("CLEAR_TEMP_WAYPOINT"))) {
                    WaypointManager::ClearTemporaryWaypoint();
                }
            } else {
                if (ImGui::Selectable(LanguageManager::GetText("SET_TEMP_WAYPOINT"))) {
                    int tempY = (viewDim == 1) ? ((by >= 33 && by <= 100) ? by : 64) : by;
                    WaypointManager::SetTemporaryWaypoint(bx, tempY, bz, viewDim, tempCave);
                }
            }

            {
                size_t delCount = WaypointManager::GetDeletedWaypointCount();
                if (delCount > 0) {
                    std::string lastDelName = WaypointManager::GetLastDeletedWaypointName();
                    char restoreBuf[192];
                    std::snprintf(restoreBuf, sizeof(restoreBuf), LanguageManager::GetText("RESTORE_WP_FMT"), lastDelName.c_str(), (int)delCount);
                    if (ImGui::Selectable(restoreBuf)) {
                        WaypointManager::RestoreLastDeletedWaypoint();
                    }
                }
            }

            if (ImGui::Selectable(LanguageManager::GetText("TELEPORT_HERE"))) {
                std::string activeMap = MultiworldManager::GetActiveMapId();
                std::string loadedMap = MapCacheManager::GetCurrentLoadedMapId();
                if (!MultiworldManager::AreMapsConnected(activeMap, loadedMap)) {
                    MapRenderState::showTeleportNotConnectedWarning = true;
                } else {
                    MapRenderState::tpTargetX = (float)bx + 0.5f;
                    // 黑色未探索区域或下界环境强制设为 -999.0f，必须触发两阶段安全探测：
                    // 下界未探索: 先传送到 Y=128 (基岩顶层之上)，再范围探测开阔洞穴安全落脚点 (x, z 可变化)
                    // 主世界未探索: 先传送到 Y=320 (高空之上)，再向下探测地表安全落脚点
                    if (!rcIsExplored || viewDim == 1) {
                        MapRenderState::tpTargetY = -999.0f;
                    } else {
                        MapRenderState::tpTargetY = (by > -64 && by < 319) ? ((float)by + 1.5f) : -999.0f;
                    }
                    MapRenderState::tpTargetZ = (float)bz + 0.5f;
                    MapRenderState::tpTargetDim = viewDim;
                    MapRenderState::triggerTeleport.store(true);
                    if (MapRenderState::closeBigMapAfterTeleport) {
                        MapRenderState::showBigMap = false;
                    }
                }
                ImGui::CloseCurrentPopup();
            }
            
            ImGui::Separator();
            
            if (ImGui::Selectable(LanguageManager::GetText("OPEN_WP_MENU"))) {
                MapRenderState::showWaypointUI = true;
            }

            if (MapRenderState::hasExportSelection) {
                if (ImGui::Selectable(LanguageManager::GetText("EXPORT_SELECTED_PNG"))) {
                    MapRenderState::exportForceFullMap = false;
                    LanguageManager::SaveConfig();
                    MapCacheManager::InvalidateExportPreview();
                    MapRenderState::OpenExportPNGScreen();
                }
                if (ImGui::Selectable(LanguageManager::GetText("CLEAR_EXPORT_SELECTION"))) {
                    MapRenderState::hasExportSelection = false;
                }
                ImGui::Separator();
            } else {
                if (ImGui::Selectable(LanguageManager::GetText("EXPORT_MAP_PNG"))) {
                    MapRenderState::OpenExportPNGScreen();
                    MapCacheManager::InvalidateExportPreview();
                }
            }

            if (ImGui::Selectable(LanguageManager::GetText("BIGMAP_SETTINGS"))) {
                MapRenderState::OpenUnifiedSettings(MapRenderState::SettingsTab::BigMap);
            }

            // [无规则区块历史高亮管理与设置]
            int cxClick = bx >> 4;
            int czClick = bz >> 4;
            if (AnarchyManager::HasHighlight(cxClick, czClick, viewDim)) {
                std::string hlDesc = AnarchyManager::GetHighlightDescription(cxClick, czClick, viewDim);
                ImGui::Separator();
                ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.2f, 1.0f), "[XP] %s", hlDesc.c_str());
                if (ImGui::Selectable(LanguageManager::GetText("ANARCHY_DELETE_HIGHLIGHT_HERE"))) {
                    AnarchyManager::DeleteHighlightAt(cxClick, czClick, viewDim);
                }
            }

            if (ImGui::Selectable(LanguageManager::GetText("ANARCHY_SETTINGS_TITLE"))) {
                MapRenderState::OpenUnifiedSettings(MapRenderState::SettingsTab::Anarchy);
            }

            ImGui::EndPopup();
        }
        ImGui::PopStyleColor(2);

        if (triggerWpMenu) {
            ImGui::OpenPopup("WaypointContextMenu");
            triggerWpMenu = false;
        }

        static std::string bigMapEditId = "";
        static bool bigMapTriggerEdit = false;

        ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0.12f, 0.12f, 0.12f, 0.95f));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.6f, 0.6f, 0.6f, 1.0f));
        if (ImGui::BeginPopup("WaypointContextMenu")) {
            Waypoint targetWp;
            bool found = false;
            {
                std::lock_guard<std::mutex> lock(WaypointManager::g_wpMutex);
                for(auto& w : WaypointManager::g_waypoints) {
                    if(w.id == selectedWpId) {
                        targetWp = w;
                        found = true;
                        break;
                    }
                }
            }

            if (found) {
                // 标题栏: 黑色背景 + 白色标题文字
                ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.0f, 0.0f, 0.0f, 1.0f));
                ImGui::BeginChild("##wp_title", ImVec2(0, ImGui::GetTextLineHeightWithSpacing() + 6), false, ImGuiWindowFlags_NoScrollbar);
                const char* titleText = targetWp.name.empty() ? LanguageManager::GetText("WAYPOINT") : targetWp.name.c_str();
                ImVec2 titleSize = ImGui::CalcTextSize(titleText);
                ImGui::SetCursorPosX((ImGui::GetWindowWidth() - titleSize.x) * 0.5f);
                ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3);
                ImGui::TextColored(ImVec4(1, 1, 1, 1), "%s", titleText);
                ImGui::EndChild();
                ImGui::PopStyleColor();

                ImGui::Spacing();

                // 坐标
                char coordBuf[64]; snprintf(coordBuf, sizeof(coordBuf), "X: %d, Y: %d, Z: %d", targetWp.x, targetWp.y, targetWp.z);
                ImGui::SetCursorPosX((ImGui::GetWindowWidth() - ImGui::CalcTextSize(coordBuf).x) * 0.5f);
                ImGui::TextDisabled("%s", coordBuf);
                ImGui::Separator();

                // 编辑路径点
                if (ImGui::Selectable(LanguageManager::GetText("EDIT_WP"))) {
                    bigMapEditId = selectedWpId;
                    bigMapTriggerEdit = true;
                }

                // 启用/禁用路径点 (右键直接切换启用状态)
                const char* toggleWpText = targetWp.enabled ? LanguageManager::GetText("DISABLE_WP") : LanguageManager::GetText("ENABLE_WP");
                if (ImGui::Selectable(toggleWpText)) {
                    WaypointManager::ToggleWaypoint(selectedWpId);
                }

                // 复制坐标
                if (ImGui::Selectable(LanguageManager::GetText("COPY_COORDS"))) {
                    char buf[128]; snprintf(buf, sizeof(buf), "%d %d %d", targetWp.x, targetWp.y, targetWp.z);
                    ImGui::SetClipboardText(buf);
                }

                // 传送到路径点
                if (ImGui::Selectable(LanguageManager::GetText("TELEPORT_WP"))) {
                    std::string activeMap = MultiworldManager::GetActiveMapId();
                    std::string targetMap = MapCacheManager::GetCurrentLoadedMapId();
                    if (!MultiworldManager::AreMapsConnected(activeMap, targetMap)) {
                        MapRenderState::showTeleportNotConnectedWarning = true;
                    } else {
                        MapRenderState::tpTargetX = (float)targetWp.x + 0.5f;
                        MapRenderState::tpTargetY = (float)targetWp.y;
                        MapRenderState::tpTargetZ = (float)targetWp.z + 0.5f;
                        MapRenderState::tpTargetDim = targetWp.dimId;
                        MapRenderState::triggerTeleport.store(true);
                        if (MapRenderState::closeBigMapAfterTeleport) {
                            MapRenderState::showBigMap = false;
                        }
                    }
                    ImGui::CloseCurrentPopup();
                }

                // 在聊天栏分享
                if (ImGui::Selectable(LanguageManager::GetText("SHARE_WP"))) {
                    ShareWaypointInChat(targetWp);
                }

                // 恢复已删除路径点
                {
                    size_t delCount = WaypointManager::GetDeletedWaypointCount();
                    if (delCount > 0) {
                        std::string lastDelName = WaypointManager::GetLastDeletedWaypointName();
                        char restoreBuf[192];
                        std::snprintf(restoreBuf, sizeof(restoreBuf), LanguageManager::GetText("RESTORE_WP_FMT"), lastDelName.c_str(), (int)delCount);
                        if (ImGui::Selectable(restoreBuf)) {
                            WaypointManager::RestoreLastDeletedWaypoint();
                        }
                    }
                }

                ImGui::Separator();

                // 删除路径点
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.9f, 0.3f, 0.3f, 1.0f));
                if (ImGui::Selectable(LanguageManager::GetText("CONFIRM_DELETE"))) {
                    WaypointManager::RemoveWaypoint(selectedWpId);
                }
                ImGui::PopStyleColor();
            } else {
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
        ImGui::PopStyleColor(2);

        // ==========================================
        // 死亡点右键/点击交互菜单 (DeathPointContextMenu)
        // ==========================================
        if (triggerDeathMenu) {
            ImGui::OpenPopup("DeathPointContextMenu");
            triggerDeathMenu = false;
        }

        ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0.12f, 0.12f, 0.12f, 0.95f));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.7f, 0.25f, 0.25f, 1.0f));
        if (ImGui::BeginPopup("DeathPointContextMenu")) {
            DeathPoint targetDp;
            bool found = false;
            {
                std::lock_guard<std::mutex> lock(DeathPointManager::g_deathMutex);
                for (const auto& dp : DeathPointManager::g_deathPoints) {
                    if (dp.id == selectedDeathPointId) {
                        targetDp = dp;
                        found = true;
                        break;
                    }
                }
            }

            if (found) {
                // 标题栏: 警示深红底色 + 鲜红标题
                ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.22f, 0.04f, 0.04f, 1.0f));
                ImGui::BeginChild("##dp_title", ImVec2(0, ImGui::GetTextLineHeightWithSpacing() + 6), false, ImGuiWindowFlags_NoScrollbar);
                char titleText[128];
                snprintf(titleText, sizeof(titleText), "%s (%s)",
                         LanguageManager::GetText("DEATH_POINT_WP_PREFIX"),
                         DimensionText(targetDp.dimensionId));
                ImVec2 titleSize = ImGui::CalcTextSize(titleText);
                ImGui::SetCursorPosX((ImGui::GetWindowWidth() - titleSize.x) * 0.5f);
                ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3);
                ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "%s", titleText);
                ImGui::EndChild();
                ImGui::PopStyleColor();

                ImGui::Spacing();

                // 坐标
                char coordBuf[64];
                snprintf(coordBuf, sizeof(coordBuf), "X: %d, Y: %d, Z: %d", targetDp.x, targetDp.y, targetDp.z);
                ImGui::SetCursorPosX((ImGui::GetWindowWidth() - ImGui::CalcTextSize(coordBuf).x) * 0.5f);
                ImGui::TextDisabled("%s", coordBuf);

                // 死亡时间
                std::string timeStr = FormatDeathTime(targetDp.timestamp);
                ImGui::SetCursorPosX((ImGui::GetWindowWidth() - ImGui::CalcTextSize(timeStr.c_str()).x) * 0.5f);
                ImGui::TextDisabled("%s", timeStr.c_str());

                ImGui::Separator();

                // 1. 传送到死亡点 (支持跨维度传送)
                if (ImGui::Selectable(LanguageManager::GetText("DEATH_POINT_TELEPORT"))) {
                    MapRenderState::tpTargetX = (float)targetDp.x + 0.5f;
                    MapRenderState::tpTargetY = (float)targetDp.y;
                    MapRenderState::tpTargetZ = (float)targetDp.z + 0.5f;
                    MapRenderState::tpTargetDim = targetDp.dimensionId;
                    MapRenderState::triggerTeleport.store(true);
                    if (MapRenderState::closeBigMapAfterTeleport) {
                        MapRenderState::showBigMap = false;
                    }
                    ImGui::CloseCurrentPopup();
                }

                // 2. 转为路径点 (保存至普通路径点列表；对应路径点删除后可再次转换)
                bool isConverted = IsDeathPointConverted(targetDp);
                if (isConverted) ImGui::BeginDisabled();
                const char* wpItemLabel = isConverted ? LanguageManager::GetText("DEATH_POINT_ALREADY_CONVERTED") : LanguageManager::GetText("DEATH_POINT_CREATE_WP");
                if (ImGui::Selectable(wpItemLabel)) {
                    if (!isConverted) {
                        std::string wpName = std::string(LanguageManager::GetText("DEATH_POINT_WP_PREFIX")) + " " + FormatDeathTime(targetDp.timestamp);
                        std::string newWaypointId = WaypointManager::AddWaypoint(wpName, targetDp.x, targetDp.y, targetDp.z, 0.95f, 0.25f, 0.25f, targetDp.dimensionId);
                        WaypointManager::SaveWaypoints();
                        DeathPointManager::SetConverted(targetDp.id, true, newWaypointId);
                    }
                }
                if (isConverted) ImGui::EndDisabled();

                // 3. 复制坐标
                if (ImGui::Selectable(LanguageManager::GetText("COPY_COORDS"))) {
                    char buf[128];
                    snprintf(buf, sizeof(buf), "%d %d %d", targetDp.x, targetDp.y, targetDp.z);
                    ImGui::SetClipboardText(buf);
                }

                // 4. 在聊天栏分享
                if (ImGui::Selectable(LanguageManager::GetText("SHARE_WP"))) {
                    if (g_localPlayer) {
                        char msg[256];
                        const char* fmt = LanguageManager::GetText("CHAT_SHARE_DEATHPOINT");
                        std::snprintf(msg, sizeof(msg), fmt,
                                      targetDp.x, targetDp.y, targetDp.z,
                                      DimensionText(targetDp.dimensionId));
                        std::string cmd = "say " + std::string(msg);
                        SendServerCommand(*g_localPlayer, cmd);
                    }
                }

                // 5. 打开死亡记录
                if (ImGui::Selectable(LanguageManager::GetText("OPEN_DEATH_MANAGER"))) {
                    MapRenderState::showDeathPointUI = true;
                }

                ImGui::Separator();

                // 6. 删除死亡点
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.9f, 0.3f, 0.3f, 1.0f));
                if (ImGui::Selectable(LanguageManager::GetText("DEATH_POINT_DELETE"))) {
                    DeathPointManager::RemoveDeathPoint(selectedDeathPointId);
                }
                ImGui::PopStyleColor();
            } else {
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
        ImGui::PopStyleColor(2);

        // ==========================================
        // 实体右键/点击交互菜单 (EntityContextMenu)
        // ==========================================
        if (triggerEntityMenu) {
            ImGui::OpenPopup("EntityContextMenu");
            triggerEntityMenu = false;
        }

        ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0.12f, 0.12f, 0.12f, 0.95f));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.4f, 0.75f, 0.95f, 1.0f));
        if (ImGui::BeginPopup("EntityContextMenu")) {
            std::string displayName;
            const char* catTag = "";
            if (selectedEntity.type == 0) {
                catTag = LanguageManager::GetText("RADAR_CAT_PLAYER");
                displayName = !selectedEntity.nameTag.empty() ? selectedEntity.nameTag : LanguageManager::GetText("RADAR_CAT_PLAYER");
            } else if (selectedEntity.type == 1) {
                catTag = LanguageManager::GetText("RADAR_CAT_HOSTILE");
                displayName = LanguageManager::GetEntityDisplayName(selectedEntity.typeName, selectedEntity.nameTag);
            } else if (selectedEntity.type == 2) {
                catTag = LanguageManager::GetText("RADAR_CAT_FRIENDLY");
                displayName = LanguageManager::GetEntityDisplayName(selectedEntity.typeName, selectedEntity.nameTag);
            } else {
                catTag = LanguageManager::GetText("RADAR_CAT_ITEM");
                displayName = LanguageManager::GetEntityDisplayName(selectedEntity.typeName, selectedEntity.nameTag);
            }

            ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.0f, 0.0f, 0.0f, 1.0f));
            ImGui::BeginChild("##ent_title", ImVec2(0, ImGui::GetTextLineHeightWithSpacing() + 6), false, ImGuiWindowFlags_NoScrollbar);
            char titleBuf[256];
            snprintf(titleBuf, sizeof(titleBuf), "[%s] %s", catTag, displayName.c_str());
            ImVec2 titleSize = ImGui::CalcTextSize(titleBuf);
            ImGui::SetCursorPosX((ImGui::GetWindowWidth() - titleSize.x) * 0.5f);
            ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3);
            ImGui::TextColored(ImVec4(0.4f, 0.85f, 1.0f, 1.0f), "%s", titleBuf);
            ImGui::EndChild();
            ImGui::PopStyleColor();

            ImGui::Spacing();
            char coordBuf[64];
            snprintf(coordBuf, sizeof(coordBuf), "X: %.1f, Y: %.1f, Z: %.1f", selectedEntity.x, selectedEntity.y, selectedEntity.z);
            ImGui::SetCursorPosX((ImGui::GetWindowWidth() - ImGui::CalcTextSize(coordBuf).x) * 0.5f);
            ImGui::TextDisabled("%s", coordBuf);
            ImGui::Separator();

            // 1. 传送到该玩家 / 实体
            const char* tpText = (selectedEntity.type == 0) ? LanguageManager::GetText("TELEPORT_TO_PLAYER") : LanguageManager::GetText("TELEPORT_TO_ENTITY");
            if (!MapRenderState::allowMapTeleport) ImGui::BeginDisabled();
            if (ImGui::Selectable(tpText)) {
                if (selectedEntity.type == 0 && !selectedEntity.nameTag.empty() && g_localPlayer) {
                    std::string cmd = MapRenderState::FormatPlayerTeleportCommand(selectedEntity.nameTag);
                    SendServerCommand(*g_localPlayer, cmd);
                } else {
                    MapRenderState::tpTargetX = selectedEntity.x;
                    MapRenderState::tpTargetY = selectedEntity.y + 0.2f;
                    MapRenderState::tpTargetZ = selectedEntity.z;
                    MapRenderState::tpTargetDim = viewDim;
                    MapRenderState::triggerTeleport.store(true);
                }
                if (MapRenderState::closeBigMapAfterTeleport) {
                    MapRenderState::showBigMap = false;
                }
                ImGui::CloseCurrentPopup();
            }
            if (!MapRenderState::allowMapTeleport) ImGui::EndDisabled();

            // 2. 在聊天栏中分享位置
            if (ImGui::Selectable(LanguageManager::GetText("SHARE_LOCATION_CHAT"))) {
                if (g_localPlayer) {
                    char msg[256];
                    const char* dName = DimensionText(viewDim);
                    const char* fmt = LanguageManager::GetText("SHARE_PLAYER_LOCATION");
                    const char* targetName = (selectedEntity.type == 0 && !selectedEntity.nameTag.empty()) 
                        ? selectedEntity.nameTag.c_str() 
                        : displayName.c_str();
                    std::snprintf(msg, sizeof(msg), fmt,
                                  targetName,
                                  (int)std::floor(selectedEntity.x),
                                  (int)std::floor(selectedEntity.y),
                                  (int)std::floor(selectedEntity.z),
                                  dName);
                    std::string cmd = "say " + std::string(msg);
                    SendServerCommand(*g_localPlayer, cmd);
                }
            }

            // 3. 在此处创建路径点
            if (viewDim == 1 && MapRenderState::preferOverworldWaypoints) {
                if (ImGui::Selectable(LanguageManager::GetText("CREATE_OVERWORLD_WAYPOINT"))) {
                    MapRenderState::addWaypointX = (int)std::floor(selectedEntity.x) * 8;
                    MapRenderState::addWaypointY = (int)std::floor(selectedEntity.y);
                    MapRenderState::addWaypointZ = (int)std::floor(selectedEntity.z) * 8;
                    MapRenderState::addWaypointDim = 0;
                    MapRenderState::addWaypointIsCave = 0;
                    MapRenderState::triggerAddWaypoint = true;
                    MapRenderState::addWaypointFromBigMap = true;
                    MapRenderState::showWaypointUI = true;
                }
                if (ImGui::Selectable(LanguageManager::GetText("CREATE_NETHER_WAYPOINT"))) {
                    MapRenderState::addWaypointX = (int)std::floor(selectedEntity.x);
                    MapRenderState::addWaypointY = (int)std::floor(selectedEntity.y);
                    MapRenderState::addWaypointZ = (int)std::floor(selectedEntity.z);
                    MapRenderState::addWaypointDim = 1;
                    MapRenderState::addWaypointIsCave = -1;
                    MapRenderState::triggerAddWaypoint = true;
                    MapRenderState::addWaypointFromBigMap = true;
                    MapRenderState::showWaypointUI = true;
                }
            } else {
                if (ImGui::Selectable(LanguageManager::GetText("CREATE_WAYPOINT"))) {
                    MapRenderState::addWaypointX = (int)std::floor(selectedEntity.x);
                    MapRenderState::addWaypointY = (int)std::floor(selectedEntity.y);
                    MapRenderState::addWaypointZ = (int)std::floor(selectedEntity.z);
                    MapRenderState::addWaypointDim = viewDim;
                    MapRenderState::addWaypointIsCave = (viewDim == 0) ? (isCave ? 1 : 0) : -1;
                    MapRenderState::triggerAddWaypoint = true;
                    MapRenderState::addWaypointFromBigMap = true;
                    MapRenderState::showWaypointUI = true;
                }
            }

            // 4. 复制坐标
            if (ImGui::Selectable(LanguageManager::GetText("COPY_COORDS"))) {
                char buf[128];
                snprintf(buf, sizeof(buf), "%d %d %d", (int)std::floor(selectedEntity.x), (int)std::floor(selectedEntity.y), (int)std::floor(selectedEntity.z));
                ImGui::SetClipboardText(buf);
            }

            ImGui::EndPopup();
        }
        ImGui::PopStyleColor(2);

        // 调用大地图右键地标重命名弹窗模块
        RenderEditModal((std::string(LanguageManager::GetText("EDIT_WP_TITLE")) + "##ModalBigMapEdit").c_str(), bigMapEditId, bigMapTriggerEdit);

        // ==========================================
        // [大地图缩放按钮 + 与 -] 合并归一，浮动于右下角
        // 融合最大放大 50.0x 与超远缩小 0.01x 优势，支持按住连击与屏幕中心平滑锚定缩放
        // ==========================================
        if (MapRenderState::showZoomButtons && !MapRenderState::showExportPNGScreen && !MapRenderState::bigMapHideUI) {
            float zBtnSz = 32.0f * curScale;
            float zoomBarX = io.DisplaySize.x - 20.0f * curScale - zBtnSz;
            float zoomBarY = io.DisplaySize.y - 20.0f * curScale - (zBtnSz * 2.0f + 6.0f * curScale);

            ImGui::SetCursorPos(ImVec2(zoomBarX, zoomBarY));
            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 5.0f * curScale);
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, 6.0f * curScale));
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.12f, 0.12f, 0.15f, 0.85f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.25f, 0.25f, 0.30f, 0.95f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.35f, 0.35f, 0.40f, 1.0f));

            ImGui::BeginGroup();

            // 1. 放大按钮 + ；支持最大放大至 50.0f
            float minZoom = MapRenderState::GetBigMapMinZoom();
            float maxZoom = MapRenderState::GetBigMapMaxZoom();
            bool canZoomIn = (MapRenderState::bigMapZoom < maxZoom);
            if (!canZoomIn) ImGui::BeginDisabled();
            ImGui::PushButtonRepeat(true);
            bool clickZoomIn = ImGui::Button("##BigMapZoomInMerged", ImVec2(zBtnSz, zBtnSz));
            if (ImGui::IsItemActive()) s_isDraggingMap = false;
            ImGui::PopButtonRepeat();
            if (!canZoomIn) ImGui::EndDisabled();

            // 绘制矢量加号 + 图标与边框
            {
                ImVec2 bMin = ImGui::GetItemRectMin();
                ImVec2 bMax = ImGui::GetItemRectMax();
                ImVec2 ctr((bMin.x + bMax.x) * 0.5f, (bMin.y + bMax.y) * 0.5f);
                float arm = 6.0f * curScale;
                bool isHov = ImGui::IsItemHovered();
                ImU32 iconCol = canZoomIn ? (isHov ? IM_COL32(255, 255, 255, 255) : IM_COL32(220, 220, 225, 230)) : IM_COL32(120, 120, 125, 120);
                ImU32 borderCol = canZoomIn ? (isHov ? IM_COL32(255, 255, 255, 60) : IM_COL32(255, 255, 255, 30)) : IM_COL32(255, 255, 255, 15);
                draw_list->AddRect(bMin, bMax, borderCol, 5.0f * curScale, 0, 1.0f);
                draw_list->AddLine(ImVec2(ctr.x - arm, ctr.y), ImVec2(ctr.x + arm, ctr.y), iconCol, 2.0f * curScale);
                draw_list->AddLine(ImVec2(ctr.x, ctr.y - arm), ImVec2(ctr.x, ctr.y + arm), iconCol, 2.0f * curScale);
            }
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
                ImGui::SetTooltip("%s", LanguageManager::GetText("BIGMAP_ZOOM_IN"));
            }

            // 2. 缩小按钮 -
            bool canZoomOut = (MapRenderState::bigMapZoom > minZoom);
            if (!canZoomOut) ImGui::BeginDisabled();
            ImGui::PushButtonRepeat(true);
            bool clickZoomOut = ImGui::Button("##BigMapZoomOutMerged", ImVec2(zBtnSz, zBtnSz));
            if (ImGui::IsItemActive()) s_isDraggingMap = false;
            ImGui::PopButtonRepeat();
            if (!canZoomOut) ImGui::EndDisabled();

            // 绘制矢量减号 - 图标与边框
            {
                ImVec2 bMin = ImGui::GetItemRectMin();
                ImVec2 bMax = ImGui::GetItemRectMax();
                ImVec2 ctr((bMin.x + bMax.x) * 0.5f, (bMin.y + bMax.y) * 0.5f);
                float arm = 6.0f * curScale;
                bool isHov = ImGui::IsItemHovered();
                ImU32 iconCol = canZoomOut ? (isHov ? IM_COL32(255, 255, 255, 255) : IM_COL32(220, 220, 225, 230)) : IM_COL32(120, 120, 125, 120);
                ImU32 borderCol = canZoomOut ? (isHov ? IM_COL32(255, 255, 255, 60) : IM_COL32(255, 255, 255, 30)) : IM_COL32(255, 255, 255, 15);
                draw_list->AddRect(bMin, bMax, borderCol, 5.0f * curScale, 0, 1.0f);
                draw_list->AddLine(ImVec2(ctr.x - arm, ctr.y), ImVec2(ctr.x + arm, ctr.y), iconCol, 2.0f * curScale);
            }
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
                ImGui::SetTooltip("%s", LanguageManager::GetText("BIGMAP_ZOOM_OUT"));
            }

            ImGui::EndGroup();
            ImGui::PopStyleColor(3);
            ImGui::PopStyleVar(2);

            // 执行平滑无漂移以屏幕中心为锚点的缩放 (范围 0.01f ~ 50.0f)
            if (clickZoomIn && canZoomIn) {
                s_lastZoomTime = std::chrono::steady_clock::now();
                float oldZoom = MapRenderState::bigMapZoom;
                float zoomFactor = io.KeyCtrl ? 1.40f : 1.20f;
                float newZoom = oldZoom * zoomFactor;
                if (newZoom > maxZoom) newZoom = maxZoom;
                if (newZoom != oldZoom) {
                    float k = newZoom / oldZoom;
                    MapRenderState::bigMapZoom = newZoom;
                    MapRenderState::bigMapOffsetX *= k;
                    MapRenderState::bigMapOffsetZ *= k;
                }
                s_isDraggingMap = false;
            }
            if (clickZoomOut && canZoomOut) {
                s_lastZoomTime = std::chrono::steady_clock::now();
                float oldZoom = MapRenderState::bigMapZoom;
                float zoomFactor = io.KeyCtrl ? 1.40f : 1.20f;
                float newZoom = oldZoom / zoomFactor;
                if (newZoom < minZoom) newZoom = minZoom;
                if (newZoom != oldZoom) {
                    float k = newZoom / oldZoom;
                    MapRenderState::bigMapZoom = newZoom;
                    MapRenderState::bigMapOffsetX *= k;
                    MapRenderState::bigMapOffsetZ *= k;
                }
                s_isDraggingMap = false;
            }
        }

        // 渲染种子地图悬浮控制面板
        if (!MapRenderState::bigMapHideUI) {
            RenderSeedMapPanel();
        }

        // 渲染涂鸦标注悬浮工具栏与图层管理器面板
        if (!MapRenderState::bigMapHideUI) {
            DrawingManager::RenderDrawingToolbar(io.DisplaySize);
        }

        ImGui::End();
        ImGui::PopStyleVar(2);
    }

    // ==========================================
    // [Task 3] 虚拟键码 → 可读名称转换
    // ==========================================
    inline std::string GetVKKeyName(int vk) {
        if (vk >= '0' && vk <= '9') return std::string(1, (char)vk);
        if (vk >= 'A' && vk <= 'Z') return std::string(1, (char)vk);
        switch (vk) {
            case VK_SPACE:   return "Space";
            case VK_RETURN:  return "Enter";
            case VK_TAB:     return "Tab";
            case VK_ESCAPE:  return "Esc";
            case VK_BACK:    return "Backspace";
            case VK_INSERT:  return "Insert";
            case VK_DELETE:  return "Delete";
            case VK_HOME:    return "Home";
            case VK_END:     return "End";
            case VK_PRIOR:   return "Page Up";
            case VK_NEXT:    return "Page Down";
            case VK_LEFT:    return "Left";
            case VK_RIGHT:   return "Right";
            case VK_UP:      return "Up";
            case VK_DOWN:    return "Down";
            case VK_CAPITAL: return "Caps Lock";
            case VK_NUMLOCK: return "Num Lock";
            case VK_SCROLL:  return "Scroll Lock";
            case VK_SHIFT:   return "Shift";
            case VK_CONTROL: return "Ctrl";
            case VK_MENU:    return "Alt";
            case VK_LWIN:    return "Win (L)";
            case VK_RWIN:    return "Win (R)";
            case VK_OEM_3:   return "`";
            case VK_OEM_MINUS: return "-";
            case VK_OEM_PLUS:  return "=";
            case VK_OEM_5:   return "\\";
            case VK_OEM_4:   return "[";
            case VK_OEM_6:   return "]";
            case VK_OEM_1:   return ";";
            case VK_OEM_7:   return "'";
            case VK_OEM_COMMA: return ",";
            case VK_OEM_PERIOD: return ".";
            case VK_OEM_2:   return "/";
            case VK_F1:  return "F1";  case VK_F2:  return "F2";
            case VK_F3:  return "F3";  case VK_F4:  return "F4";
            case VK_F5:  return "F5";  case VK_F6:  return "F6";
            case VK_F7:  return "F7";  case VK_F8:  return "F8";
            case VK_F9:  return "F9";  case VK_F10: return "F10";
            case VK_F11: return "F11"; case VK_F12: return "F12";
            case VK_F13: return "F13"; case VK_F14: return "F14";
            case VK_F15: return "F15"; case VK_F16: return "F16";
            case VK_F17: return "F17"; case VK_F18: return "F18";
            case VK_F19: return "F19"; case VK_F20: return "F20";
            case VK_F21: return "F21"; case VK_F22: return "F22";
            case VK_F23: return "F23"; case VK_F24: return "F24";
            default: {
                char buf[16];
                snprintf(buf, sizeof(buf), "VK 0x%02X", vk);
                return buf;
            }
        }
    }

    // ==========================================
    // [快捷键增强] 格式化热键名称（包含修饰键前缀）
    // ==========================================
    inline std::string GetHotkeyName(const MapRenderState::Hotkey& hk) {
        if (hk.IsEmpty()) return LanguageManager::GetText("HOTKEY_DISABLED");
        std::string result;
        if (hk.modifiers & MapRenderState::Hotkey::HK_MOD_CTRL)  result += "Ctrl + ";
        if (hk.modifiers & MapRenderState::Hotkey::HK_MOD_SHIFT) result += "Shift + ";
        if (hk.modifiers & MapRenderState::Hotkey::HK_MOD_ALT)   result += "Alt + ";
        result += GetVKKeyName(hk.key);
        return result;
    }

    // ==========================================
    // [Task 3] 快捷键设置面板 (查看/重绑/重置所有快捷键，支持多键组合)
    // ==========================================
    inline void RenderHotkeySettingsWindow() {
        // 面板关闭时清除监听状态 (处理 X 按钮关闭的情况)
        if (!MapRenderState::showHotkeySettings) {
            if (MapRenderState::g_listeningHotkey != nullptr) {
                MapRenderState::g_listeningHotkey = nullptr;
            }
            return;
        }

        // === 持久化 UI 状态 (跨帧保持，面板关闭后重置) ===
        // 撤销条目：单级，支持批量变更 (如"全部重置"包含 6 个变更)
        struct UndoChange { MapRenderState::Hotkey* target; MapRenderState::Hotkey prevValue; };
        struct UndoEntry { bool valid = false; std::string label; std::vector<UndoChange> changes; };
        static UndoEntry s_undo;
        // 行闪烁：重置=绿, 清除=红, 撤销=蓝 (从闪烁色插值到正常色)
        struct FlashEntry { MapRenderState::Hotkey* bindPtr; float timeLeft; ImVec4 flashColor; };
        static std::vector<FlashEntry> s_flashes;
        // 底部状态消息 (带淡出效果)
        struct StatusMsg { std::string text; float timeLeft = 0.0f; ImVec4 color; };
        static StatusMsg s_status;

        static constexpr float kFlashDuration  = 1.5f; // 闪烁持续秒数
        static constexpr float kStatusDuration = 3.0f; // 状态消息持续秒数

        // 衰减计时器 (每帧更新)
        float dt = ImGui::GetIO().DeltaTime;
        for (auto& f : s_flashes) f.timeLeft -= dt;
        s_flashes.erase(std::remove_if(s_flashes.begin(), s_flashes.end(),
            [](const FlashEntry& f) { return f.timeLeft <= 0.0f; }), s_flashes.end());
        if (s_status.timeLeft > 0.0f) s_status.timeLeft -= dt;

        float curScale = MapRenderState::globalUIScale;
        if (curScale < 0.1f) curScale = 1.0f;

        ImGui::SetNextWindowSize(ImVec2(660.0f * curScale, 460.0f * curScale), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSizeConstraints(ImVec2(440.0f * curScale, 320.0f * curScale), ImVec2(1200.0f * curScale, 900.0f * curScale));
        ImGui::SetNextWindowPos(ImVec2(ImGui::GetIO().DisplaySize.x / 2 - 330.0f * curScale, ImGui::GetIO().DisplaySize.y / 2 - 230.0f * curScale), ImGuiCond_FirstUseEver);

        ImGuiWindowFlags winFlags = ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings;
        if (ImGui::Begin(LanguageManager::GetText("HOTKEY_SETTINGS_TITLE"), &MapRenderState::showHotkeySettings, winFlags)) {

            // === 辅助函数 ===
            // 添加/刷新某行的闪烁 (绿色=重置, 红色=清除, 蓝色=撤销)
            auto addFlash = [](MapRenderState::Hotkey* bindPtr, ImVec4 color) {
                for (auto& f : s_flashes) {
                    if (f.bindPtr == bindPtr) { f.timeLeft = kFlashDuration; f.flashColor = color; return; }
                }
                s_flashes.push_back({ bindPtr, kFlashDuration, color });
            };
            // 设置底部状态消息
            auto setStatus = [](const char* text, ImVec4 color) {
                s_status.text = text ? text : "";
                s_status.timeLeft = kStatusDuration;
                s_status.color = color;
            };
            // 推入撤销条目 (覆盖上一条，单级撤销)
            auto pushUndo = [](const char* label, std::vector<UndoChange> changes) {
                s_undo.valid = true;
                s_undo.label = label ? label : "";
                s_undo.changes = std::move(changes);
            };
            // 执行撤销：恢复所有变更，蓝色闪烁，清空撤销条目
            auto performUndo = [&]() {
                if (!s_undo.valid) return;
                for (auto& c : s_undo.changes) {
                    if (c.target) {
                        if (c.target == &MapRenderState::g_hotkeys.openBigMap && c.prevValue.IsEmpty()) {
                            c.prevValue = MapRenderState::HotkeyBindings::Defaults().openBigMap;
                        }
                        *c.target = c.prevValue;
                        addFlash(c.target, ImVec4(0.2f, 0.4f, 0.8f, 1.0f)); // 蓝色闪烁
                    }
                }
                setStatus(LanguageManager::GetText("HOTKEY_STATUS_UNDONE"), ImVec4(0.4f, 0.6f, 1.0f, 1.0f));
                s_undo.valid = false;
                MapRenderState::g_listeningHotkey = nullptr;
                LanguageManager::SaveConfig();
            };

            // Ctrl+Z 撤销快捷键 (由 WndProc 设置标志，此处消费)
            if (MapRenderState::g_hotkeyUndoRequested.exchange(false) && s_undo.valid) {
                performUndo();
            }

            if (MapRenderState::g_listeningHotkey == nullptr) {
                ::ChiyanMap::Input::SyncHotkeysFromNative();
            }

            struct HotkeyRowItem {
                const char* langKey;
                MapRenderState::Hotkey* bindPtr;
                MapRenderState::Hotkey defaultHk;
                bool allowClear;
            };

            auto defaults = MapRenderState::HotkeyBindings::Defaults();
            std::vector<HotkeyRowItem> hotkeyList = {
                { "HOTKEY_OPEN_BIGMAP",           &MapRenderState::g_hotkeys.openBigMap,           defaults.openBigMap,           false },
                { "HOTKEY_OPEN_WPMGR",            &MapRenderState::g_hotkeys.openWaypointMgr,      defaults.openWaypointMgr,      true  },
                { "HOTKEY_OPEN_DEATH_MGR",        &MapRenderState::g_hotkeys.openDeathPointMgr,    defaults.openDeathPointMgr,    true  },
                { "HOTKEY_TOGGLE_MINIMAP",        &MapRenderState::g_hotkeys.toggleMinimap,        defaults.toggleMinimap,        true  },
                { "HOTKEY_TOGGLE_SHAPE",          &MapRenderState::g_hotkeys.toggleMinimapShape,   defaults.toggleMinimapShape,   true  },
                { "HOTKEY_TOGGLE_ROTATION",       &MapRenderState::g_hotkeys.toggleMinimapRot,     defaults.toggleMinimapRot,     true  },
                { "HOTKEY_HOLD_ENTITIES",         &MapRenderState::g_hotkeys.holdEntities,         defaults.holdEntities,         true  },
                { "HOTKEY_TOGGLE_SEEDMAP",        &MapRenderState::g_hotkeys.toggleSeedMap,        defaults.toggleSeedMap,        true  },
                { "HOTKEY_ENLARGE_MINIMAP",       &MapRenderState::g_hotkeys.enlargeMinimap,       defaults.enlargeMinimap,       true  },
                { "HOTKEY_CENTER_CAMERA",         &MapRenderState::g_hotkeys.centerCamera,         defaults.centerCamera,         true  },
                { "HOTKEY_SELECT_EXPORT_AREA",    &MapRenderState::g_hotkeys.selectExportArea,     defaults.selectExportArea,     true  },
                { "HOTKEY_TOGGLE_SLIME_CHUNKS",   &MapRenderState::g_hotkeys.toggleSlimeChunks,    defaults.toggleSlimeChunks,    true  },
                { "HOTKEY_TOGGLE_LIGHT_OVERLAY",  &MapRenderState::g_hotkeys.toggleLightOverlay,   defaults.toggleLightOverlay,   true  },
                { "HOTKEY_BIGMAP_ZOOM_IN",        &MapRenderState::g_hotkeys.bigMapZoomIn,         defaults.bigMapZoomIn,         true  },
                { "HOTKEY_BIGMAP_ZOOM_OUT",       &MapRenderState::g_hotkeys.bigMapZoomOut,        defaults.bigMapZoomOut,        true  },
                { "HOTKEY_TOGGLE_BIGMAP_DIM",     &MapRenderState::g_hotkeys.toggleBigMapDimension,defaults.toggleBigMapDimension,true  },
                { "HOTKEY_SWITCH_WAYPOINT_SET",   &MapRenderState::g_hotkeys.switchWaypointSet,    defaults.switchWaypointSet,    true  },
                { "HOTKEY_TOGGLE_HIGHWAYS",       &MapRenderState::g_hotkeys.toggleHighways,       defaults.toggleHighways,       true  },
                { "HOTKEY_TOGGLE_ANARCHY_SETTINGS",&MapRenderState::g_hotkeys.toggleAnarchySettings,defaults.toggleAnarchySettings,true  },
                { "HOTKEY_TOGGLE_DRAWING_MODE",   &MapRenderState::g_hotkeys.toggleDrawingMode,    defaults.toggleDrawingMode,    true  },
                { "HOTKEY_TOGGLE_DOUBLE_ZOOM",    &MapRenderState::g_hotkeys.toggleDoubleMinZoom,  defaults.toggleDoubleMinZoom,  true  },
                { "HOTKEY_TOGGLE_TRANS_BG",       &MapRenderState::g_hotkeys.toggleTransBg,        defaults.toggleTransBg,        true  },
                { "HOTKEY_MINIMAP_ZOOM_IN",       &MapRenderState::g_hotkeys.minimapZoomIn,        defaults.minimapZoomIn,        true  },
                { "HOTKEY_MINIMAP_ZOOM_OUT",      &MapRenderState::g_hotkeys.minimapZoomOut,       defaults.minimapZoomOut,       true  },
                { "HOTKEY_TOGGLE_PREFER_OW_WP",   &MapRenderState::g_hotkeys.togglePreferOwWaypoints, defaults.togglePreferOwWaypoints, true },
                { "HOTKEY_QUICK_CREATE_WAYPOINT", &MapRenderState::g_hotkeys.quickCreateWaypoint,    defaults.quickCreateWaypoint,    true },
                { "HOTKEY_TOGGLE_VIEW_DIST",      &MapRenderState::g_hotkeys.toggleViewDistance,       defaults.toggleViewDistance,       true },
                { "HOTKEY_TOGGLE_SIM_DIST",       &MapRenderState::g_hotkeys.toggleSimulationDistance, defaults.toggleSimulationDistance, true },
                { "HOTKEY_TOGGLE_BIGMAP_UI",      &MapRenderState::g_hotkeys.toggleBigMapUI,          defaults.toggleBigMapUI,          true },
                { "HOTKEY_TOGGLE_FOLLOW_PLAYER",  &MapRenderState::g_hotkeys.toggleFollowPlayer,      defaults.toggleFollowPlayer,      true },
                { "HOTKEY_TOGGLE_3D_WAYPOINTS",   &MapRenderState::g_hotkeys.toggle3DWaypoints,       defaults.toggle3DWaypoints,       true }
            };

            // 快捷键冲突检测 (非空且按键与修饰键完全一致的视为冲突)
            std::unordered_map<MapRenderState::Hotkey*, std::vector<std::string>> conflicts;
            bool anyConflict = false;
            for (size_t i = 0; i < hotkeyList.size(); ++i) {
                if (hotkeyList[i].bindPtr->IsEmpty()) continue;
                for (size_t j = 0; j < hotkeyList.size(); ++j) {
                    if (i == j) continue;
                    if (hotkeyList[j].bindPtr->IsEmpty()) continue;
                    if (*hotkeyList[i].bindPtr == *hotkeyList[j].bindPtr) {
                        conflicts[hotkeyList[i].bindPtr].push_back(LanguageManager::GetText(hotkeyList[j].langKey));
                        anyConflict = true;
                    }
                }
            }

            static char s_hotkeySearch[128] = "";
            bool hasSearch = (s_hotkeySearch[0] != '\0');

            auto matchItem = [&](const HotkeyRowItem& item) -> bool {
                if (!hasSearch) return true;
                const char* actionName = LanguageManager::GetText(item.langKey);
                std::string curKeyName = GetHotkeyName(*item.bindPtr);
                std::string defKeyName = GetHotkeyName(item.defaultHk);
                std::string curRawKey = GetVKKeyName(item.bindPtr->key);
                std::string defRawKey = GetVKKeyName(item.defaultHk.key);

                std::vector<const char*> kw = {
                    actionName,
                    item.langKey,
                    curKeyName.c_str(),
                    defKeyName.c_str(),
                    curRawKey.c_str(),
                    defRawKey.c_str()
                };

                auto addAliases = [&](std::initializer_list<const char*> extra) {
                    for (const char* e : extra) kw.push_back(e);
                };

                std::string_view k(item.langKey);
                if (k == "HOTKEY_OPEN_BIGMAP") addAliases({"bigmap", "map", "地图", "全屏", "大地图", "open"});
                else if (k == "HOTKEY_OPEN_WPMGR") addAliases({"waypoint", "manager", "路径点", "管理器", "标记"});
                else if (k == "HOTKEY_OPEN_DEATH_MGR") addAliases({"death", "deathpoint", "死亡", "记录", "死"});
                else if (k == "HOTKEY_TOGGLE_MINIMAP") addAliases({"minimap", "toggle", "小地图", "开关", "显示"});
                else if (k == "HOTKEY_TOGGLE_SHAPE") addAliases({"shape", "square", "circle", "形状", "圆形", "方形"});
                else if (k == "HOTKEY_TOGGLE_ROTATION") addAliases({"rotation", "rotate", "旋转", "视角"});
                else if (k == "HOTKEY_HOLD_ENTITIES") addAliases({"entity", "head", "icon", "实体", "头像", "生物", "雷达"});
                else if (k == "HOTKEY_TOGGLE_SEEDMAP") addAliases({"seed", "seedmap", "种子", "群系", "结构"});
                else if (k == "HOTKEY_ENLARGE_MINIMAP") addAliases({"enlarge", "zoom", "放大", "小地图"});
                else if (k == "HOTKEY_CENTER_CAMERA") addAliases({"center", "camera", "player", "居中", "玩家", "视角", "对齐"});
                else if (k == "HOTKEY_SELECT_EXPORT_AREA") addAliases({"export", "png", "hd", "导出", "区域", "高清", "截图"});
                else if (k == "HOTKEY_TOGGLE_SLIME_CHUNKS") addAliases({"slime", "chunk", "史莱姆", "区块"});
                else if (k == "HOTKEY_SWITCH_WAYPOINT_SET") addAliases({"set", "switch", "cycle", "路径点集", "切换", "集合", "组"});
                else if (k == "HOTKEY_TOGGLE_HIGHWAYS") addAliases({"highway", "高速", "公路", "主干道", "地狱交通"});
                else if (k == "HOTKEY_TOGGLE_ANARCHY_SETTINGS") addAliases({"anarchy", "无政府", "设置"});
                else if (k == "HOTKEY_TOGGLE_DRAWING_MODE") addAliases({"draw", "drawing", "paint", "涂鸦", "标注", "绘图", "画笔"});
                else if (k == "HOTKEY_TOGGLE_DOUBLE_ZOOM") addAliases({"zoom", "double", "变焦", "翻倍", "缩放"});
                else if (k == "HOTKEY_TOGGLE_TRANS_BG") addAliases({"transparent", "bg", "background", "透明", "背景", "底色"});
                else if (k == "HOTKEY_MINIMAP_ZOOM_IN") addAliases({"zoom", "in", "放大", "拉近", "近", "缩小视野"});
                else if (k == "HOTKEY_MINIMAP_ZOOM_OUT") addAliases({"zoom", "out", "缩小", "拉远", "远", "扩大视野"});
                else if (k == "HOTKEY_TOGGLE_PREFER_OW_WP") addAliases({"overworld", "prefer", "主世界", "下界", "优先"});
                else if (k == "HOTKEY_QUICK_CREATE_WAYPOINT") addAliases({"quick", "create", "waypoint", "新建", "添加", "路径点", "创建", "快捷"});
                else if (k == "HOTKEY_TOGGLE_VIEW_DIST") addAliases({"view", "distance", "视距", "渲染", "视野", "加载", "区块"});
                else if (k == "HOTKEY_TOGGLE_SIM_DIST") addAliases({"simulation", "sim", "模拟", "运算", "距离", "刻", "红石"});
                else if (k == "HOTKEY_TOGGLE_BIGMAP_UI") addAliases({"ui", "clean", "hide", "隐藏", "界面", "纯净", "全套", "按键"});
                else if (k == "HOTKEY_TOGGLE_FOLLOW_PLAYER") addAliases({"follow", "player", "跟随", "锁定", "玩家", "追踪"});
                else if (k == "HOTKEY_TOGGLE_3D_WAYPOINTS") addAliases({"3d", "waypoint", "beacon", "label", "路径点", "航点", "信标", "光柱"});

                std::string lowerFilter;
                for (const char* p = s_hotkeySearch; *p; ++p) {
                    lowerFilter += (char)std::tolower((unsigned char)*p);
                }
                while (!lowerFilter.empty() && (lowerFilter.front() == ' ' || lowerFilter.front() == '\t')) lowerFilter.erase(lowerFilter.begin());
                while (!lowerFilter.empty() && (lowerFilter.back() == ' ' || lowerFilter.back() == '\t')) lowerFilter.pop_back();
                if (lowerFilter.empty()) return true;

                for (const char* w : kw) {
                    if (!w || w[0] == '\0') continue;
                    std::string lowerW;
                    for (const char* p = w; *p; ++p) {
                        lowerW += (char)std::tolower((unsigned char)*p);
                    }
                    if (lowerW.find(lowerFilter) != std::string::npos) return true;
                }
                return false;
            };

            std::vector<const HotkeyRowItem*> filteredList;
            filteredList.reserve(hotkeyList.size());
            for (const auto& item : hotkeyList) {
                if (matchItem(item)) {
                    filteredList.push_back(&item);
                }
            }
            int matchCount = (int)filteredList.size();

            // 搜索栏与输入法支持
            {
                float availW = ImGui::GetContentRegionAvail().x;
                float iconBtnW = ImGui::GetFrameHeight();
                float spacing = ImGui::GetStyle().ItemSpacing.x;

                char countBuf[64] = "";
                float countW = 0.0f;
                if (hasSearch) {
                    snprintf(countBuf, sizeof(countBuf), LanguageManager::GetText("SEARCH_MATCH_COUNT"), matchCount);
                    countW = ImGui::CalcTextSize(countBuf).x + spacing;
                }

                float searchW = availW;
                if (hasSearch) {
                    searchW -= (iconBtnW + spacing + countW);
                }
                searchW = std::max(searchW, 80.0f * curScale);

                ImGui::SetNextItemWidth(searchW);
                InputTextWithIME("##HotkeySearch", s_hotkeySearch, sizeof(s_hotkeySearch), LanguageManager::GetText("HOTKEY_SEARCH_HINT"));

                if (hasSearch) {
                    ImGui::SameLine();
                    PushOreButtonStyle(OreButtonKind::Default);
                    if (ImGui::Button("\xe2\x9c\x95##ClearHotkeySearch", ImVec2(iconBtnW, iconBtnW))) {
                        s_hotkeySearch[0] = '\0';
                    }
                    PopOreButtonStyle();
                    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", LanguageManager::GetText("CLEAR_SEARCH"));

                    ImGui::SameLine();
                    ImGui::TextColored(ImVec4(0.45f, 0.85f, 0.55f, 0.85f), "%s", countBuf);
                }
            }

            // 快捷键提示条 (提示支持组合键)
            ImGui::Spacing();
            ImGui::TextColored(ImVec4(0.65f, 0.75f, 0.85f, 1.0f), "%s", LanguageManager::GetText("HOTKEY_COMBO_HINT"));
            if (::ChiyanMap::Input::AreNativeHotkeysEnabled()) {
                ImGui::Spacing();
                ImGui::PushTextWrapPos(0.0f);
                ImGui::TextColored(ImVec4(0.45f, 0.80f, 0.95f, 1.0f), "%s", LanguageManager::GetText("HOTKEY_NATIVE_HINT"));
                ImGui::PopTextWrapPos();
                if (ImGui::Button(LanguageManager::GetText("HOTKEY_NATIVE_RESTORE_ALL"))) {
                    ::ChiyanMap::Input::RestoreNativeKeyManagement();
                    MapRenderState::g_listeningHotkey = nullptr;
                    LanguageManager::SaveConfig();
                    setStatus(LanguageManager::GetText("HOTKEY_STATUS_RESET"), ImVec4(0.4f, 0.9f, 0.5f, 1.0f));
                }
            }
            if (anyConflict) {
                ImGui::Spacing();
                ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "⚠ %s", LanguageManager::GetText("HOTKEY_CONFLICT_BANNER"));
            }
            ImGui::Spacing();

            // 固定列头：操作 | 按键 | 重置 | 清除
            float availW = ImGui::GetContentRegionAvail().x;
            float col0 = std::floor(availW * 0.38f);
            float col1 = std::floor(availW * 0.28f);
            float col2 = std::floor(availW * 0.17f);
            float col3 = availW - col0 - col1 - col2;

            ImGui::Columns(4, "HkHeaderCols", false);
            ImGui::SetColumnWidth(0, col0);
            ImGui::SetColumnWidth(1, col1);
            ImGui::SetColumnWidth(2, col2);
            ImGui::SetColumnWidth(3, col3);
            ImGui::TextColored(ImVec4(0.6f, 0.6f, 0.6f, 1.0f), "%s", LanguageManager::GetText("HOTKEY_ACTION"));
            ImGui::NextColumn();
            ImGui::TextColored(ImVec4(0.6f, 0.6f, 0.6f, 1.0f), "%s", LanguageManager::GetText("HOTKEY_KEY"));
            ImGui::NextColumn();
            ImGui::TextColored(ImVec4(0.6f, 0.6f, 0.6f, 1.0f), "%s", LanguageManager::GetText("HOTKEY_RESET"));
            ImGui::NextColumn();
            ImGui::TextColored(ImVec4(0.6f, 0.6f, 0.6f, 1.0f), "%s", LanguageManager::GetText("HOTKEY_CLEAR"));
            ImGui::NextColumn();
            ImGui::Columns(1);
            ImGui::Separator();

            // 单行渲染：操作名 | 按键按钮(监听/禁用/冲突/闪烁态) | 重置按钮 | 清除按钮
            auto renderRow = [&](const HotkeyRowItem& item) {
                const char* actionName = LanguageManager::GetText(item.langKey);
                MapRenderState::Hotkey* bindPtr = item.bindPtr;
                MapRenderState::Hotkey defaultHk = item.defaultHk;
                bool allowClear = item.allowClear;

                auto itConflict = conflicts.find(bindPtr);
                bool hasConflict = (itConflict != conflicts.end() && !itConflict->second.empty());

                ImGui::PushID(bindPtr);
                if (hasConflict) {
                    ImGui::TextColored(ImVec4(1.0f, 0.40f, 0.40f, 1.0f), "⚠ %s", actionName);
                } else {
                    ImGui::Text("%s", actionName);
                }
                ImGui::NextColumn();

                // --- 按键列 ---
                int popCount = 0;
                bool useRedText = false;
                if (MapRenderState::g_listeningHotkey == bindPtr) {
                    // 监听中：动态实时捕获当前按下的修饰键 (Ctrl / Shift / Alt)
                    uint8_t curMods = MapRenderState::g_listeningModifiers;
                    if ((ReadPhysicalKeyState(VK_CONTROL) & 0x8000) != 0 || (ReadPhysicalKeyState(VK_LCONTROL) & 0x8000) != 0 || (ReadPhysicalKeyState(VK_RCONTROL) & 0x8000) != 0) curMods |= MapRenderState::Hotkey::HK_MOD_CTRL;
                    if ((ReadPhysicalKeyState(VK_SHIFT) & 0x8000) != 0   || (ReadPhysicalKeyState(VK_LSHIFT) & 0x8000) != 0   || (ReadPhysicalKeyState(VK_RSHIFT) & 0x8000) != 0)   curMods |= MapRenderState::Hotkey::HK_MOD_SHIFT;
                    if ((ReadPhysicalKeyState(VK_MENU) & 0x8000) != 0    || (ReadPhysicalKeyState(VK_LMENU) & 0x8000) != 0    || (ReadPhysicalKeyState(VK_RMENU) & 0x8000) != 0)    curMods |= MapRenderState::Hotkey::HK_MOD_ALT;
                    if (ImGui::GetCurrentContext()) {
                        if (ImGui::GetIO().KeyCtrl)  curMods |= MapRenderState::Hotkey::HK_MOD_CTRL;
                        if (ImGui::GetIO().KeyShift) curMods |= MapRenderState::Hotkey::HK_MOD_SHIFT;
                        if (ImGui::GetIO().KeyAlt)   curMods |= MapRenderState::Hotkey::HK_MOD_ALT;
                    }

                    std::string listeningText;
                    if (curMods & MapRenderState::Hotkey::HK_MOD_CTRL)  listeningText += "Ctrl + ";
                    if (curMods & MapRenderState::Hotkey::HK_MOD_SHIFT) listeningText += "Shift + ";
                    if (curMods & MapRenderState::Hotkey::HK_MOD_ALT)   listeningText += "Alt + ";
                    listeningText += "...";

                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.6f, 0.5f, 0.1f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.75f, 0.6f, 0.15f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.5f, 0.4f, 0.08f, 1.0f));
                    popCount = 3;

                    std::string keyBtnId = listeningText + "##Key";
                    if (ImGui::Button(keyBtnId.c_str(), ImVec2(-1, 0))) {
                        MapRenderState::g_listeningHotkey = nullptr;
                        MapRenderState::g_listeningModifiers = 0;
                    }
                } else {
                    bool disabled = bindPtr->IsEmpty();
                    // 查找当前行的闪烁条目
                    float flashTime = 0.0f;
                    ImVec4 flashColor;
                    bool flashing = false;
                    for (auto& f : s_flashes) {
                        if (f.bindPtr == bindPtr) { flashTime = f.timeLeft; flashColor = f.flashColor; flashing = true; break; }
                    }
                    if (flashing) {
                        float t = flashTime / kFlashDuration;
                        ImVec4 normal = ImGui::GetStyle().Colors[ImGuiCol_Button];
                        ImVec4 cur(
                            normal.x + (flashColor.x - normal.x) * t,
                            normal.y + (flashColor.y - normal.y) * t,
                            normal.z + (flashColor.z - normal.z) * t, 1.0f);
                        ImGui::PushStyleColor(ImGuiCol_Button, cur);
                        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, cur);
                        ImGui::PushStyleColor(ImGuiCol_ButtonActive, cur);
                        popCount = 3;
                    } else if (hasConflict) {
                        // 冲突按键以醒目红色提示
                        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.75f, 0.18f, 0.18f, 0.95f));
                        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.90f, 0.25f, 0.25f, 1.0f));
                        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.60f, 0.12f, 0.12f, 1.0f));
                        popCount = 3;
                    } else if (disabled) {
                        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.3f, 0.15f, 0.15f, 1.0f));
                        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.4f, 0.2f, 0.2f, 1.0f));
                        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.25f, 0.12f, 0.12f, 1.0f));
                        popCount = 3;
                        useRedText = true;
                    }
                    if (useRedText) ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.95f, 0.6f, 0.6f, 1.0f));
                    std::string keyName = GetHotkeyName(*bindPtr);
                    std::string keyBtnId = keyName + "##Key";
                    if (ImGui::Button(keyBtnId.c_str(), ImVec2(-1, 0))) {
                        MapRenderState::g_listeningHotkey = bindPtr;
                        MapRenderState::g_listeningModifiers = 0;
                    }
                    if (useRedText) ImGui::PopStyleColor();

                    if (hasConflict && ImGui::IsItemHovered()) {
                        std::string tip = std::string(LanguageManager::GetText("HOTKEY_CONFLICT_TOOLTIP")) + "\n";
                        for (const auto& otherName : itConflict->second) {
                            tip += "  • " + otherName + "\n";
                        }
                        ImGui::SetTooltip("%s", tip.c_str());
                    }
                }
                if (popCount > 0) ImGui::PopStyleColor(popCount);
                ImGui::NextColumn();

                // --- 重置列 (恢复该行为默认按键) ---
                {
                    bool isDefault = (*bindPtr == defaultHk);
                    if (isDefault) ImGui::BeginDisabled();
                    std::string resetBtnId = std::string(LanguageManager::GetText("HOTKEY_RESET")) + "##Reset";
                    if (ImGui::Button(resetBtnId.c_str(), ImVec2(-1, 0))) {
                        if (*bindPtr != defaultHk) {
                            pushUndo(LanguageManager::GetText("HOTKEY_STATUS_RESET"), { {bindPtr, *bindPtr} });
                            *bindPtr = defaultHk;
                            addFlash(bindPtr, ImVec4(0.2f, 0.7f, 0.3f, 1.0f)); // 绿色闪烁
                            setStatus(LanguageManager::GetText("HOTKEY_STATUS_RESET"), ImVec4(0.4f, 0.9f, 0.5f, 1.0f));
                            MapRenderState::g_listeningHotkey = nullptr;
                            LanguageManager::SaveConfig();
                        }
                    }
                    if (isDefault) ImGui::EndDisabled();
                    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", LanguageManager::GetText("HOTKEY_STATUS_RESET"));
                }
                ImGui::NextColumn();

                // --- 清除列 (设置为空=禁用该快捷键) ---
                {
                    bool isCleared = bindPtr->IsEmpty();
                    bool cantClear = !allowClear;
                    if (isCleared || cantClear) ImGui::BeginDisabled();
                    std::string clearBtnId = std::string(LanguageManager::GetText("HOTKEY_CLEAR")) + "##Clear";
                    if (ImGui::Button(clearBtnId.c_str(), ImVec2(-1, 0))) {
                        if (!bindPtr->IsEmpty() && allowClear) {
                            pushUndo(LanguageManager::GetText("HOTKEY_STATUS_CLEARED"), { {bindPtr, *bindPtr} });
                            bindPtr->Clear();
                            addFlash(bindPtr, ImVec4(0.8f, 0.2f, 0.2f, 1.0f)); // 红色闪烁
                            setStatus(LanguageManager::GetText("HOTKEY_STATUS_CLEARED"), ImVec4(0.95f, 0.4f, 0.4f, 1.0f));
                            MapRenderState::g_listeningHotkey = nullptr;
                            LanguageManager::SaveConfig();
                        }
                    }
                    if (isCleared || cantClear) ImGui::EndDisabled();
                    if (cantClear) {
                        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
                            ImGui::SetTooltip("%s", LanguageManager::GetText("HOTKEY_CANNOT_CLEAR"));
                        }
                    } else {
                        if (ImGui::IsItemHovered()) {
                            ImGui::SetTooltip("%s", LanguageManager::GetText("HOTKEY_STATUS_CLEARED"));
                        }
                    }
                }
                ImGui::NextColumn();
                ImGui::PopID();
            };

            // === 可滚动列表区：固定顶栏与底栏 ===
            float footerHeight = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.y * 3.0f + 6.0f * curScale;
            if (s_status.timeLeft > 0.0f) {
                footerHeight += ImGui::GetTextLineHeightWithSpacing();
            }

            ImGui::BeginChild("HotkeyScrollList", ImVec2(0, -footerHeight), false);

            if (filteredList.empty()) {
                ImGui::Spacing();
                ImGui::Spacing();
                ImVec2 noResSize = ImGui::CalcTextSize(LanguageManager::GetText("HOTKEY_SEARCH_NO_RESULTS"));
                ImGui::SetCursorPosX((ImGui::GetWindowWidth() - noResSize.x) * 0.5f);
                ImGui::TextColored(ImVec4(0.95f, 0.65f, 0.25f, 1.0f), "%s", LanguageManager::GetText("HOTKEY_SEARCH_NO_RESULTS"));
                ImGui::Spacing();
                const char* clearBtnText = LanguageManager::GetText("CLEAR_SEARCH");
                float btnW = ImGui::CalcTextSize(clearBtnText).x + 30.0f * curScale;
                ImGui::SetCursorPosX((ImGui::GetWindowWidth() - btnW) * 0.5f);
                if (ImGui::Button(clearBtnText, ImVec2(btnW, 0))) {
                    s_hotkeySearch[0] = '\0';
                }
            } else {
                ImGui::Columns(4, "HkListCols", false);
                ImGui::SetColumnWidth(0, col0);
                ImGui::SetColumnWidth(1, col1);
                ImGui::SetColumnWidth(2, col2);
                ImGui::SetColumnWidth(3, col3);

                for (const auto* itemPtr : filteredList) {
                    renderRow(*itemPtr);
                }
                ImGui::Columns(1);
            }

            ImGui::EndChild();

            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();

            // === 底部按钮栏：撤销 | 全部重置 ===
            float halfW = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
            // 撤销按钮 (无可撤销时禁用)
            if (!s_undo.valid) ImGui::BeginDisabled();
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.2f, 0.35f, 0.6f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.3f, 0.45f, 0.75f, 1.0f));
            if (ImGui::Button(LanguageManager::GetText("HOTKEY_UNDO"), ImVec2(halfW, 0))) {
                performUndo();
            }
            ImGui::PopStyleColor(2);
            if (!s_undo.valid) ImGui::EndDisabled();
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", LanguageManager::GetText("HOTKEY_STATUS_UNDONE"));
            ImGui::SameLine();

            // 全部重置 (推入批量撤销，支持 Ctrl+Z 恢复; 包含 openBigMap)
            if (ImGui::Button(LanguageManager::GetText("HOTKEY_RESET_ALL"), ImVec2(halfW, 0))) {
                bool anyChanged = false;
                std::vector<UndoChange> changes;
                for (const auto& item : hotkeyList) {
                    if (*item.bindPtr != item.defaultHk) {
                        anyChanged = true;
                    }
                    changes.push_back({ item.bindPtr, *item.bindPtr });
                }
                if (anyChanged) {
                    MapRenderState::g_hotkeys = defaults;
                    pushUndo(LanguageManager::GetText("HOTKEY_RESET_ALL"), std::move(changes));
                    // 全部绿色闪烁
                    for (const auto& item : hotkeyList) {
                        addFlash(item.bindPtr, ImVec4(0.2f, 0.7f, 0.3f, 1.0f));
                    }
                    setStatus(LanguageManager::GetText("HOTKEY_STATUS_RESET"), ImVec4(0.4f, 0.9f, 0.5f, 1.0f));
                }
                MapRenderState::g_listeningHotkey = nullptr;
                LanguageManager::SaveConfig();
            }

            // === 底部状态消息栏 (带淡出效果) ===
            if (s_status.timeLeft > 0.0f) {
                ImGui::Spacing();
                float alpha = (s_status.timeLeft > 0.5f) ? 1.0f : (s_status.timeLeft / 0.5f); // 最后 0.5s 淡出
                ImVec4 col = s_status.color;
                col.w *= alpha;
                ImGui::TextColored(col, "%s", s_status.text.c_str());
            }
        }
        ImGui::End();
    }

    inline bool s_wasWaypointUIActive = false;
    inline int s_wpTab = -1; // 维度标签: -1=全部, 0=主世界, 1=下界, 2=末地

    // ==========================================
    // 路径点 ImGui 管理控制台 (添加搜索、排序、置顶、文件夹、手动排序、重命名与传送)
    // ==========================================
    inline void RenderImGuiWaypointUI(bool embedded = false) {
        float curScale = std::clamp(MapRenderState::globalUIScale, 0.5f, 2.5f);
        bool isFirstOpen = !s_wasWaypointUIActive;
        s_wasWaypointUIActive = true;
        bool lastShowWPUI = MapRenderState::showWaypointUI;
        bool windowOpen = true;

        if (!embedded) {
            ImGuiIO& wpIo = ImGui::GetIO();
            float wpDispW = wpIo.DisplaySize.x;
            float wpDispH = wpIo.DisplaySize.y;

            // 半透明暗化背景层（与统一设置面板一致）
            ImGui::GetBackgroundDrawList()->AddRectFilled(ImVec2(0, 0), ImVec2(wpDispW, wpDispH), IM_COL32(0, 0, 0, 110));

            float wpInitW = std::clamp(wpDispW * 0.90f, 760.0f * curScale, 1200.0f * curScale);
            float wpInitH = std::clamp(wpDispH * 0.84f, 440.0f * curScale, 760.0f * curScale);
            ImGui::SetNextWindowSize(ImVec2(wpInitW, wpInitH), ImGuiCond_FirstUseEver);
            ImGui::SetNextWindowSizeConstraints(ImVec2(720.0f * curScale, 360.0f * curScale), ImVec2(wpDispW * 0.98f, wpDispH * 0.96f));
            ImGui::SetNextWindowPos(ImVec2((wpDispW - wpInitW) * 0.5f, (wpDispH - wpInitH) * 0.5f), ImGuiCond_FirstUseEver);

            // 应用 Lamium 风格统一直角暗绿配色
            ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 0.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 0.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarRounding, 0.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_GrabRounding, 0.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
            ImGui::PushStyleColor(ImGuiCol_WindowBg,        ImVec4(0.086f, 0.102f, 0.110f, 0.90f));
            ImGui::PushStyleColor(ImGuiCol_TitleBg,         ImVec4(0.110f, 0.125f, 0.133f, 0.96f));
            ImGui::PushStyleColor(ImGuiCol_TitleBgActive,   ImVec4(0.110f, 0.125f, 0.133f, 0.98f));
            ImGui::PushStyleColor(ImGuiCol_Border,          ImVec4(0.373f, 0.400f, 0.424f, 0.86f));
            ImGui::PushStyleColor(ImGuiCol_FrameBg,         ImVec4(0.047f, 0.059f, 0.067f, 0.92f));
            ImGui::PushStyleColor(ImGuiCol_FrameBgHovered,  ImVec4(0.110f, 0.133f, 0.141f, 0.95f));
            ImGui::PushStyleColor(ImGuiCol_FrameBgActive,   ImVec4(0.133f, 0.180f, 0.149f, 0.98f));
            ImGui::PushStyleColor(ImGuiCol_Button,          ImVec4(0.165f, 0.180f, 0.196f, 0.92f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered,   ImVec4(0.227f, 0.259f, 0.275f, 0.96f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive,    ImVec4(0.133f, 0.204f, 0.149f, 1.00f));
            ImGui::PushStyleColor(ImGuiCol_CheckMark,       ImVec4(0.345f, 0.769f, 0.322f, 1.00f));
            ImGui::PushStyleColor(ImGuiCol_SliderGrab,      ImVec4(0.345f, 0.769f, 0.322f, 1.00f));
            ImGui::PushStyleColor(ImGuiCol_SliderGrabActive,ImVec4(0.400f, 0.831f, 0.337f, 1.00f));
            ImGui::PushStyleColor(ImGuiCol_Header,          ImVec4(0.227f, 0.455f, 0.212f, 0.62f));
            ImGui::PushStyleColor(ImGuiCol_HeaderHovered,   ImVec4(0.212f, 0.376f, 0.204f, 0.45f));
            ImGui::PushStyleColor(ImGuiCol_HeaderActive,    ImVec4(0.267f, 0.580f, 0.259f, 0.70f));
            ImGui::PushStyleColor(ImGuiCol_Separator,       ImVec4(0.227f, 0.251f, 0.267f, 0.85f));
            ImGui::PushStyleColor(ImGuiCol_ScrollbarBg,     ImVec4(0.055f, 0.063f, 0.071f, 0.72f));
            ImGui::PushStyleColor(ImGuiCol_ScrollbarGrab,   ImVec4(0.322f, 0.361f, 0.337f, 0.80f));
            ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabHovered, ImVec4(0.267f, 0.580f, 0.259f, 0.70f));
            ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabActive,  ImVec4(0.345f, 0.769f, 0.322f, 1.00f));
            ImGui::PushStyleColor(ImGuiCol_PopupBg,         ImVec4(0.078f, 0.094f, 0.102f, 0.97f));

            ImGuiWindowFlags winFlags = ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings;
            windowOpen = ImGui::Begin(LanguageManager::GetText("WP_MANAGER_TITLE"), &MapRenderState::showWaypointUI, winFlags);
        }

        if (windowOpen) {
            
            static bool showAddPopup = false;
            static bool showNewFolderPopup = false;
            static bool showRenameFolderPopup = false;
            static bool showDeleteFolderPopup = false;
            static bool showNewSetPopup = false;
            static bool showRenameSetPopup = false;
            static bool showDeleteSetPopup = false;
            static bool showClearSetPopup = false;
            static bool showTransferSetPopup = false;
            static bool showScaleSetPopup = false;
            static bool scaleSetMultiply = true;
            static char transferTargetSetBuf[128] = "";
            static bool show3DSettingsPopup = false;
            // 记录新建窗口当前帧的开启状态
            bool lastShowAddPopup = showAddPopup;
            static char searchBuf[256] = "";
            
            // 顶栏第一排：搜索栏、粘贴导入分享路径点与新建按钮
            static std::string s_pasteImportMsg;
            static auto s_pasteImportTime = std::chrono::steady_clock::now();
            ImGui::PushItemWidth(ImGui::GetContentRegionAvail().x - 280.0f * curScale);
            InputTextWithIME("##WPSearch", searchBuf, sizeof(searchBuf), LanguageManager::GetText("SEARCH_HINT"));
            ImGui::PopItemWidth();

            ImGui::SameLine();
            {
                bool rxOn = MapRenderState::waypointSearchRegex;
                if (rxOn) {
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.50f, 0.72f, 0.95f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.26f, 0.60f, 0.85f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.16f, 0.42f, 0.60f, 1.0f));
                }
                if (ImGui::Button(".*##WPRegexToggle", ImVec2(28.0f * curScale, 0))) {
                    MapRenderState::waypointSearchRegex = !MapRenderState::waypointSearchRegex;
                    LanguageManager::SaveConfig();
                }
                if (rxOn) ImGui::PopStyleColor(3);
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("%s", LanguageManager::GetText("WP_SEARCH_REGEX_TIP"));
                }
            }

            ImGui::SameLine();
            if (ImGui::Button(LanguageManager::GetText("WP_PASTE_IMPORT"), ImVec2(90.0f * curScale, 0))) {
                const char* clip = ImGui::GetClipboardText();
                std::string parsedName;
                if (clip && WaypointManager::ParseAndAddSharedWaypoint(clip, parsedName)) {
                    s_pasteImportMsg = std::string(LanguageManager::GetText("WP_PASTE_IMPORT_OK")) + ": " + parsedName;
                } else {
                    s_pasteImportMsg = LanguageManager::GetText("WP_PASTE_IMPORT_FAIL");
                }
                s_pasteImportTime = std::chrono::steady_clock::now();
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("%s", LanguageManager::GetText("WP_PASTE_IMPORT_DESC"));
            }

            ImGui::SameLine();
            ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0.227f, 0.455f, 0.212f, 0.88f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.282f, 0.565f, 0.263f, 0.96f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive,  ImVec4(0.184f, 0.376f, 0.173f, 1.00f));
            if (ImGui::Button(LanguageManager::GetText("NEW_WP_BUTTON"), ImVec2(140.0f * curScale, 0))) {
                NativeIME::Close();
                MapRenderState::addWaypointFromBigMap = false;
                showAddPopup = true;
            }
            if (!s_pasteImportMsg.empty()) {
                float elapsed = std::chrono::duration<float>(std::chrono::steady_clock::now() - s_pasteImportTime).count();
                if (elapsed < 4.0f) {
                    ImGui::TextColored(ImVec4(0.45f, 0.90f, 0.55f, 1.0f), "%s", s_pasteImportMsg.c_str());
                } else {
                    s_pasteImportMsg.clear();
                }
            }
            ImGui::PopStyleColor(3);

            // 顶栏第二排：维度标签筛选与排序选择
            {
                if (isFirstOpen) {
                    if (MapRenderState::addWaypointDim >= 0 && MapRenderState::addWaypointDim < 3) {
                        s_wpTab = MapRenderState::addWaypointDim;
                    } else if (MapRenderState::currentDimensionId == 1 && MapRenderState::preferOverworldWaypoints) {
                        s_wpTab = 0;
                    } else {
                        s_wpTab = (MapRenderState::currentDimensionId >= 0 && MapRenderState::currentDimensionId < 3)
                                  ? MapRenderState::currentDimensionId : 0;
                    }
                }
                const char* tabLabels[4] = {
                    LanguageManager::GetText("WP_TAB_ALL"),
                    LanguageManager::GetText("WP_TAB_OVERWORLD"),
                    LanguageManager::GetText("WP_TAB_NETHER"),
                    LanguageManager::GetText("WP_TAB_END")
                };
                int tabValues[4] = { -1, 0, 1, 2 };
                for (int i = 0; i < 4; ++i) {
                    if (i > 0) ImGui::SameLine();
                    bool active = (s_wpTab == tabValues[i]);
                    ImGui::PushStyleColor(ImGuiCol_Button, active ? ImVec4(0.227f, 0.455f, 0.212f, 0.88f) : ImVec4(0.157f, 0.173f, 0.188f, 0.90f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, active ? ImVec4(0.282f, 0.565f, 0.263f, 0.96f) : ImVec4(0.227f, 0.259f, 0.275f, 0.95f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.184f, 0.376f, 0.173f, 1.00f));
                    if (ImGui::Button(tabLabels[i], ImVec2(105.0f * curScale, 0))) s_wpTab = tabValues[i];
                    if (active) {
                        ImDrawList* tdl = ImGui::GetWindowDrawList();
                        tdl->AddRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), IM_COL32(102, 212, 86, 235), 0.0f, 0, 1.2f);
                    }
                    ImGui::PopStyleColor(3);
                }

                // 排序下拉选框 (包含 7 种模式：时间最近/最远、名称升降序、距离升降序、手动排序)
                ImGui::SameLine();
                ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3);
                ImGui::Text("%s:", LanguageManager::GetText("WP_SORT"));
                ImGui::SameLine();
                ImGui::SetCursorPosY(ImGui::GetCursorPosY() - 3);
                const char* sortLabels[9] = {
                    LanguageManager::GetText("WP_SORT_TIME_DESC"),
                    LanguageManager::GetText("WP_SORT_TIME_ASC"),
                    LanguageManager::GetText("WP_SORT_NAME_ASC"),
                    LanguageManager::GetText("WP_SORT_NAME_DESC"),
                    LanguageManager::GetText("WP_SORT_DIST_ASC"),
                    LanguageManager::GetText("WP_SORT_DIST_DESC"),
                    LanguageManager::GetText("WP_SORT_MANUAL"),
                    LanguageManager::GetText("WP_SORT_SYMBOL"),
                    LanguageManager::GetText("WP_SORT_ANGLE")
                };
                int curSort = MapRenderState::waypointSortMode;
                if (curSort < 0 || curSort >= 9) curSort = 0;
                ImGui::SetNextItemWidth(140.0f * curScale);
                if (ImGui::BeginCombo("##WPSortCombo", sortLabels[curSort])) {
                    for (int s = 0; s < 9; ++s) {
                        bool isSel = (curSort == s);
                        if (ImGui::Selectable(sortLabels[s], isSel)) {
                            MapRenderState::waypointSortMode = s;
                        }
                    }
                    ImGui::EndCombo();
                }
                ImGui::SameLine();
                ImGui::SetCursorPosY(ImGui::GetCursorPosY() - 1);
                if (ImGui::Checkbox(LanguageManager::GetText("WP_SORT_REVERSED"), &MapRenderState::waypointSortReversed)) {
                    LanguageManager::SaveConfig();
                }
            }

            // 顶栏第三排：文件夹筛选栏与管理按钮
            {
                ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3);
                ImGui::Text("%s:", LanguageManager::GetText("WP_FOLDER"));
                ImGui::SameLine();
                ImGui::SetCursorPosY(ImGui::GetCursorPosY() - 3);

                std::string currentFolderLabel = LanguageManager::GetText("WP_FOLDER_ALL");
                if (MapRenderState::waypointFolderFilter == "__ROOT__") currentFolderLabel = LanguageManager::GetText("WP_FOLDER_NONE");
                else if (!MapRenderState::waypointFolderFilter.empty()) currentFolderLabel = MapRenderState::waypointFolderFilter;

                ImGui::SetNextItemWidth(160.0f * curScale);
                if (ImGui::BeginCombo("##WPFolderCombo", currentFolderLabel.c_str())) {
                    if (ImGui::Selectable(LanguageManager::GetText("WP_FOLDER_ALL"), MapRenderState::waypointFolderFilter.empty())) {
                        MapRenderState::waypointFolderFilter = "";
                    }
                    if (ImGui::Selectable(LanguageManager::GetText("WP_FOLDER_NONE"), MapRenderState::waypointFolderFilter == "__ROOT__")) {
                        MapRenderState::waypointFolderFilter = "__ROOT__";
                    }
                    for (const auto& f : WaypointManager::GetFolders()) {
                        bool isSel = (MapRenderState::waypointFolderFilter == f);
                        if (ImGui::Selectable(f.c_str(), isSel)) {
                            MapRenderState::waypointFolderFilter = f;
                        }
                    }
                    ImGui::EndCombo();
                }

                ImGui::SameLine();
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.28f, 0.48f, 0.35f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.38f, 0.58f, 0.45f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.22f, 0.40f, 0.28f, 1.0f));
                if (ImGui::Button(LanguageManager::GetText("WP_FOLDER_NEW"), ImVec2(80.0f * curScale, 0))) {
                    showNewFolderPopup = true;
                }
                ImGui::PopStyleColor(3);

                // 若当前选中了具体文件夹，支持重命名与删除该文件夹
                if (!MapRenderState::waypointFolderFilter.empty() && MapRenderState::waypointFolderFilter != "__ROOT__") {
                    ImGui::SameLine();
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.35f, 0.42f, 0.52f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.45f, 0.52f, 0.62f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.28f, 0.35f, 0.45f, 1.0f));
                    if (ImGui::Button(LanguageManager::GetText("WP_FOLDER_RENAME"))) {
                        showRenameFolderPopup = true;
                    }
                    ImGui::PopStyleColor(3);

                    ImGui::SameLine();
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.65f, 0.25f, 0.25f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.75f, 0.35f, 0.35f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.55f, 0.18f, 0.18f, 1.0f));
                    if (ImGui::Button(LanguageManager::GetText("WP_FOLDER_DELETE"))) {
                        showDeleteFolderPopup = true;
                    }
                    ImGui::PopStyleColor(3);
                }
            }

            // 顶栏第四排：集合选择、新建/重命名/删除与“仅在地图显示当前集合”开关
            {
                ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3);
                ImGui::Text("%s:", LanguageManager::GetText("WP_SET"));
                ImGui::SameLine();
                ImGui::SetCursorPosY(ImGui::GetCursorPosY() - 3);

                std::string curSet = WaypointManager::GetCurrentWaypointSet();
                std::string curSetDisplay = WaypointManager::GetWaypointSetDisplayName(curSet);

                ImGui::SetNextItemWidth(160.0f * curScale);
                if (ImGui::BeginCombo("##WPSetCombo", curSetDisplay.c_str())) {
                    for (const auto& s : WaypointManager::GetWaypointSets()) {
                        bool isSel = (s == curSet);
                        std::string sDisp = WaypointManager::GetWaypointSetDisplayName(s);
                        if (ImGui::Selectable(sDisp.c_str(), isSel)) {
                            WaypointManager::SetCurrentWaypointSet(s);
                            LanguageManager::SaveConfig();
                        }
                    }
                    ImGui::EndCombo();
                }

                ImGui::SameLine();
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.28f, 0.48f, 0.35f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.38f, 0.58f, 0.45f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.22f, 0.40f, 0.28f, 1.0f));
                if (ImGui::Button(LanguageManager::GetText("WP_SET_NEW"), ImVec2(80.0f * curScale, 0))) {
                    showNewSetPopup = true;
                }
                ImGui::PopStyleColor(3);

                // 若当前集合不是默认集合，支持重命名与删除该集合
                if (curSet != "gui.chiyan_default") {
                    ImGui::SameLine();
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.35f, 0.42f, 0.52f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.45f, 0.52f, 0.62f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.28f, 0.35f, 0.45f, 1.0f));
                    if (ImGui::Button(LanguageManager::GetText("WP_SET_RENAME"))) {
                        showRenameSetPopup = true;
                    }
                    ImGui::PopStyleColor(3);

                    ImGui::SameLine();
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.65f, 0.25f, 0.25f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.75f, 0.35f, 0.35f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.55f, 0.18f, 0.18f, 1.0f));
                    if (ImGui::Button(LanguageManager::GetText("WP_SET_DELETE"))) {
                        showDeleteSetPopup = true;
                    }
                    ImGui::PopStyleColor(3);
                }

                // “仅在地图显示当前集合”复选框
                ImGui::SameLine();
                if (ImGui::Checkbox(LanguageManager::GetText("WP_SET_ONLY_SHOW_CURRENT"), &MapRenderState::onlyShowCurrentWaypointSet)) {
                    LanguageManager::SaveConfig();
                }
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("%s", LanguageManager::GetText("WP_SET_ONLY_SHOW_CURRENT_DESC"));
                }

                // “隐藏坐标”复选框
                ImGui::SameLine();
                if (ImGui::Checkbox(LanguageManager::GetText("HIDE_WP_COORDS"), &MapRenderState::hideWaypointCoords)) {
                    LanguageManager::SaveConfig();
                }
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("%s", LanguageManager::GetText("HIDE_WP_COORDS_DESC"));
                }

                // 集合批量操作：清空 / 转移 / ×8 / ÷8
                if (ImGui::Button(LanguageManager::GetText("WP_SET_CLEAR"))) {
                    showClearSetPopup = true;
                }
                ImGui::SameLine();
                if (ImGui::Button(LanguageManager::GetText("WP_SET_TRANSFER"))) {
                    transferTargetSetBuf[0] = '\0';
                    showTransferSetPopup = true;
                }
                ImGui::SameLine();
                if (ImGui::Button(LanguageManager::GetText("WP_SET_MUL_8"))) {
                    scaleSetMultiply = true;
                    showScaleSetPopup = true;
                }
                ImGui::SameLine();
                if (ImGui::Button(LanguageManager::GetText("WP_SET_DIV_8"))) {
                    scaleSetMultiply = false;
                    showScaleSetPopup = true;
                }

                ImGui::SameLine();
                ImGui::PushStyleColor(ImGuiCol_Button,        MapRenderState::show3DWaypoints ? ImVec4(0.227f, 0.455f, 0.212f, 0.88f) : ImVec4(0.165f, 0.180f, 0.196f, 0.92f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, MapRenderState::show3DWaypoints ? ImVec4(0.282f, 0.565f, 0.263f, 0.96f) : ImVec4(0.227f, 0.259f, 0.275f, 0.96f));
                ImGui::PushStyleColor(ImGuiCol_ButtonActive,  ImVec4(0.184f, 0.376f, 0.173f, 1.00f));
                if (ImGui::Button(LanguageManager::GetText("GUI_3D_WAYPOINTS"))) {
                    show3DSettingsPopup = true;
                }
                if (MapRenderState::show3DWaypoints) {
                    ImGui::GetWindowDrawList()->AddRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), IM_COL32(102, 212, 86, 235), 0.0f, 0, 1.2f);
                }
                ImGui::PopStyleColor(3);
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("%s", LanguageManager::GetText("GUI_3D_WAYPOINTS_DESC"));
                }
            }

            ImGui::Separator();

            ImGui::BeginChild("WPList", ImVec2(0, 0), true);
            std::string toDelete = "";
            std::string toTogglePin = "";
            std::string toToggleEnabled = "";
            std::string toSwapId1 = "";
            std::string toSwapId2 = "";
            std::string toMoveSrc = "";
            std::string toMoveTgt = "";
            bool triggerTp = false;

            static std::string uiEditId = "";
            static bool uiTriggerEdit = false;

            // [新增] 路径点多选状态
            static std::set<std::string> selectedIds;
            bool bulkDeleteTriggered = false;

            // [新增] “在大地图上定位”触发状态（携带目标坐标与维度及层级，循环结束后统一处理）
            bool triggerLocate = false;
            int locateX = 0, locateY = 0, locateZ = 0, locateDim = 0;
            int locateIsCave = -1;

            std::string rawQuery = searchBuf;
            bool wpUseRegex = MapRenderState::waypointSearchRegex;
            if (rawQuery.rfind("regex:", 0) == 0) {
                wpUseRegex = true;
                rawQuery = rawQuery.substr(6);
            }
            bool wpRegexInvalid = false;
            std::regex wpRegex;
            if (wpUseRegex && !rawQuery.empty()) {
                try {
                    wpRegex = std::regex(rawQuery, std::regex_constants::icase | std::regex_constants::ECMAScript);
                } catch (const std::regex_error&) {
                    wpRegexInvalid = true;
                }
            }
            std::string query = rawQuery;
            for (char& c : query) { if (c >= 'A' && c <= 'Z') c += 32; }

            std::string curActiveSet = WaypointManager::GetCurrentWaypointSet();

            // 筛选并提取要展示的路径点
            std::vector<Waypoint> displayList;
            {
                std::lock_guard<std::mutex> lock(WaypointManager::g_wpMutex);
                for (const auto& wp : WaypointManager::g_waypoints) {
                    std::string wpSet = wp.set.empty() ? "gui.chiyan_default" : wp.set;
                    if (wpSet != curActiveSet) continue; // 路径点管理列表中仅显示当前激活集合的路径点
                    if (s_wpTab != -1 && wp.dimId != s_wpTab) continue; // 维度标签筛选
                    if (!MapRenderState::waypointFolderFilter.empty()) {
                        if (MapRenderState::waypointFolderFilter == "__ROOT__") {
                            if (!wp.folder.empty()) continue; // 仅未分类
                        } else {
                            if (wp.folder != MapRenderState::waypointFolderFilter) continue; // 仅指定文件夹
                        }
                    }
                    if (!rawQuery.empty()) {
                        if (wpUseRegex) {
                            if (wpRegexInvalid) continue;
                            if (!std::regex_search(wp.name, wpRegex)) continue;
                        } else {
                            std::string lowerName = wp.name;
                            for (char& c : lowerName) { if (c >= 'A' && c <= 'Z') c += 32; }
                            if (lowerName.find(query) == std::string::npos) continue;
                        }
                    }
                    displayList.push_back(wp);
                }
            }
            if (wpRegexInvalid) {
                ImGui::TextColored(ImVec4(1.0f, 0.40f, 0.35f, 1.0f), "%s", LanguageManager::GetText("WP_SEARCH_REGEX_INVALID"));
            }

            // 排序计算：启用的路径点始终排在禁用的路径点之前，同状态下置顶项优先排前
            auto sortDisplayList = [&]() {
                std::stable_sort(displayList.begin(), displayList.end(), [&](const Waypoint& a, const Waypoint& b) {
                    if (a.enabled != b.enabled) return a.enabled > b.enabled; // 启用状态始终优先排在禁用之前
                    if (a.pinned != b.pinned) return a.pinned > b.pinned; // 置顶项优先排前
                    switch (MapRenderState::waypointSortMode) {
                        case 0: { // Time Desc: 时间 (最近)
                            uint64_t ca = a.createdAt ? a.createdAt : (uint64_t)a.order;
                            uint64_t cb = b.createdAt ? b.createdAt : (uint64_t)b.order;
                            if (ca != cb) return ca > cb;
                            return a.order < b.order;
                        }
                        case 1: { // Time Asc: 时间 (最远)
                            uint64_t ca = a.createdAt ? a.createdAt : (uint64_t)a.order;
                            uint64_t cb = b.createdAt ? b.createdAt : (uint64_t)b.order;
                            if (ca != cb) return ca < cb;
                            return a.order > b.order;
                        }
                        case 2: { // Name Asc: 名称升序 A-Z
                            std::string sa = a.name, sb = b.name;
                            for (char& c : sa) { if (c >= 'A' && c <= 'Z') c += 32; }
                            for (char& c : sb) { if (c >= 'A' && c <= 'Z') c += 32; }
                            return sa < sb;
                        }
                        case 3: { // Name Desc: 名称降序 Z-A
                            std::string sa = a.name, sb = b.name;
                            for (char& c : sa) { if (c >= 'A' && c <= 'Z') c += 32; }
                            for (char& c : sb) { if (c >= 'A' && c <= 'Z') c += 32; }
                            return sa > sb;
                        }
                        case 4:   // Dist Asc: 距离 (最近)
                        case 5: { // Dist Desc: 距离 (最远)
                            bool aSame = (a.dimId == MapRenderState::currentDimensionId);
                            bool bSame = (b.dimId == MapRenderState::currentDimensionId);
                            if (aSame != bSame) return aSame > bSame;
                            double da = (double)(a.x - g_playerBlockX) * (a.x - g_playerBlockX) + (double)(a.z - g_playerBlockZ) * (a.z - g_playerBlockZ);
                            double db = (double)(b.x - g_playerBlockX) * (b.x - g_playerBlockX) + (double)(b.z - g_playerBlockZ) * (b.z - g_playerBlockZ);
                            return (MapRenderState::waypointSortMode == 4) ? (da < db) : (da > db);
                        }
                        case 6: // Manual: 手动排序
                            return a.order < b.order;
                        case 7: { // Symbol: 首字母
                            unsigned char ca = a.name.empty() ? 0 : static_cast<unsigned char>(std::tolower(static_cast<unsigned char>(a.name[0])));
                            unsigned char cb = b.name.empty() ? 0 : static_cast<unsigned char>(std::tolower(static_cast<unsigned char>(b.name[0])));
                            if (ca != cb) return ca < cb;
                            return a.name < b.name;
                        }
                        case 8: { // Angle: 视角角距离
                            bool aSame = (a.dimId == MapRenderState::currentDimensionId);
                            bool bSame = (b.dimId == MapRenderState::currentDimensionId);
                            if (aSame != bSame) return aSame > bSame;
                            float yawRad = (g_playerYaw + 90.0f) * (3.14159265f / 180.0f);
                            auto angleDiff = [&](const Waypoint& w) {
                                float ang = std::atan2((float)(w.z - g_playerBlockZ), (float)(w.x - g_playerBlockX));
                                float d = std::fmod(ang - yawRad + 3.14159265f * 3.0f, 3.14159265f * 2.0f) - 3.14159265f;
                                return std::abs(d);
                            };
                            return angleDiff(a) < angleDiff(b);
                        }
                        default:
                            return a.createdAt > b.createdAt;
                    }
                });
                if (MapRenderState::waypointSortReversed) {
                    auto firstNormal = std::find_if(displayList.begin(), displayList.end(), [](const Waypoint& w) {
                        return w.enabled && !w.pinned;
                    });
                    auto endNormal = std::find_if(firstNormal, displayList.end(), [](const Waypoint& w) {
                        return !w.enabled;
                    });
                    std::reverse(firstNormal, endNormal);
                }
            };
            sortDisplayList();

            // 当前筛选结果是否已全部选中（用于全选/取消全选切换按钮）
            bool allDisplaySelected = !displayList.empty();
            if (allDisplaySelected) {
                for (const auto& wp : displayList) {
                    if (selectedIds.find(wp.id) == selectedIds.end()) {
                        allDisplaySelected = false;
                        break;
                    }
                }
            }

            // 多选工具栏（固定在列表上方，不随滚动条消失）
            {
                if (displayList.empty()) ImGui::BeginDisabled();
                // 未全选时显示蓝色“全选”，全部选中后切换为灰色“取消全选”
                if (allDisplaySelected) {
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.30f, 0.30f, 0.30f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.40f, 0.40f, 0.40f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.25f, 0.25f, 0.25f, 1.0f));
                } else {
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.25f, 0.32f, 0.38f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.35f, 0.45f, 0.52f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.20f, 0.28f, 0.34f, 1.0f));
                }
                const char* toggleSelectLabel = allDisplaySelected
                    ? LanguageManager::GetText("WP_DESELECT_ALL")
                    : LanguageManager::GetText("WP_SELECT_ALL");
                if (ImGui::Button(toggleSelectLabel, ImVec2(90.0f * curScale, 0))) {
                    if (allDisplaySelected) {
                        selectedIds.clear();
                    } else {
                        for (const auto& wp : displayList) {
                            selectedIds.insert(wp.id);
                        }
                    }
                }
                ImGui::PopStyleColor(3);

                // 一键全部启用 / 启用所选
                ImGui::SameLine();
                const bool hasSelected = !selectedIds.empty();
                const char* enableBtnLabel = hasSelected
                    ? LanguageManager::GetText("WP_ENABLE_SELECTED")
                    : LanguageManager::GetText("WP_ENABLE_ALL");
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.227f, 0.455f, 0.212f, 0.86f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.282f, 0.565f, 0.263f, 0.96f));
                ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.184f, 0.376f, 0.173f, 1.00f));
                if (ImGui::Button(enableBtnLabel)) {
                    if (hasSelected) {
                        WaypointManager::SetWaypointsEnabled(true, selectedIds);
                        for (auto& wp : displayList) {
                            if (selectedIds.count(wp.id) > 0) wp.enabled = true;
                        }
                    } else {
                        std::vector<std::string> ids;
                        ids.reserve(displayList.size());
                        for (const auto& wp : displayList) ids.push_back(wp.id);
                        WaypointManager::SetAllWaypointsEnabled(true, ids);
                        for (auto& wp : displayList) wp.enabled = true;
                    }
                    sortDisplayList();
                    MapRenderState::TriggerMinimapToast(LanguageManager::GetText("TOAST_WP_ALL_ENABLED"));
                }
                ImGui::PopStyleColor(3);
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("%s", LanguageManager::GetText("WP_ENABLE_ALL_TIP"));
                }

                // 一键全部禁用 / 禁用所选
                ImGui::SameLine();
                const char* disableBtnLabel = hasSelected
                    ? LanguageManager::GetText("WP_DISABLE_SELECTED")
                    : LanguageManager::GetText("WP_DISABLE_ALL");
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.30f, 0.32f, 0.36f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.38f, 0.40f, 0.45f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.24f, 0.25f, 0.29f, 1.0f));
                if (ImGui::Button(disableBtnLabel)) {
                    if (hasSelected) {
                        WaypointManager::SetWaypointsEnabled(false, selectedIds);
                        for (auto& wp : displayList) {
                            if (selectedIds.count(wp.id) > 0) wp.enabled = false;
                        }
                    } else {
                        std::vector<std::string> ids;
                        ids.reserve(displayList.size());
                        for (const auto& wp : displayList) ids.push_back(wp.id);
                        WaypointManager::SetAllWaypointsEnabled(false, ids);
                        for (auto& wp : displayList) wp.enabled = false;
                    }
                    sortDisplayList();
                    MapRenderState::TriggerMinimapToast(LanguageManager::GetText("TOAST_WP_ALL_DISABLED"));
                }
                ImGui::PopStyleColor(3);
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("%s", LanguageManager::GetText("WP_DISABLE_ALL_TIP"));
                }

                if (displayList.empty()) ImGui::EndDisabled();

                if (!selectedIds.empty()) {
                    ImGui::SameLine();
                    char delBuf[128];
                    snprintf(delBuf, sizeof(delBuf), LanguageManager::GetText("WP_DELETE_SELECTED"), (int)selectedIds.size());
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.75f, 0.18f, 0.18f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.85f, 0.28f, 0.28f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.65f, 0.12f, 0.12f, 1.0f));
                    if (ImGui::Button(delBuf)) {
                        bulkDeleteTriggered = true;
                    }
                    ImGui::PopStyleColor(3);
                }

                size_t delCount = WaypointManager::GetDeletedWaypointCount();
                if (delCount > 0) {
                    ImGui::SameLine();
                    char restoreBtnBuf[128];
                    snprintf(restoreBtnBuf, sizeof(restoreBtnBuf), LanguageManager::GetText("RESTORE_WP_BTN"), (int)delCount);
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.22f, 0.48f, 0.32f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.30f, 0.58f, 0.40f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.18f, 0.40f, 0.26f, 1.0f));
                    if (ImGui::Button(restoreBtnBuf)) {
                        WaypointManager::RestoreLastDeletedWaypoint();
                    }
                    ImGui::PopStyleColor(3);
                    if (ImGui::IsItemHovered()) {
                        std::string lastDelName = WaypointManager::GetLastDeletedWaypointName();
                        ImGui::SetTooltip(LanguageManager::GetText("RESTORE_WP_TIP"), lastDelName.c_str());
                    }
                }
            }
            ImGui::Separator();

            // 可滚动列表区：工具栏固定在其上方，仅列表内容随滚动条滚动
            ImGui::BeginChild("WPListScroll", ImVec2(0, 0), false);

            // 渲染排序后的路径点列表
            for (size_t idx = 0; idx < displayList.size(); ++idx) {
                const auto& wp = displayList[idx];

                // 首个禁用的路径点前绘制分割过渡线
                if (idx > 0 && !wp.enabled && displayList[idx - 1].enabled) {
                    ImGui::Spacing();
                    ImGui::Separator();
                    ImGui::Spacing();
                }

                ImGui::PushID(wp.id.c_str());
                float rowBaseY = ImGui::GetCursorPosY();
                // Lamium 风格行悬停高亮底色与绿色边框
                {
                    ImDrawList* rdl = ImGui::GetWindowDrawList();
                    ImVec2 rMin = ImGui::GetCursorScreenPos();
                    ImVec2 rMax(rMin.x + ImGui::GetContentRegionAvail().x, rMin.y + 28.0f * curScale);
                    ImVec2 mp = ImGui::GetIO().MousePos;
                    if (ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) &&
                        mp.x >= rMin.x && mp.x <= rMax.x && mp.y >= rMin.y && mp.y <= rMax.y) {
                        rdl->AddRectFilled(ImVec2(rMin.x, rMin.y - 2.0f * curScale), ImVec2(rMax.x, rMax.y), IM_COL32(54, 96, 52, 95));
                        rdl->AddRect(ImVec2(rMin.x, rMin.y - 2.0f * curScale), ImVec2(rMax.x, rMax.y), IM_COL32(102, 212, 86, 220), 0.0f, 0, 1.2f);
                    }
                }

                // 多选复选框
                bool isSelected = selectedIds.count(wp.id) > 0;
                if (ImGui::Checkbox("##msel", &isSelected)) {
                    if (isSelected) selectedIds.insert(wp.id);
                    else selectedIds.erase(wp.id);
                }
                ImGui::SameLine();

                // 上移/下移手动排序按钮 (▲ / ▼) - 限制在同状态（同启用且同置顶）分区内移动
                {
                    bool canUp = (idx > 0 && displayList[idx - 1].enabled == wp.enabled && displayList[idx - 1].pinned == wp.pinned);
                    if (!canUp) ImGui::BeginDisabled();
                    if (ImGui::Button("\xe2\x96\xb2##Up", ImVec2(20.0f * curScale, 24.0f * curScale))) { // ▲ U+25B2
                        toSwapId1 = wp.id;
                        toSwapId2 = displayList[idx - 1].id;
                        MapRenderState::waypointSortMode = 6; // 自动切入手动排序模式
                    }
                    if (!canUp) ImGui::EndDisabled();
                    else if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", LanguageManager::GetText("WP_MOVE_UP"));
                    ImGui::SameLine();

                    bool canDown = (idx + 1 < displayList.size() && displayList[idx + 1].enabled == wp.enabled && displayList[idx + 1].pinned == wp.pinned);
                    if (!canDown) ImGui::BeginDisabled();
                    if (ImGui::Button("\xe2\x96\xbc##Down", ImVec2(20.0f * curScale, 24.0f * curScale))) { // ▼ U+25BC
                        toSwapId1 = wp.id;
                        toSwapId2 = displayList[idx + 1].id;
                        MapRenderState::waypointSortMode = 6; // 自动切入手动排序模式
                    }
                    if (!canDown) ImGui::EndDisabled();
                    else if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", LanguageManager::GetText("WP_MOVE_DOWN"));
                    ImGui::SameLine();
                }

                // 置顶切换按钮 (★ / ☆)
                if (wp.pinned) {
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.85f, 0.65f, 0.15f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.95f, 0.75f, 0.25f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.75f, 0.55f, 0.10f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
                    if (ImGui::Button("\xe2\x98\x85##Pin", ImVec2(24.0f * curScale, 24.0f * curScale))) { // ★ U+2605
                        toTogglePin = wp.id;
                    }
                    ImGui::PopStyleColor(4);
                    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", LanguageManager::GetText("WP_UNPIN"));
                } else {
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.24f, 0.28f, 0.32f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.34f, 0.38f, 0.42f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.18f, 0.22f, 0.26f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.6f, 0.6f, 0.6f, 1.0f));
                    if (ImGui::Button("\xe2\x98\x86##Pin", ImVec2(24.0f * curScale, 24.0f * curScale))) { // ☆ U+2606
                        toTogglePin = wp.id;
                    }
                    ImGui::PopStyleColor(4);
                    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", LanguageManager::GetText("WP_PIN"));
                }
                ImGui::SameLine();

                // 颜色预览块 (支持拖拽放置目标与拖拽源)
                ImGui::ColorButton("##color", ImVec4(wp.r, wp.g, wp.b, 1.0f), ImGuiColorEditFlags_NoTooltip, ImVec2(24.0f * curScale, 24.0f * curScale));
                
                // 拖拽重排交互: 仅限在同启用状态分区内重排
                if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceAllowNullID)) {
                    ImGui::SetDragDropPayload("WP_DND_ROW", wp.id.c_str(), wp.id.size() + 1);
                    ImGui::Text("%s: %s", LanguageManager::GetText("WP_SORT_MANUAL"), wp.name.c_str());
                    ImGui::EndDragDropSource();
                }
                if (ImGui::BeginDragDropTarget()) {
                    if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("WP_DND_ROW")) {
                        const char* srcId = (const char*)payload->Data;
                        if (srcId && wp.id != srcId) {
                            auto itSrc = std::find_if(displayList.begin(), displayList.end(), [&](const Waypoint& w) { return w.id == srcId; });
                            if (itSrc != displayList.end() && itSrc->enabled == wp.enabled) {
                                toMoveSrc = srcId;
                                toMoveTgt = wp.id;
                                MapRenderState::waypointSortMode = 6; // 自动切入手动排序模式
                            }
                        }
                    }
                    ImGui::EndDragDropTarget();
                }
                ImGui::SameLine();
                
                float winWidth = ImGui::GetWindowWidth();
                float buttonsStartX = winWidth - 295.0f * curScale;

                // 准备坐标与距离文本
                char coordBuf[128];
                if (wp.dimId == MapRenderState::currentDimensionId) {
                    double dDist = std::sqrt((double)(wp.x - g_playerBlockX) * (wp.x - g_playerBlockX) + (double)(wp.z - g_playerBlockZ) * (wp.z - g_playerBlockZ));
                    int kmThresh = MapRenderState::waypointDistanceKmThreshold;
                    int kmPrec = std::clamp(MapRenderState::waypointDistancePrecision, 0, 2);
                    char distPart[32];
                    if (kmThresh > 0 && dDist >= (double)kmThresh) {
                        char fmtBuf[16];
                        snprintf(fmtBuf, sizeof(fmtBuf), " (%%.%dfkm)", kmPrec);
                        snprintf(distPart, sizeof(distPart), fmtBuf, dDist / 1000.0);
                    } else {
                        snprintf(distPart, sizeof(distPart), " (%.0fm)", dDist);
                    }
                    if (MapRenderState::hideWaypointCoords) {
                        snprintf(coordBuf, sizeof(coordBuf), "X:*** Y:*** Z:***%s", distPart);
                    } else {
                        snprintf(coordBuf, sizeof(coordBuf), "X:%d Y:%d Z:%d%s", wp.x, wp.y, wp.z, distPart);
                    }
                } else {
                    if (MapRenderState::hideWaypointCoords) {
                        snprintf(coordBuf, sizeof(coordBuf), "X:*** Y:*** Z:***");
                    } else {
                        snprintf(coordBuf, sizeof(coordBuf), "X:%d Y:%d Z:%d", wp.x, wp.y, wp.z);
                    }
                }
                float coordTextWidth = ImGui::CalcTextSize(coordBuf).x;
                float coordStartX = buttonsStartX - coordTextWidth - 14.0f * curScale;

                // 准备文件夹徽章与维度标签
                char folderBuf[128] = "";
                float folderWidth = 0.0f;
                bool isFolderTruncated = false;
                if (!wp.folder.empty() && MapRenderState::waypointFolderFilter.empty()) {
                    std::string dispFolder = TruncateTextToWidth(wp.folder, 80.0f * curScale, isFolderTruncated);
                    snprintf(folderBuf, sizeof(folderBuf), "[%s]", dispFolder.c_str());
                    folderWidth = ImGui::CalcTextSize(folderBuf).x + 8.0f * curScale;
                }

                bool wpInCave = IsOverworldWaypointInCave(wp);
                char dimBuf[64];
                if (wp.dimId == 0) {
                    const char* layerLabel = LanguageManager::GetText(wpInCave ? "DIM_CAVE" : "DIM_SURFACE");
                    snprintf(dimBuf, sizeof(dimBuf), "[%s·%s]", LanguageManager::GetText("WP_TAB_OVERWORLD"), layerLabel);
                } else {
                    const char* dimLabel = LanguageManager::GetText(
                        wp.dimId == 1 ? "WP_TAB_NETHER" : "WP_TAB_END");
                    snprintf(dimBuf, sizeof(dimBuf), "[%s]", dimLabel);
                }
                float dimWidth = ImGui::CalcTextSize(dimBuf).x + 8.0f * curScale;

                char tempBuf[64] = "";
                float tempWidth = 0.0f;
                if (wp.isTemporary) {
                    snprintf(tempBuf, sizeof(tempBuf), "[%s]", LanguageManager::GetText("TEMP_WAYPOINT_NAME"));
                    tempWidth = ImGui::CalcTextSize(tempBuf).x + 8.0f * curScale;
                }

                // 动态计算名称区域可用最大像素宽度；当单行放不下名称+标签+坐标时自动切换为两行布局，防止高缩放下文字重叠
                float nameStartX = ImGui::GetCursorPosX();
                float minNameW = 48.0f * curScale;
                float requiredSingleLineW = minNameW + folderWidth + dimWidth + tempWidth + coordTextWidth + 24.0f * curScale;
                bool useTwoLineLayout = (nameStartX + requiredSingleLineW > buttonsStartX);

                float maxLeftRightX = useTwoLineLayout ? (buttonsStartX - 10.0f * curScale) : (coordStartX - 10.0f * curScale);
                float totalAvailForName = maxLeftRightX - nameStartX - folderWidth - dimWidth - tempWidth;
                if (totalAvailForName < 24.0f * curScale) totalAvailForName = 24.0f * curScale;

                bool isNameTruncated = false;
                std::string displayName = TruncateTextToWidth(wp.name, totalAvailForName, isNameTruncated);

                // 名称展示（禁用状态浅灰半透明虚化，置顶项目微金高亮，超长截断并悬停显示完整名称）
                ImGui::SetCursorPosY(rowBaseY + 4.0f * curScale);
                ImFont* wpNameFont = PickFontForText(wp.name.c_str());
                bool pushedWpNameFont = (wpNameFont != nullptr && wpNameFont != ImGui::GetFont());
                if (pushedWpNameFont) ImGui::PushFont(wpNameFont, 0.0f);
                if (!wp.enabled) {
                    ImGui::TextColored(ImVec4(0.55f, 0.55f, 0.60f, 0.70f), "%s", displayName.c_str());
                } else if (wp.pinned) {
                    ImGui::TextColored(ImVec4(1.0f, 0.88f, 0.35f, 1.0f), "%s", displayName.c_str());
                } else if (wp.isTemporary) {
                    ImGui::TextColored(ImVec4(0.2f, 0.95f, 1.0f, 1.0f), "%s", displayName.c_str());
                } else {
                    ImGui::Text("%s", displayName.c_str());
                }
                if (pushedWpNameFont) ImGui::PopFont();
                if (isNameTruncated && ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("%s", wp.name.c_str());
                }

                // 临时路径点归属徽章
                if (tempWidth > 0.0f) {
                    ImGui::SameLine();
                    ImGui::SetCursorPosY(rowBaseY + 4.0f * curScale);
                    ImGui::TextColored(ImVec4(0.0f, 0.90f, 1.0f, 1.0f), "%s", tempBuf);
                }

                // 文件夹归属徽章（在全文件夹视图或未分类视图时明确标注归属）
                if (folderWidth > 0.0f) {
                    ImGui::SameLine();
                    ImGui::SetCursorPosY(rowBaseY + 4.0f * curScale);
                    ImGui::TextColored(ImVec4(0.35f, 0.75f, 1.0f, 1.0f), "%s", folderBuf);
                    if (isFolderTruncated && ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s: %s", LanguageManager::GetText("WP_FOLDER"), wp.folder.c_str());
                    }
                }

                // 维度标注：显示主世界·地表 / 主世界·洞穴 / 下界 / 末地
                {
                    ImVec4 dimCol;
                    if (wp.dimId == 1) {
                        dimCol = ImVec4(0.90f, 0.45f, 0.40f, 1.0f);
                    } else if (wp.dimId == 2) {
                        dimCol = ImVec4(0.70f, 0.55f, 0.90f, 1.0f);
                    } else {
                        dimCol = wpInCave ? ImVec4(0.35f, 0.80f, 0.85f, 1.0f) : ImVec4(0.45f, 0.80f, 0.45f, 1.0f);
                    }
                    ImGui::SameLine();
                    ImGui::SetCursorPosY(rowBaseY + 4.0f * curScale);
                    ImGui::TextColored(dimCol, "%s", dimBuf);
                }

                // Ambiguous Y 检测徽标
                {
                    const char* ambKey = nullptr;
                    if (wp.dimId == 0 && (wp.y < -64 || wp.y > 320)) {
                        ambKey = "WP_AMBIGUOUS_Y_RANGE";
                    } else if (wp.dimId == 1 && (wp.y <= 0 || wp.y >= 128)) {
                        ambKey = "WP_AMBIGUOUS_Y_NETHER";
                    } else if (wp.dimId == 2 && (wp.y < 0 || wp.y > 256)) {
                        ambKey = "WP_AMBIGUOUS_Y_RANGE";
                    } else if (wp.y == 320) {
                        ambKey = "WP_AMBIGUOUS_Y_PLACEHOLDER";
                    }
                    if (ambKey != nullptr) {
                        ImGui::SameLine();
                        ImGui::SetCursorPosY(rowBaseY + 4.0f * curScale);
                        ImGui::TextColored(ImVec4(1.0f, 0.78f, 0.25f, 1.0f), "[Y?]");
                        if (ImGui::IsItemHovered()) {
                            ImGui::SetTooltip("%s", LanguageManager::GetText(ambKey));
                        }
                    }
                }

                // 记录上一项真实右边界（TextColored 会换行重置 GetCursorPosX）
                float afterBadgesX = ImGui::GetItemRectMax().x - ImGui::GetWindowPos().x + ImGui::GetScrollX();

                // 单行模式下在按钮左侧绘制坐标与距离；若空间仍不足则回退到不重叠位置并截断
                if (!useTwoLineLayout) {
                    float drawCoordX = std::max(coordStartX, afterBadgesX + 10.0f * curScale);
                    ImGui::SameLine(drawCoordX);
                    ImGui::SetCursorPosY(rowBaseY + 4.0f * curScale);
                    ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f), "%s", coordBuf);
                }

                // “显示”开关：Lamium 风格方形滑动开关（绿轨=显示，灰轨=隐藏）
                ImGui::SameLine(buttonsStartX);
                ImGui::SetCursorPosY(rowBaseY + 3.0f * curScale);
                {
                    const bool visOn = wp.enabled;
                    const float tW = 30.0f * curScale;
                    const float tH = 16.0f * curScale;
                    ImVec2 tPos = ImGui::GetCursorScreenPos();
                    ImDrawList* btnDraw = ImGui::GetWindowDrawList();
                    if (ImGui::InvisibleButton("##WPVisToggle", ImVec2(tW, tH))) {
                        toToggleEnabled = wp.id;
                    }
                    bool tHov = ImGui::IsItemHovered();
                    ImU32 trackCol = visOn ? IM_COL32(68, 168, 64, 255) : IM_COL32(68, 72, 76, 255);
                    ImU32 bdrCol = tHov ? IM_COL32(102, 212, 86, 240) : IM_COL32(36, 40, 42, 240);
                    btnDraw->AddRectFilled(tPos, ImVec2(tPos.x + tW, tPos.y + tH), trackCol);
                    btnDraw->AddRect(tPos, ImVec2(tPos.x + tW, tPos.y + tH), bdrCol, 0.0f, 0, 1.0f);
                    float thumbW = std::floor(tW * 0.48f);
                    float tx = visOn ? (tPos.x + tW - thumbW - 1.0f) : (tPos.x + 1.0f);
                    btnDraw->AddRectFilled(ImVec2(tx, tPos.y + 1.0f), ImVec2(tx + thumbW, tPos.y + tH - 1.0f),
                                           visOn ? IM_COL32(242, 252, 242, 255) : IM_COL32(218, 222, 226, 255));
                    if (tHov) {
                        ImGui::SetTooltip("%s", LanguageManager::GetText("WP_VIS_TOGGLE_TIP"));
                    }
                }
                ImGui::SetCursorPosY(rowBaseY);

                ImGui::SameLine(winWidth - 255.0f * curScale);
                // 在全屏大地图上定位到该路径点（⚑ 小按钮）
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.165f, 0.195f, 0.180f, 0.92f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.227f, 0.455f, 0.212f, 0.90f));
                ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.184f, 0.376f, 0.173f, 1.00f));
                if (ImGui::Button("\u2691##WPLocate", ImVec2(30.0f * curScale, 0))) {
                    triggerLocate = true;
                    locateX = wp.x;
                    locateZ = wp.z;
                    locateDim = wp.dimId;
                    locateIsCave = (wp.dimId == 0) ? (wpInCave ? 1 : 0) : -1;
                }
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("%s", LanguageManager::GetText("WP_LOCATE_ON_MAP"));
                }
                ImGui::PopStyleColor(3);

                ImGui::SameLine(winWidth - 220.0f * curScale);
                // 在聊天框一键分享路径点（➤ 小按钮）
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.165f, 0.185f, 0.205f, 0.92f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.235f, 0.365f, 0.485f, 0.95f));
                ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.180f, 0.280f, 0.380f, 1.00f));
                if (ImGui::Button("\xe2\x9e\xa4##WPShare", ImVec2(30.0f * curScale, 0))) {
                    ShareWaypointInChat(wp);
                }
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("%s", LanguageManager::GetText("SHARE_WP"));
                }
                ImGui::PopStyleColor(3);

                ImGui::SameLine(winWidth - 185.0f * curScale);
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.190f, 0.180f, 0.155f, 0.92f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.560f, 0.420f, 0.140f, 0.92f));
                ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.450f, 0.330f, 0.100f, 1.00f));
                if (ImGui::Button(LanguageManager::GetText("EDIT_WP"), ImVec2(55.0f * curScale, 0))) {
                    uiEditId = wp.id;
                    uiTriggerEdit = true;
                }
                ImGui::PopStyleColor(3);

                ImGui::SameLine(winWidth - 125.0f * curScale);
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.155f, 0.195f, 0.210f, 0.92f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.190f, 0.460f, 0.540f, 0.95f));
                ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.140f, 0.360f, 0.430f, 1.00f));
                if (ImGui::Button(LanguageManager::GetText("WP_LIST_TELEPORT"), ImVec2(45.0f * curScale, 0))) {
                    std::string activeMap = MultiworldManager::GetActiveMapId();
                    std::string targetMap = WaypointManager::GetCurrentMapId();
                    if (!MultiworldManager::AreMapsConnected(activeMap, targetMap)) {
                        MapRenderState::showTeleportNotConnectedWarning = true;
                    } else {
                        MapRenderState::tpTargetX = (float)wp.x + 0.5f;
                        MapRenderState::tpTargetY = (float)wp.y; 
                        MapRenderState::tpTargetZ = (float)wp.z + 0.5f;
                        MapRenderState::tpTargetDim = wp.dimId;
                        MapRenderState::triggerTeleport.store(true);
                        triggerTp = true;
                    }
                }
                ImGui::PopStyleColor(3);

                ImGui::SameLine(winWidth - 75.0f * curScale);
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.210f, 0.150f, 0.150f, 0.92f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.620f, 0.210f, 0.200f, 0.95f));
                ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.490f, 0.150f, 0.140f, 1.00f));
                if (ImGui::Button(LanguageManager::GetText("WP_LIST_DELETE"), ImVec2(45.0f * curScale, 0))) {
                    toDelete = wp.id;
                }
                ImGui::PopStyleColor(3);

                if (useTwoLineLayout) {
                    ImGui::SetCursorPosX(nameStartX);
                    ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f), "%s", coordBuf);
                }

                ImGui::PopID();
                ImGui::Separator();
            }
            ImGui::EndChild(); // WPListScroll：仅列表区滚动，工具栏保持固定

            // 交互处理：批量删除、单个删除、置顶切换、显示状态切换、手动排序交换与拖拽
            if (bulkDeleteTriggered && !selectedIds.empty()) {
                WaypointManager::RemoveWaypoints(selectedIds);
                selectedIds.clear();
            } else if (!toDelete.empty()) {
                WaypointManager::RemoveWaypoint(toDelete);
                selectedIds.erase(toDelete);  // 清理已删除路径点的选中状态
                WaypointManager::SaveWaypoints();
            }
            if (!toTogglePin.empty()) {
                WaypointManager::ToggleWaypointPin(toTogglePin);
            }
            if (!toToggleEnabled.empty()) {
                WaypointManager::ToggleWaypoint(toToggleEnabled);
                WaypointManager::SaveWaypoints();
            }
            if (!toSwapId1.empty() && !toSwapId2.empty()) {
                WaypointManager::SwapWaypointOrder(toSwapId1, toSwapId2);
            }
            if (!toMoveSrc.empty() && !toMoveTgt.empty()) {
                WaypointManager::MoveWaypointToIndex(toMoveSrc, toMoveTgt);
            }
            
            if (triggerTp) {
                if (embedded) MapRenderState::CloseUnifiedSettings();
                MapRenderState::showWaypointUI = false;
                MapRenderState::showBigMap = false;
            }

            // [新增] 关闭管理器并打开全屏大地图，切到路径点所在维度并将视野居中到该点。
            // 偏移公式与种子地图 CenterSeedMapOnMarker 一致：offset = -(目标世界坐标 - 玩家平滑坐标) * zoom
            if (triggerLocate) {
                HopCameraTo(locateDim, (float)locateX + 0.5f, (float)locateZ + 0.5f, g_smoothPX, g_smoothPZ, locateIsCave);
                if (embedded) MapRenderState::CloseUnifiedSettings();
                MapRenderState::showWaypointUI = false;
            }
            
            ImGui::EndChild();

            // 调用 UI 列表专属重命名弹窗模块
            RenderEditModal((std::string(LanguageManager::GetText("EDIT_WP_TITLE")) + "##ModalUIEdit").c_str(), uiEditId, uiTriggerEdit);

            // 新建文件夹弹窗
            if (showNewFolderPopup) ImGui::OpenPopup(LanguageManager::GetText("WP_FOLDER_NEW"));
            if (ImGui::BeginPopupModal(LanguageManager::GetText("WP_FOLDER_NEW"), &showNewFolderPopup, ImGuiWindowFlags_AlwaysAutoResize)) {
                if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
                    showNewFolderPopup = false;
                    ImGui::CloseCurrentPopup();
                    NativeIME::Close();
                }
                static char fNameBuf[128] = "";
                if (ImGui::IsWindowAppearing()) { fNameBuf[0] = '\0'; }
                ImGui::Text("%s:", LanguageManager::GetText("WP_FOLDER_NAME"));
                ImGui::PushItemWidth(210.0f * curScale);
                bool enterFolder = InputTextWithIME("##NewFolderName", fNameBuf, sizeof(fNameBuf), ImGuiInputTextFlags_EnterReturnsTrue);
                ImGui::PopItemWidth();
                ImGui::Spacing();
                if (ImGui::Button(LanguageManager::GetText("WP_SAVE"), ImVec2(100.0f * curScale, 0)) || enterFolder) {
                    if (fNameBuf[0] != '\0') {
                        WaypointManager::AddFolder(fNameBuf);
                        MapRenderState::waypointFolderFilter = fNameBuf;
                    }
                    showNewFolderPopup = false;
                    ImGui::CloseCurrentPopup();
                    NativeIME::Close();
                }
                ImGui::SameLine();
                if (ImGui::Button(LanguageManager::GetText("WP_CANCEL"), ImVec2(100.0f * curScale, 0))) {
                    showNewFolderPopup = false;
                    ImGui::CloseCurrentPopup();
                    NativeIME::Close();
                }
                ImGui::EndPopup();
            }

            // 重命名文件夹弹窗
            if (showRenameFolderPopup) ImGui::OpenPopup(LanguageManager::GetText("WP_FOLDER_RENAME"));
            if (ImGui::BeginPopupModal(LanguageManager::GetText("WP_FOLDER_RENAME"), &showRenameFolderPopup, ImGuiWindowFlags_AlwaysAutoResize)) {
                if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
                    showRenameFolderPopup = false;
                    ImGui::CloseCurrentPopup();
                    NativeIME::Close();
                }
                static char rNameBuf[128] = "";
                if (ImGui::IsWindowAppearing()) {
                    snprintf(rNameBuf, sizeof(rNameBuf), "%s", MapRenderState::waypointFolderFilter.c_str());
                }
                ImGui::Text("%s:", LanguageManager::GetText("WP_FOLDER_NAME"));
                ImGui::PushItemWidth(210.0f * curScale);
                bool enterRenameFolder = InputTextWithIME("##RenameFolderName", rNameBuf, sizeof(rNameBuf), ImGuiInputTextFlags_EnterReturnsTrue);
                ImGui::PopItemWidth();
                ImGui::Spacing();
                if (ImGui::Button(LanguageManager::GetText("WP_SAVE"), ImVec2(100.0f * curScale, 0)) || enterRenameFolder) {
                    if (rNameBuf[0] != '\0' && MapRenderState::waypointFolderFilter != rNameBuf) {
                        WaypointManager::RenameFolder(MapRenderState::waypointFolderFilter, rNameBuf);
                        MapRenderState::waypointFolderFilter = rNameBuf;
                    }
                    showRenameFolderPopup = false;
                    ImGui::CloseCurrentPopup();
                    NativeIME::Close();
                }
                ImGui::SameLine();
                if (ImGui::Button(LanguageManager::GetText("WP_CANCEL"), ImVec2(100.0f * curScale, 0))) {
                    showRenameFolderPopup = false;
                    ImGui::CloseCurrentPopup();
                    NativeIME::Close();
                }
                ImGui::EndPopup();
            }

            // 删除文件夹弹窗
            if (showDeleteFolderPopup) ImGui::OpenPopup(LanguageManager::GetText("WP_FOLDER_DELETE"));
            if (ImGui::BeginPopupModal(LanguageManager::GetText("WP_FOLDER_DELETE"), &showDeleteFolderPopup, ImGuiWindowFlags_AlwaysAutoResize)) {
                if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
                    showDeleteFolderPopup = false;
                    ImGui::CloseCurrentPopup();
                }
                char warnMsg[256];
                snprintf(warnMsg, sizeof(warnMsg), LanguageManager::GetText("WP_FOLDER_CONFIRM_DELETE"), MapRenderState::waypointFolderFilter.c_str());
                ImGui::TextWrapped("%s", warnMsg);
                ImGui::Spacing();
                if (ImGui::Button(LanguageManager::GetText("CONFIRM_DELETE"), ImVec2(120.0f * curScale, 0))) {
                    WaypointManager::DeleteFolder(MapRenderState::waypointFolderFilter);
                    MapRenderState::waypointFolderFilter = "";
                    showDeleteFolderPopup = false;
                    ImGui::CloseCurrentPopup();
                }
                ImGui::SameLine();
                if (ImGui::Button(LanguageManager::GetText("WP_CANCEL"), ImVec2(120.0f * curScale, 0))) {
                    showDeleteFolderPopup = false;
                    ImGui::CloseCurrentPopup();
                }
                ImGui::EndPopup();
            }

            // 新建集合弹窗
            if (showNewSetPopup) ImGui::OpenPopup(LanguageManager::GetText("WP_SET_NEW"));
            if (ImGui::BeginPopupModal(LanguageManager::GetText("WP_SET_NEW"), &showNewSetPopup, ImGuiWindowFlags_AlwaysAutoResize)) {
                if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
                    showNewSetPopup = false;
                    ImGui::CloseCurrentPopup();
                    NativeIME::Close();
                }
                static char sNameBuf[128] = "";
                if (ImGui::IsWindowAppearing()) { sNameBuf[0] = '\0'; }
                ImGui::Text("%s:", LanguageManager::GetText("WP_SET_NAME"));
                ImGui::PushItemWidth(210.0f * curScale);
                bool enterNewSet = InputTextWithIME("##NewSetName", sNameBuf, sizeof(sNameBuf), ImGuiInputTextFlags_EnterReturnsTrue);
                ImGui::PopItemWidth();
                ImGui::Spacing();
                if (ImGui::Button(LanguageManager::GetText("WP_SAVE"), ImVec2(100.0f * curScale, 0)) || enterNewSet) {
                    if (sNameBuf[0] != '\0') {
                        WaypointManager::AddWaypointSet(sNameBuf);
                        WaypointManager::SetCurrentWaypointSet(sNameBuf);
                        LanguageManager::SaveConfig();
                    }
                    showNewSetPopup = false;
                    ImGui::CloseCurrentPopup();
                    NativeIME::Close();
                }
                ImGui::SameLine();
                if (ImGui::Button(LanguageManager::GetText("WP_CANCEL"), ImVec2(100.0f * curScale, 0))) {
                    showNewSetPopup = false;
                    ImGui::CloseCurrentPopup();
                    NativeIME::Close();
                }
                ImGui::EndPopup();
            }

            // 重命名集合弹窗
            if (showRenameSetPopup) ImGui::OpenPopup(LanguageManager::GetText("WP_SET_RENAME"));
            if (ImGui::BeginPopupModal(LanguageManager::GetText("WP_SET_RENAME"), &showRenameSetPopup, ImGuiWindowFlags_AlwaysAutoResize)) {
                if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
                    showRenameSetPopup = false;
                    ImGui::CloseCurrentPopup();
                    NativeIME::Close();
                }
                static char srNameBuf[128] = "";
                if (ImGui::IsWindowAppearing()) {
                    snprintf(srNameBuf, sizeof(srNameBuf), "%s", WaypointManager::GetCurrentWaypointSet().c_str());
                }
                ImGui::Text("%s:", LanguageManager::GetText("WP_SET_NAME"));
                ImGui::PushItemWidth(210.0f * curScale);
                bool enterRenameSet = InputTextWithIME("##RenameSetName", srNameBuf, sizeof(srNameBuf), ImGuiInputTextFlags_EnterReturnsTrue);
                ImGui::PopItemWidth();
                ImGui::Spacing();
                if (ImGui::Button(LanguageManager::GetText("WP_SAVE"), ImVec2(100.0f * curScale, 0)) || enterRenameSet) {
                    std::string curSet = WaypointManager::GetCurrentWaypointSet();
                    if (srNameBuf[0] != '\0' && curSet != srNameBuf && curSet != "gui.chiyan_default") {
                        WaypointManager::RenameWaypointSet(curSet, srNameBuf);
                        WaypointManager::SetCurrentWaypointSet(srNameBuf);
                        LanguageManager::SaveConfig();
                    }
                    showRenameSetPopup = false;
                    ImGui::CloseCurrentPopup();
                    NativeIME::Close();
                }
                ImGui::SameLine();
                if (ImGui::Button(LanguageManager::GetText("WP_CANCEL"), ImVec2(100.0f * curScale, 0))) {
                    showRenameSetPopup = false;
                    ImGui::CloseCurrentPopup();
                    NativeIME::Close();
                }
                ImGui::EndPopup();
            }

            // 删除集合弹窗
            if (showDeleteSetPopup) ImGui::OpenPopup(LanguageManager::GetText("WP_SET_DELETE"));
            if (ImGui::BeginPopupModal(LanguageManager::GetText("WP_SET_DELETE"), &showDeleteSetPopup, ImGuiWindowFlags_AlwaysAutoResize)) {
                if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
                    showDeleteSetPopup = false;
                    ImGui::CloseCurrentPopup();
                }
                std::string curSet = WaypointManager::GetCurrentWaypointSet();
                char warnMsg[256];
                snprintf(warnMsg, sizeof(warnMsg), LanguageManager::GetText("WP_SET_CONFIRM_DELETE"), WaypointManager::GetWaypointSetDisplayName(curSet).c_str());
                ImGui::TextWrapped("%s", warnMsg);
                ImGui::Spacing();
                if (ImGui::Button(LanguageManager::GetText("CONFIRM_DELETE"), ImVec2(120.0f * curScale, 0))) {
                    WaypointManager::DeleteWaypointSet(curSet);
                    LanguageManager::SaveConfig();
                    showDeleteSetPopup = false;
                    ImGui::CloseCurrentPopup();
                }
                ImGui::SameLine();
                if (ImGui::Button(LanguageManager::GetText("WP_CANCEL"), ImVec2(120.0f * curScale, 0))) {
                    showDeleteSetPopup = false;
                    ImGui::CloseCurrentPopup();
                }
                ImGui::EndPopup();
            }

            // 清空当前集合弹窗
            if (showClearSetPopup) ImGui::OpenPopup(LanguageManager::GetText("WP_SET_CLEAR"));
            if (ImGui::BeginPopupModal(LanguageManager::GetText("WP_SET_CLEAR"), &showClearSetPopup, ImGuiWindowFlags_AlwaysAutoResize)) {
                if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
                    showClearSetPopup = false;
                    ImGui::CloseCurrentPopup();
                }
                std::string curSet = WaypointManager::GetCurrentWaypointSet();
                char warnMsg[256];
                snprintf(warnMsg, sizeof(warnMsg), LanguageManager::GetText("WP_SET_CONFIRM_CLEAR"), WaypointManager::GetWaypointSetDisplayName(curSet).c_str());
                ImGui::TextWrapped("%s", warnMsg);
                ImGui::Spacing();
                if (ImGui::Button(LanguageManager::GetText("CONFIRM_DELETE"), ImVec2(120.0f * curScale, 0))) {
                    WaypointManager::ClearWaypointSet(curSet);
                    selectedIds.clear();
                    showClearSetPopup = false;
                    ImGui::CloseCurrentPopup();
                }
                ImGui::SameLine();
                if (ImGui::Button(LanguageManager::GetText("WP_CANCEL"), ImVec2(120.0f * curScale, 0))) {
                    showClearSetPopup = false;
                    ImGui::CloseCurrentPopup();
                }
                ImGui::EndPopup();
            }

            // 批量转移路径点至其他集合弹窗
            if (showTransferSetPopup) ImGui::OpenPopup(LanguageManager::GetText("WP_SET_TRANSFER"));
            if (ImGui::BeginPopupModal(LanguageManager::GetText("WP_SET_TRANSFER"), &showTransferSetPopup, ImGuiWindowFlags_AlwaysAutoResize)) {
                if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
                    showTransferSetPopup = false;
                    ImGui::CloseCurrentPopup();
                }
                std::string curSet = WaypointManager::GetCurrentWaypointSet();
                static std::string s_transferTargetSet = "gui.chiyan_default";
                auto allSets = WaypointManager::GetWaypointSets();
                bool validTarget = false;
                for (const auto& s : allSets) {
                    if (s == s_transferTargetSet) { validTarget = true; break; }
                }
                if (!validTarget && !allSets.empty()) {
                    s_transferTargetSet = allSets.front();
                }

                ImGui::Text("%s", selectedIds.empty()
                    ? LanguageManager::GetText("WP_SET_TRANSFER_ALL_DESC")
                    : LanguageManager::GetText("WP_SET_TRANSFER_SEL_DESC"));
                ImGui::Spacing();
                ImGui::SetNextItemWidth(220.0f * curScale);
                if (ImGui::BeginCombo("##TransferTargetSetCombo", WaypointManager::GetWaypointSetDisplayName(s_transferTargetSet).c_str())) {
                    for (const auto& s : allSets) {
                        bool isSel = (s == s_transferTargetSet);
                        if (ImGui::Selectable(WaypointManager::GetWaypointSetDisplayName(s).c_str(), isSel)) {
                            s_transferTargetSet = s;
                            transferTargetSetBuf[0] = '\0';
                        }
                        if (isSel) ImGui::SetItemDefaultFocus();
                    }
                    ImGui::EndCombo();
                }
                ImGui::SetNextItemWidth(220.0f * curScale);
                InputTextWithIME("##TransferNewSet", transferTargetSetBuf, sizeof(transferTargetSetBuf), LanguageManager::GetText("WP_SET_TRANSFER_NEW_HINT"));
                ImGui::Spacing();
                if (ImGui::Button(LanguageManager::GetText("CONFIRM"), ImVec2(120.0f * curScale, 0))) {
                    std::string dstSet = (transferTargetSetBuf[0] != '\0') ? std::string(transferTargetSetBuf) : s_transferTargetSet;
                    if (!dstSet.empty()) {
                        WaypointManager::TransferWaypointsToSet(curSet, dstSet, selectedIds);
                        selectedIds.clear();
                    }
                    showTransferSetPopup = false;
                    ImGui::CloseCurrentPopup();
                }
                ImGui::SameLine();
                if (ImGui::Button(LanguageManager::GetText("WP_CANCEL"), ImVec2(120.0f * curScale, 0))) {
                    showTransferSetPopup = false;
                    ImGui::CloseCurrentPopup();
                }
                ImGui::EndPopup();
            }

            // 批量坐标 ×8 / ÷8 确认弹窗
            if (showScaleSetPopup) ImGui::OpenPopup(LanguageManager::GetText("WP_SET_SCALE_TITLE"));
            if (ImGui::BeginPopupModal(LanguageManager::GetText("WP_SET_SCALE_TITLE"), &showScaleSetPopup, ImGuiWindowFlags_AlwaysAutoResize)) {
                if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
                    showScaleSetPopup = false;
                    ImGui::CloseCurrentPopup();
                }
                std::string curSet = WaypointManager::GetCurrentWaypointSet();
                char warnMsg[256];
                snprintf(warnMsg, sizeof(warnMsg),
                    LanguageManager::GetText(scaleSetMultiply ? "WP_SET_CONFIRM_MUL_8" : "WP_SET_CONFIRM_DIV_8"),
                    WaypointManager::GetWaypointSetDisplayName(curSet).c_str());
                ImGui::TextWrapped("%s", warnMsg);
                ImGui::Spacing();
                if (ImGui::Button(LanguageManager::GetText("CONFIRM"), ImVec2(120.0f * curScale, 0))) {
                    WaypointManager::ScaleWaypointsInSet(curSet, -1, scaleSetMultiply);
                    showScaleSetPopup = false;
                    ImGui::CloseCurrentPopup();
                }
                ImGui::SameLine();
                if (ImGui::Button(LanguageManager::GetText("WP_CANCEL"), ImVec2(120.0f * curScale, 0))) {
                    showScaleSetPopup = false;
                    ImGui::CloseCurrentPopup();
                }
                ImGui::EndPopup();
            }

            // 3D 航点与信标设置弹窗
            if (show3DSettingsPopup) ImGui::OpenPopup(LanguageManager::GetText("GUI_3D_SETTINGS"));
            if (ImGui::BeginPopupModal(LanguageManager::GetText("GUI_3D_SETTINGS"), &show3DSettingsPopup, ImGuiWindowFlags_AlwaysAutoResize)) {
                if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
                    show3DSettingsPopup = false;
                    ImGui::CloseCurrentPopup();
                }

                if (ImGui::Checkbox(LanguageManager::GetText("GUI_3D_WAYPOINTS"), &MapRenderState::show3DWaypoints)) {
                    LanguageManager::SaveConfig();
                }
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("%s", LanguageManager::GetText("GUI_3D_WAYPOINTS_DESC"));
                }

                if (MapRenderState::show3DWaypoints) {
                    ImGui::Indent(15.0f * curScale);

                    if (ImGui::Checkbox(LanguageManager::GetText("GUI_3D_NATIVE_BEACONS"), &MapRenderState::useNativeBeaconBeams)) {
                        LanguageManager::SaveConfig();
                    }
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s", LanguageManager::GetText("GUI_3D_NATIVE_BEACONS_DESC"));
                    }

                    if (ImGui::Checkbox(LanguageManager::GetText("GUI_3D_LABELS"), &MapRenderState::show3DWaypointLabels)) {

                        LanguageManager::SaveConfig();
                    }

                    if (ImGui::Checkbox(LanguageManager::GetText("GUI_3D_DISTANCE"), &MapRenderState::show3DWaypointDistance)) {
                        LanguageManager::SaveConfig();
                    }

                    if (ImGui::Checkbox(LanguageManager::GetText("GUI_3D_EDGE_CLAMP"), &MapRenderState::waypoint3DClampToScreen)) {
                        LanguageManager::SaveConfig();
                    }
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s", LanguageManager::GetText("GUI_3D_EDGE_CLAMP_DESC"));
                    }

                    if (ImGui::Checkbox(LanguageManager::GetText("GUI_3D_DEATHPOINTS"), &MapRenderState::show3DDeathpoints)) {
                        LanguageManager::SaveConfig();
                    }

                    float btnSize = ImGui::GetFrameHeight();
                    float sliderW = 140.0f * curScale;
                    float inputDistW = 54.0f * curScale;
                    float inputScaleW = 54.0f * curScale;

                    // 最大渲染距离
                    int maxDist = MapRenderState::waypoint3DMaxDistance;
                    bool distChanged = false;
                    static int s_modalWpDistInput = 5000;
                    static bool s_modalWpDistActive = false;
                    if (!s_modalWpDistActive) {
                        s_modalWpDistInput = maxDist;
                    }

                    char distFmt[64];
                    if (maxDist == 0) {
                        snprintf(distFmt, sizeof(distFmt), "%s", LanguageManager::GetText("GUI_3D_MAX_DIST_UNLIMITED"));
                    } else {
                        snprintf(distFmt, sizeof(distFmt), "%d m", maxDist);
                    }

                    ImGui::SetNextItemWidth(sliderW);
                    if (ImGui::SliderInt("##ModalWp3dMaxDist", &maxDist, 0, 10000, distFmt)) {
                        s_modalWpDistInput = maxDist;
                        distChanged = true;
                    }
                    ImGui::SameLine();
                    ImGui::SetNextItemWidth(inputDistW);
                    ImGui::InputInt("##ModalWp3dMaxDistInput", &s_modalWpDistInput, 0, 0);
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s (0 - 10000m, 0 = %s)", LanguageManager::GetText("GUI_3D_MAX_DIST"), LanguageManager::GetText("GUI_3D_MAX_DIST_UNLIMITED"));
                    }
                    bool isDistActive = ImGui::IsItemActive();
                    bool isDistDeactivated = ImGui::IsItemDeactivated();
                    bool isDistEnter = ImGui::IsItemFocused() && (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter));
                    if (isDistActive) {
                        s_modalWpDistActive = true;
                    }
                    if ((s_modalWpDistActive && (isDistDeactivated || !isDistActive)) || isDistEnter) {
                        s_modalWpDistActive = false;
                        int clampedVal = std::clamp(s_modalWpDistInput, 0, 10000);
                        if (clampedVal != MapRenderState::waypoint3DMaxDistance) {
                            maxDist = clampedVal;
                            distChanged = true;
                        }
                        s_modalWpDistInput = maxDist;
                    }

                    ImGui::SameLine();
                    if (ImGui::Button("\u21BA##ModalWp3dMaxDistReset", ImVec2(btnSize, btnSize))) {
                        maxDist = 5000;
                        s_modalWpDistInput = maxDist;
                        distChanged = true;
                    }
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s (5000m)", LanguageManager::GetText("RESET"));
                    }

                    ImGui::SameLine();
                    ImGui::Text("%s", LanguageManager::GetText("GUI_3D_MAX_DIST"));

                    if (distChanged) {
                        MapRenderState::waypoint3DMaxDistance = maxDist;
                        LanguageManager::SaveConfig();
                    }

                    // 3D 尺寸
                    float scale3d = MapRenderState::waypoint3DScale;
                    bool scaleChanged = false;
                    static float s_modalWpScaleInput = 1.00f;
                    static bool s_modalWpScaleActive = false;
                    if (!s_modalWpScaleActive) {
                        s_modalWpScaleInput = scale3d;
                    }

                    ImGui::SetNextItemWidth(sliderW);
                    if (ImGui::SliderFloat("##ModalWp3dScale", &scale3d, 0.50f, 2.00f, "%.2fx")) {
                        s_modalWpScaleInput = scale3d;
                        scaleChanged = true;
                    }
                    ImGui::SameLine();
                    ImGui::SetNextItemWidth(inputScaleW);
                    ImGui::InputFloat("##ModalWp3dScaleInput", &s_modalWpScaleInput, 0.0f, 0.0f, "%.2f");
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s (0.50x - 2.00x)", LanguageManager::GetText("GUI_3D_SCALE"));
                    }
                    bool isScaleActive = ImGui::IsItemActive();
                    bool isScaleDeactivated = ImGui::IsItemDeactivated();
                    bool isScaleEnter = ImGui::IsItemFocused() && (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter));
                    if (isScaleActive) {
                        s_modalWpScaleActive = true;
                    }
                    if ((s_modalWpScaleActive && (isScaleDeactivated || !isScaleActive)) || isScaleEnter) {
                        s_modalWpScaleActive = false;
                        float clampedVal = std::clamp(s_modalWpScaleInput, 0.50f, 2.00f);
                        if (std::abs(clampedVal - MapRenderState::waypoint3DScale) > 0.001f) {
                            scale3d = clampedVal;
                            scaleChanged = true;
                        }
                        s_modalWpScaleInput = scale3d;
                    }

                    ImGui::SameLine();
                    if (ImGui::Button("\u21BA##ModalWp3dScaleReset", ImVec2(btnSize, btnSize))) {
                        scale3d = 1.00f;
                        s_modalWpScaleInput = scale3d;
                        scaleChanged = true;
                    }
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s (1.00x)", LanguageManager::GetText("RESET"));
                    }

                    ImGui::SameLine();
                    ImGui::Text("%s", LanguageManager::GetText("GUI_3D_SCALE"));

                    if (scaleChanged) {
                        MapRenderState::waypoint3DScale = scale3d;
                        LanguageManager::SaveConfig();
                    }

                    // 同步补全：3D 最小渲染距离、公里换算阈值、小数位数、地图不透明度与底部新建
                    ImGui::Spacing();
                    char minDistFmt[64];
                    if (MapRenderState::waypoint3DMinDistance == 0) snprintf(minDistFmt, sizeof(minDistFmt), "%s", LanguageManager::GetText("GUI_3D_MAX_DIST_UNLIMITED"));
                    else snprintf(minDistFmt, sizeof(minDistFmt), "%d m", MapRenderState::waypoint3DMinDistance);
                    ImGui::SetNextItemWidth(180.0f * curScale);
                    if (ImGui::SliderInt(LanguageManager::GetText("GUI_3D_MIN_DIST"), &MapRenderState::waypoint3DMinDistance, 0, 500, minDistFmt)) {
                        LanguageManager::SaveConfig();
                    }

                    char kmFmt[64];
                    if (MapRenderState::waypointDistanceKmThreshold == 0) snprintf(kmFmt, sizeof(kmFmt), "%s", LanguageManager::GetText("WP_KM_NEVER"));
                    else snprintf(kmFmt, sizeof(kmFmt), "%d m", MapRenderState::waypointDistanceKmThreshold);
                    ImGui::SetNextItemWidth(180.0f * curScale);
                    if (ImGui::SliderInt(LanguageManager::GetText("WP_DISTANCE_KM_THRESHOLD"), &MapRenderState::waypointDistanceKmThreshold, 0, 10000, kmFmt)) {
                        LanguageManager::SaveConfig();
                    }

                    ImGui::SetNextItemWidth(180.0f * curScale);
                    if (ImGui::SliderInt(LanguageManager::GetText("WP_DISTANCE_PRECISION"), &MapRenderState::waypointDistancePrecision, 0, 2, "%d")) {
                        LanguageManager::SaveConfig();
                    }

                    ImGui::SetNextItemWidth(180.0f * curScale);
                    if (ImGui::SliderFloat(LanguageManager::GetText("WP_OPACITY_ON_MAP"), &MapRenderState::waypointOpacityOnMap, 0.15f, 1.0f, "%.2f")) {
                        LanguageManager::SaveConfig();
                    }

                    if (ImGui::Checkbox(LanguageManager::GetText("WP_CREATE_AT_BOTTOM"), &MapRenderState::waypointCreateAtBottom)) {
                        LanguageManager::SaveConfig();
                    }

                    ImGui::Unindent(15.0f * curScale);
                }

                ImGui::Spacing();
                ImGui::Separator();
                ImGui::Spacing();
                if (ImGui::Button(LanguageManager::GetText("WP_CONFIRM"), ImVec2(120.0f * curScale, 0))) {
                    show3DSettingsPopup = false;
                    ImGui::CloseCurrentPopup();
                }
                ImGui::EndPopup();
            }

            if (MapRenderState::triggerAddWaypoint) {
                showAddPopup = true;
                if (MapRenderState::addWaypointDim >= 0 && MapRenderState::addWaypointDim < 3) {
                    s_wpTab = MapRenderState::addWaypointDim;
                }
                MapRenderState::triggerAddWaypoint = false;
            }

            if (showAddPopup) ImGui::OpenPopup(LanguageManager::GetText("NEW_WP_TITLE"));
            
            // 新建路径点弹窗（支持置顶与归属文件夹选择）
            if (ImGui::BeginPopupModal(LanguageManager::GetText("NEW_WP_TITLE"), &showAddPopup, ImGuiWindowFlags_AlwaysAutoResize)) {
                if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
                    showAddPopup = false;
                    ImGui::CloseCurrentPopup();
                    NativeIME::Close();
                    if (MapRenderState::addWaypointFromBigMap) {
                        MapRenderState::showWaypointUI = false;
                        MapRenderState::addWaypointFromBigMap = false;
                    }
                }
                static char nameBuf[256] = "";
                static char folderBuf[128] = "";
                static std::string setChoice = "gui.chiyan_default";
                static int pos[3] = {0, 0, 0};
                static float col[3] = {1.0f, 0.3f, 0.3f};
                static int  rgb[3] = {255, 76, 76};
                static bool isPinned = false;
            static bool showBeaconBeam = true;
                static int  isCaveChoice = -1;
                static int  targetDimChoice = 0;
                
                if (ImGui::IsWindowAppearing()) {
                    nameBuf[0] = '\0'; 
                    isPinned = false;
                showBeaconBeam = true;
                    setChoice = WaypointManager::GetCurrentWaypointSet();

                    if (MapRenderState::addWaypointDim >= 0 && MapRenderState::addWaypointDim < 3) {
                        targetDimChoice = MapRenderState::addWaypointDim;
                        s_wpTab = targetDimChoice;
                        MapRenderState::addWaypointDim = -1;
                    } else if (MapRenderState::currentDimensionId == 1 && MapRenderState::preferOverworldWaypoints) {
                        targetDimChoice = 0;
                        s_wpTab = 0;
                    } else if (s_wpTab >= 0 && s_wpTab < 3) {
                        targetDimChoice = s_wpTab;
                    } else {
                        targetDimChoice = (MapRenderState::currentDimensionId >= 0 && MapRenderState::currentDimensionId < 3)
                                          ? MapRenderState::currentDimensionId : 0;
                    }

                    if (targetDimChoice == 0) {
                        isCaveChoice = MapRenderState::addWaypointIsCave;
                    } else {
                        isCaveChoice = -1;
                    }
                    MapRenderState::addWaypointIsCave = -1;

                    if (!MapRenderState::waypointFolderFilter.empty() && MapRenderState::waypointFolderFilter != "__ROOT__") {
                        snprintf(folderBuf, sizeof(folderBuf), "%s", MapRenderState::waypointFolderFilter.c_str());
                    } else {
                        folderBuf[0] = '\0';
                    }
                    if (MapRenderState::addWaypointX != -999999) {
                        pos[0] = MapRenderState::addWaypointX;
                        pos[1] = MapRenderState::addWaypointY;
                        pos[2] = MapRenderState::addWaypointZ;
                    } else {
                        if (MapRenderState::currentDimensionId == 1 && MapRenderState::preferOverworldWaypoints) {
                            pos[0] = g_playerBlockX * 8;
                            pos[1] = (int)std::floor(g_playerY);
                            pos[2] = g_playerBlockZ * 8;
                        } else {
                            pos[0] = g_playerBlockX;
                            pos[1] = (int)std::floor(g_playerY);
                            pos[2] = g_playerBlockZ;
                        }
                    }
                    
                    MapRenderState::addWaypointX = -999999;
                    MapRenderState::addWaypointY = -999999;
                    MapRenderState::addWaypointZ = -999999;

                    rgb[0] = (int)(col[0] * 255.0f);
                    rgb[1] = (int)(col[1] * 255.0f);
                    rgb[2] = (int)(col[2] * 255.0f);
                }

                ImGui::PushItemWidth(210.0f * curScale);
                InputTextWithIME("##NewWPInput", nameBuf, sizeof(nameBuf));
                ImGui::PopItemWidth();
                ImGui::SameLine();
                ImGui::Text("%s", LanguageManager::GetText("WP_NAME"));
                
                ImGui::InputInt3("X / Y / Z", pos);
                ImGui::SameLine();
                if (ImGui::Button(LanguageManager::GetText("WP_CONVERT_COORDS_8X"))) {
                    if (targetDimChoice == 1) {
                        pos[0] *= 8;
                        pos[2] *= 8;
                        targetDimChoice = 0;
                    } else if (targetDimChoice == 0) {
                        pos[0] /= 8;
                        pos[2] /= 8;
                        targetDimChoice = 1;
                        isCaveChoice = -1;
                    }
                }
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("%s", LanguageManager::GetText("WP_CONVERT_COORDS_8X_DESC"));
                }
                if (ImGui::ColorEdit3(LanguageManager::GetText("WP_COLOR"), col)) {
                    rgb[0] = (int)(col[0] * 255.0f);
                    rgb[1] = (int)(col[1] * 255.0f);
                    rgb[2] = (int)(col[2] * 255.0f);
                }
                if (ImGui::InputInt3("R / G / B", rgb)) {
                    rgb[0] = rgb[0] < 0 ? 0 : (rgb[0] > 255 ? 255 : rgb[0]);
                    rgb[1] = rgb[1] < 0 ? 0 : (rgb[1] > 255 ? 255 : rgb[1]);
                    rgb[2] = rgb[2] < 0 ? 0 : (rgb[2] > 255 ? 255 : rgb[2]);
                    col[0] = (float)rgb[0] / 255.0f;
                    col[1] = (float)rgb[1] / 255.0f;
                    col[2] = (float)rgb[2] / 255.0f;
                }
                RenderWaypointColorPresets("NewWP", col, rgb, curScale);

                // 文件夹输入与已有文件夹快捷选择
                ImGui::PushItemWidth(210.0f * curScale);
                InputTextWithIME("##NewWPFolder", folderBuf, sizeof(folderBuf));
                ImGui::PopItemWidth();
                ImGui::SameLine();
                ImGui::Text("%s", LanguageManager::GetText("WP_FOLDER"));

                auto existingFolders = WaypointManager::GetFolders();
                if (!existingFolders.empty()) {
                    std::string fPreview = folderBuf[0] ? folderBuf : LanguageManager::GetText("WP_FOLDER_NONE");
                    ImGui::PushItemWidth(180.0f * curScale);
                    if (ImGui::BeginCombo("##NewWPFolderCombo", fPreview.c_str())) {
                        if (ImGui::Selectable(LanguageManager::GetText("WP_FOLDER_NONE"), folderBuf[0] == '\0')) {
                            folderBuf[0] = '\0';
                        }
                        for (const auto& ef : existingFolders) {
                            bool isSel = (ef == folderBuf);
                            if (ImGui::Selectable(ef.c_str(), isSel)) {
                                snprintf(folderBuf, sizeof(folderBuf), "%s", ef.c_str());
                            }
                        }
                        ImGui::EndCombo();
                    }
                    ImGui::PopItemWidth();
                }

                // 集合选择下拉框
                {
                    auto existingSets = WaypointManager::GetWaypointSets();
                    std::string setPreview = WaypointManager::GetWaypointSetDisplayName(setChoice);
                    ImGui::PushItemWidth(180.0f * curScale);
                    if (ImGui::BeginCombo("##NewWPSetCombo", setPreview.c_str())) {
                        for (const auto& s : existingSets) {
                            bool isSel = (s == setChoice);
                            std::string sDisp = WaypointManager::GetWaypointSetDisplayName(s);
                            if (ImGui::Selectable(sDisp.c_str(), isSel)) {
                                setChoice = s;
                            }
                        }
                        ImGui::EndCombo();
                    }
                    ImGui::PopItemWidth();
                    ImGui::SameLine();
                    ImGui::Text("%s", LanguageManager::GetText("WP_SET"));
                }

                ImGui::Checkbox(LanguageManager::GetText("WP_PIN"), &isPinned);

                // 维度选择下拉框 (主世界 / 下界 / 末地)
                const char* dimPreview = LanguageManager::GetText(
                    targetDimChoice == 1 ? "WP_TAB_NETHER" :
                    targetDimChoice == 2 ? "WP_TAB_END" : "WP_TAB_OVERWORLD");
                ImGui::PushItemWidth(180.0f * curScale);
                if (ImGui::BeginCombo("##NewWPDimCombo", dimPreview)) {
                    if (ImGui::Selectable(LanguageManager::GetText("WP_TAB_OVERWORLD"), targetDimChoice == 0)) {
                        targetDimChoice = 0;
                    }
                    if (ImGui::Selectable(LanguageManager::GetText("WP_TAB_NETHER"), targetDimChoice == 1)) {
                        targetDimChoice = 1;
                        isCaveChoice = -1;
                    }
                    if (ImGui::Selectable(LanguageManager::GetText("WP_TAB_END"), targetDimChoice == 2)) {
                        targetDimChoice = 2;
                        isCaveChoice = -1;
                    }
                    ImGui::EndCombo();
                }
                ImGui::PopItemWidth();
                ImGui::SameLine();
                ImGui::Text("%s", LanguageManager::GetText("SEED_MAP_DIMENSION"));

                // 主世界层级选择下拉框 (自动判定 / 地表地图 / 洞穴地图)
                if (targetDimChoice == 0) {
                    const char* layerPreview = LanguageManager::GetText(
                        isCaveChoice == 0 ? "WP_LAYER_SURFACE" :
                        isCaveChoice == 1 ? "WP_LAYER_CAVE" : "WP_LAYER_AUTO");
                    ImGui::PushItemWidth(180.0f * curScale);
                    if (ImGui::BeginCombo("##NewWPLayerCombo", layerPreview)) {
                        if (ImGui::Selectable(LanguageManager::GetText("WP_LAYER_AUTO"), isCaveChoice == -1)) {
                            isCaveChoice = -1;
                        }
                        if (ImGui::Selectable(LanguageManager::GetText("WP_LAYER_SURFACE"), isCaveChoice == 0)) {
                            isCaveChoice = 0;
                        }
                        if (ImGui::Selectable(LanguageManager::GetText("WP_LAYER_CAVE"), isCaveChoice == 1)) {
                            isCaveChoice = 1;
                        }
                        ImGui::EndCombo();
                    }
                    ImGui::PopItemWidth();
                    ImGui::SameLine();
                    ImGui::Text("%s", LanguageManager::GetText("WP_LAYER"));
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s", LanguageManager::GetText("WP_LAYER_TOOLTIP"));
                    }
                }
                
                ImGui::Checkbox(LanguageManager::GetText("WP_SHOW_BEACON_BEAM"), &showBeaconBeam);
                ImGui::Spacing();
                if (ImGui::Button(LanguageManager::GetText("WP_SAVE"), ImVec2(120.0f * curScale, 0))) {
                    int8_t finalCaveChoice = (targetDimChoice == 0) ? (int8_t)isCaveChoice : -1;
                    WaypointManager::AddWaypoint(nameBuf, pos[0], pos[1], pos[2], col[0], col[1], col[2], targetDimChoice, isPinned, folderBuf, finalCaveChoice, setChoice, showBeaconBeam);
                    if (s_wpTab != -1 && s_wpTab != targetDimChoice) {
                        s_wpTab = targetDimChoice;
                    }
                    showAddPopup = false;
                    ImGui::CloseCurrentPopup();
                    NativeIME::Close();
                    if (MapRenderState::addWaypointFromBigMap) {
                        MapRenderState::showWaypointUI = false;
                        MapRenderState::addWaypointFromBigMap = false;
                    }
                }
                ImGui::SameLine();
                if (ImGui::Button(LanguageManager::GetText("WP_CANCEL"), ImVec2(120.0f * curScale, 0))) {
                    showAddPopup = false;
                    ImGui::CloseCurrentPopup();
                    NativeIME::Close();
                    if (MapRenderState::addWaypointFromBigMap) {
                        MapRenderState::showWaypointUI = false;
                        MapRenderState::addWaypointFromBigMap = false;
                    }
                }
                ImGui::EndPopup();
            }
            
            // 状态跳变检测：点击右上角 [X] 关闭新建窗口时的联动销毁
            if (lastShowAddPopup && !showAddPopup) {
                NativeIME::Close();
                if (MapRenderState::addWaypointFromBigMap) {
                    MapRenderState::showWaypointUI = false;
                    MapRenderState::addWaypointFromBigMap = false;
                }
            }
            // 状态跳变检测：点击右上角 [X] 关闭整个管理器面板时的联动销毁
            if (!embedded && lastShowWPUI && !MapRenderState::showWaypointUI) {
                NativeIME::Close();
                s_wasWaypointUIActive = false;
            }
        }
        if (!embedded) {
            ImGui::End();
            ImGui::PopStyleColor(22);
            ImGui::PopStyleVar(8);
        }
    }

    // ==========================================
    // [死亡记录] 死亡点管理控制台 (支持独立窗口与嵌入统一设置面板)
    // ==========================================
    inline void RenderImGuiDeathPointUI(bool embedded = false) {
        float curScale = std::clamp(MapRenderState::globalUIScale, 0.5f, 2.5f);

        if (!embedded) {
            ImGuiIO& dpIo = ImGui::GetIO();
            ImGui::GetBackgroundDrawList()->AddRectFilled(ImVec2(0, 0), dpIo.DisplaySize, IM_COL32(0, 0, 0, 110));
            ImGui::SetNextWindowSize(ImVec2(760.0f * curScale, 520.0f * curScale), ImGuiCond_FirstUseEver);
            ImGui::SetNextWindowSizeConstraints(ImVec2(680.0f * curScale, 300.0f * curScale), ImVec2(1920.0f * curScale, 1080.0f * curScale));
            ImVec2 center = ImVec2(dpIo.DisplaySize.x * 0.5f, dpIo.DisplaySize.y * 0.5f);
            ImGui::SetNextWindowPos(center, ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));

            ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
            ImGui::PushStyleColor(ImGuiCol_WindowBg,        ImVec4(0.086f, 0.102f, 0.110f, 0.92f));
            ImGui::PushStyleColor(ImGuiCol_TitleBg,         ImVec4(0.110f, 0.125f, 0.133f, 0.96f));
            ImGui::PushStyleColor(ImGuiCol_TitleBgActive,   ImVec4(0.110f, 0.125f, 0.133f, 0.98f));
            ImGui::PushStyleColor(ImGuiCol_Border,          ImVec4(0.373f, 0.400f, 0.424f, 0.86f));
            ImGui::PushStyleColor(ImGuiCol_Button,          ImVec4(0.165f, 0.180f, 0.196f, 0.92f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered,   ImVec4(0.227f, 0.259f, 0.275f, 0.96f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive,    ImVec4(0.133f, 0.204f, 0.149f, 1.00f));
            ImGui::PushStyleColor(ImGuiCol_Separator,       ImVec4(0.227f, 0.251f, 0.267f, 0.85f));

            if (!ImGui::Begin(LanguageManager::GetText("DEATH_POINTS_TITLE"), &MapRenderState::showDeathPointUI, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings)) {
                ImGui::End();
                ImGui::PopStyleColor(8);
                ImGui::PopStyleVar(4);
                return;
            }
        }

        std::vector<DeathPoint> points;
        {
            std::lock_guard<std::mutex> lock(DeathPointManager::g_deathMutex);
            points = DeathPointManager::g_deathPoints;
        }

        if (points.empty()) {
            ImGui::Dummy(ImVec2(1.0f, 120.0f * curScale));
            float textWidth = ImGui::CalcTextSize(LanguageManager::GetText("DEATH_POINTS_EMPTY")).x;
            ImGui::SetCursorPosX((ImGui::GetContentRegionAvail().x - textWidth) * 0.5f);
            ImGui::TextDisabled("%s", LanguageManager::GetText("DEATH_POINTS_EMPTY"));
            if (!embedded) {
                ImGui::End();
                ImGui::PopStyleColor(8);
                ImGui::PopStyleVar(4);
            }
            return;
        }

        ImGui::TextDisabled("%s", LanguageManager::GetText("DEATH_POINTS_HINT"));
        ImGui::Separator();

        bool triggerTeleport = false;
        bool triggerLocate = false;
        int locateX = 0;
        int locateZ = 0;
        int locateDim = 0;
        int locateIsCave = -1;
        std::string removeId;

        ImGui::BeginChild("DeathPointList", ImVec2(0, 0), false);
        for (const auto& point : points) {
            ImGui::PushID(point.id.c_str());

            ImVec4 rowBg = OreColor(35, 39, 42, 220);
            ImGui::PushStyleColor(ImGuiCol_ChildBg, rowBg);
            ImGui::BeginChild("DeathRow", ImVec2(0, 80.0f * curScale), true, ImGuiWindowFlags_NoScrollbar);

            ImGui::BeginGroup();
            ImVec4 dimColor = (point.dimensionId == 0) ? OreColor(108, 214, 140) :
                              (point.dimensionId == 1) ? OreColor(235, 95, 95) :
                              (point.dimensionId == 2) ? OreColor(185, 120, 240) : OreColor(170, 174, 178);
            OreTag(DimensionText(point.dimensionId), dimColor);
            ImGui::SameLine();
            char dpCoordBuf[128];
            if (point.dimensionId == MapRenderState::currentDimensionId) {
                double dDist = std::sqrt((double)(point.x - g_playerBlockX) * (point.x - g_playerBlockX) + (double)(point.z - g_playerBlockZ) * (point.z - g_playerBlockZ));
                if (dDist >= 1000.0) {
                    snprintf(dpCoordBuf, sizeof(dpCoordBuf), "X: %d   Y: %d   Z: %d (%.1fkm)", point.x, point.y, point.z, dDist / 1000.0);
                } else {
                    snprintf(dpCoordBuf, sizeof(dpCoordBuf), "X: %d   Y: %d   Z: %d (%.0fm)", point.x, point.y, point.z, dDist);
                }
            } else {
                snprintf(dpCoordBuf, sizeof(dpCoordBuf), "X: %d   Y: %d   Z: %d", point.x, point.y, point.z);
            }
            ImGui::TextColored(OreColor(236, 238, 240), "%s", dpCoordBuf);
            ImGui::TextDisabled("%s", FormatDeathTime(point.timestamp).c_str());
            ImGui::EndGroup();

            const float btnWidthStd = 76.0f * curScale;
            const float btnWidthWp = 116.0f * curScale;
            const float btnSpacing = 8.0f * curScale;
            float totalButtonsWidth = btnWidthStd * 3 + btnWidthWp + btnSpacing * 3;
            float rightX = ImGui::GetWindowWidth() - totalButtonsWidth - 16.0f * curScale;
            if (rightX > ImGui::GetCursorPosX()) {
                ImGui::SameLine(rightX);
            } else {
                ImGui::SameLine();
            }

            ImGui::BeginGroup();

            // 1. 传送按钮 (支持跨维度传送)
            PushOreButtonStyle(OreButtonKind::Primary);
            if (ImGui::Button(LanguageManager::GetText("DEATH_POINT_TELEPORT"), ImVec2(btnWidthStd, 34.0f * curScale))) {
                MapRenderState::tpTargetX = (float)point.x + 0.5f;
                MapRenderState::tpTargetY = (float)point.y;
                MapRenderState::tpTargetZ = (float)point.z + 0.5f;
                MapRenderState::tpTargetDim = point.dimensionId;
                MapRenderState::triggerTeleport.store(true);
                triggerTeleport = true;
            }
            PopOreButtonStyle();

            ImGui::SameLine();

            // 2. 定位按钮 (在全屏大地图上居中定位该死亡点)
            PushOreButtonStyle(OreButtonKind::Warning);
            if (ImGui::Button(LanguageManager::GetText("DEATH_POINT_LOCATE"), ImVec2(btnWidthStd, 34.0f * curScale))) {
                triggerLocate = true;
                locateX = point.x;
                locateZ = point.z;
                locateDim = point.dimensionId;
                locateIsCave = -1;
                if (point.dimensionId == 0) {
                    Waypoint dummy;
                    dummy.x = point.x; dummy.y = point.y; dummy.z = point.z; dummy.dimId = 0; dummy.isCave = -1;
                    locateIsCave = IsOverworldWaypointInCave(dummy) ? 1 : 0;
                }
            }
            PopOreButtonStyle();
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("%s", LanguageManager::GetText("WP_LOCATE_ON_MAP"));
            }

            ImGui::SameLine();

            // 3. 转为路径点按钮 (对应路径点删除后可再次转换)
            bool isConverted = IsDeathPointConverted(point);
            if (isConverted) ImGui::BeginDisabled();
            PushOreButtonStyle(isConverted ? OreButtonKind::Default : OreButtonKind::Success);
            const char* btnLabel = isConverted ? LanguageManager::GetText("DEATH_POINT_ALREADY_CONVERTED") : LanguageManager::GetText("DEATH_POINT_CREATE_WP");
            if (ImGui::Button(btnLabel, ImVec2(btnWidthWp, 34.0f * curScale))) {
                if (!isConverted) {
                    std::string wpName = std::string(LanguageManager::GetText("DEATH_POINT_WP_PREFIX")) + " " + FormatDeathTime(point.timestamp);
                    int8_t deathCave = -1;
                    if (point.dimensionId == 0) {
                        Waypoint dummy;
                        dummy.x = point.x; dummy.y = point.y; dummy.z = point.z; dummy.dimId = 0; dummy.isCave = -1;
                        deathCave = IsOverworldWaypointInCave(dummy) ? 1 : 0;
                    }
                    std::string newWaypointId = WaypointManager::AddWaypoint(wpName, point.x, point.y, point.z, 0.95f, 0.25f, 0.25f, point.dimensionId, false, "", deathCave);
                    WaypointManager::SaveWaypoints();
                    DeathPointManager::SetConverted(point.id, true, newWaypointId);
                }
            }
            PopOreButtonStyle();
            if (isConverted) ImGui::EndDisabled();

            ImGui::SameLine();

            // 4. 删除按钮
            PushOreButtonStyle(OreButtonKind::Danger);
            if (ImGui::Button(LanguageManager::GetText("DEATH_POINT_DELETE"), ImVec2(btnWidthStd, 34.0f * curScale))) {
                removeId = point.id;
            }
            PopOreButtonStyle();

            ImGui::EndGroup();

            ImGui::EndChild();
            ImGui::PopStyleColor();
            ImGui::Spacing();
            ImGui::PopID();
        }

        if (!removeId.empty()) {
            DeathPointManager::RemoveDeathPoint(removeId);
        }

        ImGui::EndChild();

        if (triggerTeleport) {
            if (embedded) MapRenderState::CloseUnifiedSettings();
            MapRenderState::showDeathPointUI = false;
            MapRenderState::showBigMap = false;
        }

        if (triggerLocate) {
            HopCameraTo(locateDim, (float)locateX + 0.5f, (float)locateZ + 0.5f, g_smoothPX, g_smoothPZ, locateIsCave);
            if (embedded) MapRenderState::CloseUnifiedSettings();
            MapRenderState::showDeathPointUI = false;
        }

        if (!embedded) {
            ImGui::End();
            ImGui::PopStyleColor(8);
            ImGui::PopStyleVar(4);
        }
    }

    // ==========================================
    // [洞穴地图] 洞穴设置面板
    // ==========================================
    inline void RenderCaveSettings() {
        if (!MapRenderState::showCaveSettings) return;

        float curScale = MapRenderState::globalUIScale;
        if (curScale < 0.1f) curScale = 1.0f;

        ImGui::SetNextWindowSizeConstraints(ImVec2(520.0f * curScale, 100.0f * curScale), ImVec2(520.0f * curScale, 1000.0f * curScale));
        ImGui::SetNextWindowPos(ImVec2(50.0f * curScale, 50.0f * curScale), ImGuiCond_FirstUseEver);

        ImGuiWindowFlags winFlags = ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_AlwaysAutoResize;
        if (ImGui::Begin(LanguageManager::GetText("CAVE_SETTINGS"), &MapRenderState::showCaveSettings, winFlags)) {

            const char* caveTypeNames[] = {
                LanguageManager::GetText("CAVE_MODE_OFF"),
                LanguageManager::GetText("CAVE_MODE_LAYERED"),
                LanguageManager::GetText("CAVE_MODE_FULL")
            };

            // === Cave Mode Type (当前维度洞穴模式类型: Off / Layered / Full) ===
            ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "%s", LanguageManager::GetText("CAVE_MODE_TYPE"));
            ImGui::SameLine(210.0f * curScale);
            int curCaveType = std::clamp(MapRenderState::g_caveModeType, 0, 2);
            ImGui::SetNextItemWidth(230.0f * curScale);
            if (ImGui::Combo("##CaveModeType", &curCaveType, caveTypeNames, 3)) {
                MapRenderState::SetDimensionCaveModeType(MapRenderState::currentDimensionId, curCaveType);
                LanguageManager::SaveConfig();
            }
            ImGui::PushTextWrapPos(ImGui::GetCursorPos().x + 490.0f * curScale);
            ImGui::TextColored(ImVec4(0.55f, 0.55f, 0.55f, 1.0f), "%s", LanguageManager::GetText("CAVE_MODE_DESC"));
            ImGui::PopTextWrapPos();

            ImGui::Spacing();

            // === Default Cave Mode Type (各维度默认洞穴类型: Off / Layered / Full) ===
            ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "%s", LanguageManager::GetText("CAVE_DEFAULT_TYPE"));
            ImGui::SameLine(210.0f * curScale);
            int defCaveType = std::clamp(MapRenderState::g_defaultCaveModeType, 0, 2);
            ImGui::SetNextItemWidth(230.0f * curScale);
            if (ImGui::Combo("##DefaultCaveModeType", &defCaveType, caveTypeNames, 3)) {
                int oldDefault = MapRenderState::g_defaultCaveModeType;
                MapRenderState::g_defaultCaveModeType = defCaveType;
                int curDim = MapRenderState::currentDimensionId;
                if (curDim >= 0 && curDim < 3 &&
                    (MapRenderState::g_dimCaveModeTypes[curDim] < 0 || MapRenderState::g_dimCaveModeTypes[curDim] == oldDefault)) {
                    MapRenderState::g_dimCaveModeTypes[curDim] = -1;
                    MapRenderState::SyncCaveModeTypeForDimension(curDim);
                }
                LanguageManager::SaveConfig();
            }
            ImGui::PushTextWrapPos(ImGui::GetCursorPos().x + 490.0f * curScale);
            ImGui::TextColored(ImVec4(0.55f, 0.55f, 0.55f, 1.0f), "%s", LanguageManager::GetText("CAVE_DEFAULT_TYPE_DESC"));
            ImGui::PopTextWrapPos();

            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();

            // === Cave Mode Allowed Dimensions (洞穴模式维度白名单) ===
            ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "%s", LanguageManager::GetText("CAVE_ALLOWED_DIMS"));
            ImGui::SameLine(210.0f * curScale);
            if (ImGui::Checkbox(LanguageManager::GetText("WP_TAB_OVERWORLD"), &MapRenderState::g_caveAllowedOverworld)) {
                LanguageManager::SaveConfig();
            }
            ImGui::SameLine();
            if (ImGui::Checkbox(LanguageManager::GetText("WP_TAB_NETHER"), &MapRenderState::g_caveAllowedNether)) {
                LanguageManager::SaveConfig();
            }
            ImGui::SameLine();
            if (ImGui::Checkbox(LanguageManager::GetText("WP_TAB_END"), &MapRenderState::g_caveAllowedEnd)) {
                LanguageManager::SaveConfig();
            }
            ImGui::PushTextWrapPos(ImGui::GetCursorPos().x + 490.0f * curScale);
            ImGui::TextColored(ImVec4(0.5f, 0.5f, 0.5f, 1.0f), "%s", LanguageManager::GetText("CAVE_ALLOWED_DIMS_DESC"));
            ImGui::PopTextWrapPos();

            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();

            // === Auto Cave Mode Roof Size (自动洞穴天花板检测尺寸: Smart / OFF / 1x1 / 3x3 / 5x5 / 7x7 / 9x9) ===
            ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "%s", LanguageManager::GetText("CAVE_AUTO_ROOF_SIZE"));
            ImGui::SameLine(210.0f * curScale);
            const char* autoRoofOptions[] = {
                LanguageManager::GetText("CAVE_AUTO_ROOF_SMART"),
                LanguageManager::GetText("CAVE_AUTO_ROOF_OFF"),
                "1x1",
                "3x3",
                "5x5",
                "7x7",
                "9x9"
            };
            int autoRoofIdx = std::clamp(MapRenderState::g_autoCaveMode + 1, 0, 6);
            ImGui::SetNextItemWidth(230.0f * curScale);
            if (ImGui::Combo("##CaveAutoRoofSize", &autoRoofIdx, autoRoofOptions, 7)) {
                MapRenderState::g_autoCaveMode = autoRoofIdx - 1;
                LanguageManager::SaveConfig();
            }
            ImGui::PushTextWrapPos(ImGui::GetCursorPos().x + 490.0f * curScale);
            ImGui::TextColored(ImVec4(0.5f, 0.5f, 0.5f, 1.0f), "%s", LanguageManager::GetText("CAVE_AUTO_ROOF_DESC"));
            ImGui::PopTextWrapPos();

            ImGui::Spacing();

            // === Cave Mode Toggle Timer (防闪烁切换冷却计时器 ms) ===
            ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "%s", LanguageManager::GetText("CAVE_TOGGLE_TIMER"));
            ImGui::SameLine(210.0f * curScale);
            int toggleTimer = MapRenderState::g_caveModeToggleTimer;
            ImGui::SetNextItemWidth(125.0f * curScale);
            if (ImGui::SliderInt("##CaveToggleTimer", &toggleTimer, 0, 5000, "%d ms")) {
                MapRenderState::g_caveModeToggleTimer = toggleTimer;
                LanguageManager::SaveConfig();
            }
            ImGui::SameLine();
            ImGui::SetNextItemWidth(105.0f * curScale);
            if (ImGui::InputInt("##CaveToggleTimerIn", &toggleTimer, 100, 500, ImGuiInputTextFlags_EnterReturnsTrue)) {
                toggleTimer = std::clamp(toggleTimer, 0, 5000);
                MapRenderState::g_caveModeToggleTimer = toggleTimer;
                LanguageManager::SaveConfig();
            }
            ImGui::SameLine();
            if (ImGui::Button("\u21BA##ResetToggleTimer", ImVec2(ImGui::GetFrameHeight(), ImGui::GetFrameHeight()))) {
                MapRenderState::g_caveModeToggleTimer = 1000;
                LanguageManager::SaveConfig();
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("%s (1000 ms)", LanguageManager::GetText("RESET"));
            }
            ImGui::PushTextWrapPos(ImGui::GetCursorPos().x + 490.0f * curScale);
            ImGui::TextColored(ImVec4(0.5f, 0.5f, 0.5f, 1.0f), "%s", LanguageManager::GetText("CAVE_TOGGLE_TIMER_DESC"));
            ImGui::PopTextWrapPos();

            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();

            // === Cave Mode Top Y (auto / 手动) ===
            ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "%s", LanguageManager::GetText("CAVE_TOP_Y_MODE"));
            ImGui::SameLine(210.0f * curScale);
            const char* topYModes[] = {
                LanguageManager::GetText("CAVE_TOP_Y_AUTO"),
                LanguageManager::GetText("CAVE_TOP_Y_MANUAL")
            };
            int topYModeIdx = MapRenderState::g_caveTopYAuto ? 0 : 1;
            ImGui::SetNextItemWidth(230.0f * curScale);
            if (ImGui::Combo("##CaveTopYMode", &topYModeIdx, topYModes, 2)) {
                MapRenderState::g_caveTopYAuto = (topYModeIdx == 0);
                LanguageManager::SaveConfig();
            }

            ImGui::Spacing();

            // === Top Y: 滑块 + 输入框(带+-微调) + 重置 ===
            ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "%s", LanguageManager::GetText("CAVE_TOP_Y"));
            ImGui::SameLine(210.0f * curScale);
            int topY = MapRenderState::g_caveTopY;
            ImGui::SetNextItemWidth(125.0f * curScale);
            if (ImGui::SliderInt("##CaveTopY", &topY, -64, 320, "%d")) {
                MapRenderState::g_caveTopY = topY;
                LanguageManager::SaveConfig();
            }
            ImGui::SameLine();
            ImGui::SetNextItemWidth(105.0f * curScale);
            if (ImGui::InputInt("##CaveTopYIn", &topY, 1, 5, ImGuiInputTextFlags_EnterReturnsTrue)) {
                topY = (topY < -64) ? -64 : (topY > 320) ? 320 : topY;
                MapRenderState::g_caveTopY = topY;
                LanguageManager::SaveConfig();
            }
            ImGui::SameLine();
            if (ImGui::Button("\u21BA##ResetTopY", ImVec2(ImGui::GetFrameHeight(), ImGui::GetFrameHeight()))) {
                MapRenderState::g_caveTopY = 64;  // 重置为海平面 (有效范围 [-64,320])
                LanguageManager::SaveConfig();
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("%s (64)", LanguageManager::GetText("RESET"));
            }
            ImGui::PushTextWrapPos(ImGui::GetCursorPos().x + 490.0f * curScale);
            ImGui::TextColored(ImVec4(0.5f, 0.5f, 0.5f, 1.0f), "%s", LanguageManager::GetText("CAVE_TOP_Y_DESC"));
            ImGui::PopTextWrapPos();

            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();

            // === Cave Depth: 滑块 + 输入框(带+-微调) + 重置 ===
            ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "%s", LanguageManager::GetText("CAVE_DEPTH"));
            ImGui::SameLine(210.0f * curScale);
            int depth = MapRenderState::g_caveDepth;
            ImGui::SetNextItemWidth(125.0f * curScale);
            if (ImGui::SliderInt("##CaveDepth", &depth, 1, 64, "%d")) {
                MapRenderState::g_caveDepth = depth;
                LanguageManager::SaveConfig();
            }
            ImGui::SameLine();
            ImGui::SetNextItemWidth(105.0f * curScale);
            if (ImGui::InputInt("##CaveDepthIn", &depth, 1, 5, ImGuiInputTextFlags_EnterReturnsTrue)) {
                depth = (depth < 1) ? 1 : (depth > 64) ? 64 : depth;
                MapRenderState::g_caveDepth = depth;
                LanguageManager::SaveConfig();
            }
            ImGui::SameLine();
            if (ImGui::Button("\u21BA##ResetDepth", ImVec2(ImGui::GetFrameHeight(), ImGui::GetFrameHeight()))) {
                MapRenderState::g_caveDepth = 30;
                LanguageManager::SaveConfig();
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("%s (30)", LanguageManager::GetText("RESET"));
            }
            ImGui::PushTextWrapPos(ImGui::GetCursorPos().x + 490.0f * curScale);
            ImGui::TextColored(ImVec4(0.5f, 0.5f, 0.5f, 1.0f), "%s", LanguageManager::GetText("CAVE_DEPTH_DESC"));
            ImGui::PopTextWrapPos();

            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();

            // === Legible Cave Maps (复选框) ===
            if (ImGui::Checkbox(LanguageManager::GetText("CAVE_LEGIBLE"), &MapRenderState::g_legibleCaveMaps)) {
                LanguageManager::SaveConfig();
            }
            ImGui::PushTextWrapPos(ImGui::GetCursorPos().x + 490.0f * curScale);
            ImGui::TextColored(ImVec4(0.5f, 0.5f, 0.5f, 1.0f), "%s", LanguageManager::GetText("CAVE_LEGIBLE_DESC"));
            ImGui::PopTextWrapPos();

            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();

            // === 当前状态 ===
            if (MapRenderState::g_caveModeActive) {
                ImGui::TextColored(ImVec4(0.2f, 1.0f, 0.2f, 1.0f), "%s (Y=%d)",
                    LanguageManager::GetText("CAVE_ACTIVE"), MapRenderState::g_caveStartY);
            } else {
                ImGui::TextColored(ImVec4(0.6f, 0.6f, 0.6f, 1.0f), "%s", LanguageManager::GetText("CAVE_INACTIVE"));
            }
        }
        ImGui::End();
    }

    // ==========================================
    // [传送安全增强] 地形加载遮罩层 UI
    // 功能：
    //   - 在 pendingSurfaceProbe / TeleportState::Loading/Validating 期间显示
    //     半透明全屏遮罩 + 居中模态窗 + 旋转加载动画 + 状态消息
    //   - 在 TeleportState::Failed 期间显示失败提示（2.5 秒后自动重置）
    //   - 防止用户在加载未完成时触发其他传送或操作（模态拦截输入）
    // ==========================================
    inline void RenderTeleportLoadingOverlay() {
        int state = MapRenderState::teleportState.load();

        // 失败状态自动重置计时器（2.5 秒后回到 Idle，避免遮罩永久停留）
        static double failedShowStart = -1.0;
        if (state == (int)MapRenderState::TeleportState::Failed) {
            if (failedShowStart < 0.0) failedShowStart = ImGui::GetTime();
            if (ImGui::GetTime() - failedShowStart > 2.5) {
                MapRenderState::teleportState.store((int)MapRenderState::TeleportState::Idle);
                MapRenderState::teleportFailReason.clear();
                failedShowStart = -1.0;
                return;
            }
        } else if (state == (int)MapRenderState::TeleportState::Done) {
            MapRenderState::teleportState.store((int)MapRenderState::TeleportState::Idle);
            MapRenderState::teleportStatusMsg.clear();
            failedShowStart = -1.0;
            return;
        } else {
            failedShowStart = -1.0;
        }

        bool showLoading = MapRenderState::pendingSurfaceProbe.load() ||
                           state == (int)MapRenderState::TeleportState::Loading ||
                           state == (int)MapRenderState::TeleportState::Validating;
        bool showFailed = (state == (int)MapRenderState::TeleportState::Failed);

        if (!showLoading && !showFailed) return;

        float curScale = MapRenderState::globalUIScale;
        if (curScale < 0.1f) curScale = 1.0f;

        ImGuiIO& io = ImGui::GetIO();
        ImVec2 displaySize = io.DisplaySize;

        // 半透明黑色背景遮罩（仅在加载/失败状态下显示，避免遮挡画面其他时刻）
        if (showLoading) {
            ImGui::GetBackgroundDrawList()->AddRectFilled(
                ImVec2(0, 0), displaySize, IM_COL32(0, 0, 0, 140));
        } else if (showFailed) {
            ImGui::GetBackgroundDrawList()->AddRectFilled(
                ImVec2(0, 0), displaySize, IM_COL32(20, 0, 0, 130));
        }

        if (showLoading) {
            // 居中模态窗口（加载中）
            ImGui::SetNextWindowPos(ImVec2(displaySize.x * 0.5f, displaySize.y * 0.5f),
                                    ImGuiCond_Always, ImVec2(0.5f, 0.5f));
            ImGui::SetNextWindowSize(ImVec2(380.0f * curScale, 0), ImGuiCond_Always);
            ImGuiWindowFlags flags = ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize |
                                     ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoTitleBar |
                                     ImGuiWindowFlags_NoFocusOnAppearing;
            if (ImGui::Begin("##TeleportLoadingOverlay", nullptr, flags)) {
                // 旋转加载动画：8 个圆点围绕中心点旋转
                ImVec2 winPos = ImGui::GetWindowPos();
                float winW = ImGui::GetWindowWidth();
                ImVec2 center(winPos.x + winW * 0.5f, winPos.y + 50.0f * curScale);
                const int dotCount = 8;
                const float radius = 20.0f * curScale;
                float time = (float)ImGui::GetTime();
                ImDrawList* dl = ImGui::GetWindowDrawList();
                for (int i = 0; i < dotCount; ++i) {
                    float angle = time * 3.5f + (float)i * (2.0f * 3.14159265f / dotCount);
                    float x = center.x + std::cos(angle) * radius;
                    float y = center.y + std::sin(angle) * radius;
                    // 透明度按 i 递减，营造旋转拖尾效果
                    int alpha = 255 - (i * 220 / dotCount);
                    if (alpha < 30) alpha = 30;
                    ImU32 dotCol = IM_COL32(120, 200, 255, alpha);
                    dl->AddCircleFilled(ImVec2(x, y), 5.0f * curScale, dotCol);
                }

                // 占位高度（为动画留出空间）
                ImGui::Dummy(ImVec2(0, 80.0f * curScale));

                // 主状态消息文本（居中）
                const char* msg = MapRenderState::teleportStatusMsg.empty() ?
                                  LanguageManager::GetText("TELEPORT_LOADING") :
                                  MapRenderState::teleportStatusMsg.c_str();
                float textWidth = ImGui::CalcTextSize(msg).x;
                ImGui::SetCursorPosX((ImGui::GetWindowWidth() - textWidth) * 0.5f);
                ImGui::Text("%s", msg);

                // 辅助提示文本（灰色）
                ImGui::Spacing();
                const char* hint = LanguageManager::GetText("TELEPORT_LOADING_HINT");
                float hintWidth = ImGui::CalcTextSize(hint).x;
                ImGui::SetCursorPosX((ImGui::GetWindowWidth() - hintWidth) * 0.5f);
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.6f, 0.6f, 0.6f, 1.0f));
                ImGui::Text("%s", hint);
                ImGui::PopStyleColor();
            }
            ImGui::End();
        } else if (showFailed) {
            // 居中模态窗口（失败提示）
            ImGui::SetNextWindowPos(ImVec2(displaySize.x * 0.5f, displaySize.y * 0.5f),
                                    ImGuiCond_Always, ImVec2(0.5f, 0.5f));
            ImGui::SetNextWindowSize(ImVec2(400.0f * curScale, 0), ImGuiCond_Always);
            ImGuiWindowFlags flags = ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize |
                                     ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoTitleBar |
                                     ImGuiWindowFlags_NoFocusOnAppearing;
            if (ImGui::Begin("##TeleportFailedOverlay", nullptr, flags)) {
                // 红色失败标题（居中）
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.35f, 0.35f, 1.0f));
                const char* failTitle = LanguageManager::GetText("TELEPORT_FAILED");
                float titleWidth = ImGui::CalcTextSize(failTitle).x;
                ImGui::SetCursorPosX((ImGui::GetWindowWidth() - titleWidth) * 0.5f);
                ImGui::Text("%s", failTitle);
                ImGui::PopStyleColor();

                ImGui::Spacing();

                // 失败详情消息（居中，灰白色）
                const char* failMsg = MapRenderState::teleportFailReason.empty() ?
                                      LanguageManager::GetText("TELEPORT_FAILED_MSG") :
                                      MapRenderState::teleportFailReason.c_str();
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.85f, 0.85f, 0.85f, 1.0f));
                float msgWidth = ImGui::CalcTextSize(failMsg).x;
                float availW = ImGui::GetWindowWidth() - 2.0f * ImGui::GetStyle().WindowPadding.x;
                if (msgWidth > availW) {
                    // 长消息使用 TextWrapped 居中
                    ImGui::SetCursorPosX(ImGui::GetStyle().WindowPadding.x);
                    ImGui::TextWrapped("%s", failMsg);
                } else {
                    ImGui::SetCursorPosX((ImGui::GetWindowWidth() - msgWidth) * 0.5f);
                    ImGui::Text("%s", failMsg);
                }
                ImGui::PopStyleColor();

                ImGui::Spacing();

                // 自动消失提示
                const char* dismissHint = LanguageManager::GetText("TELEPORT_FAILED_DISMISS");
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.5f, 0.5f, 0.5f, 1.0f));
                float hintWidth = ImGui::CalcTextSize(dismissHint).x;
                ImGui::SetCursorPosX((ImGui::GetWindowWidth() - hintWidth) * 0.5f);
                ImGui::Text("%s", dismissHint);
                ImGui::PopStyleColor();
            }
            ImGui::End();
        }
    }

    // ==========================================
    // [P3] 路径点集合切换 Toast 通知 (Waypoint Set Toast)
    // 居中悬浮于屏幕上方，带平滑淡入淡出动画 (2.5 秒)
    // ==========================================
    inline void RenderWaypointSetToast() {
        if (MapRenderState::g_waypointSetToastTimer <= 0.0f || MapRenderState::g_waypointSetToast.empty()) {
            return;
        }

        float dt = ImGui::GetIO().DeltaTime;
        MapRenderState::g_waypointSetToastTimer -= dt;
        if (MapRenderState::g_waypointSetToastTimer <= 0.0f) {
            MapRenderState::g_waypointSetToastTimer = 0.0f;
            MapRenderState::g_waypointSetToast.clear();
            return;
        }

        // 计算透明度 (平滑淡入淡出): 总时长 2.5s
        // 前 0.3s 淡入 (timer 从 2.5 降到 2.2)
        // 最后 0.5s 淡出 (timer 从 0.5 降到 0.0)
        float alpha = 1.0f;
        float elapsed = 2.5f - MapRenderState::g_waypointSetToastTimer;
        if (elapsed < 0.3f) {
            alpha = elapsed / 0.3f;
        } else if (MapRenderState::g_waypointSetToastTimer < 0.5f) {
            alpha = MapRenderState::g_waypointSetToastTimer / 0.5f;
        }
        alpha = std::clamp(alpha, 0.0f, 1.0f);

        float curScale = MapRenderState::globalUIScale;
        if (curScale < 0.1f) curScale = 1.0f;

        const char* text = MapRenderState::g_waypointSetToast.c_str();
        ImVec2 textSize = ImGui::CalcTextSize(text);

        float padX = 20.0f * curScale;
        float padY = 8.0f * curScale;
        float boxW = textSize.x + padX * 2.0f;
        float boxH = textSize.y + padY * 2.0f;

        ImVec2 dispSize = ImGui::GetIO().DisplaySize;
        float posX = (dispSize.x - boxW) * 0.5f;
        float posY = 40.0f * curScale;

        ImDrawList* fgDraw = ImGui::GetForegroundDrawList();

        ImU32 bgCol = IM_COL32(18, 22, 28, (int)(225.0f * alpha));
        ImU32 borderCol = IM_COL32(75, 145, 235, (int)(230.0f * alpha));
        ImU32 textCol = IM_COL32(255, 255, 255, (int)(255.0f * alpha));

        // 柔和外发光阴影
        fgDraw->AddRectFilled(ImVec2(posX - 2.0f * curScale, posY - 2.0f * curScale),
                              ImVec2(posX + boxW + 2.0f * curScale, posY + boxH + 2.0f * curScale),
                              IM_COL32(0, 0, 0, (int)(100.0f * alpha)), 8.0f * curScale);

        // 圆角矩形底板
        fgDraw->AddRectFilled(ImVec2(posX, posY), ImVec2(posX + boxW, posY + boxH), bgCol, 6.0f * curScale);
        fgDraw->AddRect(ImVec2(posX, posY), ImVec2(posX + boxW, posY + boxH), borderCol, 6.0f * curScale, 0, 1.5f * curScale);

        // 文字绘制
        fgDraw->AddText(ImVec2(posX + padX, posY + padY), textCol, text);
    }

    // ==========================================
    // 小地图状态切换 Toast 悬浮通知
    // ==========================================
    inline void RenderMinimapToast() {
        if (MapRenderState::g_minimapToastTimer <= 0.0f || MapRenderState::g_minimapToast.empty()) {
            return;
        }

        float dt = ImGui::GetIO().DeltaTime;
        MapRenderState::g_minimapToastTimer -= dt;
        if (MapRenderState::g_minimapToastTimer <= 0.0f) {
            MapRenderState::g_minimapToastTimer = 0.0f;
            MapRenderState::g_minimapToast.clear();
            return;
        }

        float alpha = 1.0f;
        float elapsed = 2.0f - MapRenderState::g_minimapToastTimer;
        if (elapsed < 0.25f) {
            alpha = elapsed / 0.25f;
        } else if (MapRenderState::g_minimapToastTimer < 0.4f) {
            alpha = MapRenderState::g_minimapToastTimer / 0.4f;
        }
        alpha = std::clamp(alpha, 0.0f, 1.0f);

        float curScale = MapRenderState::globalUIScale;
        if (curScale < 0.1f) curScale = 1.0f;

        const char* text = MapRenderState::g_minimapToast.c_str();
        ImVec2 textSize = ImGui::CalcTextSize(text);

        float padX = 18.0f * curScale;
        float padY = 7.0f * curScale;
        float boxW = textSize.x + padX * 2.0f;
        float boxH = textSize.y + padY * 2.0f;

        ImVec2 dispSize = ImGui::GetIO().DisplaySize;
        float posX = (dispSize.x - boxW) * 0.5f;
        float posY = 75.0f * curScale;

        ImDrawList* fgDraw = ImGui::GetForegroundDrawList();

        ImU32 bgCol = IM_COL32(18, 22, 28, (int)(225.0f * alpha));
        ImU32 borderCol = IM_COL32(65, 195, 115, (int)(230.0f * alpha));
        ImU32 textCol = IM_COL32(255, 255, 255, (int)(255.0f * alpha));

        fgDraw->AddRectFilled(ImVec2(posX - 2.0f * curScale, posY - 2.0f * curScale),
                              ImVec2(posX + boxW + 2.0f * curScale, posY + boxH + 2.0f * curScale),
                              IM_COL32(0, 0, 0, (int)(110.0f * alpha)), 6.0f * curScale);
        fgDraw->AddRectFilled(ImVec2(posX, posY), ImVec2(posX + boxW, posY + boxH), bgCol, 5.0f * curScale);
        fgDraw->AddRect(ImVec2(posX, posY), ImVec2(posX + boxW, posY + boxH), borderCol, 5.0f * curScale, 0, 1.5f * curScale);
        fgDraw->AddText(ImVec2(posX + padX, posY + padY), textCol, text);
    }

    // ==========================================
    // [多世界 / 子世界地图实例管理] UI 渲染
    // ==========================================
    inline void RenderNewMapModal() {
        if (!MapRenderState::showNewMapModal) return;
        float curScale = MapRenderState::globalUIScale;
        if (curScale < 0.1f) curScale = 1.0f;

        ImGuiIO& io = ImGui::GetIO();
        ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(ImVec2(380.0f * curScale, 0.0f));

        ImGuiWindowFlags flags = ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_AlwaysAutoResize;
        if (ImGui::Begin(LanguageManager::GetText("CREATE_NEW_MAP"), &MapRenderState::showNewMapModal, flags)) {
            static std::string errorMsg = "";
            if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
                errorMsg = "";
                MapRenderState::showNewMapModal = false;
            }
            ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "%s", LanguageManager::GetText("MAP_NAME_INPUT"));
            ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
            bool enterPressed = InputTextWithIME("##NewMapNameInput", MapRenderState::newMapNameInput, sizeof(MapRenderState::newMapNameInput), ImGuiInputTextFlags_EnterReturnsTrue);

            if (!errorMsg.empty()) {
                ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "%s", errorMsg.c_str());
            }

            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();

            auto doCreate = [&]() {
                std::string name = MapRenderState::newMapNameInput;
                size_t first = name.find_first_not_of(" \t\r\n");
                size_t last = name.find_last_not_of(" \t\r\n");
                if (first == std::string::npos) {
                    errorMsg = LanguageManager::GetText("NEW_MAP_NAME_EMPTY");
                    return;
                }
                name = name.substr(first, (last - first + 1));
                if (MultiworldManager::CreateMap(name)) {
                    errorMsg = "";
                    MapRenderState::showNewMapModal = false;
                } else {
                    errorMsg = LanguageManager::GetText("NEW_MAP_NAME_EXISTS");
                }
            };

            if (ImGui::Button(LanguageManager::GetText("CONFIRM"), ImVec2(100.0f * curScale, 28.0f * curScale)) || enterPressed) {
                doCreate();
            }
            ImGui::SameLine();
            if (ImGui::Button(LanguageManager::GetText("CANCEL"), ImVec2(100.0f * curScale, 28.0f * curScale))) {
                errorMsg = "";
                MapRenderState::showNewMapModal = false;
            }

            ImGui::End();
        }
    }

    inline void RenderRenameMapModal() {
        if (!MapRenderState::showRenameMapModal) return;
        float curScale = MapRenderState::globalUIScale;
        if (curScale < 0.1f) curScale = 1.0f;

        ImGuiIO& io = ImGui::GetIO();
        ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(ImVec2(380.0f * curScale, 0.0f));

        ImGuiWindowFlags flags = ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_AlwaysAutoResize;
        if (ImGui::Begin(LanguageManager::GetText("RENAME_MAP"), &MapRenderState::showRenameMapModal, flags)) {
            if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
                MapRenderState::showRenameMapModal = false;
            }
            ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
            bool enterPressed = InputTextWithIME("##RenameMapNameInput", MapRenderState::renameMapNameInput, sizeof(MapRenderState::renameMapNameInput), ImGuiInputTextFlags_EnterReturnsTrue);

            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();

            auto doRename = [&]() {
                std::string name = MapRenderState::renameMapNameInput;
                size_t first = name.find_first_not_of(" \t\r\n");
                size_t last = name.find_last_not_of(" \t\r\n");
                if (first != std::string::npos) {
                    name = name.substr(first, (last - first + 1));
                    MultiworldManager::RenameMap(MapRenderState::renamingMapId, name);
                    MapRenderState::showRenameMapModal = false;
                }
            };

            if (ImGui::Button(LanguageManager::GetText("SAVE"), ImVec2(100.0f * curScale, 28.0f * curScale)) || enterPressed) {
                doRename();
            }
            ImGui::SameLine();
            if (ImGui::Button(LanguageManager::GetText("CANCEL"), ImVec2(100.0f * curScale, 28.0f * curScale))) {
                MapRenderState::showRenameMapModal = false;
            }

            ImGui::End();
        }
    }

    inline void RenderConnectMapModal() {
        if (!MapRenderState::showConnectMapModal) return;
        float curScale = MapRenderState::globalUIScale;
        if (curScale < 0.1f) curScale = 1.0f;

        ImGuiIO& io = ImGui::GetIO();
        ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(ImVec2(480.0f * curScale, 360.0f * curScale));

        ImGuiWindowFlags flags = ImGuiWindowFlags_NoCollapse;
        if (ImGui::Begin(LanguageManager::GetText("CONNECT_MAP_MODAL_TITLE"), &MapRenderState::showConnectMapModal, flags)) {
            if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
                MapRenderState::showConnectMapModal = false;
            }
            std::string targetId = MapRenderState::selectedConfigMapId;
            auto maps = MultiworldManager::GetMapList();
            std::string targetName = targetId;
            for (const auto& m : maps) {
                if (m.id == targetId) {
                    targetName = m.name;
                    break;
                }
            }

            ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "%s: %s (%s)", LanguageManager::GetText("CONNECT_MAP"), targetName.c_str(), targetId.c_str());
            ImGui::TextWrapped("%s", LanguageManager::GetText("CONNECTED_MAPS_DESC"));
            ImGui::Separator();
            ImGui::Spacing();

            ImGui::BeginChild("##ConnectListChild", ImVec2(0.0f, 200.0f * curScale), true);
            for (const auto& other : maps) {
                if (other.id == targetId) continue;
                bool isConn = MultiworldManager::AreMapsConnected(targetId, other.id);
                char cbLabel[256];
                snprintf(cbLabel, sizeof(cbLabel), "%s [%s]##Conn_%s", other.name.c_str(), other.id.c_str(), other.id.c_str());
                if (ImGui::Checkbox(cbLabel, &isConn)) {
                    if (isConn) {
                        MultiworldManager::ConnectMaps(targetId, other.id);
                    } else {
                        MultiworldManager::DisconnectMaps(targetId, other.id);
                    }
                }
            }
            ImGui::EndChild();

            ImGui::Spacing();
            if (ImGui::Button(LanguageManager::GetText("CLOSE"), ImVec2(100.0f * curScale, 28.0f * curScale))) {
                MapRenderState::showConnectMapModal = false;
            }

            ImGui::End();
        }
    }

    inline void RenderTeleportNotConnectedWarning() {
        if (!MapRenderState::showTeleportNotConnectedWarning) return;
        float curScale = MapRenderState::globalUIScale;
        if (curScale < 0.1f) curScale = 1.0f;

        ImGuiIO& io = ImGui::GetIO();
        ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(ImVec2(450.0f * curScale, 0.0f));
        ImGui::SetNextWindowFocus();

        ImGuiWindowFlags flags = ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_AlwaysAutoResize;
        if (ImGui::Begin(LanguageManager::GetText("WARNING"), &MapRenderState::showTeleportNotConnectedWarning, flags)) {
            if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
                MapRenderState::showTeleportNotConnectedWarning = false;
            }
            ImGui::TextColored(ImVec4(1.0f, 0.7f, 0.2f, 1.0f), "\xe2\x9a\xa0 %s", LanguageManager::GetText("WARNING"));
            ImGui::Spacing();
            ImGui::TextWrapped("%s", LanguageManager::GetText("DISCONNECTED_MAP_WARN"));
            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();

            if (ImGui::Button(LanguageManager::GetText("CONNECT_MAP"), ImVec2(120.0f * curScale, 28.0f * curScale))) {
                MapRenderState::selectedConfigMapId = MultiworldManager::GetActiveMapId();
                MapRenderState::showConnectMapModal = true;
                MapRenderState::showTeleportNotConnectedWarning = false;
            }
            ImGui::SameLine();
            if (ImGui::Button(LanguageManager::GetText("CANCEL"), ImVec2(100.0f * curScale, 28.0f * curScale))) {
                MapRenderState::showTeleportNotConnectedWarning = false;
            }

            ImGui::End();
        }
    }

    inline void RenderMapSelectionModal(bool embedded = false) {
        if (!embedded && !MapRenderState::showMapSelectionUI) return;
        float curScale = std::clamp(MapRenderState::globalUIScale, 0.5f, 2.5f);
        bool windowOpen = true;

        if (!embedded) {
            ImGuiIO& io = ImGui::GetIO();
            ImGui::GetBackgroundDrawList()->AddRectFilled(ImVec2(0, 0), io.DisplaySize, IM_COL32(0, 0, 0, 110));
            ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
            ImGui::SetNextWindowSizeConstraints(ImVec2(800.0f * curScale, 480.0f * curScale), ImVec2(1600.0f * curScale, 1200.0f * curScale));
            ImGui::SetNextWindowSize(ImVec2(820.0f * curScale, 520.0f * curScale), ImGuiCond_FirstUseEver);

            ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
            ImGui::PushStyleColor(ImGuiCol_WindowBg,        ImVec4(0.086f, 0.102f, 0.110f, 0.92f));
            ImGui::PushStyleColor(ImGuiCol_TitleBg,         ImVec4(0.110f, 0.125f, 0.133f, 0.96f));
            ImGui::PushStyleColor(ImGuiCol_TitleBgActive,   ImVec4(0.110f, 0.125f, 0.133f, 0.98f));
            ImGui::PushStyleColor(ImGuiCol_Border,          ImVec4(0.373f, 0.400f, 0.424f, 0.86f));
            ImGui::PushStyleColor(ImGuiCol_Button,          ImVec4(0.165f, 0.180f, 0.196f, 0.92f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered,   ImVec4(0.227f, 0.259f, 0.275f, 0.96f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive,    ImVec4(0.133f, 0.204f, 0.149f, 1.00f));
            ImGui::PushStyleColor(ImGuiCol_Separator,       ImVec4(0.227f, 0.251f, 0.267f, 0.85f));

            ImGuiWindowFlags flags = ImGuiWindowFlags_NoCollapse;
            windowOpen = ImGui::Begin(LanguageManager::GetText("MAP_SELECTION_TITLE"), &MapRenderState::showMapSelectionUI, flags);
        }

        if (windowOpen) {
            if (!embedded && ImGui::IsKeyPressed(ImGuiKey_Escape)) {
                MapRenderState::showMapSelectionUI = false;
            }
            // 顶部：选择模式切换
            ImGui::TextColored(ImVec4(0.384f, 0.839f, 0.345f, 1.0f), "%s", LanguageManager::GetText("MAP_SELECTION_MODE"));
            ImGui::SameLine();

            int curMode = (int)MultiworldManager::GetSelectionMode();
            bool modeChanged = false;

            if (ImGui::RadioButton(LanguageManager::GetText("MAP_MODE_SINGLE"), curMode == 0)) {
                curMode = 0; modeChanged = true;
            }
            ImGui::SameLine();
            if (ImGui::RadioButton(LanguageManager::GetText("MAP_MODE_MANUAL"), curMode == 1)) {
                curMode = 1; modeChanged = true;
            }
            ImGui::SameLine();
            if (ImGui::RadioButton(LanguageManager::GetText("MAP_MODE_WORLD_SPAWN"), curMode == 2)) {
                curMode = 2; modeChanged = true;
            }

            if (modeChanged) {
                MultiworldManager::SetSelectionMode((MultiworldManager::MapSelectionMode)curMode);
            }

            // 模式描述说明文本
            const char* desc = (curMode == 0) ? LanguageManager::GetText("MAP_MODE_SINGLE_DESC") :
                               (curMode == 1) ? LanguageManager::GetText("MAP_MODE_MANUAL_DESC") :
                               LanguageManager::GetText("MAP_MODE_WORLD_SPAWN_DESC");
            ImGui::TextDisabled("%s", desc);

            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();

            // 顶部操作栏
            auto maps = MultiworldManager::GetMapList();
            std::string activeMapId = MultiworldManager::GetActiveMapId();

            char countInfo[128];
            snprintf(countInfo, sizeof(countInfo), LanguageManager::GetText("MAP_TOTAL_INFO"), (int)maps.size(), MultiworldManager::GetActiveMapName().c_str());
            ImGui::Text("%s", countInfo);
            ImGui::SameLine(ImGui::GetWindowWidth() - 150.0f * curScale);
            if (ImGui::Button(LanguageManager::GetText("CREATE_NEW_MAP"), ImVec2(130.0f * curScale, 26.0f * curScale))) {
                MapRenderState::newMapNameInput[0] = '\0';
                MapRenderState::showNewMapModal = true;
            }

            // 区域重载与独立副本另存快捷栏
            {
                int viewDim = MapRenderState::GetEffectiveViewDimensionId();
                bool viewIsCave = (viewDim == 1) || (viewDim == 0 && MapRenderState::bigMapOverworldCave);
                if (ImGui::Button(LanguageManager::GetText("RELOAD_ALL_REGIONS"), ImVec2(0.0f, 24.0f * curScale))) {
                    int cnt = MapCacheManager::ReloadAllRegions();
                    char buf[256];
                    snprintf(buf, sizeof(buf), LanguageManager::GetText("RELOAD_ALL_REGIONS_DONE"), cnt);
                    MapRenderState::g_regionOpStatusText = buf;
                    MapRenderState::g_regionOpStatusTime = std::chrono::steady_clock::now();
                }
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", LanguageManager::GetText("RELOAD_ALL_REGIONS_DESC"));

                ImGui::SameLine();
                if (ImGui::Button(LanguageManager::GetText("RELOAD_VIEWED_REGIONS"), ImVec2(0.0f, 24.0f * curScale))) {
                    int cnt = MapCacheManager::ReloadViewedRegions(
                        MapRenderState::g_viewedMinRx,
                        MapRenderState::g_viewedMaxRx,
                        MapRenderState::g_viewedMinRz,
                        MapRenderState::g_viewedMaxRz,
                        viewIsCave
                    );
                    char buf[256];
                    snprintf(buf, sizeof(buf), LanguageManager::GetText("RELOAD_VIEWED_REGIONS_DONE"), cnt);
                    MapRenderState::g_regionOpStatusText = buf;
                    MapRenderState::g_regionOpStatusTime = std::chrono::steady_clock::now();
                }
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", LanguageManager::GetText("RELOAD_VIEWED_REGIONS_DESC"));

                ImGui::SameLine();
                if (ImGui::Button(LanguageManager::GetText("CONVERT_ALL_REGIONS"), ImVec2(0.0f, 24.0f * curScale))) {
                    std::string newId, newName;
                    int copiedFiles = 0;
                    if (MapCacheManager::ConvertAllRegionsToMap(newId, newName, copiedFiles)) {
                        char buf[256];
                        snprintf(buf, sizeof(buf), LanguageManager::GetText("CONVERT_ALL_REGIONS_DONE"), newName.c_str(), copiedFiles);
                        MapRenderState::g_regionOpStatusText = buf;
                        MapRenderState::g_regionOpStatusTime = std::chrono::steady_clock::now();
                    }
                }
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", LanguageManager::GetText("CONVERT_ALL_REGIONS_DESC"));

                ImGui::SameLine();
                auto syncProg2 = WorldSaveScanner::GetProgress();
                if (!syncProg2.isScanning) {
                    if (ImGui::Button(LanguageManager::GetText("SYNC_WORLD_SAVE_REGIONS"), ImVec2(0.0f, 24.0f * curScale))) {
                        WorldSaveScanner::StartScan();
                    }
                    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", LanguageManager::GetText("SYNC_WORLD_SAVE_REGIONS_DESC"));
                } else {
                    char progBuf[64];
                    snprintf(progBuf, sizeof(progBuf), "%d%%", (int)(syncProg2.progressFraction * 100.0f));
                    ImGui::ProgressBar(syncProg2.progressFraction, ImVec2(100.0f * curScale, 24.0f * curScale), progBuf);
                    ImGui::SameLine();
                    if (ImGui::Button(LanguageManager::GetText("SYNC_WORLD_SAVE_CANCEL"), ImVec2(0.0f, 24.0f * curScale))) {
                        WorldSaveScanner::CancelScan();
                    }
                }

                if (!MapRenderState::g_regionOpStatusText.empty()) {
                    float elapsed = std::chrono::duration<float>(std::chrono::steady_clock::now() - MapRenderState::g_regionOpStatusTime).count();
                    if (elapsed < 6.0f) {
                        ImGui::SameLine();
                        ImGui::TextColored(ImVec4(0.35f, 0.95f, 0.45f, 1.0f), "%s", MapRenderState::g_regionOpStatusText.c_str());
                    }
                }
            }

            ImGui::Spacing();

            // 表格展示地图实例
            ImGuiTableFlags tableFlags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable;
            if (ImGui::BeginTable("##MapListTable", 6, tableFlags, ImVec2(0.0f, 320.0f * curScale))) {
                ImGui::TableSetupColumn(LanguageManager::GetText("MAP_INSTANCE_COL_STATUS"), ImGuiTableColumnFlags_WidthFixed, 85.0f * curScale);
                ImGui::TableSetupColumn(LanguageManager::GetText("MAP_INSTANCE_COL_NAME"), ImGuiTableColumnFlags_WidthStretch, 120.0f * curScale);
                ImGui::TableSetupColumn(LanguageManager::GetText("MAP_INSTANCE_COL_ID"), ImGuiTableColumnFlags_WidthFixed, 105.0f * curScale);
                ImGui::TableSetupColumn(LanguageManager::GetText("MAP_INSTANCE_COL_REGIONS"), ImGuiTableColumnFlags_WidthFixed, 90.0f * curScale);
                ImGui::TableSetupColumn(LanguageManager::GetText("MAP_INSTANCE_COL_CONNECTIONS"), ImGuiTableColumnFlags_WidthFixed, 75.0f * curScale);
                ImGui::TableSetupColumn(LanguageManager::GetText("MAP_INSTANCE_COL_ACTIONS"), ImGuiTableColumnFlags_WidthFixed, 265.0f * curScale);
                ImGui::TableHeadersRow();

                for (const auto& m : maps) {
                    ImGui::TableNextRow();
                    bool isActive = (m.id == activeMapId);

                    // 1. 状态列
                    ImGui::TableSetColumnIndex(0);
                    if (isActive) {
                        ImGui::TextColored(ImVec4(0.2f, 0.9f, 0.3f, 1.0f), "\xe2\x97\x8f %s", LanguageManager::GetText("ACTIVE_MAP"));
                    } else {
                        ImGui::TextDisabled("\xe2\x97\x8b %s", LanguageManager::GetText("STANDBY_MAP"));
                    }

                    // 2. 名称列
                    ImGui::TableSetColumnIndex(1);
                    ImGui::TextUnformatted(m.name.c_str());
                    if (m.spawnX != 0 || m.spawnZ != 0) {
                        ImGui::TextDisabled("(%d, %d)", m.spawnX, m.spawnZ);
                    }

                    // 3. ID 列
                    ImGui::TableSetColumnIndex(2);
                    ImGui::TextDisabled("%s", m.id.c_str());

                    // 4. 区域缓存数
                    ImGui::TableSetColumnIndex(3);
                    int rCount = MultiworldManager::GetMapRegionCount(m.id);
                    ImGui::Text(LanguageManager::GetText("MAP_REGIONS_COUNT"), rCount);

                    // 5. 互联数
                    ImGui::TableSetColumnIndex(4);
                    ImGui::Text(LanguageManager::GetText("MAP_INSTANCES_COUNT"), (int)m.connectedMaps.size());

                    // 6. 操作按钮
                    ImGui::TableSetColumnIndex(5);
                    ImGui::PushID(m.id.c_str());

                    float btnH = 22.0f * curScale;

                    if (!isActive) {
                        if (ImGui::Button(LanguageManager::GetText("SELECT_MAP"), ImVec2(0.0f, btnH))) {
                            MultiworldManager::SetActiveMapId(m.id);
                        }
                        ImGui::SameLine();
                    }

                    if (ImGui::Button(LanguageManager::GetText("RENAME_MAP"), ImVec2(0.0f, btnH))) {
                        MapRenderState::renamingMapId = m.id;
                        snprintf(MapRenderState::renameMapNameInput, sizeof(MapRenderState::renameMapNameInput), "%s", m.name.c_str());
                        MapRenderState::showRenameMapModal = true;
                    }
                    ImGui::SameLine();

                    if (ImGui::Button(LanguageManager::GetText("CONNECT_MAP"), ImVec2(0.0f, btnH))) {
                        MapRenderState::selectedConfigMapId = m.id;
                        MapRenderState::showConnectMapModal = true;
                    }

                    if (!isActive && m.id != "default") {
                        ImGui::SameLine();
                        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.6f, 0.2f, 0.2f, 0.85f));
                        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.8f, 0.25f, 0.25f, 1.0f));
                        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.5f, 0.15f, 0.15f, 1.0f));
                        if (ImGui::Button(LanguageManager::GetText("DELETE"), ImVec2(0.0f, btnH))) {
                            MultiworldManager::DeleteMap(m.id);
                        }
                        ImGui::PopStyleColor(3);
                    }

                    ImGui::PopID();
                }

                ImGui::EndTable();
            }

            if (!embedded) {
                ImGui::Spacing();
                ImGui::Separator();
                ImGui::Spacing();

                if (ImGui::Button(LanguageManager::GetText("CLOSE"), ImVec2(100.0f * curScale, 28.0f * curScale))) {
                    MapRenderState::showMapSelectionUI = false;
                }
            }
        }
        if (!embedded) {
            ImGui::End();
            ImGui::PopStyleColor(8);
            ImGui::PopStyleVar(4);
        }
    }

    // ==========================================
    // [PNG导出] World Map PNG Export 原生 ImGui 窗口
    // ==========================================
    inline void RenderExportPNGScreen() {
        static bool s_wasWindowOpen = false;
        if (!MapRenderState::showExportPNGScreen) {
            s_wasWindowOpen = false;
            return;
        }
        if (!s_wasWindowOpen) {
            MapCacheManager::InvalidateExportPreview();
            s_wasWindowOpen = true;
        }

        float curScale = MapRenderState::globalUIScale;
        if (curScale < 0.1f) curScale = 1.0f;

        ImGuiIO& io = ImGui::GetIO();
        ImGui::SetNextWindowPos(
            ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f),
            ImGuiCond_Appearing,
            ImVec2(0.5f, 0.5f)
        );
        ImGui::SetNextWindowSizeConstraints(ImVec2(480.0f * curScale, 0.0f), ImVec2(680.0f * curScale, io.DisplaySize.y * 0.9f));

        ImGuiWindowFlags winFlags = ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_AlwaysAutoResize;
        if (ImGui::Begin(LanguageManager::GetText("EXPORT_SCREEN_TITLE"), &MapRenderState::showExportPNGScreen, winFlags)) {
            int stage = MapRenderState::exportStage.load();
            int resType = MapRenderState::exportResultType.load();
            bool isExporting = (stage == 1);

            ImGui::BeginDisabled(isExporting);

            // 1. 强制全图导出 (Force Full Map) - 持久保存
            if (ImGui::Checkbox(LanguageManager::GetText("EXPORT_OPT_FULL"), &MapRenderState::exportForceFullMap)) {
                LanguageManager::SaveConfig();
                MapCacheManager::InvalidateExportPreview();
            }
            ImGui::PushTextWrapPos(ImGui::GetCursorPos().x + 480.0f * curScale);
            ImGui::TextColored(ImVec4(0.65f, 0.65f, 0.65f, 1.0f), "%s", LanguageManager::GetText("EXPORT_OPT_FULL_DESC"));
            ImGui::PopTextWrapPos();

            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();

            // 2. 多张无缩放图像 (Multiple Unscaled Images) - 持久保存
            if (ImGui::Checkbox(LanguageManager::GetText("EXPORT_OPT_MULTI"), &MapRenderState::exportMultipleImages)) {
                LanguageManager::SaveConfig();
                MapCacheManager::InvalidateExportPreview();
            }
            ImGui::PushTextWrapPos(ImGui::GetCursorPos().x + 480.0f * curScale);
            ImGui::TextColored(ImVec4(0.65f, 0.65f, 0.65f, 1.0f), "%s", LanguageManager::GetText("EXPORT_OPT_MULTI_DESC"));
            ImGui::PopTextWrapPos();

            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();

            // 3. 导出后自动打开文件夹 (Open Folder After Export) - 持久保存
            if (ImGui::Checkbox(LanguageManager::GetText("EXPORT_OPT_OPEN_FOLDER"), &MapRenderState::exportOpenFolder)) {
                LanguageManager::SaveConfig();
            }
            ImGui::PushTextWrapPos(ImGui::GetCursorPos().x + 480.0f * curScale);
            ImGui::TextColored(ImVec4(0.65f, 0.65f, 0.65f, 1.0f), "%s", LanguageManager::GetText("EXPORT_OPT_OPEN_FOLDER_DESC"));
            ImGui::PopTextWrapPos();

            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();

            // 4. 包含高亮层 (Include Highlights) - 持久保存
            if (ImGui::Checkbox(LanguageManager::GetText("EXPORT_OPT_HIGHLIGHTS"), &MapRenderState::exportIncludeHighlights)) {
                LanguageManager::SaveConfig();
            }
            ImGui::PushTextWrapPos(ImGui::GetCursorPos().x + 480.0f * curScale);
            ImGui::TextColored(ImVec4(0.65f, 0.65f, 0.65f, 1.0f), "%s", LanguageManager::GetText("EXPORT_OPT_HIGHLIGHTS_DESC"));
            ImGui::PopTextWrapPos();

            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();

            // 3.5 夜间模式导出 (Nighttime) - 模拟夜间光照与光源发光效果导出 PNG
            if (ImGui::Checkbox(LanguageManager::GetText("EXPORT_NIGHTTIME"), &MapRenderState::exportNighttime)) {
                LanguageManager::SaveConfig();
            }
            ImGui::PushTextWrapPos(ImGui::GetCursorPos().x + 480.0f * curScale);
            ImGui::TextColored(ImVec4(0.65f, 0.65f, 0.65f, 1.0f), "%s", LanguageManager::GetText("EXPORT_NIGHTTIME_DESC"));
            ImGui::PopTextWrapPos();

            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();

            // 4. 单张图像最大尺寸 (Max Single Image Size: 0=不限制, 1..90 区域) - 持久保存
            ImGui::BeginDisabled(MapRenderState::exportMultipleImages);
            char maxSizeValBuf[64];
            if (MapRenderState::exportScaleDownSquare <= 0) {
                snprintf(maxSizeValBuf, sizeof(maxSizeValBuf), "%s", LanguageManager::GetText("EXPORT_OPT_MAX_SIZE_UNSCALED"));
            } else {
                snprintf(maxSizeValBuf, sizeof(maxSizeValBuf), LanguageManager::GetText("EXPORT_OPT_MAX_SIZE_VAL"),
                         MapRenderState::exportScaleDownSquare, MapRenderState::exportScaleDownSquare);
            }
            ImGui::Text("%s: %s", LanguageManager::GetText("EXPORT_OPT_MAX_SIZE"), maxSizeValBuf);
            ImGui::PushItemWidth(260.0f * curScale);
            if (ImGui::SliderInt("##export_max_size_slider", &MapRenderState::exportScaleDownSquare, 0, 90, maxSizeValBuf)) {
                MapRenderState::exportScaleDownSquare = std::clamp(MapRenderState::exportScaleDownSquare, 0, 90);
                MapCacheManager::InvalidateExportPreview();
            }
            if (ImGui::IsItemDeactivatedAfterEdit()) {
                LanguageManager::SaveConfig();
            }
            ImGui::PopItemWidth();
            ImGui::SameLine();
            ImGui::PushItemWidth(95.0f * curScale);
            if (ImGui::InputInt("##export_max_size_input", &MapRenderState::exportScaleDownSquare, 1, 10)) {
                MapRenderState::exportScaleDownSquare = std::clamp(MapRenderState::exportScaleDownSquare, 0, 90);
                MapCacheManager::InvalidateExportPreview();
            }
            if (ImGui::IsItemDeactivatedAfterEdit()) {
                LanguageManager::SaveConfig();
            }
            ImGui::PopItemWidth();
            ImGui::SameLine();
            if (ImGui::Button("\u21BA##reset_export_max_size", ImVec2(ImGui::GetFrameHeight(), ImGui::GetFrameHeight()))) {
                MapRenderState::exportScaleDownSquare = 20;
                LanguageManager::SaveConfig();
                MapCacheManager::InvalidateExportPreview();
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("%s (20)", LanguageManager::GetText("RESET"));
            }
            ImGui::PushTextWrapPos(ImGui::GetCursorPos().x + 480.0f * curScale);
            ImGui::TextColored(ImVec4(0.65f, 0.65f, 0.65f, 1.0f), "%s", LanguageManager::GetText("EXPORT_OPT_MAX_SIZE_DESC"));
            ImGui::PopTextWrapPos();
            ImGui::EndDisabled();

            ImGui::EndDisabled(); // isExporting

            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();

            // 5. 实时无损导出规格预览 (ImGui 面板直接展示范围与分辨率)
            auto preview = MapCacheManager::GetExportPreviewInfo();
            if (preview.hasValidPixels) {
                if (MapRenderState::hasExportSelection && !MapRenderState::exportForceFullMap) {
                    ImGui::TextColored(ImVec4(0.35f, 0.95f, 0.55f, 1.0f), "[ %s ]", LanguageManager::GetText("EXPORT_SELECTION_ACTIVE"));
                }
                ImGui::TextColored(
                    ImVec4(0.55f, 0.85f, 1.0f, 1.0f),
                    "X: %d .. %d,  Z: %d .. %d  (%d x %d Blocks)",
                    preview.minBlockX, preview.maxBlockX,
                    preview.minBlockZ, preview.maxBlockZ,
                    preview.areaW, preview.areaH
                );
                if (MapRenderState::exportMultipleImages) {
                    ImGui::TextColored(
                        ImVec4(0.55f, 1.0f, 0.65f, 1.0f),
                        "PNG Tiles: %d  |  Tile Size: %d x %d px (%dx Lossless)",
                        preview.tileCount, preview.outW, preview.outH, preview.effectivePixelScale
                    );
                } else {
                    ImGui::TextColored(
                        ImVec4(0.55f, 1.0f, 0.65f, 1.0f),
                        "Output PNG: %d x %d px  (%dx Lossless: 1 Block = %dx%d px)",
                        preview.outW, preview.outH,
                        preview.effectivePixelScale, preview.effectivePixelScale, preview.effectivePixelScale
                    );
                }
            }

            // 6. 导出进度与结果提示
            if (stage == 1) {
                ImGui::Spacing();
                if (MapRenderState::exportMultipleImages) {
                    int total = MapRenderState::exportTotalTiles.load();
                    int completed = MapRenderState::exportCompletedTiles.load();
                    float fraction = (total > 0) ? (static_cast<float>(completed) / static_cast<float>(total)) : 0.0f;
                    if (fraction > 1.0f) fraction = 1.0f;

                    char progressBuf[128];
                    snprintf(progressBuf, sizeof(progressBuf), "%s: %d / %d (%.0f%%)",
                             LanguageManager::GetText("EXPORT_PROGRESS"), completed, total, fraction * 100.0f);

                    ImGui::PushStyleColor(ImGuiCol_PlotHistogram, ImVec4(0.2f, 0.7f, 0.35f, 1.0f));
                    ImGui::ProgressBar(fraction, ImVec2(-1.0f, 24.0f * curScale), progressBuf);
                    ImGui::PopStyleColor();

                    ImGui::Spacing();
                    bool cancelRequested = MapRenderState::exportCancelRequested.load();
                    ImGui::BeginDisabled(cancelRequested);
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.72f, 0.22f, 0.22f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.85f, 0.32f, 0.32f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.60f, 0.16f, 0.16f, 1.0f));
                    if (ImGui::Button(LanguageManager::GetText("EXPORT_CANCEL_AND_CLEAR"), ImVec2(-1.0f, 28.0f * curScale))) {
                        MapRenderState::exportCancelRequested.store(true);
                    }
                    ImGui::PopStyleColor(3);
                    ImGui::EndDisabled();
                } else {
                    ImGui::TextColored(ImVec4(1.0f, 0.9f, 0.35f, 1.0f), "%s", LanguageManager::GetText("EXPORT_EXPORTING"));
                }
            } else if (stage == 2 && resType >= 0) {
                ImGui::Spacing();
                const char* resMsg = "";
                ImVec4 resCol = ImVec4(0.35f, 1.0f, 0.35f, 1.0f);
                switch (resType) {
                    case 0: resMsg = LanguageManager::GetText("EXPORT_RES_SUCCESS"); resCol = ImVec4(0.35f, 1.0f, 0.35f, 1.0f); break;
                    case 1: resMsg = LanguageManager::GetText("EXPORT_RES_EMPTY"); resCol = ImVec4(1.0f, 0.35f, 0.35f, 1.0f); break;
                    case 2: resMsg = LanguageManager::GetText("EXPORT_RES_NOT_PREPARED"); resCol = ImVec4(1.0f, 0.35f, 0.35f, 1.0f); break;
                    case 3: resMsg = LanguageManager::GetText("EXPORT_RES_TOO_BIG"); resCol = ImVec4(1.0f, 0.35f, 0.35f, 1.0f); break;
                    case 4: resMsg = LanguageManager::GetText("EXPORT_RES_OOM"); resCol = ImVec4(1.0f, 0.35f, 0.35f, 1.0f); break;
                    case 6: resMsg = LanguageManager::GetText("EXPORT_RES_CANCELED"); resCol = ImVec4(1.0f, 0.45f, 0.35f, 1.0f); break;
                    default: resMsg = LanguageManager::GetText("EXPORT_RES_IO"); resCol = ImVec4(1.0f, 0.35f, 0.35f, 1.0f); break;
                }
                ImGui::TextColored(resCol, "%s", resMsg);
                std::string pathCopy;
                {
                    std::lock_guard<std::mutex> lk(MapRenderState::exportResultMutex);
                    pathCopy = MapRenderState::exportResultPath;
                }
                if (!pathCopy.empty() && resType == 0) {
                    ImGui::PushTextWrapPos(ImGui::GetCursorPos().x + 480.0f * curScale);
                    ImGui::TextColored(ImVec4(0.8f, 0.8f, 0.8f, 1.0f), "%s", pathCopy.c_str());
                    ImGui::PopTextWrapPos();
                }
            }

            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();

            // 7. 底部操作按钮: 确认 (Confirm) / 返回 (Back)
            float availW = ImGui::GetContentRegionAvail().x;
            float btnW = std::max(140.0f * curScale, (availW - 12.0f * curScale) * 0.5f);

            ImGui::BeginDisabled(isExporting);
            if (ImGui::Button(LanguageManager::GetText("EXPORT_CONFIRM"), ImVec2(btnW, 32.0f * curScale))) {
                MapCacheManager::TriggerExportMapToPNG();
            }
            ImGui::EndDisabled();

            ImGui::SameLine(0.0f, 12.0f * curScale);
            if (ImGui::Button(LanguageManager::GetText("EXPORT_BACK"), ImVec2(btnW, 32.0f * curScale))) {
                MapRenderState::showExportPNGScreen = false;
            }
        }
        ImGui::End();
    }

    inline void UpdateCursorState() {
        static bool s_lastUIActive = false;
        static bool s_lastAnyScreenActive = false;
        static RECT s_lastClipRect = { 0, 0, 0, 0 };

        // 1. 如果正在退出进程：彻底解除裁剪并退出
        if (MapRenderState::g_isShuttingDown.load()) {
            if (g_hasClippedCursor.load()) {
                SafeClipCursorInternal(NULL);
            }
            return;
        }

        HWND hwnd = g_hWnd ? g_hWnd : FindWindowW(L"Minecraft", NULL);
        if (!hwnd) hwnd = GetForegroundWindow();
        bool isForeground = (hwnd && GetForegroundWindow() == hwnd && !IsIconic(hwnd));

        // 2. 如果窗口不在前台或处于最小化状态（失焦、切屏等）：必须立即无条件解除任何裁剪
        if (!isForeground) {
            if (g_hasClippedCursor.load()) {
                SafeClipCursorInternal(NULL);
            }
            return;
        }

        bool uiActiveNow = MapRenderState::IsUIActive();
        bool isNativeScreen = IsMinecraftNativeScreenOpen();
        bool isTyping = NativeIME::isTyping.load();
        bool inWorld = (g_hasPlayer && g_localPlayer != nullptr);
        bool anyScreenActive = uiActiveNow || isNativeScreen || isTyping || !inWorld;

        // 3. 模组界面状态发生跳变时的瞬时交接：
        // 无论用户是通过按键、点击按钮、弹窗关闭还是传送等任何途径关闭了模组界面，
        // 都在状态跳变的下一帧立即完成控制权交接，从根源上杜绝任何时序脱节
        if (s_lastUIActive && !uiActiveNow) {
            if (isNativeScreen) {
                SafeReleaseClientMouse();
                SafeClipCursorInternal(NULL);
                SafeShowHardwareCursor();
            } else {
                SafeGrabClientMouse();
                SafeHideHardwareCursor();
            }
        } else if (!s_lastUIActive && uiActiveNow) {
            SafeReleaseClientMouse();
            SafeClipCursorInternal(NULL);
            SafeShowHardwareCursor();
        }
        s_lastUIActive = uiActiveNow;

        // 4. 原生界面/模组弹窗开启瞬间的光标位置精准还原（恢复原版物品栏/箱子/暂停/聊天框光标记忆）：
        // 游戏处于十字准心游玩时，硬件光标被安全锁定在画面中心以防止误触任务栏与窗口控制按钮。
        // 当用户打开物品栏 (E)、容器、工作台、熔炉、聊天框 (T)、暂停菜单 (ESC) 或模组弹窗时，
        // 立即解除光标裁剪，并将其位置无缝还原至上次悬停处的相对位置，彻底消灭“每次打开光标都跑回屏幕中央”的违和感！
        bool justOpenedScreen = (!s_lastAnyScreenActive && anyScreenActive);
        if (justOpenedScreen) {
            SafeClipCursorInternal(NULL);

            if (!MapRenderState::showBigMap && MapRenderState::g_hasSavedScreenPos) {
                RECT rcClient;
                if (GetClientRect(hwnd, &rcClient) && (rcClient.right > rcClient.left) && (rcClient.bottom > rcClient.top)) {
                    POINT ptTL = { rcClient.left, rcClient.top };
                    POINT ptBR = { rcClient.right, rcClient.bottom };
                    ClientToScreen(hwnd, &ptTL);
                    ClientToScreen(hwnd, &ptBR);

                    int width = ptBR.x - ptTL.x;
                    int height = ptBR.y - ptTL.y;
                    if (width > 0 && height > 0) {
                        int targetX = ptTL.x + (int)(MapRenderState::g_lastScreenNormX * (float)width);
                        int targetY = ptTL.y + (int)(MapRenderState::g_lastScreenNormY * (float)height);
                        targetX = std::clamp(targetX, (int)ptTL.x, (int)ptBR.x - 1);
                        targetY = std::clamp(targetY, (int)ptTL.y, (int)ptBR.y - 1);

                        SafeSetCursorPosInternal(targetX, targetY);

                        if (uiActiveNow && ImGui::GetCurrentContext()) {
                            POINT ptClient = { targetX, targetY };
                            ScreenToClient(hwnd, &ptClient);
                            ImGui::GetIO().MousePos = ImVec2((float)ptClient.x, (float)ptClient.y);
                        }
                    }
                }
            }

            if (isNativeScreen) {
                SafeShowHardwareCursor();
                SafeReleaseClientMouse();
            }
        }

        // 5. 当处于模组界面、原生菜单/容器、打字状态或尚未进入活跃世界时：
        // 必须保障光标完全自由无裁剪，并动态设置 ImGui 对应的样式光标；
        // 并在交互期间持续采样记录用户在界面内的当前光标悬停相对坐标（大地图除外，大地图拥有独立坐标记忆体系）
        if (anyScreenActive) {
            if (g_hasClippedCursor.load()) {
                SafeClipCursorInternal(NULL);
            }

            if (!justOpenedScreen && !MapRenderState::showBigMap) {
                POINT curPt;
                if (GetCursorPos(&curPt)) {
                    RECT rcClient;
                    if (GetClientRect(hwnd, &rcClient) && (rcClient.right > rcClient.left) && (rcClient.bottom > rcClient.top)) {
                        POINT ptTL = { rcClient.left, rcClient.top };
                        POINT ptBR = { rcClient.right, rcClient.bottom };
                        ClientToScreen(hwnd, &ptTL);
                        ClientToScreen(hwnd, &ptBR);
                        if (curPt.x >= ptTL.x && curPt.x < ptBR.x && curPt.y >= ptTL.y && curPt.y < ptBR.y) {
                            float width = (float)(ptBR.x - ptTL.x);
                            float height = (float)(ptBR.y - ptTL.y);
                            if (width > 0.0f && height > 0.0f) {
                                MapRenderState::g_lastScreenNormX = (float)(curPt.x - ptTL.x) / width;
                                MapRenderState::g_lastScreenNormY = (float)(curPt.y - ptTL.y) / height;
                                MapRenderState::g_hasSavedScreenPos = true;
                            }
                        }
                    }
                }
            }

            if (uiActiveNow || isNativeScreen) {
                static LPCTSTR s_lastAppliedWin32Cursor = nullptr;
                CURSORINFO curInfo = { sizeof(CURSORINFO) };
                if (GetCursorInfo(&curInfo)) {
                    bool cursorHidden = !(curInfo.flags & CURSOR_SHOWING);
                    if (cursorHidden) {
                        SafeShowHardwareCursor();
                        SafeReleaseClientMouse();
                        s_lastAppliedWin32Cursor = nullptr;
                    }
                    LPCTSTR desiredCursor = IDC_ARROW;
                    if (uiActiveNow) {
                        ImGuiMouseCursor cursor = ImGui::GetCurrentContext() ? ImGui::GetMouseCursor() : ImGuiMouseCursor_Arrow;
                        switch (cursor) {
                            case ImGuiMouseCursor_Arrow:        desiredCursor = IDC_ARROW; break;
                            case ImGuiMouseCursor_TextInput:    desiredCursor = IDC_IBEAM; break;
                            case ImGuiMouseCursor_ResizeAll:    desiredCursor = IDC_SIZEALL; break;
                            case ImGuiMouseCursor_ResizeEW:     desiredCursor = IDC_SIZEWE; break;
                            case ImGuiMouseCursor_ResizeNS:     desiredCursor = IDC_SIZENS; break;
                            case ImGuiMouseCursor_ResizeNESW:   desiredCursor = IDC_SIZENESW; break;
                            case ImGuiMouseCursor_ResizeNWSE:   desiredCursor = IDC_SIZENWSE; break;
                            case ImGuiMouseCursor_Hand:         desiredCursor = IDC_HAND; break;
                            case ImGuiMouseCursor_NotAllowed:   desiredCursor = IDC_NO; break;
                            default:                            desiredCursor = IDC_ARROW; break;
                        }
                    }
                    if (cursorHidden || desiredCursor != s_lastAppliedWin32Cursor) {
                        SafeSetCursorInternal(LoadCursor(NULL, desiredCursor));
                        s_lastAppliedWin32Cursor = desiredCursor;
                    }
                }
            }
            s_lastAnyScreenActive = anyScreenActive;
            return;
        }

        // 6. 界面关闭瞬间采样最后光标位置：
        if (s_lastAnyScreenActive && !anyScreenActive && !MapRenderState::showBigMap) {
            POINT curPt;
            if (GetCursorPos(&curPt)) {
                RECT rcClient;
                if (GetClientRect(hwnd, &rcClient) && (rcClient.right > rcClient.left) && (rcClient.bottom > rcClient.top)) {
                    POINT ptTL = { rcClient.left, rcClient.top };
                    POINT ptBR = { rcClient.right, rcClient.bottom };
                    ClientToScreen(hwnd, &ptTL);
                    ClientToScreen(hwnd, &ptBR);
                    if (curPt.x >= ptTL.x && curPt.x < ptBR.x && curPt.y >= ptTL.y && curPt.y < ptBR.y) {
                        float width = (float)(ptBR.x - ptTL.x);
                        float height = (float)(ptBR.y - ptTL.y);
                        if (width > 0.0f && height > 0.0f) {
                            MapRenderState::g_lastScreenNormX = (float)(curPt.x - ptTL.x) / width;
                            MapRenderState::g_lastScreenNormY = (float)(curPt.y - ptTL.y) / height;
                            MapRenderState::g_hasSavedScreenPos = true;
                        }
                    }
                }
            }
        }

        // 7. 纯第一人称准心游玩画面（无模组界面、无原生菜单、非打字、处于活跃世界前台）：
        // 游戏窗口化全屏或窗口模式下，将系统硬件光标严格锁定在游戏画面中央的微小安全矩形内 (8x8 像素)。
        // 彻底杜绝光标在后台漂移至窗口右上角触发最小化/最大化/关闭按钮，或漂移至屏幕底部触发任务栏误触！
        // 游戏底层使用 RawInput (WM_INPUT) 读取鼠标相对位移，中央微矩形锁定完全不影响 360 度视角自由旋转。
        RECT rcClient;
        if (GetClientRect(hwnd, &rcClient) && (rcClient.right > rcClient.left) && (rcClient.bottom > rcClient.top)) {
            POINT ptTL = { rcClient.left, rcClient.top };
            POINT ptBR = { rcClient.right, rcClient.bottom };
            ClientToScreen(hwnd, &ptTL);
            ClientToScreen(hwnd, &ptBR);

            int cx = (ptTL.x + ptBR.x) / 2;
            int cy = (ptTL.y + ptBR.y) / 2;
            RECT targetClip = { cx - 4, cy - 4, cx + 4, cy + 4 };

            RECT curClip = {};
            bool needClip = !g_hasClippedCursor.load() ||
                            !GetClipCursor(&curClip) ||
                            (curClip.left != targetClip.left || curClip.top != targetClip.top ||
                             curClip.right != targetClip.right || curClip.bottom != targetClip.bottom);

            if (needClip) {
                SafeSetCursorPosInternal(cx, cy);
                SafeClipCursorInternal(&targetClip);
                s_lastClipRect = targetClip;
            }
        }

        // 严禁鼠标指针与十字准星同时出现！
        // 若检测到硬件光标仍异常残留显示在画面上，立即将其隐藏并确保游戏捕获鼠标
        CURSORINFO curInfo = { sizeof(CURSORINFO) };
        if (GetCursorInfo(&curInfo) && (curInfo.flags & CURSOR_SHOWING)) {
            SafeHideHardwareCursor();
            SafeGrabClientMouse();
        }

        s_lastAnyScreenActive = anyScreenActive;
    }

    inline bool IsClientScreenBlockingRender(ClientInstance* ci, bool isUIActive) {
        __try {
            if (!ci) return false;
            if (ci->isShowingLoadingScreen() ||
                ci->isShowingProgressScreen() ||
                ci->isShowingWorldProgressScreen() ||
                ci->isShowingDeathScreen() ||
                (ci->isShowingPauseScreen() && !isUIActive)) {
                return true;
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return true;
        }
        return false;
    }

    #include "UnifiedSettingsUI.h"

    inline void RenderImGui(IDXGISwapChain* pSwapChain) {
        struct RenderingGuard {
            std::atomic<bool>& flag;
            bool active;
            RenderingGuard(std::atomic<bool>& f) : flag(f), active(!f.exchange(true)) {}
            ~RenderingGuard() {
                if (active) flag.store(false);
            }
            explicit operator bool() const { return active; }
        };

        // 使用命名空间级标志，shutdown() 可据此精确等待在飞帧结束
        RenderingGuard guard(g_renderingFrame);
        if (!guard) return;

        // [关闭期安全] 退出阶段不再进入渲染路径，Present 直接 pass-through 原函数。
        if (MapRenderState::g_isShuttingDown.load()) {
            ClipCursor(NULL);
            return;
        }
        if (g_isResizingSwapChain.load(std::memory_order_acquire)) {
            return;
        }

        // [光标生命周期与裁剪守护] 每帧最优先更新光标状态机：
        // 确保原生暂停、死亡界面、世界加载、背包容器、模组 UI 及窗口失焦时，
        // 光标无论如何都会被彻底解除裁剪并恢复自由移动，杜绝任何情况下光标被锁死在屏幕中央的问题。
        UpdateCursorState();

        if (IsClientScreenBlockingRender(g_clientInstance, MapRenderState::IsUIActive())) {
            return;
        }

        if (g_imguiInitialized && g_pTargetSwapChain && pSwapChain != g_pTargetSwapChain) {
            DXGI_SWAP_CHAIN_DESC scDesc = {};
            if (FAILED(pSwapChain->GetDesc(&scDesc)) || scDesc.OutputWindow != g_hWnd) {
                return;
            }
            if (g_d3d11On12Device && g_pBoundD3D12Device) {
                ID3D12Device* curD12 = nullptr;
                bool sameDev = SUCCEEDED(pSwapChain->GetDevice(__uuidof(ID3D12Device), (void**)&curD12)) && curD12 == g_pBoundD3D12Device;
                if (curD12) curD12->Release();
                if (!sameDev) return;
            }
            g_pTargetSwapChain = pSwapChain;
        }

        static int s_initFailCount = 0;
        static int s_initCooldown = 0;
        if (!g_imguiInitialized) {
            if (s_initFailCount >= 10) return;
            if (s_initCooldown > 0) {
                --s_initCooldown;
                return;
            }

            DXGI_SWAP_CHAIN_DESC sd = {};
            if (FAILED(pSwapChain->GetDesc(&sd)) || !sd.OutputWindow || !IsWindow(sd.OutputWindow)) {
                return;
            }

            HRESULT hr11 = pSwapChain->GetDevice(__uuidof(ID3D11Device), (void**)&g_pd3dDevice);
            if (SUCCEEDED(hr11) && g_pd3dDevice) {
                g_pd3dDevice->GetImmediateContext(&g_pd3dDeviceContext);
            } else {
                ID3D12Device* pD3D12Device = nullptr;
                if (SUCCEEDED(pSwapChain->GetDevice(__uuidof(ID3D12Device), (void**)&pD3D12Device)) && pD3D12Device) {
                    ID3D12CommandQueue* pGameQueue = ResolveSwapChainCommandQueue(pSwapChain, pD3D12Device);
                    if (!pGameQueue) {
                        pD3D12Device->Release();
                        return;
                    }
                    HRESULT hr11on12 = D3D11On12CreateDevice(
                        pD3D12Device,
                        D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                        nullptr,
                        0,
                        reinterpret_cast<IUnknown**>(&pGameQueue),
                        1,
                        0,
                        &g_pd3dDevice,
                        &g_pd3dDeviceContext,
                        nullptr
                    );
                    if (SUCCEEDED(hr11on12) && g_pd3dDevice && g_pd3dDeviceContext) {
                        if (SUCCEEDED(g_pd3dDevice->QueryInterface(__uuidof(ID3D11On12Device), (void**)&g_d3d11On12Device)) && g_d3d11On12Device) {
                            ID3D12CommandQueue* expected = nullptr;
                            if (!g_pGameCommandQueue.compare_exchange_strong(
                                    expected, pGameQueue, std::memory_order_release, std::memory_order_relaxed)) {
                                pGameQueue->Release();
                            }
                            g_pBoundD3D12Device = pD3D12Device;
                            g_pBoundD3D12Device->AddRef();
                        } else {
                            if (g_pd3dDeviceContext) { g_pd3dDeviceContext->Release(); g_pd3dDeviceContext = nullptr; }
                            if (g_pd3dDevice) { g_pd3dDevice->Release(); g_pd3dDevice = nullptr; }
                            pGameQueue->Release();
                            ++s_initFailCount;
                            s_initCooldown = 30;
                        }
                    } else {
                        if (g_pd3dDeviceContext) { g_pd3dDeviceContext->Release(); g_pd3dDeviceContext = nullptr; }
                        if (g_pd3dDevice) { g_pd3dDevice->Release(); g_pd3dDevice = nullptr; }
                        pGameQueue->Release();
                        ++s_initFailCount;
                        s_initCooldown = 30;
                    }
                    pD3D12Device->Release();
                }
            }

            if (g_pd3dDevice && g_pd3dDeviceContext) {
                g_pTargetSwapChain = pSwapChain;
                g_hWnd = sd.OutputWindow;
                if (!g_hWnd) g_hWnd = FindWindowW(L"Minecraft", NULL);
                InputIMEHelper::SetGameHwnd(g_hWnd);

                oWndProc = (WNDPROC)SetWindowLongPtr(g_hWnd, GWLP_WNDPROC, (LONG_PTR)WndProcHook);
                ImGui::CreateContext();
                ImGuiIO& io = ImGui::GetIO();

                InitImGuiFonts(io);
                ImGui_ImplWin32_Init(g_hWnd);
                ImGui_ImplDX11_Init(g_pd3dDevice, g_pd3dDeviceContext);

                g_baseImGuiStyle = ImGui::GetStyle();
                g_baseStyleSaved = true;
                g_lastAppliedUIScale = -1.0f;

                InitMapTexture();
                g_imguiInitialized = true;
            }
        }

        if (g_imguiInitialized && g_hasPlayer) {
            // [性能·核心优化] 无 UI 时跳过整个 ImGui + D3D11On12 渲染管线
            // 原实现每帧无条件执行 ImGui NewFrame/Render + D3D11On12 Acquire/Release/Flush，
            // 即使小地图关闭、大地图未开、无任何面板可见。现改为仅在有 UI 需要渲染时才执行，
            // 无 UI 时仅调用 UpdateSmoothCamera (已改为不依赖 ImGui)，使模组开销趋近于零。

            UpdateSmoothCamera();

            bool isTeleportUI = (MapRenderState::teleportState.load() == (int)MapRenderState::TeleportState::Loading ||
                                 MapRenderState::teleportState.load() == (int)MapRenderState::TeleportState::Validating ||
                                 MapRenderState::teleportState.load() == (int)MapRenderState::TeleportState::Failed);
            bool has3DWaypoints = MapRenderState::show3DWaypoints && (WaypointManager::GetWaypointCount() > 0 || (MapRenderState::show3DDeathpoints && DeathPointManager::GetDeathPointCount() > 0));
            bool isChatScreenNow = (g_clientInstance && g_clientInstance->getScreenName().find("chat") != std::string::npos);
            bool needsRender = MapRenderState::showMiniMap || MapRenderState::IsUIActive() || isTeleportUI || has3DWaypoints || isChatScreenNow;
            if (!needsRender) { return; }

            auto renderImGuiFrame = [&](ID3D11RenderTargetView* rtv) {
                ImGuiIO& io = ImGui::GetIO();
                // 字体模式 / 强制 Unicode / 语言动态热切换 (在 NewFrame 之前重建字库与 DX11 字体纹理)
                if (g_appliedUiFontMode != std::clamp(MapRenderState::uiFontMode, 0, 1) ||
                    g_appliedForceUnicodeFont != MapRenderState::forceUnicodeFont ||
                    g_appliedUiLang != LanguageManager::g_currentLanguage) {
                    InitImGuiFonts(io);
                    ImGui_ImplDX11_InvalidateDeviceObjects();
                }
                if (MapRenderState::globalUIScale < 0.50f) {
                    MapRenderState::globalUIScale = (MapRenderState::globalUIScale <= 0.0f) ? MapRenderState::GetOptimalUIScale(io.DisplaySize.y) : 0.50f;
                }
                if (MapRenderState::globalUIScale > 2.50f) {
                    MapRenderState::globalUIScale = 2.50f;
                }
                float curScale = MapRenderState::globalUIScale;
                if (curScale < 0.50f) curScale = 1.0f;
                if (!g_baseStyleSaved) {
                    g_baseImGuiStyle = ImGui::GetStyle();
                    g_baseStyleSaved = true;
                }

                if (std::abs(curScale - g_lastAppliedUIScale) > 0.001f) {
                    g_lastAppliedUIScale = curScale;
                    io.FontGlobalScale = curScale;
                    ImGui::GetStyle() = g_baseImGuiStyle;
                    ImGui::GetStyle().ScaleAllSizes(curScale);
                    // 【修复鼠标指针消失】ImGui 的 ScaleAllSizes 内部使用 ImTrunc/ImFloor 对 MouseCursorScale 截断取整，
                    // 导致当 curScale < 1.0f 时，1.0f * curScale 截断后变为 0.0f，使软件光标尺寸缩放为 0x0 像素而完全消失！
                    // 此处确保 MouseCursorScale 始终维持不低于 1.0f 的正常标准尺寸，UI 放大时随 UI 等比放大
                    ImGui::GetStyle().MouseCursorScale = std::max(curScale, 1.0f);
                }
                // 每帧保底校验：确保软件光标缩放比例绝不低于 1.0f
                if (ImGui::GetStyle().MouseCursorScale < 1.0f) {
                    ImGui::GetStyle().MouseCursorScale = std::max(curScale, 1.0f);
                }

                g_pd3dDeviceContext->OMSetRenderTargets(1, &rtv, NULL);
                if (!MapRenderState::IsUIActive()) {
                    io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
                } else {
                    io.ConfigFlags &= ~ImGuiConfigFlags_NoMouseCursorChange;
                }
                ImGui_ImplDX11_NewFrame(); ImGui_ImplWin32_NewFrame(); ImGui::NewFrame();

                bool isTextInputActive = NativeIME::isTyping.load() || (ImGui::GetCurrentContext() && ImGui::GetIO().WantTextInput);
                const auto& holdHk = MapRenderState::g_hotkeys.holdEntities;
                if (ShouldUseLegacyHotkey(HotkeyAction::HoldEntities)) {
                    if (!isTextInputActive && !holdHk.IsEmpty() && MapRenderState::g_listeningHotkey == nullptr) {
                        bool keyState = (ReadPhysicalKeyState(holdHk.key) & 0x8000) != 0;
                        if (keyState) {
                            bool ctrlDown = ((ReadPhysicalKeyState(VK_CONTROL) & 0x8000) != 0) || ((ReadPhysicalKeyState(VK_LCONTROL) & 0x8000) != 0) || ((ReadPhysicalKeyState(VK_RCONTROL) & 0x8000) != 0) || (ImGui::GetCurrentContext() && ImGui::GetIO().KeyCtrl);
                            bool shiftDown = ((ReadPhysicalKeyState(VK_SHIFT) & 0x8000) != 0) || ((ReadPhysicalKeyState(VK_LSHIFT) & 0x8000) != 0) || ((ReadPhysicalKeyState(VK_RSHIFT) & 0x8000) != 0) || (ImGui::GetCurrentContext() && ImGui::GetIO().KeyShift);
                            bool altDown = ((ReadPhysicalKeyState(VK_MENU) & 0x8000) != 0) || ((ReadPhysicalKeyState(VK_LMENU) & 0x8000) != 0) || ((ReadPhysicalKeyState(VK_RMENU) & 0x8000) != 0) || (ImGui::GetCurrentContext() && ImGui::GetIO().KeyAlt);
                            bool ctrlOk  = ((holdHk.modifiers & MapRenderState::Hotkey::HK_MOD_CTRL) != 0) == ctrlDown;
                            bool shiftOk = ((holdHk.modifiers & MapRenderState::Hotkey::HK_MOD_SHIFT) != 0) == shiftDown;
                            bool altOk   = ((holdHk.modifiers & MapRenderState::Hotkey::HK_MOD_ALT) != 0) == altDown;
                            g_tabHeld = (ctrlOk && shiftOk && altOk);
                        } else {
                            g_tabHeld = false;
                        }
                    } else {
                        g_tabHeld = false;
                    }
                } else if (isTextInputActive) {
                    // 原生键位模式下由 KeyHandle 的 up 回调复位；打字态额外兜底，避免状态卡住。
                    g_tabHeld = false;
                }

                const auto& enlargeHk = MapRenderState::g_hotkeys.enlargeMinimap;
                if (ShouldUseLegacyHotkey(HotkeyAction::EnlargeMinimap)) {
                    if (!isTextInputActive && !enlargeHk.IsEmpty() && MapRenderState::g_listeningHotkey == nullptr && !MapRenderState::enlargeMinimapToggle) {
                        bool keyState = (ReadPhysicalKeyState(enlargeHk.key) & 0x8000) != 0;
                        if (keyState) {
                            bool ctrlDown = ((ReadPhysicalKeyState(VK_CONTROL) & 0x8000) != 0) || ((ReadPhysicalKeyState(VK_LCONTROL) & 0x8000) != 0) || ((ReadPhysicalKeyState(VK_RCONTROL) & 0x8000) != 0) || (ImGui::GetCurrentContext() && ImGui::GetIO().KeyCtrl);
                            bool shiftDown = ((ReadPhysicalKeyState(VK_SHIFT) & 0x8000) != 0) || ((ReadPhysicalKeyState(VK_LSHIFT) & 0x8000) != 0) || ((ReadPhysicalKeyState(VK_RSHIFT) & 0x8000) != 0) || (ImGui::GetCurrentContext() && ImGui::GetIO().KeyShift);
                            bool altDown = ((ReadPhysicalKeyState(VK_MENU) & 0x8000) != 0) || ((ReadPhysicalKeyState(VK_LMENU) & 0x8000) != 0) || ((ReadPhysicalKeyState(VK_RMENU) & 0x8000) != 0) || (ImGui::GetCurrentContext() && ImGui::GetIO().KeyAlt);
                            bool ctrlOk  = ((enlargeHk.modifiers & MapRenderState::Hotkey::HK_MOD_CTRL) != 0) == ctrlDown;
                            bool shiftOk = ((enlargeHk.modifiers & MapRenderState::Hotkey::HK_MOD_SHIFT) != 0) == shiftDown;
                            bool altOk   = ((enlargeHk.modifiers & MapRenderState::Hotkey::HK_MOD_ALT) != 0) == altDown;
                            MapRenderState::g_enlargeHeld.store(ctrlOk && shiftOk && altOk);
                        } else {
                            MapRenderState::g_enlargeHeld.store(false);
                        }
                    } else {
                        if (!MapRenderState::enlargeMinimapToggle) {
                            MapRenderState::g_enlargeHeld.store(false);
                        }
                    }
                } else if (isTextInputActive && !MapRenderState::enlargeMinimapToggle) {
                    MapRenderState::g_enlargeHeld.store(false);
                }

                // 【硬件光标革新】完全禁用 ImGui 软件绘制光标，全面回归操作系统原生硬件光标驱动。
                // 彻底摆脱应用程序渲染帧率对光标平滑度的限制，硬件光标直接由系统硬件层高刷呈现，绝不丢帧跳跃。
                ImGui::GetIO().MouseDrawCursor = false;

                if (MapRenderState::g_waypointRestoreRequested.exchange(false)) {
                    WaypointManager::RestoreLastDeletedWaypoint();
                }

                // 【游戏内 3D 航点与贯天信标光柱渲染】
                if (!MapRenderState::showBigMap && MapRenderState::show3DWaypoints) {
                    Render3DWaypoints(ImGui::GetBackgroundDrawList());
                UpdateChatWaypointsAndRenderBar(curScale);
                }

                static bool s_wasBigMapActive = false;
                if (MapRenderState::showBigMap) {
                    if (!s_wasBigMapActive) {
                        MapRenderState::g_bigMapOpenTime = std::chrono::steady_clock::now();
                        if (MapRenderState::bigMapViewDimensionId < 0) {
                            MapRenderState::bigMapOverworldCave = (MapRenderState::currentDimensionId == 0 && MapRenderState::g_caveModeActive);
                        }

                        // [光标静止保障] 切回大地图时，将光标精准恢复到关闭前所在的位置，避免由于移动视角导致光标移位
                        HWND hwnd = g_hWnd ? g_hWnd : FindWindowW(L"Minecraft", NULL);
                        if (!hwnd) hwnd = GetForegroundWindow();
                        if (hwnd) {
                            ClipCursor(NULL);
                            RECT rcClient;
                            GetClientRect(hwnd, &rcClient);
                            POINT ptTopLeft = { rcClient.left, rcClient.top };
                            POINT ptBottomRight = { rcClient.right, rcClient.bottom };
                            ClientToScreen(hwnd, &ptTopLeft);
                            ClientToScreen(hwnd, &ptBottomRight);

                            int targetX = (ptTopLeft.x + ptBottomRight.x) / 2;
                            int targetY = (ptTopLeft.y + ptBottomRight.y) / 2;

                            if (MapRenderState::g_hasSavedBigMapCursor) {
                                auto saved = MapRenderState::g_lastBigMapCursorPos;
                                if (saved.x >= ptTopLeft.x && saved.x < ptBottomRight.x &&
                                    saved.y >= ptTopLeft.y && saved.y < ptBottomRight.y) {
                                    targetX = (int)saved.x;
                                    targetY = (int)saved.y;
                                }
                            }

                            SafeSetCursorPosInternal(targetX, targetY);
                            if (ImGui::GetCurrentContext()) {
                                POINT ptClient = { targetX, targetY };
                                ScreenToClient(hwnd, &ptClient);
                                ImGui::GetIO().MousePos = ImVec2((float)ptClient.x, (float)ptClient.y);
                            }
                        }
                    }
                    s_wasBigMapActive = true;
                    RenderImGuiBigMap();

                    // 大地图渲染期间：每一帧实时记忆当前光标坐标
                    if (ImGui::GetCurrentContext()) {
                        ImVec2 mp = ImGui::GetIO().MousePos;
                        HWND hwnd = g_hWnd ? g_hWnd : FindWindowW(L"Minecraft", NULL);
                        if (!hwnd) hwnd = GetForegroundWindow();
                        if (hwnd && mp.x >= 0 && mp.y >= 0 && mp.x <= ImGui::GetIO().DisplaySize.x && mp.y <= ImGui::GetIO().DisplaySize.y) {
                            POINT pt = { (LONG)mp.x, (LONG)mp.y };
                            ClientToScreen(hwnd, &pt);
                            MapRenderState::g_lastBigMapCursorPos.x = pt.x;
                            MapRenderState::g_lastBigMapCursorPos.y = pt.y;
                            MapRenderState::g_hasSavedBigMapCursor = true;
                        }
                    }
                } else {
                    if (s_wasBigMapActive) {
                        s_wasBigMapActive = false;
                        // 大地图关闭瞬间：记录最后光标位置
                        POINT curPt;
                        if (GetCursorPos(&curPt)) {
                            HWND hwnd = g_hWnd ? g_hWnd : FindWindowW(L"Minecraft", NULL);
                            if (!hwnd) hwnd = GetForegroundWindow();
                            if (hwnd) {
                                RECT rcClient;
                                GetClientRect(hwnd, &rcClient);
                                POINT ptTopLeft = { rcClient.left, rcClient.top };
                                POINT ptBottomRight = { rcClient.right, rcClient.bottom };
                                ClientToScreen(hwnd, &ptTopLeft);
                                ClientToScreen(hwnd, &ptBottomRight);
                                if (curPt.x >= ptTopLeft.x && curPt.x < ptBottomRight.x &&
                                    curPt.y >= ptTopLeft.y && curPt.y < ptBottomRight.y) {
                                    MapRenderState::g_lastBigMapCursorPos.x = curPt.x;
                                    MapRenderState::g_lastBigMapCursorPos.y = curPt.y;
                                    MapRenderState::g_hasSavedBigMapCursor = true;
                                }
                            }
                        }
                        // 大地图关闭：保存关闭前所在维度的视角中心与缩放
                        int closingDim = MapRenderState::GetEffectiveViewDimensionId();
                        MapRenderState::SaveDimCamera(closingDim, g_smoothPX, g_smoothPZ);
                        if (MapRenderState::persistBigMapDimension) {
                            MapRenderState::lastViewedDimensionId = closingDim;
                        }
                        MapRenderState::bigMapOverworldCave = false;
                        MapRenderState::bigMapHideUI = false;

                        // 大地图关闭：若曾切换到其他维度浏览，立即切回玩家物理所在维度
                        // 注意：若正在进行跨维度传送，不要切回原物理维度，让传送流程接管维度切换
                        if (MapRenderState::triggerTeleport.load() && MapRenderState::tpTargetDim >= 0 && MapRenderState::tpTargetDim != MapRenderState::currentDimensionId) {
                            // 跨维度传送进行中，跳过强制切回
                        } else if (MapCacheManager::GetLoadedDimensionId() != MapRenderState::currentDimensionId && !MapRenderState::currentWorldId.empty()) {
                            MapCacheManager::SwitchWorld(MapRenderState::currentWorldId, MapRenderState::currentDimensionId);
                            MapRenderState::clearGPUCache.store(true);
                            MapRenderState::forceRescan.store(true);
                        }

                        // 大地图关闭：若曾切换到其他地图实例浏览，切回玩家当前活动地图
                        if (MapCacheManager::GetCurrentLoadedMapId() != MultiworldManager::GetActiveMapId()) {
                            MapCacheManager::SwitchMap(MultiworldManager::GetActiveMapId());
                            WaypointManager::SwitchMap(MultiworldManager::GetActiveMapId());
                            MultiworldManager::SetViewedMapId(MultiworldManager::GetActiveMapId());
                            MapRenderState::forceRescan.store(true);
                        }

                        MapRenderState::bigMapViewDimensionId = -999;
                        s_gotoTargetActive = false;
                        s_gotoTargetTimer = 0.0f;
                    } else {
                        // 坚实兜底防护：全屏大地图未激活时，确保缓存加载维度与玩家物理所在维度严格同步一致
                        if (!MapRenderState::triggerTeleport.load() && 
                            MapCacheManager::GetLoadedDimensionId() != MapRenderState::currentDimensionId && 
                            !MapRenderState::currentWorldId.empty() && 
                            MapRenderState::currentDimensionId >= 0 && MapRenderState::currentDimensionId <= 2) {
                            MapCacheManager::SwitchWorld(MapRenderState::currentWorldId, MapRenderState::currentDimensionId);
                            MapRenderState::clearGPUCache.store(true);
                            MapRenderState::forceRescan.store(true);
                            MapRenderState::bigMapViewDimensionId = -999;
                            MapRenderState::bigMapOverworldCave = false;
                        }
                        if (!MapRenderState::triggerTeleport.load() &&
                            MapCacheManager::GetCurrentLoadedMapId() != MultiworldManager::GetActiveMapId() &&
                            !MapRenderState::currentWorldId.empty()) {
                            MapCacheManager::SwitchMap(MultiworldManager::GetActiveMapId());
                            WaypointManager::SwitchMap(MultiworldManager::GetActiveMapId());
                            MultiworldManager::SetViewedMapId(MultiworldManager::GetActiveMapId());
                            MapRenderState::forceRescan.store(true);
                        }
                    }
                    RenderImGuiMiniMap();
                }

                if (MapRenderState::showWaypointUI) {
                    RenderImGuiWaypointUI();
                } else {
                    s_wasWaypointUIActive = false;
                }

                if (MapRenderState::showDeathPointUI) {
                    RenderImGuiDeathPointUI();
                }

                // 无条件调用，内含状态检测，处理还原逻辑
                RenderMiniMapPosSettings();

                // [统一设置面板] Lamium 风格双栏设置面板 (替代原有分散的小地图/大地图/快捷键/洞穴/无规则设置窗口)
                UnifiedSettingsUI::RenderUnifiedSettingsPanel();

                // [PNG导出] World Map PNG Export 全屏界面
                RenderExportPNGScreen();

                // [多世界/地图实例管理] 模态面板
                RenderMapSelectionModal();
                RenderNewMapModal();
                RenderRenameMapModal();
                RenderConnectMapModal();
                RenderTeleportNotConnectedWarning();

                // [传送安全增强] 地形加载遮罩层 (在所有 UI 之上，模态拦截输入)
                RenderTeleportLoadingOverlay();

                // [P3] 路径点集合切换 Toast 悬浮通知
                RenderWaypointSetToast();
                RenderMinimapToast();

                InputIMEHelper::OnFrame();

                // 全局 UI 按键点击音效检测：覆盖所有按钮、开关、复选框、下拉项、侧边栏与可点击行
                if (ImGuiContext* g = ImGui::GetCurrentContext()) {
                    static ImGuiID s_prevActiveId = 0;
                    static double s_lastClickSoundTime = -10.0;
                    ImGuiID curActive = g->ActiveId;
                    bool isWindowMove = (g->MovingWindow != nullptr) ||
                                        (curActive != 0 && g->ActiveIdSource == ImGuiInputSource_Mouse &&
                                         g->ActiveIdWindow != nullptr && curActive == g->ActiveIdWindow->MoveId);
                    if (curActive != 0 && curActive != s_prevActiveId && !isWindowMove &&
                        !g_suppressClickSoundThisFrame &&
                        io.MouseClicked[ImGuiMouseButton_Left]) {
                        double now = ImGui::GetTime();
                        if (now - s_lastClickSoundTime > 0.04) {
                            PlayVanillaClickSound();
                            s_lastClickSoundTime = now;
                        }
                    }
                    g_suppressClickSoundThisFrame = false;
                    s_prevActiveId = curActive;
                }

                ImGui::Render();
                ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

                ID3D11RenderTargetView* nullRTV = nullptr;
                g_pd3dDeviceContext->OMSetRenderTargets(1, &nullRTV, NULL);
                // [性能] RTV 由调用方管理生命周期 (D3D11On12 路径缓存复用, D3D11 路径调用后释放)
            };

            if (g_d3d11On12Device) {
                // [全屏切换修复] 回退为每帧即时模式，对齐 0.3.4 不崩溃版本。
                // 原先跨帧缓存的 D3D11On12 包装资源 + RTV (g_cachedWrappedBuffers) 在全屏/窗口
                // 切换 (F11) 时交换链状态变化，缓存资源指向失效的 back buffer，复用写越界触发
                // 游戏栈溢出保护 (0xC0000409 fastfail)。每帧即时 GetBuffer + CreateWrappedResource
                // + CreateRenderTargetView + Release 虽略有开销，但始终绑定当前有效缓冲。
                UINT bufferIndex = 0;
                IDXGISwapChain3* pSwapChain3 = nullptr;
                if (SUCCEEDED(pSwapChain->QueryInterface(__uuidof(IDXGISwapChain3), (void**)&pSwapChain3))) {
                    bufferIndex = pSwapChain3->GetCurrentBackBufferIndex();
                    pSwapChain3->Release();
                }

                ID3D12Resource* d3d12BackBuffer = nullptr;
                if (SUCCEEDED(pSwapChain->GetBuffer(bufferIndex, __uuidof(ID3D12Resource), (void**)&d3d12BackBuffer))) {
                    ID3D11Resource* wrappedBackBuffer = nullptr;
                    D3D11_RESOURCE_FLAGS d3d11Flags = {D3D11_BIND_RENDER_TARGET};

                    if (SUCCEEDED(g_d3d11On12Device->CreateWrappedResource(
                        d3d12BackBuffer, &d3d11Flags, D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_PRESENT, __uuidof(ID3D11Resource), (void**)&wrappedBackBuffer)) && wrappedBackBuffer)
                    {
                        ID3D11RenderTargetView* rtv = nullptr;
                        if (SUCCEEDED(g_pd3dDevice->CreateRenderTargetView(wrappedBackBuffer, NULL, &rtv)) && rtv) {
                            g_d3d11On12Device->AcquireWrappedResources(&wrappedBackBuffer, 1);

                            try {
                                renderImGuiFrame(rtv);
                            } catch (...) {}

                            g_d3d11On12Device->ReleaseWrappedResources(&wrappedBackBuffer, 1);
                            // Flush 确保 D3D11 命令与 D3D12 barrier 在释放包装资源及 Present 之前提交。
                            g_pd3dDeviceContext->Flush();
                            rtv->Release();
                        }
                        wrappedBackBuffer->Release();
                    }
                    d3d12BackBuffer->Release();
                }
            } else {
                ID3D11Texture2D* pBackBuffer = nullptr;
                if (SUCCEEDED(pSwapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&pBackBuffer))) {
                    ID3D11RenderTargetView* rtv = nullptr;
                    g_pd3dDevice->CreateRenderTargetView(pBackBuffer, NULL, &rtv);
                    pBackBuffer->Release();
                    if (rtv) {
                        try {
                            renderImGuiFrame(rtv);
                        } catch (...) {}
                        rtv->Release();
                    }
                }
            }
        }
    }

    inline HRESULT __stdcall hkPresent(IDXGISwapChain* pSwapChain, UINT SyncInterval, UINT Flags) {
        if (MapRenderState::g_isShuttingDown.load() || (Flags & DXGI_PRESENT_TEST)) {
            return g_hookPresent.call<HRESULT>(pSwapChain, SyncInterval, Flags);
        }
        try {
            RenderImGui(pSwapChain);
        } catch (...) {}
        return g_hookPresent.call<HRESULT>(pSwapChain, SyncInterval, Flags);
    }

    inline HRESULT __stdcall hkPresent1(IDXGISwapChain1* pSwapChain, UINT SyncInterval, UINT Flags, const DXGI_PRESENT_PARAMETERS* pParams) {
        if (MapRenderState::g_isShuttingDown.load() || (Flags & DXGI_PRESENT_TEST)) {
            return g_hookPresent1.call<HRESULT>(pSwapChain, SyncInterval, Flags, pParams);
        }
        try {
            RenderImGui(pSwapChain);
        } catch (...) {}
        return g_hookPresent1.call<HRESULT>(pSwapChain, SyncInterval, Flags, pParams);
    }

    inline bool init() {
        static std::mutex s_initMutex;
        static std::atomic<bool> s_initialized{false};
        if (s_initialized.load()) return true;

        std::lock_guard<std::mutex> lock(s_initMutex);
        if (s_initialized.load()) return true;

        // [关键隔离修复] 必须使用完全独立的隐藏虚拟窗口创建虚拟交换链，
        // 绝不可调用 FindWindow 或 GetForegroundWindow 占用游戏实际主窗口，
        // 否则创建/销毁 D3D11 交换链会损坏游戏原有的 D3D12 DXGI 窗口关联导致白屏死锁。
        WNDCLASSEXW wc = {sizeof(WNDCLASSEXW), CS_CLASSDC, DefWindowProcW, 0L, 0L, GetModuleHandleW(NULL), NULL, NULL, NULL, NULL, L"ChiyanDummyClass", NULL};
        RegisterClassExW(&wc);
        HWND dummyHwnd = CreateWindowExW(0, wc.lpszClassName, L"ChiyanDummy", WS_OVERLAPPEDWINDOW, 0, 0, 100, 100, NULL, NULL, wc.hInstance, NULL);
        if (!dummyHwnd) return false;
        
        D3D_FEATURE_LEVEL featureLevel = D3D_FEATURE_LEVEL_11_0;
        DXGI_SWAP_CHAIN_DESC sd = {};
        sd.BufferCount = 1;
        sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        sd.OutputWindow = dummyHwnd;
        sd.SampleDesc.Count = 1;
        sd.Windowed = TRUE;
        sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

        ID3D11Device* dummyDevice = nullptr;
        IDXGISwapChain* dummySwapChain = nullptr;
        ID3D11DeviceContext* dummyContext = nullptr;

        MH_STATUS status = MH_Initialize();
        if (status != MH_OK && status != MH_ERROR_ALREADY_INITIALIZED) {
            DestroyWindow(dummyHwnd);
            UnregisterClassW(wc.lpszClassName, wc.hInstance);
            return false;
        }

        bool d3d11Success = false;
        if (SUCCEEDED(D3D11CreateDeviceAndSwapChain(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, &featureLevel, 1, D3D11_SDK_VERSION, &sd, &dummySwapChain, &dummyDevice, NULL, &dummyContext))) {
            void** pVTable = *reinterpret_cast<void***>(dummySwapChain);
            
            // [安全协同修复] 使用 SafetyHook 挂钩 IDXGISwapChain 接口函数，
            // 彻底解决与 BetterRenderDragon (同样使用 SafetyHook) 发生机器码序言覆盖冲突导致白屏崩溃的问题
            g_hookPresent = safetyhook::create_inline(pVTable[8], (void*)&hkPresent);
            g_hookResizeBuffers = safetyhook::create_inline(pVTable[13], (void*)&hkResizeBuffers);

            IDXGISwapChain1* dummySwapChain1 = nullptr;
            if (SUCCEEDED(dummySwapChain->QueryInterface(__uuidof(IDXGISwapChain1), (void**)&dummySwapChain1))) {
                void** pVTable1 = *reinterpret_cast<void***>(dummySwapChain1);
                g_hookPresent1 = safetyhook::create_inline(pVTable1[22], (void*)&hkPresent1);
                dummySwapChain1->Release();
            }

            IDXGISwapChain3* dummySwapChain3 = nullptr;
            if (SUCCEEDED(dummySwapChain->QueryInterface(__uuidof(IDXGISwapChain3), (void**)&dummySwapChain3))) {
                void** pVTable3 = *reinterpret_cast<void***>(dummySwapChain3);
                g_hookResizeBuffers1 = safetyhook::create_inline(pVTable3[39], (void*)&hkResizeBuffers1);
                dummySwapChain3->Release();
            }

            // 挂钩 IDXGIFactory / IDXGIFactory2::CreateSwapChain* 以在交换链创建瞬间精确捕获其关联的 D3D12 CommandQueue
            IDXGIFactory2* dummyFactory2 = nullptr;
            if (SUCCEEDED(dummySwapChain->GetParent(__uuidof(IDXGIFactory2), (void**)&dummyFactory2)) && dummyFactory2) {
                void** pFactoryVTable = *reinterpret_cast<void***>(dummyFactory2);
                g_hookCreateSwapChain = safetyhook::create_inline(pFactoryVTable[10], (void*)&hkCreateSwapChain);
                g_hookCreateSwapChainForHwnd = safetyhook::create_inline(pFactoryVTable[15], (void*)&hkCreateSwapChainForHwnd);
                g_hookCreateSwapChainForCoreWindow = safetyhook::create_inline(pFactoryVTable[16], (void*)&hkCreateSwapChainForCoreWindow);
                dummyFactory2->Release();
            }

            // user32 键盘鼠标输入 API 仍由 MinHook 统一拦截
            HMODULE hUser32 = GetModuleHandleW(L"user32.dll");
            if (hUser32) {
                void* pGetRawInputData = (void*)GetProcAddress(hUser32, "GetRawInputData");
                if (pGetRawInputData && MH_CreateHook(pGetRawInputData, (LPVOID)hkGetRawInputData, (void**)&oGetRawInputData) == MH_OK) {
                    MH_QueueEnableHook(pGetRawInputData);
                }
                void* pGetRawInputBuffer = (void*)GetProcAddress(hUser32, "GetRawInputBuffer");
                if (pGetRawInputBuffer && MH_CreateHook(pGetRawInputBuffer, (LPVOID)hkGetRawInputBuffer, (void**)&oGetRawInputBuffer) == MH_OK) {
                    MH_QueueEnableHook(pGetRawInputBuffer);
                }
                void* pGetAsyncKeyState = (void*)GetProcAddress(hUser32, "GetAsyncKeyState");
                if (pGetAsyncKeyState && MH_CreateHook(pGetAsyncKeyState, (LPVOID)hkGetAsyncKeyState, (void**)&oGetAsyncKeyState) == MH_OK) {
                    MH_QueueEnableHook(pGetAsyncKeyState);
                }
                void* pGetKeyState = (void*)GetProcAddress(hUser32, "GetKeyState");
                if (pGetKeyState && MH_CreateHook(pGetKeyState, (LPVOID)hkGetKeyState, (void**)&oGetKeyState) == MH_OK) {
                    MH_QueueEnableHook(pGetKeyState);
                }
                void* pGetCursorPos = (void*)GetProcAddress(hUser32, "GetCursorPos");
                if (pGetCursorPos && MH_CreateHook(pGetCursorPos, (LPVOID)hkGetCursorPos, (void**)&oGetCursorPos) == MH_OK) {
                    MH_QueueEnableHook(pGetCursorPos);
                }
                void* pSetCursorPos = (void*)GetProcAddress(hUser32, "SetCursorPos");
                if (pSetCursorPos && MH_CreateHook(pSetCursorPos, (LPVOID)hkSetCursorPos, (void**)&oSetCursorPos) == MH_OK) {
                    MH_QueueEnableHook(pSetCursorPos);
                }
                void* pSetCursor = (void*)GetProcAddress(hUser32, "SetCursor");
                if (pSetCursor && MH_CreateHook(pSetCursor, (LPVOID)hkSetCursor, (void**)&oSetCursor) == MH_OK) {
                    MH_QueueEnableHook(pSetCursor);
                }
                void* pShowCursor = (void*)GetProcAddress(hUser32, "ShowCursor");
                if (pShowCursor && MH_CreateHook(pShowCursor, (LPVOID)hkShowCursor, (void**)&oShowCursor) == MH_OK) {
                    MH_QueueEnableHook(pShowCursor);
                }
                void* pClipCursor = (void*)GetProcAddress(hUser32, "ClipCursor");
                if (pClipCursor && MH_CreateHook(pClipCursor, (LPVOID)hkClipCursor, (void**)&oClipCursor) == MH_OK) {
                    MH_QueueEnableHook(pClipCursor);
                }
            }
            dummySwapChain->Release(); dummyDevice->Release(); dummyContext->Release();
            d3d11Success = true;
        }

        if (dummyHwnd) {
            DestroyWindow(dummyHwnd);
            UnregisterClassW(wc.lpszClassName, wc.hInstance);
            dummyHwnd = nullptr;
        }

        if (!d3d11Success) {
            return false;
        }

        ID3D12Device* pDummyD12Device = nullptr;
        if (SUCCEEDED(D3D12CreateDevice(nullptr, D3D_FEATURE_LEVEL_11_0, __uuidof(ID3D12Device), (void**)&pDummyD12Device))) {
            D3D12_COMMAND_QUEUE_DESC queueDesc = {};
            queueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
            ID3D12CommandQueue* pDummyQueue = nullptr;
            if (SUCCEEDED(pDummyD12Device->CreateCommandQueue(&queueDesc, __uuidof(ID3D12CommandQueue), (void**)&pDummyQueue))) {
                void** pVTable12 = *reinterpret_cast<void***>(pDummyQueue);
                // [安全协同修复] 使用 SafetyHook 挂钩 ExecuteCommandLists
                g_hookExecuteCommandLists = safetyhook::create_inline(pVTable12[10], (void*)&hkExecuteCommandLists);
                pDummyQueue->Release();
            }
            pDummyD12Device->Release();
        }

        // [性能关键修复] 一次性批量激活所有 MinHook 钩子 (仅执行单次全进程线程挂起与恢复)
        MH_ApplyQueued();

        s_initialized.store(true);
        return true;
    }
}
