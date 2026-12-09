<div align="center">
  <p><a href="README.md">English</a> · <strong>简体中文</strong></p>
  <img src="app/res/moonbeam.png" width="112" alt="Moonbeam">
  <h1>Moonbeam</h1>
  <p><strong>在桌面客户端上畅玩远程 PC 游戏，或连接 Windows 桌面。</strong></p>
  <p>
    <img src="https://img.shields.io/badge/Desktop-Qt-0969DA" alt="Qt desktop client">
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

Moonbeam 是基于 [Moonlight Qt](https://github.com/moonlight-stream/moonlight-qt) 的原生桌面串流客户端。在 Windows 主机上安装 [Sunbeam](https://github.com/waw1w1/sunbeam)，即可使用虚拟显示器、视频补包和双端诊断。

## 快速开始

1. 在被控 PC 上安装 [Sunbeam](https://github.com/waw1w1/sunbeam/releases)，同时安装虚拟显示器和 HID 驱动。在这台电脑上打开[主机管理页面](https://localhost:47990)并创建账户。
2. 在客户端 PC 上打开 Moonbeam。首次配对时，让两台电脑连接同一局域网。
3. 选择主机，或点击**添加主机**输入局域网 IP。选择配对，在主机管理页面的 **PIN** 栏输入 Moonbeam 显示的数字。
4. 点击**连接桌面**。如果主机正在运行其他应用，可点击提示下方的**应用程序**查看。要直接启动主机发布的游戏，可运行 `moonbeam stream <主机> "<游戏名称>"`。使用桌面快捷入口前，主机需要发布桌面应用。如果应用列表加载失败，可点**重试**。要保留主机并解除配对，在**更多 → 取消配对**上四秒内按两次。

已保存的主机离线时，如果支持网络唤醒，可以点击**唤醒目标计算机**。Moonbeam 会等待主机上线；30 秒后仍未上线即可重试。

## 功能

### 🖥️ 超级屏幕

展开主机行，选择**更多 → 超级屏幕**，即可匹配主机显示器、匹配客户端显示器，或指定分辨率和刷新率。每台主机独立保存设置，虚拟桌面分辨率和编码分辨率可以分别设置。

串流中打开悬浮按钮，进入**画面 → 调整画面设置 → 超级屏幕**即可立即调整主机桌面。改变目标视频帧率需要重新连接。

### 🎮 输入与会话控制

在界面设置中启用**画中画旁观模式**后，最小化主窗口可继续观看串流。双击画面可恢复操控。

支持键盘、鼠标、触摸屏和实体手柄。点击悬浮按钮，按 **Ctrl + Alt + Shift + M**，或按手柄 **LB + RB + Back**，均可打开串流控制面板。在**结束**页可以断开连接或退出主机应用。退出应用需要再次确认，未保存的进度可能丢失。

在 Windows 的**音频**设置中打开**启用对系统均衡器的支持**，重新连接后，串流声音会经过输出设备的系统音效处理。启用音效可能增加播放延迟。

Windows 上的 **Xbox 360/One 手柄驱动** 可处理兼容的 USB 接口和无线接收器。开启 **覆盖原生 Xbox 手柄支持** 后，Moonbeam 会在下一次连接时通过 Windows Raw Input 读取受支持的 Xbox 手柄。

在手柄设置中，启用**始终使用触摸板控制鼠标**，可以用手柄触摸板移动主机指针。关闭**允许使用手柄的运动传感器**后，主机将无法请求该手柄的陀螺仪和加速度计样本。

在带震动马达的 Windows 设备上，打开**用设备震动模拟游戏震动效果**，可在一号手柄缺少震动功能时使用本机马达。支持强度控制的设备可调节 1–200%。使用完整屏幕手柄时可单独切换**启用震动**。

如果电脑或平板自带加速度计或陀螺仪，可以启用**模拟游戏手柄运动传感器支持**。一号手柄没有可用传感器时，主机会收到本机的运动数据。

在**操控**页启用屏幕手柄，点击**编辑手柄布局**即可移动或缩放摇杆和按钮。布局和透明度保存在客户端。进入**画面 → 调整画面设置**，选择分辨率、帧率、码率或编码格式，点击**应用并重连**后生效。

在**视频**设置中启用全屏拉伸，可以让宽高比不同的串流画面填满屏幕。串流时也可以切换该设置。使用独占全屏和均衡帧调度时，允许降低刷新率可以让客户端选择较低且与串流帧率匹配的显示模式。

客户端默认请求有限范围视频。在**视频**设置中启用**强制完全动态范围视频 (实验性)**，下次连接时就会向主机请求全范围视频。

### 📊 定位串流卡顿

状态页显示帧率、主机处理耗时、往返时延、解码耗时和丢帧率。兼容的 Sunbeam 主机可以重发丢失的视频包，并通过加密控制通道接收每秒一次的客户端统计。出现卡顿时，可对照同一时间段的双端数据。

在设置中启用**串流完毕显示延迟信息**，断开后可以看到本次串流的平均解码延迟和实际使用的视频编码格式。使用硬件解码且有可用读数时，也会显示硬件解码器耗时。

## 主机兼容性

| 功能 | Sunshine | Sunbeam |
| --- | :---: | :---: |
| 桌面与游戏串流 | ✅ | ✅ |
| 实体手柄、键鼠和触屏输入 | ✅ | ✅ |
| 超级屏幕（需要虚拟显示器驱动） | — | ✅ |
| 按需视频重传 | — | ✅ |
| 向主机上报客户端诊断 | — | ✅ |

兼容的 NVIDIA GameStream 主机也支持基础串流。Moonbeam 根据主机声明的能力启用相应扩展。

## 构建

1. 克隆仓库后运行 `git submodule update --init --recursive`，更新代码后再次执行。
2. Windows 安装 MSVC 版 Qt 和 Visual Studio 的 C++ 工作负载。仓库的 Windows CI 配置使用 Qt 6.12.1。运行 `.\setup-deps.ps1`，用 Qt Creator 打开 `moonbeam.pro` 并选择 **Release** 构建。制作发行包时，在 Qt 命令提示符中使用 `scripts\build-arch.bat` 和 `scripts\generate-bundle.bat`。Windows 可执行文件名为 **Moonbeam.exe**。
3. Linux 安装 Qt Quick Controls、Qt SVG、SDL2、SDL2_ttf、Opus、OpenSSL、FFmpeg 和显示后端开发包。在构建目录执行 `qmake6 /path/to/moonbeam.pro` 和 `make -j release`，然后运行 `app/moonbeam`。macOS 安装 Qt 和 Xcode，执行 `python3 setup-deps.py` 后构建同一 qmake 工程。

## 致谢

感谢 [Moonlight Qt](https://github.com/moonlight-stream/moonlight-qt)、[moonlight-common-c](https://github.com/moonlight-stream/moonlight-common-c) 和 [Moonbeam Android](https://github.com/waw1w1/moonbeam-android) 的贡献者。桌面端移植了 Android 分支的超级屏幕协议、视频补包实现和界面设计。

## 许可协议

Moonbeam 遵循上游的 [GNU 通用公共许可证第 3 版](LICENSE)。第三方组件保留各自的许可证。
