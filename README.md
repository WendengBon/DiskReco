# DiskReco

一款原生运行于 **Windows XP SP3 x86 及以上**、以**只读**方式恢复 NTFS/FAT 已删除
文件的开源数据恢复工具。使用 C++17 编写，无第三方运行时依赖，发布为单个静态链接的
`diskreco.exe`。

- 许可证：**AGPL-3.0-only**（见 [`LICENSE`](LICENSE)）
- 状态：`v0.1.0` 开发快照；阶段一至阶段三的基础实现已可用，仍需在真实介质上验证
- 平台：Windows XP SP3 x86 / Vista / 7 / 8 / 10 / 11（32 位构建）
- 设计边界：不写源盘、不绕过加密、不联网、不提供动态插件 ABI

> **XP SP3 是兼容性目标，不是安全支持目标。** 处理来源不明的介质时，应在隔离的
> 现代系统或虚拟机中先从镜像恢复。

---

## 功能

- **只读磁盘访问**：物理驱动器（`\\.\PhysicalDriveN`）与镜像文件；源句柄只请求
  `GENERIC_READ`。物理磁盘上以扇区对齐的 bounce buffer 读取，兼容 XP 的原始设备
  I/O 限制。
- **MBR / EBR 分区**：主分区与扩展分区链，GPT protective MBR 会被识别并给出警告
  （不解析 GPT）。
- **NTFS 3.1**：从 `$MFT` 读取 `$DATA` runlist；遍历 MFT，筛出 in-use 位为 0 的
  记录；解析 `$FILE_NAME`、常驻/非常驻 `$DATA`、update-sequence fixup；沿父引用
  重建路径；恢复未压缩、未加密的数据流。
- **FAT12/16/32**：BPB 解析、FAT12/16/32 簇链、根目录/子目录遍历、VFAT 长文件名、
  删除目录项（首字节 `0xE5`）识别；FAT32 删除项高 16 位被清零时使用低 16 位并
  在报告中标注。
- **静态雕刻器**：JPEG、PNG、PDF、ZIP，编译期注册表，无动态插件 ABI。
- **安全输出**：路径清洗、`CREATE_NEW` 防覆盖、保留设备名/非法字符/超长路径处理；
  物理磁盘源拒绝输出到同一物理磁盘。
- **JSON 报告**：UTF-8，包含来源、文件系统、分区、逐文件状态与问题说明。

## 非目标与已知限制

- 不支持 GPT、ReFS、exFAT、APFS、ext4。
- 不恢复被覆盖的数据；不保证碎片化文件完整（runlist 仍在时可恢复多段，但雕刻器
  只处理连续内容）。
- 压缩 NTFS 数据流（`$DATA` 标志 0x0001）与 EFS 加密流会**跳过**，不做解密或解压。
- NTFS `$ATTRIBUTE_LIST` 跨记录扩展仅扫描 base record；极端碎片化的大文件可能遗漏。
- FAT32 目录项删除时起始簇高 16 位被清零；默认使用低 16 位。`--fat32-deep` 会
  对高位候选做受约束枚举并用扩展名签名验证，结果标注为低置信；大卷上仍需人工检查。
- 雕刻文件无结束标记时按“截断”输出并在报告中标注。
- 不提供 GUI；只有控制台程序。
- **不提供动态插件 ABI**，新增格式需修改源码并经过审查。

## 构建

唯一可分发配置是 `xp-x86`：**Ninja + v141（14.16）+ Windows SDK 7.1A + 静态 UCRT**，
链接 `/SUBSYSTEM:CONSOLE,5.01`，定义 `_WIN32_WINNT=0x0501`。`xp-x86-vs` 是等价的
MSBuild `v141_xp` 回退配置。

```powershell
# 自动定位 VS/Ninja/SDK 7.1A/UCRT，配置、构建并跑单元测试
.\scripts\build-xp.ps1

# 或者使用 MSBuild v141_xp 回退配置
cmake --preset xp-x86-vs
cmake --build --preset xp-x86-vs
ctest --preset xp-x86-vs
```

> VS2022 的 `vcvarsall.bat` **不支持 `x86_xp`**；XP 目标是“v141 编译器 + SDK 7.1A +
> 静态 UCRT + `/SUBSYSTEM:5.01`”的组合，构建脚本已处理。Ninja 通常已随 VS 的 CMake
> 组件安装在 `...\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe`。

本机没有 v141_xp 时，只能用开发预设运行测试（产物为 `diskreco_dev.exe`，**不可发布**）：

```powershell
cmake --preset dev-x86
cmake --build --preset dev-x86
ctest --preset dev-x86
```

详细前置组件、手动环境与常见错误的处理见
[`docs/BUILD.md`](docs/BUILD.md)。XP 虚拟机冒烟步骤见
[`docs/xp-smoke-test.md`](docs/xp-smoke-test.md)。

## 使用

```text
diskreco info    [options] <source>
diskreco scan    [options] <source>
diskreco recover [options] <source> --output <dir>
diskreco carve   [options] <source> --output <dir>
```

示例：

```bat
:: 查看磁盘/镜像与分区
diskreco info \\.\PhysicalDrive1
diskreco info --partition 1 D:\images\disk.img

:: 列出 NTFS 已删除记录（不写任何文件）
diskreco scan --partition 1 --report scan.json \\.\PhysicalDrive1

:: 恢复到另一块磁盘
diskreco recover --partition 1 --output E:\recovered --report recover.json \\.\PhysicalDrive1

:: 从镜像或分区雕刻 JPEG/PNG/PDF/ZIP
diskreco carve --partition 2 --output E:\carved --max-file-size 64M disk.img
```

常用选项：

| 选项 | 说明 |
|---|---|
| `--partition <n>` | 使用 MBR 分区表第 n 项（1 起） |
| `--offset <bytes>` | 直接指定文件系统起始字节偏移 |
| `--length <bytes>` | 限制扫描范围 |
| `--whole` | 忽略分区表，使用整个源（适合雕刻整盘） |
| `--fs <auto\|ntfs\|fat>` | 覆盖文件系统探测 |
| `--output, -o <dir>` | 恢复/雕刻输出目录 |
| `--report <file>` | 输出 UTF-8 JSON 报告 |
| `--include-dirs` | 同时报告已删除目录 |
| `--fat32-deep` | FAT32 删除项高 16 位丢失时，做有界候选枚举 + 签名验证（低置信） |
| `--max-records <n>` | NTFS 最多扫描的 MFT 记录数 |
| `--max-files <n>` | 最多雕刻文件数 |
| `--max-file-size <n>` | 单个雕刻文件上限（支持 K/M/G，默认 256M） |

镜像文件无需提权，双击即可运行。读取物理驱动器需要管理员权限：右键
`diskreco.exe` 选择"以管理员身份运行"即可；所有构建均为 `asInvoker`，
不会在启动时强制弹出 UAC。无参数启动时程序会显示帮助并等待按键。

`recover` 会拒绝把输出写到正在读取的同一块物理磁盘（通过
`IOCTL_STORAGE_GET_DEVICE_NUMBER` 比对）。该检查在创建输出目录之前完成，因此拒绝时
不会在源盘上留下空目录。`--report` 路径也会检查：不能等于源路径，物理源同盘报告
位置会被拒绝。镜像文件不受同盘限制，但仍建议输出到另一位置，并先对源介质做镜像。

## 输出与报告

- 恢复文件保留卷内路径结构；非法字符替换为 `_`，保留设备名加 `_` 前缀，冲突名追加
  ` (n)`，已存在文件永不覆盖。
- 删除目录项的首字符已被 `0xE5` 覆盖，因此 8.3 名称首位显示为 `_`（例如
  `_ELETED.TXT`）。这是介质事实，不是解析错误。
- JSON 报告字段：`tool`、`version`、`build`、`mode`、`source`、`filesystem`、
  `partition`、`generated_utc`、`summary`、`entries[]`（`category`、`source_path`、
  `output_path`、`size`、`status`、`issue`）。
- 报告只包含用户选择公开的结果元数据；不包含构建树路径、环境变量或源代码路径。

## 架构

```text
src/platform/   Win32 只读 I/O、错误、UTF、控制台、同盘检查
src/core/       字节序、溢出检查
src/fs/         MBR、文件系统探测、BlockReader/WindowReader
src/fs/ntfs/    boot、runlist、FILE record、volume、deleted scan
src/fs/fat/     boot、目录项/LFN、volume、cluster chain、deleted scan
src/carve/      静态签名注册表与结束标记扫描
src/recovery/   路径安全、输出 Writer、恢复驱动、JSON 报告
src/cli/        参数、命令、wmain
tests/          无第三方框架的单元测试 + 合成镜像集成测试
```

磁盘解析器只依赖 `BlockReader`，因此可以用内存镜像做单元测试。详见
[`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md)。

## 测试

```powershell
ctest --preset dev-x86
```

- 37 个单元测试：字节序/溢出、MBR/EBR、NTFS boot/runlist/FILE record、FAT
  boot/目录/LFN、雕刻器、路径安全。
- 合成镜像（`tests/images/`）覆盖 FAT16 与 NTFS 的 `info`/`scan`/`recover`/`carve`。
- XP 真机/虚拟机测试是手工清单，见 [`docs/xp-smoke-test.md`](docs/xp-smoke-test.md)。

## 安全与合法使用

DiskReco 只用于**你拥有或获得明确书面授权检查**的介质。

> Only run DiskReco against media you own or have explicit written authorization to
> examine. Recovering data from a device you do not have the right to access is
> illegal in most jurisdictions. DiskReco is read-only: it does not defeat
> encryption, does not bypass passwords or access controls, and does not touch
> remote or network systems.

该文本不是法律免责声明，而是项目设计边界的公开记录。《中华人民共和国刑法》第 285 条
第 2 款的不法核心是**非法获取涉及节点接入的权限认证数据**；DiskReco 不获取认证数据、
不绕过加密、不远程操作。详见 [`SECURITY.md`](SECURITY.md)。

## AGPL-3.0 第 13 条：双条件

AGPL-3.0 第 13 条的源码提供义务，**仅在同时满足以下两个条件时触发**：

1. 你修改了程序；并且
2. 修改后的版本通过网络与远程用户交互（程序设计上明显通过网络接受请求或发送回复）。

因此：

- 未修改的 DiskReco 以 SaaS 形式提供：**不触发**第 13 条（源码已由原项目公开）。
- 本地运行（无论是否修改）：**不触发**第 13 条。
- 通过 SSH/远程桌面运行本地工具：**不触发**第 13 条。
- 只有“修改 + 网络服务”的组合才需要向远程用户提供**修改版相应源码**。

“相应源码”包括全部 C/C++ 源码、`CMakeLists.txt`、`CMakePresets.json`、`cmake/`、
`scripts/` 等生成/构建脚本。该义务与 AGPL 第 4–6 条的分发义务是两件不同的事：即使
不触发第 13 条，分发二进制或修改版仍须遵守 AGPL。

请不要把上述规则简化为“AGPL 禁止 SaaS”。完整操作清单见
[`docs/LEGAL_COMPLIANCE.md`](docs/LEGAL_COMPLIANCE.md)。

## 下游采用

欢迎个人、学术与内部商业使用；修改后本地分发需提供相应源码；修改后做在线服务需
按第 13 条提供源码；闭源嵌入不在当前许可范围内。完整矩阵见
[`docs/PROJECT_SIGNALS.md`](docs/PROJECT_SIGNALS.md)。

依赖许可证红线：**GPL-2.0-only 不能引入**；GPL-3.0 可以（整体按 AGPL-3.0）；
MIT/BSD/Apache-2.0 可以并保留声明；专有/未知许可证不能引入。**不要复制
TestDisk/PhotoRec（GPL-2.0）的代码**。

## 路线图

- **阶段一（已完成）**：CMake/XP 工具链、约束层文档、MBR 读取控制台程序、单元测试。
- **阶段二（基础完成）**：NTFS MFT 已删除记录扫描、镜像级测试、许可证检查流程。
- **阶段三（基础完成）**：FAT32 保守策略、JPEG/PDF/ZIP/PNG 静态雕刻器、无插件 ABI。
- **阶段四（待做）**：真实介质回归、XP 虚拟机冒烟、x86 发布包与校验和、发布说明。

## 贡献

提交前请阅读 [`CONTRIBUTING.md`](CONTRIBUTING.md) 与 [`AGENTS.md`](AGENTS.md)。
贡献即表示同意以 AGPL-3.0-only 授权，并使用 DCO 签署。不要提交来源不明的代码。

## 许可证

Copyright (C) 2026 DiskReco contributors。

本项目以 **GNU Affero General Public License v3.0 only** 分发。完整文本见
[`LICENSE`](LICENSE)。按 AGPL-3.0 第 15–17 条，本软件不提供任何担保。
