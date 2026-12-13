# Security Policy

DiskReco 是一个**只读**的数据恢复工具。它的安全目标不是“让 XP 变安全”，而是：

1. 不破坏源介质；
2. 不把不可信的磁盘元数据变成路径穿越、任意文件覆盖或内存破坏；
3. 不引入网络攻击面；
4. 不提供绕过加密或访问控制的能力。

## Supported versions

| 版本 | 支持状态 |
|---|---|
| `0.1.x` | 当前开发版本；接受安全报告与修复 |
| 更早版本 | 不提供安全更新 |
| Windows XP SP3 构建 | 兼容性目标；**不是安全支持目标** |

Windows XP SP3 已于 2014 年结束扩展支持，没有任何现代缓解措施（ASLR/DEP/CFG 的
效果有限，系统本身不再接收补丁）。不要在 XP 上处理来源不可信、可能带有恶意文件的
介质；应先在隔离的现代系统上做镜像与扫描。

## Reporting a vulnerability

请**不要**在公开 issue 中披露可利用细节、用户数据或磁盘镜像。

优先使用 GitHub 仓库的 **Private vulnerability reporting / Security advisory**
（Security 标签页 → Report a vulnerability）。如果该渠道不可用，请先通过维护者的
公开资料联系并说明“需要私密安全渠道”，不要在公开区粘贴 PoC。

报告请包含：

- 受影响版本/提交；
- 构建配置（`xp-x86` 或 `dev-x86`）；
- 复现步骤与最小化镜像（如可分享；请先去除个人数据）；
- 影响判断（越界读、路径逃逸、覆盖文件、拒绝服务等）；
- 是否已公开。

维护者会尽量在 7 天内确认收到，在修复可用后协调披露。未修复前请勿公开细节。

## 设计边界（不可协商）

- **只读源**：`GENERIC_WRITE` 不会用于源设备或源镜像。没有“原地恢复”“修复引导区”
  “写日志到源盘”的功能。
- **不绕过加密**：EFS 加密流会被识别并跳过；不实现密码/密钥/令牌的获取、猜测、
  解密或绕过。
- **不联网**：没有 socket、WinINet、WinHTTP、遥测、自动更新、云恢复后端。
- **不远程操作**：不监听端口，不连接远程系统，不拦截通信。
- **输出隔离**：恢复/雕刻输出必须写到用户指定目录；物理磁盘源拒绝同一物理磁盘输出
  （`IOCTL_STORAGE_GET_DEVICE_NUMBER`）；文件以 `CREATE_NEW` 创建，不覆盖已有文件。
  JSON 报告使用 `CREATE_ALWAYS`，但会先拒绝“报告路径 == 源路径”以及物理源同盘的
  报告位置。
- **合法授权前提**：只对用户拥有或获明确书面授权检查的介质使用。

这些边界是项目意图的公开记录，不是法律免责声明。

## 威胁模型

### 不可信的输入

- 分区表、boot sector、MFT 记录、runlist、FAT 目录项、文件名、大小、簇号全部视为
  不可信。
- 所有偏移/长度运算使用 `uint64_t` 与 `src/core/checked.h` 溢出检查。
- 解析器先验证边界再访问；损坏元数据返回错误而不是越界。
- NTFS update-sequence fixup 会校验 torn record。
- FAT 目录链有循环/长度上限。
- 输出路径逐段清洗：拒绝 `..`、绝对路径、盘符、非法字符、保留设备名、超长路径。

### 权限

- 读取物理驱动器需要管理员权限；右键"以管理员身份运行"，权限不足时
  `disk_open` 会给出明确错误，程序不会崩溃。
- 读取镜像文件不需要提权；所有构建均为 `asInvoker`，启动时不强制弹 UAC。
- 工具不以 SYSTEM 运行，不安装服务，不创建计划任务，不修改系统配置。

### 输出

- 恢复文件可能包含恶意内容（例如被删除的可执行文件）。恢复后不要直接运行；
  使用现代杀毒/沙箱检查。
- JSON 报告会包含卷内路径名。分享报告前请确认其中没有敏感文件名。
- 雕刻器按签名匹配，存在误报；输出可能是任意内容。

### 拒绝服务

损坏的镜像可能导致扫描时间很长（大 MFT、深目录、伪造 runlist）。进度输出会写到
stderr（仅控制台）；可用 `--max-records`、`--max-files`、`--max-file-size` 限制。
工具不分配与卷大小等量的内存；MFT 记录逐条读取。

## 已实现的安全属性

| 属性 | 实现位置 |
|---|---|
| 源只读 | `src/platform/disk_io.cpp`（仅 `GENERIC_READ`） |
| 扇区对齐 bounce buffer | `Disk::read` |
| 溢出检查 | `src/core/checked.h` |
| NTFS fixup 校验 | `src/fs/ntfs/ntfs_record.cpp` |
| runlist/簇链边界 | `src/fs/ntfs/ntfs_volume.cpp`、`src/fs/fat/fat_volume.cpp` |
| 路径清洗/防覆盖 | `src/recovery/path_safety.cpp`、`src/recovery/recovery_writer.cpp` |
| 同盘输出拒绝 | `src/platform/same_disk.cpp`、`src/cli/commands.cpp` |
| 无网络依赖 | 无网络头文件/库；发布检查项 |
| 静态雕刻器（无插件 ABI） | `src/carve/carver.cpp` |

## 已知限制（不是漏洞，但会影响结果）

- 被覆盖的数据无法恢复；碎片化文件可能只恢复部分。
- NTFS 压缩/EFS 加密流会跳过。
- NTFS `$ATTRIBUTE_LIST` 扩展记录只做基础处理，极端情况下可能遗漏文件。
- FAT32 删除项高 16 位丢失；大卷上可能定位错误，需人工验证。
- 雕刻器不验证文件完整格式，可能产生误报或截断输出。
- 不提供写保护硬件支持；软件只读不能替代物理写阻断器。对证据介质建议使用
  硬件写保护器。

## 供应链

- 当前**零第三方运行时依赖**；仅 Windows SDK 与 MSVC CRT。
- 构建使用固定预设 `xp-x86`；源码包应能重新构建出对应二进制。
- 不引入下载器、包管理器自动执行脚本或构建期网络访问。
- 新增依赖必须通过 `AGENTS.md` 的许可证与安全审查，并更新
  `THIRD_PARTY_NOTICES.md`。

## 可接受使用

> Only run DiskReco against media you own or have explicit written authorization to
> examine. Recovering data from a device you do not have the right to access is
> illegal in most jurisdictions. DiskReco is read-only: it does not defeat
> encryption, does not bypass passwords or access controls, and does not touch
> remote or network systems.

《中华人民共和国刑法》第 285 条第 2 款的不法核心是**非法获取涉及节点接入的权限
认证数据**。DiskReco 不获取认证数据、不绕过加密、不远程操作；使用前提是用户已经
合法拥有对目标介质的访问权限。
