<!-- Modified by DeskTwirl contributors on 2027-01-01. See NOTICE.md. -->
<picture>
  <source media="(prefers-color-scheme: dark)" srcset="src/apps/res/brand/DeskTwirl-Logo-Dark.svg">
  <img alt="DeskTwirl" width="320" src="src/apps/res/brand/DeskTwirl-Logo.svg">
</picture>

# 一套键鼠，自由跨屏

**DeskTwirl 专为极低延迟的跨屏操控而设计。** 一套键盘和鼠标就能控制局域网内的两台 Windows 电脑。指针越过屏幕边缘，键盘输入也随之切换。

把文件或文件夹拖过屏幕边缘，在另一台电脑的桌面或资源管理器里松手，文件就会复制到目标位置。松手前可以拖回来，或按 `Esc` 取消。

**Windows x64 · v1.4.3 · 源码发布**　[构建与配对](bridge-windows/README.md) · [双机测试](release/VALIDATION.md) · [安全与隐私](SECURITY.md)

## 低延迟跨屏操控

键鼠输入和文件传输走各自的通道。键鼠连接启用 [`TCP_NODELAY`](src/lib/net/TCPSocket.cpp#L279-L290)，减少发送短消息时的等待。快速移动鼠标时，接收端会[合并积压的坐标更新](src/lib/client/ServerProxy.cpp#L664-L726)，优先跟上最新位置。

实际响应取决于局域网状况、电脑负载和屏幕刷新率。连接诊断中的毫秒数表示文件通道的往返时间，不能用来衡量鼠标移动到屏幕显示的延迟。

## 文件怎么传

| 想做什么 | 操作 |
| --- | --- |
| 把文件放进对方的文件夹 | 跨屏拖到目标目录后松手。若无法识别目标，文件会放入对方的收件箱。 |
| 在另一台电脑上粘贴 | 两端开启“文件复制粘贴”，复制文件后切到另一块屏幕，按 `Ctrl+V`。 |
| 一次发送多个文件或整个目录 | 在主窗口选择“发送文件”或“发送文件夹”，对方从收件箱取件。 |
| 继续中断的传输 | 打开“传输记录”，在“待重试”中选中任务并重试。程序会先校验已收到的内容，再从断点继续。 |

专用文件通道逐文件校验 SHA-256。遇到同名文件会另存，同名文件夹也会分开保留。

## 开始使用

1. 按[构建与配对指南](bridge-windows/README.md)构建 `DeskTwirl.exe`。当前版本提供源码，尚未提供通用安装器。
2. 在连接键鼠的电脑上选择“共享本机键鼠”，另一台选择“使用对方键鼠”。按主机在左、客户端在右配置屏幕布局，核对两端证书。
3. 文件互传还需要 Windows 共享身份验证和本地配对文件。先用一个测试文件确认双向收发，再按需开启文件剪贴板。

文件剪贴板默认关闭。开启后，切屏可能触发后台传输。通过 Windows 共享路径剪切粘贴可能移除源文件。请只与可信设备配对，详情见[安全与隐私](SECURITY.md)。

## 大文件传输实测

两台 Windows 电脑通过 Wi-Fi 各发送了一个略大于 **1 GiB** 的文件。两个方向均无重试，接收副本与原件的 SHA-256 一致。

| 方向 | 发送端用时 | 平均速度 |
| --- | ---: | ---: |
| 主机 → 客户端 | 9 分 28 秒 | 1.80 MiB/s |
| 客户端 → 主机 | 19 分 15 秒 | 0.89 MiB/s |

另一次**本机断点续传测试**在已接收 4 GiB + 2 MiB 时中断。重连后只补传了剩余的 14 MiB + 137 字节，完整文件校验通过。

以上速度来自这次双机测试，实际表现随网络和设备而变。[查看测试条件、目录传输与断点续传记录](release/VALIDATION.md)

## 开源许可

程序和随附的 DeskTwirl 图稿采用 [GNU GPL 第 2 版](LICENSE)（`GPL-2.0-only`）。适用文件保留 [OpenSSL 链接例外](LICENSES/LicenseRef-OpenSSL-Exception.txt)。版权归属、贡献者致谢、变更说明及各文件许可见 [NOTICE.md](NOTICE.md)、[REUSE.toml](REUSE.toml) 和文件头。
