<p align="center">
  <img src="docs/icon.png" width="104" alt="EstroLog icon" />
</p>

<h1 align="center">EstroLog · 雌激素小窝</h1>

<p align="center">
  为 MtF HRT 设计的本地优先雌激素用药日记，樱花粉 × 薄荷青的猫窝配色<br/>
  <strong>C17 + Win32 / GDI · 单文件 · 完全离线 · 无第三方依赖 · 喵</strong>
</p>

<p align="center">
  <img alt="Language" src="https://img.shields.io/badge/language-C17-00599C?style=flat-square" />
  <img alt="Platform" src="https://img.shields.io/badge/platform-Windows%2010%20%7C%2011-0078D6?style=flat-square" />
  <img alt="UI" src="https://img.shields.io/badge/UI-Win32%20%2F%20GDI-6F42C1?style=flat-square" />
  <img alt="License" src="https://img.shields.io/badge/license-MIT-2EA44F?style=flat-square" />
</p>

<p align="center">
  <a href="#功能特性">功能</a> ·
  <a href="#界面">界面</a> ·
  <a href="#下载与构建">构建</a> ·
  <a href="#使用">使用</a> ·
  <a href="#数据与隐私">数据</a> ·
  <a href="#技术实现">技术</a>
</p>

> **English** — EstroLog is a local-first estrogen dose diary for MtF HRT. It is a native Windows desktop app written in C17 with Win32/GDI, with no third-party dependencies and no network access.
>
> 日间小窝使用樱花粉和薄荷青，夜里可以切到「夜间猫猫模式」。文字会尽量轻松可爱，但医疗边界和隐私说明不会拿来开玩笑喵。

![EstroLog 小窝概览](docs/screenshot-dashboard.png)

## 功能特性

| | |
| --- | --- |
| **每日记录** | 日期、时间、药物、剂量、单位、给药途径、备注 |
| **常用预设** | 补佳乐、雌二醇片、凝胶、贴片、注射、鼻喷等；药物名称也可以自由输入 |
| **小窝概览** | 今日次数、连续打卡、近 7 天、累计小记录、14 天柱状图、最近的小记录 |
| **小记录** | 按月 / 全部浏览，点击记录即可编辑、删除，补记也可以喵 |
| **小趋势** | 30 天柱状图、过去 5 周小爪印热力图、近 30 天常用药汇总 |
| **主题** | 日间小窝 / 夜间猫猫模式，标题栏同步切换，设置保存在本机 |
| **小本本** | UTF-8 CSV、原子保存、`.bak` 备份、导出小本本 |
| **隐私** | 完全离线、无网络请求、无账号、无遥测 |
| **体验** | 高 DPI、中文界面、键盘快捷键、原生 IME 输入 |
| **便携** | 可执行文件 + 数据目录可整体放进 U 盘 |

> [!IMPORTANT]
> EstroLog 只记录**用药次数**和用户填写的**原始剂量**。它不会进行药代动力学换算，也不会把不同给药途径、不同单位的剂量强行合并。不同途径的剂量不能直接比较。
>
> **本软件不是医疗器械，不提供医疗建议。** 用药方案、剂量调整和复查请咨询专业医生。

## 界面

| 小窝概览 | 小趋势 |
| :---: | :---: |
| ![概览](docs/screenshot-dashboard.png) | ![趋势](docs/screenshot-trends.png) |

| 小记录 | 记一笔用药 |
| :---: | :---: |
| ![记录](docs/screenshot-records.png) | ![编辑](docs/screenshot-editor.png) |

## 下载与构建

### 下载 Release

如果仓库已经发布 Release，可在仓库的 **Releases** 页面下载最新的 `EstroLog.exe`，双击即可运行。Release 版本使用静态 CRT，不依赖额外的 Visual C++ 运行库。

### 从源码构建

**环境要求**

- Windows 10 / 11 x64
- Visual Studio 2026（Community 即可）
- 安装“使用 C++ 的桌面开发”工作负载
- 包含 MSVC v145 工具集和 Windows 10/11 SDK

**步骤**

1. 打开 `EstroLog.sln`。
2. 选择 `Release` + `x64`。
3. 生成解决方案（`Ctrl+Shift+B`）。
4. 输出位置：`build\x64\Release\EstroLog.exe`。

也可以在 Developer PowerShell 中执行：

```powershell
msbuild EstroLog.sln /p:Configuration=Release /p:Platform=x64
```

> 使用其他版本的 Visual Studio 时，右键解决方案 →“重定解决方案目标”，选择本机已安装的工具集和 Windows SDK 即可。项目本身没有第三方依赖。

## 使用

1. 运行 `EstroLog.exe`。
2. 点击右上角 **记一笔**（或按 `Ctrl+N`）。
3. 选择日期、时间、药物、剂量、单位和途径；备注可选。
4. 保存。之后可以随时在“小记录”中修改或删除喵。

### 数据位置

默认数据目录：

```text
%APPDATA%\EstroLog\
├─ entries.csv    # 全部用药记录
└─ settings.ini   # 主题设置
```

如果默认目录不可写，程序会自动回退到 **exe 同目录的 `EstroLogData\`**，实际路径会显示在“设置 → 小本本”中。

### 便携模式

```powershell
EstroLog.exe --portable
```

数据保存在 exe 同目录的 `EstroLogData\`，适合放在 U 盘或同步盘中使用。

### 自定义数据目录

```powershell
EstroLog.exe --data-dir "D:\MyEstroLogData"
```

## 命令行参数

| 参数 | 说明 |
| --- | --- |
| `--portable` | 数据保存在 exe 同目录的 `EstroLogData\` |
| `--data-dir "<path>"` | 指定数据目录 |
| `--export-csv "<path>"` | 导出 CSV 后直接退出，不打开窗口 |

示例：

```powershell
EstroLog.exe --portable --export-csv "D:\EstroLog-backup.csv"
```

## 数据格式

内部 `entries.csv` 使用 UTF-8 编码：

```csv
id,date,time,medication,amount,unit,route,note
1,2026-12-05,08:00,戊酸雌二醇片（补佳乐）,1,片,口服,早饭后
2,2026-12-05,20:15,雌二醇凝胶,1.25,g,经皮,晚上洗澡后
```

通过界面导出的 CSV 使用中文表头，方便用 Excel / WPS 打开：

```csv
日期,时间,药物,剂量,单位,途径,备注
2026-12-05,08:00,戊酸雌二醇片（补佳乐）,1,片,口服,早饭后
```

数据保存采用“写临时文件 → 替换原文件”的方式，替换前会保留 `entries.csv.bak`。

## 快捷键

| 快捷键 | 功能 |
| --- | --- |
| `Ctrl+N` | 新建记录 |
| `Ctrl+S` | 保存当前记录 |
| `Esc` | 关闭弹窗 / 取消编辑 |
| `Ctrl+1` ~ `Ctrl+4` | 小窝 / 小记录 / 小趋势 / 设置 |
| `Tab` / `Shift+Tab` | 在表单字段间切换 |
| `Enter` | 保存记录 |

## 数据与隐私

- 程序**不包含任何网络代码**，不会上传、同步或分析数据。
- 所有记录以纯文本 CSV 保存在本机。
- 数据文件**没有加密**。如果你介意，请使用 BitLocker、VeraCrypt 等磁盘加密工具保护设备。
- 卸载程序时数据不会被自动删除；如需彻底清除，请手动删除数据目录。
- 在公开 Issue 中提问时，请注意不要粘贴真实的个人用药记录。

## 技术实现

- **语言**：C17 + Win32 API，MSVC 工具链。
- **界面**：完全由 GDI 自绘，包括圆角卡片、渐变按钮、柱状图、热力图和主题切换；没有使用 UI 框架。
- **主题**：樱花粉 × 薄荷青的日间小窝，以及深色「夜间猫猫模式」；标题栏同步切换。
- **输入**：原生 `EDIT` 控件，支持 Windows 中文输入法、剪贴板、`Tab` / `Enter` 操作。
- **绘制**：双缓冲 `WM_PAINT`，减少闪烁。
- **DPI**：Per-Monitor V2，布局和字体按 DPI 缩放。
- **存储**：UTF-8 CSV、临时文件替换、`.bak` 备份。
- **构建**：Release 使用静态 CRT，生成单文件 exe；仅依赖系统 DLL。
- **依赖**：无第三方库、无包管理器、无运行时下载。

## 项目结构

```text
EstroLog/
├─ EstroLog.sln
├─ EstroLog.vcxproj
├─ src/
│  ├─ app.h       公共类型、窗口状态、布局结构
│  ├─ data.c      日期算法、CSV 读写、统计、设置
│  ├─ ui.c        自绘界面、图表、弹窗、交互
│  └─ main.c      WinMain、窗口过程、DPI、输入
├─ res/
│  ├─ EstroLog.rc
│  ├─ app.manifest
│  ├─ app.ico
│  └─ resource.h
├─ docs/          图标与界面截图
└─ README.md
```

## 已知限制

- 仅支持 Windows 10 / 11 x64。
- 目前只记录用药情况，不包含 E2 / T 化验值、提醒、云同步或图表图片导出。
- CSV 可以手动编辑，但请保持字段格式；暂未提供图形化导入功能。
- 趋势图统计的是**记录次数**，不是雌激素当量，也不代表血药浓度。
- 数据文件未加密。

### 可能的方向

- [ ] E2 / T 化验值记录与曲线
- [ ] 用药提醒
- [ ] 图表导出 PNG
- [ ] 可选的数据加密
- [ ] 数据导入与合并

## 贡献

欢迎提交 Issue 和 Pull Request。

- 报告 Bug 时请说明 Windows 版本、Visual Studio 版本和复现步骤。
- 提交代码前请确保 Release x64 构建通过，并尽量保持无第三方依赖。
- 请不要在代码、文案或 Issue 中提供具体用药建议；这个项目只做记录工具。
- 不要在公开 Issue 中粘贴真实的个人医疗数据。

## 许可证

本项目使用 [MIT License](LICENSE)。

## 免责声明

EstroLog 是一个个人记录工具，**不是医疗器械，也不构成医疗建议**。每个人的用药方案、剂量和复查计划都应由具备资质的医生根据具体情况制定。请勿仅依据本软件中的数据调整用药。

如果这个项目对你有帮助，欢迎 Star ⭐

## 本软件由DeepSeek编写，可能存在不足请多多指正~
