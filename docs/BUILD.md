# BUILD.md — 构建与工具链

DiskReco 的可分发配置是 32 位 Windows XP SP3 控制台程序，静态链接 CRT，不依赖 VC
运行库。主配置 `xp-x86` 使用 **Ninja + v141 编译器 + Windows SDK 7.1A + 静态 UCRT**；
`xp-x86-vs` 是等价的 MSBuild `v141_xp` 回退配置。

开发/测试可以使用现代工具集（`dev-x86`），但产物名为 `diskreco_dev.exe`，**永不发布**。

---

## 1. 前置组件

### 1.1 Visual Studio 2022

安装 “使用 C++ 的桌面开发”，并在 **单个组件** 中额外安装：

- **C++ Windows XP Support for VS 2017 (v141) tools [Deprecated]**
  - 安装后 `VC\Tools\MSVC\14.16.27023` 存在；
  - 同时注册 MSBuild 的 `v141_xp` 平台工具集。
- **Windows 10 SDK (10.0.10240.0)**（或保留该版本的 UCRT）
  - XP 工具集使用其中的**静态 UCRT**：`libucrt.lib`；
  - 路径：`C:\Program Files (x86)\Windows Kits\10\Include\10.0.10240.0\ucrt`
    与 `...\Lib\10.0.10240.0\ucrt\x86`。
- **Windows SDK 7.1A**
  - 提供 XP 兼容的 Win32 头文件/导入库；
  - 路径：`C:\Program Files (x86)\Microsoft SDKs\Windows\v7.1A`；
  - 通常随 XP 组件安装，也可单独安装 “Microsoft Windows SDK for Windows 7”。

### 1.2 Ninja

**Ninja 通常已经安装**，随 Visual Studio 的 CMake 组件一起提供：

```text
C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe
```

验证：

```powershell
& "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe" --version
```

不需要单独安装。`scripts/build-xp.ps1` 会自动找到它。

如果该文件确实不存在（未安装 “C++ CMake tools for Windows”），任选一种方式：

```powershell
# 方式 1：winget
winget install Ninja-build.Ninja

# 方式 2：pip（安装到当前 Python 环境）
python -m pip install ninja

# 方式 3：Scoop / Chocolatey
scoop install ninja
choco install ninja
```

安装后确保 `ninja --version` 可执行，或把其目录加入 `PATH`。

### 1.3 CMake

CMake 3.21+（建议 3.25+）。

---

## 2. 推荐：使用构建脚本

从仓库根目录：

```powershell
# 配置 + 构建 + 运行单元测试
.\scripts\build-xp.ps1

# 只构建，不跑测试
.\scripts\build-xp.ps1 -Test:$false

# Debug 版（仍是 XP 配置）
.\scripts\build-xp.ps1 -Configuration Debug

# 清空 .build\xp-x86 重建
.\scripts\build-xp.ps1 -Clean
```

脚本会：

1. 用 `vswhere` 找到带 v141 14.16 的 VS 安装；
2. 定位 Windows SDK 7.1A 与 UCRT 10.0.10240.0；
3. 定位 Ninja（VS 自带）；
4. 执行 `vcvarsall.bat x86 -vcvars_ver=14.16`；
5. 设置 XP 工具集所需的 `INCLUDE`/`LIB`（v141 + UCRT + SDK 7.1A）；
6. 运行 `cmake --preset xp-x86`、构建、以及 `ctest --preset xp-x86`。

产物：

```text
.build/xp-x86/diskreco.exe
```

> **注意**：VS2022 的 `vcvarsall.bat` **不接受 `x86_xp` 参数**。XP 工具集不是通过
> `x86_xp` 环境启用的，而是“v141 编译器 + SDK 7.1A + 静态 UCRT + `_USING_V110_SDK71_`
> + 子系统 5.01”的组合。脚本已处理这些细节。

---

## 3. 手动 Ninja 构建

在普通 `cmd.exe` 中逐行执行（路径按实际安装调整）：

```bat
set "PATH=C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja;%PATH%"

call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvarsall.bat" x86 -vcvars_ver=14.16

set "INCLUDE=%VCToolsInstallDir%include;C:\Program Files (x86)\Windows Kits\10\Include\10.0.10240.0\ucrt;C:\Program Files (x86)\Microsoft SDKs\Windows\v7.1A\Include"
set "LIB=%VCToolsInstallDir%lib\x86;C:\Program Files (x86)\Windows Kits\10\Lib\10.0.10240.0\ucrt\x86;C:\Program Files (x86)\Microsoft SDKs\Windows\v7.1A\Lib"
set "WindowsSdkDir_71A=C:\Program Files (x86)\Microsoft SDKs\Windows\v7.1A\"

cmake --preset xp-x86
cmake --build --preset xp-x86
ctest --preset xp-x86
```

工具链文件（`cmake/toolchain-xp-x86.cmake`）会检查：

- `VSCMD_ARG_TGT_ARCH=x86`；
- `VCToolsVersion` 是 `14.16.*`；
- `WindowsSdkDir_71A` 已设置；
- 加入 `_WIN32_WINNT=0x0501`、`_USING_V110_SDK71_` 与 `/SUBSYSTEM:CONSOLE,5.01`。

---

## 4. VS / MSBuild 回退配置

如果不想手工配置 Ninja 环境，可以使用已注册的 `v141_xp` 平台工具集：

```powershell
cmake --preset xp-x86-vs
cmake --build --preset xp-x86-vs
ctest --preset xp-x86-vs
```

产物：

```text
.build/xp-x86-vs/Release/diskreco.exe
```

该配置由 MSBuild 自动选择 SDK 7.1A + UCRT 10.0.10240.0，并定义
`_USING_V110_SDK71_`。构建时出现 `MSB8051`（XP 支持已弃用）是预期警告。

---

## 5. 开发构建与测试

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

`diskreco_dev.exe` 会打印 “development build - not XP-compatible”，不请求管理员权限。
镜像级 CLI 测试只在 `dev-x86` 下注册；XP 构建的 CLI 带
`requireAdministrator` manifest，非提权 CTest 无法启动它，因此 XP 配置只跑单元测试，
其余按 [`docs/xp-smoke-test.md`](xp-smoke-test.md) 手工验证。

---

## 6. clangd / compile_commands.json

`xp-x86` 预设设置 `CMAKE_EXPORT_COMPILE_COMMANDS=ON`，生成
`.build/xp-x86/compile_commands.json`。仓库根目录的 `.clangd` 指向该文件，并补充
`_WIN32_WINNT=0x0501` 等定义。

先完成一次 `xp-x86` 配置，编辑器诊断才会使用 XP 标志。若只有 `dev-x86`，可临时把
`.clangd` 的 `CompilationDatabase` 改为 `.build/dev-x86`，但注意这不会验证 XP API
兼容性。

---

## 7. 打包

```powershell
cmake --install .build/xp-x86 --prefix stage
# 或
cpack --config .build/xp-x86/CPackConfig.cmake -G ZIP
```

安装/打包内容：

```text
diskreco.exe
LICENSE
README.md
CHANGELOG.md
SECURITY.md
CONTRIBUTING.md
THIRD_PARTY_NOTICES.md
docs/PROJECT_SIGNALS.md
docs/LEGAL_COMPLIANCE.md
docs/BUILD.md
docs/ARCHITECTURE.md
docs/xp-smoke-test.md
```

不要只发 exe。AGPL-3.0 §6 要求随附相应源码或有效书面要约；构建脚本属于相应源码。
开发构建的 exe 不会被安装/打包。

---

## 8. 发布前验证

```powershell
# 必须是 x86、子系统 5.01、只有 KERNEL32.dll
dumpbin /headers .build\xp-x86\diskreco.exe | findstr /i "machine subsystem"
dumpbin /dependents .build\xp-x86\diskreco.exe

# 源码与二进制 XP API 扫描
.\scripts\check-xp-compat.ps1 -Binary .build\xp-x86\diskreco.exe
```

预期：

```text
14C machine (x86)
5.01 operating system version
5.01 subsystem version
KERNEL32.dll
```

然后在一台 **Windows XP SP3 x86 虚拟机/真机** 上执行
[`docs/xp-smoke-test.md`](xp-smoke-test.md)。现代 Windows 上能运行不代表 XP 能加载；
XP 的 loader 对导入表、manifest、CRT 初始化更敏感。

---

## 9. 常见问题

**`vcvarsall.bat` 报 “Invalid argument found : x86_xp”**

VS2022 不支持该参数。使用 `scripts/build-xp.ps1`，或按第 3 节手动执行
`vcvarsall.bat x86 -vcvars_ver=14.16` 并设置 SDK 7.1A/UCRT 的 `INCLUDE`/`LIB`。

**链接报 `LNK1104: 无法打开文件 libucrt.lib`**

`INCLUDE`/`LIB` 缺少 Windows 10 SDK 10.0.10240.0 的 UCRT 路径，或未安装该 SDK。
使用脚本；或按第 3 节补上 `...\10.0.10240.0\ucrt\...`。

**链接报 `libcmt.lib` / `vcruntime` 缺失**

`LIB` 缺少 `%VCToolsInstallDir%lib\x86`，或 `vcvarsall` 没带
`-vcvars_ver=14.16`（误用了 v143 编译器/库）。

**找不到 Ninja**

Ninja 已随 VS CMake 组件提供；确认路径
`...\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe`。也可
`winget install Ninja-build.Ninja` 或 `python -m pip install ninja`。

**CMake 报 “The XP build requires the v141_xp toolset (MSVC 19.16)”**

当前不是 v141 环境。运行 `scripts/build-xp.ps1`；不要修改检查来绕过。

**`diskreco.exe` 在 Windows 10/11 上双击提示需要管理员权限**

这是发布版的 `requireAdministrator` manifest，符合设计。镜像级测试用
`diskreco_dev.exe`；XP 发布版按冒烟清单测试。

**测试在 `dev-x86` 通过，但 XP 上崩溃**

现代工具集允许的 API/CRT 初始化可能不存在于 XP。检查 `dumpbin /imports`，运行
`scripts/check-xp-compat.ps1`，并在 XP 虚拟机复现。不要把 dev 构建当作发布候选。
