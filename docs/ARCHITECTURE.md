# ARCHITECTURE.md

DiskReco 是单线程、控制台、只读的恢复工具。架构目标是：**解析逻辑可用内存镜像
测试**、**源介质不可写**、**不可信元数据不越界**、**输出不逃逸**。

## 1. 分层

```text
┌──────────────────────────────────────────────┐
│ CLI (src/cli)                                │
│  参数、命令、进度、文本/JSON 输出、同盘检查    │
├──────────────────────────────────────────────┤
│ recovery (src/recovery)                      │
│  路径清洗、Writer、恢复驱动、JSON 报告         │
├──────────────────────────────────────────────┤
│ carve (src/carve)                            │
│  静态签名注册表、结束标记扫描                  │
├──────────────────────────────────────────────┤
│ fs (src/fs)                                  │
│  MBR/EBR、文件系统探测、NTFS、FAT             │
│  只依赖 BlockReader                          │
├──────────────────────────────────────────────┤
│ platform (src/platform)                      │
│  Win32 只读磁盘、错误、UTF、控制台、同盘检查   │
└──────────────────────────────────────────────┘
```

`src/core/` 提供字节序读取与溢出检查，被所有层使用。

## 2. 只读不变量

`Disk` 是唯一的物理/镜像 I/O 入口：

```cpp
Disk::open_read_only(path, ...)  // CreateFileW(..., GENERIC_READ, ...)
Disk::read(offset, buffer, length)
```

- 没有 `write` 方法；`platform/disk_io.cpp` 不出现 `GENERIC_WRITE`。
- 物理设备以 `FILE_SHARE_READ | FILE_SHARE_WRITE` 打开，只是为了不阻止系统继续
  挂载卷；句柄本身只有读权限。
- 物理设备的读请求会被扩展到扇区边界，通过 bounce buffer 拷贝出用户请求的范围。
  XP 的原始设备 I/O 即使对 buffered 句柄也要求偏移/长度按扇区对齐。
- 镜像文件直接读；同样经过 `ReadFile`，不做 mmap（避免文件截断导致访问违例）。

所有上层解析器只看到 `BlockReader`：

```cpp
class BlockReader {
    virtual uint64_t size() const;
    virtual uint32_t sector_size() const;
    virtual bool read(uint64_t offset, void* buffer, size_t length,
                      std::string& error);
};
```

`DiskReader` 适配 `Disk`；`WindowReader` 把一个分区表示为从 0 开始的空间；
`MemoryReader` 用于测试。

## 3. 源选择流程

```text
open Disk (read-only)
  ├─ read MBR/EBR (best effort)
  ├─ --whole        → base=0, size=disk
  ├─ --offset       → base=offset, size=--length or rest
  ├─ --partition N  → MBR entry N start/size
  └─ auto:
       probe fs at 0
         ├─ recognized → whole source
         ├─ one MBR partition → auto-select it
         └─ multiple → require --partition
wrap WindowReader(base, size)
probe fs again (unless --fs override)
```

对物理源，`recover`/`carve` 在创建输出目录**之前**调用 `compare_output_disk`：解析源
设备号，用 `IOCTL_STORAGE_GET_DEVICE_NUMBER` 查询输出卷所在物理盘；相同则拒绝，因此
拒绝时不会在源盘上留下空目录。报告路径同样检查不能等于源路径或落在源盘上。镜像是
普通文件，不做该限制（用户可能在同一块盘上存放镜像和输出，这是安全的）。

## 4. NTFS

### 4.1 打开卷

1. 读 512 字节 boot sector，验证 `NTFS    `、`0x55AA`、扇区/簇/记录大小。
2. 从 `$MFT` LCN 读取 record 0；如果失败，尝试 `$MFTMirr`。
3. 解析 record 0 的 unnamed `$DATA`（必须非常驻），得到 MFT runlist 与大小。
4. `record_count = mft_size / record_size`；校验 runlist 不越出卷。

### 4.2 记录解析

`parse_file_record`：

1. 复制原始记录到局部缓冲区；
2. 应用 update-sequence array（fixup）：校验每个扇区尾部的序列号，恢复原始字节；
3. 读取 record header：`FILE`、sequence、flags（in-use/directory）、base record；
4. 遍历属性（8 字节对齐、边界检查）：
   - `$FILE_NAME`：父引用（48 位记录号 + 16 位序列）、allocated/real size、
     namespace、UTF-16 名称；
   - `$DATA`：常驻值或非驻留 runlist；记录 compressed/encrypted/sparse 标志；
   - `$ATTRIBUTE_LIST`：只标记存在，扫描时给出警告。
5. 记录结束符 `0xFFFFFFFF`；没有结束符视为损坏。

### 4.3 扫描

MFT 是线性数组，不依赖目录索引。对每个记录：

- 跳过 extension record（`base_record != 0`）；
- 跳过 in-use；
- 取最佳 `$FILE_NAME`（Win32 & DOS > Win32 > POSIX > DOS）；
- 沿 `parent_record` 逐级读取父记录并拼接路径，最多 64 层，带环检测；
- 选择 unnamed `$DATA`，判断可恢复性：
  - EFS 加密 → 跳过；
  - 压缩 → 跳过；
  - runlist 为空但 size > 0 → 跳过；
  - runlist 覆盖不足 → `partial`。

损坏记录不会终止扫描；连续失败超过阈值才放弃（防止坏镜像上的无限重试）。

### 4.4 恢复

`read_stream` 把文件偏移映射到 VCN，再映射到 LCN，按 run 读取；稀疏 run 填零。
恢复驱动按 1 MiB 分块读写，遇到读取错误保留已写部分并标记 `partial`。

### 4.5 已知限制

- 不解析 `$ATTRIBUTE_LIST` 的跨记录扩展，极端碎片化大文件可能只恢复 base extent。
- 不处理压缩单元与 EFS。
- 不恢复 alternate data streams（只取 unnamed `$DATA`）。

## 5. FAT

### 5.1 打开卷

解析 BPB；根据 Microsoft 的簇数阈值判定 FAT12/16/32（不信任 FAT size 字段）。
计算 `first_data_sector`、`cluster_count`、根目录位置。FAT 表按需读取，带 4 KiB
块缓存。

### 5.2 目录

- FAT12/16 根目录是固定区域；FAT32 根目录是簇链。
- 子目录按簇链读取，有长度/循环上限。
- 解析 32 字节目录项：
  - `0x00` 结束；
  - `0xE5` 删除；
  - `0x0F` LFN 片段：按序号排序、校验 VFAT checksum；删除的 LFN 片段因首字节丢失
    无法可靠排序，会被忽略；
  - 短名使用 OEM 代码页解码；NT case flags 处理大小写；
  - 删除项首字符丢失，显示为 `_`。
- 遍历目录树，记录已访问目录簇，避免交叉链接/循环。

### 5.3 删除文件

- 删除时 FAT 链通常被清零；`locate_file` 先按 FAT 链走，若第一个簇的 FAT 项为 0，
  则按文件大小假设后续簇连续，并在报告中标注 `contiguous_assumed`。
- FAT32 删除时目录项起始簇高 16 位被清零。若卷的簇数 > 65536，低 16 位可能不足以
  定位。默认使用低 16 位并在报告中标注 `high_word_missing`；`--fat32-deep` 会对
  有界的高位候选（最多 256 个）读取首簇并用扩展名签名验证，命中才采用，并在报告中
  标记为低置信。这是启发式，不是完整恢复保证。
- 压缩/加密在 FAT 上不存在；读取失败或链过短 → `partial`。

## 6. 雕刻

`src/carve/carver.cpp` 中维护编译期签名表：

```cpp
struct Signature {
    const char* format;
    const char* extension;
    uint8_t magic[16];
    size_t magic_length;
    size_t end_marker_length;
};
```

扫描 4 MiB 块 + 16 字节重叠；命中后从起点向前搜索结束标记：

| 格式 | 起点 | 终点 |
|---|---|---|
| JPEG | `FF D8 FF` | `FF D9` |
| PNG | 8 字节 PNG 签名 | `IEND` + 4 字节 CRC |
| PDF | `%PDF-` | `%%EOF`（可带 CRLF） |
| ZIP | `PK\x03\x04` | EOCD `PK\x05\x06` + 注释长度 |

找不到结束标记时按上限/源末尾输出并标记 `truncated`。雕刻只做签名级提取，不验证
文件内部结构，可能误报；碎片化文件无法完整重建。

**静态注册表是刻意设计**：没有 `.dll` 插件 ABI。新增格式必须改源码、加测试、过
许可证审查。

## 7. 输出与报告

`recovery::Writer`：

- `GetFullPathNameW` 规范化根目录；
- 每段路径经 `sanitize_component`：非法字符→`_`、去掉尾部点和空格、保留设备名加
  `_` 前缀、截断超长组件；
- `limit_path_length` 在 `MAX_PATH` 内保留叶名；
- 逐级 `CreateDirectoryW`；
- `CreateFileW(..., CREATE_NEW, ...)`，冲突追加 ` (n)`，永不覆盖；
- 写入按 1 MiB 分块。

`report.cpp` 生成 UTF-8 JSON；字段见 README。报告不采集构建路径/环境变量。

## 8. 错误模型

- 解析器：`bool f(..., std::string& error)`；错误是英文、面向开发者/CLI。
- Win32：`std::wstring` + `FormatMessageW`；在 CLI 边界转 UTF-8/宽字符控制台输出。
- 单文件读取失败 → 该文件 `partial`/`skipped`，不终止整个恢复。
- 卷级错误（boot/MFT/根目录不可读）→ 命令失败，退出码 1。
- 报告写入失败 → 命令失败，但已恢复文件保留。

## 9. XP 约束的实现位置

| 约束 | 位置 |
|---|---|
| 32 位 | `CMakeLists.txt` 检查 `CMAKE_SIZEOF_VOID_P==4` |
| v141_xp | `CMakeLists.txt` 检查 `MSVC_VERSION==1916` |
| `/MT` | `CMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded` |
| 子系统 5.01 | `add_link_options(/SUBSYSTEM:CONSOLE,5.01)` |
| `_WIN32_WINNT=0x0501` | `add_compile_definitions` + toolchain |
| 无 `std::filesystem`/线程 | 代码审查 + `scripts/check-xp-compat.ps1` |
| 控制台 Unicode | `platform/console.cpp`（`WriteConsoleW`，重定向时 UTF-8） |

## 10. 测试策略

- **单元测试**（`tests/`）：纯内存构造，不依赖真实磁盘；覆盖字节序、MBR/EBR、
  NTFS boot/runlist/FILE record、FAT boot/目录/LFN、雕刻、路径安全。
- **合成镜像集成测试**：`tests/images/make_fixtures.py` 生成确定性 FAT16 与 NTFS
  镜像；CTest 调用 `info`/`scan`/`recover`/`carve`。
- **XP 冒烟**：手工清单，验证 loader/CRT/控制台/物理盘/同盘保护。
- **发布检查**：`dumpbin /headers`、`/dependents`、`/imports` +
  `scripts/check-xp-compat.ps1`。

## 11. 后续扩展点

- NTFS：`$ATTRIBUTE_LIST` 跟随、压缩单元、更多 `$FILE_NAME` 时间戳输出。
- FAT：FAT32 高位候选枚举 + 内容签名验证（当前为低 16 位保守策略）。
- 雕刻：更多签名、碎片感知（需要更复杂的边界判定，不在当前范围）。
- 报告：CSV/JSONL 流式输出，便于大卷。
- 测试：真实介质回归集（去标识化）、XP 自动化（需专用 VM 农场）。

扩展时保持：只读、无网络、无动态插件 ABI、许可证兼容、XP API 面。
