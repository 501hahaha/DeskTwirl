<!-- Modified by DeskTwirl contributors on 2027-01-01. See NOTICE.md. -->
# DeskTwirl 安全与隐私

本分支提供 Windows x64 程序和源码。适用环境是由同一使用者或相互信任的使用者管理的两台电脑。键鼠控制、剪贴板和文件交接都依赖对端可信。不要将服务端口、Windows 文件共享或命名管道直接暴露到互联网。

## 数据经过哪里

| 通道 | 保护与边界 |
| --- | --- |
| 键鼠、文字和图片剪贴板 | 使用 Deskflow 原生连接。分支的服务配置强制传入 TLS 参数。桌面模式需核对实际设置及对端证书。原生剪贴板接收量受配置上限和 64 MiB 两者中较小值限制。 |
| 文件控制和分批传输 | 控制、批次授权和默认文件传输使用 Windows 命名管道，需要 Windows 共享身份验证。[LanChannel.cs](src/apps/deskflow-gui/bridge/LanChannel.cs) 使用 TLS 1.2 双向认证，校验双方证书有效期和整张证书的 SHA-256 指纹。信任由本地固定指纹决定，未启用在线吊销检查。 |
| 可选高速文件传输 | 客户端存在 `lan.tcp` 且双方确认本次任务后，[TcpTransfer.cs](src/apps/deskflow-gui/bridge/TcpTransfer.cs) 才会在当前键鼠连接的本机 IPv4 地址上短时监听 TCP 24801。连接方地址须匹配当前主机。新连接再次校验双向证书，使用原有认证管道传递的一次性凭据绑定本次任务。没有常驻监听，不修改防火墙。回退路径保留双向认证和文件校验。 |
| 直接共享粘贴 | 对端能访问已有 Windows 共享时，文件内容由 Windows 共享协议传送。实际加密和权限取决于 Windows 配置，独立文件通道的 TLS 不覆盖该路径。剪切后成功粘贴可能删除源文件。 |
| 跨屏预览与接收 | 拖动预览会把名称、类型、数量和坐标等信息发到对端，松手后再复制文件。配对端可以自动收件。传输会检查路径分段、重复项、重解析点及文件摘要，无法确认目标时回落到收件箱。收到的文件仍需自行判断是否可信。 |

首次配对时请通过独立可信渠道核对两台电脑的证书指纹。证书更新后需重新核对两端配置。本地配对文件可改变信任对象，请限制写入权限。身份私钥只应留在所属设备。若私钥有泄露可能，请更换该身份并撤销旧信任。连接状态栏的端口检测只用于显示和判断是否尝试连接，文件身份另由证书校验。

## 传输时的输入优先策略

管道传输沿用 1.5.0 的合并读写策略。高速通道按文件块确认时间调节在途数据量，接收端的加密确认包含当前会话近 500 毫秒是否有输入的标志。任一侧检测到活动时，发送端降低在途数据量。调速只在传输中查询输入时间，不读取按键内容或坐标，不上传时间戳。键鼠共享本身仍需向已配对电脑发送输入事件。

## 本地会保存什么

### 界面与版本更新

- 界面语言和启动检查开关保存到当前用户的 `Software\DeskflowBridge\Interface`。默认不自动联网检查。手动或启用启动检查后，程序向 GitHub 请求本项目的最新正式版。GitHub 可见请求来源地址与更新程序标识。不会上传配对文件、计算机名或输入数据。
- 更新下载仅允许 GitHub 的 HTTPS 地址。安装前核验 SHA-256、内置发布公钥对应的 RSA-3072/SHA-256 分离签名、包内文件清单和产品版本。签名文件名为 `.zip.sig`，与 Windows Authenticode 和局域网配对证书相互独立。不要运行来源不明的安装助手。
- 更新缓存在 `%LOCALAPPDATA%\DeskTwirl\Updates`。更新时桌面程序在用户权限下替换，已安装的服务只允许管理员目录内的专用副本在 UAC 确认后重新校验更新包并替换服务文件。更新不会写入配对、收件箱或服务配置。保留旧版备份可能占用磁盘空间。

### 配对与文件

DeskTwirl 沿用原开发版的存储位置与配对格式。界面更名后，路径和注册表键中仍会出现 `Deskflow` 或 `DeskflowBridge`。

- `lan.pair` 保存两台机器名与证书指纹。`BridgeService.ini` 保存服务角色、机器名、端口、操作员 SID、权限及客户端连接地址等。二者均属于私有部署资料。
- `%LOCALAPPDATA%\DeskflowBridge\State` 下的 `Inbox` 默认保存收件和未完成批次，`DragJobs` 中的待重试任务可以包含源路径，`bridge.log` 等诊断信息可能包含路径、错误、会话与设备信息。删除传输记录不会删除待重试文件或收件内容。
- `HKCU\Software\DeskflowBridge\FileSharing` 下的可选 `InboxPath` 可指定其他本地收件目录。此键还保存偏好和最近 100 批传输摘要。摘要记录时间、方向、方式、数量、字节、时长、结果与重试次数，不包含文件名和路径。直接共享粘贴的文件数据不计入摘要。
- 新配置默认关闭文件剪贴板，已保存的开关继续生效。两端开启后，复制文件并在五分钟内切屏可能触发后台暂存，粘贴之前对端就可能收到副本。原生文字和图片剪贴板另行设置。退出界面后，已安装的系统服务仍可能运行。

## 对照上游安全公告的改动

下表记录旧基线上的针对性修改。公告描述上游问题与版本范围，分支的覆盖范围以代码和[回归记录](release/VALIDATION.md)为准。未进行全面第三方审计，也没有验证已覆盖后续版本的全部安全更新。

| 上游公告 | 本分支的处理位置和范围 |
| --- | --- |
| [Windows 服务权限](https://github.com/deskflow/deskflow/security/advisories/GHSA-6rx5-g478-775c) | [ServiceProfile.h](src/lib/deskflow/ipc/ServiceProfile.h) 从管理员控制的安装目录构造命令，[DaemonIpcServer.cpp](src/lib/deskflow/ipc/DaemonIpcServer.cpp) 校验活动控制台会话与操作员 SID。普通用户请求不提供可执行路径或提权参数。 |
| [剪贴板解析](https://github.com/deskflow/deskflow/security/advisories/GHSA-3jp5-g964-cgmh) | [IClipboard.cpp](src/lib/deskflow/IClipboard.cpp) 在写入前检查完整结构、格式和长度，拒绝异常数据并保留原内容。 |
| [剪贴板上限](https://github.com/deskflow/deskflow/security/advisories/GHSA-jf7g-qghg-p54x) | [ClipboardChunk.cpp](src/lib/deskflow/ClipboardChunk.cpp) 按连接隔离接收状态，核对声明长度、标识、序号与累计量。原生上限不适用于文件传输。 |
| [选项列表](https://github.com/deskflow/deskflow/security/advisories/GHSA-gmvh-3c73-m5gg)、[按键映射](https://github.com/deskflow/deskflow/security/advisories/GHSA-8rcq-7w87-h64j) | [ServerProxy.cpp](src/lib/client/ServerProxy.cpp) 检查键值成对和修饰键范围。 |
| [语言同步](https://github.com/deskflow/deskflow/security/advisories/GHSA-8hqj-422h-c6jx) | [LanguageManager.cpp](src/lib/deskflow/languages/LanguageManager.cpp) 忽略长度不完整的远端语言列表。 |
| [TLS 握手](https://github.com/deskflow/deskflow/security/advisories/GHSA-3mxm-cgh2-6448) | [SecureSocket.cpp](src/lib/net/SecureSocket.cpp) 移除失败路径上阻塞共用网络处理线程的一秒等待。未测量高负载下的可用性。 |

## 报告问题

如果此仓库的 Security 页面提供 “Report a vulnerability”，请使用该私密通道。否则请私下联系提供此预览的维护者。没有私密渠道时，只公开请求建立联系，暂缓披露技术细节。一般问题请附版本、Windows 版本、受影响模块、最小复现步骤和已脱敏的错误片段。

请勿附上私钥、配对文件、服务配置、原始日志、转储、待发任务、真实文件、完整注册表或未经遮盖的截图。涉及原生 Deskflow 的问题可另按[上游安全政策](https://github.com/deskflow/deskflow/security/policy)处理。
