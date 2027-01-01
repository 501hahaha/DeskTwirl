# DeskTwirl · Windows x64 构建与本地配置

DeskTwirl 包含 Windows 桌面界面、键鼠共享核心和文件传输代理。服务模式另需管理员配置后台服务。运行包需要 Windows x64、.NET Framework 4.8 和 Microsoft Visual C++ 2015–2022 x64 运行库。首次使用请解压至独立可写目录。请勿直接在压缩包中运行。

## 语言和版本更新

「设置 → DeskTwirl 设置 → 常规」提供五种界面语言及跟随系统选项。保存后重启界面生效。可用 `--preview --light --language=en` 在独立目录测试预览，语言代码为 `zh-CN`、`zh-TW`、`en`、`ja` 或 `ko`。

「帮助 → 检查更新」和托盘中的同名入口访问本项目的 GitHub Releases。可在常规设置中启用启动检查。只有用户确认后才会下载和安装，忙于传输时禁止安装。服务模式会请求 Windows 管理员确认。程序会为已有文件建立 `DeskTwirl-Backup-*` 备份。安装失败时先退出界面，核对备份和版本，再恢复匹配的文件。请保留配对资料，不要以示例覆盖原设置。

1.6.0 及以前版本首次升级需手动进行。备份现有程序和私有配置，结束文件传输，退出界面，核对并解压完整正式版 ZIP。保留 `lan.pair`、`lan.tcp` 及原有身份。若已安装本分支服务，管理员应在停止服务后同步三份原生程序与所需动态库，在受管理员保护的服务目录中额外放置一份已验证的 `DeskTwirl.exe` 副本，命名为 `DeskTwirl.ServiceUpdate.exe`。不要复制私人配置到公开包。重启服务和桌面程序，验证两端连接。该辅助程序仅执行经签名的服务升级，旧服务缺少它时不会自动提权安装。

## 从源码构建

在仓库根目录使用 x64 开发者 PowerShell。需要 MSVC C++20、Windows SDK、CMake 3.24 或更高、Ninja、.NET Framework 4.8、Qt 6 MSVC x64 和 OpenSSL 3。下面的 `$Qt` 和 `$Ssl` 分别代表包含 `bin` 的 Qt 与 OpenSSL 开发目录，按本地环境设置。若系统没有 CLI11 和 toml++，首次配置可能联网取头文件。

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DDESKFLOW_BRIDGE=ON -DBUILD_INSTALLER=OFF -DBUILD_DOCS=OFF -DBUILD_TESTS=OFF "-DQt6_DIR=$Qt\lib\cmake\Qt6" "-DOPENSSL_ROOT_DIR=$Ssl"
cmake --build build --target DeskTwirl deskflow-server deskflow-client deskflow-daemon BridgeSecurityCheck --parallel 6
.\bridge-windows\Test-Local.ps1 -Build .\build -Qt $Qt -Ssl $Ssl
```

`build\bin` 中的 `DeskTwirl.exe` 为入口，加载同目录的 `DeskflowUI.dll`。测试脚本只使用临时目录与独立命名管道，需在普通用户的活动控制台会话执行。测试依赖本机 Explorer 桌面。不要将开发目录、测试输出或现有安装目录作为公开附件。

旧构建目标 `DeskflowBridge` 仍可使用，输出为 `DeskTwirl.exe` 和 `DeskTwirl.exe.config`。请从新运行目录启动，旧快捷方式和安装目录不会自动更新。核心进程、服务、配置目录、注册表键及两端通信标识保留兼容名称。现有版本和预览版共用单实例标识。

带齐运行库后，可在单独的可写测试目录用 `.\DeskTwirl.exe --preview --light` 或 `.\DeskTwirl.exe --preview --dark` 检查品牌。预览将主窗口、关于页和托盘等图像写入程序目录，同名图像会被覆盖。预览使用示例设备名，分享任何截图前仍需检查路径和设置。

### 可选的大文件续传回归

在上述构建完成后，加上 `-LargeFile` 可验证跨过 4 GiB 的续传偏移量。临时目录所在磁盘需支持单文件超过 4 GiB，并预留 9 GiB 空间。

```powershell
.\bridge-windows\Test-Local.ps1 -Build .\build -Qt $Qt -Ssl $Ssl -LargeFile
```

测试会分块生成随机文件，在接收超过 4 GiB 后主动中断，重新连接时对照临时文件长度和补传字节数，最终校验长度与 SHA-256。默认模式下样本为 16 MiB，分别测试管道续传、回环 TCP 续传和 TCP 中断后切回管道续传。`-LargeFile` 单独测管道的大偏移量。所有测试都用临时证书，不中断正在使用的键鼠连接。

## 可选的高速文件通道（1.6.0）

1. 两端使用 1.6.0，先按下方说明配对，确认普通文件收发可用。控制和文件授权仍需 Windows 命名管道。
2. 仅在**使用对方键鼠的客户端**上，为实际运行的 `DeskTwirl.exe` 配置 TCP 24801 入站许可，限定本地局域网地址、配对主机地址和当前网络配置文件。程序不会更改防火墙。使用重定向目录时核实规则匹配实际的程序路径，避免通过系统弹窗授权其他网络或端口。
3. 在客户端 `DeskTwirl.exe` 同目录创建名为 `lan.tcp` 的空文件。此项按批次读取。手动发送、跨屏拖放与暂存式文件剪贴板都会尝试使用高速通道。传输进度中会显示“高速 TCP”或“命名管道”。直接共享粘贴仍由 Windows 处理。
4. 未启用、对端为旧版、网络地址不适用、监听端口被占用或无法连通时，可继续使用原管道。传输途中断开时，自动重试通过管道复核已收部分并续传。删除客户端的 `lan.tcp` 并撤销专用入站规则即可停用。不要把本机配对或启用文件加入通用分发包。

## DeskTwirl 设置

从“设置”菜单打开“DeskTwirl 设置”。左侧可切换“常规”“连接与安全”和“日志与服务”。切换页面会保留当前编辑，选择“保存设置”后应用。正在运行的键鼠核心可能重启。“重新生成证书”会立即执行，取消设置无法撤销这项操作。服务接管的选项由安装目录中的配置决定。

“设置”菜单中的“个性化”可直接切换三种跨屏拖放提示并预览。保存后再用于传输。从设置侧栏或帮助菜单打开“关于 DeskTwirl”，可复制版本信息，查看版权、上游贡献者及许可链接。

## 配对与使用

1. 在可信局域网内先配置 DeskTwirl 的键鼠主机和客户端，核对两端证书。桌面布局按主机在左、客户端在右设置。服务运行模式的额外条件见下文。
2. 文件通道要求主机可按 Windows 权限访问客户端上该登录账户的命名管道。只使用现有且经过授权的访问权限。无需开放整个磁盘。不能使用 Windows 命名管道时，文件通道不会建立。
3. 参照 [lan.pair.example](examples/lan.pair.example) 在两端程序目录各自创建 `lan.pair`，四行依次是主机名、客户端名、主机证书指纹、客户端证书指纹。两端顺序相同，主机名使用 Windows 计算机名。指纹为证书 DER 内容的 SHA-256，64 位十六进制字符，不含冒号。可在各自电脑使用 `openssl x509 -in <本机证书路径> -noout -fingerprint -sha256` 查看，只抄录指纹值并去掉分隔符。请勿传送 PEM 文件。
4. 两端重启界面，核对设备与文件连接。缺少配对、格式错误或本机不在配对中时，文件代理不启动。证书过期或指纹不一致时不能完成认证。先用非敏感的小文件试发，再决定是否在两端打开“文件复制粘贴”。
5. 主机向右、客户端向左拖到相邻边缘。确认预览位置后松手，Esc 取消。没有合适目标时可在界面打开收件箱。当前默认位置为 `%LOCALAPPDATA%\DeskflowBridge\State\Inbox`，不会自动迁移旧收件箱。升级时可通过当前用户的 `HKCU\Software\DeskflowBridge\FileSharing\InboxPath`（字符串）指定现有的本地固定磁盘目录。无效或不可用时使用默认目录。

手动发送和拖放保留源文件，失败时请保留原件与 `.接收中` 目录，再从待重试列表恢复。直接共享路径的剪切粘贴可能移动源文件。发送前检查目标电脑磁盘空间，云端占位文件先下载到普通目录。详见[数据流与隐私](../SECURITY.md)。

## 服务模式与本地打包

- 服务从安装目录读取 `BridgeService.ini`。示例见 [BridgeService.ini.example](examples/BridgeService.ini.example)。管理员需按本机设置 `Computer` 和本地控制台用户的 `OperatorSid`。角色为 `server` 或 `client`。客户端另填 `ServerIPv4`。默认建议 `Privilege=desktop`。仅当业务明确需要且已评估额外权限时考虑 `system`。模板中的占位符故意无法通过校验。
- 核心可执行文件和服务配置需在管理员控制的安装目录内。服务使用 `%ProgramData%\Deskflow\tls\deskflow.pem`，主机还需要 `%ProgramData%\Deskflow\deskflow-server.conf`。升级时请同时更新后台服务和桌面程序，仅替换界面不会更新服务组件。
- [Package.ps1](Package.ps1) 按固定文件清单取文件，不接受配对参数。使用 PowerShell 7，传入 `-Build`、`-Qt`、`-Ssl`、`-Notices`、`-Output` 和 `-Zip`。脚本预期 OpenSSL 许可位于 `$Ssl` 上一级的 `info\licenses\LICENSE.txt`。用 `python bridge-windows/collect_notices.py <依赖源码目录> <构建目录>/include THIRD-PARTY.txt` 生成通知文件。脚本按 SHA-256 检查指定版本的 Qt Base、Qt SVG 和 OpenSSL 源码归档。更换依赖时需重新核对。
- 发布者用 [Sign-Release.ps1](Sign-Release.ps1) 对 `DeskTwirl-X.Y.Z-x64.zip` 签名，保留同名 `.sig` 和 `.sha256` 附件。签名密钥只保存在发布者的 Windows 用户密钥容器。独立分支应生成独立密钥并替换公钥、仓库地址和更新源。更新程序不接受未签名包。
- [BuildStandalone.ps1](BuildStandalone.ps1) 和 [Standalone.wxs](Standalone.wxs) 是私有部署工具，需 WiX 5 及 Firewall、Util 扩展和显式 `-PrivateDeployment`。生成的 MSI 内含机器名、账户 SID 和服务配置，安装时可能移除匹配的旧安装并改动服务及防火墙。**不要公开分发该 MSI 或其构建目录。** [ProtectIdentity.ps1](ProtectIdentity.ps1) 会修改已安装证书的权限，请单独审查。
- `Test-Local.ps1` 不运行上述部署工具。`ChannelCheck.cs`、`ServiceCheck.cpp` 与双机集成检查另需本地身份或服务，未纳入默认复测。双机拖放测试可用 `PrepareDragCheck.ps1` 准备同一测试程序，在各自隔离目录自行放入私有配对文件。不要把配对文件放回源码树。
