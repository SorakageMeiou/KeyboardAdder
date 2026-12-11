# KeyboardAdder

在无需打开 Windows 设置界面的情况下，直接向系统添加键盘布局（当前实现：`Deu-Tastatur` 德语（德国）键盘 `de-DE` / `00000407`）。

## 实现原理

### 1. 系统版本识别（区分 Windows 10+ 与 Windows 7-）

- **原生可执行程序（`Deu-Tastatur.exe`）**
  - 动态加载 `ntdll.dll` 并调用 `RtlGetVersion` 获取真实内核版本号（`dwMajorVersion`、`dwMinorVersion`、`dwBuildNumber`），避免 `GetVersionEx` 在 Windows 8.1 及以上未声明兼容性清单时返回伪装版本号 `6.2`。
  - 通过 `IsWow64Process` 判断当前是否运行于 64 位系统的 WoW64 子系统下，调用系统组件时优先定位 `%SystemRoot%\Sysnative` 以确保调用原生架构的系统进程。
- **批处理脚本（`Deu-Tastatur.bat`）**
  - 解析 `ver` 命令输出的版本字符串，并结合注册表 `HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\CurrentMajorVersionNumber` 进行联合判断。
- **分支判定规则**
  - 主版本 `>= 10`（Windows 10 / Windows 11，其中 `Build >= 22000` 识别为 Windows 11）及支持现代语言配置接口的 `6.2` / `6.3`（Windows 8 / 8.1）走 **Windows 10+** 分支。
  - `6.1`（Windows 7）、`6.0`（Windows Vista）及 `<= 5.x`（Windows XP 及早期版本）走 **Windows 7-** 分支。

### 2. Windows 10+ 添加原理（User Profile 语言列表）

Windows 8/10/11 的输入法与键盘布局由用户语言配置文件（`HKCU\Control Panel\International\User Profile` 与 Text Services Framework）统一管理。

1. 调用系统内置的 PowerShell `International` 模块（`Get-WinUserLanguageList` / `Set-WinUserLanguageList`）：
   - 若语言列表中已存在 `de-DE`（或 `de-DE-*`），检查其 `InputMethodTips` 是否已包含德语（德国）QWERTZ 键盘布局标识 `0407:00000407`；若缺失则补充该布局，若已存在则跳过。
   - 若不存在 `de-DE`，则通过 `New-WinUserLanguageList 'de-DE'` 构造语言对象并追加至现有语言列表末尾，随后调用 `Set-WinUserLanguageList -LanguageList ... -Force` 立即生效并保留原有输入法顺序。
2. 当系统策略限制 PowerShell 执行时，EXE 版本自动回退至调用系统内置 `input.dll` 导出的 `InstallLayoutOrTip("0407:00000407", 0)`。

### 3. Windows 7- 添加原理（`intl.cpl` 与 `Preload` 注册表）

Windows 7 及更早版本不存在 `International` PowerShell 模块，键盘布局由传统区域与语言框架（TSF / 语言栏）及 `HKCU\Keyboard Layout\Preload` 注册表项管理（德语（德国）对应 KLID `00000407`，驱动为系统内置的 `kbdgr.dll`）。

1. **防重检查**：枚举 `HKCU\Keyboard Layout\Preload` 下所有 `REG_SZ` 值，检查是否已存在 `00000407`。
2. **Windows 7 / Vista 主路径**：生成临时无人值守配置 XML（命名空间 `urn:longhornGlobalizationUnattend`，节点 `<gs:InputLanguageID Action="add" ID="0407:00000407"/>`），调用 `intl.cpl,, /f:"<xml>"`，由系统区域设置面板接口写入配置并即时刷新语言栏，执行完成后删除临时文件。
3. **回退路径（Windows XP 或精简版系统）**：若 `Preload` 中仍未出现 `00000407`，则依次尝试调用 `input.dll` 的 `InstallLayoutOrTip`，或查找 `HKCU\Keyboard Layout\Preload` 最大数字键名后写入下一序号值为 `00000407`，并调用 `user32.dll` 的 `LoadKeyboardLayoutW("00000407", KLF_ACTIVATE)` 加载布局。

### 4. 零依赖与编码兼容原理

- **`Deu-Tastatur.exe`**：使用纯 Win32 API 编写，并以 `/MT` 静态链接 CRT、`/SUBSYSTEM:CONSOLE,5.01` 编译为 32 位（x86）程序，导入表仅包含 `KERNEL32.dll`、`USER32.dll`、`ADVAPI32.dll`，无需 VC++ 运行库或 .NET Framework；控制台输出直接调用 `WriteConsoleW` 写入 UTF-16，不依赖终端代码页。
- **`Deu-Tastatur.bat`**：采用 GBK（CP936）与 CRLF 换行保存，避免 Windows 7 下 `cmd.exe` 启用 `chcp 65001` 时的批处理解析缺陷。
