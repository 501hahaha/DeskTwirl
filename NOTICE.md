# DeskTwirl 来源、修改声明与许可

## 上游与修改范围

本源码以 [Deskflow](https://github.com/deskflow/deskflow) 的 [v1.21.2](https://github.com/deskflow/deskflow/tree/daa095461d4c909a40e84becd1e09a8718f6dcc2) 为基线，完整提交号为 `daa095461d4c909a40e84becd1e09a8718f6dcc2`。上游保留的作者、版权、历史项目名称和许可说明继续适用。本分支原开发名为 Deskflow Bridge。Windows 前端和原生组件均采用 DeskTwirl 1.7.1 产品版本。

Windows 分支贡献者于 2026-12-31 至 2027-01-01 修改了此版本。原生代码中的改动标注了修改日期，新增文件的许可由文件头或 [REUSE.toml](REUSE.toml) 记录。发布预览不继承私人开发仓库的提交记录。

| 部分 | 上游基础及分支修改 |
| --- | --- |
| 键鼠和窗口 | 保留上游服务端、客户端、协议、Qt 主窗口与屏幕布局。修改 [GUI 入口](src/apps/deskflow-gui/deskflow-gui.cpp)、[主窗口](src/lib/gui/MainWindow.cpp) 和服务接入逻辑，新增设备面板、托盘唤醒、诊断、传输记录。 |
| 文件互传 | 在 [Windows 桥接模块](src/apps/deskflow-gui/bridge) 新增命名管道上的双向 TLS、拖放和指针预览、文件剪贴板、批次校验、续传、重名处理与桌面定位。 |
| 防护 | 对照[上游安全公告](https://github.com/deskflow/deskflow/security/advisories)在旧基线上实现针对性修复，涉及服务 IPC、原生剪贴板、选项、语言列表与握手失败处理。范围和复测限制见 [SECURITY.md](SECURITY.md)。 |
| 构建和测试 | 调整 CMake、资源、Windows 路径编码并增加 [Windows 测试与打包工具](bridge-windows)。源码预览去掉原设备专用的 SSH 回退、迁移安装器、真实配对和现场记录，移除上游 CI 与发布凭据引用，更新入口文档和忽略规则。 |

2027-01-01，Windows 界面重做了[设置表单](src/lib/gui/dialogs/DeskTwirlSettings.h)、[关于与致谢](src/lib/gui/dialogs/AboutDialog.cpp)和[拖放样式选择](src/lib/gui/BridgePanel.cpp)。设置继续使用原有键名。预览界面不再通过主窗口的启动步骤创建证书。

## 1.7.1

2027-01-01，DeskTwirl 贡献者修改 Windows 客户端的屏幕离开判断、桌面切换状态及指针位置查询，新增相关回归测试。沿用 1.7.0 的发布依赖。对应源码和许可见[本版发布页](https://github.com/501hahaha/DeskTwirl/releases/tag/v1.7.1)。

## 1.7.0

2027-01-01，DeskTwirl 贡献者增加五语界面、GitHub Releases 更新检查、签名包验证与回退、发布工具及测试。Windows 版使用 Qt Base 6.9.0 和 Qt SVG 6.9.0 的 GPL 第 2 版许可选项、OpenSSL 3.5.10、CLI11 2.4.2 和 toml++ 3.4.0。对应版本的项目源码、依赖源码、构建与安装脚本可从[同一版本发布页](https://github.com/501hahaha/DeskTwirl/releases/tag/v1.7.0)获取。运行包附带 LICENSE、LICENSES、OpenSSL 许可和 THIRD-PARTY.txt。

## 1.6.0 开发版

2027-01-01，DeskTwirl 贡献者增加可选的 [TCP 文件通道](src/apps/deskflow-gui/bridge/TcpTransfer.cs)，更新传输协商、流量控制、进度提示、回环续传测试、构建与打包版本。仍采用原生键鼠协议和原有命名管道兼容路径。

## 1.5.0 更新

2027-01-01，DeskTwirl 贡献者更新了 [Windows 文件通道](src/apps/deskflow-gui/bridge/LanChannel.cs)、文件线程调度、[隔离续传检查](bridge-windows/LocalTransferCheck.cs)及构建与安装包版本号。此版继续使用 Deskflow v1.21.2 的上游基线，沿用以上许可与例外。1.4.3 的发布标签单独保留。

## DeskTwirl 图稿与品牌

2027-01-01，DeskTwirl 贡献者授权将以下五份「跨屏小猫」原始图稿在 [GNU GPL 第 2 版](LICENSE)（`GPL-2.0-only`）下随本项目分发。该许可覆盖这些文件的复制、修改和再分发，包括 SVG 可编辑源文件。图稿不附加 OpenSSL 例外。

- 应用图标的[浅色版](src/apps/res/brand/DeskTwirl.svg)、[深色版](src/apps/res/brand/DeskTwirl-Dark.svg)与 [Windows 多尺寸图标](src/apps/res/brand/DeskTwirl.ico)。
- 横版标志的[浅色版](src/apps/res/brand/DeskTwirl-Logo.svg)和[深色版](src/apps/res/brand/DeskTwirl-Logo-Dark.svg)。

许可只覆盖本仓库实际提供的内容。未随本仓库提供的其他图稿不在授权范围内。软件与图标的版权许可不另行授予商标权，也不代表项目维护者认可、赞助或发布了任何第三方版本。建议派生版本清楚注明发布者和改动，避免造成来源混淆。此项说明不限制许可证已授予的复制、修改或再分发权利。

Windows 构建保留原生组件名、服务名、配置目录、注册表键及通信标识以兼容已有部署。历史版本号用于说明上游来源。

本分支独立维护。上游名称用于说明来源和兼容性。上游维护者没有为本分支提供发布、签名或安全背书。

## 许可如何适用

- 程序整体沿用 [GNU General Public License 第 2 版](LICENSE)（`GPL-2.0-only`）。受 [OpenSSL 例外](LICENSES/LicenseRef-OpenSSL-Exception.txt) 覆盖的文件延续该例外。新增桥接代码按文件标注使用相同许可和例外。本分支保留并延续上游相关文件的 OpenSSL 例外。该例外不延伸到其他依赖。本文记录归属和变更，未改写 GPL 正文。
- 原有代码及素材按各自的 SPDX 标识保留。构建文件和项目文档等按标注使用 [MIT](LICENSES/MIT.txt)，部分 KDE Breeze 图标使用 [LGPL-2.1-only](LICENSES/LGPL-2.1-only.txt)，Deskflow 应用图标另有 GPL 标注。请保留原版权声明、许可及适用例外。
- 该源码包不含编译好的 Qt、OpenSSL 或 Windows 运行库。CMake 可取得 CLI11、toml++ 头文件。构建依赖、编译进程序的代码与随包分发的动态库需要按实际版本分别核对许可。OpenSSL 例外的适用范围见其原文。
- 分发修改后的程序时请保留修改标识和日期。若发布二进制，按 [GPL 第 2、3 条](https://github.com/deskflow/deskflow/blob/v1.21.2/LICENSE) 提供许可和相应的完整可机读源码，包括适用的构建与安装脚本，同时落实实际捆绑依赖的分发义务。
- 程序按各许可中的免责条款提供。安全修复与实测结果有明确范围，无法保证所有设备和网络条件下的行为。
