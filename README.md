# QML Hot Reload
实时预览和更新 QML 界面，高效开发和即时调试。

# 编译
## 自动化脚本
```cmd
:: cmd
.\script\01_build.bat && .\script\02_pack.bat && .\script\03_md5.bat && cd .\out\build\bin\
```
```powershell
# powershell
.\script\01_build.bat; .\script\02_pack.bat; .\script\03_md5.bat; cd .\out\build\bin\
```

# 常见问题
- 不同使用场景下该如何选择下载？
[Windows 安装包 v1.1.0](https://github.com/liumengtech/QML-Hot-Reload/releases/tag/v1.1.0) · [Linux 源码 v1.1.1](https://github.com/liumengtech/QML-Hot-Reload/releases/tag/v1.1.1)
```txt
1. QHotReload-QT版本.exe
   如果你已经安装了Qt开发环境，只需下载与你Qt版本匹配的可执行文件，并将其拷贝到Qt的bin目录下即可使用。
2. QHotReload-QT版本-版本-编译配置-处理器架构.exe
   如果你没有安装Qt开发环境，建议下载此全量安装包。适用于QML学习、演示、教学等场景，安装后即可直接使用。
3. QHotReload.md5
   包含可执行文件和安装包的MD5校验信息。下载此文件可用于验证下载文件的完整性，确保文件未被篡改。
4. Source code.zip
   项目的源码文件，推荐在Windows系统下使用。
5. Source code.tar.gz
   项目的源码文件，推荐在Linux系统下使用。
```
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

已验证 Qt 5.15.15。需要 C++17、CMake 3.29 以上、Ninja、Qt Base 和 Qt Declarative 开发包，以及 Qt Quick、Window 和 Controls 2 运行模块。确保 `qmake` 和 `rcc` 在 PATH 中且来自同一 Qt 版本。启用测试时还需要 Bash。

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build
ctest --test-dir build --output-on-failure
./build/QHotReload/QHotReload-* /absolute/path/main.qml
```

默认监听入口文件所在目录及子目录。可在入口文件后传入项目根目录的绝对路径。建议只监听 QML 源码目录，避免构建产物触发刷新。Linux 下不递归跟随符号链接。

### 回归验证范围

`resource_reload` 检查同名 QRC 在不同目录独立注册、路径包含空格、编译失败时保留上一个可用资源、成功更新及删除清理。
`linux_hot_reload` 检查同一进程内入口文件、子目录和原子保存后的刷新。
`invalid_save_recovery` 验证启动时 QML 无效不退出、编辑错误时保留最后一个有效的 Item 或 Window，修复后自动切换且释放旧对象。

编辑过程中遇到语法错误，控制台会输出原始 QML 诊断以及是否保留上次预览；不必重启程序，修复后保存即可继续。
`qrc_dependency_reload` 验证 QRC 不变时图片/共享数据直接修改、原子替换、删除/恢复仅重编受影响资源。
Linux 还会明确监听 QRC 引用的项目外文件及其最近已存在的父目录；其他平台继续在项目目录范围内监听。开发时若 QML Image 使用固定 URL，建议设 `cache: false` 避免 Qt 的图片缓存遮挡资源更新。

Linux CI 分别使用 Qt 5 与 Qt 6，构建后自动执行这些检查；Windows CI 见下方。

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

当前开发版本为 `1.3.0-dev`，不是正式发布。Windows CI 的 ZIP/NSIS64 文件名包含版本、Qt、平台/架构、构建配置、12 位提交 SHA 和源码状态（clean/dirty/unknown）。包内 `BUILD-INFO.txt` 记录完整 SHA、Qt 工具链、构建配置，且与程序无界面的 `--version` 输出一致。Linux 和 Windows CI 均校验实际程序的构建身份；未正式发布的 Windows 构建制品可在独立分支 Actions 中审查。

复现同一构建环境时，先检出目标完整提交，再根据对应 Actions 工作流使用相同平台、Qt SDK、CMake 和构建工具；更换提交或源码后重新运行 CMake configure。Windows CI 将 SDK 下载日志保存到临时目录，避免污染源码身份；打包会排除 Qt SDK 内的编译中间目标文件。也可直接参考上面的 Windows 构建命令。源码压缩包缺少 Git 元数据时标为 unknown，未提交的本地修改标为 dirty。CI 记录的是可追溯的构建身份，并不保证不同机器、不同时刻的压缩包或安装程序能够逐字节相同。

下载 Windows CI 制品并解压至一个独立目录，保留原始 ZIP、EXE、`SHA256SUMS` 一起，使用 Python 3.10+：
```bash
python script/package_checksums.py verify /path/to/downloaded-artifacts
```
本地成功打包后，亦可生成及校验清单：
```bash
python script/package_checksums.py generate artifacts
python script/package_checksums.py verify artifacts
```
清单覆盖该目录下的 ZIP、EXE、TGZ（.tar.gz）、DEB 包。文件被篡改、缺失或新增未记录包时验证失败；日志不纳入包清单。SHA256 用于校验完整性，不替代签名或可信下载来源。
