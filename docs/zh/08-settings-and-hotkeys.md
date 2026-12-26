# 快捷键、设置与性能调优指南

[English](../en/08-settings-and-hotkeys.md) | **简体中文** | [返回文档首页](../README_zh.md)

ChiyanMap 提供了极其丰富的可定制性。无论是按键习惯、界面视觉、多语言界面，还是底层磁盘 I/O 写入吞吐与显卡帧率，均可在设置系统中细致调节。

---

## 1. 快捷键重绑定系统（Hotkeys）

在全屏大地图点击齿轮图标，切换到 **快捷键设置（Hotkeys）** 面板：

### 1.1 极简按键监听
- 点击任意功能对应的按键按钮，按钮将变更为高亮等待状态（`[请按下任意按键...]`）；
- 直接在物理键盘上按下你想要绑定的按键即可完成修改，配置即刻存盘生效。
- 按下 **`Esc`** 可随时取消本次重绑。
- 若需清除该热键，可点击右侧的重置/禁用图标。

### 1.2 组合键支持（Modifiers）
系统不仅支持单键（如 `M`, `U`, `N`），更完整支持 Windows 复合修饰键：
- 例如可自由组合为：`Ctrl + M`、`Shift + Alt + W`、`Ctrl + Shift + F` 等。
- 系统在底层采用无冲突物理键位扫描技术（`ReadPhysicalKeyState`），在输入文字时智能避让，在游戏激烈对战中极速响应。

### 1.3 快捷键修改撤销（Ctrl+Z）
如果不小心把关键热键改乱，在快捷键设置面板中直接按下 **`Ctrl + Z`**，系统将自动撤销刚才的重绑操作，恢复上一次的有效键位。

### 1.4 原版键位注册（推荐）
ChiyanMap 会把全部快捷键注册到 LeviLamina 的 `ll::input::KeyRegistry`，因此：

- 打开游戏 **设置 → 控制 / 键盘与鼠标**，即可与其他 Mod 的按键放在同一张列表里统一改键、查看并解决按键冲突，无需再编辑 `config.json`；
- `config.json` 里的单键绑定会作为这些条目的**默认按键**（首次启动时生效），之后玩家在原版设置中的改动由原版保存到游戏选项里；
- 带 `Ctrl / Shift / Alt` 的组合键原版设置界面无法表达，仍由 ChiyanMap 自带热键系统处理；若多个动作配置了同一个按键，这些动作也会保留自带热键以避免分发错乱；
- 原本未绑定的动作会以一个不会被物理按键触发的占位键出现在原版设置中，直接把它改成想要的按键即可；
- 在本模组快捷键面板中修改某一行后，该动作会自动切回 ChiyanMap 自带热键，避免双重触发；点击面板中的 **「全部改用原版键位」** 可一次性恢复由原版管理；
- 如需完全回退到旧行为，在 `config.json` 中设置 `"useNativeKeyRegistry": false` 并重启游戏。

> 注：原版设置界面中的条目名形如 `key.ChiyanMap.openBigMap`，与 `config.json` 的 `hotkeys` 键名一一对应。全部 **31 项**动作及默认绑定如下：
>
> | 键名 (`hotkeys.*`) | 默认按键 | 功能 |
> | :--- | :--- | :--- |
> | `openBigMap` | `M` | 打开/关闭全屏大地图（不可清除） |
> | `openWaypointMgr` | `U` | 打开/关闭路径点管理器 |
> | `openDeathPointMgr` | `I` | 打开/关闭死亡记录管理器 |
> | `toggleMinimap` | `N` | 切换小地图显示 |
> | `toggleMinimapShape` | `Y` | 切换小地图形状（圆/方） |
> | `toggleMinimapRot` | `J` | 切换小地图旋转（随玩家/锁定北） |
> | `holdEntities` | `Tab` | 长按临时显示/隐藏生物头像 |
> | `toggleSeedMap` | `K` | 切换种子地图 |
> | `enlargeMinimap` | `X` | 放大小地图（按住或切换） |
> | `centerCamera` | `Space` | 大地图视角居中对齐玩家 |
> | `selectExportArea` | `Shift` | 大地图框选导出 PNG |
> | `toggleDrawingMode` | `P` | 切换大地图涂鸦模式 |
> | `toggleBigMapUI` | `F1` | 切换大地图界面隐藏 |
> | `toggleSlimeChunks` | 未绑定 | 切换史莱姆区块显示 |
> | `switchWaypointSet` | 未绑定 | 切换路径点集合 |
> | `toggleHighways` | 未绑定 | 切换主干道覆盖层 |
> | `toggleAnarchySettings` | 未绑定 | 切换无规则设置面板 |
> | `toggleDoubleMinZoom` | 未绑定 | 切换小地图最小变焦翻倍 |
> | `toggleTransBg` | 未绑定 | 切换未加载区块透明背景 |
> | `minimapZoomIn` / `minimapZoomOut` | 未绑定 | 小地图视野放大 / 缩小 |
> | `togglePreferOwWaypoints` | 未绑定 | 切换优先显示主世界路径点 |
> | `quickCreateWaypoint` | 未绑定 | 快捷新建路径点 |
> | `toggleViewDistance` / `toggleSimulationDistance` | 未绑定 | 切换视距 / 模拟距离覆盖层 |
> | `toggleFollowPlayer` | 未绑定 | 切换大地图锁定跟随玩家 |
> | `toggle3DWaypoints` | 未绑定 | 切换游戏内 3D 路径点 |
> | `toggleLightOverlay` | 未绑定 | 切换光照叠加层 |
> | `bigMapZoomIn` / `bigMapZoomOut` | 未绑定 | 大地图放大 / 缩小（按住 `Ctrl` 加大步长） |
> | `toggleBigMapDimension` | 未绑定 | 大地图切换浏览维度（按住 `Shift` 反向） |

### 1.5 界面字体与交互反馈
- **内嵌像素字体与 Unicode 强制（`uiFontMode` / `forceUnicodeFont`）**：可在内置 Minecraft 风格像素字体与系统回退之间切换，也可强制启用 Unicode 渲染。
- **点击音效开关（`uiClickSound`）**：控制模组界面按钮与切换开关是否播放 UI 点击音效。
- **UI 缩放解耦（`globalUIScale`）**：全局界面缩放比例独立于游戏分辨率自动推导，并支持 `0.5 ~ 2.5` 范围手动微调。

---

## 2. 搜索栏与一键出厂复位

### 2.1 实时模糊搜索（Search Filter）
小地图与大地图设置面板中包含数十项细分参数。为了方便快速定位，面板顶部内置了 **实时搜索栏**：
- **多语言与拼音模糊搜索**：输入英文（如 `scale`, `radar`）、中文（如 `缩放`, `雷达`, `不透明度`）甚至拼音简写，均可瞬间过滤并展开匹配项；
- **子选项直搜**：搜索栏已覆盖全部可折叠子选项的本地化名称与关键词，输入任意子选项名称即可自动匹配并展开其父级分组；
- 统计栏实时显示匹配项总数（如 `匹配到 4 个配置项`），搜索框随时可一键清空。

### 2.2 双粒度出厂恢复（Factory Reset）
- **单项重置**：每一个滑动条或数值项右侧均配有小巧的撤回箭头（`↺`），点击即可将该参数单独复原至官方出厂标准；
- **面板/全局重置**：底部设有“恢复默认设置”按钮，点击后弹出防误触二次确认弹窗，确认后整页参数重置并即时刷新 GPU 渲染纹理。

---

## 3. 原生独立输入法支持（Native IME）

在以往的基岩版 ImGui 模组中，中文输入法往往无法唤出、或者打字会导致游戏画面强制暂停失焦。

ChiyanMap 研发了 **悬浮宿主式原生输入法桥接系统（NativeIME）**：
- 完美支持微软拼音、搜狗拼音、微信输入法等各大中文及多语言输入法；
- 在路径点命名、搜索栏过滤、坐标输入框以及大地图涂鸦文本框中，输入法候选框平滑浮动于光标旁边，打字行云流水；
- **防暂停拦截**：输入期间智能欺骗游戏底层窗口激活状态机，打字时游戏画面绝不锁帧暂停。

---

## 4. 存储架构与性能调优（Performance & Database）

对于长时间运行的大型多人服务器或已探索数十万方块的超大生存世界，系统提供了深度的底层性能调谐开关：

### 4.1 SQLite WAL 高速数据库 vs JSON 模式
- **`useSqliteDatabase` 开关**：
  - *开启后（推荐）*：模组将启用内置的 SQLite3 存储引擎，开启 `WAL (Write-Ahead Logging)` 日志模式、`NORMAL` 同步以及 `MEMORY` 临时缓存区；
  - 拥有极高的磁盘高并发读写吞吐，即便在极速鞘翅飞行或高速下界矿车中高频存盘，也能做到 **0 掉帧卡顿**。
  - *关闭后*：数据以标准人性化的 `.json` 格式保存，方便用户使用文本编辑器直接查阅与编辑。

### 4.2 快速批量写入（Fast Writes & Interval）
- **快速写入模式（`fastWritesEnabled`）**：将分散的区块高度与群系变更合并为内存批处理队列；
- **批处理间隔（`writeBatchIntervalMs`）**：可在 `100ms` 至 `2000ms` 之间按需调节，在机器性能较为紧张时增大批处理间隔，可大幅降低固态硬盘（SSD）的写入磨损与 CPU 占用。

### 4.3 小地图帧率限制（Minimap FPS Limit）
- 小地图默认随游戏渲染帧率（如 144Hz / 240Hz）高刷渲染；
- 如果在核显或轻薄本上运行游戏，可在设置中将小地图独立限制为 `30 FPS` 或 `60 FPS`，以极少平滑度代价降低整机功耗与发热。

### 4.4 模组完整目录结构与数据文件职责对照
为了方便玩家备份、迁移存档或整合包作者打包，`mods/ChiyanMap/` 运行时的各项配置与数据文件结构如下：

```
mods/ChiyanMap/
├── ChiyanMap.dll                  # 模组核心主程序动态库
├── manifest.json / tooth.json     # LeviLamina 依赖清单与版本描述
├── config.json                    # 用户图形设置与快捷键配置
├── lang/*.json                    # 16 种本地化多语言字典
├── heads/*.png                    # 80+ 种生物雷达微缩贴图
├── data/
│   ├── <World_ID>_database.db     # SQLite WAL 数据库文件
│   ├── cache/<World_ID>/          # 512x512 区域二进制地貌切片
│   │   ├── dim_0/                 # 主世界切片 (含 cave/ 洞穴数据)
│   │   ├── dim_1/ & dim_2/        # 下界与末地切片
│   │   └── maps/<Map_ID>/         # 多世界独立切片
│   └── export/*.png               # 框选导出的全景地图文件
├── waypoints/<World_ID>_*.json    # 路径点列表、集合清单与分类文件夹
├── deaths/<World_ID>.json         # 死亡记录与路径点关联数据
├── drawings/<World_ID>_*.json     # 矢量涂鸦标注与多图层数据
├── anarchy/<World_ID>_anarchy.json# 无规则区块历史痕迹热度点
├── breadcrumbs/*.json             # 探索历史移动足迹
└── backups/*.json                 # 手动/自动备份快照
```
详尽的各目录职责与文件格式说明，亦可参阅 [运行时目录架构总览](../README_zh.md#运行时目录架构与文件说明-modschiyanmap)。关于 `config.json` 各配置项的完整逐行注释与取值说明，请查阅 [配置文件注释全解指南 (09-config-json.md)](./09-config-json.md)。

---

[← 上一章：07 - 种子地图与结构预测](./07-seedmap.md) | [下一章：09 - 配置文件注释与参数全解指南 →](./09-config-json.md)
