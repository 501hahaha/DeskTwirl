// SPDX-FileCopyrightText: 2026-2027 Windows fork contributors
// SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
// Place only a newly created test file; leave existing desktop items alone.
using System;
using System.Diagnostics;
using System.IO;
using System.Text;
using System.Threading;
using System.Runtime.InteropServices;
using System.Windows.Forms;
class DesktopPointCheck{
    [DllImport("kernel32.dll",CharSet=CharSet.Unicode)]static extern bool SetDllDirectory(string path);
    [DllImport("user32.dll")]static extern bool SetProcessDPIAware();
    [DllImport("DeskflowUI.dll",CharSet=CharSet.Unicode,ExactSpelling=true,CallingConvention=CallingConvention.Cdecl)]
    static extern int BridgeDesktopPoint(string name,int x,int y);
    [STAThread] public static int Main(){
        var output=Path.Combine(AppDomain.CurrentDomain.BaseDirectory,"position-check.txt");
        var key="Bridge-位置检查-"+Guid.NewGuid().ToString("N").Substring(0,10);
        var name=key+".txt";
        var file=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory),name);
        File.WriteAllText(output,"start\n");
        try{
            SetProcessDPIAware();
            var bin=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),"DeskflowBridge");
            SetDllDirectory(bin);
            var r=SystemInformation.VirtualScreen;
            int x=r.X+r.Width/5,y=r.Y+r.Height/2;
            int ready=BridgeDesktopPoint("",x,y);
            File.AppendAllText(output,"Explorer manual placement "+ready+"\n");
            if (ready!=2)return 2;
            using(var f=new FileStream(file,FileMode.CreateNew,FileAccess.Write,FileShare.None))
            using(var w=new StreamWriter(f,Encoding.UTF8))w.WriteLine(key);
            var start=Stopwatch.StartNew();
            foreach(int wait in new[]{120,140,180,260,400,550,750}){
                Thread.Sleep(wait);
                int result=BridgeDesktopPoint(name,x,y);
                File.AppendAllText(output,start.ElapsedMilliseconds+" ms => "+result+"\n");
                if(result==1){Thread.Sleep(350);return 0;}
            }
            return 3;
        }catch(Exception e){File.AppendAllText(output,e.Message);return 1;}
        finally{
            if(File.Exists(file)&&File.ReadAllText(file).Trim()==key)File.Move(file,Path.Combine(AppDomain.CurrentDomain.BaseDirectory,name));
        }
    }
}
