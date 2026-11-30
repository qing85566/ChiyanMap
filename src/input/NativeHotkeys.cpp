#include "input/NativeHotkeys.h"

#include <Windows.h>
#include <atomic>
#include <iterator>
#include <mutex>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "input/ChiyanKeyRegistryInfo.h"
#include "ll/api/input/KeyRegistry.h"
#include "ll/api/mod/NativeMod.h"
#include "ll/api/service/TargetedBedrock.h"
#include "mc/client/game/ClientInstance.h"
#include "mc/client/input/KeyboardRemappingLayout.h"
#include "mc/client/input/Keymapping.h"
#include "mc/client/options/IOptionRegistry.h"

namespace ChiyanMap::Input {

std::vector<ChiyanRegisteredKey> gChiyanRegisteredKeys;

namespace {

std::atomic<bool>                    s_enabled{false};
std::atomic<bool>                    s_registered{false};
std::atomic<bool>                    s_active{false};
std::atomic<uint32_t>                s_managedMask{0};
std::atomic<HotkeyActionHandler>     s_handler{nullptr};

std::mutex                           s_stateMutex;
std::array<MapRenderState::Hotkey, kHotkeyActionCount> s_snapshot{};
std::array<MapRenderState::Hotkey, kHotkeyActionCount> s_nativeDefaults{};
std::array<bool, kHotkeyActionCount>                   s_isRegistered{};
std::array<ll::input::KeyHandle*, kHotkeyActionCount>  s_handles{};
std::array<std::string, kHotkeyActionCount>            s_fullNames{};
std::array<std::string, kHotkeyActionCount>            s_actionIds{};

bool IsPlaceholderKey(int vk) {
    static constexpr int ranges[][2] = {
        {0x88, 0x8F}, {0x92, 0x9F}, {0xB8, 0xB9},
        {0xC1, 0xC2}, {0xE7, 0xE8}, {0xF6, 0xF9},
    };
    for (auto const& r : ranges) {
        if (vk >= r[0] && vk <= r[1]) return true;
    }
    return false;
}

MapRenderState::Hotkey DecodeKeyCodes(std::vector<int> const& codes) {
    if (codes.empty()) return {};

    MapRenderState::Hotkey result{};
    for (int vk : codes) {
        if (IsPlaceholderKey(vk)) return {};
        if (vk == VK_CONTROL || vk == VK_LCONTROL || vk == VK_RCONTROL) {
            result.modifiers |= MapRenderState::Hotkey::HK_MOD_CTRL;
        } else if (vk == VK_SHIFT || vk == VK_LSHIFT || vk == VK_RSHIFT) {
            result.modifiers |= MapRenderState::Hotkey::HK_MOD_SHIFT;
        } else if (vk == VK_MENU || vk == VK_LMENU || vk == VK_RMENU) {
            result.modifiers |= MapRenderState::Hotkey::HK_MOD_ALT;
        } else if (result.key == 0) {
            result.key = vk;
        }
    }
    if (result.key == 0 && codes.size() == 1) {
        int vk = codes[0];
        if (vk == VK_LCONTROL || vk == VK_RCONTROL) vk = VK_CONTROL;
        else if (vk == VK_LSHIFT || vk == VK_RSHIFT) vk = VK_SHIFT;
        else if (vk == VK_LMENU || vk == VK_RMENU) vk = VK_MENU;
        result.key       = vk;
        result.modifiers = 0;
    }
    return result;
}

std::shared_ptr<KeyboardRemappingLayout> GetCurrentKeyboardLayout() {
    if (MapRenderState::g_isShuttingDown.load(std::memory_order_relaxed)) return nullptr;
    auto ci = ll::service::getClientInstance();
    if (!ci) return nullptr;
    return ci->getOptions().getCurrentKeyboardRemapping();
}

Keymapping const* FindKeymapping(KeyboardRemappingLayout const& layout, size_t idx) {
    auto const& mappings = *layout.mKeymappings;
    for (auto const& km : mappings) {
        auto const& kmAction = *km.mAction;
        if (kmAction == s_actionIds[idx] || kmAction == s_fullNames[idx]) {
            return &km;
        }
    }
    return nullptr;
}

constexpr uint32_t Bit(HotkeyAction action) {
    return 1u << static_cast<uint32_t>(action);
}

HotkeyDispatchResult InvokeHandler(HotkeyAction action, bool isDown) {
    auto handler = s_handler.load(std::memory_order_acquire);
    return handler ? handler(action, isDown) : HotkeyDispatchResult::NotHandled;
}

void OnNativeButton(HotkeyAction action, bool isDown) {
    if (!s_enabled.load(std::memory_order_relaxed) || !s_active.load(std::memory_order_relaxed)) return;
    if ((s_managedMask.load(std::memory_order_relaxed) & Bit(action)) == 0) return;
    if (MapRenderState::g_isShuttingDown.load(std::memory_order_relaxed)) return;
    InvokeHandler(action, isDown);
}

} // namespace

void SetHotkeyActionHandler(HotkeyActionHandler handler) {
    s_handler.store(handler, std::memory_order_release);
}

bool AreNativeHotkeysEnabled() {
    return s_enabled.load(std::memory_order_relaxed);
}

bool IsNativeHotkeyManaged(HotkeyAction action) {
    return s_enabled.load(std::memory_order_relaxed)
        && s_active.load(std::memory_order_relaxed)
        && (s_managedMask.load(std::memory_order_relaxed) & Bit(action)) != 0;
}

void SetChiyanMapKeysActive(bool active) {
    s_active.store(active, std::memory_order_relaxed);
}

void RegisterChiyanMapKeys() {
    if (s_registered.exchange(true)) return;

    s_enabled.store(MapRenderState::useNativeKeyRegistry, std::memory_order_relaxed);
    if (!s_enabled.load(std::memory_order_relaxed)) return;

    // KeyRegistry 会把 "modName.name" 作为键位动作 ID，交由原版 RemappingLayout 统一去重与改键。
    auto  mod      = ll::mod::NativeMod::current();
    auto& registry = ll::input::KeyRegistry::getInstance();

    // KeyRegistry 内部用 "默认键码 -> 动作名" 的单值表分发回调，因此每个已注册动作
    // 必须拥有互不相同的非零默认键码：
    //   * 组合键原版无法表达 -> 不注册，继续由自带热键系统处理；
    //   * 多个动作配置了同一个键 -> 全部保留为自带热键，避免错误分发；
    //   * 未绑定的动作 -> 分配一个不会被物理按键产生的保留 VK 码作为占位，
    //     玩家在原版设置里改键后仍能正确回调到对应动作。
    constexpr int kPlaceholderKeys[] = {
        0x88, 0x89, 0x8A, 0x8B, 0x8C, 0x8D, 0x8E, 0x8F,
        0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99,
        0x9A, 0x9B, 0x9C, 0x9D, 0x9E, 0x9F, 0xB8, 0xB9,
        0xC1, 0xC2, 0xE7, 0xE8, 0xF6, 0xF7, 0xF8, 0xF9
    };

    std::unordered_map<int, int> keyUsage;
    for (size_t i = 0; i < kHotkeyActionCount; ++i) {
        auto const& hk = GetHotkey(static_cast<HotkeyAction>(i));
        if (hk.key != 0 && hk.modifiers == 0) ++keyUsage[hk.key];
    }
    std::unordered_set<int> usedKeys;
    for (auto const& [key, count] : keyUsage) {
        if (count > 1) usedKeys.insert(key); // 重复键：相关动作全部走自带热键
    }
    size_t nextPlaceholder = 0;

    std::lock_guard<std::mutex> lock(s_stateMutex);
    uint32_t mask = 0;
    for (size_t i = 0; i < kHotkeyActionCount; ++i) {
        auto const  action = static_cast<HotkeyAction>(i);
        auto const& hk     = GetHotkey(action);

        s_snapshot[i]       = hk;
        s_nativeDefaults[i] = hk;

        bool const isChord    = (hk.modifiers != 0);
        bool const isConflict = (hk.key != 0 && usedKeys.count(hk.key) != 0);
        if (isChord || isConflict) continue; // 不改 s_managedMask，保持自带热键接管

        int defaultKey = hk.key;
        if (defaultKey == 0) {
            while (nextPlaceholder < std::size(kPlaceholderKeys)
                   && keyUsage.count(kPlaceholderKeys[nextPlaceholder]) != 0) {
                ++nextPlaceholder;
            }
            if (nextPlaceholder >= std::size(kPlaceholderKeys)) continue;
            defaultKey = kPlaceholderKeys[nextPlaceholder++];
        }

        auto& handle = registry.getOrCreateKey(
            kNativeHotkeySpecs[i].registryName,
            std::vector<int>{defaultKey},
            true,
            mod
        );
        handle.registerButtonDownHandler([action](::FocusImpact, ::IClientInstance&) {
            OnNativeButton(action, true);
        });
        handle.registerButtonUpHandler([action](::FocusImpact, ::IClientInstance&) {
            OnNativeButton(action, false);
        });
        std::string const regName  = kNativeHotkeySpecs[i].registryName;
        std::string const actionId = std::string("key.ChiyanMap.") + kNativeHotkeySpecs[i].registryName;
        s_handles[i]   = &handle;
        s_fullNames[i] = handle.getFullName();
        s_actionIds[i] = actionId;
        gChiyanRegisteredKeys.push_back(ChiyanRegisteredKey{regName, actionId, &handle});
        s_isRegistered[i] = true;
        mask |= Bit(action);
    }
    s_managedMask.store(mask, std::memory_order_relaxed);
    s_active.store(true, std::memory_order_relaxed);
}

void OnConfigSaved() {
    if (!s_registered.load(std::memory_order_relaxed) || !s_enabled.load(std::memory_order_relaxed)) return;

    std::lock_guard<std::mutex> lock(s_stateMutex);
    bool anyChanged = false;
    for (size_t i = 0; i < kHotkeyActionCount; ++i) {
        if (GetHotkey(static_cast<HotkeyAction>(i)) != s_snapshot[i]) {
            anyChanged = true;
            break;
        }
    }
    if (!anyChanged) return;

    auto layout = GetCurrentKeyboardLayout();
    for (size_t i = 0; i < kHotkeyActionCount; ++i) {
        auto const  action = static_cast<HotkeyAction>(i);
        auto const& cur    = GetHotkey(action);
        if (cur == s_snapshot[i]) continue;

        s_snapshot[i] = cur;

        if (!s_isRegistered[i]) continue;

        bool const isSingleKey = (cur.modifiers == 0 && cur.key != 0);
        if (layout) {
            if (auto const* km = FindKeymapping(*layout, i)) {
                std::string const kmAction = *km->mAction;
                if (isSingleKey) {
                    layout->setMapping(kmAction, std::vector<int>{cur.key});
                } else {
                    // 清空或组合键时，将原版该动作置为未绑定，保持两侧状态一致。
                    layout->setMapping(kmAction, std::vector<int>{});
                }
            }
        }

        if (isSingleKey) {
            bool hasDuplicate = false;
            for (size_t j = 0; j < kHotkeyActionCount; ++j) {
                if (i == j) continue;
                auto const& other = GetHotkey(static_cast<HotkeyAction>(j));
                if (other.modifiers == 0 && other.key == cur.key) {
                    hasDuplicate = true;
                    break;
                }
            }
            if (hasDuplicate) {
                s_managedMask.fetch_and(~Bit(action), std::memory_order_relaxed);
            } else {
                s_managedMask.fetch_or(Bit(action), std::memory_order_relaxed);
            }
        } else {
            s_managedMask.fetch_and(~Bit(action), std::memory_order_relaxed);
        }
    }
}

void SyncHotkeysFromNative() {
    if (!s_registered.load(std::memory_order_relaxed) || !s_enabled.load(std::memory_order_relaxed)) return;

    auto layout = GetCurrentKeyboardLayout();
    if (!layout) return;

    std::lock_guard<std::mutex> lock(s_stateMutex);
    uint32_t const mask = s_managedMask.load(std::memory_order_relaxed);
    for (size_t i = 0; i < kHotkeyActionCount; ++i) {
        auto const action = static_cast<HotkeyAction>(i);
        if ((mask & Bit(action)) == 0) continue;
        if (auto const* km = FindKeymapping(*layout, i)) {
            auto const nativeHk     = DecodeKeyCodes(*km->mKeys);
            GetMutableHotkey(action) = nativeHk;
            s_snapshot[i]            = nativeHk;
        }
    }
}

void RestoreNativeKeyManagement() {
    if (!s_registered.load(std::memory_order_relaxed) || !s_enabled.load(std::memory_order_relaxed)) return;

    std::lock_guard<std::mutex> lock(s_stateMutex);
    uint32_t mask = 0;
    for (size_t i = 0; i < kHotkeyActionCount; ++i) {
        // 只有真正注册进 KeyRegistry 的动作才能交回原版管理，否则会变成"既无原生回调、又被禁用自带热键"；
        // 组合键/重复键等未被注册的动作保持玩家在面板里设置的值不动。
        if (!s_isRegistered[i]) continue;
        auto const action = static_cast<HotkeyAction>(i);
        GetMutableHotkey(action) = s_nativeDefaults[i];
        s_snapshot[i]            = s_nativeDefaults[i];
        mask |= Bit(action);
    }
    s_managedMask.store(mask, std::memory_order_relaxed);
}

MapRenderState::Hotkey GetEffectiveHotkey(HotkeyAction action) {
    size_t const idx = static_cast<size_t>(action);
    if (idx >= kHotkeyActionCount) return {};

    if (IsNativeHotkeyManaged(action)) {
        auto* handle = s_handles[idx];
        if (handle && handle->isValid()) {
            std::vector<int> const* codesPtr = &handle->getKeyCodes();

            // KeyHandle::getKeyCodes() 只保存注册时的默认键位，玩家在原版「设置 -> 控制」改键后
            // 实际键位保存在客户端当前 KeyboardRemappingLayout 的 Keymapping::mKeys 中。
            if (auto layout = GetCurrentKeyboardLayout()) {
                if (auto const* km = FindKeymapping(*layout, idx)) {
                    codesPtr = &(*km->mKeys);
                }
            }

            return DecodeKeyCodes(*codesPtr);
        }
    }

    return GetHotkey(action);
}

} // namespace ChiyanMap::Input
