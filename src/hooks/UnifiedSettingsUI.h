// =========================================================================
// UnifiedSettingsUI.h — Lamium 风格统一双栏设置面板
// 设计说明：本文件在 DX11Hook.h 的 namespace DX11Hook 内被包含，
//           直接复用既有的 MatchSettingFilter / InputTextWithIME / GetHotkeyName /
//           各 Manager 配置字段与 SaveConfig / Reset*ToDefaults 接口。
// =========================================================================
#pragma once

#include <unordered_map>
#include <unordered_set>
#include <string>
#include <vector>
#include <algorithm>
#include <cstdio>
#include <cmath>
#include <cctype>

namespace UnifiedSettingsUI {

    inline constexpr const char* kModDisplayName = "ChiyanMap";
    inline constexpr const char* kModVersionStr  = "0.5.14-mc26.60";

    // Lamium 配色表 (深灰半透明 + 直角边框 + 绿色主题强调色)
    namespace Palette {
        inline ImU32 BgDimmed()       { return IM_COL32(0, 0, 0, 120); }
        inline ImU32 PanelBg()        { return IM_COL32(22, 26, 28, 224); }
        inline ImU32 SidebarBg()      { return IM_COL32(18, 22, 24, 232); }
        inline ImU32 HeaderBg()       { return IM_COL32(28, 32, 34, 238); }
        inline ImU32 FooterBg()       { return IM_COL32(18, 21, 23, 236); }
        inline ImU32 BorderOuter()    { return IM_COL32(95, 102, 108, 220); }
        inline ImU32 BorderInner()    { return IM_COL32(58, 64, 68, 210); }
        inline ImU32 InputBg()        { return IM_COL32(12, 15, 17, 235); }
        inline ImU32 BtnBg()          { return IM_COL32(42, 46, 50, 235); }
        inline ImU32 BtnHover()       { return IM_COL32(58, 66, 70, 245); }
        inline ImU32 BtnActive()      { return IM_COL32(34, 52, 38, 255); }
        inline ImU32 AccentGreen()    { return IM_COL32(88, 196, 82, 255); }
        inline ImU32 AccentGreenDim() { return IM_COL32(68, 148, 66, 170); }
        inline ImU32 RowHoverFill()   { return IM_COL32(54, 96, 52, 115); }
        inline ImU32 RowHoverBorder() { return IM_COL32(102, 212, 86, 240); }
        inline ImU32 SidebarActive()  { return IM_COL32(58, 116, 54, 155); }
        inline ImU32 SidebarHover()   { return IM_COL32(50, 58, 62, 150); }
        inline ImU32 TextBright()     { return IM_COL32(238, 242, 244, 255); }
        inline ImU32 TextNormal()     { return IM_COL32(198, 206, 210, 255); }
        inline ImU32 TextMuted()      { return IM_COL32(138, 146, 152, 255); }
        inline ImU32 TextHint()       { return IM_COL32(158, 166, 172, 255); }
        inline ImU32 TextGreen()      { return IM_COL32(98, 214, 88, 255); }
        inline ImU32 TextWarning()    { return IM_COL32(246, 186, 72, 255); }
        inline ImU32 TextDanger()     { return IM_COL32(236, 92, 86, 255); }
        inline ImU32 ToggleTrackOff() { return IM_COL32(68, 72, 76, 255); }
        inline ImU32 ToggleTrackOn()  { return IM_COL32(68, 168, 64, 255); }
        inline ImU32 ToggleThumbOff() { return IM_COL32(218, 222, 226, 255); }
        inline ImU32 ToggleThumbOn()  { return IM_COL32(242, 252, 242, 255); }
        inline ImU32 KeyBg()          { return IM_COL32(26, 30, 32, 240); }
        inline ImU32 KeyBorder()      { return IM_COL32(120, 128, 134, 230); }
        inline ImU32 KeyListening()   { return IM_COL32(210, 158, 42, 255); }
    }

    // UI 持久化状态
    inline char s_searchBuf[128] = "";
    inline std::unordered_set<std::string> s_expandedIds;
    inline std::string s_hoveredDesc;
    inline std::string s_selectedRowId;
    inline float s_lastColStateOffset = 214.0f; // 从右侧边缘算起的“状态”列左边界
    inline float s_lastColKeyOffset   = 156.0f; // 从右侧边缘算起的“按键”列左边界
    inline float s_lastRowMaxX        = 0.0f;   // 上一帧内容行实际右边界（自动对齐表头与滚动条）

    // 快捷键撤销/闪烁/状态提示
    struct HotkeyUndoChange { MapRenderState::Hotkey* target; MapRenderState::Hotkey prevValue; };
    struct HotkeyUndoEntry { bool valid = false; std::string label; std::vector<HotkeyUndoChange> changes; };
    inline HotkeyUndoEntry s_hkUndo;
    struct HotkeyFlash { MapRenderState::Hotkey* bindPtr; float timeLeft; ImVec4 color; };
    inline std::vector<HotkeyFlash> s_hkFlashes;
    inline std::string s_hkStatusText;
    inline float s_hkStatusTime = 0.0f;
    inline ImVec4 s_hkStatusColor = ImVec4(0.5f, 0.9f, 0.5f, 1.0f);

    inline bool HasSearch() { return s_searchBuf[0] != '\0'; }

    inline const char* SafeLang(const char* key, const char* fallback) {
        const char* val = LanguageManager::GetText(key);
        if (!val || val[0] == '\0' || std::string_view(val) == key) {
            return fallback;
        }
        return val;
    }

    inline bool IsExpanded(const char* id) {
        return s_expandedIds.find(id) != s_expandedIds.end();
    }

    inline void ToggleExpanded(const char* id) {
        auto it = s_expandedIds.find(id);
        if (it != s_expandedIds.end()) s_expandedIds.erase(it);
        else s_expandedIds.insert(id);
    }

    inline void SetDesc(const char* desc) {
        if (desc && desc[0] != '\0') s_hoveredDesc = desc;
    }

    // 兼容旧的独立设置面板标志位：若有外部/热键置 true，则平滑迁移到统一设置面板对应分类
    inline void MigrateLegacyFlags() {
        if (MapRenderState::showBigMapSettings) {
            MapRenderState::OpenUnifiedSettings(MapRenderState::SettingsTab::BigMap);
        } else if (MapRenderState::showMiniMapSettings) {
            MapRenderState::OpenUnifiedSettings(MapRenderState::SettingsTab::MiniMap);
        } else if (MapRenderState::showHotkeySettings) {
            MapRenderState::OpenUnifiedSettings(MapRenderState::SettingsTab::Hotkeys);
        } else if (MapRenderState::showCaveSettings) {
            MapRenderState::OpenUnifiedSettings(MapRenderState::SettingsTab::Cave);
        } else if (MapRenderState::showAnarchySettings) {
            MapRenderState::OpenUnifiedSettings(MapRenderState::SettingsTab::Anarchy);
        }
    }

    // 推入统一直角暗绿风格 (用于内嵌 ImGui 控件与现有 Manager 面板)
    inline void PushPanelTheme(float curScale) {
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarRounding, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_GrabRounding, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6.0f * curScale, 4.0f * curScale));

        ImGui::PushStyleColor(ImGuiCol_WindowBg,        ImGui::ColorConvertU32ToFloat4(Palette::PanelBg()));
        ImGui::PushStyleColor(ImGuiCol_Border,          ImGui::ColorConvertU32ToFloat4(Palette::BorderOuter()));
        ImGui::PushStyleColor(ImGuiCol_FrameBg,         ImGui::ColorConvertU32ToFloat4(Palette::InputBg()));
        ImGui::PushStyleColor(ImGuiCol_FrameBgHovered,  ImGui::ColorConvertU32ToFloat4(IM_COL32(28, 34, 36, 240)));
        ImGui::PushStyleColor(ImGuiCol_FrameBgActive,   ImGui::ColorConvertU32ToFloat4(IM_COL32(34, 46, 38, 250)));
        ImGui::PushStyleColor(ImGuiCol_Button,          ImGui::ColorConvertU32ToFloat4(Palette::BtnBg()));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered,   ImGui::ColorConvertU32ToFloat4(Palette::BtnHover()));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive,    ImGui::ColorConvertU32ToFloat4(Palette::BtnActive()));
        ImGui::PushStyleColor(ImGuiCol_CheckMark,       ImGui::ColorConvertU32ToFloat4(Palette::AccentGreen()));
        ImGui::PushStyleColor(ImGuiCol_SliderGrab,      ImGui::ColorConvertU32ToFloat4(Palette::AccentGreen()));
        ImGui::PushStyleColor(ImGuiCol_SliderGrabActive,ImGui::ColorConvertU32ToFloat4(Palette::RowHoverBorder()));
        ImGui::PushStyleColor(ImGuiCol_Header,          ImGui::ColorConvertU32ToFloat4(Palette::SidebarActive()));
        ImGui::PushStyleColor(ImGuiCol_HeaderHovered,   ImGui::ColorConvertU32ToFloat4(Palette::RowHoverFill()));
        ImGui::PushStyleColor(ImGuiCol_HeaderActive,    ImGui::ColorConvertU32ToFloat4(Palette::AccentGreenDim()));
        ImGui::PushStyleColor(ImGuiCol_Separator,       ImGui::ColorConvertU32ToFloat4(Palette::BorderInner()));
        ImGui::PushStyleColor(ImGuiCol_ScrollbarBg,     ImGui::ColorConvertU32ToFloat4(IM_COL32(14, 16, 18, 180)));
        ImGui::PushStyleColor(ImGuiCol_ScrollbarGrab,   ImGui::ColorConvertU32ToFloat4(IM_COL32(82, 92, 86, 200)));
        ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabHovered, ImGui::ColorConvertU32ToFloat4(Palette::AccentGreenDim()));
        ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabActive,  ImGui::ColorConvertU32ToFloat4(Palette::AccentGreen()));
        ImGui::PushStyleColor(ImGuiCol_Text,            ImGui::ColorConvertU32ToFloat4(Palette::TextBright()));
        ImGui::PushStyleColor(ImGuiCol_PopupBg,         ImGui::ColorConvertU32ToFloat4(IM_COL32(20, 24, 26, 248)));
    }

    inline void PopPanelTheme() {
        ImGui::PopStyleColor(21);
        ImGui::PopStyleVar(9);
    }

    // 绘制 Minecraft / Lamium 风格方形滑动开关
    inline void DrawSquareToggle(ImDrawList* dl, ImVec2 pos, float w, float h, bool value, bool hovered) {
        ImU32 trackCol = value ? Palette::ToggleTrackOn() : Palette::ToggleTrackOff();
        ImU32 borderCol = hovered ? Palette::RowHoverBorder() : IM_COL32(36, 40, 42, 240);
        dl->AddRectFilled(pos, ImVec2(pos.x + w, pos.y + h), trackCol);
        dl->AddRect(pos, ImVec2(pos.x + w, pos.y + h), borderCol, 0.0f, 0, 1.0f);

        float thumbW = std::floor(w * 0.48f);
        float pad = 1.0f;
        float tx = value ? (pos.x + w - thumbW - pad) : (pos.x + pad);
        ImU32 thumbCol = value ? Palette::ToggleThumbOn() : Palette::ToggleThumbOff();
        dl->AddRectFilled(ImVec2(tx, pos.y + pad), ImVec2(tx + thumbW, pos.y + h - pad), thumbCol);
    }

    // 绘制绿色分组标题与下划线
    inline void DrawGroupHeader(const char* title, float curScale) {
        ImGui::Spacing();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 p = ImGui::GetCursorScreenPos();
        float availW = ImGui::GetContentRegionAvail().x;
        float h = ImGui::GetTextLineHeight() + 6.0f * curScale;

        dl->AddText(ImVec2(p.x + 4.0f * curScale, p.y + 1.0f * curScale), Palette::TextGreen(), title);
        float lineY = p.y + h - 2.0f * curScale;
        dl->AddLine(ImVec2(p.x, lineY), ImVec2(p.x + availW, lineY), Palette::AccentGreenDim(), 1.2f);
        ImGui::Dummy(ImVec2(availW, h + 1.0f * curScale));
    }

    // 渲染单条设置行 (支持展开子选项、方形开关、可选按键绑定列、悬停高亮边框与底部说明)
    // 返回值：true 表示 boolValue 发生了切换
    inline bool DrawSettingRow(
        const char* id,
        const char* label,
        const char* desc,
        bool* boolValue,
        int subOptionCount,
        MapRenderState::Hotkey* hotkeyPtr,
        float curScale,
        const MapRenderState::Hotkey* defaultHotkey = nullptr
    ) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        float availW = ImGui::GetContentRegionAvail().x;
        float rowH = 26.0f * curScale;
        ImVec2 rowMin = ImGui::GetCursorScreenPos();
        ImVec2 rowMax = ImVec2(rowMin.x + availW, rowMin.y + rowH);
        s_lastRowMaxX = rowMax.x;

        float colStateX = rowMax.x - s_lastColStateOffset * curScale;
        float colKeyX   = rowMax.x - s_lastColKeyOffset * curScale;
        float toggleW = 32.0f * curScale;
        float toggleH = 14.0f * curScale;
        float toggleX = colStateX + 2.0f * curScale;
        float toggleY = rowMin.y + (rowH - toggleH) * 0.5f;

        bool hasResetBtn = (hotkeyPtr != nullptr && defaultHotkey != nullptr);
        bool isModifiedFromDefault = hasResetBtn && (*hotkeyPtr != *defaultHotkey);
        const char* resetLabel = hasResetBtn ? LanguageManager::GetText("HOTKEY_RESET") : "";
        ImVec2 resetTextSize = hasResetBtn ? ImGui::CalcTextSize(resetLabel) : ImVec2(0.0f, 0.0f);
        float resetBtnW = hasResetBtn ? std::max(resetTextSize.x + 12.0f * curScale, 36.0f * curScale) : 0.0f;
        float resetBtnH = 18.0f * curScale;
        float resetBtnX2 = rowMax.x - 6.0f * curScale;
        float resetBtnX1 = resetBtnX2 - resetBtnW;
        float resetBtnY1 = rowMin.y + (rowH - resetBtnH) * 0.5f;
        float resetBtnY2 = resetBtnY1 + resetBtnH;
        float keyAreaRight = hasResetBtn ? (resetBtnX1 - 8.0f * curScale) : (rowMax.x - 6.0f * curScale);

        bool hasSubs = (subOptionCount > 0);
        bool expanded = hasSubs && IsExpanded(id);

        ImGui::PushID(id);
        ImVec2 mouse = ImGui::GetIO().MousePos;
        bool rowHovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) &&
                          mouse.x >= rowMin.x && mouse.x <= rowMax.x &&
                          mouse.y >= rowMin.y && mouse.y <= rowMax.y;
        bool toggleHovered = rowHovered && boolValue != nullptr &&
                             mouse.x >= toggleX - 6.0f * curScale && mouse.x <= toggleX + toggleW + 6.0f * curScale;
        bool resetHovered = rowHovered && hasResetBtn &&
                            mouse.x >= resetBtnX1 && mouse.x <= resetBtnX2 &&
                            mouse.y >= resetBtnY1 && mouse.y <= resetBtnY2;
        bool keyHovered = rowHovered && hotkeyPtr != nullptr && !resetHovered &&
                          mouse.x >= colKeyX - 4.0f * curScale && mouse.x <= keyAreaRight + 2.0f * curScale;

        bool isListening = (hotkeyPtr != nullptr && MapRenderState::g_listeningHotkey == hotkeyPtr);
        bool isSelected = (s_selectedRowId == id);

        if (rowHovered || isListening || isSelected) {
            dl->AddRectFilled(rowMin, rowMax, isListening ? IM_COL32(96, 78, 22, 130) : Palette::RowHoverFill());
            dl->AddRect(rowMin, rowMax, isListening ? Palette::KeyListening() : Palette::RowHoverBorder(), 0.0f, 0, 1.5f);
        }
        if (rowHovered) {
            SetDesc(desc);
        }

        // 左侧展开三角箭头 + 标题 + 子项计数
        float textX = rowMin.x + 8.0f * curScale;
        float textY = rowMin.y + (rowH - ImGui::GetTextLineHeight()) * 0.5f;
        if (hasSubs) {
            float ax = textX + 2.0f * curScale;
            float ay = rowMin.y + rowH * 0.5f;
            float s = 4.0f * curScale;
            if (expanded) {
                dl->AddTriangleFilled(
                    ImVec2(ax, ay - s * 0.6f),
                    ImVec2(ax + s * 1.6f, ay - s * 0.6f),
                    ImVec2(ax + s * 0.8f, ay + s * 0.8f),
                    Palette::TextNormal()
                );
            } else {
                dl->AddTriangleFilled(
                    ImVec2(ax + 1.0f * curScale, ay - s),
                    ImVec2(ax + s * 1.3f, ay),
                    ImVec2(ax + 1.0f * curScale, ay + s),
                    Palette::TextNormal()
                );
            }
        }
        textX += 14.0f * curScale;

        // 裁剪左侧标题，防止重叠右侧开关列
        ImVec2 labelClipMax(colStateX - 8.0f * curScale, rowMax.y);
        dl->PushClipRect(rowMin, labelClipMax, true);
        dl->AddText(ImVec2(textX, textY), (rowHovered || isSelected) ? Palette::TextBright() : Palette::TextNormal(), label);
        if (hasSubs) {
            float lw = ImGui::CalcTextSize(label).x;
            char countStr[16];
            snprintf(countStr, sizeof(countStr), "%d", subOptionCount);
            dl->AddText(ImVec2(textX + lw + 8.0f * curScale, textY), Palette::TextMuted(), countStr);
        }
        dl->PopClipRect();

        // 状态列方形开关
        if (boolValue != nullptr) {
            DrawSquareToggle(dl, ImVec2(toggleX, toggleY), toggleW, toggleH, *boolValue, toggleHovered);
        }

        // 按键列徽章
        if (hotkeyPtr != nullptr) {
            std::string hkText;
            ImU32 keyCol = Palette::TextMuted();
            if (isListening) {
                hkText = SafeLang("HOTKEY_LISTENING", "...");
                keyCol = Palette::KeyListening();
                dl->AddRectFilled(
                    ImVec2(colKeyX, rowMin.y + 4.0f * curScale),
                    ImVec2(keyAreaRight, rowMax.y - 4.0f * curScale),
                    IM_COL32(60, 48, 12, 230)
                );
                dl->AddRect(
                    ImVec2(colKeyX, rowMin.y + 4.0f * curScale),
                    ImVec2(keyAreaRight, rowMax.y - 4.0f * curScale),
                    Palette::KeyListening(), 0.0f, 0, 1.0f
                );
            } else if (hotkeyPtr->IsEmpty()) {
                hkText = SafeLang("SETTINGS_KEY_UNBOUND", "Unbound");
                keyCol = keyHovered ? Palette::TextBright() : Palette::TextMuted();
            } else {
                hkText = GetHotkeyName(*hotkeyPtr);
                keyCol = Palette::TextBright();
                ImVec2 ts = ImGui::CalcTextSize(hkText.c_str());
                float bx1 = colKeyX;
                float bx2 = std::min(keyAreaRight, bx1 + std::max(ts.x + 10.0f * curScale, 18.0f * curScale));
                float by1 = rowMin.y + (rowH - (ts.y + 4.0f * curScale)) * 0.5f;
                float by2 = by1 + ts.y + 4.0f * curScale;
                dl->AddRectFilled(ImVec2(bx1, by1), ImVec2(bx2, by2), Palette::KeyBg());
                dl->AddRect(ImVec2(bx1, by1), ImVec2(bx2, by2), keyHovered ? Palette::RowHoverBorder() : Palette::KeyBorder(), 0.0f, 0, 1.0f);
                dl->AddText(ImVec2(bx1 + (bx2 - bx1 - ts.x) * 0.5f, by1 + 2.0f * curScale), keyCol, hkText.c_str());
                hkText.clear(); // 已绘制
            }
            if (!hkText.empty()) {
                dl->AddText(ImVec2(colKeyX + 2.0f * curScale, textY), keyCol, hkText.c_str());
            }

            // 单行独立重置按钮
            if (hasResetBtn) {
                ImU32 bgCol = isModifiedFromDefault
                    ? (resetHovered ? IM_COL32(72, 92, 128, 235) : IM_COL32(46, 56, 74, 210))
                    : IM_COL32(34, 38, 46, 120);
                ImU32 bdCol = isModifiedFromDefault
                    ? (resetHovered ? Palette::RowHoverBorder() : Palette::KeyBorder())
                    : IM_COL32(60, 66, 78, 120);
                ImU32 txCol = isModifiedFromDefault
                    ? (resetHovered ? Palette::TextBright() : Palette::TextNormal())
                    : Palette::TextMuted();
                dl->AddRectFilled(ImVec2(resetBtnX1, resetBtnY1), ImVec2(resetBtnX2, resetBtnY2), bgCol);
                dl->AddRect(ImVec2(resetBtnX1, resetBtnY1), ImVec2(resetBtnX2, resetBtnY2), bdCol, 0.0f, 0, 1.0f);
                dl->AddText(
                    ImVec2(resetBtnX1 + (resetBtnW - resetTextSize.x) * 0.5f,
                           resetBtnY1 + (resetBtnH - resetTextSize.y) * 0.5f),
                    txCol,
                    resetLabel
                );
            }
        }

        // 交互命中区
        bool toggled = false;
        ImGui::InvisibleButton("##row_hit", ImVec2(availW, rowH));
        if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) {
            bool wasSelected = isSelected;
            s_selectedRowId = id;
            SetDesc(desc);
            if (resetHovered && hasResetBtn) {
                if (isModifiedFromDefault) {
                    s_hkUndo.valid = true;
                    s_hkUndo.changes = { { hotkeyPtr, *hotkeyPtr } };
                    *hotkeyPtr = *defaultHotkey;
                    if (MapRenderState::g_listeningHotkey == hotkeyPtr) {
                        MapRenderState::g_listeningHotkey = nullptr;
                        MapRenderState::g_listeningModifiers = 0;
                    }
                    s_hkStatusText = LanguageManager::GetText("HOTKEY_STATUS_RESET");
                    s_hkStatusTime = 2.0f;
                    s_hkStatusColor = ImVec4(0.4f, 0.85f, 0.5f, 1.0f);
                    LanguageManager::SaveConfig();
                } else {
                    SuppressClickSoundThisFrame();
                }
            } else if (keyHovered && hotkeyPtr != nullptr) {
                MapRenderState::g_listeningHotkey = (MapRenderState::g_listeningHotkey == hotkeyPtr) ? nullptr : hotkeyPtr;
                MapRenderState::g_listeningModifiers = 0;
            } else if (toggleHovered && boolValue != nullptr) {
                *boolValue = !(*boolValue);
                toggled = true;
            } else if (hasSubs) {
                ToggleExpanded(id);
            } else if (boolValue != nullptr) {
                *boolValue = !(*boolValue);
                toggled = true;
            } else if (wasSelected) {
                // 纯选中行已处于选中状态时，再次点击不重复播放点击音效
                SuppressClickSoundThisFrame();
            }
        }
        if (ImGui::IsItemClicked(ImGuiMouseButton_Right) && keyHovered && hotkeyPtr != nullptr) {
            // 右键快速清空热键 (主大地图键除外)
            if (hotkeyPtr != &MapRenderState::g_hotkeys.openBigMap) {
                hotkeyPtr->Clear();
                MapRenderState::g_listeningHotkey = nullptr;
                MapRenderState::g_listeningModifiers = 0;
                LanguageManager::SaveConfig();
            }
        }

        ImGui::PopID();
        return toggled;
    }

    // 渲染展开子项区域的左侧竖线缩进容器
    inline void BeginSubOptions(const char* id, float curScale) {
        ImGui::Indent(22.0f * curScale);
        ImGui::PushID(id);
        ImGui::Spacing();
    }

    inline void EndSubOptions(float curScale) {
        ImGui::Spacing();
        ImGui::PopID();
        ImGui::Unindent(22.0f * curScale);
    }

    // 带重置按钮的紧凑滑块行 (供展开子项或独立数值项使用)
    inline bool CompactSliderFloat(const char* id, const char* label, float* val, float minV, float maxV, float defaultV, const char* fmt, const char* desc, float curScale) {
        bool changed = false;
        float availW = ImGui::GetContentRegionAvail().x;
        float btnSize = ImGui::GetFrameHeight();
        float sliderW = std::clamp(availW * 0.42f, 110.0f * curScale, 200.0f * curScale);

        ImGui::PushID(id);
        ImGui::SetNextItemWidth(sliderW);
        if (ImGui::SliderFloat("##sl", val, minV, maxV, fmt)) changed = true;
        if (ImGui::IsItemHovered()) SetDesc(desc);
        ImGui::SameLine();
        if (ImGui::Button("\u21BA##rst", ImVec2(btnSize, btnSize))) {
            *val = defaultV;
            changed = true;
        }
        if (ImGui::IsItemHovered()) SetDesc(SafeLang("RESET", "Reset"));
        ImGui::SameLine();
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Palette::TextNormal()), "%s", label);
        if (ImGui::IsItemHovered()) SetDesc(desc);
        ImGui::PopID();
        return changed;
    }

    inline bool CompactSliderInt(const char* id, const char* label, int* val, int minV, int maxV, int defaultV, const char* fmt, const char* desc, float curScale) {
        bool changed = false;
        float availW = ImGui::GetContentRegionAvail().x;
        float btnSize = ImGui::GetFrameHeight();
        float sliderW = std::clamp(availW * 0.42f, 110.0f * curScale, 200.0f * curScale);

        ImGui::PushID(id);
        ImGui::SetNextItemWidth(sliderW);
        if (ImGui::SliderInt("##sl", val, minV, maxV, fmt)) changed = true;
        if (ImGui::IsItemHovered()) SetDesc(desc);
        ImGui::SameLine();
        if (ImGui::Button("\u21BA##rst", ImVec2(btnSize, btnSize))) {
            *val = defaultV;
            changed = true;
        }
        if (ImGui::IsItemHovered()) SetDesc(SafeLang("RESET", "Reset"));
        ImGui::SameLine();
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Palette::TextNormal()), "%s", label);
        if (ImGui::IsItemHovered()) SetDesc(desc);
        ImGui::PopID();
        return changed;
    }

    inline bool CompactCheckbox(const char* label, bool* val, const char* desc) {
        bool changed = ImGui::Checkbox(label, val);
        if (ImGui::IsItemHovered()) SetDesc(desc);
        return changed;
    }

    // 侧边栏导航项
    inline bool DrawSidebarItem(const char* id, const char* label, bool active, int badgeCount, float curScale, bool isQuickLink = false) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        float availW = ImGui::GetContentRegionAvail().x;
        float h = 23.0f * curScale;
        ImVec2 pMin = ImGui::GetCursorScreenPos();
        ImVec2 pMax = ImVec2(pMin.x + availW, pMin.y + h);

        ImGui::PushID(id);
        bool clicked = ImGui::InvisibleButton("##sb_item", ImVec2(availW, h));
        if (active && ImGui::IsItemClicked(ImGuiMouseButton_Left)) {
            // 已选中的侧边栏选项再次点击不播放点击音效
            SuppressClickSoundThisFrame();
        }
        bool hovered = ImGui::IsItemHovered();

        if (active) {
            dl->AddRectFilled(pMin, pMax, Palette::SidebarActive());
            dl->AddRectFilled(pMin, ImVec2(pMin.x + 3.0f * curScale, pMax.y), Palette::AccentGreen());
        } else if (hovered) {
            dl->AddRectFilled(pMin, pMax, Palette::SidebarHover());
        }

        ImU32 textCol = active ? Palette::TextBright() : (hovered ? Palette::TextBright() : (isQuickLink ? Palette::TextHint() : Palette::TextNormal()));
        float ty = pMin.y + (h - ImGui::GetTextLineHeight()) * 0.5f;
        dl->AddText(ImVec2(pMin.x + 12.0f * curScale, ty), textCol, label);

        if (badgeCount >= 0) {
            char bStr[16];
            snprintf(bStr, sizeof(bStr), "%d", badgeCount);
            float bw = ImGui::CalcTextSize(bStr).x;
            dl->AddText(ImVec2(pMax.x - bw - 10.0f * curScale, ty), Palette::TextMuted(), bStr);
        }

        ImGui::PopID();
        return clicked;
    }

    // =========================================================================
    // 各分类内容绘制函数
    // =========================================================================

    inline void RenderBigMapSection(int& matchCount, float curScale) {
        const char* f = s_searchBuf;
        bool hasS = HasSearch();

        // --- 大地图显示 ---
        bool mHideUI    = MatchSettingFilter(f, { LanguageManager::GetText("BIGMAP_HIDE_UI"), LanguageManager::GetText("BIGMAP_HIDE_UI_DESC"), "hide", "ui", "f1", "隐藏" });
        bool mFollow    = MatchSettingFilter(f, { LanguageManager::GetText("BIGMAP_FOLLOW_PLAYER"), LanguageManager::GetText("BIGMAP_FOLLOW_PLAYER_DESC"), "follow", "player", "跟随", "锁定" });
        bool mCloseTp   = MatchSettingFilter(f, { SafeLang("CLOSE_BIGMAP_AFTER_TP", "Close Map After Teleport"), SafeLang("CLOSE_BIGMAP_AFTER_TP_DESC", "Automatically close the world map after teleporting."), "teleport", "close", "传送", "关闭" });
        bool mHover     = MatchSettingFilter(f, { LanguageManager::GetText("SHOW_BIGMAP_HOVER_BOX"), "hover", "悬停", "选框" });
        bool mEnt       = MatchSettingFilter(f, {
            LanguageManager::GetText("SHOW_BIGMAP_ENTITIES"),
            LanguageManager::GetText("BIGMAP_ENTITY_SCALE"),
            LanguageManager::GetText("RADAR_SHOW_PLAYERS"),
            LanguageManager::GetText("RADAR_SHOW_HOSTILE"),
            LanguageManager::GetText("RADAR_SHOW_FRIENDLY"),
            LanguageManager::GetText("RADAR_SHOW_ITEMS"),
            "entity", "entities", "实体", "雷达", "player", "hostile", "friendly", "item", "scale"
        });
        bool mMarkers   = MatchSettingFilter(f, {
            LanguageManager::GetText("SHOW_BIGMAP_MARKERS"),
            LanguageManager::GetText("BIGMAP_WAYPOINT_SCALE"),
            LanguageManager::GetText("MIN_ZOOM_LOCAL_WAYPOINTS"),
            LanguageManager::GetText("AUTO_HIDE_LABELS_FAR_ZOOM"),
            LanguageManager::GetText("DECLUTTER_WAYPOINTS"),
            LanguageManager::GetText("RENDER_WAYPOINT_BG"),
            LanguageManager::GetText("SHOW_WAYPOINT_DISTANCE"),
            LanguageManager::GetText("HIDE_WP_COORDS"),
            "marker", "waypoint", "路径点", "标记", "distance", "background", "declutter"
        });
        bool mDisabled  = MatchSettingFilter(f, { LanguageManager::GetText("SHOW_DISABLED_WAYPOINTS"), "disabled", "已禁用" });
        bool mPreferOw  = MatchSettingFilter(f, { LanguageManager::GetText("PREFER_OVERWORLD_WAYPOINTS"), "overworld", "nether", "主世界", "下界" });
        bool mWpScale   = MatchSettingFilter(f, { LanguageManager::GetText("BIGMAP_WAYPOINT_SCALE"), "scale", "路径点大小" });
        bool mMinZoom   = MatchSettingFilter(f, { LanguageManager::GetText("MIN_ZOOM_LOCAL_WAYPOINTS"), "zoom", "近处" });
        bool mGrid      = MatchSettingFilter(f, { LanguageManager::GetText("SHOW_CHUNK_GRID"), "chunk", "grid", "区块", "网格" });
        bool mFootsteps = MatchSettingFilter(f, { LanguageManager::GetText("SHOW_FOOTSTEPS"), "footsteps", "轨迹", "足迹" });
        bool mZoomBtns  = MatchSettingFilter(f, {
            LanguageManager::GetText("SHOW_ZOOM_BUTTONS"),
            LanguageManager::GetText("BIGMAP_SHOW_CURSOR_COORDS"),
            LanguageManager::GetText("BIGMAP_RENDER_PLAYER_ARROW"),
            LanguageManager::GetText("BIGMAP_DISPLAY_ZOOM_LEVEL"),
            LanguageManager::GetText("BIGMAP_DISPLAY_DISTANCES"),
            LanguageManager::GetText("BIGMAP_DISTANCE_PRECISION"),
            LanguageManager::GetText("BIGMAP_SHOW_HOVERED_BIOME"),
            LanguageManager::GetText("BIGMAP_UNLIMITED_ZOOM_IN"),
            LanguageManager::GetText("BIGMAP_UNLIMITED_ZOOM_OUT"),
            LanguageManager::GetText("BIGMAP_DISPLAY_CAVE_TOP_Y"),
            LanguageManager::GetText("BIGMAP_SHOW_SERVER_CHUNK_RADIUS"),
            LanguageManager::GetText("BIGMAP_LAYER_MODE"),
            LanguageManager::GetText("BIGMAP_TOPO_MAX_HEIGHT"),
            "zoom", "button", "按钮", "cursor", "光标", "top y", "unlimited", "无限制", "biome", "群系", "precision", "精度", "视距", "topo", "等高线"
        });
        bool mArrow     = MatchSettingFilter(f, {
            LanguageManager::GetText("ARROW_COLOR"),
            LanguageManager::GetText("PLAYER_ARROW_SCALE"),
            LanguageManager::GetText("PLAYER_ARROW_OPACITY"),
            LanguageManager::GetText("MAIN_ENTITY_AS"),
            LanguageManager::GetText("MAIN_ENTITY_AS_ARROW"),
            LanguageManager::GetText("MAIN_ENTITY_AS_CROSSHAIR"),
            LanguageManager::GetText("MAIN_ENTITY_AS_DOT"),
            "arrow", "crosshair", "dot", "箭头", "颜色", "准星", "圆点", "透明度"
        });

        if (mHideUI || mFollow || mCloseTp || mHover || mEnt || mMarkers || mDisabled || mPreferOw || mWpScale || mMinZoom || mGrid || mFootsteps || mZoomBtns || mArrow) {
            DrawGroupHeader(LanguageManager::GetText("BIGMAP_DISPLAY_SETTINGS"), curScale);

            if (mHideUI) {
                matchCount++;
                if (DrawSettingRow("bm_hide_ui", LanguageManager::GetText("BIGMAP_HIDE_UI"), LanguageManager::GetText("BIGMAP_HIDE_UI_DESC"),
                    &MapRenderState::bigMapHideUI, 0, &MapRenderState::g_hotkeys.toggleBigMapUI, curScale)) {
                    LanguageManager::SaveConfig();
                }
            }
            if (mFollow) {
                matchCount++;
                if (DrawSettingRow("bm_follow", LanguageManager::GetText("BIGMAP_FOLLOW_PLAYER"), LanguageManager::GetText("BIGMAP_FOLLOW_PLAYER_DESC"),
                    &MapRenderState::bigMapFollowPlayer, 0, &MapRenderState::g_hotkeys.toggleFollowPlayer, curScale)) {
                    LanguageManager::SaveConfig();
                    if (MapRenderState::bigMapFollowPlayer) {
                        CenterCameraOnViewDimensionSmooth(g_smoothPX, g_smoothPZ);
                        MapRenderState::TriggerMinimapToast(LanguageManager::GetText("TOAST_BIGMAP_FOLLOW_ON"));
                    } else {
                        MapRenderState::TriggerMinimapToast(LanguageManager::GetText("TOAST_BIGMAP_FOLLOW_OFF"));
                    }
                }
            }
            if (mCloseTp) {
                matchCount++;
                if (DrawSettingRow("bm_close_tp", SafeLang("CLOSE_BIGMAP_AFTER_TP", "Close Map After Teleport"), SafeLang("CLOSE_BIGMAP_AFTER_TP_DESC", "Automatically close the world map after teleporting to a selected point."),
                    &MapRenderState::closeBigMapAfterTeleport, 0, nullptr, curScale)) {
                    LanguageManager::SaveConfig();
                }
            }
            if (mHover) {
                matchCount++;
                if (DrawSettingRow("bm_hover", LanguageManager::GetText("SHOW_BIGMAP_HOVER_BOX"), LanguageManager::GetText("SHOW_BIGMAP_HOVER_BOX"),
                    &MapRenderState::bigMapShowHoverBox, 0, nullptr, curScale)) {
                    LanguageManager::SaveConfig();
                }
            }
            if (mEnt) {
                matchCount++;
                if (DrawSettingRow("bm_entities", LanguageManager::GetText("SHOW_BIGMAP_ENTITIES"), LanguageManager::GetText("RADAR_CATEGORIES"),
                    &MapRenderState::bigMapShowEntities, 5, &MapRenderState::g_hotkeys.holdEntities, curScale)) {
                    LanguageManager::SaveConfig();
                }
                if (IsExpanded("bm_entities") || hasS) {
                    BeginSubOptions("bm_entities_sub", curScale);
                    if (CompactCheckbox(LanguageManager::GetText("RADAR_SHOW_PLAYERS"), &MapRenderState::radarShowPlayers, LanguageManager::GetText("RADAR_SHOW_PLAYERS"))) LanguageManager::SaveConfig();
                    if (CompactCheckbox(LanguageManager::GetText("RADAR_SHOW_HOSTILE"), &MapRenderState::radarShowHostile, LanguageManager::GetText("RADAR_SHOW_HOSTILE"))) LanguageManager::SaveConfig();
                    if (CompactCheckbox(LanguageManager::GetText("RADAR_SHOW_FRIENDLY"), &MapRenderState::radarShowFriendly, LanguageManager::GetText("RADAR_SHOW_FRIENDLY"))) LanguageManager::SaveConfig();
                    if (CompactCheckbox(LanguageManager::GetText("RADAR_SHOW_ITEMS"), &MapRenderState::radarShowItems, LanguageManager::GetText("RADAR_SHOW_ITEMS"))) LanguageManager::SaveConfig();
                    if (CompactSliderFloat("bm_ent_scale", LanguageManager::GetText("BIGMAP_ENTITY_SCALE"), &MapRenderState::bigMapEntityScale, 0.5f, 2.5f, 1.0f, "%.2fx", LanguageManager::GetText("BIGMAP_ENTITY_SCALE"), curScale)) {
                        LanguageManager::SaveConfig();
                    }
                    EndSubOptions(curScale);
                }
            }
            if (mMarkers) {
                matchCount++;
                if (DrawSettingRow("bm_markers", LanguageManager::GetText("SHOW_BIGMAP_MARKERS"), LanguageManager::GetText("SHOW_BIGMAP_MARKERS"),
                    &MapRenderState::bigMapShowMarkers, 6, nullptr, curScale)) {
                    LanguageManager::SaveConfig();
                }
                if (IsExpanded("bm_markers") || hasS) {
                    BeginSubOptions("bm_markers_sub", curScale);
                    if (CompactCheckbox(LanguageManager::GetText("SHOW_WAYPOINT_DISTANCE"), &MapRenderState::showWaypointDistance, LanguageManager::GetText("SHOW_WAYPOINT_DISTANCE"))) LanguageManager::SaveConfig();
                    if (CompactCheckbox(LanguageManager::GetText("RENDER_WAYPOINT_BG"), &MapRenderState::renderWaypointBackgrounds, LanguageManager::GetText("RENDER_WAYPOINT_BG"))) LanguageManager::SaveConfig();
                    if (CompactCheckbox(LanguageManager::GetText("DECLUTTER_WAYPOINTS"), &MapRenderState::declutterWaypointLabels, LanguageManager::GetText("DECLUTTER_WAYPOINTS_DESC"))) LanguageManager::SaveConfig();
                    if (CompactCheckbox(LanguageManager::GetText("AUTO_HIDE_LABELS_FAR_ZOOM"), &MapRenderState::autoHideLabelsOnFarZoom, LanguageManager::GetText("AUTO_HIDE_LABELS_FAR_ZOOM_DESC"))) LanguageManager::SaveConfig();
                    if (CompactCheckbox(LanguageManager::GetText("HIDE_WP_COORDS"), &MapRenderState::hideWaypointCoords, LanguageManager::GetText("HIDE_WP_COORDS_DESC"))) LanguageManager::SaveConfig();
                    if (CompactSliderFloat("bm_wp_scale", LanguageManager::GetText("BIGMAP_WAYPOINT_SCALE"), &MapRenderState::bigMapWaypointScale, 0.5f, 2.5f, 1.0f, "%.2fx", LanguageManager::GetText("BIGMAP_WAYPOINT_SCALE"), curScale)) {
                        LanguageManager::SaveConfig();
                    }
                    char minZoomFmt[64];
                    if (MapRenderState::minZoomForLocalWaypoints <= 0.001f) snprintf(minZoomFmt, sizeof(minZoomFmt), "%s", LanguageManager::GetText("MIN_ZOOM_LOCAL_WAYPOINTS_OFF"));
                    else snprintf(minZoomFmt, sizeof(minZoomFmt), "%.2fx", MapRenderState::minZoomForLocalWaypoints);
                    if (CompactSliderFloat("bm_min_zoom", LanguageManager::GetText("MIN_ZOOM_LOCAL_WAYPOINTS"), &MapRenderState::minZoomForLocalWaypoints, 0.0f, 2.0f, 0.0f, minZoomFmt, LanguageManager::GetText("MIN_ZOOM_LOCAL_WAYPOINTS_DESC"), curScale)) {
                        LanguageManager::SaveConfig();
                    }
                    EndSubOptions(curScale);
                }
            }
            if (mDisabled) {
                matchCount++;
                if (DrawSettingRow("bm_disabled_wp", LanguageManager::GetText("SHOW_DISABLED_WAYPOINTS"), LanguageManager::GetText("SHOW_DISABLED_WAYPOINTS"),
                    &MapRenderState::bigMapShowDisabledWaypoints, 0, nullptr, curScale)) {
                    LanguageManager::SaveConfig();
                }
            }
            if (mPreferOw) {
                matchCount++;
                if (DrawSettingRow("bm_prefer_ow", LanguageManager::GetText("PREFER_OVERWORLD_WAYPOINTS"), LanguageManager::GetText("PREFER_OVERWORLD_WAYPOINTS_DESC"),
                    &MapRenderState::preferOverworldWaypoints, 0, &MapRenderState::g_hotkeys.togglePreferOwWaypoints, curScale)) {
                    LanguageManager::SaveConfig();
                }
            }
            if (mGrid) {
                matchCount++;
                if (DrawSettingRow("bm_grid", LanguageManager::GetText("SHOW_CHUNK_GRID"), LanguageManager::GetText("SHOW_CHUNK_GRID"),
                    &MapRenderState::showChunkGrid, 0, nullptr, curScale)) {
                    LanguageManager::SaveConfig();
                }
                if (CompactSliderFloat("bm_grid_w", LanguageManager::GetText("CHUNK_GRID_LINE_WIDTH"), &MapRenderState::chunkGridLineWidth, 0.5f, 4.0f, 1.0f, "%.1fpx", LanguageManager::GetText("CHUNK_GRID_LINE_WIDTH"), curScale)) {
                    LanguageManager::SaveConfig();
                }
            }
            if (mFootsteps) {
                matchCount++;
                if (DrawSettingRow("bm_footsteps", LanguageManager::GetText("SHOW_FOOTSTEPS"), LanguageManager::GetText("SHOW_FOOTSTEPS"),
                    &MapRenderState::showFootsteps, 0, nullptr, curScale)) {
                    LanguageManager::SaveConfig();
                }
            }
            if (mZoomBtns) {
                matchCount++;
                if (DrawSettingRow("bm_zoom_btns", LanguageManager::GetText("SHOW_ZOOM_BUTTONS"), LanguageManager::GetText("SHOW_ZOOM_BUTTONS"),
                    &MapRenderState::showZoomButtons, 0, nullptr, curScale)) {
                    LanguageManager::SaveConfig();
                }
                if (DrawSettingRow("bm_cursor_coords", LanguageManager::GetText("BIGMAP_SHOW_CURSOR_COORDS"), LanguageManager::GetText("BIGMAP_SHOW_CURSOR_COORDS"),
                    &MapRenderState::bigMapShowCursorCoords, 0, nullptr, curScale)) {
                    LanguageManager::SaveConfig();
                }
                if (DrawSettingRow("bm_render_arrow", LanguageManager::GetText("BIGMAP_RENDER_PLAYER_ARROW"), LanguageManager::GetText("BIGMAP_RENDER_PLAYER_ARROW"),
                    &MapRenderState::bigMapRenderPlayerArrow, 0, nullptr, curScale)) {
                    LanguageManager::SaveConfig();
                }
                if (DrawSettingRow("bm_display_zoom", LanguageManager::GetText("BIGMAP_DISPLAY_ZOOM_LEVEL"), LanguageManager::GetText("BIGMAP_DISPLAY_ZOOM_LEVEL"),
                    &MapRenderState::bigMapDisplayZoomLevel, 0, nullptr, curScale)) {
                    LanguageManager::SaveConfig();
                }
                if (DrawSettingRow("bm_display_dist", LanguageManager::GetText("BIGMAP_DISPLAY_DISTANCES"), LanguageManager::GetText("BIGMAP_DISPLAY_DISTANCES"),
                    &MapRenderState::bigMapDisplayDistances, 0, nullptr, curScale)) {
                    LanguageManager::SaveConfig();
                }
                if (MapRenderState::bigMapDisplayDistances) {
                    if (CompactSliderInt("bm_dist_prec", LanguageManager::GetText("BIGMAP_DISTANCE_PRECISION"), &MapRenderState::bigMapDistancePrecision, 0, 2, 1, "%d", LanguageManager::GetText("BIGMAP_DISTANCE_PRECISION"), curScale)) {
                        LanguageManager::SaveConfig();
                    }
                }
                if (DrawSettingRow("bm_hover_biome", LanguageManager::GetText("BIGMAP_SHOW_HOVERED_BIOME"), LanguageManager::GetText("BIGMAP_SHOW_HOVERED_BIOME"),
                    &MapRenderState::bigMapShowHoveredBiome, 0, nullptr, curScale)) {
                    LanguageManager::SaveConfig();
                }
                if (DrawSettingRow("bm_unlimited_zoom_in", LanguageManager::GetText("BIGMAP_UNLIMITED_ZOOM_IN"), LanguageManager::GetText("BIGMAP_UNLIMITED_ZOOM_IN"),
                    &MapRenderState::bigMapUnlimitedZoomIn, 0, nullptr, curScale)) {
                    LanguageManager::SaveConfig();
                }
                if (DrawSettingRow("bm_unlimited_zoom_out", LanguageManager::GetText("BIGMAP_UNLIMITED_ZOOM_OUT"), LanguageManager::GetText("BIGMAP_UNLIMITED_ZOOM_OUT"),
                    &MapRenderState::bigMapUnlimitedZoomOut, 0, nullptr, curScale)) {
                    LanguageManager::SaveConfig();
                }
                if (DrawSettingRow("bm_server_radius", LanguageManager::GetText("BIGMAP_SHOW_SERVER_CHUNK_RADIUS"), LanguageManager::GetText("BIGMAP_SHOW_SERVER_CHUNK_RADIUS"),
                    &SpecialGridManager::showViewDistance, 0, nullptr, curScale)) {
                    LanguageManager::SaveConfig();
                }
                {
                    const char* layerNames[] = {
                        LanguageManager::GetText("BIGMAP_LAYER_NORMAL"),
                        LanguageManager::GetText("BIGMAP_LAYER_TOPO"),
                        LanguageManager::GetText("BIGMAP_LAYER_BIOME")
                    };
                    int curLayer = std::clamp(MapRenderState::bigMapLayerMode, 0, 2);
                    ImGui::SetNextItemWidth(160.0f * curScale);
                    if (ImGui::Combo(LanguageManager::GetText("BIGMAP_LAYER_MODE"), &curLayer, layerNames, 3)) {
                        MapRenderState::bigMapLayerMode = curLayer;
                        MapCacheManager::MarkAllLoadedRegionsDirty();
                        MapRenderState::clearGPUCache.store(true);
                        LanguageManager::SaveConfig();
                    }
                    if (MapRenderState::bigMapLayerMode == 1) {
                        if (CompactSliderInt("bm_topo_max_h", LanguageManager::GetText("BIGMAP_TOPO_MAX_HEIGHT"), &MapRenderState::topoMaxHeight, 64, 320, 192, "%d", LanguageManager::GetText("BIGMAP_TOPO_MAX_HEIGHT"), curScale)) {
                            MapCacheManager::MarkAllLoadedRegionsDirty();
                            MapRenderState::clearGPUCache.store(true);
                            LanguageManager::SaveConfig();
                        }
                    }
                }
                if (DrawSettingRow("bm_cave_top_y", LanguageManager::GetText("BIGMAP_DISPLAY_CAVE_TOP_Y"), LanguageManager::GetText("BIGMAP_DISPLAY_CAVE_TOP_Y"),
                    &MapRenderState::bigMapDisplayCaveTopY, 0, nullptr, curScale)) {
                    LanguageManager::SaveConfig();
                }
            }
            if (mArrow) {
                matchCount++;
                DrawSettingRow("bm_arrow_style", LanguageManager::GetText("ARROW_COLOR"), LanguageManager::GetText("PLAYER_ARROW_SCALE"),
                    nullptr, 2, nullptr, curScale);
                if (IsExpanded("bm_arrow_style") || hasS) {
                    BeginSubOptions("bm_arrow_style_sub", curScale);
                    const char* arrowColors[] = {
                        LanguageManager::GetText("COLOR_RED"), LanguageManager::GetText("COLOR_WHITE"),
                        LanguageManager::GetText("COLOR_GREEN"), LanguageManager::GetText("COLOR_BLUE"),
                        LanguageManager::GetText("COLOR_YELLOW"), LanguageManager::GetText("COLOR_PURPLE"),
                        LanguageManager::GetText("COLOR_BLACK"), LanguageManager::GetText("COLOR_CYAN")
                    };
                    int curArrowCol = std::clamp(MapRenderState::playerArrowColor, 0, 7);
                    ImGui::SetNextItemWidth(160.0f * curScale);
                    if (ImGui::Combo(LanguageManager::GetText("ARROW_COLOR"), &curArrowCol, arrowColors, 8)) {
                        MapRenderState::playerArrowColor = curArrowCol;
                        LanguageManager::SaveConfig();
                    }
                    if (CompactSliderFloat("bm_arrow_scale", LanguageManager::GetText("PLAYER_ARROW_SCALE"), &MapRenderState::playerArrowScale, 0.5f, 2.0f, 1.0f, "%.2fx", LanguageManager::GetText("PLAYER_ARROW_SCALE"), curScale)) {
                        LanguageManager::SaveConfig();
                    }
                    const char* markerStyles[3] = {
                        LanguageManager::GetText("MAIN_ENTITY_AS_ARROW"),
                        LanguageManager::GetText("MAIN_ENTITY_AS_DOT"),
                        LanguageManager::GetText("MAIN_ENTITY_AS_CROSSHAIR")
                    };
                    int curMarker = std::clamp(MapRenderState::mainEntityAs, 0, 2);
                    ImGui::SetNextItemWidth(160.0f * curScale);
                    if (ImGui::Combo(LanguageManager::GetText("MAIN_ENTITY_AS"), &curMarker, markerStyles, 3)) {
                        MapRenderState::mainEntityAs = curMarker;
                        LanguageManager::SaveConfig();
                    }
                    if (CompactSliderFloat("bm_arrow_opacity", LanguageManager::GetText("PLAYER_ARROW_OPACITY"), &MapRenderState::playerArrowOpacity, 0.15f, 1.0f, 1.0f, "%.2f", LanguageManager::GetText("PLAYER_ARROW_OPACITY"), curScale)) {
                        LanguageManager::SaveConfig();
                    }
                    EndSubOptions(curScale);
                }
            }
        }

        // --- 地形与光影 ---
        bool mSlopes   = MatchSettingFilter(f, {
            LanguageManager::GetText("TERRAIN_SLOPES"),
            LanguageManager::GetText("TERRAIN_SLOPES_DEFAULT_2D"),
            LanguageManager::GetText("TERRAIN_SLOPES_DEFAULT_3D"),
            LanguageManager::GetText("TERRAIN_SLOPES_LEGACY"),
            "slope", "3d", "2d", "legacy", "坡度", "浮雕"
        });
        bool mDepth    = MatchSettingFilter(f, { LanguageManager::GetText("TERRAIN_DEPTH"), "depth", "深度" });
        bool mShort    = MatchSettingFilter(f, { LanguageManager::GetText("ADJUST_HEIGHT_SHORT_BLOCKS"), "short", "矮方块" });
        bool mBlockCol = MatchSettingFilter(f, {
            LanguageManager::GetText("BLOCK_COLORS"),
            LanguageManager::GetText("BIOME_COLORS_IN_VANILLA"),
            LanguageManager::GetText("BLOCK_COLORS_ACCURATE"),
            LanguageManager::GetText("BLOCK_COLORS_VANILLA"),
            "block", "color", "biome", "vanilla", "accurate", "方块颜色", "原版"
        });
        bool mLight    = MatchSettingFilter(f, { LanguageManager::GetText("MAP_LIGHTING"), "lighting", "光照" });
        bool mGlass    = MatchSettingFilter(f, { LanguageManager::GetText("DISPLAY_STAINED_GLASS"), "glass", "玻璃" });
        bool mFlowers  = MatchSettingFilter(f, { LanguageManager::GetText("LOAD_FLOWERS"), "flower", "花" });
        bool mKelp     = MatchSettingFilter(f, { SafeLang("SHOW_KELP_ON_MAP", "Show Kelp"), SafeLang("SHOW_KELP_ON_MAP_DESC", "Show underwater kelp/seagrass tint on the map."), "kelp", "seagrass", "海带", "海草" });
        bool mBlend    = MatchSettingFilter(f, { LanguageManager::GetText("BIOME_BLENDING"), "blend", "群系过渡" });
        bool mAnim     = MatchSettingFilter(f, { LanguageManager::GetText("OPENING_ANIMATION"), "animation", "动画" });

        if (mSlopes || mDepth || mShort || mBlockCol || mLight || mGlass || mFlowers || mKelp || mBlend || mAnim) {
            DrawGroupHeader(LanguageManager::GetText("MAP_SHADING_SETTINGS"), curScale);

            if (mSlopes) {
                matchCount++;
                DrawSettingRow("sh_slopes", LanguageManager::GetText("TERRAIN_SLOPES"), LanguageManager::GetText("TERRAIN_SLOPES"),
                    nullptr, 1, nullptr, curScale);
                if (IsExpanded("sh_slopes") || hasS) {
                    BeginSubOptions("sh_slopes_sub", curScale);
                    const char* slopeModes[] = {
                        LanguageManager::GetText("TERRAIN_SLOPES_DEFAULT_2D"),
                        LanguageManager::GetText("TERRAIN_SLOPES_LEGACY"),
                        LanguageManager::GetText("TERRAIN_SLOPES_DEFAULT_3D")
                    };
                    int curSlope = std::clamp(MapRenderState::terrainSlopes, 0, 2);
                    ImGui::SetNextItemWidth(180.0f * curScale);
                    if (ImGui::Combo(LanguageManager::GetText("TERRAIN_SLOPES"), &curSlope, slopeModes, 3)) {
                        MapRenderState::terrainSlopes = curSlope;
                        MapRenderState::clearGPUCache.store(true);
                        g_mapDataUpdated.store(true);
                        LanguageManager::SaveConfig();
                    }
                    EndSubOptions(curScale);
                }
            }
            if (mDepth) {
                matchCount++;
                if (DrawSettingRow("sh_depth", LanguageManager::GetText("TERRAIN_DEPTH"), LanguageManager::GetText("TERRAIN_DEPTH"),
                    &MapRenderState::terrainDepth, 0, nullptr, curScale)) {
                    MapRenderState::clearGPUCache.store(true);
                    g_mapDataUpdated.store(true);
                    LanguageManager::SaveConfig();
                }
            }
            if (mShort) {
                matchCount++;
                if (DrawSettingRow("sh_short", LanguageManager::GetText("ADJUST_HEIGHT_SHORT_BLOCKS"), LanguageManager::GetText("ADJUST_HEIGHT_SHORT_BLOCKS"),
                    &MapRenderState::adjustHeightForShortBlocks, 0, nullptr, curScale)) {
                    MapRenderState::clearGPUCache.store(true);
                    g_mapDataUpdated.store(true);
                    LanguageManager::SaveConfig();
                }
            }
            if (mBlockCol) {
                matchCount++;
                DrawSettingRow("sh_block_col", LanguageManager::GetText("BLOCK_COLORS"), LanguageManager::GetText("BIOME_COLORS_IN_VANILLA"),
                    nullptr, 2, nullptr, curScale);
                if (IsExpanded("sh_block_col") || hasS) {
                    BeginSubOptions("sh_block_col_sub", curScale);
                    const char* modes[] = {
                        LanguageManager::GetText("BLOCK_COLORS_ACCURATE"),
                        LanguageManager::GetText("BLOCK_COLORS_VANILLA")
                    };
                    int curMode = std::clamp(MapRenderState::blockColorMode, 0, 1);
                    ImGui::SetNextItemWidth(180.0f * curScale);
                    if (ImGui::Combo(LanguageManager::GetText("BLOCK_COLORS"), &curMode, modes, 2)) {
                        MapRenderState::blockColorMode = curMode;
                        MapCacheManager::UnlockAllLoadedChunks();
                        MapRenderState::forceRescan.store(true);
                        LanguageManager::SaveConfig();
                    }
                    ImGui::BeginDisabled(MapRenderState::blockColorMode != 1);
                    if (CompactCheckbox(LanguageManager::GetText("BIOME_COLORS_IN_VANILLA"), &MapRenderState::biomeColorsInVanilla, LanguageManager::GetText("BIOME_COLORS_IN_VANILLA"))) {
                        MapCacheManager::UnlockAllLoadedChunks();
                        MapRenderState::forceRescan.store(true);
                        LanguageManager::SaveConfig();
                    }
                    ImGui::EndDisabled();
                    EndSubOptions(curScale);
                }
            }
            if (mLight) {
                matchCount++;
                if (DrawSettingRow("sh_light", LanguageManager::GetText("MAP_LIGHTING"), LanguageManager::GetText("MAP_LIGHTING"),
                    &MapRenderState::mapLighting, 0, nullptr, curScale)) {
                    MapCacheManager::MarkAllLoadedRegionsDirty();
                    g_mapDataUpdated.store(true);
                    LanguageManager::SaveConfig();
                }
            }
            if (mGlass) {
                matchCount++;
                if (DrawSettingRow("sh_glass", LanguageManager::GetText("DISPLAY_STAINED_GLASS"), LanguageManager::GetText("DISPLAY_STAINED_GLASS"),
                    &MapRenderState::displayStainedGlass, 0, nullptr, curScale)) {
                    MapCacheManager::UnlockAllLoadedChunks();
                    MapRenderState::forceRescan.store(true);
                    LanguageManager::SaveConfig();
                }
                if (DrawSettingRow("sh_block_trans", LanguageManager::GetText("BLOCK_TRANSPARENCY"), LanguageManager::GetText("BLOCK_TRANSPARENCY_DESC"),
                    &MapRenderState::blockTransparency, 0, nullptr, curScale)) {
                    MapCacheManager::UnlockAllLoadedChunks();
                    MapRenderState::forceRescan.store(true);
                    LanguageManager::SaveConfig();
                }
                if (DrawSettingRow("sh_redstone", LanguageManager::GetText("DISPLAY_REDSTONE"), LanguageManager::GetText("DISPLAY_REDSTONE_DESC"),
                    &MapRenderState::displayRedstone, 0, nullptr, curScale)) {
                    MapCacheManager::UnlockAllLoadedChunks();
                    MapRenderState::forceRescan.store(true);
                    LanguageManager::SaveConfig();
                }
            }
            if (mFlowers) {
                matchCount++;
                if (DrawSettingRow("sh_flowers", LanguageManager::GetText("LOAD_FLOWERS"), LanguageManager::GetText("LOAD_FLOWERS"),
                    &MapRenderState::loadFlowers, 0, nullptr, curScale)) {
                    MapCacheManager::UnlockAllLoadedChunks();
                    MapRenderState::forceRescan.store(true);
                    LanguageManager::SaveConfig();
                }
            }
            if (mKelp) {
                matchCount++;
                if (DrawSettingRow("sh_kelp", SafeLang("SHOW_KELP_ON_MAP", "Show Kelp"), SafeLang("SHOW_KELP_ON_MAP_DESC", "Show underwater kelp and seagrass tint on the map in Accurate Color mode."),
                    &MapRenderState::showKelpOnMap, 0, nullptr, curScale)) {
                    MapCacheManager::UnlockAllLoadedChunks();
                    MapRenderState::forceRescan.store(true);
                    LanguageManager::SaveConfig();
                }
            }
            if (mBlend) {
                matchCount++;
                if (DrawSettingRow("sh_blend", LanguageManager::GetText("BIOME_BLENDING"), LanguageManager::GetText("BIOME_BLENDING"),
                    &MapRenderState::biomeBlending, 0, nullptr, curScale)) {
                    MapCacheManager::UnlockAllLoadedChunks();
                    MapRenderState::forceRescan.store(true);
                    LanguageManager::SaveConfig();
                }
            }
            if (mAnim) {
                matchCount++;
                if (DrawSettingRow("sh_anim", LanguageManager::GetText("OPENING_ANIMATION"), LanguageManager::GetText("OPENING_ANIMATION"),
                    &MapRenderState::openingAnimation, 0, nullptr, curScale)) {
                    LanguageManager::SaveConfig();
                }
            }
        }

        // --- 数据与缓存 ---
        bool mLoadC   = MatchSettingFilter(f, { LanguageManager::GetText("LOAD_NEW_CHUNKS"), LanguageManager::GetText("LOAD_NEW_CHUNKS_DESC"), "load", "chunk" });
        bool mUpdC    = MatchSettingFilter(f, { LanguageManager::GetText("UPDATE_CHUNKS"), LanguageManager::GetText("UPDATE_CHUNKS_DESC"), "update", "chunk" });
        bool mHmap    = MatchSettingFilter(f, { LanguageManager::GetText("IGNORE_HEIGHTMAPS"), LanguageManager::GetText("IGNORE_HEIGHTMAPS_DESC"), "heightmap" });
        bool mPyramid = MatchSettingFilter(f, {
            LanguageManager::GetText("MULTI_LEVEL_PYRAMID"),
            LanguageManager::GetText("MULTI_LEVEL_PYRAMID_DESC"),
            LanguageManager::GetText("FORCE_FAST_MAP_WRITING"),
            LanguageManager::GetText("SKIP_WORLD_RENDER"),
            "pyramid", "fast", "writing", "skip", "world", "render", "快速写入", "跳过世界渲染"
        });
        bool mCacheOp = MatchSettingFilter(f, {
            LanguageManager::GetText("MAP_WRITING_DISTANCE"),
            LanguageManager::GetText("MAP_WRITING_DISTANCE_DESC"),
            LanguageManager::GetText("MAX_LOADED_REGIONS"),
            LanguageManager::GetText("MAX_LOADED_REGIONS_DESC"),
            LanguageManager::GetText("RELOAD_ALL_REGIONS"),
            LanguageManager::GetText("RELOAD_VIEWED_REGIONS"),
            LanguageManager::GetText("CONVERT_ALL_REGIONS"),
            LanguageManager::GetText("SYNC_WORLD_SAVE_REGIONS"),
            LanguageManager::GetText("CACHE_MEMORY_STATUS"),
            "cache", "reload", "convert", "sync", "save", "region", "缓存", "重载", "存档"
        });

        if (mLoadC || mUpdC || mHmap || mPyramid || mCacheOp) {
            DrawGroupHeader(LanguageManager::GetText("MAP_DATA_CACHE_SETTINGS"), curScale);

            if (mLoadC) {
                matchCount++;
                if (DrawSettingRow("dc_load", LanguageManager::GetText("LOAD_NEW_CHUNKS"), LanguageManager::GetText("LOAD_NEW_CHUNKS_DESC"),
                    &MapRenderState::g_loadNewChunks, 0, nullptr, curScale)) {
                    LanguageManager::SaveConfig();
                }
            }
            if (mUpdC) {
                matchCount++;
                if (DrawSettingRow("dc_update", LanguageManager::GetText("UPDATE_CHUNKS"), LanguageManager::GetText("UPDATE_CHUNKS_DESC"),
                    &MapRenderState::g_updateChunks, 0, nullptr, curScale)) {
                    LanguageManager::SaveConfig();
                }
            }
            if (mHmap) {
                matchCount++;
                if (DrawSettingRow("dc_hmap", LanguageManager::GetText("IGNORE_HEIGHTMAPS"), LanguageManager::GetText("IGNORE_HEIGHTMAPS_DESC"),
                    &MapRenderState::g_ignoreHeightmaps, 0, nullptr, curScale)) {
                    MapCacheManager::UnlockAllLoadedChunks();
                    MapRenderState::forceRescan.store(true);
                    LanguageManager::SaveConfig();
                }
            }
            if (mPyramid) {
                matchCount++;
                if (DrawSettingRow("dc_pyramid", LanguageManager::GetText("MULTI_LEVEL_PYRAMID"), LanguageManager::GetText("MULTI_LEVEL_PYRAMID_DESC"),
                    &MapRenderState::g_multiLevelPyramid, 0, nullptr, curScale)) {
                    MapRenderState::clearGPUCache.store(true);
                    LanguageManager::SaveConfig();
                }
                if (DrawSettingRow("dc_fast_write", LanguageManager::GetText("FORCE_FAST_MAP_WRITING"), LanguageManager::GetText("FORCE_FAST_MAP_WRITING_DESC"),
                    &MapRenderState::forceFastMapWriting, 0, nullptr, curScale)) {
                    LanguageManager::SaveConfig();
                }
                if (DrawSettingRow("dc_skip_world", LanguageManager::GetText("SKIP_WORLD_RENDER"), LanguageManager::GetText("SKIP_WORLD_RENDER_DESC"),
                    &MapRenderState::skipWorldRender, 0, nullptr, curScale)) {
                    LanguageManager::SaveConfig();
                }
            }
            if (mCacheOp) {
                matchCount++;
                DrawSettingRow("dc_tools", LanguageManager::GetText("MAX_LOADED_REGIONS"), LanguageManager::GetText("SYNC_WORLD_SAVE_REGIONS_DESC"),
                    nullptr, 4, nullptr, curScale);
                if (IsExpanded("dc_tools") || hasS) {
                    BeginSubOptions("dc_tools_sub", curScale);
                    char wdFmt[64];
                    if (MapRenderState::g_mapWritingDistance == 0) snprintf(wdFmt, sizeof(wdFmt), "%s", LanguageManager::GetText("ENTITY_HEIGHT_LIMIT_UNLIMITED"));
                    else snprintf(wdFmt, sizeof(wdFmt), "%d Chunks (%dm)", MapRenderState::g_mapWritingDistance, MapRenderState::g_mapWritingDistance * 16);
                    if (CompactSliderInt("dc_wd", LanguageManager::GetText("MAP_WRITING_DISTANCE"), &MapRenderState::g_mapWritingDistance, 0, 32, 0, wdFmt, LanguageManager::GetText("MAP_WRITING_DISTANCE_DESC"), curScale)) {
                        LanguageManager::SaveConfig();
                    }
                    if (CompactSliderInt("dc_max_reg", LanguageManager::GetText("MAX_LOADED_REGIONS"), &MapRenderState::g_maxLoadedRegions, 64, 4096, 512, "%d", LanguageManager::GetText("MAX_LOADED_REGIONS_DESC"), curScale)) {
                        LanguageManager::SaveConfig();
                    }
                    size_t loadedCount = MapCacheManager::GetLoadedRegionCount();
                    bool lockedByOther = MapCacheManager::IsCacheLockedByAnotherProcess();
                    ImGui::TextDisabled(
                        LanguageManager::GetText("CACHE_MEMORY_STATUS"),
                        (int)loadedCount,
                        MapRenderState::g_maxLoadedRegions,
                        lockedByOther ? LanguageManager::GetText("CACHE_LOCK_READONLY") : LanguageManager::GetText("CACHE_LOCK_ACTIVE")
                    );

                    int viewDim = MapRenderState::GetEffectiveViewDimensionId();
                    bool viewIsCave = (viewDim == 1) || (viewDim == 0 && MapRenderState::bigMapOverworldCave);
                    if (ImGui::Button(LanguageManager::GetText("RELOAD_ALL_REGIONS"))) {
                        int cnt = MapCacheManager::ReloadAllRegions();
                        char buf[256];
                        snprintf(buf, sizeof(buf), LanguageManager::GetText("RELOAD_ALL_REGIONS_DONE"), cnt);
                        MapRenderState::g_regionOpStatusText = buf;
                        MapRenderState::g_regionOpStatusTime = std::chrono::steady_clock::now();
                    }
                    ImGui::SameLine();
                    if (ImGui::Button(LanguageManager::GetText("RELOAD_VIEWED_REGIONS"))) {
                        int cnt = MapCacheManager::ReloadViewedRegions(
                            MapRenderState::g_viewedMinRx, MapRenderState::g_viewedMaxRx,
                            MapRenderState::g_viewedMinRz, MapRenderState::g_viewedMaxRz, viewIsCave
                        );
                        char buf[256];
                        snprintf(buf, sizeof(buf), LanguageManager::GetText("RELOAD_VIEWED_REGIONS_DONE"), cnt);
                        MapRenderState::g_regionOpStatusText = buf;
                        MapRenderState::g_regionOpStatusTime = std::chrono::steady_clock::now();
                    }
                    ImGui::SameLine();
                    if (ImGui::Button(LanguageManager::GetText("CONVERT_ALL_REGIONS"))) {
                        std::string newId, newName;
                        int copiedFiles = 0;
                        if (MapCacheManager::ConvertAllRegionsToMap(newId, newName, copiedFiles)) {
                            char buf[256];
                            snprintf(buf, sizeof(buf), LanguageManager::GetText("CONVERT_ALL_REGIONS_DONE"), newName.c_str(), copiedFiles);
                            MapRenderState::g_regionOpStatusText = buf;
                            MapRenderState::g_regionOpStatusTime = std::chrono::steady_clock::now();
                        }
                    }

                    auto syncProg = WorldSaveScanner::GetProgress();
                    if (!syncProg.isScanning) {
                        if (ImGui::Button(LanguageManager::GetText("SYNC_WORLD_SAVE_REGIONS"))) {
                            WorldSaveScanner::StartScan();
                        }
                    } else {
                        char progBuf[128];
                        snprintf(progBuf, sizeof(progBuf), "%d / %d (%.1f%%)", syncProg.processedChunks, syncProg.totalChunks, syncProg.progressFraction * 100.0f);
                        ImGui::ProgressBar(syncProg.progressFraction, ImVec2(240.0f * curScale, 0), progBuf);
                        ImGui::SameLine();
                        if (ImGui::Button(LanguageManager::GetText("SYNC_WORLD_SAVE_CANCEL"))) {
                            WorldSaveScanner::CancelScan();
                        }
                    }
                    if (!syncProg.statusMessage.empty()) {
                        ImGui::TextColored(syncProg.isCompleted ? ImVec4(0.35f, 0.95f, 0.45f, 1.0f) : ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "%s", syncProg.statusMessage.c_str());
                    }
                    if (!MapRenderState::g_regionOpStatusText.empty()) {
                        float elapsed = std::chrono::duration<float>(std::chrono::steady_clock::now() - MapRenderState::g_regionOpStatusTime).count();
                        if (elapsed < 6.0f) ImGui::TextColored(ImVec4(0.35f, 0.95f, 0.45f, 1.0f), "%s", MapRenderState::g_regionOpStatusText.c_str());
                        else MapRenderState::g_regionOpStatusText.clear();
                    }
                    EndSubOptions(curScale);
                }
            }
        }

        // --- 3D 航点 ---
        bool m3d = MatchSettingFilter(f, {
            LanguageManager::GetText("GUI_3D_WAYPOINTS"),
            LanguageManager::GetText("GUI_3D_WAYPOINTS_DESC"),
            LanguageManager::GetText("GUI_3D_NATIVE_BEACONS"),
            LanguageManager::GetText("GUI_3D_LABELS"),
            LanguageManager::GetText("GUI_3D_LABEL_USE_COLOR"),
            LanguageManager::GetText("GUI_3D_AUTO_HIDE_LABEL"),
            LanguageManager::GetText("GUI_3D_AUTO_HIDE_ANGLE_X"),
            LanguageManager::GetText("GUI_3D_AUTO_HIDE_ANGLE_Y"),
            LanguageManager::GetText("GUI_3D_DISTANCE"),
            LanguageManager::GetText("GUI_3D_EDGE_CLAMP"),
            LanguageManager::GetText("GUI_3D_DEATHPOINTS"),
            LanguageManager::GetText("GUI_3D_MIN_DIST"),
            LanguageManager::GetText("GUI_3D_MAX_DIST"),
            LanguageManager::GetText("GUI_3D_SCALE"),
            LanguageManager::GetText("WP_DISTANCE_KM_THRESHOLD"),
            LanguageManager::GetText("WP_DISTANCE_PRECISION"),
            LanguageManager::GetText("WP_OPACITY_ON_MAP"),
            LanguageManager::GetText("WP_CREATE_AT_BOTTOM"),
            "3d", "beacon", "航点", "信标", "km", "opacity", "透明度", "距离", "精度"
        });
        if (m3d) {
            DrawGroupHeader(LanguageManager::GetText("GUI_3D_SETTINGS"), curScale);
            matchCount++;
            if (DrawSettingRow("wp3d_master", LanguageManager::GetText("GUI_3D_WAYPOINTS"), LanguageManager::GetText("GUI_3D_WAYPOINTS_DESC"),
                &MapRenderState::show3DWaypoints, 7, &MapRenderState::g_hotkeys.toggle3DWaypoints, curScale)) {
                LanguageManager::SaveConfig();
            }
            if (IsExpanded("wp3d_master") || hasS) {
                BeginSubOptions("wp3d_sub", curScale);
                if (CompactCheckbox(LanguageManager::GetText("GUI_3D_NATIVE_BEACONS"), &MapRenderState::useNativeBeaconBeams, LanguageManager::GetText("GUI_3D_NATIVE_BEACONS_DESC"))) LanguageManager::SaveConfig();
                if (CompactCheckbox(LanguageManager::GetText("GUI_3D_LABELS"), &MapRenderState::show3DWaypointLabels, LanguageManager::GetText("GUI_3D_LABELS"))) LanguageManager::SaveConfig();
                if (CompactCheckbox(LanguageManager::GetText("GUI_3D_LABEL_USE_COLOR"), &MapRenderState::waypoint3DLabelUseColor, LanguageManager::GetText("GUI_3D_LABEL_USE_COLOR"))) LanguageManager::SaveConfig();
                if (CompactCheckbox(LanguageManager::GetText("GUI_3D_AUTO_HIDE_LABEL"), &MapRenderState::waypoint3DAutoHideLabel, LanguageManager::GetText("GUI_3D_AUTO_HIDE_LABEL"))) LanguageManager::SaveConfig();
                if (MapRenderState::waypoint3DAutoHideLabel) {
                    if (CompactSliderInt("wp3d_hide_ax", LanguageManager::GetText("GUI_3D_AUTO_HIDE_ANGLE_X"), &MapRenderState::waypoint3DAutoHideAngleX, 2, 45, 8, "%d°", LanguageManager::GetText("GUI_3D_AUTO_HIDE_ANGLE_X"), curScale)) LanguageManager::SaveConfig();
                    if (CompactSliderInt("wp3d_hide_ay", LanguageManager::GetText("GUI_3D_AUTO_HIDE_ANGLE_Y"), &MapRenderState::waypoint3DAutoHideAngleY, 2, 45, 8, "%d°", LanguageManager::GetText("GUI_3D_AUTO_HIDE_ANGLE_Y"), curScale)) LanguageManager::SaveConfig();
                }
                if (CompactCheckbox(LanguageManager::GetText("GUI_3D_DISTANCE"), &MapRenderState::show3DWaypointDistance, LanguageManager::GetText("GUI_3D_DISTANCE"))) LanguageManager::SaveConfig();
                if (CompactCheckbox(LanguageManager::GetText("GUI_3D_EDGE_CLAMP"), &MapRenderState::waypoint3DClampToScreen, LanguageManager::GetText("GUI_3D_EDGE_CLAMP_DESC"))) LanguageManager::SaveConfig();
                if (CompactCheckbox(LanguageManager::GetText("GUI_3D_DEATHPOINTS"), &MapRenderState::show3DDeathpoints, LanguageManager::GetText("GUI_3D_DEATHPOINTS"))) LanguageManager::SaveConfig();
                char minDistFmt[64];
                if (MapRenderState::waypoint3DMinDistance == 0) snprintf(minDistFmt, sizeof(minDistFmt), "%s", LanguageManager::GetText("GUI_3D_MAX_DIST_UNLIMITED"));
                else snprintf(minDistFmt, sizeof(minDistFmt), "%d m", MapRenderState::waypoint3DMinDistance);
                if (CompactSliderInt("wp3d_mindist", LanguageManager::GetText("GUI_3D_MIN_DIST"), &MapRenderState::waypoint3DMinDistance, 0, 500, 0, minDistFmt, LanguageManager::GetText("GUI_3D_MIN_DIST"), curScale)) {
                    LanguageManager::SaveConfig();
                }
                char distFmt[64];
                if (MapRenderState::waypoint3DMaxDistance == 0) snprintf(distFmt, sizeof(distFmt), "%s", LanguageManager::GetText("GUI_3D_MAX_DIST_UNLIMITED"));
                else snprintf(distFmt, sizeof(distFmt), "%d m", MapRenderState::waypoint3DMaxDistance);
                if (CompactSliderInt("wp3d_maxdist", LanguageManager::GetText("GUI_3D_MAX_DIST"), &MapRenderState::waypoint3DMaxDistance, 0, 10000, 5000, distFmt, LanguageManager::GetText("GUI_3D_MAX_DIST"), curScale)) {
                    LanguageManager::SaveConfig();
                }
                char kmFmt[64];
                if (MapRenderState::waypointDistanceKmThreshold == 0) snprintf(kmFmt, sizeof(kmFmt), "%s", LanguageManager::GetText("WP_KM_NEVER"));
                else snprintf(kmFmt, sizeof(kmFmt), "%d m", MapRenderState::waypointDistanceKmThreshold);
                if (CompactSliderInt("wp_km_thresh", LanguageManager::GetText("WP_DISTANCE_KM_THRESHOLD"), &MapRenderState::waypointDistanceKmThreshold, 0, 10000, 1000, kmFmt, LanguageManager::GetText("WP_DISTANCE_KM_THRESHOLD"), curScale)) {
                    LanguageManager::SaveConfig();
                }
                if (CompactSliderInt("wp_dist_prec", LanguageManager::GetText("WP_DISTANCE_PRECISION"), &MapRenderState::waypointDistancePrecision, 0, 2, 1, "%d", LanguageManager::GetText("WP_DISTANCE_PRECISION"), curScale)) {
                    LanguageManager::SaveConfig();
                }
                if (CompactSliderFloat("wp_map_opacity", LanguageManager::GetText("WP_OPACITY_ON_MAP"), &MapRenderState::waypointOpacityOnMap, 0.15f, 1.0f, 1.0f, "%.2f", LanguageManager::GetText("WP_OPACITY_ON_MAP"), curScale)) {
                    LanguageManager::SaveConfig();
                }
                if (CompactCheckbox(LanguageManager::GetText("WP_CREATE_AT_BOTTOM"), &MapRenderState::waypointCreateAtBottom, LanguageManager::GetText("WP_CREATE_AT_BOTTOM"))) {
                    LanguageManager::SaveConfig();
                }
                if (CompactSliderFloat("wp3d_scale", LanguageManager::GetText("GUI_3D_SCALE"), &MapRenderState::waypoint3DScale, 0.5f, 2.0f, 1.0f, "%.2fx", LanguageManager::GetText("GUI_3D_SCALE"), curScale)) {
                    LanguageManager::SaveConfig();
                }
                EndSubOptions(curScale);
            }
        }
    }

    inline void RenderMiniMapSection(int& matchCount, float curScale) {
        const char* f = s_searchBuf;
        bool hasS = HasSearch();

        bool mShow   = MatchSettingFilter(f, { LanguageManager::GetText("SHOW_MINIMAP"), "show", "minimap", "小地图" });
        bool mSquare = MatchSettingFilter(f, { LanguageManager::GetText("SQUARE_MINIMAP"), "square", "方形", "形状" });
        bool mRot    = MatchSettingFilter(f, { LanguageManager::GetText("ROTATE_MINIMAP"), "rotate", "旋转" });
        bool mDouble = MatchSettingFilter(f, { LanguageManager::GetText("MINIMAP_DOUBLE_MIN_ZOOM"), LanguageManager::GetText("MINIMAP_DOUBLE_MIN_ZOOM_DESC"), "zoom", "double", "变焦" });
        bool mTrans  = MatchSettingFilter(f, { LanguageManager::GetText("TRANSPARENT_MINIMAP_BG"), LanguageManager::GetText("TRANSPARENT_MINIMAP_BG_DESC"), "transparent", "透明" });
        bool mSlime  = MatchSettingFilter(f, { LanguageManager::GetText("SHOW_SLIME_CHUNKS"), LanguageManager::GetText("SHOW_SLIME_CHUNKS_DESC"), "slime", "史莱姆" });
        bool mLightOv = MatchSettingFilter(f, {
            LanguageManager::GetText("LIGHT_OVERLAY"),
            LanguageManager::GetText("LIGHT_OVERLAY_DESC"),
            LanguageManager::GetText("LIGHT_OVERLAY_TYPE"),
            LanguageManager::GetText("LIGHT_OVERLAY_MIN_LIGHT"),
            LanguageManager::GetText("LIGHT_OVERLAY_MAX_LIGHT"),
            LanguageManager::GetText("LIGHT_OVERLAY_COLOR"),
            "light", "overlay", "光照", "防刷怪", "刷怪", "block light", "sky light"
        });
        bool mWp     = MatchSettingFilter(f, {
            LanguageManager::GetText("SHOW_WAYPOINTS_MINIMAP"),
            LanguageManager::GetText("PREFER_OVERWORLD_WAYPOINTS"),
            LanguageManager::GetText("DECLUTTER_WAYPOINTS"),
            LanguageManager::GetText("RENDER_WAYPOINT_BG"),
            LanguageManager::GetText("SHOW_WAYPOINT_DISTANCE"),
            "waypoint", "路径点", "主世界", "下界"
        });
        bool mDraw   = MatchSettingFilter(f, { LanguageManager::GetText("SHOW_DRAWINGS_MINIMAP"), LanguageManager::GetText("SHOW_DRAWINGS_MINIMAP_DESC"), "drawing", "涂鸦" });
        bool mRadar  = MatchSettingFilter(f, {
            LanguageManager::GetText("SHOW_RADAR"),
            LanguageManager::GetText("ALWAYS_SHOW_NAMETAGS"),
            LanguageManager::GetText("ENTITY_DEPTH"),
            LanguageManager::GetText("ENTITY_HEIGHT_LIMIT"),
            LanguageManager::GetText("ENTITY_ICON_NAME_FALLBACK"),
            LanguageManager::GetText("RADAR_DEPTH_START"),
            LanguageManager::GetText("RADAR_HEIGHT_INDICATORS"),
            LanguageManager::GetText("RADAR_HIGHLIGHT_TAMED"),
            LanguageManager::GetText("RADAR_ITEM_FRAMES"),
            LanguageManager::GetText("RADAR_HIDE_SNEAKING"),
            LanguageManager::GetText("RADAR_HIDE_SPECTATORS"),
            LanguageManager::GetText("RADAR_LATERAL_DISTANCE"),
            LanguageManager::GetText("RADAR_VERTICAL_DISTANCE"),
            LanguageManager::GetText("RADAR_MAX_PLAYERS"),
            LanguageManager::GetText("RADAR_MAX_MOBS"),
            LanguageManager::GetText("RADAR_MAX_ANIMALS"),
            LanguageManager::GetText("RADAR_MAX_VILLAGERS"),
            LanguageManager::GetText("RADAR_MAX_AMBIENT"),
            "sneaking", "spectator", "lateral", "vertical", "潜行", "旁观", "村民", "上限", "范围",
            LanguageManager::GetText("RADAR_OVER_FRAME"),
            LanguageManager::GetText("REVERSE_ENTITY_RADAR"),
            LanguageManager::GetText("UNTAMED_COLOR"),
            LanguageManager::GetText("RADAR_CUSTOM_CATS"),
            LanguageManager::GetText("RADAR_FILTER_INCLUDE"),
            LanguageManager::GetText("RADAR_FILTER_EXCLUDE"),
            "radar", "雷达", "nametag", "tamed", "untamed", "item frame", "展示框", "驯服", "分类"
        });
        bool mComp   = MatchSettingFilter(f, { LanguageManager::GetText("SHOW_COMPASS"), LanguageManager::GetText("COMPASS_SCALE"), "compass", "指南针" });

        if (mShow || mSquare || mRot || mDouble || mTrans || mSlime || mLightOv || mWp || mDraw || mRadar || mComp) {
            DrawGroupHeader(LanguageManager::GetText("MINIMAP_DISPLAY_SETTINGS"), curScale);

            if (mShow) {
                matchCount++;
                if (DrawSettingRow("mm_show", LanguageManager::GetText("SHOW_MINIMAP"), LanguageManager::GetText("SHOW_MINIMAP"),
                    &MapRenderState::showMiniMap, 0, &MapRenderState::g_hotkeys.toggleMinimap, curScale)) {
                    LanguageManager::SaveConfig();
                }
            }
            if (mSquare) {
                matchCount++;
                if (DrawSettingRow("mm_square", LanguageManager::GetText("SQUARE_MINIMAP"), LanguageManager::GetText("SQUARE_MINIMAP"),
                    &MapRenderState::isSquareMap, 0, &MapRenderState::g_hotkeys.toggleMinimapShape, curScale)) {
                    LanguageManager::SaveConfig();
                }
            }
            if (mRot) {
                matchCount++;
                if (DrawSettingRow("mm_rotate", LanguageManager::GetText("ROTATE_MINIMAP"), LanguageManager::GetText("ROTATE_MINIMAP"),
                    &MapRenderState::rotateMiniMap, 0, &MapRenderState::g_hotkeys.toggleMinimapRot, curScale)) {
                    LanguageManager::SaveConfig();
                }
            }
            if (mDouble) {
                matchCount++;
                if (DrawSettingRow("mm_double_zoom", LanguageManager::GetText("MINIMAP_DOUBLE_MIN_ZOOM"), LanguageManager::GetText("MINIMAP_DOUBLE_MIN_ZOOM_DESC"),
                    &MapRenderState::minimapDoubleMinZoom, 0, &MapRenderState::g_hotkeys.toggleDoubleMinZoom, curScale)) {
                    LanguageManager::SaveConfig();
                }
            }
            if (mTrans) {
                matchCount++;
                if (DrawSettingRow("mm_trans_bg", LanguageManager::GetText("TRANSPARENT_MINIMAP_BG"), LanguageManager::GetText("TRANSPARENT_MINIMAP_BG_DESC"),
                    &MapRenderState::transparentMinimapBackground, 0, &MapRenderState::g_hotkeys.toggleTransBg, curScale)) {
                    LanguageManager::SaveConfig();
                }
            }
            if (mSlime) {
                matchCount++;
                if (DrawSettingRow("mm_slime", LanguageManager::GetText("SHOW_SLIME_CHUNKS"), LanguageManager::GetText("SHOW_SLIME_CHUNKS_DESC"),
                    &MapRenderState::showSlimeChunks, 0, &MapRenderState::g_hotkeys.toggleSlimeChunks, curScale)) {
                    LanguageManager::SaveConfig();
                }
            }
            if (mLightOv) {
                matchCount++;
                if (DrawSettingRow("mm_light_ov", LanguageManager::GetText("LIGHT_OVERLAY"), LanguageManager::GetText("LIGHT_OVERLAY_DESC"),
                    &MapRenderState::lightOverlayEnabled, 4, &MapRenderState::g_hotkeys.toggleLightOverlay, curScale)) {
                    g_mapDataUpdated.store(true);
                    MapCacheManager::MarkAllLoadedRegionsDirty();
                    LanguageManager::SaveConfig();
                }
                if (IsExpanded("mm_light_ov") || hasS) {
                    BeginSubOptions("mm_light_ov_sub", curScale);
                    bool changed = false;
                    const char* loTypes[] = {
                        LanguageManager::GetText("LIGHT_OVERLAY_TYPE_BLOCK"),
                        LanguageManager::GetText("LIGHT_OVERLAY_TYPE_SKY"),
                        LanguageManager::GetText("LIGHT_OVERLAY_TYPE_MAX"),
                        LanguageManager::GetText("LIGHT_OVERLAY_TYPE_BOTH")
                    };
                    ImGui::SetNextItemWidth(160.0f * curScale);
                    if (ImGui::Combo(LanguageManager::GetText("LIGHT_OVERLAY_TYPE"), &MapRenderState::lightOverlayType, loTypes, 4)) {
                        changed = true;
                    }
                    ImGui::SetNextItemWidth(160.0f * curScale);
                    if (ImGui::SliderInt(LanguageManager::GetText("LIGHT_OVERLAY_MIN_LIGHT"), &MapRenderState::lightOverlayMinLight, 0, 15)) {
                        if (MapRenderState::lightOverlayMinLight > MapRenderState::lightOverlayMaxLight) {
                            MapRenderState::lightOverlayMaxLight = MapRenderState::lightOverlayMinLight;
                        }
                        changed = true;
                    }
                    ImGui::SetNextItemWidth(160.0f * curScale);
                    if (ImGui::SliderInt(LanguageManager::GetText("LIGHT_OVERLAY_MAX_LIGHT"), &MapRenderState::lightOverlayMaxLight, 0, 15)) {
                        if (MapRenderState::lightOverlayMaxLight < MapRenderState::lightOverlayMinLight) {
                            MapRenderState::lightOverlayMinLight = MapRenderState::lightOverlayMaxLight;
                        }
                        changed = true;
                    }
                    if (ImGui::ColorEdit4(LanguageManager::GetText("LIGHT_OVERLAY_COLOR"), MapRenderState::lightOverlayColor, ImGuiColorEditFlags_AlphaBar)) {
                        changed = true;
                    }
                    if (changed) {
                        g_mapDataUpdated.store(true);
                        MapCacheManager::MarkAllLoadedRegionsDirty();
                        LanguageManager::SaveConfig();
                    }
                    EndSubOptions(curScale);
                }
            }
            if (mWp) {
                matchCount++;
                if (DrawSettingRow("mm_wp", LanguageManager::GetText("SHOW_WAYPOINTS_MINIMAP"), LanguageManager::GetText("SHOW_WAYPOINTS_MINIMAP"),
                    &MapRenderState::showWaypointsOnMinimap, 4, nullptr, curScale)) {
                    LanguageManager::SaveConfig();
                }
                if (IsExpanded("mm_wp") || hasS) {
                    BeginSubOptions("mm_wp_sub", curScale);
                    if (CompactCheckbox(LanguageManager::GetText("SHOW_WAYPOINT_DISTANCE"), &MapRenderState::showWaypointDistance, LanguageManager::GetText("SHOW_WAYPOINT_DISTANCE"))) LanguageManager::SaveConfig();
                    if (CompactCheckbox(LanguageManager::GetText("RENDER_WAYPOINT_BG"), &MapRenderState::renderWaypointBackgrounds, LanguageManager::GetText("RENDER_WAYPOINT_BG"))) LanguageManager::SaveConfig();
                    if (CompactCheckbox(LanguageManager::GetText("DECLUTTER_WAYPOINTS"), &MapRenderState::declutterWaypointLabels, LanguageManager::GetText("DECLUTTER_WAYPOINTS_DESC"))) LanguageManager::SaveConfig();
                    if (CompactCheckbox(LanguageManager::GetText("PREFER_OVERWORLD_WAYPOINTS"), &MapRenderState::preferOverworldWaypoints, LanguageManager::GetText("PREFER_OVERWORLD_WAYPOINTS_DESC"))) LanguageManager::SaveConfig();
                    EndSubOptions(curScale);
                }
            }
            if (mDraw) {
                matchCount++;
                if (DrawSettingRow("mm_drawings", LanguageManager::GetText("SHOW_DRAWINGS_MINIMAP"), LanguageManager::GetText("SHOW_DRAWINGS_MINIMAP_DESC"),
                    &MapRenderState::showDrawingsOnMinimap, 0, nullptr, curScale)) {
                    LanguageManager::SaveConfig();
                }
            }
            if (mRadar) {
                matchCount++;
                if (DrawSettingRow("mm_radar", LanguageManager::GetText("SHOW_RADAR"), LanguageManager::GetText("RADAR_SETTINGS"),
                    &MapRenderState::showRadar, 8, nullptr, curScale)) {
                    LanguageManager::SaveConfig();
                }
                if (IsExpanded("mm_radar") || hasS) {
                    BeginSubOptions("mm_radar_sub", curScale);
                    if (CompactCheckbox(LanguageManager::GetText("RADAR_HEIGHT_INDICATORS"), &MapRenderState::radarHeightIndicators, LanguageManager::GetText("RADAR_HEIGHT_INDICATORS"))) LanguageManager::SaveConfig();
                    if (CompactCheckbox(LanguageManager::GetText("ENTITY_DEPTH"), &MapRenderState::entityDepth, LanguageManager::GetText("ENTITY_DEPTH"))) LanguageManager::SaveConfig();
                    if (CompactSliderFloat("mm_r_depth", LanguageManager::GetText("RADAR_DEPTH_START"), &MapRenderState::radarDepthFadeStart, 1.0f, 30.0f, 1.5f, "%.1f", LanguageManager::GetText("RADAR_DEPTH_START"), curScale)) LanguageManager::SaveConfig();
                    if (CompactCheckbox(LanguageManager::GetText("ALWAYS_SHOW_NAMETAGS"), &MapRenderState::alwaysShowNametags, LanguageManager::GetText("ALWAYS_SHOW_NAMETAGS"))) LanguageManager::SaveConfig();
                    if (CompactCheckbox(LanguageManager::GetText("RADAR_HIGHLIGHT_TAMED"), &MapRenderState::radarHighlightTamed, LanguageManager::GetText("RADAR_HIGHLIGHT_TAMED"))) LanguageManager::SaveConfig();
                    if (CompactCheckbox(LanguageManager::GetText("REVERSE_ENTITY_RADAR"), &MapRenderState::reverseEntityRadar, LanguageManager::GetText("REVERSE_ENTITY_RADAR"))) LanguageManager::SaveConfig();
                    if (CompactCheckbox(LanguageManager::GetText("ENTITY_ICON_NAME_FALLBACK"), &MapRenderState::entityIconNameFallback, LanguageManager::GetText("ENTITY_ICON_NAME_FALLBACK"))) LanguageManager::SaveConfig();
                    if (CompactCheckbox(LanguageManager::GetText("RADAR_ITEM_FRAMES"), &MapRenderState::radarItemFrames, LanguageManager::GetText("RADAR_ITEM_FRAMES"))) LanguageManager::SaveConfig();
                    if (CompactCheckbox(LanguageManager::GetText("RADAR_HIDE_SNEAKING"), &MapRenderState::radarHideSneaking, LanguageManager::GetText("RADAR_HIDE_SNEAKING"))) LanguageManager::SaveConfig();
                    if (CompactCheckbox(LanguageManager::GetText("RADAR_HIDE_SPECTATORS"), &MapRenderState::radarHideSpectators, LanguageManager::GetText("RADAR_HIDE_SPECTATORS"))) LanguageManager::SaveConfig();
                    auto radarLimitFmt = [&](int val, char* buf, size_t sz) {
                        if (val <= 0) snprintf(buf, sz, "%s", LanguageManager::GetText("ENTITY_HEIGHT_LIMIT_UNLIMITED"));
                        else snprintf(buf, sz, "%d", val);
                    };
                    char rf[32];
                    radarLimitFmt(MapRenderState::radarLateralDistance, rf, sizeof(rf));
                    if (CompactSliderInt("mm_rad_lat", LanguageManager::GetText("RADAR_LATERAL_DISTANCE"), &MapRenderState::radarLateralDistance, 0, 256, 0, rf, LanguageManager::GetText("RADAR_LATERAL_DISTANCE"), curScale)) LanguageManager::SaveConfig();
                    radarLimitFmt(MapRenderState::radarVerticalDistance, rf, sizeof(rf));
                    if (CompactSliderInt("mm_rad_vert", LanguageManager::GetText("RADAR_VERTICAL_DISTANCE"), &MapRenderState::radarVerticalDistance, 0, 128, 0, rf, LanguageManager::GetText("RADAR_VERTICAL_DISTANCE"), curScale)) LanguageManager::SaveConfig();
                    radarLimitFmt(MapRenderState::radarMaxPlayers, rf, sizeof(rf));
                    if (CompactSliderInt("mm_rad_max_p", LanguageManager::GetText("RADAR_MAX_PLAYERS"), &MapRenderState::radarMaxPlayers, 0, 200, 0, rf, LanguageManager::GetText("RADAR_MAX_PLAYERS"), curScale)) LanguageManager::SaveConfig();
                    radarLimitFmt(MapRenderState::radarMaxMobs, rf, sizeof(rf));
                    if (CompactSliderInt("mm_rad_max_m", LanguageManager::GetText("RADAR_MAX_MOBS"), &MapRenderState::radarMaxMobs, 0, 200, 0, rf, LanguageManager::GetText("RADAR_MAX_MOBS"), curScale)) LanguageManager::SaveConfig();
                    radarLimitFmt(MapRenderState::radarMaxAnimals, rf, sizeof(rf));
                    if (CompactSliderInt("mm_rad_max_a", LanguageManager::GetText("RADAR_MAX_ANIMALS"), &MapRenderState::radarMaxAnimals, 0, 200, 0, rf, LanguageManager::GetText("RADAR_MAX_ANIMALS"), curScale)) LanguageManager::SaveConfig();
                    radarLimitFmt(MapRenderState::radarMaxVillagers, rf, sizeof(rf));
                    if (CompactSliderInt("mm_rad_max_v", LanguageManager::GetText("RADAR_MAX_VILLAGERS"), &MapRenderState::radarMaxVillagers, 0, 200, 0, rf, LanguageManager::GetText("RADAR_MAX_VILLAGERS"), curScale)) LanguageManager::SaveConfig();
                    radarLimitFmt(MapRenderState::radarMaxAmbient, rf, sizeof(rf));
                    if (CompactSliderInt("mm_rad_max_amb", LanguageManager::GetText("RADAR_MAX_AMBIENT"), &MapRenderState::radarMaxAmbient, 0, 200, 0, rf, LanguageManager::GetText("RADAR_MAX_AMBIENT"), curScale)) LanguageManager::SaveConfig();
                    if (ImGui::ColorEdit4(LanguageManager::GetText("UNTAMED_COLOR"), MapRenderState::untamedColor, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar)) LanguageManager::SaveConfig();
                    char limitBuf[64];
                    if (MapRenderState::entityHeightLimit == 0) snprintf(limitBuf, sizeof(limitBuf), "%s", LanguageManager::GetText("ENTITY_HEIGHT_LIMIT_UNLIMITED"));
                    else snprintf(limitBuf, sizeof(limitBuf), "%d", MapRenderState::entityHeightLimit);
                    if (CompactSliderInt("mm_r_limit", LanguageManager::GetText("ENTITY_HEIGHT_LIMIT"), &MapRenderState::entityHeightLimit, 0, 128, 0, limitBuf, LanguageManager::GetText("ENTITY_HEIGHT_LIMIT"), curScale)) LanguageManager::SaveConfig();
                    const char* overFrameNames[5] = {
                        LanguageManager::GetText("RADAR_OVER_FRAME_OFF"),
                        LanguageManager::GetText("RADAR_OVER_FRAME_ALL"),
                        LanguageManager::GetText("RADAR_OVER_FRAME_HOSTILE"),
                        LanguageManager::GetText("RADAR_OVER_FRAME_PLAYERS"),
                        LanguageManager::GetText("RADAR_OVER_FRAME_TAB")
                    };
                    int curOF = std::clamp(MapRenderState::radarOverFrameMode, 0, 4);
                    ImGui::SetNextItemWidth(170.0f * curScale);
                    if (ImGui::Combo(LanguageManager::GetText("RADAR_OVER_FRAME"), &curOF, overFrameNames, 5)) {
                        MapRenderState::radarOverFrameMode = curOF;
                        LanguageManager::SaveConfig();
                    }
                    ImGui::SetNextItemWidth(220.0f * curScale);
                    if (InputTextWithIME("##RadarFilterIncU", MapRenderState::radarFilterInclude, sizeof(MapRenderState::radarFilterInclude), LanguageManager::GetText("RADAR_FILTER_INCLUDE_HINT"))) LanguageManager::SaveConfig();
                    ImGui::SameLine(); ImGui::Text("%s", LanguageManager::GetText("RADAR_FILTER_INCLUDE"));
                    ImGui::SetNextItemWidth(220.0f * curScale);
                    if (InputTextWithIME("##RadarFilterExcU", MapRenderState::radarFilterExclude, sizeof(MapRenderState::radarFilterExclude), LanguageManager::GetText("RADAR_FILTER_EXCLUDE_HINT"))) LanguageManager::SaveConfig();
                    ImGui::SameLine(); ImGui::Text("%s", LanguageManager::GetText("RADAR_FILTER_EXCLUDE"));

                    ImGui::Spacing();
                    ImGui::Separator();
                    ImGui::Text("%s", LanguageManager::GetText("RADAR_CUSTOM_CATS"));
                    ImGui::SameLine();
                    if (ImGui::SmallButton(LanguageManager::GetText("RADAR_CUSTOM_CAT_ADD"))) {
                        MapRenderState::CustomRadarCategory newCat;
                        snprintf(newCat.name, sizeof(newCat.name), "Rule %zu", MapRenderState::customRadarCategories.size() + 1);
                        MapRenderState::customRadarCategories.push_back(newCat);
                        LanguageManager::SaveConfig();
                    }
                    bool catChanged = false;
                    int removeIdx = -1;
                    int moveUpIdx = -1;
                    int moveDownIdx = -1;
                    for (size_t ci = 0; ci < MapRenderState::customRadarCategories.size(); ++ci) {
                        auto& cat = MapRenderState::customRadarCategories[ci];
                        ImGui::PushID(static_cast<int>(ci));
                        if (ImGui::Checkbox("##en", &cat.enabled)) catChanged = true;
                        ImGui::SameLine();
                        ImGui::SetNextItemWidth(95.0f * curScale);
                        if (InputTextWithIME("##nm", cat.name, sizeof(cat.name), "Name")) catChanged = true;
                        ImGui::SameLine();
                        ImGui::SetNextItemWidth(145.0f * curScale);
                        if (InputTextWithIME("##pt", cat.patterns, sizeof(cat.patterns), "*creeper*, *warden*")) catChanged = true;
                        ImGui::SameLine();
                        if (ImGui::ColorEdit4("##dc", cat.dotColor, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar)) catChanged = true;
                        ImGui::SameLine();
                        if (ImGui::Checkbox(LanguageManager::GetText("RADAR_CAT_ICON"), &cat.showIcon)) catChanged = true;
                        ImGui::SameLine();
                        if (ImGui::Checkbox(LanguageManager::GetText("RADAR_CAT_NAME"), &cat.showName)) catChanged = true;
                        ImGui::SameLine();
                        if (ImGui::SmallButton("^") && ci > 0) moveUpIdx = static_cast<int>(ci);
                        ImGui::SameLine();
                        if (ImGui::SmallButton("v") && ci + 1 < MapRenderState::customRadarCategories.size()) moveDownIdx = static_cast<int>(ci);
                        ImGui::SameLine();
                        if (ImGui::SmallButton("X")) removeIdx = static_cast<int>(ci);
                        ImGui::PopID();
                    }
                    if (moveUpIdx > 0) {
                        std::swap(MapRenderState::customRadarCategories[moveUpIdx], MapRenderState::customRadarCategories[moveUpIdx - 1]);
                        catChanged = true;
                    } else if (moveDownIdx >= 0 && moveDownIdx + 1 < (int)MapRenderState::customRadarCategories.size()) {
                        std::swap(MapRenderState::customRadarCategories[moveDownIdx], MapRenderState::customRadarCategories[moveDownIdx + 1]);
                        catChanged = true;
                    } else if (removeIdx >= 0) {
                        MapRenderState::customRadarCategories.erase(MapRenderState::customRadarCategories.begin() + removeIdx);
                        catChanged = true;
                    }
                    if (catChanged) LanguageManager::SaveConfig();

                    EndSubOptions(curScale);
                }
            }
            if (mComp) {
                matchCount++;
                if (DrawSettingRow("mm_compass", LanguageManager::GetText("SHOW_COMPASS"), LanguageManager::GetText("COMPASS_SCALE"),
                    &MapRenderState::showCompass, 1, nullptr, curScale)) {
                    LanguageManager::SaveConfig();
                }
                if (IsExpanded("mm_compass") || hasS) {
                    BeginSubOptions("mm_compass_sub", curScale);
                    if (CompactSliderFloat("mm_comp_scale", LanguageManager::GetText("COMPASS_SCALE"), &MapRenderState::compassScale, 0.8f, 2.0f, 1.0f, "%.2fx", LanguageManager::GetText("COMPASS_SCALE"), curScale)) {
                        LanguageManager::SaveConfig();
                    }
                    EndSubOptions(curScale);
                }
            }
        }

        // --- 边框与罗盘 ---
        bool mFrame = MatchSettingFilter(f, {
            LanguageManager::GetText("FRAME_AND_COMPASS_SETTINGS"),
            LanguageManager::GetText("MINIMAP_FRAME_STYLE"),
            LanguageManager::GetText("MINIMAP_FRAME_COLOR"),
            LanguageManager::GetText("MINIMAP_OPACITY"),
            LanguageManager::GetText("MINIMAP_OPACITY_DESC"),
            LanguageManager::GetText("COMPASS_LOCATION"),
            LanguageManager::GetText("COMPASS_OVER_WAYPOINTS"),
            LanguageManager::GetText("COMPASS_SHADOW_COLOR"),
            LanguageManager::GetText("NORTH_COMPASS_COLOR_MODE"),
            LanguageManager::GetText("NORTH_COMPASS_CUSTOM_COLOR"),
            LanguageManager::GetText("KEEP_ENLARGED_ROTATION"),
            "frame", "border", "opacity", "compass", "north", "shadow", "边框", "罗盘", "透明度", "指北", "阴影"
        });
        if (mFrame) {
            DrawGroupHeader(LanguageManager::GetText("FRAME_AND_COMPASS_SETTINGS"), curScale);
            matchCount++;
            DrawSettingRow("mm_frame_style", LanguageManager::GetText("MINIMAP_FRAME_STYLE"), LanguageManager::GetText("MINIMAP_FRAME_COLOR"),
                nullptr, 3, nullptr, curScale);
            if (IsExpanded("mm_frame_style") || hasS) {
                BeginSubOptions("mm_frame_style_sub", curScale);
                if (CompactSliderFloat("mm_opacity", LanguageManager::GetText("MINIMAP_OPACITY"), &MapRenderState::miniMapOpacity, 0.15f, 1.0f, 1.0f, "%.2f", LanguageManager::GetText("MINIMAP_OPACITY_DESC"), curScale)) {
                    LanguageManager::SaveConfig();
                }
                const char* frameStyleNames[4] = {
                    LanguageManager::GetText("FRAME_STYLE_DEFAULT"), LanguageManager::GetText("FRAME_STYLE_COLORED_THICK"),
                    LanguageManager::GetText("FRAME_STYLE_COLORED_THIN"), LanguageManager::GetText("FRAME_STYLE_NONE")
                };
                int curStyle = std::clamp(MapRenderState::miniMapFrameStyle, 0, 3);
                ImGui::SetNextItemWidth(170.0f * curScale);
                if (ImGui::Combo(LanguageManager::GetText("MINIMAP_FRAME_STYLE"), &curStyle, frameStyleNames, 4)) {
                    MapRenderState::miniMapFrameStyle = curStyle;
                    LanguageManager::SaveConfig();
                }
                if (MapRenderState::miniMapFrameStyle == 1 || MapRenderState::miniMapFrameStyle == 2) {
                    if (ImGui::ColorEdit4(LanguageManager::GetText("MINIMAP_FRAME_COLOR"), MapRenderState::miniMapFrameColor, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar)) {
                        LanguageManager::SaveConfig();
                    }
                }
                const char* compassLocNames[2] = { LanguageManager::GetText("COMPASS_LOC_ON_MAP"), LanguageManager::GetText("COMPASS_LOC_ON_FRAME") };
                int curLoc = std::clamp(MapRenderState::compassLocation, 0, 1);
                ImGui::SetNextItemWidth(170.0f * curScale);
                if (ImGui::Combo(LanguageManager::GetText("COMPASS_LOCATION"), &curLoc, compassLocNames, 2)) {
                    MapRenderState::compassLocation = curLoc;
                    LanguageManager::SaveConfig();
                }
                if (CompactCheckbox(LanguageManager::GetText("COMPASS_OVER_WAYPOINTS"), &MapRenderState::compassOverWaypoints, LanguageManager::GetText("COMPASS_OVER_WAYPOINTS"))) {
                    LanguageManager::SaveConfig();
                }
                if (ImGui::ColorEdit4(LanguageManager::GetText("COMPASS_SHADOW_COLOR"), MapRenderState::compassShadowColor, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar)) {
                    LanguageManager::SaveConfig();
                }
                const char* northColorNames[3] = {
                    LanguageManager::GetText("NORTH_COLOR_CLASSIC_RED"), LanguageManager::GetText("NORTH_COLOR_FOLLOW_FRAME"), LanguageManager::GetText("NORTH_COLOR_CUSTOM")
                };
                int curMode = std::clamp(MapRenderState::northCompassColorMode, 0, 2);
                ImGui::SetNextItemWidth(170.0f * curScale);
                if (ImGui::Combo(LanguageManager::GetText("NORTH_COMPASS_COLOR_MODE"), &curMode, northColorNames, 3)) {
                    MapRenderState::northCompassColorMode = curMode;
                    LanguageManager::SaveConfig();
                }
                if (MapRenderState::northCompassColorMode == 2) {
                    if (ImGui::ColorEdit4(LanguageManager::GetText("NORTH_COMPASS_CUSTOM_COLOR"), MapRenderState::northCompassCustomColor, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar)) {
                        LanguageManager::SaveConfig();
                    }
                }
                EndSubOptions(curScale);
            }
            if (DrawSettingRow("mm_keep_rot", LanguageManager::GetText("KEEP_ENLARGED_ROTATION"), LanguageManager::GetText("KEEP_ENLARGED_ROTATION_DESC"),
                &MapRenderState::keepEnlargedMinimapRotation, 0, nullptr, curScale)) {
                LanguageManager::SaveConfig();
            }
            if (DrawSettingRow("mm_center_enlarged", LanguageManager::GetText("CENTERED_ENLARGED"), LanguageManager::GetText("CENTERED_ENLARGED_DESC"),
                &MapRenderState::centeredEnlarged, 0, nullptr, curScale)) {
                LanguageManager::SaveConfig();
            }
            if (DrawSettingRow("mm_zoomout_enlarged", LanguageManager::GetText("ZOOMED_OUT_ENLARGED"), LanguageManager::GetText("ZOOMED_OUT_ENLARGED_DESC"),
                &MapRenderState::zoomedOutEnlarged, 0, nullptr, curScale)) {
                LanguageManager::SaveConfig();
            }
        }

        // --- HUD 实时信息栏 ---
        bool mHud = MatchSettingFilter(f, {
            LanguageManager::GetText("MINIMAP_INFO_SETTINGS"),
            LanguageManager::GetText("INFO_SHOW_BG"),
            LanguageManager::GetText("TIME_FORMAT_24H"),
            LanguageManager::GetText("INFO_SHOW_FPS"),
            LanguageManager::GetText("INFO_SHOW_MOON_PHASE"),
            LanguageManager::GetText("INFO_SHOW_REGION_COORDS"),
            "hud", "info", "coord", "biome", "weather", "time", "24h", "light", "chunk", "fps", "moon", "region", "信息", "坐标", "天气", "时间", "24小时", "月相", "区域", "帧率"
        });
        if (mHud) {
            DrawGroupHeader(LanguageManager::GetText("MINIMAP_INFO_SETTINGS"), curScale);
            matchCount++;
            if (DrawSettingRow("mm_info_bg", LanguageManager::GetText("INFO_SHOW_BG"), LanguageManager::GetText("INFO_SHOW_BG"),
                &MapRenderState::infoShowBackground, 0, nullptr, curScale)) LanguageManager::SaveConfig();
            if (DrawSettingRow("mm_info_coords", LanguageManager::GetText("INFO_SHOW_COORDS"), LanguageManager::GetText("INFO_SHOW_COORDS"),
                &MapRenderState::infoShowCoords, 0, nullptr, curScale)) LanguageManager::SaveConfig();
            if (DrawSettingRow("mm_info_nether", LanguageManager::GetText("INFO_SHOW_NETHER_COORDS"), LanguageManager::GetText("INFO_SHOW_NETHER_COORDS"),
                &MapRenderState::infoShowNetherCoords, 0, nullptr, curScale)) LanguageManager::SaveConfig();
            if (DrawSettingRow("mm_info_facing", LanguageManager::GetText("INFO_SHOW_FACING"), LanguageManager::GetText("INFO_SHOW_FACING"),
                &MapRenderState::infoShowFacing, 0, nullptr, curScale)) LanguageManager::SaveConfig();
            if (DrawSettingRow("mm_info_angles", LanguageManager::GetText("INFO_SHOW_ANGLES"), LanguageManager::GetText("INFO_SHOW_ANGLES"),
                &MapRenderState::infoShowAngles, 0, nullptr, curScale)) LanguageManager::SaveConfig();
            if (DrawSettingRow("mm_info_biome", LanguageManager::GetText("INFO_SHOW_BIOME"), LanguageManager::GetText("INFO_SHOW_BIOME"),
                &MapRenderState::infoShowBiome, 0, nullptr, curScale)) LanguageManager::SaveConfig();
            if (DrawSettingRow("mm_info_weather", LanguageManager::GetText("INFO_SHOW_WEATHER"), LanguageManager::GetText("INFO_SHOW_WEATHER"),
                &MapRenderState::infoShowWeather, 0, nullptr, curScale)) LanguageManager::SaveConfig();
            if (DrawSettingRow("mm_info_time", LanguageManager::GetText("INFO_SHOW_TIME"), LanguageManager::GetText("TIME_FORMAT_24H"),
                &MapRenderState::infoShowTime, 1, nullptr, curScale)) LanguageManager::SaveConfig();
            if (IsExpanded("mm_info_time") || hasS) {
                BeginSubOptions("mm_info_time_sub", curScale);
                if (CompactCheckbox(LanguageManager::GetText("TIME_FORMAT_24H"), &MapRenderState::timeFormat24h, LanguageManager::GetText("TIME_FORMAT_24H"))) LanguageManager::SaveConfig();
                EndSubOptions(curScale);
            }
            if (DrawSettingRow("mm_info_light", LanguageManager::GetText("INFO_SHOW_LIGHT"), LanguageManager::GetText("INFO_SHOW_LIGHT"),
                &MapRenderState::infoShowLight, 0, nullptr, curScale)) LanguageManager::SaveConfig();
            if (DrawSettingRow("mm_info_chunk", LanguageManager::GetText("INFO_SHOW_CHUNK_COORDS"), LanguageManager::GetText("INFO_SHOW_CHUNK_COORDS"),
                &MapRenderState::infoShowChunkCoords, 0, nullptr, curScale)) LanguageManager::SaveConfig();
            if (DrawSettingRow("mm_info_dim", LanguageManager::GetText("INFO_SHOW_DIMENSION"), LanguageManager::GetText("INFO_SHOW_DIMENSION"),
                &MapRenderState::infoShowDimension, 0, nullptr, curScale)) LanguageManager::SaveConfig();
            if (DrawSettingRow("mm_info_fps", LanguageManager::GetText("INFO_SHOW_FPS"), LanguageManager::GetText("INFO_SHOW_FPS"),
                &MapRenderState::infoShowFps, 0, nullptr, curScale)) LanguageManager::SaveConfig();
            if (DrawSettingRow("mm_info_moon", LanguageManager::GetText("INFO_SHOW_MOON_PHASE"), LanguageManager::GetText("INFO_SHOW_MOON_PHASE"),
                &MapRenderState::infoShowMoonPhase, 0, nullptr, curScale)) LanguageManager::SaveConfig();
            if (DrawSettingRow("mm_info_region", LanguageManager::GetText("INFO_SHOW_REGION_COORDS"), LanguageManager::GetText("INFO_SHOW_REGION_COORDS"),
                &MapRenderState::infoShowRegionCoords, 0, nullptr, curScale)) LanguageManager::SaveConfig();
            if (DrawSettingRow("mm_hide_under_screen", LanguageManager::GetText("HIDE_MINIMAP_UNDER_SCREEN"), LanguageManager::GetText("HIDE_MINIMAP_UNDER_SCREEN_DESC"),
                &MapRenderState::hideMinimapUnderScreen, 0, nullptr, curScale)) LanguageManager::SaveConfig();
            {
                const char* alignNames[3] = {
                    LanguageManager::GetText("TEXT_ALIGN_LEFT"),
                    LanguageManager::GetText("TEXT_ALIGN_CENTER"),
                    LanguageManager::GetText("TEXT_ALIGN_RIGHT")
                };
                int curAlign = std::clamp(MapRenderState::minimapTextAlign, 0, 2);
                ImGui::SetNextItemWidth(160.0f * curScale);
                if (ImGui::Combo(LanguageManager::GetText("MINIMAP_TEXT_ALIGN"), &curAlign, alignNames, 3)) {
                    MapRenderState::minimapTextAlign = curAlign;
                    LanguageManager::SaveConfig();
                }
            }
        }

        // --- 探索与 HUD 避让 ---
        bool mExp = MatchSettingFilter(f, {
            LanguageManager::GetText("EXPLORATION_SETTINGS"),
            LanguageManager::GetText("PUSHBOX_SETTINGS"),
            LanguageManager::GetText("PUSHBOX_BOSS_HEALTH"),
            LanguageManager::GetText("PUSHBOX_POTION_EFFECTS"),
            LanguageManager::GetText("AUTO_REMOVE_DEATHPOINTS"),
            LanguageManager::GetText("AUTO_REMOVE_DEATHPOINTS_DIST"),
            "death", "enlarge", "pushbox", "boss", "potion", "避让", "探索", "药水", "血条"
        });
        if (mExp) {
            DrawGroupHeader(LanguageManager::GetText("EXPLORATION_SETTINGS"), curScale);
            matchCount++;
            if (DrawSettingRow("mm_auto_death", LanguageManager::GetText("AUTO_REMOVE_DEATHPOINTS"), LanguageManager::GetText("AUTO_REMOVE_DEATHPOINTS"),
                &MapRenderState::autoRemoveDeathpoints, 0, nullptr, curScale)) LanguageManager::SaveConfig();
            if (MapRenderState::autoRemoveDeathpoints) {
                if (CompactSliderInt("mm_auto_death_dist", LanguageManager::GetText("AUTO_REMOVE_DEATHPOINTS_DIST"), &MapRenderState::autoRemoveDeathpointDistance, 2, 32, 6, "%d m", LanguageManager::GetText("AUTO_REMOVE_DEATHPOINTS_DIST"), curScale)) LanguageManager::SaveConfig();
            }
            if (DrawSettingRow("mm_enlarge_toggle", LanguageManager::GetText("ENLARGE_MINIMAP_TOGGLE"), LanguageManager::GetText("ENLARGE_MINIMAP_TOGGLE"),
                &MapRenderState::enlargeMinimapToggle, 0, &MapRenderState::g_hotkeys.enlargeMinimap, curScale)) LanguageManager::SaveConfig();

            const char* pushModes[] = {
                LanguageManager::GetText("PUSHBOX_OFF"),
                LanguageManager::GetText("PUSHBOX_NORMAL"),
                LanguageManager::GetText("PUSHBOX_FULL_WIDTH")
            };
            DrawSettingRow("mm_pushbox", LanguageManager::GetText("PUSHBOX_SETTINGS"), LanguageManager::GetText("PUSHBOX_BOSS_HEALTH_DESC"),
                nullptr, 2, nullptr, curScale);
            if (IsExpanded("mm_pushbox") || hasS) {
                BeginSubOptions("mm_pushbox_sub", curScale);
                int curBoss = std::clamp(MapRenderState::pushboxBossHealth, 0, 2);
                ImGui::SetNextItemWidth(160.0f * curScale);
                if (ImGui::Combo(LanguageManager::GetText("PUSHBOX_BOSS_HEALTH"), &curBoss, pushModes, 3)) {
                    MapRenderState::pushboxBossHealth = curBoss;
                    LanguageManager::SaveConfig();
                }
                int curPot = std::clamp(MapRenderState::pushboxPotionEffects, 0, 2);
                ImGui::SetNextItemWidth(160.0f * curScale);
                if (ImGui::Combo(LanguageManager::GetText("PUSHBOX_POTION_EFFECTS"), &curPot, pushModes, 3)) {
                    MapRenderState::pushboxPotionEffects = curPot;
                    LanguageManager::SaveConfig();
                }
                EndSubOptions(curScale);
            }
        }
    }

    inline void RenderCaveSection(int& matchCount, float curScale) {
        const char* f = s_searchBuf;
        bool hasS = HasSearch();
        bool mCave = MatchSettingFilter(f, {
            LanguageManager::GetText("CAVE_SETTINGS"),
            LanguageManager::GetText("CAVE_MODE_TYPE"),
            LanguageManager::GetText("CAVE_ALLOWED_DIMS"),
            LanguageManager::GetText("CAVE_AUTO_ROOF_SIZE"),
            LanguageManager::GetText("CAVE_DEFAULT_TYPE"),
            LanguageManager::GetText("CAVE_DEPTH"),
            LanguageManager::GetText("CAVE_TOGGLE_TIMER"),
            LanguageManager::GetText("CAVE_TOP_Y"),
            LanguageManager::GetText("CAVE_TOP_Y_MODE"),
            LanguageManager::GetText("CAVE_ZOOM"),
            "cave", "roof", "depth", "top y", "timer", "zoom", "洞穴", "天花板", "深度", "缩放"
        });
        if (!mCave) return;

        DrawGroupHeader(LanguageManager::GetText("CAVE_SETTINGS"), curScale);
        matchCount++;

        const char* caveTypeNames[] = {
            LanguageManager::GetText("CAVE_MODE_OFF"),
            LanguageManager::GetText("CAVE_MODE_LAYERED"),
            LanguageManager::GetText("CAVE_MODE_FULL")
        };

        DrawSettingRow("cave_mode_group", LanguageManager::GetText("CAVE_MODE_TYPE"), LanguageManager::GetText("CAVE_MODE_DESC"),
            nullptr, 4, nullptr, curScale);
        if (IsExpanded("cave_mode_group") || hasS || MapRenderState::settingsActiveTab == (int)MapRenderState::SettingsTab::Cave) {
            BeginSubOptions("cave_mode_sub", curScale);
            int curCaveType = std::clamp(MapRenderState::g_caveModeType, 0, 2);
            ImGui::SetNextItemWidth(200.0f * curScale);
            if (ImGui::Combo(LanguageManager::GetText("CAVE_MODE_TYPE"), &curCaveType, caveTypeNames, 3)) {
                MapRenderState::SetDimensionCaveModeType(MapRenderState::currentDimensionId, curCaveType);
                LanguageManager::SaveConfig();
            }
            if (ImGui::IsItemHovered()) SetDesc(LanguageManager::GetText("CAVE_MODE_DESC"));

            int defCaveType = std::clamp(MapRenderState::g_defaultCaveModeType, 0, 2);
            ImGui::SetNextItemWidth(200.0f * curScale);
            if (ImGui::Combo(LanguageManager::GetText("CAVE_DEFAULT_TYPE"), &defCaveType, caveTypeNames, 3)) {
                int oldDefault = MapRenderState::g_defaultCaveModeType;
                MapRenderState::g_defaultCaveModeType = defCaveType;
                int curDim = MapRenderState::currentDimensionId;
                if (curDim >= 0 && curDim < 3 && (MapRenderState::g_dimCaveModeTypes[curDim] < 0 || MapRenderState::g_dimCaveModeTypes[curDim] == oldDefault)) {
                    MapRenderState::g_dimCaveModeTypes[curDim] = -1;
                    MapRenderState::SyncCaveModeTypeForDimension(curDim);
                }
                LanguageManager::SaveConfig();
            }
            if (ImGui::IsItemHovered()) SetDesc(LanguageManager::GetText("CAVE_DEFAULT_TYPE_DESC"));

            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Palette::TextNormal()), "%s:", LanguageManager::GetText("CAVE_ALLOWED_DIMS"));
            ImGui::SameLine();
            if (CompactCheckbox(LanguageManager::GetText("WP_TAB_OVERWORLD"), &MapRenderState::g_caveAllowedOverworld, LanguageManager::GetText("CAVE_ALLOWED_DIMS_DESC"))) LanguageManager::SaveConfig();
            ImGui::SameLine();
            if (CompactCheckbox(LanguageManager::GetText("WP_TAB_NETHER"), &MapRenderState::g_caveAllowedNether, LanguageManager::GetText("CAVE_ALLOWED_DIMS_DESC"))) LanguageManager::SaveConfig();
            ImGui::SameLine();
            if (CompactCheckbox(LanguageManager::GetText("WP_TAB_END"), &MapRenderState::g_caveAllowedEnd, LanguageManager::GetText("CAVE_ALLOWED_DIMS_DESC"))) LanguageManager::SaveConfig();

            const char* autoRoofOptions[] = {
                LanguageManager::GetText("CAVE_AUTO_ROOF_SMART"), LanguageManager::GetText("CAVE_AUTO_ROOF_OFF"),
                "1x1", "3x3", "5x5", "7x7", "9x9"
            };
            int autoRoofIdx = std::clamp(MapRenderState::g_autoCaveMode + 1, 0, 6);
            ImGui::SetNextItemWidth(200.0f * curScale);
            if (ImGui::Combo(LanguageManager::GetText("CAVE_AUTO_ROOF_SIZE"), &autoRoofIdx, autoRoofOptions, 7)) {
                MapRenderState::g_autoCaveMode = autoRoofIdx - 1;
                LanguageManager::SaveConfig();
            }
            if (ImGui::IsItemHovered()) SetDesc(LanguageManager::GetText("CAVE_AUTO_ROOF_DESC"));
            EndSubOptions(curScale);
        }

        if (DrawSettingRow("cave_legible", LanguageManager::GetText("CAVE_LEGIBLE"), LanguageManager::GetText("CAVE_LEGIBLE_DESC"),
            &MapRenderState::g_legibleCaveMaps, 0, nullptr, curScale)) {
            LanguageManager::SaveConfig();
        }

        DrawSettingRow("cave_params", LanguageManager::GetText("CAVE_DEPTH"), LanguageManager::GetText("CAVE_TOP_Y_DESC"),
            nullptr, 4, nullptr, curScale);
        if (IsExpanded("cave_params") || hasS || MapRenderState::settingsActiveTab == (int)MapRenderState::SettingsTab::Cave) {
            BeginSubOptions("cave_params_sub", curScale);
            if (CompactSliderInt("cave_timer", LanguageManager::GetText("CAVE_TOGGLE_TIMER"), &MapRenderState::g_caveModeToggleTimer, 0, 5000, 1000, "%d ms", LanguageManager::GetText("CAVE_TOGGLE_TIMER_DESC"), curScale)) {
                LanguageManager::SaveConfig();
            }
            const char* topYModes[] = { LanguageManager::GetText("CAVE_TOP_Y_AUTO"), LanguageManager::GetText("CAVE_TOP_Y_MANUAL") };
            int topYModeIdx = MapRenderState::g_caveTopYAuto ? 0 : 1;
            ImGui::SetNextItemWidth(200.0f * curScale);
            if (ImGui::Combo(LanguageManager::GetText("CAVE_TOP_Y_MODE"), &topYModeIdx, topYModes, 2)) {
                MapRenderState::g_caveTopYAuto = (topYModeIdx == 0);
                LanguageManager::SaveConfig();
            }
            if (CompactSliderInt("cave_top_y", LanguageManager::GetText("CAVE_TOP_Y"), &MapRenderState::g_caveTopY, -64, 320, 64, "%d", LanguageManager::GetText("CAVE_TOP_Y_DESC"), curScale)) {
                LanguageManager::SaveConfig();
            }
            if (CompactSliderInt("cave_depth", LanguageManager::GetText("CAVE_DEPTH"), &MapRenderState::g_caveDepth, 1, 64, 30, "%d", LanguageManager::GetText("CAVE_DEPTH_DESC"), curScale)) {
                LanguageManager::SaveConfig();
            }
            if (CompactSliderFloat("cave_zoom", LanguageManager::GetText("CAVE_ZOOM"), &MapRenderState::caveZoom, 1.0f, 3.0f, 1.0f, "%.2fx", LanguageManager::GetText("CAVE_ZOOM_DESC"), curScale)) {
                LanguageManager::SaveConfig();
            }
            if (MapRenderState::g_caveModeActive) {
                ImGui::TextColored(ImVec4(0.35f, 0.95f, 0.40f, 1.0f), "%s (Y=%d)", LanguageManager::GetText("CAVE_ACTIVE"), MapRenderState::g_caveStartY);
            } else {
                ImGui::TextColored(ImVec4(0.6f, 0.6f, 0.6f, 1.0f), "%s", LanguageManager::GetText("CAVE_INACTIVE"));
            }
            EndSubOptions(curScale);
        }
    }

    inline void RenderAnarchySection(int& matchCount, float curScale) {
        const char* f = s_searchBuf;
        bool hasS = HasSearch();
        bool mAn = MatchSettingFilter(f, {
            LanguageManager::GetText("ANARCHY_SETTINGS_TITLE"),
            LanguageManager::GetText("ANARCHY_LIQUID_NEW_CHUNKS_Y0"),
            LanguageManager::GetText("ANARCHY_LIQUID_NEW_CHUNKS_INV"),
            LanguageManager::GetText("ANARCHY_PALETTE_NEW_CHUNKS_INV"),
            LanguageManager::GetText("ANARCHY_OLD_CHUNKS_MODE"),
            LanguageManager::GetText("ANARCHY_OLD_CHUNKS_BLENDED_ENABLE"),
            LanguageManager::GetText("ANARCHY_OLD_BIOMES_SEED"),
            LanguageManager::GetText("ANARCHY_PORTAL_SKIP_RADIUS"),
            LanguageManager::GetText("ANARCHY_HIGHWAYS_MODE"),
            LanguageManager::GetText("ANARCHY_HIGHWAYS_MAIN_AXES"),
            LanguageManager::GetText("ANARCHY_HIGHWAYS_DIAG_AXES"),
            LanguageManager::GetText("ANARCHY_HIGHWAYS_RING_ROADS"),
            LanguageManager::GetText("ANARCHY_HIGHWAYS_DIAMOND_ROADS"),
            LanguageManager::GetText("ANARCHY_HIGHWAYS_GRID_ROADS"),
            LanguageManager::GetText("ANARCHY_LAVA_COLUMNS_MIN_HEIGHT"),
            LanguageManager::GetText("ANARCHY_OBSIDIAN_ROOF_Y"),
            LanguageManager::GetText("ANARCHY_RESCAN_NOW"),
            LanguageManager::GetText("ANARCHY_SAVE_NOW"),
            LanguageManager::GetText("ANARCHY_CLEAR_ALL"),
            LanguageManager::GetText("ANARCHY_CLEAR_CURRENT_DIM"),
            "anarchy", "chunk", "newchunks", "oldchunks", "portal", "highway", "lava", "obsidian", "seed", "无规则", "新区块", "老区块", "传送门", "高速", "公路", "岩浆", "黑曜石"
        });
        if (!mAn) return;

        DrawGroupHeader(LanguageManager::GetText("ANARCHY_SETTINGS_TITLE"), curScale);
        matchCount++;

        if (DrawSettingRow("an_liquid", LanguageManager::GetText("ANARCHY_HEADER_LIQUID_NEW_CHUNKS"), LanguageManager::GetText("ANARCHY_LIQUID_NEW_CHUNKS_ENABLE"),
            &MapRenderState::anarchyLiquidNewChunks, 4, nullptr, curScale)) {
            AnarchyManager::RequestRescan();
            LanguageManager::SaveConfig();
        }
        if (IsExpanded("an_liquid") || hasS) {
            BeginSubOptions("an_liquid_sub", curScale);
            if (CompactCheckbox(LanguageManager::GetText("ANARCHY_LIQUID_NEW_CHUNKS_INV"), &MapRenderState::anarchyLiquidNewChunksInverse, LanguageManager::GetText("ANARCHY_LIQUID_NEW_CHUNKS_INV"))) { AnarchyManager::RequestRescan(); LanguageManager::SaveConfig(); }
            if (CompactCheckbox(LanguageManager::GetText("ANARCHY_LIQUID_NEW_CHUNKS_Y0"), &MapRenderState::anarchyLiquidNewChunksOnlyAboveY0, LanguageManager::GetText("ANARCHY_LIQUID_NEW_CHUNKS_Y0"))) { AnarchyManager::RequestRescan(); LanguageManager::SaveConfig(); }
            ImGui::ColorEdit4(LanguageManager::GetText("ANARCHY_COLOR_NEW_CHUNKS"), MapRenderState::anarchyLiquidNewChunksColor);
            ImGui::ColorEdit4(LanguageManager::GetText("ANARCHY_COLOR_NEW_CHUNKS_INV"), MapRenderState::anarchyLiquidNewChunksInverseColor);
            EndSubOptions(curScale);
        }

        if (DrawSettingRow("an_palette", LanguageManager::GetText("ANARCHY_HEADER_PALETTE_NEW_CHUNKS"), LanguageManager::GetText("ANARCHY_PALETTE_NEW_CHUNKS_ENABLE"),
            &MapRenderState::anarchyPaletteNewChunks, 3, nullptr, curScale)) {
            AnarchyManager::RequestRescan();
            LanguageManager::SaveConfig();
        }
        if (IsExpanded("an_palette") || hasS) {
            BeginSubOptions("an_palette_sub", curScale);
            if (CompactCheckbox(LanguageManager::GetText("ANARCHY_PALETTE_NEW_CHUNKS_INV"), &MapRenderState::anarchyPaletteNewChunksInverse, LanguageManager::GetText("ANARCHY_PALETTE_NEW_CHUNKS_INV"))) { AnarchyManager::RequestRescan(); LanguageManager::SaveConfig(); }
            ImGui::ColorEdit4(LanguageManager::GetText("ANARCHY_COLOR_PALETTE_NEW_CHUNKS"), MapRenderState::anarchyPaletteNewChunksColor);
            ImGui::ColorEdit4(LanguageManager::GetText("ANARCHY_COLOR_PALETTE_NEW_CHUNKS_INV"), MapRenderState::anarchyPaletteNewChunksInverseColor);
            EndSubOptions(curScale);
        }

        if (DrawSettingRow("an_old", LanguageManager::GetText("ANARCHY_HEADER_OLD_CHUNKS"), LanguageManager::GetText("ANARCHY_OLD_CHUNKS_ENABLE"),
            &MapRenderState::anarchyOldChunks, 5, nullptr, curScale)) {
            AnarchyManager::RequestRescan();
            LanguageManager::SaveConfig();
        }
        if (IsExpanded("an_old") || hasS) {
            BeginSubOptions("an_old_sub", curScale);
            if (CompactCheckbox(LanguageManager::GetText("ANARCHY_OLD_CHUNKS_INV"), &MapRenderState::anarchyOldChunksInverse, LanguageManager::GetText("ANARCHY_OLD_CHUNKS_INV"))) { AnarchyManager::RequestRescan(); LanguageManager::SaveConfig(); }
            const char* oldModes[] = {
                LanguageManager::GetText("ANARCHY_OLD_CHUNKS_MODE_CLASSIC"),
                LanguageManager::GetText("ANARCHY_OLD_CHUNKS_MODE_BEDROCK_LEGACY"),
                LanguageManager::GetText("ANARCHY_OLD_CHUNKS_MODE_BEDROCK_2651"),
                LanguageManager::GetText("ANARCHY_OLD_CHUNKS_MODE_MULTI_ERA")
            };
            int curOld = std::clamp(MapRenderState::anarchyOldChunksMode, 0, 3);
            ImGui::SetNextItemWidth(220.0f * curScale);
            if (ImGui::Combo(LanguageManager::GetText("ANARCHY_OLD_CHUNKS_MODE"), &curOld, oldModes, 4)) {
                MapRenderState::anarchyOldChunksMode = curOld;
                AnarchyManager::RequestRescan();
                LanguageManager::SaveConfig();
            }
            if (CompactCheckbox(LanguageManager::GetText("ANARCHY_OLD_CHUNKS_BLENDED_ENABLE"), &MapRenderState::anarchyOldChunksBedrockBlending, LanguageManager::GetText("ANARCHY_OLD_CHUNKS_BLENDED_ENABLE"))) { AnarchyManager::RequestRescan(); LanguageManager::SaveConfig(); }
            ImGui::ColorEdit4(LanguageManager::GetText("ANARCHY_COLOR_OLD_CHUNKS"), MapRenderState::anarchyOldChunksColor);
            ImGui::ColorEdit4(LanguageManager::GetText("ANARCHY_COLOR_OLD_CHUNKS_INV"), MapRenderState::anarchyOldChunksInverseColor);
            if (MapRenderState::anarchyOldChunksBedrockBlending) ImGui::ColorEdit4(LanguageManager::GetText("ANARCHY_COLOR_OLD_CHUNKS_BLENDED"), MapRenderState::anarchyOldChunksBlendedColor);
            EndSubOptions(curScale);
        }

        if (DrawSettingRow("an_old_biomes", LanguageManager::GetText("ANARCHY_HEADER_OLD_BIOMES"), LanguageManager::GetText("ANARCHY_OLD_BIOMES_ENABLE"),
            &MapRenderState::anarchyOldBiomes, 2, nullptr, curScale)) {
            AnarchyManager::RequestRescan();
            LanguageManager::SaveConfig();
        }
        if (IsExpanded("an_old_biomes") || hasS) {
            BeginSubOptions("an_old_biomes_sub", curScale);
            ImGui::ColorEdit4(LanguageManager::GetText("ANARCHY_COLOR_OLD_BIOMES"), MapRenderState::anarchyOldBiomesColor);
            static char seedBuf[64] = "-4172144997902289642";
            ImGui::SetNextItemWidth(220.0f * curScale);
            InputTextWithIME(LanguageManager::GetText("ANARCHY_OLD_BIOMES_SEED"), seedBuf, sizeof(seedBuf));
            if (ImGui::Button(LanguageManager::GetText("ANARCHY_APPLY_SEED"))) {
                try {
                    MapRenderState::anarchyOldBiomesSeed = std::stoll(seedBuf);
                    AnarchyManager::RequestRescan();
                    LanguageManager::SaveConfig();
                } catch (...) {}
            }
            ImGui::SameLine();
            if (ImGui::Button(LanguageManager::GetText("RESET_CLASSIC_SEED"))) {
                MapRenderState::anarchyOldBiomesSeed = -4172144997902289642LL;
                std::snprintf(seedBuf, sizeof(seedBuf), "-4172144997902289642");
                AnarchyManager::RequestRescan();
                LanguageManager::SaveConfig();
            }
            EndSubOptions(curScale);
        }

        if (DrawSettingRow("an_portals", LanguageManager::GetText("ANARCHY_HEADER_PORTALS"), LanguageManager::GetText("ANARCHY_PORTALS_ENABLE"),
            &MapRenderState::anarchyPortals, 1, nullptr, curScale)) {
            AnarchyManager::RequestRescan();
            LanguageManager::SaveConfig();
        }
        if (IsExpanded("an_portals") || hasS) {
            BeginSubOptions("an_portals_sub", curScale);
            ImGui::ColorEdit4(LanguageManager::GetText("ANARCHY_COLOR_PORTALS"), MapRenderState::anarchyPortalsColor);
            EndSubOptions(curScale);
        }

        if (DrawSettingRow("an_portal_skip", LanguageManager::GetText("ANARCHY_HEADER_PORTAL_SKIP"), LanguageManager::GetText("ANARCHY_PORTAL_SKIP_ENABLE"),
            &MapRenderState::anarchyPortalSkip, 2, nullptr, curScale)) {
            AnarchyManager::RequestRescan();
            LanguageManager::SaveConfig();
        }
        if (IsExpanded("an_portal_skip") || hasS) {
            BeginSubOptions("an_portal_skip_sub", curScale);
            if (CompactSliderInt("an_ps_rad", LanguageManager::GetText("ANARCHY_PORTAL_SKIP_RADIUS"), &MapRenderState::anarchyPortalSkipRadius, 3, 16, 6, "%d", LanguageManager::GetText("ANARCHY_PORTAL_SKIP_RADIUS"), curScale)) LanguageManager::SaveConfig();
            ImGui::ColorEdit4(LanguageManager::GetText("ANARCHY_COLOR_PORTAL_SKIP"), MapRenderState::anarchyPortalSkipColor);
            EndSubOptions(curScale);
        }

        if (DrawSettingRow("an_highways", LanguageManager::GetText("ANARCHY_HEADER_HIGHWAYS"), LanguageManager::GetText("ANARCHY_HIGHWAYS_ENABLE"),
            &MapRenderState::anarchyHighways, 8, &MapRenderState::g_hotkeys.toggleHighways, curScale)) {
            LanguageManager::SaveConfig();
        }
        if (IsExpanded("an_highways") || hasS) {
            BeginSubOptions("an_highways_sub", curScale);
            if (CompactCheckbox(LanguageManager::GetText("ANARCHY_HIGHWAYS_DIM_OVERWORLD"), &MapRenderState::anarchyHighwaysDimOverworld, LanguageManager::GetText("ANARCHY_HIGHWAYS_DIM_OVERWORLD"))) LanguageManager::SaveConfig();
            ImGui::SameLine();
            if (CompactCheckbox(LanguageManager::GetText("ANARCHY_HIGHWAYS_DIM_NETHER"), &MapRenderState::anarchyHighwaysDimNether, LanguageManager::GetText("ANARCHY_HIGHWAYS_DIM_NETHER"))) LanguageManager::SaveConfig();
            ImGui::SameLine();
            if (CompactCheckbox(LanguageManager::GetText("ANARCHY_HIGHWAYS_DIM_END"), &MapRenderState::anarchyHighwaysDimEnd, LanguageManager::GetText("ANARCHY_HIGHWAYS_DIM_END"))) LanguageManager::SaveConfig();

            const char* hwModes[] = {
                LanguageManager::GetText("ANARCHY_HIGHWAYS_MODE_PRESET"),
                LanguageManager::GetText("ANARCHY_HIGHWAYS_MODE_SPACED"),
                LanguageManager::GetText("ANARCHY_HIGHWAYS_MODE_CUSTOM")
            };
            int curHw = std::clamp(MapRenderState::anarchyHighwaysMode, 0, 2);
            ImGui::SetNextItemWidth(200.0f * curScale);
            if (ImGui::Combo(LanguageManager::GetText("ANARCHY_HIGHWAYS_MODE"), &curHw, hwModes, 3)) {
                MapRenderState::anarchyHighwaysMode = curHw;
                LanguageManager::SaveConfig();
            }
            if (CompactCheckbox(LanguageManager::GetText("ANARCHY_HIGHWAYS_MAIN_AXES"), &MapRenderState::anarchyHighwaysMainAxes, LanguageManager::GetText("ANARCHY_HIGHWAYS_MAIN_AXES"))) LanguageManager::SaveConfig();
            ImGui::SameLine();
            if (CompactCheckbox(LanguageManager::GetText("ANARCHY_HIGHWAYS_DIAG_AXES"), &MapRenderState::anarchyHighwaysDiagAxes, LanguageManager::GetText("ANARCHY_HIGHWAYS_DIAG_AXES"))) LanguageManager::SaveConfig();
            if (CompactCheckbox(LanguageManager::GetText("ANARCHY_HIGHWAYS_RING_ROADS"), &MapRenderState::anarchyHighwaysRingRoads, LanguageManager::GetText("ANARCHY_HIGHWAYS_RING_ROADS"))) LanguageManager::SaveConfig();
            ImGui::SameLine();
            if (CompactCheckbox(LanguageManager::GetText("ANARCHY_HIGHWAYS_DIAMOND_ROADS"), &MapRenderState::anarchyHighwaysDiamondRoads, LanguageManager::GetText("ANARCHY_HIGHWAYS_DIAMOND_ROADS"))) LanguageManager::SaveConfig();
            ImGui::SameLine();
            if (CompactCheckbox(LanguageManager::GetText("ANARCHY_HIGHWAYS_GRID_ROADS"), &MapRenderState::anarchyHighwaysGridRoads, LanguageManager::GetText("ANARCHY_HIGHWAYS_GRID_ROADS"))) LanguageManager::SaveConfig();

            if (MapRenderState::anarchyHighwaysMode == 1) {
                if (MapRenderState::anarchyHighwaysRingRoads) CompactSliderInt("an_hw_ring", LanguageManager::GetText("ANARCHY_HIGHWAYS_RING_INTERVAL"), &MapRenderState::anarchyHighwaysRingInterval, 100, 20000, 1000, "%d", LanguageManager::GetText("ANARCHY_HIGHWAYS_RING_INTERVAL"), curScale);
                if (MapRenderState::anarchyHighwaysDiamondRoads) CompactSliderInt("an_hw_dia", LanguageManager::GetText("ANARCHY_HIGHWAYS_DIAMOND_INTERVAL"), &MapRenderState::anarchyHighwaysDiamondInterval, 100, 20000, 1000, "%d", LanguageManager::GetText("ANARCHY_HIGHWAYS_DIAMOND_INTERVAL"), curScale);
                if (MapRenderState::anarchyHighwaysGridRoads) CompactSliderInt("an_hw_grid", LanguageManager::GetText("ANARCHY_HIGHWAYS_GRID_SPACING"), &MapRenderState::anarchyHighwaysGridSpacing, 200, 20000, 2000, "%d", LanguageManager::GetText("ANARCHY_HIGHWAYS_GRID_SPACING"), curScale);
            } else if (MapRenderState::anarchyHighwaysMode == 2) {
                ImGui::SetNextItemWidth(220.0f * curScale);
                if (InputTextWithIME(LanguageManager::GetText("ANARCHY_HIGHWAYS_CUSTOM_RINGS"), MapRenderState::anarchyHighwaysCustomRingsStr, sizeof(MapRenderState::anarchyHighwaysCustomRingsStr))) {
                    LanguageManager::SaveConfig();
                }
            }
            if (CompactSliderInt("an_hw_max", LanguageManager::GetText("ANARCHY_HIGHWAYS_MAX_COORD"), &MapRenderState::anarchyHighwaysMaxCoord, 1000, 30000000, 30000000, "%d", LanguageManager::GetText("ANARCHY_HIGHWAYS_MAX_COORD"), curScale)) LanguageManager::SaveConfig();
            if (CompactSliderFloat("an_hw_w", LanguageManager::GetText("ANARCHY_HIGHWAYS_WIDTH"), &MapRenderState::anarchyHighwaysWidth, 1.0f, 6.0f, 2.0f, "%.1f px", LanguageManager::GetText("ANARCHY_HIGHWAYS_WIDTH"), curScale)) LanguageManager::SaveConfig();
            if (CompactCheckbox(LanguageManager::GetText("ANARCHY_HIGHWAYS_SHOW_LABELS"), &MapRenderState::anarchyHighwaysShowLabels, LanguageManager::GetText("ANARCHY_HIGHWAYS_SHOW_LABELS"))) LanguageManager::SaveConfig();
            ImGui::ColorEdit4(LanguageManager::GetText("ANARCHY_HIGHWAYS_COLOR"), MapRenderState::anarchyHighwaysColor);
            ImGui::ColorEdit4(LanguageManager::GetText("ANARCHY_HIGHWAYS_SECONDARY_COLOR"), MapRenderState::anarchyHighwaysSecondaryColor);
            EndSubOptions(curScale);
        }

        if (DrawSettingRow("an_lava", LanguageManager::GetText("ANARCHY_HEADER_LAVA_COLUMNS"), LanguageManager::GetText("ANARCHY_LAVA_COLUMNS_ENABLE"),
            &MapRenderState::anarchyLavaColumns, 4, nullptr, curScale)) {
            AnarchyManager::RequestRescan();
            LanguageManager::SaveConfig();
        }
        if (IsExpanded("an_lava") || hasS) {
            BeginSubOptions("an_lava_sub", curScale);
            if (CompactSliderInt("an_lv_h", LanguageManager::GetText("ANARCHY_LAVA_COLUMNS_MIN_HEIGHT"), &MapRenderState::anarchyLavaColumnsMinHeight, 5, 60, 20, "%d", LanguageManager::GetText("ANARCHY_LAVA_COLUMNS_MIN_HEIGHT"), curScale)) LanguageManager::SaveConfig();
            if (CompactSliderFloat("an_lv_as", LanguageManager::GetText("ANARCHY_LAVA_COLUMNS_ALPHA_SHIFT"), &MapRenderState::anarchyLavaColumnsAlphaShift, 0.0f, 0.5f, 0.1f, "%.2f", LanguageManager::GetText("ANARCHY_LAVA_COLUMNS_ALPHA_SHIFT"), curScale)) LanguageManager::SaveConfig();
            if (CompactSliderFloat("an_lv_st", LanguageManager::GetText("ANARCHY_LAVA_COLUMNS_ALPHA_STEP"), &MapRenderState::anarchyLavaColumnsAlphaStep, 0.005f, 0.05f, 0.01f, "%.3f", LanguageManager::GetText("ANARCHY_LAVA_COLUMNS_ALPHA_STEP"), curScale)) LanguageManager::SaveConfig();
            ImGui::ColorEdit4(LanguageManager::GetText("ANARCHY_COLOR_LAVA_COLUMNS"), MapRenderState::anarchyLavaColumnsColor);
            EndSubOptions(curScale);
        }

        if (DrawSettingRow("an_obs", LanguageManager::GetText("ANARCHY_HEADER_OBSIDIAN_ROOF"), LanguageManager::GetText("ANARCHY_OBSIDIAN_ROOF_ENABLE"),
            &MapRenderState::transparentObsidianRoof, 3, nullptr, curScale)) {
            LanguageManager::SaveConfig();
        }
        if (IsExpanded("an_obs") || hasS) {
            BeginSubOptions("an_obs_sub", curScale);
            if (CompactSliderInt("an_ob_y", LanguageManager::GetText("ANARCHY_OBSIDIAN_ROOF_Y"), &MapRenderState::transparentObsidianRoofY, 64, 256, 128, "%d", LanguageManager::GetText("ANARCHY_OBSIDIAN_ROOF_Y"), curScale)) LanguageManager::SaveConfig();
            if (CompactSliderFloat("an_ob_dk", LanguageManager::GetText("ANARCHY_OBSIDIAN_ROOF_DARKENING"), &MapRenderState::roofObsidianDarkening, 0.2f, 1.0f, 0.6f, "%.2f", LanguageManager::GetText("ANARCHY_OBSIDIAN_ROOF_DARKENING"), curScale)) LanguageManager::SaveConfig();
            if (CompactSliderFloat("an_ob_sn", LanguageManager::GetText("ANARCHY_OBSIDIAN_ROOF_SNOW"), &MapRenderState::roofSnowOpacity, 0.0f, 1.0f, 0.5f, "%.2f", LanguageManager::GetText("ANARCHY_OBSIDIAN_ROOF_SNOW"), curScale)) LanguageManager::SaveConfig();
            EndSubOptions(curScale);
        }

        // 数据持久化与存储操作
        DrawSettingRow("an_data", LanguageManager::GetText("ANARCHY_HEADER_DATA_MGMT"), LanguageManager::GetText("ANARCHY_SAVE_LOAD_DISK"),
            &MapRenderState::anarchySaveLoadToDisk, 1, nullptr, curScale);
        if (IsExpanded("an_data") || hasS) {
            BeginSubOptions("an_data_sub", curScale);
            ImGui::Text(LanguageManager::GetText("ANARCHY_HIGHLIGHT_STATS"),
                AnarchyManager::GetHighlightCount(0), AnarchyManager::GetHighlightCount(1), AnarchyManager::GetHighlightCount(2));
            if (ImGui::Button(LanguageManager::GetText("ANARCHY_RESCAN_NOW"))) AnarchyManager::RequestRescan();
            ImGui::SameLine();
            if (ImGui::Button(LanguageManager::GetText("ANARCHY_SAVE_NOW"))) AnarchyManager::SaveHighlights();
            ImGui::SameLine();
            if (ImGui::Button(LanguageManager::GetText("ANARCHY_CLEAR_CURRENT_DIM"))) {
                AnarchyManager::ClearHighlights(MapRenderState::currentDimensionId);
                AnarchyManager::RequestRescan();
            }
            ImGui::SameLine();
            if (ImGui::Button(LanguageManager::GetText("ANARCHY_CLEAR_ALL"))) {
                AnarchyManager::ClearHighlights(-1);
                AnarchyManager::RequestRescan();
            }
            EndSubOptions(curScale);
        }
    }

    inline void RenderGeneralSection(int& matchCount, float curScale) {
        const char* f = s_searchBuf;
        bool mScale = MatchSettingFilter(f, { LanguageManager::GetText("GLOBAL_UI_SCALE"), "scale", "ui", "缩放" });
        bool mLang  = MatchSettingFilter(f, { LanguageManager::GetText("LANG_SELECT"), "language", "lang", "语言" });
        bool mTpCmd = MatchSettingFilter(f, {
            LanguageManager::GetText("TELEPORT_COMMAND_TEMPLATE"),
            LanguageManager::GetText("ALLOW_MAP_TELEPORT"),
            LanguageManager::GetText("IGNORE_MAP_LOCKS"),
            LanguageManager::GetText("TELEPORT_DIM_CMD_TEMPLATE"),
            LanguageManager::GetText("TELEPORT_PLAYER_CMD_TEMPLATE"),
            LanguageManager::GetText("PARTIAL_Y_TELEPORT"),
            LanguageManager::GetText("PARTIAL_Y_OFFSET"),
            "teleport", "command", "tp", "lock", "传送", "命令", "锁", "偏移"
        });
        bool mFont  = MatchSettingFilter(f, { SafeLang("UI_FONT_SELECT", "UI Font"), SafeLang("UI_FONT_DESC", "Select UI font"), "font", "pixel", "minecraft", "字体", "像素" });
        bool mForceUnicode = MatchSettingFilter(f, { SafeLang("UI_FORCE_UNICODE", "Force Unicode Font"), SafeLang("UI_FORCE_UNICODE_DESC", "Force English and ASCII characters to use GNU Unifont."), "unicode", "unifont", "mojang", "强制", "英文" });
        bool mClickSound = MatchSettingFilter(f, { SafeLang("UI_CLICK_SOUND", "UI Click Sound"), SafeLang("UI_CLICK_SOUND_DESC", "Play vanilla click sound when interacting with UI controls"), "sound", "click", "audio", "音效", "点击", "嗒" });

        if (mScale || mLang || mTpCmd || mFont || mForceUnicode || mClickSound) {
            DrawGroupHeader(SafeLang("SETTINGS_TAB_GENERAL", "General"), curScale);

            if (mTpCmd) {
                matchCount++;
                if (CompactCheckbox(LanguageManager::GetText("ALLOW_MAP_TELEPORT"), &MapRenderState::allowMapTeleport, LanguageManager::GetText("ALLOW_MAP_TELEPORT_DESC"))) {
                    LanguageManager::SaveConfig();
                }
                if (CompactCheckbox(LanguageManager::GetText("IGNORE_MAP_LOCKS"), &MapRenderState::ignoreMapLocks, LanguageManager::GetText("IGNORE_MAP_LOCKS_DESC"))) {
                    LanguageManager::SaveConfig();
                }
                ImGui::SetNextItemWidth(260.0f * curScale);
                if (InputTextWithIME("##TpCmdTemplate", MapRenderState::teleportDefaultCommand, sizeof(MapRenderState::teleportDefaultCommand), "/tp @s {x} {y} {z}")) {
                    LanguageManager::SaveConfig();
                }
                ImGui::SameLine();
                ImGui::Text("%s", LanguageManager::GetText("TELEPORT_COMMAND_TEMPLATE"));
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("%s", LanguageManager::GetText("TELEPORT_COMMAND_TEMPLATE_DESC"));
                }
                ImGui::SetNextItemWidth(260.0f * curScale);
                if (InputTextWithIME("##TpDimCmdTemplate", MapRenderState::teleportDefaultCommandDimension, sizeof(MapRenderState::teleportDefaultCommandDimension), "/execute in {d} run tp @s {x} {y} {z}")) {
                    LanguageManager::SaveConfig();
                }
                ImGui::SameLine();
                ImGui::Text("%s", LanguageManager::GetText("TELEPORT_DIM_CMD_TEMPLATE"));
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("%s", LanguageManager::GetText("TELEPORT_DIM_CMD_TEMPLATE_DESC"));
                }
                ImGui::SetNextItemWidth(260.0f * curScale);
                if (InputTextWithIME("##TpPlayerCmdTemplate", MapRenderState::teleportDefaultCommandPlayer, sizeof(MapRenderState::teleportDefaultCommandPlayer), "/tp @s {name}")) {
                    LanguageManager::SaveConfig();
                }
                ImGui::SameLine();
                ImGui::Text("%s", LanguageManager::GetText("TELEPORT_PLAYER_CMD_TEMPLATE"));
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("%s", LanguageManager::GetText("TELEPORT_PLAYER_CMD_TEMPLATE_DESC"));
                }
                if (CompactCheckbox(LanguageManager::GetText("PARTIAL_Y_TELEPORT"), &MapRenderState::partialYTeleportation, LanguageManager::GetText("PARTIAL_Y_TELEPORT_DESC"))) {
                    LanguageManager::SaveConfig();
                }
                if (MapRenderState::partialYTeleportation) {
                    if (CompactSliderFloat("tp_y_offset", LanguageManager::GetText("PARTIAL_Y_OFFSET"), &MapRenderState::partialYOffset, -10.0f, 10.0f, 0.0f, "%.1f", LanguageManager::GetText("PARTIAL_Y_OFFSET"), curScale)) {
                        LanguageManager::SaveConfig();
                    }
                }
            }

            if (mScale) {
                matchCount++;
                // 拖动或输入期间仅更新预览值，松手/确认后再应用 globalUIScale，防止面板即时缩放导致控件抽搐
                static float s_pendingUIScale = 1.0f;
                static bool s_uiScaleDragging = false;
                static bool s_uiScaleEditing = false;
                auto applyScale = [&](float val) {
                    float rounded = std::round(std::clamp(val, 0.5f, 2.5f) * 100.0f) / 100.0f;
                    MapRenderState::globalUIScale = rounded;
                    s_pendingUIScale = rounded;
                    s_uiScaleDragging = false;
                    s_uiScaleEditing = false;
                    LanguageManager::SaveConfig();
                };
                if (!s_uiScaleDragging && !s_uiScaleEditing) {
                    s_pendingUIScale = MapRenderState::globalUIScale;
                }
                float optimalScale = MapRenderState::GetOptimalUIScale(ImGui::GetIO().DisplaySize.y);
                float availW = ImGui::GetContentRegionAvail().x;
                float btnSize = ImGui::GetFrameHeight();
                float sliderW = std::clamp(availW * 0.28f, 90.0f * curScale, 160.0f * curScale);
                float inputW = 54.0f * curScale;
                const char* scaleLabel = SafeLang("GLOBAL_UI_SCALE", "Global UI Scale");
                const char* scaleDesc  = SafeLang("RESET_OPTIMAL_SCALE", "Reset to optimal UI scale");

                ImGui::PushID("gen_ui_scale");
                ImGui::SetNextItemWidth(sliderW);
                ImGui::SliderFloat("##sl", &s_pendingUIScale, 0.5f, 2.5f, "%.2fx");
                s_uiScaleDragging = ImGui::IsItemActive();
                if (ImGui::IsItemHovered()) SetDesc(scaleDesc);
                if (ImGui::IsItemDeactivatedAfterEdit()) {
                    applyScale(s_pendingUIScale);
                }

                ImGui::SameLine(0.0f, 4.0f * curScale);
                if (ImGui::ArrowButton("##dec", ImGuiDir_Left)) {
                    applyScale(MapRenderState::globalUIScale - 0.05f);
                }
                if (ImGui::IsItemHovered()) SetDesc("-0.05x");

                ImGui::SameLine(0.0f, 2.0f * curScale);
                ImGui::SetNextItemWidth(inputW);
                bool enterPressed = ImGui::InputFloat("##in", &s_pendingUIScale, 0.0f, 0.0f, "%.2f", ImGuiInputTextFlags_EnterReturnsTrue);
                s_uiScaleEditing = ImGui::IsItemActive();
                if (ImGui::IsItemHovered()) SetDesc(scaleDesc);
                if (enterPressed || ImGui::IsItemDeactivatedAfterEdit()) {
                    applyScale(s_pendingUIScale);
                }

                ImGui::SameLine(0.0f, 2.0f * curScale);
                if (ImGui::ArrowButton("##inc", ImGuiDir_Right)) {
                    applyScale(MapRenderState::globalUIScale + 0.05f);
                }
                if (ImGui::IsItemHovered()) SetDesc("+0.05x");

                ImGui::SameLine(0.0f, 4.0f * curScale);
                if (ImGui::Button("\u21BA##rst", ImVec2(btnSize, btnSize))) {
                    applyScale(optimalScale);
                }
                if (ImGui::IsItemHovered()) SetDesc(SafeLang("RESET", "Reset"));
                ImGui::SameLine();
                ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Palette::TextNormal()), "%s", scaleLabel);
                if (ImGui::IsItemHovered()) SetDesc(scaleDesc);
                ImGui::PopID();
            }
            if (mLang) {
                matchCount++;
                std::string previewName = LanguageManager::g_currentLanguage;
                for (const auto& p : LanguageManager::g_availableLanguages) {
                    if (p.first == LanguageManager::g_currentLanguage) {
                        previewName = p.second;
                        break;
                    }
                }
                ImGui::SetNextItemWidth(200.0f * curScale);
                if (ImGui::BeginCombo(SafeLang("LANG_SELECT", "Language"), previewName.c_str())) {
                    for (const auto& p : LanguageManager::g_availableLanguages) {
                        bool isSel = (p.first == LanguageManager::g_currentLanguage);
                        if (ImGui::Selectable(p.second.c_str(), isSel)) {
                            LanguageManager::g_currentLanguage = p.first;
                            LanguageManager::LoadLanguage(p.first);
                            LanguageManager::SaveConfig();
                        }
                        if (isSel && ImGui::IsItemClicked(ImGuiMouseButton_Left)) {
                            SuppressClickSoundThisFrame();
                        }
                        if (isSel) ImGui::SetItemDefaultFocus();
                    }
                    ImGui::EndCombo();
                }
                if (ImGui::IsItemHovered()) SetDesc(SafeLang("LANG_SELECT", "Select display language"));
            }
            if (mFont) {
                matchCount++;
                const char* fontModes[] = {
                    SafeLang("UI_FONT_MINECRAFT", "Minecraft Pixel Font"),
                    SafeLang("UI_FONT_SYSTEM", "System Default Font")
                };
                int curFont = std::clamp(MapRenderState::uiFontMode, 0, 1);
                ImGui::SetNextItemWidth(200.0f * curScale);
                if (ImGui::Combo(SafeLang("UI_FONT_SELECT", "UI Font"), &curFont, fontModes, 2)) {
                    MapRenderState::uiFontMode = curFont;
                    LanguageManager::SaveConfig();
                }
                if (ImGui::IsItemHovered()) SetDesc(SafeLang("UI_FONT_DESC", "Uses pixel font from mods/ChiyanMap/fonts/ (falls back to system font if missing)."));
                if (curFont == 0) {
                    ImGui::SameLine();
                    if (g_loadedPixelFont) {
                        ImGui::TextColored(ImVec4(0.38f, 0.84f, 0.35f, 1.0f), "(%s)", g_loadedPixelFontName.c_str());
                    } else {
                        ImGui::TextColored(ImVec4(0.95f, 0.72f, 0.30f, 1.0f), "%s", SafeLang("UI_FONT_PIXEL_MISSING", "(Fallback: embedded font missing)"));
                    }
                }
            }
            if (mForceUnicode) {
                matchCount++;
                if (DrawSettingRow(
                    "gen_force_unicode",
                    SafeLang("UI_FORCE_UNICODE", "Force Unicode Font"),
                    SafeLang("UI_FORCE_UNICODE_DESC", "Force English and ASCII characters to use gnu-unifont-16px-square.ttf instead of Mojang-Regular.ttf."),
                    &MapRenderState::forceUnicodeFont,
                    0,
                    nullptr,
                    curScale
                )) {
                    LanguageManager::SaveConfig();
                }
            }
            if (mClickSound) {
                matchCount++;
                if (DrawSettingRow(
                    "gen_click_sound",
                    SafeLang("UI_CLICK_SOUND", "UI Click Sound"),
                    SafeLang("UI_CLICK_SOUND_DESC", "Play vanilla click sound when clicking UI buttons and switches (hotkeys are silent)."),
                    &MapRenderState::uiClickSound,
                    0,
                    nullptr,
                    curScale
                )) {
                    LanguageManager::SaveConfig();
                }
            }
        }

        // 复用 DatabaseManager::RenderSettingsCategory (SQLite / FPS 限制 / 跨维度换算 / 备份)
        DatabaseManager::RenderSettingsCategory(matchCount, s_searchBuf, curScale);
    }

    inline void RenderHotkeysSection(int& matchCount, float curScale) {
        if (MapRenderState::g_listeningHotkey == nullptr) {
            ::ChiyanMap::Input::SyncHotkeysFromNative();
        }
        auto defaults = MapRenderState::HotkeyBindings::Defaults();

        struct HkItem {
            const char* id;
            const char* langKey;
            MapRenderState::Hotkey* ptr;
            MapRenderState::Hotkey def;
            bool allowClear;
        };

        const std::vector<HkItem> list = {
            { "hk_bigmap",     "HOTKEY_OPEN_BIGMAP",             &MapRenderState::g_hotkeys.openBigMap,              defaults.openBigMap,              false },
            { "hk_wpmgr",      "HOTKEY_OPEN_WPMGR",              &MapRenderState::g_hotkeys.openWaypointMgr,         defaults.openWaypointMgr,         true  },
            { "hk_death",      "HOTKEY_OPEN_DEATH_MGR",          &MapRenderState::g_hotkeys.openDeathPointMgr,       defaults.openDeathPointMgr,       true  },
            { "hk_minimap",    "HOTKEY_TOGGLE_MINIMAP",          &MapRenderState::g_hotkeys.toggleMinimap,           defaults.toggleMinimap,           true  },
            { "hk_shape",      "HOTKEY_TOGGLE_SHAPE",            &MapRenderState::g_hotkeys.toggleMinimapShape,      defaults.toggleMinimapShape,      true  },
            { "hk_rot",        "HOTKEY_TOGGLE_ROTATION",         &MapRenderState::g_hotkeys.toggleMinimapRot,        defaults.toggleMinimapRot,        true  },
            { "hk_ent",        "HOTKEY_HOLD_ENTITIES",           &MapRenderState::g_hotkeys.holdEntities,            defaults.holdEntities,            true  },
            { "hk_seed",       "HOTKEY_TOGGLE_SEEDMAP",          &MapRenderState::g_hotkeys.toggleSeedMap,           defaults.toggleSeedMap,           true  },
            { "hk_enlarge",    "HOTKEY_ENLARGE_MINIMAP",         &MapRenderState::g_hotkeys.enlargeMinimap,          defaults.enlargeMinimap,          true  },
            { "hk_center",     "HOTKEY_CENTER_CAMERA",           &MapRenderState::g_hotkeys.centerCamera,            defaults.centerCamera,            true  },
            { "hk_export",     "HOTKEY_SELECT_EXPORT_AREA",      &MapRenderState::g_hotkeys.selectExportArea,        defaults.selectExportArea,        true  },
            { "hk_slime",      "HOTKEY_TOGGLE_SLIME_CHUNKS",     &MapRenderState::g_hotkeys.toggleSlimeChunks,       defaults.toggleSlimeChunks,       true  },
            { "hk_light_ov",   "HOTKEY_TOGGLE_LIGHT_OVERLAY",    &MapRenderState::g_hotkeys.toggleLightOverlay,      defaults.toggleLightOverlay,      true  },
            { "hk_bm_zin",     "HOTKEY_BIGMAP_ZOOM_IN",          &MapRenderState::g_hotkeys.bigMapZoomIn,            defaults.bigMapZoomIn,            true  },
            { "hk_bm_zout",    "HOTKEY_BIGMAP_ZOOM_OUT",         &MapRenderState::g_hotkeys.bigMapZoomOut,           defaults.bigMapZoomOut,           true  },
            { "hk_bm_dim",     "HOTKEY_TOGGLE_BIGMAP_DIM",       &MapRenderState::g_hotkeys.toggleBigMapDimension,   defaults.toggleBigMapDimension,   true  },
            { "hk_wpset",      "HOTKEY_SWITCH_WAYPOINT_SET",     &MapRenderState::g_hotkeys.switchWaypointSet,       defaults.switchWaypointSet,       true  },
            { "hk_hw",         "HOTKEY_TOGGLE_HIGHWAYS",         &MapRenderState::g_hotkeys.toggleHighways,          defaults.toggleHighways,          true  },
            { "hk_anarchy",    "HOTKEY_TOGGLE_ANARCHY_SETTINGS", &MapRenderState::g_hotkeys.toggleAnarchySettings,   defaults.toggleAnarchySettings,   true  },
            { "hk_draw",       "HOTKEY_TOGGLE_DRAWING_MODE",     &MapRenderState::g_hotkeys.toggleDrawingMode,       defaults.toggleDrawingMode,       true  },
            { "hk_dblzoom",    "HOTKEY_TOGGLE_DOUBLE_ZOOM",      &MapRenderState::g_hotkeys.toggleDoubleMinZoom,     defaults.toggleDoubleMinZoom,     true  },
            { "hk_transbg",    "HOTKEY_TOGGLE_TRANS_BG",         &MapRenderState::g_hotkeys.toggleTransBg,           defaults.toggleTransBg,           true  },
            { "hk_z_in",       "HOTKEY_MINIMAP_ZOOM_IN",         &MapRenderState::g_hotkeys.minimapZoomIn,           defaults.minimapZoomIn,           true  },
            { "hk_z_out",      "HOTKEY_MINIMAP_ZOOM_OUT",        &MapRenderState::g_hotkeys.minimapZoomOut,          defaults.minimapZoomOut,          true  },
            { "hk_pref_ow",    "HOTKEY_TOGGLE_PREFER_OW_WP",     &MapRenderState::g_hotkeys.togglePreferOwWaypoints, defaults.togglePreferOwWaypoints, true  },
            { "hk_quick_wp",   "HOTKEY_QUICK_CREATE_WAYPOINT",   &MapRenderState::g_hotkeys.quickCreateWaypoint,     defaults.quickCreateWaypoint,     true  },
            { "hk_vd",         "HOTKEY_TOGGLE_VIEW_DIST",        &MapRenderState::g_hotkeys.toggleViewDistance,      defaults.toggleViewDistance,      true  },
            { "hk_sd",         "HOTKEY_TOGGLE_SIM_DIST",         &MapRenderState::g_hotkeys.toggleSimulationDistance,defaults.toggleSimulationDistance,true  },
            { "hk_hideui",     "HOTKEY_TOGGLE_BIGMAP_UI",        &MapRenderState::g_hotkeys.toggleBigMapUI,          defaults.toggleBigMapUI,          true  },
            { "hk_follow",     "HOTKEY_TOGGLE_FOLLOW_PLAYER",    &MapRenderState::g_hotkeys.toggleFollowPlayer,      defaults.toggleFollowPlayer,      true  },
            { "hk_3dwp",       "HOTKEY_TOGGLE_3D_WAYPOINTS",     &MapRenderState::g_hotkeys.toggle3DWaypoints,       defaults.toggle3DWaypoints,       true  }
        };

        // 撤销逻辑
        if (MapRenderState::g_hotkeyUndoRequested.exchange(false) && s_hkUndo.valid) {
            for (auto& c : s_hkUndo.changes) {
                if (c.target) *c.target = c.prevValue;
            }
            s_hkUndo.valid = false;
            s_hkStatusText = LanguageManager::GetText("HOTKEY_STATUS_UNDONE");
            s_hkStatusTime = 3.0f;
            s_hkStatusColor = ImVec4(0.4f, 0.7f, 1.0f, 1.0f);
            LanguageManager::SaveConfig();
        }
        if (s_hkStatusTime > 0.0f) s_hkStatusTime -= ImGui::GetIO().DeltaTime;

        DrawGroupHeader(LanguageManager::GetText("HOTKEY_SETTINGS_TITLE"), curScale);

        if (s_hkStatusTime > 0.0f && !s_hkStatusText.empty()) {
            ImGui::TextColored(s_hkStatusColor, "%s", s_hkStatusText.c_str());
        }

        const char* hint = SafeLang("SETTINGS_HK_ROW_HINT", "Click key column to rebind; right-click to clear.");
        for (const auto& item : list) {
            const char* name = LanguageManager::GetText(item.langKey);
            std::string kn = GetHotkeyName(*item.ptr);
            if (!MatchSettingFilter(s_searchBuf, { name, item.langKey, kn.c_str() })) continue;
            matchCount++;
            DrawSettingRow(item.id, name, hint, nullptr, 0, item.ptr, curScale, &item.def);
        }
    }

    // =========================================================================
    // 主渲染入口：Lamium 风格统一双栏设置面板
    // =========================================================================
    inline void RenderUnifiedSettingsPanel() {
        MigrateLegacyFlags();
        if (!MapRenderState::showUnifiedSettings) return;

        ImGuiIO& io = ImGui::GetIO();
        float curScale = std::clamp(MapRenderState::globalUIScale, 0.5f, 2.5f);
        float dispW = io.DisplaySize.x;
        float dispH = io.DisplaySize.y;

        // Ctrl+F 聚焦搜索框 (ImGui 端兜底，与 WndProc 互补)
        if (MapRenderState::g_listeningHotkey == nullptr &&
            io.KeyCtrl && !io.KeyShift && !io.KeyAlt &&
            ImGui::IsKeyPressed(ImGuiKey_F, false)) {
            MapRenderState::settingsFocusSearchRequested = true;
        }

        // Tab 键循环切换主分类 (非文本输入且未在按键监听时)
        if (!io.WantTextInput && MapRenderState::g_listeningHotkey == nullptr &&
            ImGui::IsKeyPressed(ImGuiKey_Tab, false)) {
            int cur = MapRenderState::settingsActiveTab;
            int dir = io.KeyShift ? -1 : 1;
            if (cur >= 0 && cur <= 6) {
                MapRenderState::settingsActiveTab = (cur + dir + 7) % 7;
            } else {
                MapRenderState::settingsActiveTab = 0;
            }
        }

        // 半透明全屏暗化背景层
        ImDrawList* bgDL = ImGui::GetBackgroundDrawList();
        bgDL->AddRectFilled(ImVec2(0, 0), ImVec2(dispW, dispH), Palette::BgDimmed());

        // 面板尺寸 (自适应屏幕比例，接近截图的宽阔浮窗)
        float winW = std::clamp(dispW * 0.94f, 640.0f * curScale, 1280.0f * curScale);
        float winH = std::clamp(dispH * 0.90f, 400.0f * curScale, 820.0f * curScale);
        ImGui::SetNextWindowPos(ImVec2((dispW - winW) * 0.5f, (dispH - winH) * 0.5f), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(winW, winH), ImGuiCond_Always);

        PushPanelTheme(curScale);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));

        ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                                 ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                                 ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar |
                                 ImGuiWindowFlags_NoScrollWithMouse;

        if (ImGui::Begin("##ChiyanMapUnifiedSettings", nullptr, flags)) {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            ImVec2 winPos = ImGui::GetWindowPos();
            ImVec2 winSz  = ImGui::GetWindowSize();

            float headerH = 38.0f * curScale;
            float footerDescH = 34.0f * curScale;
            float footerHintH = 26.0f * curScale;
            float footerTotalH = footerDescH + footerHintH;
            float sidebarW = std::clamp(winSz.x * 0.23f, 150.0f * curScale, 230.0f * curScale);
            float bodyH = std::max(winSz.y - headerH - footerTotalH, 100.0f * curScale);

            // ---------------- 1. 顶栏 ----------------
            dl->AddRectFilled(winPos, ImVec2(winPos.x + winSz.x, winPos.y + headerH), Palette::HeaderBg());
            dl->AddLine(ImVec2(winPos.x, winPos.y + headerH), ImVec2(winPos.x + winSz.x, winPos.y + headerH), Palette::BorderInner(), 1.0f);

            // 模组名 + 版本号
            float titleY = winPos.y + (headerH - ImGui::GetTextLineHeight()) * 0.5f;
            float titleX = winPos.x + 14.0f * curScale;
            dl->AddText(ImVec2(titleX, titleY), Palette::TextBright(), kModDisplayName);
            float nameW = ImGui::CalcTextSize(kModDisplayName).x;
            dl->AddText(ImVec2(titleX + nameW + 6.0f * curScale, titleY), Palette::TextMuted(), kModVersionStr);

            // 右侧：搜索框 + 关闭按钮
            const char* closeLabel = SafeLang("SETTINGS_CLOSE_ESC", "Close (Esc)");
            float closeW = std::max(ImGui::CalcTextSize(closeLabel).x + 22.0f * curScale, 90.0f * curScale);
            float btnH = 24.0f * curScale;
            float closeX = winPos.x + winSz.x - closeW - 10.0f * curScale;
            float ctrlY  = winPos.y + (headerH - btnH) * 0.5f;

            float clearW = HasSearch() ? (btnH + 4.0f * curScale) : 0.0f;
            float searchW = std::clamp(winSz.x * 0.36f, 160.0f * curScale, 340.0f * curScale);
            float searchX = closeX - searchW - clearW - 10.0f * curScale;

            ImGui::SetCursorScreenPos(ImVec2(searchX, ctrlY));
            if (MapRenderState::settingsFocusSearchRequested) {
                ImGui::SetKeyboardFocusHere();
                MapRenderState::settingsFocusSearchRequested = false;
            }
            ImGui::SetNextItemWidth(searchW);
            InputTextWithIME("##UnifiedSearch", s_searchBuf, sizeof(s_searchBuf), SafeLang("SETTINGS_SEARCH_PLACEHOLDER", "Search  Ctrl+F"));

            if (HasSearch()) {
                ImGui::SetCursorScreenPos(ImVec2(searchX + searchW + 4.0f * curScale, ctrlY));
                if (ImGui::Button("x##ClearUnifiedSearch", ImVec2(btnH, btnH))) {
                    s_searchBuf[0] = '\0';
                }
            }

            ImGui::SetCursorScreenPos(ImVec2(closeX, ctrlY));
            if (ImGui::Button(closeLabel, ImVec2(closeW, btnH))) {
                MapRenderState::CloseUnifiedSettings();
            }

            // ---------------- 2. 左侧导航栏 ----------------
            ImVec2 sbMin(winPos.x, winPos.y + headerH);
            ImVec2 sbMax(winPos.x + sidebarW, winPos.y + headerH + bodyH);
            dl->AddRectFilled(sbMin, sbMax, Palette::SidebarBg());
            dl->AddLine(ImVec2(sbMax.x, sbMin.y), ImVec2(sbMax.x, sbMax.y), Palette::BorderInner(), 1.0f);

            ImGui::SetCursorScreenPos(ImVec2(sbMin.x, sbMin.y + 4.0f * curScale));
            if (ImGui::BeginChild("##UnifiedSidebar", ImVec2(sidebarW, bodyH - 4.0f * curScale), false)) {
                int tab = MapRenderState::settingsActiveTab;
                if (DrawSidebarItem("tab_all",      SafeLang("SETTINGS_TAB_ALL", "All"),                 tab == 0, -1, curScale)) MapRenderState::settingsActiveTab = 0;
                if (DrawSidebarItem("tab_bigmap",   SafeLang("SETTINGS_TAB_BIGMAP", "Big Map"),          tab == 1, -1, curScale)) MapRenderState::settingsActiveTab = 1;
                if (DrawSidebarItem("tab_minimap",  SafeLang("SETTINGS_TAB_MINIMAP", "Minimap"),         tab == 2, -1, curScale)) MapRenderState::settingsActiveTab = 2;
                if (DrawSidebarItem("tab_cave",     SafeLang("SETTINGS_TAB_CAVE", "Cave"),               tab == 3, -1, curScale)) MapRenderState::settingsActiveTab = 3;
                if (DrawSidebarItem("tab_grids",    SafeLang("SETTINGS_TAB_GRIDS", "Special Grids"),     tab == 4, -1, curScale)) MapRenderState::settingsActiveTab = 4;
                if (DrawSidebarItem("tab_anarchy",  SafeLang("SETTINGS_TAB_ANARCHY", "Anarchy"),         tab == 5, -1, curScale)) MapRenderState::settingsActiveTab = 5;
                if (DrawSidebarItem("tab_general",  SafeLang("SETTINGS_TAB_GENERAL", "General"),         tab == 6, -1, curScale)) MapRenderState::settingsActiveTab = 6;

                ImGui::Spacing();
                ImGui::Separator();
                ImGui::Spacing();

                // 快捷入口 (参考截图底部区域)
                if (DrawSidebarItem("qk_hotkeys", SafeLang("SETTINGS_QUICK_HOTKEYS", "Hotkeys"), tab == 7, -1, curScale, true)) {
                    MapRenderState::settingsActiveTab = 7;
                }
                if (DrawSidebarItem("qk_waypoints", SafeLang("SETTINGS_QUICK_WAYPOINTS", "Waypoints"), tab == 8, WaypointManager::GetWaypointCount(), curScale, true)) {
                    MapRenderState::settingsActiveTab = 8;
                }
                if (DrawSidebarItem("qk_deathpoints", SafeLang("SETTINGS_QUICK_DEATHPOINTS", "Death Points"), tab == 9, DeathPointManager::GetDeathPointCount(), curScale, true)) {
                    MapRenderState::settingsActiveTab = 9;
                }
                if (DrawSidebarItem("qk_multiworld", SafeLang("SETTINGS_QUICK_MULTIWORLD", "Worlds"), tab == 10, -1, curScale, true)) {
                    MapRenderState::settingsActiveTab = 10;
                }
                if (DrawSidebarItem("qk_hud_layout", SafeLang("SETTINGS_QUICK_HUD_LAYOUT", "HUD Layout"), false, -1, curScale, true)) {
                    int prevTab = MapRenderState::settingsActiveTab;
                    MapRenderState::CloseUnifiedSettings();
                    MapRenderState::settingsReturnOnClose = true;
                    MapRenderState::settingsReturnTab = prevTab;
                    MapRenderState::showBigMap = false;
                    MapRenderState::showMiniMapPosSettings = true;
                }
                if (DrawSidebarItem("qk_seedmap", SafeLang("SETTINGS_QUICK_SEEDMAP", "Seed Map"), false, -1, curScale, true)) {
                    int prevTab = MapRenderState::settingsActiveTab;
                    MapRenderState::CloseUnifiedSettings();
                    MapRenderState::settingsReturnOnClose = true;
                    MapRenderState::settingsReturnTab = prevTab;
                    MapRenderState::showSeedMap = true;
                }
            }
            ImGui::EndChild();

            // ---------------- 3. 右侧表头栏 (集成管理器分页时隐藏表头以获得完整空间) ----------------
            float contentX = sbMax.x + 1.0f;
            float contentW = winSz.x - sidebarW - 1.0f;
            bool isIntegratedManager = (MapRenderState::settingsActiveTab >= 8 && MapRenderState::settingsActiveTab <= 10);
            float rstBtnH = ImGui::GetTextLineHeight() + 8.0f * curScale;
            float colHdrH = isIntegratedManager ? 0.0f : std::max(30.0f * curScale, rstBtnH + 6.0f * curScale);
            ImVec2 chMin(contentX, winPos.y + headerH);
            ImVec2 chMax(winPos.x + winSz.x, chMin.y + colHdrH);
            if (!isIntegratedManager) {
                dl->AddRectFilled(chMin, chMax, IM_COL32(28, 32, 34, 220));
                dl->AddLine(ImVec2(chMin.x, chMax.y), ImVec2(chMax.x, chMax.y), Palette::BorderInner(), 1.0f);

                float chTextY = chMin.y + (colHdrH - ImGui::GetTextLineHeight()) * 0.5f;
                float alignRightX = (s_lastRowMaxX > chMin.x + 120.0f * curScale && s_lastRowMaxX <= chMax.x)
                    ? s_lastRowMaxX
                    : (chMax.x - 4.0f * curScale);
                dl->AddText(ImVec2(chMin.x + 12.0f * curScale, chTextY), Palette::TextMuted(), SafeLang("SETTINGS_COL_FEATURE", "Feature"));
                dl->AddText(ImVec2(alignRightX - s_lastColStateOffset * curScale, chTextY), Palette::TextMuted(), SafeLang("SETTINGS_COL_STATE", "State"));
                dl->AddText(ImVec2(alignRightX - s_lastColKeyOffset * curScale, chTextY), Palette::TextMuted(), SafeLang("SETTINGS_COL_KEY", "Key"));

                // 居中“全部重置”按钮 (高度随字体行高自适应，避免底部裁剪)
                const char* resetAllText = SafeLang("RESET_ALL_SETTINGS", "Reset All");
                float rstBtnW = std::max(ImGui::CalcTextSize(resetAllText).x + 28.0f * curScale, 96.0f * curScale);
                ImGui::SetCursorScreenPos(ImVec2(chMin.x + (contentW - rstBtnW) * 0.5f, chMin.y + (colHdrH - rstBtnH) * 0.5f));
                ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f * curScale, 2.0f * curScale));
                if (ImGui::Button(resetAllText, ImVec2(rstBtnW, rstBtnH))) {
                    ImGui::OpenPopup("ConfirmResetModal##Unified");
                }
                ImGui::PopStyleVar();
            }

            if (ImGui::BeginPopupModal("ConfirmResetModal##Unified", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
                ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.3f, 1.0f), "%s", LanguageManager::GetText("CONFIRM_RESET_TITLE"));
                ImGui::Separator();
                ImGui::Spacing();
                ImGui::Text("%s", LanguageManager::GetText("CONFIRM_RESET_PROMPT"));
                ImGui::Spacing();
                ImGui::Separator();
                ImGui::Spacing();

                float bW = 130.0f * curScale;
                PushOreButtonStyle(OreButtonKind::Danger);
                if (ImGui::Button(LanguageManager::GetText("RESET_SCOPE_ALL"), ImVec2(bW, 0))) {
                    MapRenderState::ResetAllSettingsToDefaults();
                    LanguageManager::SaveConfig();
                    ImGui::CloseCurrentPopup();
                }
                PopOreButtonStyle();
                ImGui::SameLine();
                if (ImGui::Button(LanguageManager::GetText("RESET_SCOPE_CURRENT"), ImVec2(bW, 0))) {
                    int tab = MapRenderState::settingsActiveTab;
                    if (tab == 1) MapRenderState::ResetBigMapSettingsToDefaults();
                    else if (tab == 2) MapRenderState::ResetMiniMapSettingsToDefaults();
                    else if (tab == 7) MapRenderState::g_hotkeys = MapRenderState::HotkeyBindings::Defaults();
                    else MapRenderState::ResetAllSettingsToDefaults();
                    LanguageManager::SaveConfig();
                    ImGui::CloseCurrentPopup();
                }
                ImGui::SameLine();
                if (ImGui::Button(LanguageManager::GetText("WP_CANCEL"), ImVec2(bW * 0.7f, 0))) {
                    ImGui::CloseCurrentPopup();
                }
                ImGui::EndPopup();
            }

            // ---------------- 4. 右侧可滚动设置列表 / 集成管理器内容 ----------------
            s_hoveredDesc.clear();
            float listY = chMax.y + 1.0f;
            float listH = std::max(bodyH - colHdrH - 1.0f, 60.0f * curScale);
            ImGui::SetCursorScreenPos(ImVec2(contentX + 6.0f * curScale, listY + 2.0f * curScale));
            if (isIntegratedManager) {
                if (ImGui::BeginChild("##UnifiedEmbeddedManager", ImVec2(contentW - 10.0f * curScale, listH - 4.0f * curScale), false)) {
                    int tab = MapRenderState::settingsActiveTab;
                    if (tab == 8) {
                        RenderImGuiWaypointUI(true);
                    } else if (tab == 9) {
                        RenderImGuiDeathPointUI(true);
                    } else if (tab == 10) {
                        RenderMapSelectionModal(true);
                    }
                }
                ImGui::EndChild();
            } else if (ImGui::BeginChild("##UnifiedContentScroll", ImVec2(contentW - 10.0f * curScale, listH - 4.0f * curScale), false)) {
                int matchCount = 0;
                int tab = MapRenderState::settingsActiveTab;
                bool showAll = (tab == 0) || HasSearch();

                if (showAll || tab == 1) RenderBigMapSection(matchCount, curScale);
                if (showAll || tab == 2) RenderMiniMapSection(matchCount, curScale);
                if (showAll || tab == 3) RenderCaveSection(matchCount, curScale);
                if (showAll || tab == 4) SpecialGridManager::RenderSettingsCategory(matchCount, s_searchBuf, curScale);
                if (showAll || tab == 5) RenderAnarchySection(matchCount, curScale);
                if (showAll || tab == 6) RenderGeneralSection(matchCount, curScale);
                if (tab == 7 || (HasSearch() && tab == 0)) RenderHotkeysSection(matchCount, curScale);

                if (HasSearch() && matchCount == 0) {
                    ImGui::Spacing();
                    ImGui::TextColored(ImVec4(0.95f, 0.65f, 0.25f, 1.0f), "%s", LanguageManager::GetText("SEARCH_NO_RESULTS"));
                    if (ImGui::Button(LanguageManager::GetText("CLEAR_SEARCH"))) {
                        s_searchBuf[0] = '\0';
                    }
                }
                ImGui::Spacing();
            }
            if (!isIntegratedManager) {
                ImGui::EndChild();
            }

            // ---------------- 5. 底部双层信息栏 ----------------
            ImVec2 fdMin(winPos.x, winPos.y + winSz.y - footerTotalH);
            ImVec2 fdMax(winPos.x + winSz.x, fdMin.y + footerDescH);
            ImVec2 fhMin(winPos.x, fdMax.y);
            ImVec2 fhMax(winPos.x + winSz.x, winPos.y + winSz.y);

            dl->AddRectFilled(fdMin, fdMax, Palette::FooterBg());
            dl->AddLine(fdMin, ImVec2(fdMax.x, fdMin.y), Palette::BorderOuter(), 1.0f);
            const char* descText = s_hoveredDesc.empty()
                ? SafeLang("SETTINGS_DESC_DEFAULT", "Hover or click a setting to see details.")
                : s_hoveredDesc.c_str();
            dl->PushClipRect(fdMin, ImVec2(fdMax.x - 10.0f * curScale, fdMax.y), true);
            dl->AddText(ImVec2(fdMin.x + 12.0f * curScale, fdMin.y + (footerDescH - ImGui::GetTextLineHeight()) * 0.5f), Palette::TextNormal(), descText);
            dl->PopClipRect();

            dl->AddRectFilled(fhMin, fhMax, Palette::FooterBg());
            dl->AddLine(fhMin, ImVec2(fhMax.x, fhMin.y), Palette::BorderInner(), 1.0f);
            dl->AddText(
                ImVec2(fhMin.x + 12.0f * curScale, fhMin.y + (footerHintH - ImGui::GetTextLineHeight()) * 0.5f),
                Palette::TextMuted(),
                SafeLang("SETTINGS_FOOTER_HINTS", "Click: Toggle/Expand  |  Key: Rebind  |  Scroll: List  |  Tab: Category  |  Ctrl+F: Search")
            );
        }
        ImGui::End();
        ImGui::PopStyleVar();
        PopPanelTheme();
    }

} // namespace UnifiedSettingsUI
