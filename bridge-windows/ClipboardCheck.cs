// SPDX-FileCopyrightText: 2026-2027 Windows fork contributors
// SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
// Test the actual CF_HDROP, COPY/MOVE preference and resend protection without changing
// the interactive clipboard. Uses the same COM interface that Explorer consumes.
using System;
using System.IO;
using System.Linq;
using System.Text;
using System.Runtime.InteropServices;
using System.Runtime.InteropServices.ComTypes;
using System.Windows.Forms;

internal static partial class Pair {
    // No LAN or registry shares are needed by this in-memory test.
    static readonly Profile profile = new Profile {Server=Environment.MachineName, Client="TEST-PEER"};
    static string ShareRoot(string name) {
        return name=="Desktop" ? DesktopFolder : null;
    }
    [DllImport("shell32.dll",CharSet=CharSet.Unicode)]static extern uint DragQueryFile(IntPtr handle,uint index,StringBuilder name,uint length);
    [DllImport("ole32.dll")]static extern void ReleaseStgMedium(ref STGMEDIUM d);
    [DllImport("kernel32.dll")]static extern IntPtr GlobalLock(IntPtr h);
    [DllImport("kernel32.dll")]static extern bool GlobalUnlock(IntPtr h);
    static STGMEDIUM GetNative(DataObject obj,int format){
        var f=new FORMATETC{cfFormat=unchecked((short)format),dwAspect=DVASPECT.DVASPECT_CONTENT,lindex=-1,tymed=TYMED.TYMED_HGLOBAL};
        STGMEDIUM medium;
        ((System.Runtime.InteropServices.ComTypes.IDataObject)obj).GetData(ref f,out medium);
        return medium;
    }
    sealed partial class Agent {
        public void TestHandoff(){
            var sample=Path.Combine(AppDomain.CurrentDomain.BaseDirectory,"ClipboardCheck.exe.config");
            var c=new ClipOffer{paths=new[]{sample},count=1,cut=true,sequence=GetClipboardSequenceNumber(),id=Guid.NewGuid().ToString("N"),when=Now};
            outgoing=new System.Collections.Concurrent.BlockingCollection<string>(16);
            online=true;clipboardEnabled=true;partnerClip=true;
            sourceClip=c;
            try{
                ScreenChanged("switch from unrelated device");
                Require(sendAfter==0&&outgoing.Count==0,"Not a switch");
                ClipboardMessage(new[]{"GET",c.id});
                Require(!c.requested && flight==null && outgoing.Count==0,"No unsolicited remote requests");
                ScreenChanged("switch from \""+Left+"\" to \""+Right+"\" at 0,113");
                Require(sendAfter>0,"Handoff missing");
                PassSelection();PassSelection();
                Require(outgoing.Count==1,"Duplicate clipboard offer");
                string msg=outgoing.Take();
                Require(msg=="V "+c.id+" M 1 -","Invalid cut fallback");
                Require(ClipboardMessage(msg.Split(' ')),"Offer rejected");
                Require(outgoing.Take()=="GET "+c.id,"File not requested");
                var d=receivedClip;
                DataObject result=null;publishFiles=obj=>result=obj;
                Prepare(d,c.paths,false);
                Publish();
                Require(result!=null&&!IsCut(result)&&result.GetFileDropList()[0]==sample,"Staged cut cannot delete the original");
                result=null;
                receivedClip=new ClipOffer{id=Guid.NewGuid().ToString("N"),count=1,sequence=GetClipboardSequenceNumber()};
                Prepare(receivedClip,c.paths,false);
                ResetClipboard();
                Publish();Require(result==null,"Cancelled clipboard publish");
                SetClipboardMode(false);
                ScreenChanged("switch from \""+Left+"\" to \""+Right+"\" at 0,113");
                Require(sendAfter==0,"Opt-out ignored");
                Console.WriteLine("Switch gating, no unsolicited send, copy fallback, cancellation and opt-out: PASS");
            } finally {online=false;outgoing.Dispose();outgoing=null;edge.tip.Dispose();edge.Dispose();}
        }
    }
    public static class ClipChecks {
        [STAThread]
        public static int Main(){
            try {
                var before=GetClipboardSequenceNumber();
                new Agent().TestHandoff();
                string path=Path.Combine(DesktopFolder,"中文 [1] & test.txt");
                var token=SharedPaths(new[]{path,Path.Combine(DesktopFolder,"子目录")});
                var files=ResolveShares(token,"TestPeer",2);
                Require(files[0]==@"\\TestPeer\Desktop\中文 [1] & test.txt","Wrong mapping");
                Require(ResolveShares("-","TestPeer",25)==null,"Local fallback");
                Require(MapToShare(@"D:\Desktop-suffix\file","Desktop",@"D:\Desktop")==null,"Share escape");
                foreach(string invalid in new[]{@"\\other\Desktop\x",@"Desktop\..\x",@"C$\x",@"D\C:\x",@"D\file:stream",@"D\file/child",@"D\con",@"D\",@"D\a\..\b"}){
                    bool refused=false;
                    try{ResolveShares(Convert.ToBase64String(Utf.GetBytes(invalid)),"TestPeer",1);}
                    catch(InvalidDataException){refused=true;}
                    Require(refused,"Untrusted path accepted");
                }
                foreach(bool move in new[]{false,true}){
                    var obj=FileObject(files,move,"test");
                    Require(IsCut(obj)==move,"Missing cut flag");
                    Require(obj.GetDataPresent(ClipTag)&&obj.GetDataPresent(NativeOwner),"Missing owner tags");
                    var h=GetNative(obj,15);
                    try {
                        Require(DragQueryFile(h.unionmember,0xffffffff,null,0)==2,"Native file count");
                        for(uint i=0;i<files.Length;i++){
                            var name=new StringBuilder(4096);
                            DragQueryFile(h.unionmember,i,name,4096);
                            Require(name.ToString()==files[i],"Native path mismatch");
                        }
                    }finally{ReleaseStgMedium(ref h);}
                    h=GetNative(obj,(int)RegisterClipboardFormat(Preference));
                    try{var p=GlobalLock(h.unionmember);try{Require(Marshal.ReadInt32(p)==(move?2:1),"Invalid drop effect");}finally{GlobalUnlock(h.unionmember);}}
                    finally{ReleaseStgMedium(ref h);}
                }
                Require(before==GetClipboardSequenceNumber(),"Clipboard changed during test");
                Console.WriteLine("CF_HDROP UTF-16 x2, preferred COPY/MOVE, tags, fallback, 9 invalid UNCs: PASS. Clipboard not changed.");
                return 0;
            }catch(Exception e){Console.Error.WriteLine(e);return 1;}
        }
    }
}
