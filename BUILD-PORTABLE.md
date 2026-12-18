# Compositor 1.6.6 for Windows x64 · 简体中文便携定制版 · 支持分层 PSD

运行软件只需完整解压程序包，打开 Compositor.exe。以下内容适用于重新编译。

## 来源和改动

主程序从 [CompositorWindows v1.6.6](https://github.com/Cengokill/CompositorWindows/releases/tag/v1.6.6) 的发布源码编译，保留了原版的 MIT 许可和第三方声明。移植版维护者为 Cengokill 等贡献者。原项目为 [Robbie Tilton 的 Compositor](https://github.com/robbietilton/Compositor)。这是独立定制版本，未签名。上游移植版的历史记录和验证记录保留原文。

- 构建开关 COMPOSITOR_PORTABLE 启用便携模式。程序从自身所在的目录定位 Data。界面首选项使用 Qt INI 文件，日志在 Data/logs，自动检查更新默认关闭。启动后直接进入工作区。程序文件属性和 About 可辨认定制版。
- 参考 [Mac 版 CanvasGuide](https://github.com/robbietilton/Compositor/blob/79ef20885f53f81390c2b771c954214ff44ec86c/Compositor/Document/Guides.swift) 与项目存储代码，修复了含参考线的 .comp 工程中 axis 与 orientation 字段不兼容的问题。保存时同时写入两个字段，保留旧版 Windows 读取能力，拒绝冲突值。基础移植版本的依赖基线保持不变。
- 补入同一 v1.6.6 标签的 scripts/libraw/CMakeLists.txt，增加构建、打包、便携版测试脚本和中文说明。本版没有重新转换模型。基础发行包提供运行库、两个 ONNX 模型、着色器、许可证及依赖源码。

## 分层 PSD

在“文件”中选择“另存为分层 PSD…”或按 Ctrl+Alt+S。命令行可使用 `Compositor.exe --render-project "示例/潮汐.comp" --output "我的副本.psd"`。命令行会替换同名文件，不弹出覆盖提示。PSD 是交换副本，.comp 继续作为原生工程。打包时可以追加 `-ExampleDirectory "$runtime/示例"` 带上示例。

格式实现见 src/imaging/psd/PsdWriter.cpp 和 PsdTypeWriter.cpp。图层记录、通道与文本标记参考 [Adobe PSD 规范](https://www.adobe.com/devnet-apps/photoshop/fileformatashtml/)。蒙版按绝对坐标放置，链接标记参考 [GIMP 互操作修复记录](https://mail.gnome.org/archives/commits-list/2017-September/msg02005.html)。图层像素使用直通道，合成预览单独写入。8 位 RGB 以外的色彩精度、复杂图层效果与原有矢量数据不会完整保留。读取 PSD 时不会还原所有 Photoshop 调整。

在独立的 Python 环境中安装 psd-tools 1.28.0、Pillow 和 NumPy，随后运行 `python tests/packaging/test-layered-psd.py "D:/Apps/Compositor-PSD-zh-CN/Compositor.exe" "./psd-evidence"`。测试目录必须尚不存在。它生成多图层工程并独立解码，检查文字、蒙版、分组、剪贴、混合模式、参考线、调整和合成像素。以上 Python 依赖仅用于验证，运行软件不需要安装。

附加导入测试所需的 tests/cmyk/synthetic-cmyk.icc.base64 和 tests/imaging/make_fixtures.py 来自原 Windows 移植项目 v1.6.6。运行 imports.ui 前需创建 evidence/imaging，放入 [AdobeCompat-v2.icc](https://github.com/saucecontrol/Compact-ICC-Profiles/blob/master/profiles/AdobeCompat-v2.icc)，运行 tests/imaging/make_fixtures.py。

## 界面语言

主程序通过 Qt 资源系统嵌入 locales/zh_CN.tsv。修改翻译后重新构建 Compositor 目标。文本表由英文键、一个制表符和简体中文值组成，编码为 UTF-8。保留每条翻译的 %1、%2 等参数。显示逻辑在 src/ui/ZhCn.cpp。工程标识、混合模式的内部取值、滤镜名称键和原有工程里的用户内容不依赖显示语言。原生文件选择器有独立的宽字符标签。测试使用模拟文档，并在证据目录输出命令清单、翻译检查结果与窗口截图。

## 复现构建

请用 PowerShell 7，在路径较短、可写的空目录中解压这份源码包。准备 Visual Studio 2022 C++ x64 工具和自带的 CMake/Ninja、Windows SDK、可在 PATH 中找到的 CMake 3.31.6，以及 Python 3.12。本次使用 MSVC 14.42.34433 和 SDK 10.0.22621.0。支持通过 -Sdk 指定已安装的 SDK。若内存紧张可用 -Jobs 1。

命令中的运行目录可以是本便携包的解压目录，或原移植版 1.6.6 portable ZIP 中的 CompositorWindows 文件夹。这个目录应包含 models、sources 和运行库。

```powershell
$runtime = 'D:\Apps\Compositor-PSD-zh-CN'
.\scripts\Build-Portable.ps1 -RuntimeDirectory $runtime -Python 'D:\Python312\python.exe'
.\scripts\New-PortablePackage.ps1 -RuntimeDirectory $runtime -Executable .\build\portable\Release\Compositor.exe -Destination .\dist
```

脚本会从运行目录复用已固定版本的依赖源码和 DLL。第一次构建还需下载 Qt 6.8.3 和 ONNX Runtime 1.30.0 开发包。网络较慢时也可以预先放置 dependencies/downloads/qtbase.7z 和 dependencies/downloads/native/onnxruntime-win-x64-1.30.0.zip。下载地址和 SHA-256 分别在 dependencies.lock.json 和 dependencies/imaging/lock.json，脚本会校验。构建仅生成程序，打包脚本再组装完整目录及 ZIP。请选择全新的输出目录，防止覆盖旧版或混入个人设置。

## 验证

使用便携包的全新测试副本。测试将创建 Data 并导出测试文件。加上 -NativeUI 会打开原生窗口，运行鼠标编辑、撤销、存取工程等自动检查，需要可交互的 Windows 桌面。该步骤使用 Direct3D 11 WARP 软件渲染。

```powershell
.\tests\packaging\test-portable.ps1 -RuntimeDirectory .\dist\Compositor-PSD-zh-CN -Evidence .\test-evidence -NativeUI
$env:PATH = "$(Resolve-Path .\dependencies\qt\bin);$env:PATH"
cmake --build build/portable --config Release --parallel 1 --target persistence_tests pixel_algorithm_tests
ctest --test-dir build/portable -C Release -R '^(persistence[.](guides_roundtrip|real_png_exchange|rotated_roundtrip|legacy_version_gates)|graphics[.]upstream_c_algorithms)$' --output-on-failure
```

这些测试使用模拟 Mac 格式的工程，未验证真实 Mac 上的完整往返或所有功能。基础项目的其他限制见 KNOWN-ISSUES.md。

