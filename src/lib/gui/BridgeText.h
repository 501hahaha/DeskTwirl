// SPDX-FileCopyrightText: 2026-2027 Windows fork contributors
// SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
#pragma once
#include <QTranslator>
#include <QHash>
namespace bridge {
inline QString languageCode="zh-CN";
inline QHash<QString,QString> translations;
inline bool compactLanguage(){return languageCode.startsWith("zh");}
inline QString uiText(const char *source){
  auto key=QString::fromUtf8(source);
  return translations.value(key,key);
}
inline void loadLanguage(const QString &catalog){
  const auto lines=catalog.split('\n');
  if(lines.isEmpty() || lines.first().isEmpty())return;
  languageCode=lines.first();
  for(auto line:lines.mid(1)){
    const auto tab=line.indexOf('\t');
    if(tab>0)translations.insert(line.left(tab).replace("\\n","\n"),line.mid(tab+1).replace("\\n","\n"));
  }
}
// Translate UI captions only. Internal log fragments and protocol names are unchanged.
class InterfaceTranslator final : public QTranslator {
public:
  using QTranslator::QTranslator;
  bool isEmpty()const override{return false;}
  QString translate(const char *context,const char *source,const char*,int)const override{
    static const QHash<QString,QString> captions={
      {"Preferences","首选项"},{"Regular","常规"},{"Basics","基本设置"},
      {"Prevent this computer from going to sleep","保持本机唤醒"},
      {"Use server's keyboard language on this computer (client mode)","客户端跟随主机的键盘语言"},
      {"Invert scroll direction on this computer (client mode)","客户端反转滚轮方向"},
      {"App","应用程序"},{"Check for updates on startup","启动时检查更新"},
      {"Leave app running in notification area when the window is closed","关闭窗口后保留在系统托盘"},
      {"Hide the window when the app starts","启动时隐藏主窗口"},
      {"Enable TLS Encryption","启用 TLS 加密"},{"Certificate","证书"},{"Key length","密钥长度"},
      {"Regenerate certificate","重新生成证书"},{"Require client certificates","校验客户端证书"},
      {"Advanced","高级"},{"Networking","网络"},{"Network IP","绑定地址"},{"Port","端口"},
      {"Logs","日志"},{"Log to file","将日志写入文件"},{"Info","信息"},{"Debug","调试"},
      {"Debug1","调试 1"},{"Debug2","调试 2"},{"Level","日志级别"},{"Log path","日志文件"},
      {"Use background service (daemon)","使用 Windows 后台服务"},
      {"Run as system only when at the login screen and UAC prompt","仅在登录界面和 UAC 提示时使用系统权限"},
      {"Always run as system (work at login screen and UAC)","始终使用系统权限（含登录界面及 UAC 提示）"},
      {"Server Configuration","屏幕布局与规则"},{"Computers","屏幕布局"},
      {"Drag a computer from the grid to the trashcan to remove it.","将设备拖到回收站可移除。"},
      {"Configure the layout of your computer displays by dragging to where you want.","拖动设备调整相对位置，双击设备编辑详细设置。"},
      {"Drag to the grid to add a new computer.","拖入网格添加设备。"},
      {"Hotkeys","快捷键"},{"New","新建"},{"Edit","编辑"},{"Remove","移除"},{"Actions","操作"},
      {"Dead corners (for this computer)","禁止切屏的角落（本机）"},{"Bottom-left","左下"},{"Top-left","左上"},
      {"Bottom-right","右下"},{"Top-right","右上"},{"Corner size","范围"},{"Misc","其他选项"},
      {"Disable lock to computer (scroll lock key)","禁用 Scroll Lock 锁屏功能"},
      {"Use relative mouse movements","使用相对鼠标移动"},{"Don't take foreground window (Windows only)","不抢占前台窗口（仅 Windows）"},
      {"Enable clipboard sharing","共享文字和图片剪贴板"},{"Limit to:","大小上限"},{"Network","网络"},
      {"Check clients every","客户端心跳间隔"},{"Network protocol","连接协议"},
      {"Switching","切屏方式"},{"Switch after waiting","停留后切屏"},{"Switch on double tap within","双触边切屏间隔"},
      {"Config file","配置文件"},{"Core server config file","主机配置"},{"Use a server config file","使用外部主机配置文件"},
      {"Config file path","文件位置"},{"Computer settings","设备设置"},{"Computer name","设备名称"},
      {"Modifier keys","修饰键映射"},{"Dead corners defaults","禁止切屏的角落"},{"Fixes","兼容性设置"},
      {"CAPS LOCK key","大写锁定键"},{"NUM LOCK key","数字锁定键"},{"SCROLL LOCK key","滚动锁定键"},
      {"Aliases","别名"},{"Add","添加"},{"Configure Action","快捷键操作"},{"When the hotkey is pressed","按下快捷键时"},
      {"When the hotkey is released","松开快捷键时"},{"Press key(s)","按下按键"},{"Release key(s)","松开按键"},
      {"Press and release key(s)","按下并松开按键"},{"Switch to a computer","切换到设备"},{"Switch in a direction","按方向切屏"},
      {"Modify the cursor lock","修改光标锁定"},{"Restart the server","重启主机服务"},
      {"Switch to the computer on the left","切换到左侧设备"},{"Switch to the computer on the right","切换到右侧设备"},
      {"Switch to the computer above","切换到上方设备"},{"Switch to the computer below","切换到下方设备"},
      {"Toggle the cursor lock","切换光标锁定状态"},{"Enable the cursor lock","锁定光标"},{"Disable the cursor lock","解除光标锁定"},
      {"Computers to receive this event","接收此操作的设备"},{"Hotkey","快捷键"},{"Enter the specification for the hotkey:","请按下要设置的快捷键"},
      {"TLS Certificate Regenerated","证书已更新"},{"TLS certificate regenerated successfully.","TLS 证书已重新生成。请重新核对两端配对指纹。"},
      {"OK","确定"},{"Cancel","取消"},{"Save","保存"},{"Close","关闭"},{"Apply","应用"},{"Yes","是"},{"No","否"},
      {"Retry","重试"},{"Discard","放弃"},{"Ignore","忽略"},{"Open","打开"},{"Help","帮助"}
    };
    if(!context || !source)return {};
    auto s=QString::fromUtf8(source).trimmed();
    if(s.startsWith("<html>"))return {};
    if(translations.contains(s))return translations.value(s);
    if(languageCode=="en")return {};
    const auto zh=captions.value(s.remove('&'));
    if(zh.isEmpty())return {};
    return translations.value(zh,compactLanguage()?zh:QString());
  }
};
}
