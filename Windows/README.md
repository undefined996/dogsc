# DogSC Windows 录屏预览版

目标平台为 Windows 10 2004 及以上或 Windows 11 x64。需要 Windows Media Foundation 和 H.264 编码器。Windows N 版可能需要先安装媒体功能包。程序未签名，尚未在 Windows 真机验证。

解压后运行 DogSC.exe。请先关闭含有隐私信息的窗口。默认录制整个主屏，开启点击放大，关闭麦克风。点击“框选区域”后拖动鼠标选取范围，最小 64 × 64，Esc 取消。勾选麦克风会使用系统默认输入设备，需要支持 48 kHz 双声道输入和 AAC 编码。

点击“开始录制”或按 Ctrl + Alt + R。窗口自动最小化，从任务栏恢复后可以暂停或继续。再次按快捷键或点击“停止并保存”，等视频目录打开后检查 MP4。若快捷键已被占用，请使用窗口按钮。关闭窗口会尝试保存。请勿直接终止进程。

输出为 H.264 视频，目标 30 fps，按比例缩放至不超过 1920 × 1080。录制速度取决于机器负载。受保护内容可能显示为黑屏。请先用短片检查方向、清晰度、播放和音画同步。长时间录制和高负载下的同步未验证。缩放已写入视频，无法在录后调整。本版不能读取或写入 Mac 项目。

## Windows 与原项目功能对照

| 模块 | 当前 Windows 实现 | 尚未移植或验收 |
| --- | --- | --- |
| Capture | 主屏、矩形、指针、暂停、可选麦克风 | 多屏、窗口、系统音频、设备选择、摄像头、镜像美颜、提词器 |
| RecorderCore | 点击时实时缩放，独立 C 实现 | 原始交互事件、自动运镜规划、键盘提示、镜头转场、录后修改 |
| ProjectLibrary / Persistence | 保存独立 MP4 | 项目格式互通、素材导入、文件夹、引用及独立保存、自动恢复 |
| Editor / MediaEngine | 未实现 | 多轨时间线、裁剪、分割、变速、撤销、混音、背景、画布、贴纸、动效、HTML、字幕识别与双语校对 |
| Export | 直接录制 H.264，可选 AAC | 工程渲染、后台预渲染、HEVC、音频单独导出、字幕文件和自定义导出 |
| Agent / DogSCMCP | 未实现 | AI 助手、工具协议、CLI、MCP 对接 |
| 应用集成 | 中文控制面板、全局快捷键 | 双语切换、完整偏好设置、更新、签名与安装程序 |

这是独立的 Win32 程序。原版 SwiftUI、AppKit、AVFoundation 和 ScreenCaptureKit 依赖尚未替换。完整验收需使用同一批工程和素材在两端逐项比较编辑结果、导出画面和音频。

## 开发与检查

从仓库 Windows 目录执行 sh build.sh。使用 Zig 0.13.0、Python 3 和 Pillow，读取上级 Resources/AppIconMaster.png。输出位于 ../.build/windows/DogSC.exe。运行 cc test.c -lm -o /tmp/test-camera && /tmp/test-camera 检查取景边界。

可选的 smoke.ps1 需要 Windows 桌面、PowerShell、FFmpeg 和 ffprobe。它会实际录制当前主屏约 5 秒，在本机视频目录保留文件。确认桌面无敏感信息后在解压目录执行 .\smoke.ps1。脚本检查新文件、H.264、时长和整段解码。需另行手动检查区域、光标、缩放、音频和暂停。该脚本未在 Linux 构建环境执行。
