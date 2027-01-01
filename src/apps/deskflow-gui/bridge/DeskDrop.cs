// SPDX-FileCopyrightText: 2026-2027 Windows fork contributors
// SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
using System;
using System.IO;
using System.Diagnostics;
using System.Text;
using System.Linq;
using System.Drawing;
using System.Windows.Forms;
using System.Threading;
using System.Text.RegularExpressions;

internal static partial class Pair {
    static Agent app;
    sealed class DragOptions {
        internal readonly int style;
        internal DragOptions(int style=0){this.style=style;}
        internal static DragOptions Parse(string value){
            var fields=value.Split(',');
            int mode;
            if(fields.Length>2 || !int.TryParse(fields[0],out mode) || mode<0 || mode>2)return new DragOptions();
            return new DragOptions(mode);
        }
        // Older receivers expect a second field. Never import a peer's gain.
        public override string ToString(){return style+",100";}
    }
    static volatile DragOptions dragOptions=new DragOptions();

    static void Ui(Action fn){try{if(!exiting && app!=null)app.edge.BeginInvoke(fn);}catch(InvalidOperationException){}}
    sealed partial class Agent:ApplicationContext {
        internal readonly Edge edge=new Edge();
        readonly System.Windows.Forms.Timer timer=new System.Windows.Forms.Timer();
        int otherW,otherH;
        long lastCheck,lastTip,progressAt,unpressed,statusAt;
        bool paused,blocked;
        bool moveQueued;
        long lastMoveFrame;
        long rearmAt;
        DragOptions appearance;
        bool dragFolder;
        string dragFile;
        Pointer pointer;
        string[] offered;
        string target,dragName;
        bool travelled;
        Point pos, lastPreview;
        bool contact;
        internal bool DragLive {get{return flight!=null && !flight.ready;}}
        internal bool Offering {get{return DragLive && flight.send;}}
        internal void Begin(){
            Log("engine session "+Process.GetCurrentProcess().SessionId+" "+edge.screen);
            var handle=edge.Handle;
            SetClipboardMode(fileClipOn);
            if(!AddClipboardFormatListener(handle))Log("Windows clipboard listener failed");
            Status(UiText.Get("正在连接另一台电脑"));
            timer.Interval=20;timer.Tick+=(s,e)=>Tick();timer.Start();
            InstallProgress();
            Bg(RefreshStatus);Bg(PipeLoop);if(Peer)Bg(DataListener,ThreadPriority.BelowNormal);
        }
        internal void InstallProgress(){
            ShowStatus=s=>Ui(()=>Status(s));
            BytesOnWire=n=>{var f=flight;if(f!=null)Interlocked.Add(ref f.wireBytes,n);};
            Progress=(n,t,path)=>{
                var f=flight;if(f!=null){Interlocked.Exchange(ref f.done,n);Interlocked.Exchange(ref f.total,t);}
                if(Now-Interlocked.Read(ref progressAt)<500)return;
                Interlocked.Exchange(ref progressAt,Now);
                percent=t>0?(int)(100.0*n/t):0;
                Ui(()=>{if(f!=null && f==flight)Status(f.transport+" · "+(f.send?UiText.Get("发送 "):UiText.Get("接收 "))+Size(n)+" / "+Size(t));});
            };
        }
        internal void Shutdown(){
            exiting=true;timer.Stop();StopTracking();CloseStream(lanTransfer);CloseStream(lanControl);
            RemoveClipboardFormatListener(edge.Handle);
            edge.tip.Dispose();edge.ghost.Dispose();edge.Dispose();Log("stopped");
        }
        internal void Status(string s){statusAt=Now;currentStatus=s;}
        internal void Notify(string title,string text){
            Status(title);
            notice=title+"\n"+text;
        }
        internal void Toggle(bool off){
            paused=off;
            if(off && DragLive)Abandon(true);
            Status(off?UiText.Get("跨屏拖放已暂停"):UiText.Get("跨屏拖放已启用"));
        }
        internal void Manual(string[] files,string retry=null,string clipId=null){
            if(!online || flight!=null){Notify(UiText.Get("暂时无法发送"),UiText.Get("请检查连接或等待当前传输完成。"));return;}
            try{
                offered=Sources(files);
                Require(offered.Length<=20000,UiText.Get("一次最多可选择 20000 项。"));
                contact=false;
                var f=flight=new Flight{id=clipId??Guid.NewGuid().ToString("N"),count=offered.Length,started=Now,send=true,manual=true,job=retry,clipboard=clipId!=null};
                Send("Q "+f.id+" "+f.count+(f.clipboard?" clip":" 5000"));
                Commit(offered);
            }catch(Exception ex){Abandon(false);Notify(UiText.Get("无法发送"),ex.Message);}
        }
        internal void Introduce(){var b=edge.screen;localWidth=b.Width;localHeight=b.Height;Send("H 1 "+b.Width+" "+b.Height);}
        internal void Disconnected(){
            if(online)Log("offline");online=false;partnerClip=false;MarkLink(false);ResetClipboard();
            if(DragLive)Abandon(false,"file link closed");
            if(flight==null && !currentStatus.StartsWith(UiText.Get("等待文件连接")) && !currentStatus.StartsWith(UiText.Get("键鼠证书校验未通过")))Status(UiText.Get("等待对方启动 DeskTwirl"));
        }
        internal void Message(string line){
            try{
                var a=line.Split(' ');
                if(a[0]=="H" && a.Length==4 && a[1]=="1"){
                    otherW=int.Parse(a[2]);otherH=int.Parse(a[3]);
                    Require(otherW>=320 && otherW<=64000 && otherH>=240 && otherH<=64000,UiText.Get("无效的屏幕尺寸"));
                    remoteWidth=otherW;remoteHeight=otherH;if(!online)MarkLink(true);
                    online=true;Log("online "+otherW+"x"+otherH);Send(clipboardEnabled?"CLIP 2":"CLIP 0");
                    if(!paused)Status(UiText.Get("就绪  ·  ")+(Local?UiText.Get("拖到右边缘"):UiText.Get("拖到左边缘")));
                    return;
                }
                if(online&&ClipboardMessage(a))return;
                if(!online||a.Length<2||!Regex.IsMatch(a[1],"^[0-9a-f]{32}$"))return;
                string id=a[1];
                if((a[0]=="B"||a[0]=="Q") && a.Length==4){
                    if((paused && a[0]=="B")||flight!=null){Send("C "+id);return;}
                    bool clipboard=a[0]=="Q"&&a[3]=="clip";
                    if(clipboard && (!Current(receivedClip)||!receivedClip.requested||receivedClip.id!=id)){Send("C "+id);return;}
                    int count=int.Parse(a[2]),y=clipboard?0:int.Parse(a[3]);
                    if(clipboard && count!=receivedClip.count){Send("C "+id);return;}
                    if(count<1 || count>20000 || y<0 || y>10000)return;
                    flight=new Flight{id=id,count=count,started=Now,manual=a[0]=="Q",clipboard=clipboard};
                    if(flight.manual)return;
                    handoffState=0;
                    edge.Hide();travelled=false;target=DesktopFolder;dragName=count+UiText.Get(" 项");lastTip=0;
                    appearance=new DragOptions();dragFolder=false;dragFile="";
                    pos=new Point(Local?edge.screen.Width-1:0,(int)(y*(long)edge.screen.Height/10000));
                    timer.Interval=12;
                    if(Local)Track(y,false);
                    Log("offer-in "+id+" "+count);return;
                }
                var f=flight;
                if(f==null||id!=f.id)return;
                if(a[0]=="STYLE" && !f.send && !f.manual && !f.ready && a.Length==3){
                    appearance=DragOptions.Parse(a[2]);
                    return;
                }
                if(a[0]=="LABEL" && !f.send && !f.manual && !f.ready && a.Length==4){
                    try {
                        string label=Utf.GetString(Convert.FromBase64String(a[3]));
                        CheckName(label);
                        dragFile=label;dragFolder=a[2]=="D";
                        dragName=(dragFolder && appearance.style==2?UiText.Get("文件夹  "):"")+label+(f.count>1?UiText.Get(" 等 ")+f.count+UiText.Get(" 项"):"");
                        Preview();
                    }catch(Exception){dragName=f.count+UiText.Get(" 项");}
                    return;
                }
                if(a[0]=="C"){
                    if(!f.ready)Abandon(f.send,"peer cancelled");
                    else if(lanTransfer==null && f.result==null){
                        Report(f,"failed");flight=null;
                        // A rejected job stays local for explicit retry.
                        Notify(UiText.Get("未发送"),UiText.Get("对方已取消或正在传送另一批文件。"));
                    }
                }else if(a[0]=="M" && a.Length==5 && DragLive && !f.send && Peer){
                    pos=new Point(Math.Max(0,Math.Min(edge.screen.Width-1,int.Parse(a[2]))),Math.Max(0,Math.Min(edge.screen.Height-1,int.Parse(a[3]))));
                    travelled=(a[4]=="1"); Preview();
                }else if(a[0]=="F" && DragLive && !f.send){
                    f.fast=a.Length==3 && a[2]=="T1";
                    FlushMove();
                    if(pointer!=null&&pointer.back){Abandon(true,"returned at release");return;}
                    f.folder=f.manual?Inbox:Destination();
                    if(!f.manual&&travelled&&f.folder==DesktopFolder)f.desktopPoint=ScreenPoint();
                    if(!f.manual)ArmHandoff();
                    f.started=Now;f.ready=true;StopTracking();
                    Log("drop-in "+id+" "+(f.folder==DesktopFolder?"desktop":f.folder==Inbox?"inbox":"folder"));
                    Status(UiText.Get("准备接收 ")+f.count+UiText.Get(" 项"));
                    Send("A "+id+DataCapability());if(Local)PrimaryTransfer(f);
                }else if(a[0]=="A" && f.send && f.ready && Local && !contact){
                    f.fast=a.Length==3 && a[2]=="T1";
                    contact=true;PrimaryTransfer(f);
                }else if(a[0]=="X" && f.ready){
                    if(f.result==null)Fail(f,UiText.Get("传输没有完成，原文件仍在源电脑。"));
                }
            }catch(Exception e){Log("message "+e.Message);if(DragLive)Abandon(true);}
        }
        internal bool Offer(string[] src,int y){
            if(!online||paused||flight!=null||blocked||src.Length>20000)return false;
            offered=Sources(src);
            var f=flight=new Flight{id=Guid.NewGuid().ToString("N"),count=src.Length,started=Now,send=true};
            int relativeY=Math.Max(0,Math.Min(9999,(int)((long)(y-edge.screen.Top)*10000/edge.screen.Height)));
            travelled=false;contact=false;unpressed=0;handoffState=0;
            appearance=dragOptions;
            Send("B "+f.id+" "+src.Length+" "+relativeY);
            Send("STYLE "+f.id+" "+appearance);
            string name=Path.GetFileName(offered[0]);
            if(name.Length>44)name=name.Substring(0,30)+"…"+name.Substring(name.Length-13);
            Send("LABEL "+f.id+" "+(Directory.Exists(offered[0])?"D":"F")+" "+Convert.ToBase64String(Encoding.UTF8.GetBytes(name)));
            Log("offer-out "+f.id+" "+src.Length);
            timer.Interval=12;edge.Strip(true);
            if(Local)Track(relativeY,true);
            return true;
        }
        void Track(int y,bool fromLeft){
            var p=pointer=new Pointer(fromLeft?otherW:edge.screen.Width,fromLeft?otherH:edge.screen.Height,y,fromLeft);
            if(!fromLeft)p.Start();
            else Ui(()=>{if(pointer==p)p.Start();});
        }
        internal void RawMessage(IntPtr packet){
            var p=pointer;
            if(!DragLive || p==null || p.raw==null)return;
            p.raw.Read(packet,p);
            // Render after the input callback returns, without waiting for the
            // next WinForms timer. Coalesce bursts and keep the timer as backup.
            if(moveQueued || Now-lastMoveFrame<4)return;
            moveQueued=true;
            Ui(()=>{
                moveQueued=false;
                if(pointer==p && DragLive)FlushMove();
            });
        }
        void FlushMove(){
            if(pointer!=null)pointer.Drain(Now);
            if(pointer==null||!pointer.changed||!DragLive)return;
            lastMoveFrame=Now;
            pointer.changed=false;
            pos=new Point(pointer.x,pointer.y);travelled=pointer.travelled;
            if(Offering)Send("M "+flight.id+" "+pos.X+" "+pos.Y+" "+(travelled?"1":"0"));
            else Preview();
        }
        Point ScreenPoint(){
            Point p=new Point(edge.screen.X+pos.X,edge.screen.Y+pos.Y);
            Rectangle b=Screen.FromPoint(p).Bounds;
            return new Point(Math.Min(b.Right-1,Math.Max(b.Left,p.X)),Math.Min(b.Bottom-1,Math.Max(b.Top,p.Y)));
        }
        string Destination(){
            if(!travelled)return DesktopFolder;
            return ResolvePoint(ScreenPoint());
        }
        void Preview(){
            var drag=flight;
            if(drag==null || drag.ready || drag.send || drag.manual)return;
            // Wait briefly for the matching label instead of fetching a generic
            // shell icon and immediately replacing it on every new drag.
            if(dragFile.Length==0 && Now-drag.started<75)return;
            if(Now-lastTip>175){
                var folder=Destination();
                if(flight!=drag || drag.ready)return;
                target=folder;lastTip=Now;lastPreview=pos;
            }
            var p=ScreenPoint();var b=Screen.FromPoint(p).Bounds;
            var label=Pretty(target);
            edge.ghost.ShowAt(b,p,appearance.style);
            edge.tip.Display(b,new Point(p.X-b.Left,p.Y-b.Top),dragName,label,dragFile,dragFolder,drag.count,appearance.style);
        }
        internal bool Commit(string[] src){
            var f=flight;
            if(!Offering || !online || (src!=null && !offered.SequenceEqual(Sources(src),StringComparer.OrdinalIgnoreCase)))return false;
            FlushMove();
            if(pointer!=null&&pointer.back)return false;
            string path=f.job??Path.Combine(DragRoot,f.id+".drop");
            if(f.job==null)
            using(var stream=new FileStream(path,FileMode.CreateNew,FileAccess.Write,FileShare.None))
            using(var writer=new StreamWriter(stream,Utf))foreach(var item in offered)writer.WriteLine(item);
            f.job=path;f.started=Now;f.ready=true;
            if(!f.manual)ArmHandoff();
            StopTracking();Send("F "+f.id+DataCapability());Log("drop-out "+f.id);
            Status(UiText.Get("准备发送 ")+f.count+UiText.Get(" 项"));return true;
        }
        void StopTracking(){
            if(pointer!=null){pointer.Dispose();pointer=null;}
            timer.Interval=20;edge.tip.Hide();edge.ghost.Hide();edge.Hide();offered=null;unpressed=0;
        }
        internal void Abandon(bool block,string reason="cancelled"){
            if(!DragLive)return;
            var old=flight;flight=null;
            // Only the Explorer source owns a real strip. After a return, let
            // the same held drag re-enter once it has moved clear of the strip.
            blocked=old.send && !old.manual && block;
            if(blocked)rearmAt=Now+100;
            StopTracking();Send("C "+old.id);Log("cancel "+old.id+" reason="+reason+" blocked="+blocked);
        }
        internal void Finish(Flight f,string s,string folder){
            if(f!=flight)return;
            Report(f,f.partial?"inbox":"ok");flight=null;percent=0;if(folder!=null)lastFolder=folder;
            if(f.clipboard){
                if(f.send)Status(UiText.Get("已交接 ")+f.count+UiText.Get(" 项，源文件已保留。"));
                else ReadyFromInbox(f,f.result);
                return;
            }
            Notify(f.send?UiText.Get("跨屏复制完成"):UiText.Get("跨屏文件已收到"),s+(folder==null?"":"\n"+folder));
        }
        internal void Fail(Flight f,string error){
            if(f!=flight)return;
            Report(f,"failed");flight=null;percent=0;Send("X "+f.id);
            Log("failed "+f.id+" "+error);
            Notify(UiText.Get("跨屏复制未完成"),error+UiText.Get(" 可从文件面板重试。"));
        }
        void Tick(){
            ClipTick();HandoffTick();
            long now=Now;
            if(now-lastCheck>1000){
                lastCheck=now;

                var b=SystemInformation.VirtualScreen;
                if(edge.screen!=b){if(DragLive)Abandon(true);edge.screen=b;if(online)Introduce();}
                if(flight==null && online && !paused && now-statusAt>12000)Status(UiText.Get("就绪  ·  ")+(Local?UiText.Get("拖到右边缘"):UiText.Get("拖到左边缘")));
            }

            bool down=ButtonDown;
            Point cursor;
            if(!down || (blocked && now>=rearmAt && GetCursorPos(out cursor) &&
               ClearOfStrip(edge.screen,cursor,Local)))blocked=false;
            var f=flight;
            if(f==null){
                // Prepare the target before a fast drag hits the clamped edge.
                if(online && down && !paused && !blocked)edge.Strip(false);
                else if(edge.Visible)edge.Hide();
            }else if(!f.ready){
                if(pointer!=null && pointer.engaged==0 && Offering && down)pointer.Start();
                FlushMove();
                if(now-f.started>45000 || (pointer!=null&&(pointer.back || (pointer.stopped!=0 && now-pointer.stopped>1200)))){
                    Abandon(true,pointer!=null&&pointer.back?"returned to source":pointer!=null&&pointer.stopped!=0?"release without drop":"drag timeout");return;
                }
                if(down)unpressed=0;
                if(f.send&&!down){if(unpressed==0)unpressed=now;else if(now-unpressed>700)Abandon(true,"no OLE drop");}
                if(DragLive && !f.manual && !f.send && (lastTip==0||pos!=lastPreview) && Now-lastTip>175)Preview();
            }else if(now-f.started>90000 && now-Interlocked.Read(ref progressAt)>90000 && lanTransfer==null){
                Fail(f,UiText.Get("等待对端超时，请检查两台电脑的连接。"));
            }

        }
    }
}
