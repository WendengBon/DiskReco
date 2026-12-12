# 合成测试镜像

本目录的 `.img` 文件由 [`make_fixtures.py`](make_fixtures.py) 生成，用于 CTest 的
`info` / `scan` / `recover` / `carve` 集成测试。它们**不包含任何真实用户数据**，
也不是可启动磁盘；只是满足解析器所需结构的合成镜像。

重新生成：

```powershell
python tests/images/make_fixtures.py
```

生成是确定性的；CI 会重新生成并确认与提交的二进制完全一致。

## fat16-deleted.img

- 4 MiB 磁盘，MBR 分区 1（类型 `0x06`，起始 LBA 2048，6144 扇区）。
- FAT16，512 字节簇，2 个 FAT，512 个根目录项。
- 内容：
  - `KEEP.TXT`（in-use）
  - 删除的 `DELETED.TXT`（恢复名 `_ELETED.TXT`，FAT 链已清零）
  - 删除的 `REPORT.TXT`（恢复名 `_EPORT.TXT`）
  - `SUB` 目录（in-use）中的删除文件 `INNER.TXT`（恢复名 `_NNER.TXT`）
  - 空闲簇中的 PDF 与 JPEG 数据，用于雕刻测试

## ntfs-deleted.img

- 1 MiB 超软盘（无 MBR），NTFS 3.1，4096 字节簇，1024 字节文件记录。
- `$MFT` 位于 LCN 4，共 32 条记录（其中 4 条初始化）。
- 删除文件 `\deleted.dat`，1234 字节，非常驻 `$DATA`，runlist 指向 LCN 20。
- 其余 MFT 记录为零，扫描会报告“跳过的损坏记录”，这是预期行为。

## SHA-256

生成后记录（由脚本输出）：

```text
fat16-deleted.img  6d34257982d0c91c8d193cf12bd8a746b786c01177097b7a95c15bab02da03c7
ntfs-deleted.img   1d807f687ca1b222cdd8f024a771ebd993d2d1a2c2dc5515f3044af0907741a1
```

更新生成脚本后，请同时更新本文件与提交的镜像；CI 会检查一致性。

## 许可证

这些镜像与生成脚本以 AGPL-3.0-only 随项目分发。
