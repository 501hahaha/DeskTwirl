// SPDX-FileCopyrightText: 2026-2027 Windows fork contributors
// SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
using System;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Reflection;
using System.Threading;
using System.Windows.Forms;

[assembly: AssemblyTitle("DeskTwirl")]
[assembly: AssemblyProduct("DeskTwirl")]
[assembly: AssemblyCompany("DeskTwirl contributors")]
[assembly: AssemblyDescription("Windows 键鼠共享与文件互传")]
[assembly: AssemblyVersion("1.7.1.0")]
[assembly: AssemblyFileVersion("1.7.1.0")]
[assembly: AssemblyInformationalVersion("1.7.1")]

// One interactive process. The main STA runs the upstream Qt UI. A second STA
// owns the OLE drop targets, and never touches Qt objects or creates a tray.
internal static partial class Pair {
    [UnmanagedFunctionPointer(CallingConvention.Cdecl, CharSet=CharSet.Unicode)]
    delegate int Api(int op,[MarshalAs(UnmanagedType.LPWStr)]string arg,IntPtr result,int capacity);
    [DllImport("DeskflowUI.dll", CallingConvention=CallingConvention.Cdecl,ExactSpelling=true)]
    static extern int BridgeMain(Api callback);
    static readonly Api callback=Dispatch;
    static readonly ManualResetEvent ready=new ManualResetEvent(false);
    static Thread agentThread;
    static volatile bool fileClipOn;
    static volatile string currentStatus=UiText.Get("初始化文件传输"),lastFolder=Inbox;
    static string notice;
    static volatile int percent;
    static volatile bool paired;
    static volatile int queued;
    static string[] pendingArgs;
    static bool restart;
    static void StartAgent(bool off){
        if(agentThread!=null)return;
        if(!Local&&!Peer){currentStatus=UiText.Get("未配置此电脑的文件传输");return;}
        agentThread=new Thread(()=>{
            try {
                UserDirectory(DragRoot);UserDirectory(Inbox);
                Application.EnableVisualStyles();
                Application.SetUnhandledExceptionMode(UnhandledExceptionMode.CatchException);
                Application.ThreadException+=(o,e)=>{Log("drag error "+e.Exception);if(app!=null)app.Abandon(true);};
                app=new Agent();
                try{
                    app.Begin();
                    if(off)app.Toggle(true);
                    ready.Set();
                    Application.Run(app);
                }finally{app.Shutdown();}
            } catch(Exception ex){Log("startup "+ex);currentStatus=UiText.Get("文件传输初始化失败");ready.Set();}
        });
        agentThread.IsBackground=true;agentThread.Name="DeskTwirl OLE";agentThread.SetApartmentState(ApartmentState.STA);
        agentThread.Start();
    }
    static void StopAgent(){
        if(agentThread==null){exiting=true;return;}
        if(app!=null)try{app.edge.BeginInvoke(new Action(()=>app.ExitThread()));}catch(InvalidOperationException){}
        if(!agentThread.Join(2500)){exiting=true;CloseStream(lanControl);CloseStream(lanTransfer);}
    }
    static string[] Pending(){
        if(!Lan || !Directory.Exists(DragRoot))return new string[0];
        return Directory.GetFiles(DragRoot,"*.drop").OrderBy(x=>File.GetLastWriteTimeUtc(x)).ToArray();
    }
    static void RefreshStatus(){
        while(!exiting){
            paired=HasKeyboardSession();
            try{queued=Pending().Length;}catch(IOException){}
            Thread.Sleep(1300);
        }
    }
    static int Dispatch(int op,string arg,IntPtr result,int capacity){
        try{
            string value="";
            switch(op){
                case 26: value=UiText.Export();break;
                case 27: value=UiText.Read();break;
                case 28: UiText.Save(arg);break;
                case 29: return Updates.Automatic?1:0;
                case 30: Updates.Automatic=arg=="1";break;
                case 31: value=Updates.Status();break;
                case 32: Updates.Check(false);break;
                case 33: Updates.Download();break;
                case 34: return Updates.Install()?1:0;
                case 35: if(flight!=null)return 0;restart=true;return 1;
                case 36: Updates.Check(true);break;
                case 1:
                    fileClipOn=arg.Contains("clip");
                    StartAgent(arg.StartsWith("off"));
                    if(!Lan)Bg(RefreshStatus);
                    break;
                case 19: Ui(()=>app.ScreenChanged(arg));break;
                case 20: fileClipOn=arg=="on";Ui(()=>app.SetClipboardMode(fileClipOn));break;
                case 2: return (online?1:0)|(flight!=null?2:0)|(paired?4:0)|(queued>0?8:0)|(Local?16:0);
                case 3: value=currentStatus;break;
                case 4: Ui(()=>app.Toggle(arg=="off"));break;
                case 5: Ui(()=>app.Manual(arg.Split(new[]{'\n'},StringSplitOptions.RemoveEmptyEntries)));break;
                case 6: value=Interlocked.Exchange(ref notice,null)??"";break;
                case 7: return percent;
                case 8: value=Inbox;break;
                case 9: value=lastFolder;break;
                case 10: value=string.Join("\n",pendingArgs);break;
                case 11: if(Lan)value=Local?Right:Left;break;
                case 12: value=string.Join("\n",Pending().Select(p=>Path.GetFileName(p)+"\t"+File.ReadLines(p,Utf).FirstOrDefault()));break;
                case 13: case 14:
                    Ui(()=>{
                        if(flight!=null || !online && op==13)return;
                        var item=Pending().FirstOrDefault(p=>Path.GetFileName(p)==arg);
                        if(item==null)return;
                        NoLink(item);
                        if(op==13)app.Manual(File.ReadAllLines(item,Utf),item);
                        else File.Delete(item);
                    });
                    break;
                case 15: paired=HasKeyboardSession();return paired?1:0;
                case 16: value=Environment.MachineName;break;
                case 17: value=paired?LinkStatus():"";break;
                case 18: if(Local&&Lan)value=@"\\"+Right+@"\Desktop";break;
                case 21: value=Summarize();break;
                case 22: value=Events();break;
                case 23: if(Lan)Ui(RestartFileChannel);break;
                case 24: dragOptions=DragOptions.Parse(arg);break;
                case 25: // The settings dialog uses the same pixels as the drag overlay.
                    using(var tip=new Tip())
                    using(var bmp=tip.Render(UiText.Get("项目资料 等 3 项"),UiText.Get("桌面"),UiText.Get("项目资料"),true,3,DragOptions.Parse(arg).style,2))
                    using(var stream=new MemoryStream()){
                        bmp.Save(stream,System.Drawing.Imaging.ImageFormat.Png);
                        int bytes=(int)stream.Length;
                        if(result==IntPtr.Zero||bytes>capacity)return -1;
                        Marshal.Copy(stream.GetBuffer(),0,result,bytes);
                        return bytes;
                    }
                default: return -1;
            }
            if(result!=IntPtr.Zero && capacity>0){
                int n=Math.Min(value.Length,capacity-1);
                Marshal.Copy(value.ToCharArray(),0,result,n);
                Marshal.WriteInt16(result,n*2,0);
            }
            return value.Length;
        }catch(Exception e){Log("bridge "+e.Message);return -1;}
    }
    [STAThread]
    static int Main(string[] args){
        if(Path.GetFileName(Assembly.GetExecutingAssembly().Location).Equals(UpdatePackage.ServiceHelper,StringComparison.OrdinalIgnoreCase)){
            try{return args.Length==2 && args[0]=="--service-update"?UpdatePackage.Service(args[1]):2;}
            catch{return 3;}
        }
        if(args.Length==4 && args[0]=="--apply-update"){
            try{return UpdatePackage.Apply(args);}
            catch{return 7;}
        }
        if(args.Length==1 && (args[0]=="--updated"||args[0]=="--update-failed"))
            notice=UiText.Get("软件更新")+"\n"+UiText.Get(args[0]=="--updated"?"软件更新已完成。":"更新未完成，已保留备份。");
        pendingArgs=args;
        Directory.CreateDirectory(Home);
        try {
            Directory.SetCurrentDirectory(AppDomain.CurrentDomain.BaseDirectory);
            return BridgeMain(callback);
        }catch(Exception e){Log("main "+e);return 2;}
        finally{
            StopAgent();GC.KeepAlive(callback);
            if(restart)Process.Start(new ProcessStartInfo(Assembly.GetExecutingAssembly().Location){UseShellExecute=false});
        }
    }
}
