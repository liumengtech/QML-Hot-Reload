# QML Hot Reload
实时预览和更新 QML 界面，高效开发和即时调试。

## 快速上手

**选包：** 正式历史版本仍为 [Windows v1.1.0](https://github.com/liumengtech/QML-Hot-Reload/releases/tag/v1.1.0) 与 [Linux v1.1.1 源码](https://github.com/liumengtech/QML-Hot-Reload/releases/tag/v1.1.1)。本开发分支的 `1.3.0-dev` 尚未正式发布，Windows x64 候选包可从本分支 [Actions 构建制品](https://github.com/liumengtech/QML-Hot-Reload/actions) 下载；选择成功的 Windows 构建和需要的 Qt 版本（5.15.2 / 6.5.3），按照本文下方 SHA256 步骤校验。`ZIP` 解压后直接运行，与 `EXE` 安装包二选一，不需要另外安装 Qt SDK。历史发布的 MD5 清单仅用于对应历史包，不适用于新候选包。

1. 新建任意目录，在其中保存 `main.qml`，例如仓库内 [示例入口](examples/quick-start/main.qml)：
   ```qml
   import QtQuick 2.5
   import QtQuick.Window 2.2
   Window {
       visible: true
       width: 420; height: 240
       color: "#22385c"
       Text { anchors.centerIn: parent; color: "white"; text: "Hello, QML!" }
   }
   ```
2. Windows 双击包内 `bin/QHotReload-<Qt版本>-msvc2019_64.exe`，选择或拖入 `main.qml`，可选填项目根目录。也可以从 PowerShell 启动，例如 Qt 5：
   ```powershell
   & "C:\path\to\package\bin\QHotReload-5.15.2-msvc2019_64.exe" "C:\my project\main.qml"
   ```
   Linux 按下方构建步骤编译后，从仓库根目录运行：
   ```bash
   ./build/QHotReload/QHotReload-* examples/quick-start/main.qml
   ```
3. 用编辑器修改 `color` 或 `text` 后保存，预览将自动更新，无需手动重启。

### 启动参数

```text
QHotReload [QML_ENTRY [PROJECT_ROOT]]
QHotReload --help
QHotReload --version
```

入口与可选根目录都支持绝对路径或相对于启动时工作目录的相对路径（空格请加引号）。默认根目录是入口所在目录；指定更上层的项目目录时入口必须在该目录内。缺失的入口、将普通文件当作根目录、根目录外的入口会返回明确错误，而非打开空白窗口；已存在但暂时语法错误的 QML 则继续运行并等待修正保存。无参数启动保留图形配置窗口；取消不启动预览。`--help` 和 `--version` 不需要打开图形界面。

入口既可使用上例的 `Window { visible: true }`，也可直接使用 Item/Rectangle。Item 初次加载优先采用其宽高或隐式宽高，未设置有效尺寸（例如 `anchors.fill: parent`）时使用 640×480；无手动调整时有效保存会跟随新尺寸，一旦手动调整宿主则在同一 Item 预览会话中保持该大小。语法错误保留旧画面与大小。Window 根自行控制可见性和尺寸，不显示额外宿主窗口；切换回 Item 会开始新的尺寸会话。

预览工具支持 QML/Qt 运行时模块与 QRC；若项目依赖自定义 C++ 注入的上下文对象或没有安装的第三方 QML 插件，需另行提供对应依赖，并非直接运行原项目的完整 C++ 业务逻辑。

### 多目录 QML 模块项目

对于通过 URI 导入的纯 QML 模块，请把包含模块目录的工程根目录作为第二个参数，而不是只监听入口所在目录。根目录同时加入 Qt 的 QML 模块搜索路径：若该规范化目录尚未在列表中，Qt 将其放在搜索路径首位；若已存在则不重复加入、保留原顺序。原有系统和外部路径保留。例如仓库中的 [named-module 示例](examples/named-module)：

```text
named-module/
  ui/main.qml                    # import Demo.Widgets 1.0
  Demo/Widgets/qmldir            # module Demo.Widgets; Badge 1.0 Badge.qml
  Demo/Widgets/Badge.qml
```

Linux 从仓库根目录运行：

```bash
./build/QHotReload/QHotReload-* examples/named-module/ui/main.qml examples/named-module
```

修改 `Badge.qml` 保存即可刷新，即使没有修改入口。纯 QML 组件的错误保存也保留上次可用画面，修复后继续更新。其他独立导入目录可由 Qt 支持的外部导入路径环境变量配置，但不在项目根目录中的普通文件不保证自动监听；更换模块 URI、`qmldir` 的注册结构或原生 C++ 插件时，建议重新启动预览，不能保证运行时重新注册类型。

## 常见问题

- 在开发过程中，主屏幕用于编写代码，如何将 QML 界面的预览显示在第二块屏幕上？
``` txt
直接在预览QML源文件中设置x,y坐标

代码片段示例:
Window {
    x: Qt.application.screens[1].virtualX + 50
    y: Qt.application.screens[1].virtualY + 50
}

参考链接:
https://blog.csdn.net/u014037733/article/details/133082740
```

# 致谢
* [qhot](https://github.com/patrickelectric/qhot)
* [RuntimeCompiledCPlusPlus](https://github.com/RuntimeCompiledCPlusPlus/RuntimeCompiledCPlusPlus)

## Linux 构建与验证

Linux CI 已验证 Ubuntu 24.04 的 Qt 5 和 Qt 6 开发包组合。需要 C++17、CMake 3.29 以上、Ninja、Qt Base 和 Qt Declarative 开发包，以及 Qt Quick、Window 和 Controls 2 运行模块。确保 `qmake` 和 `rcc` 在 PATH 中且来自同一 Qt 版本。启用测试时还需要 Bash。

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build
ctest --test-dir build --output-on-failure
./build/QHotReload/QHotReload-* /absolute/path/main.qml
```

默认监听入口文件所在目录及子目录。可在入口文件后传入包含入口的项目根目录，相对或绝对路径均可。建议只监听 QML 源码目录，避免构建产物触发刷新。Linux 下不递归跟随符号链接。

### 回归验证范围

`resource_reload` 检查同名 QRC 在不同目录独立注册、路径包含空格、编译失败时保留上一个可用资源、成功更新及删除清理。
`linux_hot_reload` 检查同一进程内入口文件、子目录和原子保存后的刷新。
`named_module_reload` 验证有显式项目根的多层 URI 模块直接加载、组件更新、错误保存保留旧画面及修正恢复；Windows 包冒烟检查同样的 URI 模块初次加载与组件编辑。
`invalid_save_recovery` 验证启动时 QML 无效不退出、编辑错误时保留最后一个有效的 Item 或 Window，修复后自动切换且释放旧对象。

编辑过程中遇到语法错误，控制台会输出原始 QML 诊断以及是否保留上次预览；不必重启程序，修复后保存即可继续。
`qrc_dependency_reload` 验证 QRC 不变时图片/共享数据直接修改、原子替换、删除/恢复仅重编受影响资源。
Linux 还会明确监听 QRC 引用的项目外文件及其最近已存在的父目录；其他平台继续在项目目录范围内监听。开发时若 QML Image 使用固定 URL，建议设 `cache: false` 避免 Qt 的图片缓存遮挡资源更新。

`preview_geometry` 启动真实应用，检查初次加载、尺寸跟随、手动调整、锚点及 Window 切换的窗口几何与实际渲染像素，并验证无效保存保留旧尺寸。

`cli_paths` 验证帮助、无效入口/根目录与同名前缀目录隔离；Linux 实际热重载和 Windows 打包冒烟还覆盖相对路径与特殊字符。Linux CI 分别使用 Qt 5 与 Qt 6，构建后自动执行这些检查；Windows CI 见下方。

### 大项目文件监听

默认跳过项目内的 `.git`、`build` 和 `cmake-build-*` 目录；Linux 目录变更只扫描发生变更的目录和新增子树，不必反复扫描整个工程。QRC 显式引用的文件仍会单独监听（Linux，包括排除目录和项目外的文件）。直接指定的主 QML 所在子树不会因默认规则被排除。

可以通过环境变量 `QHOTRELOAD_IGNORE_DIRS` 自定义目录名称/通配符列表，以分号分隔，替换默认列表。例如：

```bash
QHOTRELOAD_IGNORE_DIRS='.git;build;dist' ./build/QHotReload/QHotReload-* /absolute/path/main.qml
```
```powershell
$env:QHOTRELOAD_IGNORE_DIRS = '.git;build;dist'
# 随后运行 QHotReload
```

跨平台使用仅含分号的值（例如 `QHOTRELOAD_IGNORE_DIRS=;`，在 shell 中按需加引号）可关闭这些名称规则；在支持保留空环境变量的 shell 中也可用空字符串。原有的不递归跟随符号链接及隐藏目录行为不变。`watch_exclusions` 回归测试验证忽略目录不触发预览、显式依赖仍更新、新目录/原子保存/目录重命名和恢复仍然工作。

### Windows 构建与打包验证

在 Visual Studio x64 开发者命令环境中选择 Qt 5.15.2 或 Qt 6.5.3 的 `msvc2019_64` SDK（将其 `bin` 加至 PATH），使用 CMake 3.29+、Ninja 和 NSIS 3.03+：

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build
ctest --test-dir build --output-on-failure
cpack --config build/CPackConfig.cmake -G ZIP -C Release
cpack --config build/CPackConfig.cmake -G NSIS64 -C Release
```

Windows CI 独立检查两个 Qt 版本，分别生成 ZIP 和 NSIS64 安装包，并在临时移除 Qt SDK 的环境中运行打包后的程序（QML 加载、QRC 注册与热重载），另外检查静默安装和卸载。生成的包、部署与 CPack/NSIS 日志作为 Actions 构建制品留存；并非正式发布。Issue #1 需要根据该 CI 的实际 NSIS64 结果进一步确认，不能仅凭代码修改认定已解决。

### 候选构建标识与 SHA256 校验

当前开发版本为 `1.3.0-dev`，不是正式发布。候选 NSIS 安装名称、注册表键和默认目录使用独立的 -dev 标识；此前的开发构建可能仍与历史稳定安装共享安装身份，不建议安装旧候选 EXE。Windows CI 的 ZIP/NSIS64 文件名包含版本、Qt、平台/架构、构建配置、12 位提交 SHA 和源码状态（clean/dirty/unknown）。包内 `BUILD-INFO.txt` 记录完整 SHA、Qt 工具链、构建配置，且与程序无界面的 `--version` 输出一致。Linux 和 Windows CI 均校验实际程序的构建身份；未正式发布的 Windows 构建制品可在独立分支 Actions 中审查。

复现同一构建环境时，先检出目标完整提交，再根据对应 Actions 工作流使用相同平台、Qt SDK、CMake 和构建工具；更换提交或源码后重新运行 CMake configure。Windows CI 将 SDK 下载日志保存到临时目录，避免污染源码身份；打包会排除 Qt SDK 内的编译中间目标文件。也可直接参考上面的 Windows 构建命令。源码压缩包缺少 Git 元数据时标为 unknown，未提交的本地修改标为 dirty。CI 记录的是可追溯的构建身份，并不保证不同机器、不同时刻的压缩包或安装程序能够逐字节相同。

下载 Windows CI 制品并解压至一个独立目录，在其中的 `artifacts/` 子目录保留原始 ZIP、EXE、`SHA256SUMS` 一起，使用 Python 3.10+：
```bash
python script/package_checksums.py verify /path/to/downloaded-artifacts
```
本地成功打包后，亦可生成及校验清单：
```bash
python script/package_checksums.py generate artifacts
python script/package_checksums.py verify artifacts
```
清单覆盖该目录下的 ZIP、EXE、TGZ（.tar.gz）、DEB 包。文件被篡改、缺失或新增未记录包时验证失败；日志不纳入包清单。SHA256 用于校验完整性，不替代签名或可信下载来源。

正式发布前必须完成 [发布验收清单](docs/RELEASE-CHECKLIST.md)。包包含项目 LICENSE 与已确认的内嵌源码通知；Qt 和其它运行时依赖仍需按实际分发包完整审核。
