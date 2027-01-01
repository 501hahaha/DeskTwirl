// SPDX-FileCopyrightText: 2026-2027 Windows fork contributors
// SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
// Only CF_HDROP from a local file copy is eligible. Never poll clipboard text.
using System;
using System.Collections.Specialized;
using System.IO;
using System.Linq;
using System.Text;
using System.Threading;
using System.Runtime.InteropServices;
using System.Windows.Forms;
using Microsoft.Win32;

internal static partial class Pair {
    [DllImport("user32.dll")] static extern bool AddClipboardFormatListener(IntPtr h);
    [DllImport("user32.dll")] static extern bool RemoveClipboardFormatListener(IntPtr h);
    [DllImport("user32.dll")] static extern uint GetClipboardSequenceNumber();
    [DllImport("user32.dll")] static extern bool IsClipboardFormatAvailable(uint fmt);
    [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern uint RegisterClipboardFormat(string name);
    const string ClipTag="Deskflow Bridge File List 2";
    const string NativeOwner="Deskflow Ownership";
    const string Preference="Preferred DropEffect";
    const int MaxOffers=512;
    static readonly uint ourFormat=RegisterClipboardFormat(ClipTag);
    static readonly uint deskFormat=RegisterClipboardFormat(NativeOwner);
    static bool DeskflowEmpty(){
        return IsClipboardFormatAvailable(deskFormat)&&!IsClipboardFormatAvailable(15)
            && !IsClipboardFormatAvailable(13)&&!IsClipboardFormatAvailable(1)
            && !IsClipboardFormatAvailable(8)&&!IsClipboardFormatAvailable(17)
            && !IsClipboardFormatAvailable(RegisterClipboardFormat("HTML Format"));
    }
    static bool IsCut(IDataObject data){
        var value=data.GetData(Preference,false) as MemoryStream;
        if(value==null || value.Length<4)return false;
        return (BitConverter.ToInt32(value.ToArray(),0)&3)==2;
    }
    static DataObject FileObject(string[] files,bool cut,string id){
        var obj=new DataObject();var list=new StringCollection();list.AddRange(files);
        obj.SetFileDropList(list);
        obj.SetData(Preference,false,new MemoryStream(BitConverter.GetBytes(cut?2:1)));
        obj.SetData(ClipTag,false,new MemoryStream(Encoding.ASCII.GetBytes(id)));
        obj.SetData(NativeOwner,false,new MemoryStream(new byte[]{1}));
        foreach(var fmt in new[]{"CanIncludeInClipboardHistory","CanUploadToCloudClipboard"})
            obj.SetData(fmt,false,new MemoryStream(new byte[4]));
        return obj;
    }
    static string MapToShare(string full,string share,string root){
        if(String.IsNullOrWhiteSpace(root))return null;
        root=Path.GetFullPath(root).TrimEnd('\\')+"\\";
        return full.StartsWith(root,StringComparison.OrdinalIgnoreCase) && full.Length>root.Length
            ?share+"\\"+full.Substring(root.Length):null;
    }
#if !BRIDGE_CLIPBOARD_TEST
    static string ShareRoot(string name){
        try{
            var data=Registry.GetValue(@"HKEY_LOCAL_MACHINE\SYSTEM\CurrentControlSet\Services\LanmanServer\Shares",name,null) as string[];
            var line=data==null?null:data.FirstOrDefault(p=>p.StartsWith("Path=",StringComparison.OrdinalIgnoreCase));
            return line==null?null:line.Substring(5);
        }catch{return null;}
    }
#endif
    static string SharedPaths(string[] paths){
        if(paths.Length>MaxOffers)return "-";
        var desktop=ShareRoot("Desktop");
        var list=new string[paths.Length];
        for(int i=0;i<paths.Length;i++){
            string p=paths[i],drive=p.Substring(0,1).ToUpperInvariant();
            string rel=MapToShare(p,"Desktop",desktop)??MapToShare(p,drive,ShareRoot(drive));
            if(rel==null)return "-";
            list[i]=rel;
        }
        var raw=Utf.GetBytes(string.Join("\n",list));
        return raw.Length>23000?"-":Convert.ToBase64String(raw);
    }
    static string[] ResolveShares(string token,string host,int count){
        if(token=="-")return null;
        Require(count>0 && count<=MaxOffers && token.Length<=31000,UiText.Get("无效的文件数"));
        var paths=Utf.GetString(Convert.FromBase64String(token)).Split('\n');
        Require(paths.Length==count,UiText.Get("共享文件数不一致"));
        for(int i=0;i<count;i++){
            var items=paths[i].Split('\\');
            Require(items.Length>=2 && (items[0]=="Desktop" || (items[0].Length==1 && items[0][0]>='A' && items[0][0]<='Z')),UiText.Get("非授权共享路径"));
            foreach(var part in items)CheckName(part);
            // The remote half cannot choose a third computer, an admin share or an absolute path.
            paths[i]=@"\\"+host+"\\"+paths[i];
        }
        return paths;
    }
    sealed class ClipOffer {
        internal string id;
        internal bool cut,requested;
        internal string[] paths;
        internal int count;
        internal long when;
        internal uint sequence;
    }
    sealed partial class Agent {
        bool clipboardEnabled,partnerClip;
        ClipOffer sourceClip,receivedClip;
        uint newSequence;
        int readRetries;
        static void WriteFiles(DataObject obj){Clipboard.SetDataObject(obj,true,2,20);}
        internal Action<DataObject> publishFiles=WriteFiles;
        long readAfter,sendAfter,publishAfter,probeDeadline;
        string[] readyPaths;
        bool readyMove;
        bool CanShare { get{return online && clipboardEnabled && partnerClip;} }
        internal void SetClipboardMode(bool enabled){
            ResetClipboard();
            clipboardEnabled=enabled;
            if(online)Send(enabled?"CLIP 2":"CLIP 0");
        }
        internal void ResetClipboard(){
            sourceClip=receivedClip=null;readyPaths=null;
            readAfter=sendAfter=publishAfter=probeDeadline=0;
        }
        internal void ChangedClipboard(){
            if(!CanShare)return;
            if(IsClipboardFormatAvailable(ourFormat))return;
            // A Deskflow switch may publish its empty marker before the file offer arrives.
            if(DeskflowEmpty())return;
            ResetClipboard();
            if(!IsClipboardFormatAvailable(15))return;
            newSequence=GetClipboardSequenceNumber();readRetries=0;readAfter=Now+55;
        }
        void ReadSelection(){
            readAfter=0;
            if(newSequence!=GetClipboardSequenceNumber()||!CanShare||!IsClipboardFormatAvailable(15)
                ||IsClipboardFormatAvailable(ourFormat))return;
            try{
                var data=Clipboard.GetDataObject();
                if(data==null){RetryRead();return;}
                var items=data.GetData(DataFormats.FileDrop,false) as string[];
                if(items==null || items.Length==0 || items.Length>20000)return;
                if(items.Any(p=>p.Length<=3 || p[1]!=':' || p[2]!='\\' || IsUnder(p,Home) || IsUnder(p,Inbox)))return;
                if(GetClipboardSequenceNumber()!=newSequence)return;
                sourceClip=new ClipOffer{id=Guid.NewGuid().ToString("N"),paths=items,sequence=newSequence,count=items.Length,cut=IsCut(data),when=Now};
            }catch(ExternalException){RetryRead();}catch(Exception){sourceClip=null;}
        }
        void RetryRead(){if(++readRetries<8)readAfter=Now+60;}
        // This is called by the primary's own Deskflow switch event. Copying without
        // crossing screens cannot transfer the selection, even when the peer asks.
        internal void ScreenChanged(string line){
            if(FinishHandoff(line))return;
            if(!CanShare)return;
            string transition="switch from \""+Left+"\" to \""+Right+"\"";
            if((Local && line.IndexOf(transition,StringComparison.OrdinalIgnoreCase)>=0) ||
               (Peer && line.EndsWith("leaving screen",StringComparison.OrdinalIgnoreCase)))sendAfter=Now+90;
        }
        void PassSelection(){
            sendAfter=0;var c=sourceClip;
            if(!CanShare||c==null || Now-c.when>300000 || c.requested)return;
            if(flight!=null){sendAfter=Now+180;return;}
            if(c.sequence!=GetClipboardSequenceNumber()&&!DeskflowEmpty())return;
            try{
                c.paths=Sources(c.paths);
                string spec=SharedPaths(c.paths);
                if(c!=sourceClip || (!DeskflowEmpty()&&c.sequence!=GetClipboardSequenceNumber()))return;
                Send("V "+c.id+" "+(c.cut?"M":"C")+" "+c.count+" "+spec);
                c.requested=true;Log("clipboard offer "+c.count+" items");
            }catch(Exception e){Status(UiText.Get("无法交接文件 · ")+e.Message);}
        }
        bool Current(ClipOffer c){
            return CanShare && c!=null && c==receivedClip && (c.sequence==GetClipboardSequenceNumber()||DeskflowEmpty());
        }
        void AskForCopy(ClipOffer c){
            probeDeadline=0;
            if(!Current(c)||c.requested)return;
            c.requested=true;
            Status(UiText.Get("正在准备 ")+c.count+UiText.Get(" 项，完成后可直接粘贴…"));
            Send("GET "+c.id);
        }
        void Prepare(ClipOffer c,string[] paths,bool move){
            if(!Current(c) || paths.Length!=c.count)return;
            probeDeadline=0;readyPaths=paths;readyMove=move;
            publishAfter=Now+40;
        }
        void Publish(){
            publishAfter=0;
            var c=receivedClip;var paths=readyPaths;
            if(!Current(c)||paths==null)return;
            try{
                var data=FileObject(paths,readyMove,c.id);
                if(!Current(c))return;
                publishFiles(data);
                readyPaths=null;receivedClip=null;sourceClip=null;
                string status=readyMove?UiText.Get("可粘贴移动，Windows 将处理剪切"):c.cut?UiText.Get("无法直接移动，已改为复制。原件已保留。"):UiText.Get("文件已就绪，可右键粘贴或按 Ctrl+V");
                if(c.cut&&!readyMove)Notify(UiText.Get("已保留源文件"),status);else Status(status);
                Log("clipboard ready "+paths.Length+(readyMove?" move":" copy"));
            }catch(ExternalException){if(Now-c.when<15000)publishAfter=Now+120;else Status(UiText.Get("剪贴板正忙，请重新复制。"));}
        }
        internal bool ClipboardMessage(string[] a){
            if(a[0]=="CLIP"){
                partnerClip=a.Length==2&&a[1]=="2";peerClipboard=partnerClip;
                if(!partnerClip)ResetClipboard();return true;
            }
            if(!CanShare)return false;
            if(a.Length<2 || !System.Text.RegularExpressions.Regex.IsMatch(a[1],@"\A[0-9a-f]{32}\z"))return false;
            if(a[0]=="V"&&a.Length==5){
                int n; if(!int.TryParse(a[3],out n)||n<1||n>20000||flight!=null)return true;
                string[] paths=ResolveShares(a[4],Local?Right:Left,n);
                ResetClipboard();
                var c=receivedClip=new ClipOffer{id=a[1],sequence=GetClipboardSequenceNumber(),when=Now,count=n,cut=a[2]=="M"};
                if(paths==null)AskForCopy(c);
                else {
                    probeDeadline=Now+1400;
                    Bg(()=>{
                        bool available=paths.All(p=>File.Exists(p)||Directory.Exists(p));
                        Ui(()=>{if(!Current(c)||c.requested)return;if(available)Prepare(c,paths,c.cut);else AskForCopy(c);});
                    });
                }
                return true;
            }
            if(a[0]=="GET"){
                var c=sourceClip;
                if(c!=null&&c.requested&&c.id==a[1]&&Now-c.when<300000&&flight==null &&
                    (c.sequence==GetClipboardSequenceNumber()||DeskflowEmpty())){
                    sourceClip=null;Manual(c.paths,null,c.id);
                }
                return true;
            }
            return false;
        }
        internal void ClipTick(){
            if(!CanShare)return;
            var now=Now;
            if(readAfter!=0 && now>=readAfter)ReadSelection();
            if(sendAfter!=0 && now>=sendAfter && readAfter==0)PassSelection();
            if(probeDeadline!=0 && now>=probeDeadline)AskForCopy(receivedClip);
            if(publishAfter!=0 && now>=publishAfter)Publish();
            if(sourceClip!=null&&now-sourceClip.when>300000)sourceClip=null;
        }
        internal void ReadyFromInbox(Flight f,string path){
            var c=receivedClip;
            if(!Current(c)||c.id!=f.id){Status(UiText.Get("文件已保存到收件箱，保留了较新的剪贴板。"));return;}
            Prepare(c,Directory.GetFileSystemEntries(path),false);
        }
    }
}
