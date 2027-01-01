// SPDX-FileCopyrightText: 2026-2027 Windows fork contributors
// SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
using System;
using System.IO;
using System.Text;
using System.Linq;
using System.Drawing;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Windows.Forms;
internal static partial class Pair {
    static string DesktopFolder { get{return Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory);} }
    [DllImport("user32.dll")] static extern IntPtr WindowFromPoint(Point p);
    [DllImport("user32.dll")] static extern IntPtr GetAncestor(IntPtr h,uint flags);
    [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern int GetClassName(IntPtr h,StringBuilder b,int n);
    static string ClassName(IntPtr h){var b=new StringBuilder(120);GetClassName(h,b,b.Capacity);return b.ToString();}
    static bool IsUnder(string path,string root){
        if(string.IsNullOrEmpty(root))return false;
        root=root.TrimEnd('\\');
        return path.Equals(root,StringComparison.OrdinalIgnoreCase) || path.StartsWith(root+"\\",StringComparison.OrdinalIgnoreCase);
    }
    static bool FolderAllowed(string path){
        try{
            if(string.IsNullOrEmpty(path) || path.Length<3 || path[1]!=':' || path[2]!='\\' ||
               new DriveInfo(path.Substring(0,1)).DriveType!=DriveType.Fixed || !Directory.Exists(path))return false;
            path=Path.GetFullPath(path);
            foreach(var bad in new[]{Environment.SystemDirectory,Environment.GetFolderPath(Environment.SpecialFolder.Windows),
                Environment.GetFolderPath(Environment.SpecialFolder.Startup),Environment.GetFolderPath(Environment.SpecialFolder.CommonStartup),
                Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles),Environment.GetFolderPath(Environment.SpecialFolder.ProgramFilesX86),
                Home,DragRoot}) if(IsUnder(path,bad))return false;
            for(var d=new DirectoryInfo(path);d!=null;d=d.Parent) if((d.Attributes&FileAttributes.ReparsePoint)!=0)return false;
            return true;
        }catch{return false;}
    }
    static void Release(object c){if(c!=null && Marshal.IsComObject(c))Marshal.ReleaseComObject(c);}
    static string ResolvePoint(Point point){
        var root=GetAncestor(WindowFromPoint(point),2);
        var cls=ClassName(root);
        if(cls=="Progman"||cls=="WorkerW") return DesktopFolder;
        if(cls!="CabinetWClass" && cls!="ExploreWClass")return Inbox;
        dynamic shell=null, windows=null;
        try{
            shell=Activator.CreateInstance(Type.GetTypeFromProgID("Shell.Application"));windows=shell.Windows();
            var matches=new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            for(int i=0;i<(int)windows.Count;i++){
                dynamic win=null,doc=null,folder=null,self=null;
                try{
                    win=windows.Item(i);
                    if(win==null || (long)win.HWND!=root.ToInt64())continue;
                    doc=win.Document;folder=doc.Folder;self=folder.Self;
                    string path=self.Path;
                    if(FolderAllowed(path))matches.Add(path);else return Inbox;
                }catch{} finally{Release(self);Release(folder);Release(doc);Release(win);}
            }
            return matches.Count==1?matches.First():Inbox;
        } catch {return Inbox;} finally {Release(windows);Release(shell);}
    }
    static string Pretty(string folder){
        if(folder==DesktopFolder)return UiText.Get("桌面");
        if(folder==Inbox)return UiText.Get("双机收件箱");
        string n=Path.GetFileName(folder.TrimEnd('\\'));return string.IsNullOrEmpty(n)?folder:n;
    }
    static string Available(string folder,string name,bool dir){
        CheckName(name);
        string ext=dir?"":Path.GetExtension(name);
        string stem=name.Substring(0,name.Length-ext.Length);
        for(int i=0;i<10000;i++){
            string item=i==0?name:stem+" ("+(i+1)+")"+ext;
            string p=Path.Combine(folder,item);
            if(!File.Exists(Extended(p))&&!Directory.Exists(Extended(p)))return p;
        }
        throw new IOException(UiText.Get("同名文件太多。"));
    }
    // Move only complete, verified batches. Never replace a destination file or merge folders.
    static void Relocate(string src,string dst){
        NoLink(Extended(src));
        if (!Directory.Exists(Extended(src))){File.Move(Extended(src),Extended(dst));return;}
        if (string.Equals(Path.GetPathRoot(src),Path.GetPathRoot(dst),StringComparison.OrdinalIgnoreCase)){
            Directory.Move(Extended(src),Extended(dst));return;
        }
        Directory.CreateDirectory(Extended(dst));NoLink(Extended(dst));
        var stamp=Directory.GetLastWriteTimeUtc(Extended(src));
        foreach(string file in Directory.GetFileSystemEntries(Extended(src))){
            var name=Path.GetFileName(file);CheckName(name);
            Relocate(Path.Combine(src,name),Path.Combine(dst,name));
        }
        Directory.SetLastWriteTimeUtc(Extended(dst),stamp);
        Directory.Delete(Extended(src),false);
    }
    [DllImport("DeskflowUI.dll",CharSet=CharSet.Unicode,ExactSpelling=true,CallingConvention=CallingConvention.Cdecl)]
    static extern int BridgeDesktopPoint(string name,int x,int y);
    static void ArrangeNewItems(List<string> items,Point hot){
        var t=new System.Threading.Thread(()=>{
            try{
                // Explorer can publish the desktop item a second or more after
                // the file is visible on disk. Retry only unresolved new items.
                int moved=0;
                var pending=new List<string>(items);
                foreach(int wait in new[]{120,140,180,260,400,550,750}){
                    if(exiting || pending.Count==0)break;
                    System.Threading.Thread.Sleep(wait);
                    foreach(var path in pending.ToArray()){
                        if(exiting)return;
                        if(!File.Exists(path)&&!Directory.Exists(path)){pending.Remove(path);continue;}
                        int result=BridgeDesktopPoint(Path.GetFileName(path),hot.X,hot.Y);
                        if(result==-2)continue;
                        pending.Remove(path);
                        if(result==1)moved++;
                    }
                }
                Log("desktop positions "+moved+"/"+items.Count);
            }catch(Exception ex){Log("desktop placement "+ex.GetType().Name);}
        });
        t.IsBackground=true;t.SetApartmentState(System.Threading.ApartmentState.STA);t.Start();
    }
    static string Place(string verified,string requested,Point? hot){
        Require(Directory.GetParent(verified).FullName.Equals(Inbox,StringComparison.OrdinalIgnoreCase),UiText.Get("收件批次无效。"));
        NoLink(verified);
        if(!FolderAllowed(requested)||IsUnder(requested,Inbox))return verified;
        var created=new List<string>();
        foreach(var src in Directory.GetFileSystemEntries(verified)){
            string dst=Available(requested,Path.GetFileName(src),Directory.Exists(src));
            Relocate(src,dst);
            if(hot.HasValue && created.Count<24)created.Add(dst);
        }
        Directory.Delete(verified,false);
        if(hot.HasValue && created.Count!=0 && requested==DesktopFolder)ArrangeNewItems(created,hot.Value);
        return requested;
    }
}
