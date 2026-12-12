# THIRD_PARTY_NOTICES

DiskReco 当前**不包含第三方运行时依赖**。可执行文件只链接 Windows 系统库
（`KERNEL32.dll`）与静态 MSVC CRT；这些属于系统库/工具链，不属于随附的第三方作品。

## 当前依赖

| 组件 | 版本 | 许可证 | 用途 | 分发方式 |
|---|---|---|---|---|
| MSVC CRT | v141_xp 对应版本 | Microsoft 许可 | 静态链接运行时（`/MT`） | 系统/工具链，不单独分发 |
| Windows SDK / XP 兼容库 | 由 VS 组件提供 | Microsoft 许可 | Win32 API 头文件与导入库 | 系统/工具链，不单独分发 |

## 开发/测试工具（不随二进制分发）

| 工具 | 用途 | 许可证 |
|---|---|---|
| CMake | 构建 | BSD-3-Clause |
| Ninja | 构建 | Apache-2.0 |
| Python 3 | 生成合成测试镜像（`tests/images/make_fixtures.py`） | PSF License |
| clangd | 编辑器语言服务 | Apache-2.0 with LLVM exceptions |
| Visual Studio 2022 | 编译器/IDE | Microsoft 许可 |

这些工具不进入发布二进制；它们的存在不改变 DiskReco 的 AGPL-3.0-only 许可。

## 明确未使用

- **TestDisk / PhotoRec**：GPL-2.0。DiskReco 不复制、不链接、不改编其代码。
  文件系统解析参考公开规范（Microsoft FAT/NTFS 文档、厂商资料）独立实现。
- 任何 GPL-2.0-only 库。
- 任何专有/许可证未知的二进制 blob。
- 任何网络、遥测、自动更新或云服务 SDK。

## 新增依赖的登记模板

引入第三方代码时，在 PR 中补充以下条目，并在本文件保留：

```text
Name:
Version / commit:
Upstream URL:
License (SPDX):
Files used:
Modifications (if any):
License text location:
AGPL-3.0-only compatibility rationale:
```

同时：

- 将完整许可证文本放入 `LICENSES/`（如引入）；
- 保留原始版权声明；
- 在 `README.md` 或发布说明中说明；
- 更新 `docs/LEGAL_COMPLIANCE.md` 的检查项。

## 合成测试镜像

`tests/images/*.img` 由 `tests/images/make_fixtures.py` 生成，内容为合成的 FAT16 与
NTFS 结构，不含任何真实用户数据。它们以 AGPL-3.0-only 随项目分发。

## 版权

Copyright (C) 2026 DiskReco contributors。

本项目以 GNU Affero General Public License v3.0 only 分发；完整文本见 `LICENSE`。
