<h1 align="center">Compositor for Windows · 简体中文版</h1>

<p align="center">在中文界面里修图、排版、绘制蒙版，直接另存为分层 PSD，交给 Photoshop 继续编辑。</p>

<p align="center">
  <strong><a href="https://github.com/sadamasha21-code/CompositorWindows-zh-CN/releases/download/v1.6.6-zh-CN.1/Compositor-1.6.6-Windows-x64-zh-CN-PSD-Portable.zip">下载 Windows x64 中文便携版</a></strong> ·
  <a href="https://github.com/sadamasha21-code/CompositorWindows-zh-CN/releases/tag/v1.6.6-zh-CN.1">发行说明与校验文件</a> ·
  <a href="https://github.com/sadamasha21-code/CompositorWindows-zh-CN/raw/main/demo/Tidal-Studies.psd">下载示例 PSD</a> ·
  <a href="https://github.com/sadamasha21-code/CompositorWindows-zh-CN/raw/main/demo/Tidal-Studies.comp.zip">下载示例工程</a>
</p>

![Compositor 简体中文工作区，画布中打开《潮汐》海报，右侧为中文图层面板](docs/demo-workspace.png)

<p align="center"><em>《潮汐》工程截图 · 点击截图可放大查看中文菜单、工具和图层面板</em></p>

## 从一张海报开始

1. **解压并启动。** 下载页面顶部的便携版 ZIP（约 322 MiB），完整解压到可写目录，双击 `Compositor.exe`。适用于 Windows 11 x64，无需安装 Python 或单独配置运行库。
2. **打开示例。** 按 `Ctrl+O`，选择便携包中 `示例\潮汐.comp` 文件夹。想用自己的素材，可以直接把图片拖进窗口，或按 `Ctrl+N` 新建画布。
3. **试改标题。** 展开「排版 · 双击文字可编辑」，选择「主标题」，用文字工具 `T` 把「潮汐」改成「听海」。按 `Ctrl+Shift+S` 将工程另存为副本。
4. **交给 Photoshop。** 选择「文件 → 另存为分层 PSD…」或按 `Ctrl+Alt+S`，取一个新文件名。也可以先打开包内的 `示例\潮汐.psd` 查看图层结构。

> [!TIP]
> 找不到命令时按 `Ctrl+Shift+P`，输入「色阶」「新建图层」「导出图像」或「PSD」即可查找。

## 中文界面与功能

菜单、工具提示、编辑面板和应用内提示使用简体中文。原有工程中的文字、图层名和文件名保持原样。字体名称、RGB 等通用缩写沿用原文，系统对话框和部分第三方报错可能跟随系统语言。

<table>
  <tr><th width="32%">文件与分层保存</th><th width="25%">滤镜菜单</th><th width="43%">色阶与取样</th></tr>
  <tr>
    <td valign="top"><img alt="文件菜单下方显示另存为分层 PSD 和快捷键 Ctrl+Alt+S" src="docs/menu-file.png"><br><br>保存工程、输出图片或另存为分层 PSD，三种操作各有独立快捷键。</td>
    <td valign="top"><img alt="中文滤镜菜单，含高斯模糊、镜头校正、锐化与移除背景" src="docs/menu-filters.png"></td>
    <td valign="top"><img alt="中文色阶面板，显示直方图、黑场、伽马值、白场和预览开关" src="docs/panel-Levels.png"><br><br>切换 RGB 通道，取样黑、灰、白点，勾选「预览」比较调整前后的效果。</td>
  </tr>
</table>

用 `B` 切换到画笔绘制蒙版，用 `V` 移动图层，按住空格键拖动画布。还可以从「滤镜」菜单尝试高斯模糊、镜头校正或移除背景。[查看中文启动界面](docs/windows-zh-CN.png) · [便携版使用说明](docs/Portable-zh-CN.txt)

## 拆解《潮汐》的图层

[分层 PSD](https://github.com/sadamasha21-code/CompositorWindows-zh-CN/raw/main/demo/Tidal-Studies.psd) · [原生 .comp 工程压缩包](https://github.com/sadamasha21-code/CompositorWindows-zh-CN/raw/main/demo/Tidal-Studies.comp.zip) · [查看 PNG 大图](demo/Tidal-Studies.png)

这张 1440 × 960 的海报包含 20 个图层条目，其中有 3 个组和 5 个文字图层。打开副本，试试下面几处改动。

<table>
<tr>
<td width="52%" valign="top"><img alt="潮汐 Tidal Studies 海报成品" src="demo/Tidal-Studies.png"></td>
<td valign="top">
<strong>天光 · 蒙版与剪贴</strong><br>
检查「日轮 · 圆形蒙版」的蒙版缩略图，再开关上方的「薄雾 · 剪贴」，观察日轮内的变化。<br><br>
<strong>海面 · 前后层次</strong><br>
依次隐藏「浪纹」和「潮线 05」，看看海浪怎样叠成远近不同的色块。<br><br>
<strong>纸张颗粒 · 柔光</strong><br>
调低不透明度，比较纸面纹理的强弱。标题仍可单独修改。
</td>
</tr>
</table>

## 该保存哪种文件

| 用途 | 快捷键 | 保存结果 |
| --- | --- | --- |
| 下次回到 Compositor 继续工作 | `Ctrl+S` | 保存原生 `.comp` 工程。移动时请保留整个文件夹。 |
| 在 Photoshop 中接着编辑 | `Ctrl+Alt+S` | 写出分层 `.psd` 副本，当前工程和未保存标记不变。 |
| 分享成品或发布图片 | `Ctrl+Shift+E` | 导出 PNG、JPEG 等图片。 |

**PSD 能保留什么？** 图层顺序、名称、分组、显隐、不透明度、24 种混合模式、独立灰度蒙版和常见剪贴关系。常规文字尽量写成可编辑文字图层，保留中英文内容、字体、字号和分段颜色。反相、曝光度和色阶尽量写为调整图层。

**哪些地方需要复查？** 字体不会嵌入，缺少原字体或更换排版引擎可能改变换行和字距。复杂效果、矢量形状及部分调整会转为像素，跨组或非相邻剪贴会写入像素透明度。动画只保存当前帧。建议始终保留 `.comp` 原稿。

当前输出为 8 位 sRGB 标准 PSD，最长边 30,000 像素，最多一亿像素，文件小于 2 GB。暂不输出 PSB、16 位或 CMYK。已用 psd-tools 和 ag-psd 独立解析示例，尚未在桌面版 Photoshop 中逐项验证。

## 便携运行与开发

- 首次运行会在程序旁创建 `Data`，用于保存本地设置、最近工程记录和日志。分享软件时请使用原始 ZIP。此版本未签名，Windows 可能提示发布者未知。
- 自动检查更新默认关闭。应用内的手动检查指向上游 Windows 项目。获取后续中文版请看[本仓库的 Releases](https://github.com/sadamasha21-code/CompositorWindows-zh-CN/releases)。
- [从源码构建和测试](BUILD-PORTABLE.md) · [简体中文翻译表](locales/zh_CN.tsv) · [PSD 读写实现](src/imaging/psd) · [英文操作手册](docs/user-guide.md) · [上游已知问题](KNOWN-ISSUES.md)

## 项目来源与许可

本仓库 Fork 自 [Cengokill/CompositorWindows](https://github.com/Cengokill/CompositorWindows)，以 [Windows v1.6.6](https://github.com/Cengokill/CompositorWindows/releases/tag/v1.6.6) 为基础，加入简体中文界面、便携配置和分层 PSD 保存。原作是 Robbie Tilton 的 [Compositor for macOS](https://github.com/robbietilton/Compositor)。本版本由社区独立维护，尚未覆盖 macOS 版的所有功能。

应用源码采用 [MIT 许可](LICENSE)，保留 Copyright (c) 2026 Wonder Assembly LLC。Qt、图像编解码库、ONNX Runtime、模型和字体适用各自许可，见 [dependencies](dependencies)、[assets](assets) 和便携包内的 `licenses`。[上游示例素材署名](demo/README.md#image-permissions)

This software is based in part on the work of the Independent JPEG Group.
