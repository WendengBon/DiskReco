# XP SP3 手动冒烟测试

本清单在**真实的 Windows XP SP3 x86 虚拟机或物理机**上执行。现代 Windows 上的
`dev-x86` 测试不能替代它：XP 的 loader、CRT 初始化、控制台编码和 API 可用性都不同。

> 在隔离的 XP 虚拟机中进行，最好断网。测试介质使用 `tests/images/` 的合成镜像或
> 你自己拥有/获授权的介质；不要插入来源不明的磁盘。

## 0. 准备

- [ ] Windows XP SP3 x86，已安装所有可用更新（仍不代表安全支持）。
- [ ] 管理员账户（读取物理盘需要；镜像文件不需要）。所有构建均为 `asInvoker`，
      不会在启动时强制弹 UAC。
- [ ] 第二块磁盘/分区用于输出（不要输出到源盘）。
- [ ] 将发布包复制到 XP：`diskreco.exe`、`LICENSE`、`README.md`、`SECURITY.md`、
      `docs/PROJECT_SIGNALS.md`、`docs/LEGAL_COMPLIANCE.md`、`docs/BUILD.md`、
      `docs/xp-smoke-test.md`。
- [ ] 将 `tests/images/fat16-deleted.img` 与 `tests/images/ntfs-deleted.img` 复制到
      XP（可用 U 盘/共享；测试完删除）。
- [ ] 记录源镜像的 SHA-256（在构建机算好），XP 上用 `comp` 做逐字节比较。

## 1. 基本启动

```bat
diskreco.exe version
diskreco.exe --help
```

- [ ] 版本号显示 `0.1.0`，许可证行显示 AGPL-3.0-only。
- [ ] `Build:` 行显示 `xp-x86 release`，**不是** development。
- [ ] 帮助文本正常显示，没有乱码/换行错乱。
- [ ] 直接双击或从 `cmd` 运行都能打开控制台；退出码为 0。

## 2. 镜像信息

```bat
diskreco.exe info --partition 1 fat16-deleted.img
diskreco.exe info ntfs-deleted.img
```

- [ ] FAT16：显示 MBR、分区 1、FAT16、簇大小 512、根目录 512 项。
- [ ] NTFS：显示 NTFS 3.1、簇大小 4096、$MFT LCN 4、记录大小 1024、记录数 32。
- [ ] 无崩溃、无“无法加载”错误、无缺 DLL 提示。

## 3. 扫描（只读）

```bat
diskreco.exe scan --partition 1 fat16-deleted.img
diskreco.exe scan ntfs-deleted.img
```

- [ ] FAT16 至少列出 `_ELETED.TXT`、`_EPORT.TXT`、`SUB\_NNER.TXT`。
- [ ] NTFS 列出 `\deleted.dat`（1234 B），并报告跳过的未初始化记录数。
- [ ] 文件名/路径显示正常；控制台字体支持时中文/Unicode 名称不乱码。
- [ ] 扫描结束后源镜像大小、时间戳未改变（见第 6 节字节比较）。

## 4. 恢复

```bat
mkdir E:\recovered
diskreco.exe recover --partition 1 --output E:\recovered --report E:\recovered\report.json fat16-deleted.img
diskreco.exe recover --output E:\recovered-ntfs --report E:\recovered-ntfs\report.json ntfs-deleted.img
```

- [ ] 输出目录出现恢复文件；FAT16 恢复 3 个文件，NTFS 恢复 1 个。
- [ ] 文件大小与扫描结果一致；用文本编辑器打开 `_ELETED.TXT`/`deleted.dat` 内容可读。
- [ ] `report.json` 是合法 UTF-8 JSON；路径字段正确；不含 `<repo>`、`.build` 等
      构建路径。
- [ ] 重复运行同一命令：不覆盖已有文件，冲突名追加 ` (1)`。
- [ ] 输出到源盘（如 `C:\`）时被拒绝，提示选择另一块磁盘（物理源测试见第 7 节）。

## 5. 雕刻

```bat
mkdir E:\carved
diskreco.exe carve --partition 1 --output E:\carved fat16-deleted.img
```

- [ ] 至少产出 `carved_*_PDF.pdf` 与 `carved_*_JPEG.jpg`。
- [ ] 文件可被 XP 上的图片/PDF 查看器打开（或至少大小/头尾标记正确）。
- [ ] `--max-files 1` 只产出一个；`--max-file-size 1K` 限制生效。

## 6. 只读验证

在运行前后比较源镜像：

```bat
comp fat16-deleted.img fat16-copy.img
comp ntfs-deleted.img ntfs-copy.img
```

`comp` 应输出 `Files compare OK`。

- [ ] 源镜像字节完全一致。
- [ ] 源镜像的修改时间未变（恢复操作不应 touch 源）。
- [ ] 对物理磁盘源，确认没有“正在写入”的提示；恢复输出只在目标盘出现。

## 7. 物理磁盘与同盘保护

仅在你拥有/获授权的第二块磁盘上测试；不要对系统盘做恢复写入。

```bat
:: 假设 PhysicalDrive1 是测试盘，C: 在 PhysicalDrive0
diskreco.exe info \\.\PhysicalDrive1
diskreco.exe scan --partition 1 \\.\PhysicalDrive1
mkdir E:\physical-recovered
diskreco.exe recover --partition 1 --output E:\physical-recovered \\.\PhysicalDrive1

:: 同盘保护：源 PhysicalDrive0，输出 C:\should-refuse
diskreco.exe recover --output C:\should-refuse \\.\PhysicalDrive0
```

- [ ] `info`/`scan` 能读取物理盘（需要管理员）。
- [ ] 输出到另一块盘时恢复成功。
- [ ] 输出到同一块物理盘时**在扫描/写入前拒绝**，错误信息说明原因。
- [ ] 非管理员运行物理盘命令时，给出“需要管理员权限”的清晰错误（不是崩溃）。

## 8. 错误与边界

- [ ] 不存在的路径：清晰错误，退出码非 0。
- [ ] 空文件/小于 512 字节：清晰错误，不崩溃。
- [ ] 随机数据镜像：`info` 显示未识别文件系统；`scan` 提示用 `--fs`/`--partition`，
      不崩溃。
- [ ] 截断的 FAT16 镜像（只保留前 100 KB）：不崩溃，报告读取错误。
- [ ] 超长路径/非法文件名（如有条件构造）：输出不逃逸输出目录，不覆盖系统文件。
- [ ] 无网络活动：运行 `netstat -ano | findstr <PID>`，无连接/监听；程序无更新检查。

## 9. 结果记录

| 项目 | 结果 | 备注 |
|---|---|---|
| 版本/帮助 |  |  |
| FAT16 info/scan/recover |  |  |
| NTFS info/scan/recover |  |  |
| 雕刻 |  |  |
| 源只读（comp） |  |  |
| 物理盘读取 |  |  |
| 同盘拒绝 |  |  |
| 边界/错误 |  |  |
| 无网络 |  |  |

- XP 版本/补丁：
- VM/硬件：
- 构建 commit / SHA-256：
- 测试日期：
- 测试人：

## 10. 发布门槛

只有以下全部满足才可标记 XP 构建为“通过冒烟”：

- [ ] 第 1–6 节全部通过；
- [ ] 第 7 节至少在一块非系统测试盘上通过；
- [ ] 第 8 节无崩溃、无越权写入；
- [ ] 发布包不含 `diskreco_dev.exe`；
- [ ] LICENSE/README/SECURITY/PROJECT_SIGNALS/LEGAL_COMPLIANCE 均在包内；
- [ ] 报告不含构建路径；
- [ ] 记录 SHA-256 并写入发布说明。
