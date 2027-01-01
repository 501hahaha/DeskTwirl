// SPDX-FileCopyrightText: 2026-2027 Windows fork contributors
// SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
// Boundary and compatibility checks. Only an isolated, unprivileged test pipe
// is used. There is no watchdog or process launcher in this test.
#include "arch/Arch.h"
#include "base/Log.h"
#include "client/ServerProxy.h"
#include "deskflow/Clipboard.h"
#include "deskflow/ClipboardChunk.h"
#include "deskflow/ProtocolTypes.h"
#include "deskflow/ipc/DaemonIpcServer.h"
#include "deskflow/languages/LanguageManager.h"
#include "platform/MSWindowsCursorState.h"
#include <QCoreApplication>
#include <QLocalSocket>
#include <QTimer>
#include <QUuid>
#include <cstdio>

#define CHECK(expr) do { if(!(expr)){ std::fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#expr);return 1;} } while(false)

int main(int argc, char **argv)
{
  QCoreApplication app(argc,argv);
  Arch arch;
  arch.init();
  Log log;
  using namespace deskflow::core::ipc;
  // A secondary on another desktop cannot veto an already-issued CLeave.
  // Failed reads must keep the most recent valid position, without replaying
  // it after a genuine leave, disconnect, display removal or relative move.
  int probes=0;
  auto unavailable=[&]{++probes;return false;};
  CHECK(MSWindowsCursorState::canLeave(false,unavailable) && probes==0);
  CHECK(!MSWindowsCursorState::canLeave(true,unavailable) && probes==1);
  CHECK(MSWindowsCursorState::canLeave(true,[]{return true;}));
  MSWindowsCursorState secondary(false),primary(true);
  auto fallback=[&]{return secondary.fallback(-1920,0,3840,1080,{960,540});};
  CHECK(!secondary.entered() && primary.entered());
  for(int i=0;i<100;++i){
    secondary.remember(-1240,321);
    CHECK(fallback().x==960);
    secondary.enter();
    CHECK(fallback().x==-1240 && fallback().y==321);
    CHECK(secondary.fallback(0,0,1920,1080,{960,540}).x==960);
    secondary.leave();
    CHECK(!secondary.entered() && fallback().x==960);
    secondary.enter();
    CHECK(fallback().x==960);
    secondary.remember(1200,330);
    secondary.invalidate();
    CHECK(fallback().x==960);
    secondary.remember(-1920,0);
    CHECK(fallback().x==-1920);
    secondary.remember(1920,0);
    CHECK(fallback().x==960);
    secondary.remember(100,1080);
    CHECK(fallback().y==540);
    secondary.remember(400,350);
    secondary.reset();
    CHECK(!secondary.entered() && fallback().x==960);
  }
  primary.remember(20,60);
  CHECK(primary.fallback(0,0,1600,900,{800,450}).x==800);
  std::puts("PASS Windows desktop cursor ownership, unreadable cursor, multi-monitor and reset");
  Clipboard clip;
  CHECK(clip.open(1));
  clip.empty();
  clip.add(IClipboard::kText, "hello");
  clip.close();
  const auto original=clip.marshall();
  CHECK(IClipboard::validPayload(original));
  for(size_t n=0;n<original.size();++n){
    const auto shortened=original.substr(0,n);
    CHECK(!IClipboard::validPayload(shortened));
    clip.unmarshall(shortened,2);
    CHECK(clip.marshall()==original);
  }
  ClipboardChunk::Receiver a,b;
  const size_t max=original.size();
  const auto length=std::to_string(max);
  CHECK(a.append(0,5,kDataStart,length,max)==kStart);
  CHECK(b.append(0,9,kDataStart,length,max)==kStart);
  CHECK(a.append(0,5,kDataChunk,original.substr(0,4),max)==kNotFinish);
  CHECK(b.append(0,9,kDataChunk,original,max)==kNotFinish);
  CHECK(b.append(0,9,kDataEnd,"",max)==kFinish && b.payload()==original);
  CHECK(a.append(0,5,kDataChunk,original.substr(4),max)==kNotFinish);
  CHECK(a.append(0,5,kDataEnd,"",max)==kFinish && a.payload()==original);
  CHECK(a.append(0,5,kDataStart,length,max-1)==kError && a.payload().empty());
  CHECK(a.append(0,5,kDataStart,length,0)==kError);
  CHECK(a.append(0,5,kDataStart,length,max)==kStart);
  CHECK(a.append(0,6,kDataChunk,original,max)==kError);
  CHECK(a.append(0,7,kDataStart,length,max)==kStart);
  CHECK(a.append(0,7,kDataChunk,original+"!",max)==kError);
  CHECK(a.append(0,8,kDataStart,"invalid",max)==kError);
  CHECK(a.append(0,9,kDataStart,length,max)==kStart);
  CHECK(a.append(0,9,kDataChunk,original,max)==kNotFinish);
  CHECK(a.append(0,9,kDataEnd,"",max)==kFinish);
  CHECK(ServerProxy::validOptions({kOptionModifierMapForShift,kKeyModifierIDControl}));
  CHECK(!ServerProxy::validOptions({kOptionModifierMapForShift}));
  CHECK(!ServerProxy::validOptions({kOptionModifierMapForAlt,kKeyModifierIDLast}));
  deskflow::languages::LanguageManager lang({"en","zh"});
  lang.setRemoteLanguages("enzh");
  CHECK(lang.getRemoteLanguages().size()==2);
  lang.setRemoteLanguages("e");
  CHECK(lang.getRemoteLanguages().empty());
  std::puts("PASS clipboard bounds, independent transfers, malformed options, modifiers, language sync");
  const auto profile=ServiceProfile::load();
  CHECK(profile.valid());
  CHECK(profile.command.startsWith('"'+QDir::toNativeSeparators(app.applicationDirPath())+"\\deskflow-"+profile.role+".exe\" "));
  CHECK(profile.command.contains(" --enable-crypto "));
  const bool denied=app.arguments().contains("--expect-denied");
  DaemonIpcServer server(&app,"test.log");
  const auto address=QString("BridgeCheck-%1").arg(QUuid::createUuid().toString(QUuid::Id128));
  server.listen(address);
  int starts=0,stops=0;
  QObject::connect(&server,&DaemonIpcServer::startProcessRequested,[&]{++starts;});
  QObject::connect(&server,&DaemonIpcServer::stopProcessRequested,[&]{++stops;});
  QLocalSocket peer;
  QByteArray replies;
  QObject::connect(&peer,&QLocalSocket::connected,[&]{
    peer.write("hello\n");
    if(!denied){
      peer.write("unrecognized\n");
      peer.write("startProfile="+profile.role.toUtf8()+"\n");
      peer.write("stop\n");
    }
  });
  QObject::connect(&peer,&QLocalSocket::readyRead,[&]{
    replies+=peer.readAll();
    if(replies.count('\n')>=4)app.quit();
  });
  QObject::connect(&peer,&QLocalSocket::disconnected,&app,&QCoreApplication::quit);
  QTimer::singleShot(0,&app,[&]{peer.connectToServer(address);});
  QTimer::singleShot(4000,&app,&QCoreApplication::quit);
  app.exec();
  if(denied){
    CHECK(peer.state()==QLocalSocket::UnconnectedState && replies.isEmpty() && !starts && !stops);
  }else{
    CHECK(replies=="hello\nerror\nok\nok\n" && starts==1 && stops==1);
  }
  std::puts(denied?"PASS wrong SID rejected":"PASS installed profile, local operator IPC, allowed start/stop, unknown rejected");
  return 0;
}
