// SPDX-FileCopyrightText: 2026-2027 Windows fork contributors
// SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
using System;
using System.Collections.Concurrent;
using System.IO;
using System.Net.NetworkInformation;
using System.Threading;

internal static partial class Pair {
    static readonly object logGuard=new object();
    static void Log(string s){
        try{lock(logGuard){
            string path=Path.Combine(Home,"bridge.log");
            if(File.Exists(path)&&new FileInfo(path).Length>262144)File.WriteAllText(path,"");
            File.AppendAllText(path,DateTime.Now.ToString("yyyy-MM-dd HH:mm:ss.fff")+" "+s+Environment.NewLine,Utf);
        }}catch{}
    }
    static void Bg(Action a,ThreadPriority priority=ThreadPriority.Normal) {
        var t=new Thread(()=>{try{a();}catch(Exception e){Log("thread "+e.Message);}});
        t.IsBackground=true;t.Priority=priority;t.Start();
    }
    static volatile string sessionAddress="";
    // A TCP session is only a UI hint. LanStream independently checks both pins.
    static bool Paired() { return Lan && HasKeyboardSession(); }
    static bool HasKeyboardSession() {
        try {
            int port=24800;
            var setting=Microsoft.Win32.Registry.GetValue(@"HKEY_CURRENT_USER\Software\Deskflow\Deskflow\core","port",24800);
            int configured;
            if(int.TryParse(Convert.ToString(setting),out configured) && configured>0 && configured<=65535)port=configured;
            var addresses=new System.Collections.Generic.List<string>();
            var local=new System.Collections.Generic.Dictionary<string,string>();
            foreach(var s in IPGlobalProperties.GetIPGlobalProperties().GetActiveTcpConnections())
                if(s.State==TcpState.Established && 
                    ((!Peer && s.LocalEndPoint.Port==port) || (!Local && s.RemoteEndPoint.Port==port)))
                {
                    var host=s.RemoteEndPoint.Address.ToString();
                    local[host]=s.LocalEndPoint.Address.ToString();
                    addresses.Add(host);
                }
            if(addresses.Count==0){sessionAddress=localAddress="";return false;}
            sessionAddress=addresses[0];
            localAddress=local[sessionAddress];
            return true;
        }catch{return false;}
    }
    static string DragRoot { get{return Path.Combine(Home,"DragJobs");} }
    sealed class Flight {
        internal string id,job,folder,result;
        internal int count;
        internal bool send, manual, clipboard, fast;
        internal volatile string transport="";
        internal volatile bool ready;
        internal long started,done,total,wireBytes;
        internal int retries,reported;
        internal bool partial;
        internal System.Drawing.Point? desktopPoint;
    }
    static volatile Flight flight;
    static volatile bool exiting;
    static volatile Stream lanControl,lanTransfer;
    static void CloseStream(Stream s){if(s!=null)try{s.Dispose();}catch{}}
    static string LinkStatus(){return UiText.Get("局域网 · ")+sessionAddress;}
    static volatile BlockingCollection<string> outgoing;
    static void Send(string line){
        var q=outgoing;
        if(q!=null)try{q.TryAdd(line);}catch(InvalidOperationException){}
    }
    // Move messages contain absolute coordinates. If the UI or pipe is busy,
    // keep just the newest sample, with every control message as a barrier.
    sealed class MoveBatch {
        internal string line;
        internal void Deliver(){app.Message(Interlocked.Exchange(ref line,null));}
        internal bool Replace(string next){
            var previous=Volatile.Read(ref line);
            return previous!=null && string.CompareOrdinal(previous,0,next,0,35)==0 &&
                Interlocked.CompareExchange(ref line,next,previous)==previous;
        }
    }
    static void PipeLoop(){
        int failures=0;
        while(!exiting){
            if(!Paired()){Thread.Sleep(1800);continue;}
            try{
                using(var c=LanStream(Peer,"ui")){
                    lanControl=c;
                    Log("authenticated LAN");
                    Chat(c);
                }
            }catch(Exception e){if(failures==0||failures==3||failures%12==0)Log("link "+e.GetType().Name+" "+e.Message);
                currentStatus=e is TimeoutException?UiText.Get("等待对方启动 DeskTwirl"):e is System.Security.Authentication.AuthenticationException?UiText.Get("键鼠证书校验未通过"):UiText.Get("等待文件连接 · ")+e.Message;}
            finally{
                lanControl=null;
                var old=outgoing;outgoing=null;if(old!=null)old.CompleteAdding();
                Ui(()=>app.Disconnected());
            }
            if(exiting)return;
            failures=online?0:Math.Min(failures+1,1200);
            Thread.Sleep(Local?Math.Min(5000,800+failures*800):300);
        }
    }
    static volatile bool online;
    static void Chat(Stream input){
        var q=new BlockingCollection<string>(256);
        var writer=new StreamWriter(input,Utf,4096,true){AutoFlush=true};
        var reader=new StreamReader(input,Utf,false,4096,true);
        outgoing=q;
        Action disconnect=()=>CloseStream(input);
        Bg(()=>{try{
            foreach(string s in q.GetConsumingEnumerable()){
                var next=s;
                while(next.StartsWith("M ",StringComparison.Ordinal)){
                    string newer;
                    if(!q.TryTake(out newer))break;
                    if(string.CompareOrdinal(next,0,newer,0,35)!=0)writer.WriteLine(next);
                    next=newer;
                }
                writer.WriteLine(next);
            }
        }catch{disconnect();}});
        Ui(()=>app.Introduce());
        long last=Now,lastSent=0;
        using(var timer=new System.Threading.Timer(_=>{
            if(Now-Interlocked.Read(ref last)>18000 || exiting || !Paired())disconnect();
            else try{
                long t=Now;Interlocked.Exchange(ref lastSent,t);
                q.TryAdd("P");
                q.TryAdd("RT "+t);
            }catch{}
        },null,700,3000)){
            MoveBatch pending=null;
            while(!exiting){
                string line=reader.ReadLine();
                if(line==null || line.Length>32000 || (line.Length>256&&!line.StartsWith("V ")))break;
                Interlocked.Exchange(ref last,Now);
                if(Pulse(line,Interlocked.Read(ref lastSent)))continue;
                if(line.StartsWith("M ",StringComparison.Ordinal)){
                    if(pending!=null && pending.Replace(line))continue;
                    pending=new MoveBatch{line=line};Ui(pending.Deliver);
                }else{
                    pending=null;Ui(()=>app.Message(line));
                }
            }
        }
    }
    // Only accept data for a drop that was authorized by this interactive session.
    static void DataListener(){
        while(!exiting){
            Flight f=null;
            try{
                if(!online){Thread.Sleep(150);continue;}
                using(var p=LanStream(true,"data")){
                    lanTransfer=p;
                    var r=new BinaryReader(new BufferedStream(p,131072),Utf);
                    var w=new BinaryWriter(new BufferedStream(p,131072),Utf);
                    string token=ReceiveText(r);
                    var current=flight;
                    if(current==null || !current.ready ||
                        (current.id!=token && current.id+" T1"!=token)) continue;
                    f=current;
                    using(var tcp=AcceptData(w,token!=f.id && DataCapability()!=""))
                        ExchangeOn(f,r,w,tcp);
                    Complete(f);
                }
            }catch(Exception ex){
                Log("data-peer "+ex.Message);
                if(f!=null && f.result!=null)Complete(f);
                Thread.Sleep(500);
            }finally{lanTransfer=null;}
        }
    }
    static void ExchangeOn(Flight f,BinaryReader r,BinaryWriter w,Stream tcp){
        if(tcp!=null){
            lanTransfer=tcp;
            r=new BinaryReader(new BufferedStream(tcp,131072),Utf);
            w=new BinaryWriter(new BufferedStream(tcp,131072),Utf);
        }
        f.transport=tcp==null?UiText.Get("命名管道"):UiText.Get("高速 TCP");
        Log(tcp==null?"transfer pipe":"transfer TCP T1");
        Exclusive(()=>{Exchange(f,r,w,tcp!=null);return 0;});
    }
    static void Exchange(Flight f,BinaryReader r,BinaryWriter w,bool fast){
        if(Peer&&Interlocked.Read(ref f.done)>0)f.retries++;
        if(f.send){
            f.result=SendOne(f.job,r,w,fast);
        } else {
            Require(r.ReadByte()==1,UiText.Get("无效的传输请求。"));
            f.result=ReceiveOne(r,w,fast);
        }
    }
    static void PrimaryTransfer(Flight f){
        Bg(()=>{
            for(int i=0;i<5 && !exiting && f==flight;i++){
                f.retries=i;
                try {
                    using(var c=LanStream(false,"data")){
                        lanTransfer=c;
                        var input=new BinaryReader(new BufferedStream(c,131072),Utf);
                        var output=new BinaryWriter(new BufferedStream(c,131072),Utf);
                        bool request=i==0 && f.fast;
                        SendText(output,f.id+(request?" T1":""));output.Flush();
                        Stream tcp;
                        using(var timer=new System.Threading.Timer(_=>CloseStream(c),null,16000,Timeout.Infinite))
                            tcp=ConnectData(input,request);
                        using(tcp)ExchangeOn(f,input,output,tcp);
                        Complete(f);return;
                    }
                }catch(Exception e){
                    Log("data-host attempt "+(i+1)+" "+e.Message);
                    if(f.result!=null){Complete(f);return;}
                    if(i==4 || e is UnauthorizedAccessException || e is InvalidDataException || e is FileNotFoundException || e is DirectoryNotFoundException){
                        Ui(()=>app.Fail(f,UiText.Get("传输未完成，原件已保留。")+e.Message));return;
                    }
                    Ui(()=>app.Status(UiText.Get("连接中断，准备续传…")));
                }finally{lanTransfer=null;}
                Thread.Sleep(2200);
            }
        },ThreadPriority.BelowNormal);
    }
    static void Complete(Flight f){
        if(!f.send) {
            try{
                var dest=Place(f.result,f.folder,f.desktopPoint);
                Log("placed "+f.id+" "+f.count+" items");
                Ui(()=>app.Finish(f,UiText.Get("已收到 ")+f.count+UiText.Get(" 项"),dest));
            }catch(Exception e){
                f.partial=true;Log("place failed "+e.Message);
                Ui(()=>app.Finish(f,UiText.Get("已收到，未能放入目标。请检查收件箱和目标目录。"),Inbox));
            }
        }else{
            Log("sent "+f.id+" "+f.count+" items");
            Ui(()=>app.Finish(f,UiText.Get("已发送 ")+f.count+UiText.Get(" 项，源文件已保留。"),null));
        }
    }
}
