# BUILD.md — 构建与工具链

DiskReco 只有一个**可分发**配置：`xp-x86`。它将 C++17 代码编译为 32 位 Windows XP
SP3 控制台程序，静态链接 CRT，不依赖 VC 运行库。

开发/测试可以使用现代工具集（`dev-x86`），但产物带 `_dev` 名称，**永不发布**。

---

## 1. 前置组件

### 发布构建（`xp-x86`）

- **Visual Studio 2022**（或 2019）with “使用 C++ 的桌面开发”；
- **C++ Windows XP Support for VS 2017 (v141) tools [Deprecated]**
  - 在 Visual Studio Installer → “单个组件”中搜索 `XP`；
  - 安装后 `VC\Auxiliary\Build\vcvarsall.bat` 支持 `x86_xp`；
  - 编译器版本应为 **19.16.x**（v141）。
- **Ninja**：VS 自带的 CMake 组件通常包含
  `Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe`；也可单独安装并加入
  `PATH`。`scripts/build-xp.ps1` 会自动查找。
- **CMake 3.21+**（建议 3.25+）；
- Windows SDK：由 v141_xp 组件提供兼容的 XP 头文件/导入库；不要用 v143 的 SDK
  代替 XP 库。

验证环境：

```bat
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvarsall.bat" x86_xp
cl
```

`cl` 输出应包含 `19.16.xxxxx for x86`。如果仍是 19.4x，说明当前 prompt/toolset
不是 v141_xp，CMake 会在配置阶段拒绝。

### 开发构建（`dev-x86`）

- Visual Studio 2022 + “使用 C++ 的桌面开发”；
- CMake 3.21+；
- 不需要 v141_xp / Ninja；使用 VS 生成器。

---

## 2. 构建脚本

从仓库根目录：

```powershell
# 自动定位 VS、进入 x86_xp 环境、配置、构建、运行测试
.\scripts\build-xp.ps1

# 只配置/构建，不跑测试
.\scripts\build-xp.ps1 -Test:$false

# Debug 版（仍是 v141_xp）
.\scripts\build-xp.ps1 -Configuration Debug

# 清掉 .build\xp-x86 再重建
.\scripts\build-xp.ps1 -Clean
```

如果脚本报“找不到 v141_xp”，按第 1 节安装组件，或改用开发构建。

## 3. 手动构建（发布）

```bat
call "...\VC\Auxiliary\Build\vcvarsall.bat" x86_xp
cmake --preset xp-x86
cmake --build --preset xp-x86
ctest --preset xp-x86
```

产物：

```text
.build/xp-x86/diskreco.exe
```

配置会检查：

- 32 位编译；
- `MSVC_VERSION == 1916`；
- `DISKRECO_DEV_BUILD=OFF`；
- `/SUBSYSTEM:CONSOLE,5.01`；
- 静态 CRT `/MT`。

## 4. 开发构建与测试

```powershell
cmake --preset dev-x86
cmake --build --preset dev-x86
ctest --preset dev-x86
```

产物：

```text
.build/dev-x86/Debug/diskreco_dev.exe
.build/dev-x86/Debug/diskreco_tests.exe
```

`diskreco_dev.exe` 会打印 “development build - not XP-compatible”，并且不请求
管理员权限（只用于镜像测试）。不要在发布包、安装包、容器镜像或面向用户的下载中
包含它。

## 5. clangd / compile_commands.json

`xp-x86` 预设设置 `CMAKE_EXPORT_COMPILE_COMMANDS=ON`，生成
`.build/xp-x86/compile_commands.json`。仓库根目录的 `.clangd` 指向该文件，并补充
`_WIN32_WINNT=0x0501` 等定义。

先完成一次 `xp-x86` 配置，编辑器诊断才会使用 XP 标志。若只有 `dev-x86`，可临时把
`.clangd` 的 `CompilationDatabase` 改为 `.build/dev-x86`，但注意这不会验证 XP API
兼容性。

## 6. 打包

```powershell
cmake --install .build/xp-x86 --prefix stage
# 或
cpack --config .build/xp-x86/CPackConfig.cmake -G ZIP
```

安装/打包内容应包含：

```text
diskreco.exe
LICENSE
README.md
SECURITY.md
THIRD_PARTY_NOTICES.md
docs/PROJECT_SIGNALS.md
docs/LEGAL_COMPLIANCE.md
docs/BUILD.md
docs/xp-smoke-test.md
```

不要只发 exe。AGPL-3.0 §6 要求随附相应源码或有效书面要约；构建脚本属于相应源码。

## 7. 发布前验证

```powershell
# 子系统版本必须是 5.01
dumpbin /headers .build\xp-x86\diskreco.exe | findstr /i subsystem

# 依赖应只有 KERNEL32.dll（静态 CRT）
dumpbin /dependents .build\xp-x86\diskreco.exe

# 静态检查源码中的 Vista+ API / std::filesystem
.\scripts\check-xp-compat.ps1 -Binary .build\xp-x86\diskreco.exe
```

然后在一台 **Windows XP SP3 x86 虚拟机/真机**上执行
[`docs/xp-smoke-test.md`](xp-smoke-test.md)。现代 Windows 上能运行不代表 XP 能加载；
XP 的 loader 对导入表、manifest、CRT 初始化更敏感。

## 8. 常见问题

**CMake 报 “The XP build requires the v141_xp toolset (MSVC 19.16)”**

当前环境不是 `x86_xp`。运行 `vcvarsall.bat x86_xp`，或直接用
`scripts/build-xp.ps1`。不要修改 CMake 检查来绕过；用 v143 产物冒充 XP 构建会
在 XP 上加载失败或缺少 API。

**找不到 Ninja**

Ninja 不在 `PATH`。把 VS 的 `...\CMake\Ninja` 目录加入 `PATH`，或安装 Ninja。
`build-xp.ps1` 会自动搜索常见位置。

**“C++ Windows XP Support” 组件找不到**

VS Installer 的“单个组件”里搜索 `XP`/`v141`；不同 VS 版本的显示名称可能略有差异。
该组件已标记 Deprecated，但仍可从 VS Installer 安装。

**链接报 `/SUBSYSTEM` 冲突或 CRT 符号缺失**

说明用的不是 v141_xp 的 XP 库，或混入了现代 SDK 的库。重新在 `x86_xp` 环境中从空
构建目录配置。不要在普通 x86 prompt 里配置 `xp-x86`。

**`rc.exe` / manifest 错误**

本版本不再使用自定义 `.rc`；UAC manifest 由链接器
`/MANIFESTUAC:level='requireAdministrator'` 生成。若看到旧的 `generated/diskreco.rc`，
删除 `.build` 重新配置。

**测试在 `dev-x86` 通过，但 XP 上崩溃**

现代工具集允许的 API/CRT 初始化可能不存在于 XP。检查 `dumpbin /imports`，运行
`scripts/check-xp-compat.ps1`，并在 XP 虚拟机复现。不要把 dev 构建当作发布候选。
