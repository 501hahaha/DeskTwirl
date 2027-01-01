<!-- Modified by DeskTwirl contributors on 2027-01-01. Based on Deskflow v1.21.2. -->
<picture>
  <source media="(prefers-color-scheme: dark)" srcset="src/apps/res/brand/DeskTwirl-Logo-Dark.svg">
  <img alt="DeskTwirl" width="320" src="src/apps/res/brand/DeskTwirl-Logo.svg">
</picture>

# DeskTwirl · Windows 键鼠共享与文件互传

一套键鼠控制两台 Windows 电脑。把文件拖过屏幕边缘，松手后复制到另一台电脑的桌面或资源管理器目录。也可以从窗口选择文件、发送文件夹，或在两端开启文件剪贴板后跨屏粘贴。

**源码预览 · Windows x64**　基于 [Deskflow v1.21.2](https://github.com/deskflow/deskflow/releases/tag/v1.21.2) 的独立衍生版。DeskTwirl 1.4.3 使用彩色「跨屏小猫」标识。Windows 前端入口为 `DeskTwirl.exe`。此仓库由分支维护者负责，未发布通用安装包。

[构建与配对](bridge-windows/README.md) · [稳定性与测试记录](release/VALIDATION.md) · [安全与隐私](SECURITY.md) · [上游、改动与许可](NOTICE.md)

## 在 Deskflow 上增加了什么

Deskflow 提供跨屏键鼠输入、屏幕布局、快捷键、原生剪贴板与 TLS。这个分支沿用其核心和 Qt 主窗口，主要补充 Windows 之间的文件操作。

| 场景 | 这个分支的处理 |
| --- | --- |
| 跨屏拖放 | 主机从右边缘拖出，对端从左边缘拖回。预览跟随 Windows 位移，支持三种样式、反向撤回及 Esc 取消。松手后复制，识别不了目标就转入收件箱。 |
| 复制和粘贴 | 文件剪贴板须两端开启。可访问既有共享时交给 Windows 粘贴，否则经独立加密通道暂存，切换后新复制的内容优先。 |
| 传输中断 | 批次暂存、文件级 SHA-256 校验、断点续传和失败任务重试。重名另存，文件夹不合并。 |
| 连接诊断 | 文件通道往返延迟、进度、实际传输字节、最近 100 批记录和单独重连。托盘与快捷方式唤醒已有窗口。 |
| 服务与安全 | 服务按受保护的配置启动，控制请求核对本机控制台会话和账户。补充剪贴板、输入选项及语言同步的边界检查。 |

## 验证范围

两台已配对的 Windows 电脑都运行 DeskTwirl 1.4.3。通过各自安装的“发送到”入口双向发送测试目录，每个方向约 8 MiB。全部文件的 SHA-256 与原件一致，空文件和多级空目录保留，两批均未重试。

在 Windows x64 本机隔离回归中，两进程使用临时证书传输 16 MiB 文件。接收 2 MiB 后中断，再次连接只发送余下的 14 MiB，最终内容逐字节一致。两种屏宽、两个方向和三档输入组成的 **12 组模拟拖动**，每组结束时的预览位移与输入一致。

目前能确认的是这些场景下的恢复和输入处理。尚无长时间在线率、相对上游的故障率降幅或实体鼠标端到端延迟数据。原双机记录与本次候选版的复测条件见[验证报告](release/VALIDATION.md)。

## 使用前

- 先在可信局域网内配置键鼠连接和各自的证书。文件通道需要两端的 Windows 共享身份验证和本地配对文件。缺少有效配对时，文件代理保持关闭。
- 新配置默认关闭文件剪贴板。开启后，切屏可能触发自动传输。Windows 共享路径上的“剪切”可能移除源文件，涉及重要数据时请先用副本验证。
- 仅支持桌面与常规资源管理器目录。暂存文件需要自行清理。配对设备可以发送文件，请只信任自己控制的电脑。
- 当前发布范围是源码。原 Deskflow 的下载、平台支持、更新通知和安全支持承诺归上游项目。本分支的 Windows 文件功能尚未验证其他平台。

## 许可与致谢

DeskTwirl 程序整体沿用 [GNU GPL 第 2 版](LICENSE)（`GPL-2.0-only`），带例外声明的文件保留 [OpenSSL 链接例外](LICENSES/LicenseRef-OpenSSL-Exception.txt)。源码版图标按 `GPL-2.0-only` 提供。各文件的版权、具体许可及品牌使用说明见 [NOTICE.md](NOTICE.md)、[REUSE.toml](REUSE.toml) 和文件头。

感谢 Deskflow 开发者、Symless、KDE Breeze 及历代贡献者。DeskTwirl 独立维护。
