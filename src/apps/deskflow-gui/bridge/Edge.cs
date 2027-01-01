// SPDX-FileCopyrightText: 2026-2027 Windows fork contributors
// SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
using System;
using System.Drawing;
using System.Windows.Forms;
using System.Diagnostics;
using System.Runtime.InteropServices;

internal static partial class Pair {
    static long Now { get {return Stopwatch.GetTimestamp()*1000L/Stopwatch.Frequency;} }
    [DllImport("user32.dll")] static extern short GetAsyncKeyState(int vkey);
    [DllImport("user32.dll")] static extern bool SetCursorPos(int x,int y);
    [DllImport("user32.dll")] static extern bool GetCursorPos(out Point p);
    [DllImport("user32.dll")] static extern bool SetProcessDPIAware();
    [DllImport("user32.dll")] static extern IntPtr SetWindowsHookEx(int n,MouseProc p,IntPtr mod,uint t);
    [DllImport("kernel32.dll")] static extern IntPtr GetModuleHandle(string name);
    [DllImport("user32.dll")] static extern IntPtr CallNextHookEx(IntPtr h,int code,IntPtr wp,IntPtr lp);
    [DllImport("user32.dll")] static extern bool UnhookWindowsHookEx(IntPtr h);
    delegate IntPtr MouseProc(int n,IntPtr w,IntPtr l);
    static bool ButtonDown { get{return GetAsyncKeyState(1)<0;} }
    static bool ClearOfStrip(Rectangle screen,Point cursor,bool onLeft){
        return screen.Contains(cursor) && (onLeft?screen.Right-1-cursor.X:cursor.X-screen.Left)>=72;
    }
    sealed class Edge:Form {
        internal readonly Tip tip=new Tip();
        internal readonly DropCursor ghost=new DropCursor();
        internal Rectangle screen {get;set;}
        protected override bool ShowWithoutActivation {get{return true;}}
        protected override CreateParams CreateParams {get{var cp=base.CreateParams;cp.ExStyle|=0x08000080;return cp;}}
        internal Edge(){
            FormBorderStyle=FormBorderStyle.None;ShowInTaskbar=false;StartPosition=FormStartPosition.Manual;
            TopMost=true;BackColor=Color.FromArgb(10,118,185);DoubleBuffered=true;AllowDrop=true;
            screen=SystemInformation.VirtualScreen;
        }
        protected override void WndProc(ref Message m){
            if(m.Msg==0x00FF && app!=null && !exiting)app.RawMessage(m.LParam);
            base.WndProc(ref m);
            if(m.Msg==0x031D && app!=null && !exiting)app.ChangedClipboard();
        }
        internal void Strip(bool active){
            var b=screen;int w=active&&!Local?100:46;
            if(!Visible || active!=(Opacity>0.10)){
                SetBounds(Local?b.Right-w:b.Left,b.Top,w,b.Height);
                Opacity=active?.18:.012;
                if(!Visible)Show();Invalidate();
            }
        }
        protected override void OnPaint(PaintEventArgs e){
            if(Opacity<0.10)return;
            var s=Local?UiText.Get("→\n复\n制\n到\n右\n屏"):UiText.Get("←\n复\n制\n到\n左\n屏");
            using(var font=new Font("Microsoft YaHei UI",13,FontStyle.Bold))
                TextRenderer.DrawText(e.Graphics,s,font,ClientRectangle,Color.White,TextFormatFlags.HorizontalCenter|TextFormatFlags.VerticalCenter);
        }
        static string[] Files(DragEventArgs e){
            if((e.AllowedEffect&DragDropEffects.Copy)==0 || !e.Data.GetDataPresent(DataFormats.FileDrop,false))return null;
            return e.Data.GetData(DataFormats.FileDrop,false) as string[];
        }
        internal void EnterFiles(DragEventArgs e){
            e.Effect=DragDropEffects.None;
            try {
                var paths=Files(e);
                if(paths!=null && paths.Length!=0 && (e.KeyState&1)!=0 && app.Offer(paths,e.Y))
                    e.Effect=DragDropEffects.Copy;
            } catch(Exception ex){app.Notify(UiText.Get("未能启动拖放"),ex.Message);}
        }
        internal void AcceptFiles(DragEventArgs e){
            e.Effect=DragDropEffects.None;
            try{
                var paths=Files(e);
                if(app.Commit(paths))e.Effect=DragDropEffects.Copy;else if(app.Offering)app.Abandon(true,"source changed");
            }catch(Exception ex){app.Abandon(true);app.Notify(UiText.Get("未能投送"),ex.Message);}
        }
        protected override void OnDragEnter(DragEventArgs e){EnterFiles(e);}
        protected override void OnDragOver(DragEventArgs e){e.Effect=app.Offering?DragDropEffects.Copy:DragDropEffects.None;}
        protected override void OnDragLeave(EventArgs e){if(app.Offering)app.Abandon(true,"source left OLE strip");}
        protected override void OnDragDrop(DragEventArgs e){AcceptFiles(e);}
    }
}
