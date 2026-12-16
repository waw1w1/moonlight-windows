<div align="center">
  <p><a href="README.md">English</a> · <strong>简体中文</strong></p>
  <img src="app/res/moonbeam.png" width="112" alt="Moonbeam">
  <h1>Moonbeam Windows</h1>
  <p><strong>在 Windows 电脑或平板上串流游戏和远程桌面。</strong></p>
  <p>
    <img src="https://img.shields.io/badge/Windows-10%2B-0969DA" alt="Windows 10+">
    <a href="https://github.com/waw1w1/sunbeam"><img src="https://img.shields.io/badge/Host-Sunbeam-ED8911" alt="Host Sunbeam"></a>
    <a href="LICENSE"><img src="https://img.shields.io/badge/License-GPLv3-F5B625" alt="GPLv3"></a>
  </p>
  <p>
    <a href="https://github.com/waw1w1/moonlight-windows/releases/latest"><strong>下载 Moonbeam</strong></a> ·
    <a href="https://github.com/waw1w1/sunbeam/releases">下载 Sunbeam</a> ·
    <a href="#快速开始">快速开始</a> ·
    <a href="#主机兼容性">主机兼容性</a> ·
    <a href="https://github.com/waw1w1/moonlight-windows/issues">反馈问题</a>
  </p>
</div>

Moonbeam 是基于 [Moonlight Qt](https://github.com/moonlight-stream/moonlight-qt) 独立维护的 Windows 串流客户端。游戏在主机上运行，你可以用另一台笔记本或 Windows 平板接着玩。习惯了 [Moonbeam Android](https://github.com/waw1w1/moonbeam-android) 的用户，也能在这里找到超级屏和串流控制岛。

## 下载

**Windows 10 或更新版本的 64 位系统，推荐直接下载[通用安装包](https://github.com/waw1w1/moonlight-windows/releases/latest/download/MoonbeamSetup.exe)。** 安装首页可以选择目录，安装器会自动识别处理器。

| 使用场景 | 下载 |
| --- | --- |
| Intel 或 AMD 电脑，解压运行 | [Windows x64](https://github.com/waw1w1/moonlight-windows/releases/latest/download/Moonbeam-Windows-x64.zip) |
| 骁龙等 ARM 电脑，解压运行 | [Windows ARM64](https://github.com/waw1w1/moonlight-windows/releases/latest/download/Moonbeam-Windows-arm64.zip) |
| Linux x86_64 | [AppImage](https://github.com/waw1w1/moonlight-windows/releases/latest/download/Moonbeam-Linux-x86_64.AppImage) |
| Steam Link 硬件 | [Steam Link](https://github.com/waw1w1/moonlight-windows/releases/latest/download/Moonbeam-SteamLink.zip) |

Windows 免安装版请先完整解压，再运行 `Moonbeam.exe`。如果希望设置随文件夹一起移动，把 `portable.dat.inactive` 改名为 `portable.dat`，然后从这个可写目录启动程序。请保管好包含配对信息的文件夹。

## 快速开始

1. **准备主机。** 在运行游戏的电脑上安装 [Sunbeam](https://github.com/waw1w1/sunbeam/releases)。想用超级屏，请一并安装虚拟显示器驱动。在主机上打开 [Sunbeam 管理页面](https://localhost:47990) 并创建账号。
2. **找到电脑。** 在另一台设备上打开 Moonbeam。首次配对时，两台设备接入同一局域网。如果列表里没有主机，选择手动添加，输入主机的局域网 IP。
3. **配对并连接。** 选择主机，在 Sunbeam 的 **PIN** 页输入 Moonbeam 显示的配对码。回到 Moonbeam，选择 **连接桌面**。
4. **串流中调整设置。** 点击悬浮按钮，或按 **Ctrl + Alt + Shift + M** 打开控制岛。可以调整画面、切换输入方式，或在「状态」页查看延迟。

> 升级安装版时，先退出 Moonbeam，再用同一 Windows 账户覆盖安装，以保留设置和配对记录。

## 主要功能

### 🖥️ 超级屏

主机是宽屏，平板却是 4:3？在主机菜单中打开超级屏并选择跟随客户端，主机就能为这次串流创建适合平板的桌面，文字和图标也能保持原来的比例。

你也可以跟随主机显示器，或为每台主机单独指定尺寸。串流时可在控制岛的画面页立即应用桌面设置。更改视频分辨率、目标帧率或编码格式后，选择 **应用并重连**。

### 🎞️ 画质与流畅度

「帧节奏」可选最低延迟、均衡、限制帧率或最流畅画面。当目标帧率与客户端屏幕刷新率匹配时，限制帧率模式会保留请求的桌面刷新率，将视频目标调低 1 FPS。

视频支持硬件解码 H.264、HEVC 和 AV1，以及 HDR 和 4:4:4 色度采样。实际可选组合取决于主机编码器和客户端解码器。音频支持立体声、5.1 和 7.1 声道。在声音设置打开 **允许系统音效**，WASAPI 就可以使用此输出设备的系统增强效果。关闭时客户端请求原始音频。控制岛中修改音效需要重连。

帧率列表按当前屏幕支持的刷新率显示。打开 **解锁更多帧率选项** 后，低刷新率屏幕也可以选 90 或 120 FPS。关闭时会回到不高于当前值的可选档位。串流中修改此项，在画面页重连后生效。

### 🎮 操控

支持触屏、键盘鼠标和实体手柄。三指轻点串流画面可打开或关闭 Windows 屏幕键盘。点悬浮球、按 **Ctrl + Alt + Shift + M** 或手柄 **LB + RB + Back** 打开控制岛。操控页可以切换直接触控、桌面鼠标模式，或打开屏幕手柄。布局编辑器支持拖动、双指缩放、鼠标滚轮调节大小、撤销、恢复默认和保存。设置中的「界面与高级」可将控制岛快捷键改成 **F8** 或 **LB + RB + Start**。

在触控板模式下，双指可以纵向或横向滚动，捏合通过 Ctrl 加滚轮缩放远程应用。控制岛的「结束」页可以切换为置顶的小窗画中画。在「界面与高级」中打开「切换到其他应用时进入画中画」，离开串流窗口时也会自动缩小。该选项默认关闭，编辑屏幕手柄布局时暂停生效。点击小窗画面，或在小窗按回车，可恢复原来的大小。

Windows 设备具有可用的内置振动器时，可以让屏幕手柄接收游戏振动，或在实体手柄无法振动时改由本机反馈。后者可在操控页调整为 0–200%。

Windows 平板配备加速度计或陀螺仪时，可以开启 **手柄无体感时使用本机传感器**。一号手柄缺少可用体感时，客户端按屏幕方向和主机请求的频率发送本机数据。打开控制岛、编辑布局或进入画中画时暂停发送。

主机支持原生触笔时，可传递笔尖、笔擦、侧键、悬停、压力、倾斜和方向。其他主机使用鼠标回退。触屏驱动提供接触面积时，客户端也会发送该数据。屏幕键盘支持发送输入法确认后的中文等文本。

首次使用默认 720p、60 FPS、7% 摇杆死区、右摇杆滚动和触控板模式。在 **手柄** 设置中，Xbox USB 驱动默认补充 Windows 尚未识别的兼容设备。开启第二项后，已识别的 Xbox 设备也优先尝试这个驱动。设置在下次串流时生效，全程无需安装系统驱动。

设置沿用安卓的分类。每个对应设置都注明用途和生效时机，可按分类、可选值或说明搜索。返回键优先收起编辑项，再清空搜索，最后回到首页。

### 桌面局部更新

移动光标、输入文字时，支持此功能的 Sunbeam 可以只发送发生变化的区域。缺片时，客户端保留上一幅完整画面。新的视频帧到了就直接显示，无需等待补片。

连接后自动协商，要求主机支持加密控制 V2。SDR 支持局部更新协议 V1 至 V4。HDR10 还需要 V4 和可用的 10 位 HDR 显示链路。条件不满足时，继续使用普通视频串流。

### 麦克风回传

串流时点开悬浮控制岛，选择 **状态 → 麦克风回传**。默认关麦。主机需要安装 VB-CABLE，聊天软件的麦克风可以跟随 Sunbeam 自动切换的系统默认设备，或手动选 **CABLE Output**。扬声器和耳机保持原设置。

主机确认能接收声音后，客户端才开始录音。切到其他窗口、进入画中画或断开串流时自动关麦，切回窗口后需要手动开麦。希望每次新连接都开麦，可以在 **设置 → 声音** 中开启 **新串流自动开启本机麦克风回传**。

### 📊 串流诊断

状态页可以查看主机处理时间、网络往返延迟、解码耗时和帧间隔曲线。桌面静止时，视频帧率可以降到 0，局部更新次数单独统计。接收流量包含音频、视频、控制消息和重传的数据。固定读数后，可以选择是否 **同时显示接收流量**。

配合支持相应扩展的 Sunbeam，客户端按需请求视频包重传，并按秒回传接收、解码和渲染统计。主机端收包诊断和客户端丢帧率衡量的是不同环节。

## 主机兼容性

| 功能 | Sunshine | Sunbeam |
| --- | :---: | :---: |
| 游戏与桌面串流、键鼠和手柄 | ✅ | ✅ |
| 客户端实时读数 | ✅ | ✅ |
| 超级屏、视频包重传、联合诊断 | — | 需主机声明对应能力 |
| 桌面无损局部更新 | — | 需加密控制 V2 和兼容的显示设备 |
| 麦克风回传 | — | 需加密控制 V2、Stream Assist V1 和 VB-CABLE |

兼容的 NVIDIA GameStream 主机也支持基础串流。超级屏需要虚拟显示器驱动。如果已经为该主机开启超级屏，而主机不支持此功能，请在主机菜单关闭后重新连接。

## 从源码构建

1. 检出所需版本，运行 `git submodule update --init --recursive`。
2. 安装 Visual Studio C++ 桌面工具、Windows SDK、Qt 的 MSVC 版本以及 7-Zip。在 PowerShell 运行 `.\setup-deps.ps1` 获取原生依赖。
3. 从项目根目录，在 x64 Qt 命令环境运行 `scripts\build-arch.bat Release`。ARM64 使用对应的交叉编译 Qt 环境重复此步。
4. 两个架构均构建后，运行 `scripts\generate-bundle.bat Release`。通用安装器在 `build/installer-Release/MoonbeamSetup-*.exe`。只构建了 x64 时，用 `scripts\generate-bundle.bat Release x64` 产生 x64 安装器。具体工具版本与完整命令见 [Windows 构建工作流](.github/workflows/build-win-mac.yml)。

跨平台构建入口是 `moonbeam.pro`。Linux AppImage、Steam Link 和 macOS 的打包脚本分别是 `scripts/build-appimage.sh`、`scripts/build-steamlink-app.sh` 和 `scripts/generate-dmg.sh`。

Windows 依赖脚本会校验并解压局部更新所需的指定版本 zlib 源码。启用此功能的 Linux 构建需要安装 zlib 开发包。运行方法及与 Sunbeam 联合验证的步骤见[协议测试说明](tests/sunbeam/README.md)。

## 致谢

感谢 [Moonlight Qt](https://github.com/moonlight-stream/moonlight-qt)、[Moonbeam Android](https://github.com/waw1w1/moonbeam-android)、moonlight-common-c 和 Sunshine 的作者与贡献者。

## 许可证

Moonbeam 沿用上游的 [GNU 通用公共许可证第 3 版](LICENSE)。第三方组件遵循各自的许可条款。
