<!-- SPDX-License-Identifier: AGPL-3.0-only -->
## 摘要

<!-- 一两句话说明改动与动机 -->

## 类型

- [ ] Bug 修复
- [ ] 新功能
- [ ] 解析器/格式支持
- [ ] 构建/工具链
- [ ] 文档/许可证
- [ ] 测试

## 许可证影响（必填）

- [ ] 未引入第三方代码或依赖
- [ ] 引入了第三方代码/依赖；已在下表登记，并确认与 AGPL-3.0-only 兼容

| 名称 | 版本 | 许可证（SPDX） | 来源 URL | 兼容性说明 |
|---|---|---|---|---|
|  |  |  |  |  |

- [ ] 未复制 TestDisk/PhotoRec 或其他 GPL-2.0-only 代码
- [ ] 新文件有 SPDX 头与版权行
- [ ] 如修改了文档中的 AGPL/可接受使用措辞，已同步 `docs/PROJECT_SIGNALS.md` 与
      `docs/LEGAL_COMPLIANCE.md`

## XP 兼容性（必填）

- [ ] 未引入 Vista+ API（`GetTickCount64`、`PathCch*`、`bcrypt*`、`CreateFile2` 等）
- [ ] 未引入 `std::filesystem` / `std::thread` / 网络库 / 动态插件 ABI
- [ ] `dev-x86` 构建与测试通过
- [ ] 如本机有 v141_xp：`xp-x86` 构建通过；否则说明未验证原因
- [ ] 未把 `diskreco_dev.exe` 作为发布产物

## 安全与只读

- [ ] 源设备/镜像仍只以 `GENERIC_READ` 打开；无写源路径
- [ ] 新增磁盘结构访问有边界/溢出检查
- [ ] 输出路径经过 `recovery::Writer`；无路径穿越/覆盖
- [ ] 无网络/遥测/自动更新/远程操作
- [ ] 无加密绕过/凭据获取逻辑

## 测试

- [ ] 新增/更新单元测试
- [ ] `ctest --preset dev-x86` 通过
- [ ] 如涉及镜像/CLI，更新或新增 `tests/images/` 用例
- [ ] 如涉及 XP 行为，更新 `docs/xp-smoke-test.md` 并说明手工验证结果

## 文档

- [ ] README/ARCHITECTURE/BUILD 已同步
- [ ] 报告字段/CLI 选项变化已记录
- [ ] `THIRD_PARTY_NOTICES.md` 已更新（如需要）
- [ ] 提交包含 DCO `Signed-off-by`

## 备注

<!-- 风险、未覆盖场景、后续工作 -->
