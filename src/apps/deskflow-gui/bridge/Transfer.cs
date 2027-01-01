// SPDX-FileCopyrightText: 2026-2027 Windows fork contributors
// SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
using System;
using System.IO;
using System.Linq;
using System.Text;
using System.Diagnostics;
using System.Collections.Generic;
using System.Threading;
using System.Security.Cryptography;
using System.Text.RegularExpressions;
using System.Net;
using System.Net.Sockets;
using System.Security.AccessControl;
using System.Security.Principal;

internal static partial class Pair {
    static string Left { get { return profile == null ? "" : profile.Server; } }
    static string Right { get { return profile == null ? "" : profile.Client; } }
    static bool Local { get { return profile != null && Environment.MachineName.Equals(Left, StringComparison.OrdinalIgnoreCase); } }
    static bool Peer { get { return profile != null && Environment.MachineName.Equals(Right, StringComparison.OrdinalIgnoreCase); } }
    static bool Lan { get { return Local || Peer; } }
#if BRIDGE_ISOLATED_TEST
    static string Home { get { return Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "isolated"); } }
#else
    static string Home { get { return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "DeskflowBridge", "State"); } }
#endif
    // Keep an existing local inbox across upgrades without shipping its location.
    static class InboxLocation {
        internal static readonly string Value = Resolve();
        static string Resolve() {
#if !BRIDGE_ISOLATED_TEST
            try {
                var path = Microsoft.Win32.Registry.GetValue(
                    @"HKEY_CURRENT_USER\Software\DeskflowBridge\FileSharing", "InboxPath", null) as string;
                if (!String.IsNullOrWhiteSpace(path) && Regex.IsMatch(path, @"^[A-Za-z]:\\.+")) {
                    var full = Path.GetFullPath(path).TrimEnd('\\');
                    var root = Path.GetPathRoot(full);
                    if (full.Length > root.Length && new DriveInfo(root).DriveType == DriveType.Fixed &&
                        Directory.Exists(full) && (File.GetAttributes(full) & FileAttributes.ReparsePoint) == 0)
                        return full;
                }
            } catch (IOException) {}
              catch (ArgumentException) {}
              catch (NotSupportedException) {}
              catch (UnauthorizedAccessException) {}
              catch (System.Security.SecurityException) {}
#endif
            return Path.Combine(Home, "Inbox");
        }
    }
    static string Inbox { get { return InboxLocation.Value; } }
    static readonly UTF8Encoding Utf = new UTF8Encoding(false, true);
    static readonly byte[] Buffer = new byte[512*1024];
    static Action<string> ShowStatus = delegate {};
    static Action<int> BytesOnWire=delegate{};
    static Action<long,long,string> Progress = delegate {};
    static void Require(bool b, string s) { if (!b) throw new InvalidDataException(s); }
    static void StopIfCanceled(){if(exiting)throw new OperationCanceledException(UiText.Get("程序正在退出。"));}
    static string Size(long n) {
        if(n < 1024) return n+" B";
        if(n < 1048576) return (n/1024.0).ToString("0.#")+" KiB";
        if(n < 1073741824) return (n/1048576.0).ToString("0.#")+" MiB";
        return (n/1073741824.0).ToString("0.00")+" GiB";
    }
    static string Extended(string p) { return p.StartsWith(@"\\?\") ? p : @"\\?\"+p; }
    static void NoLink(string path) {
        Require((File.GetAttributes(path)&FileAttributes.ReparsePoint)==0, UiText.Get("不跟随链接、联接或云占位文件，请先复制到普通文件夹。\n")+path);
    }
    static void UserDirectory(string path) {
        if (!Directory.Exists(path)) {
            var a=new DirectorySecurity();
            a.SetAccessRuleProtection(true,false);
            foreach(var sid in new [] {WindowsIdentity.GetCurrent().User,new SecurityIdentifier(WellKnownSidType.LocalSystemSid,null),new SecurityIdentifier(WellKnownSidType.BuiltinAdministratorsSid,null)})
                a.AddAccessRule(new FileSystemAccessRule(sid,FileSystemRights.FullControl,InheritanceFlags.ContainerInherit|InheritanceFlags.ObjectInherit,PropagationFlags.None,AccessControlType.Allow));
            Directory.CreateDirectory(path,a);
        }
        NoLink(path);
    }
    static void CheckName(string s) {
        Require(s.Length>0 && !s.EndsWith(".") && !s.EndsWith(" ") && s.IndexOfAny(Path.GetInvalidFileNameChars())<0 &&
            !Regex.IsMatch(s,@"^(CON|PRN|AUX|NUL|COM[0-9¹²³]|LPT[0-9¹²³]|CONIN\$|CONOUT\$) *(?:\.|$)",RegexOptions.IgnoreCase|RegexOptions.CultureInvariant), UiText.Get("不支持的文件名 ")+s);
    }
    static string[] Sources(string[] files) {
        Require(files.Length>0, UiText.Get("请先在资源管理器选中文件或文件夹。"));
        var roots=new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        return files.Select(s=>{
            var p=Path.GetFullPath(s).TrimEnd('\\');
            Require(p.Length>3 && p[1]==':' && p[2]=='\\' && new DriveInfo(p.Substring(0,1)).DriveType!=DriveType.Network,UiText.Get("请选择本机磁盘里的文件或文件夹。"));
            Require(!p.StartsWith(Inbox+"\\",StringComparison.OrdinalIgnoreCase) && !p.Equals(Inbox,StringComparison.OrdinalIgnoreCase), UiText.Get("请将收件箱里的文件移到其他目录后再回传。"));
            NoLink(Extended(p));
            Require(roots.Add(Path.GetFileName(p)), UiText.Get("选中的顶层项目同名，请分开传送。"));
            return p;
        }).OrderBy(p=>p,StringComparer.OrdinalIgnoreCase).ToArray();
    }
    static string Hex(byte[] v) { return BitConverter.ToString(v).Replace("-",""); }
    static string Id(string s) {using (var h=SHA256.Create()) return Hex(h.ComputeHash(Utf.GetBytes(s))).Substring(0,24);}
    class Item {
        internal string PathName, Rel;
        internal long Bytes, Time;
    }
    static void Walk(List<Item> list,string p,string rel) {
        StopIfCanceled(); NoLink(p);
        CheckName(Path.GetFileName(p));
        bool dir=Directory.Exists(p);
        var item=new Item{PathName=p,Rel=rel,Bytes=dir ? -1 : new FileInfo(p).Length,Time=File.GetLastWriteTimeUtc(p).Ticks};
        list.Add(item);
        if (dir) foreach (var f in Directory.EnumerateFileSystemEntries(p).OrderBy(x=>x,StringComparer.Ordinal))
            Walk(list,f,rel+"\\"+Path.GetFileName(f));
    }
    static byte[] ReadN(BinaryReader r,int n) {
        var b=r.ReadBytes(n); if(b.Length!=n) throw new EndOfStreamException(UiText.Get("连接中断")); return b;
    }
    static string ReceiveText(BinaryReader r) {
        int size=r.ReadInt32(); Require(size>0 && size<=131072,UiText.Get("传输路径过长或无效")); return Utf.GetString(ReadN(r,size));
    }
    static void SendText(BinaryWriter w,string s) {var b=Utf.GetBytes(s);w.Write(b.Length);w.Write(b);}
    static void DigestPrefix(FileStream file,HashAlgorithm hash,long len) {
        while(len>0) { StopIfCanceled(); int n=file.Read(Buffer,0,(int)Math.Min(len,Buffer.Length)); if(n==0)throw new EndOfStreamException(); hash.TransformBlock(Buffer,0,n,null,0); len-=n; }
    }
    static void Finish(HashAlgorithm h) {h.TransformFinalBlock(new byte[0],0,0);}
    static string SendOne(string job, BinaryReader r,BinaryWriter w,bool fast=false) {
        var window=fast?new SendWindow():null;
        NoLink(job);
        var paths=Sources(File.ReadAllLines(job,Utf));
        var items=new List<Item>();
        ShowStatus(UiText.Get("正在清点文件和空目录…"));
        foreach(var p in paths) Walk(items,Extended(p),Path.GetFileName(p));
        long total=items.Where(i=>i.Bytes>=0).Sum(i=>i.Bytes),done=0;
        var stamp=File.GetLastWriteTimeUtc(job);
        var id=Id(Path.GetFileName(job)+"|"+stamp.Ticks+"|"+string.Join("\n",items.Select(x=>x.Rel+"|"+x.Time+"|"+x.Bytes)));
        string batch=stamp.ToLocalTime().ToString("yyyyMMdd-HHmmss")+"-"+id.Substring(0,12);
        w.Write((byte)1); SendText(w,batch);w.Write(total);w.Write(items.Count);w.Flush();
        byte state=r.ReadByte();
        Require(state==1 || state==2,UiText.Get("接收端没有就绪。"));
        if(state==1) {
            foreach(var it in items) {
                StopIfCanceled();
                SendText(w,it.Rel); w.Write(it.Bytes);w.Write(it.Time);
                if(it.Bytes<0)continue;
                w.Flush();
                long offset=r.ReadInt64();
                Require(offset>=0 && offset<=it.Bytes,UiText.Get("续传位置异常。"));
                using (var file=new FileStream(it.PathName,FileMode.Open,FileAccess.Read,FileShare.Read,131072,FileOptions.SequentialScan))
                using (var h=SHA256.Create()) {
                    Require(file.Length==it.Bytes && File.GetLastWriteTimeUtc(it.PathName).Ticks==it.Time,UiText.Get("源文件发生变化，请重试。\n")+it.Rel);
                    if (offset>0) {ShowStatus(UiText.Get("正在复核已传的 ")+Size(offset)+" …"); DigestPrefix(file,h,offset);}
                    done+=offset;
                    long left=it.Bytes-offset;
                    Progress(done,total,it.Rel);
                    while(left>0) {
                        StopIfCanceled();
                        int n=(int)Math.Min(left,fast?window.NextFrame(r):Buffer.Length);
                        for(int used=0;used<n;){
                            int take=file.Read(Buffer,used,n-used);
                            if(take==0)throw new IOException(UiText.Get("读取源文件中断。"));
                            used+=take;
                        }
                        h.TransformBlock(Buffer,0,n,null,0);
                        if(fast){window.Sent(Now);w.Write(n);}
                        w.Write(Buffer,0,n);
                        if(fast)w.Flush();
                        left-=n;done+=n;BytesOnWire(n);Progress(done,total,it.Rel);
                    }
                    if(fast)window.Drain(r);
                    Finish(h);w.Write(h.Hash);
                }
            }
            w.Flush(); Require(r.ReadByte()==3,UiText.Get("对方没有确认收件。"));
        }
        File.Delete(job);
        return batch;
    }
    static string ReceiveOne(BinaryReader r,BinaryWriter w,bool fast=false) {
        var batch=ReceiveText(r);
        Require(Regex.IsMatch(batch,@"\A[0-9]{8}-[0-9]{6}-[A-F0-9]{12}\z"),UiText.Get("批次名无效。"));
        long total=r.ReadInt64(),done=0;
        int count=r.ReadInt32();
        Require(total>=0 && count>0,UiText.Get("批次信息无效。"));
        UserDirectory(Inbox);
        string dest=Path.Combine(Inbox,batch);
        var temp=Extended(dest+".接收中");
        if (Directory.Exists(dest)) {
            NoLink(dest); w.Write((byte)2);w.Flush();return dest;
        }
        if (!Directory.Exists(temp) && new DriveInfo(Path.GetPathRoot(Inbox)).AvailableFreeSpace - 1048576L < total) throw new InvalidOperationException(UiText.Get("收件箱所在磁盘可用空间不足。需要 ")+Size(total)+"。");
        Directory.CreateDirectory(temp);NoLink(temp);
        var dirs=new List<Item>();
        var validDirs=new HashSet<string>(StringComparer.OrdinalIgnoreCase){temp};
        var seen=new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        w.Write((byte)1);w.Flush();
        for (int i=0;i<count;i++) {
            StopIfCanceled();
            var rel=ReceiveText(r);long len=r.ReadInt64(), ticks=r.ReadInt64();
            foreach(var part in rel.Split('\\')) CheckName(part);
            string p=Path.GetFullPath(Path.Combine(temp,rel));
            Require(validDirs.Contains(Path.GetDirectoryName(p)) && seen.Add(p) && len>=-1 && len<=total-done,UiText.Get("无效或重复的相对路径。"));
            if(len==-1) {
                Directory.CreateDirectory(p);NoLink(p);validDirs.Add(p);
                dirs.Add(new Item{PathName=p,Time=ticks});continue;
            }
            if(File.Exists(p))NoLink(p);
            bool ok;
            using (var file=new FileStream(p,FileMode.OpenOrCreate,FileAccess.ReadWrite,FileShare.None,131072,FileOptions.SequentialScan))
            using (var h=SHA256.Create()) {
                long offset=file.Length;
                Require(offset<=len,UiText.Get("临时文件异常，请移走对应的接收中目录。"));
                if((i%128==0 || len>1048576) && new DriveInfo(Path.GetPathRoot(Inbox)).AvailableFreeSpace - 1048576L < len-offset)throw new InvalidOperationException(UiText.Get("收件箱所在磁盘空间不足，请释放空间后重试。"));
                w.Write(offset);w.Flush();
                if(offset>0){ ShowStatus(UiText.Get("正在复核已收的 ")+Size(offset)+" …"); DigestPrefix(file,h,offset); }
                long left=len-offset; done+=offset;
                int frameLeft=0;
                Progress(done,total,rel);
                while(left>0) {
                    StopIfCanceled();
                    if(fast && frameLeft==0)frameLeft=SendWindow.ReadFrame(r,left);
                    int n=r.Read(Buffer,0,(int)Math.Min(left,fast?frameLeft:Buffer.Length));
                    if(n==0)throw new EndOfStreamException(UiText.Get("连接中断"));
                    file.Write(Buffer,0,n);h.TransformBlock(Buffer,0,n,null,0);
                    left-=n;done+=n;BytesOnWire(n); Progress(done,total,rel);
                    if(fast && (frameLeft-=n)==0){
                        w.Write((byte)(DataPipeStream.RecentInput()?2:1));w.Flush();
                    }
                }
                Finish(h); ok=ReadN(r,32).SequenceEqual(h.Hash);
                if(!ok)file.SetLength(0);
            }
            if(!ok)throw new IOException(UiText.Get("校验未通过，文件将重新传送。\n")+rel);
            File.SetLastWriteTimeUtc(p,new DateTime(ticks,DateTimeKind.Utc));
        }
        Require(done==total,UiText.Get("接收字节数不符。"));
        dirs.Reverse();
        foreach(var d in dirs)Directory.SetLastWriteTimeUtc(d.PathName,new DateTime(d.Time,DateTimeKind.Utc));
        Directory.Move(temp,Extended(dest));
        w.Write((byte)3);w.Flush();
        return dest;
    }
}
