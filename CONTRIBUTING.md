# CONTRIBUTING

感谢参与 DiskReco。提交前请阅读 [`AGENTS.md`](AGENTS.md)、
[`docs/PROJECT_SIGNALS.md`](docs/PROJECT_SIGNALS.md) 与
[`docs/LEGAL_COMPLIANCE.md`](docs/LEGAL_COMPLIANCE.md)。

## 1. 许可与来源

- 本项目以 **AGPL-3.0-only** 分发。
- 提交贡献即表示你同意以 AGPL-3.0-only 授权你的贡献，并确认你有权这样做。
- 每个 commit 使用 DCO 签署（`git commit -s`）：

```text
Signed-off-by: Your Name <you@example.com>
```

- **禁止提交来源不明的代码**。不要复制 TestDisk/PhotoRec（GPL-2.0）或其他
  GPL-2.0-only 代码；参考格式规范和算法思想时，请在 PR 中说明独立实现依据。
- 新增依赖必须先过许可证审查，更新 `THIRD_PARTY_NOTICES.md`。当前项目保持零第三方
  运行时依赖；引入依赖需要充分理由。

## 2. 开发环境与构建

- 发布构建：`xp-x86`（Ninja + v141 14.16 + Windows SDK 7.1A + 静态 UCRT + `/MT` +
  `5.01` 子系统），或等价的 `xp-x86-vs`（MSBuild `v141_xp`）；见
  [`docs/BUILD.md`](docs/BUILD.md)。
- 日常测试：`dev-x86`（VS 2022 / v143），产物为 `diskreco_dev.exe`，不可发布。
- 提交前至少运行：

```powershell
cmake --preset dev-x86
cmake --build --preset dev-x86
ctest --preset dev-x86
.\scripts\check-xp-compat.ps1
```

- 如果本机有 v141_xp，再运行 `.\scripts\build-xp.ps1`，并在 XP 虚机上按
  [`docs/xp-smoke-test.md`](docs/xp-smoke-test.md) 抽查。

## 3. 代码要求

- C++17，4 空格缩进，UTF-8，文件头 SPDX。
- 只读不变量：源设备/镜像不得出现写路径；不要添加 `GENERIC_WRITE`。
- 所有偏移/长度/簇号用 `uint64_t`，使用 `core/checked.h`；不允许用 `int` 算偏移。
- 所有磁盘结构访问先验证边界；损坏元数据必须返回错误，不得越界。
- 解析器通过 `BlockReader` 访问数据，以便单元测试。
- 不得引入 Vista+ API、`std::filesystem`、`std::thread`、网络库或动态插件 ABI。
- 输出路径必须经过 `recovery::Writer`；不得直接拼接用户提供的路径写文件。
- 错误信息不要包含用户私密路径以外的敏感数据；报告不要包含构建路径。
- 新代码需要测试：
  - 解析器 → 内存镜像单元测试；
  - CLI/端到端 → `tests/images/` 合成镜像；
  - 路径/安全 → `tests/test_path_safety.cpp` 类测试。

## 4. 代码风格

- 命名空间 `diskreco`；文件内辅助函数放匿名命名空间。
- 头文件用 `#pragma once`。
- 错误返回 `bool` + `std::string& error`（解析器）或 `std::wstring`（Win32）。
- 不引入异常作为常规控制流；测试框架除外。
- 注释解释“为什么”，不要复述代码。涉及取证/安全决策的地方必须写清楚。
- 不要用 `using namespace std;`。

## 5. PR 流程

1. Fork / 分支，提交小而聚焦的改动。
2. 填写 `.github/PULL_REQUEST_TEMPLATE.md`，特别是“许可证影响”和“XP 兼容性”。
3. 确保 CI（`dev-check`）通过。
4. 维护者审查；涉及以下内容需要额外审查：
   - 新增依赖/许可证；
   - 源 I/O、输出路径、权限；
   - 新雕刻格式或文件系统解析；
   - 文档中的 AGPL/可接受使用措辞。
5. 合并前不要 squash 掉 DCO `Signed-off-by`。

## 6. 报告安全问题

不要在公开 issue 中披露漏洞细节。按 [`SECURITY.md`](SECURITY.md) 的私密渠道报告。

## 7. 文档信号同步

修改以下内容时，必须同步检查：

| 改动 | 同步文件 |
|---|---|
| 新功能/限制 | `README.md`、`docs/ARCHITECTURE.md` |
| 商用/SaaS/插件 ABI 立场 | `docs/PROJECT_SIGNALS.md`、`docs/LEGAL_COMPLIANCE.md` |
| 许可证/依赖 | `LICENSE` 不变；`THIRD_PARTY_NOTICES.md`、`AGENTS.md` |
| XP 工具链/API | `docs/BUILD.md`、`docs/xp-smoke-test.md`、`scripts/check-xp-compat.ps1` |

## 8. DCO 全文

```text
Developer Certificate of Origin
Version 1.1

By making a contribution to this project, I certify that:

(a) The contribution was created in whole or in part by me and I have the right to
    submit it under the open source license indicated in the file; or
(b) The contribution is based upon previous work that, to the best of my knowledge,
    is covered under an appropriate open source license and I have the right under
    that license to submit that work with modifications, whether created in whole
    or in part by me, under the same open source license (unless I am permitted to
    submit under a different license), as indicated in the file; or
(c) The contribution was provided directly to me by some other person who certified
    (a), (b) or (c) and I have not modified it.

(d) I understand and agree that this project and the contribution are public and
    that a record of the contribution (including all personal information I submit
    with it, including my sign-off) is maintained indefinitely and may be
    redistributed consistent with this project or the open source license(s)
    involved.
```
