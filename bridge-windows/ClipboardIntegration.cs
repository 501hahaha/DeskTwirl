// SPDX-FileCopyrightText: 2026-2027 Windows fork contributors
// SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
// Compile with the bridge source in an isolated QA directory. Never attach the
// user's clipboard listener or mouse hook. Simulate the two Deskflow events.
using System;
using System.IO;
using System.Linq;
using System.Windows.Forms;
using System.Text;
using System.Threading;
using System.Diagnostics;
internal static partial class Pair {
    sealed partial class Agent {
        bool got,issued;
        string root;
        long began;
        string testDir=AppDomain.CurrentDomain.BaseDirectory;
        void CheckPaste(DataObject d){
            Require(!IsCut(d),"staged items must preserve source");
            var files=d.GetFileDropList();
            Require(files.Count==2,"incorrect item count");
            string folder=files.Cast<string>().First(Directory.Exists);
            string text=files.Cast<string>().First(File.Exists);
            string other=Local?Right:Left;
            Require(File.ReadAllText(text).Equals(other,StringComparison.OrdinalIgnoreCase),"direction");
            Require(Directory.Exists(Path.Combine(folder,"子目录","空")),"empty directory");
            byte[] buf=File.ReadAllBytes(Path.Combine(folder,"样本[1].bin"));
            Require(buf.Length==4*1024*1024,"truncated");
            for(int i=0;i<buf.Length;i++)Require(buf[i]==(byte)(i*13+9),"data mismatch");
            got=true;
            Log("VERIFIED 4MiB bytes, UTF-16 list, folder, empty directory, retained copy");
            Console.WriteLine("VERIFIED BUFFER from "+other);
        }
        void BeginCheck(){
            Require(Lan && NameFor("ui").StartsWith("DeskflowBridge-ClipboardCheck-") &&
                    Home.StartsWith(AppDomain.CurrentDomain.BaseDirectory) && Inbox.StartsWith(Home) &&
                    !Directory.Exists(Home),"Use a new isolated test folder and pipe");
            UserDirectory(Home);UserDirectory(DragRoot);UserDirectory(Inbox);
            InstallProgress();var hwnd=edge.Handle;paused=true;clipboardEnabled=true;publishFiles=CheckPaste;
            began=Now;
            Bg(PipeLoop);if(Peer)Bg(DataListener);
        }
        bool RunStep(){
            Application.DoEvents();
            ClipTick();
            if(!issued && CanShare && (Local||got) && flight==null){
                issued=true;
                root=Path.Combine(testDir,"data-"+Guid.NewGuid().ToString("N").Substring(0,10));
                Directory.CreateDirectory(Path.Combine(root,"文件夹 A","子目录","空"));
                var buf=new byte[4*1024*1024];
                for(int i=0;i<buf.Length;i++)buf[i]=(byte)(i*13+9);
                File.WriteAllBytes(Path.Combine(root,"文件夹 A","样本[1].bin"),buf);
                File.WriteAllText(Path.Combine(root,"中文 & 测试.txt"),Environment.MachineName,Utf);
                sourceClip=new ClipOffer{paths=Directory.GetFileSystemEntries(root),count=2,cut=Peer,sequence=GetClipboardSequenceNumber(),id=Guid.NewGuid().ToString("N"),when=Now};
                ScreenChanged(Local?"switch from \""+Left+"\" to \""+Right+"\" at -1920,510":"leaving screen");
                Require(sendAfter>0,"switch event not recognized");
            }
            if(issued && got && flight==null && sendAfter==0){
                Require(Directory.GetFileSystemEntries(root).Length==2,"original missing");
                if(Peer && (sourceClip!=null || !currentStatus.StartsWith("已交接")))return false;
                return true;
            }
            if(Now-began>42000)throw new TimeoutException("integration timeout: "+currentStatus);
            return false;
        }
        public void RunCheck(){
            BeginCheck();
            try{
                while(!RunStep())Thread.Sleep(20);
                var wait=Now;
                while(Interlocked.Read(ref latestRtt)<0&&Now-wait<4500){Application.DoEvents();Thread.Sleep(20);}
                var rows=Events().Split('\n');
                Require(rows.Length==2 && rows.Any(x=>x.Contains("|in|clip|2|")) && rows.Any(x=>x.Contains("|out|clip|2|")),"directions missing");
                foreach(var row in rows){
                    string[] fields=row.Split('|');
                    Require(fields.Length==8 && long.Parse(fields[4])>=4194304 && long.Parse(fields[5])>0 && fields[6]=="ok","incorrect telemetry");
                    Require(!row.Contains("样本")&&!row.Contains(":\\"),"private path in history");
                    Console.WriteLine("summary "+row);
                }
                Require(Events().Length==0,"events must not be duplicated");
                Require(Interlocked.Read(ref latestRtt)>=0,"no latency response");
                Console.WriteLine("control round trip ms: "+latestRtt);
                Thread.Sleep(500);Log("PASS");Console.WriteLine("PASS");
            }
            finally{Shutdown();}
        }
    }
    public static class Integration {
        [STAThread]
        public static int Main(){
            try{app=new Agent();app.RunCheck();return 0;}
            catch(Exception ex){Log("QA fail "+ex);Console.WriteLine(ex);return 1;}
        }
    }
}
