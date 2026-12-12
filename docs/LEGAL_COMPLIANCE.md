# LEGAL_COMPLIANCE.md — AGPL-3.0-only 义务操作化清单

本文件把 AGPL-3.0 的义务翻译成 DiskReco 的发布/分发检查项。它不是法律意见；
如有商业分发或诉讼风险，请咨询律师。

- 许可证：**AGPL-3.0-only**（`LICENSE` 原文，不删改）。
- 版权：Copyright (C) 2026 DiskReco contributors。
- 项目不提供任何商业例外、闭源例外或双许可。

---

## 1. 触发条件速查

### 1.1 分发（§4–§6）

只要你把二进制或修改版源码**交付给他人**（下载、拷贝、预装、SaaS 镜像交付等），
就发生“分发/conveying”，需要：

- 保留版权声明与许可证；
- 随附 `LICENSE`；
- 提供**相应源码**，或按 §6 提供有效的书面源码要约；
- 修改版标注修改日期与内容；
- 不附加额外限制（§10）。

### 1.2 网络交互（§13）

第 13 条**仅在双条件同时满足**时触发：

1. 你修改了 DiskReco；并且
2. 修改后的版本通过网络与远程用户交互（程序设计上明显通过网络接受请求/发送回复）。

因此：

| 情形 | 第 13 条 |
|---|---|
| 未修改，本地运行 | 不触发 |
| 修改，本地运行 | 不触发（但仍可能适用分发条款） |
| 未修改，作为 SaaS 提供 | 不触发（源码已由原项目公开） |
| 修改，作为 SaaS 提供 | **触发**，须向远程用户提供相应源码 |
| 通过 SSH/远程桌面运行本地未修改工具 | 不触发 |
| 通过 SSH/远程桌面运行本地**修改版**工具 | 不触发第 13 条（不是程序设计上的网络交互）；若同时分发修改版，仍适用 §4–§6 |

“碰巧在有网络的环境下运行”不等于远程交互。判断标准是**程序设计**是否通过网络
接受请求或发送回复。

### 1.3 相应源码（§1）

对 DiskReco，相应源码包括：

- `src/` 全部 C/C++ 源码与头文件；
- `CMakeLists.txt`、`CMakePresets.json`、`cmake/`、`scripts/`；
- 修改过的第三方库源码（如有）；
- 许可证、版权声明、修改说明；
- 生成、安装、运行对象代码所需的脚本。

不包括：Windows 系统库、未修改的 MSVC CRT/SDK、用户数据、恢复报告。

---

## 2. 依赖许可证审查

引入任何第三方代码前：

1. 记录名称、版本、来源 URL、许可证标识（SPDX）；
2. 对照下表；
3. 在 `THIRD_PARTY_NOTICES.md` 增加条目；
4. 在 PR 模板中勾选“许可证影响”。

| 上游许可证 | 与 AGPL-3.0-only 组合 | 动作 |
|---|---|---|
| AGPL-3.0-only | 可以 | 保留声明 |
| GPL-3.0-only / GPL-3.0-or-later | 可以，整体按 AGPL-3.0 | 在 NOTICE 注明；保留源码获取方式 |
| **GPL-2.0-only** | **不可以** | 拒绝；要求改为 GPL-3.0-or-later 或独立实现 |
| LGPL-2.1-only / LGPL-3.0 | 需逐案分析（动态链接/例外条款） | 默认拒绝；先询问维护者 |
| MIT / BSD-2 / BSD-3 | 可以 | 保留版权与许可证文本 |
| Apache-2.0 | 可以（与 GPLv3/AGPLv3 兼容） | 保留 NOTICE 与专利条款 |
| MPL-2.0 | 可以（文件级 copyleft） | 保留 MPL 文件与源码 |
| 专有 / 未知 / 评估版 | **不可以** | 拒绝，除非有明确法律意见与作者许可 |
| 公共领域 / CC0 | 可以 | 记录来源 |

**TestDisk / PhotoRec 特别规则**：其代码以 GPL-2.0 分发。不得复制、粘贴、改写其
代码或将其目标文件链接进 DiskReco。只能参考公开的文件系统规范、厂商文档与算法
思想，独立实现。代码审查中如发现相似结构，应要求贡献者说明独立来源。

本仓库目前没有第三方运行时依赖；仅使用 Windows SDK 与 MSVC CRT（系统库）。

---

## 3. 发布检查清单（每个 release）

### 3.1 许可证与源码

- [ ] `LICENSE` 是 AGPL-3.0 完整原文，未被修改。
- [ ] 每个源文件有 SPDX 头与版权行。
- [ ] 修改版有 `CHANGELOG`/发布说明，标注修改日期与内容。
- [ ] 源码包包含 `src/`、`CMakeLists.txt`、`CMakePresets.json`、`cmake/`、
      `scripts/`、`tests/`、`docs/`、`LICENSE`、`README.md`、`SECURITY.md`、
      `THIRD_PARTY_NOTICES.md`。
- [ ] 二进制包附 `LICENSE`、`README.md`、`docs/PROJECT_SIGNALS.md`、
      `docs/LEGAL_COMPLIANCE.md`、`docs/BUILD.md`。
- [ ] 如果只发二进制：提供与二进制完全对应的源码，或符合 §6 的书面要约
      （有效期、获取方式、邮寄成本说明）。
- [ ] 二进制与源码包的 SHA-256 校验和同时发布。
- [ ] `THIRD_PARTY_NOTICES.md` 与实际依赖一致。

### 3.2 工程与信号

- [ ] `README.md` 保留：只读、不绕过加密、不远程操作、合法授权前提。
- [ ] `README.md` 对 AGPL 第 13 条使用**双条件**表述。
- [ ] `docs/PROJECT_SIGNALS.md` 与当前功能一致（尤其“无动态插件 ABI”）。
- [ ] `SECURITY.md` 的“XP 不是安全支持目标”表述仍在。
- [ ] 发布说明没有暗示原作者为下游背书。
- [ ] 没有把 `diskreco_dev.exe`（v143 开发构建）放入发布包。
- [ ] XP 构建通过 `docs/xp-smoke-test.md` 清单。
- [ ] 导出的 JSON 报告不包含构建树路径、仓库路径或环境变量。
- [ ] `scripts/check-xp-compat.ps1` 无高危命中。

### 3.3 网络与可接受使用

- [ ] 代码中没有 socket/WinINet/WinHTTP/URL 下载/遥测/自动更新。
- [ ] 没有监听端口、没有远程控制、没有凭据获取或解密逻辑。
- [ ] 没有写源设备的代码路径；`GENERIC_WRITE` 不出现在 `platform/disk_io.cpp`。
- [ ] 输出位置检查（同一物理磁盘拒绝）仍生效。
- [ ] 文档明确“仅用于你拥有或获授权检查的介质”。

---

## 4. 修改版标识模板

在修改版 `README` 或 `NOTICE` 顶部加入：

```text
This is a modified version of DiskReco.
Original project: <repository URL>
Modification date: YYYY-MM-DD
Changes: <one-line summary, link to diff if available>
License: AGPL-3.0-only (see LICENSE)
Source for this modified version: <URL or written offer details>
```

修改日期应更新到最近一次实质性修改；不要只改版本号。

---

## 5. 中国法下的边界声明

《中华人民共和国刑法》第 285 条第 2 款（非法获取计算机信息系统数据罪）的不法
核心在于**非法获取涉及节点接入的权限认证数据**。DiskReco 的设计边界：

- 不获取、不绕过、不破解密码、密钥、令牌或任何认证凭据；
- 不攻击、不连接、不操作远程系统；
- 只读本地介质；用户必须已经合法拥有对目标介质的访问权限（物理持有、管理员
  权限或明确书面授权）。

README 与 `SECURITY.md` 中的可接受使用声明是**项目意图的公开记录**，不是法律
免责声明。开源许可证的“按现状提供/不提供担保”条款不替代当地法律合规。

建议对外文本（英文，可原样放入文档）：

> Only run DiskReco against media you own or have explicit written authorization to
> examine. Recovering data from a device you do not have the right to access is
> illegal in most jurisdictions. DiskReco is read-only: it does not defeat
> encryption, does not bypass passwords or access controls, and does not touch
> remote or network systems.

---

## 6. 第 13 条合规操作（仅当修改 + 网络服务）

如果下游确实要运营“修改版 + 网络交互”的服务：

1. 在服务界面提供显著、可直接访问的“获取相应源码”入口；
2. 提供与线上二进制完全对应的源码（含构建脚本），而不是仅提供上游链接；
3. 源码获取不要求付费、注册或额外许可；
4. 保留修改说明与日期；
5. 若服务更新，源码同步更新；
6. 记录版本与部署时间，以便证明对应关系；
7. 不要在源码上附加“仅限非商业使用”等额外限制（§10）。

如果只是**未修改**的 DiskReco 作为本地工具运行，或未修改版本作为服务提供，
不需要重复披露源码；但不要移除版权与许可证，也不要虚假声称项目为你的服务背书。

---

## 7. 记录与争议应对

- 保留每次 release 的源码包、二进制、校验和、发布说明与依赖清单。
- 保留贡献者的 DCO/许可声明（见 `CONTRIBUTING.md`）。
- 如收到许可证投诉：先停止分发相关版本，核对源码对应关系，再与投诉方沟通；
  不要在公开渠道披露用户数据或安全细节。
- 如涉及刑事风险咨询，应联系当地律师，而不是依赖本项目文档。
