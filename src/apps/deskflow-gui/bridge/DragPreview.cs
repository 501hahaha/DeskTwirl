// SPDX-FileCopyrightText: 2026-2027 Windows fork contributors
// SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
using System;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.Drawing.Text;
using System.IO;
using System.Runtime.InteropServices;
using System.Windows.Forms;

internal static partial class Pair {
    // A transparent, non-activating drag image. Explorer keeps its real OLE
    // drag on the source. No remote file is opened to obtain an icon.
    sealed class Tip:Form {
        [StructLayout(LayoutKind.Sequential,CharSet=CharSet.Unicode)]
        struct ShellInfo {
            public IntPtr icon;
            public int index;
            public uint attributes;
            [MarshalAs(UnmanagedType.ByValTStr,SizeConst=260)] public string display;
            [MarshalAs(UnmanagedType.ByValTStr,SizeConst=80)] public string type;
        }
        [DllImport("shell32.dll",CharSet=CharSet.Unicode)]
        static extern IntPtr SHGetFileInfo(string path,uint attr,out ShellInfo info,uint size,uint flags);
        [DllImport("user32.dll")] static extern bool DestroyIcon(IntPtr h);
        [DllImport("user32.dll")] static extern IntPtr MonitorFromPoint(Point p,uint flags);
        [DllImport("shcore.dll")] static extern int GetDpiForMonitor(IntPtr monitor,int type,out uint x,out uint y);
        [DllImport("gdi32.dll")] static extern IntPtr CreateCompatibleDC(IntPtr dc);
        [DllImport("gdi32.dll")] static extern IntPtr SelectObject(IntPtr dc,IntPtr obj);
        [DllImport("gdi32.dll")] static extern bool DeleteObject(IntPtr obj);
        [DllImport("gdi32.dll")] static extern bool DeleteDC(IntPtr dc);
        [DllImport("user32.dll",SetLastError=true)]
        static extern bool UpdateLayeredWindow(IntPtr hwnd,IntPtr dest,ref Point pos,ref Size size,IntPtr src,
            ref Point origin,uint key,ref uint blend,uint flags);
        protected override bool ShowWithoutActivation {get{return true;}}
        protected override CreateParams CreateParams {get{var cp=base.CreateParams;cp.ExStyle|=0x080800A0;return cp;}}
        string lastKey,iconKey;
        Rectangle monitor;
        Bitmap icon;
        float scale=1;
        internal Tip(){
            FormBorderStyle=FormBorderStyle.None;ShowInTaskbar=false;StartPosition=FormStartPosition.Manual;
            AutoScaleMode=AutoScaleMode.None;TopMost=true;
        }
        protected override void Dispose(bool disposing){
            if(disposing && icon!=null){icon.Dispose();icon=null;}
            base.Dispose(disposing);
        }
        Bitmap FileIcon(string file,bool folder){
            var ext=Path.GetExtension(file);
            if(ext.Length>20)ext="";
            var key=folder?"folder":"file"+ext;
            if(icon!=null && iconKey==key)return icon;
            ShellInfo info;
            // SHGFI_USEFILEATTRIBUTES | SHGFI_ICON, large system icon.
            SHGetFileInfo(folder?"folder":"item"+ext,folder?16u:128u,out info,(uint)Marshal.SizeOf(typeof(ShellInfo)),0x110);
            if(icon!=null)icon.Dispose();
            icon=null;iconKey=key;
            if(info.icon!=IntPtr.Zero){
                try{using(var item=Icon.FromHandle(info.icon))icon=item.ToBitmap();}
                finally{DestroyIcon(info.icon);}
            }
            if(icon==null)icon=SystemIcons.Application.ToBitmap();
            return icon;
        }
        static void Round(Graphics g,Color color,float x,float y,float w,float h,float r){
            using(var path=new GraphicsPath())
            using(var brush=new SolidBrush(color)){
                float d=2*r;
                path.AddArc(x,y,d,d,180,90);path.AddArc(x+w-d,y,d,d,270,90);
                path.AddArc(x+w-d,y+h-d,d,d,0,90);path.AddArc(x,y+h-d,d,d,90,90);
                path.CloseFigure();g.FillPath(brush,path);
            }
        }
        internal Bitmap Render(string name,string target,string file,bool folder,int count,int style,float dpi){
            bool classic=style==2,full=style==0;
            string cue=UiText.Get("复制到 ")+target;
            string caption=classic?"＋ "+name+"   →   "+target:full?name:cue+(count>1?"  ·  "+count+UiText.Get(" 项"):"");
            using(var title=new Font("Microsoft YaHei UI",classic?14:13,classic?FontStyle.Bold:FontStyle.Regular,GraphicsUnit.Pixel))
            using(var small=new Font("Microsoft YaHei UI",12,FontStyle.Regular,GraphicsUnit.Pixel))
            using(var format=new StringFormat{LineAlignment=StringAlignment.Center,Trimming=StringTrimming.EllipsisCharacter,FormatFlags=StringFormatFlags.NoWrap}){
                int label=TextRenderer.MeasureText(caption,title).Width;
                if(full)label=Math.Max(label,TextRenderer.MeasureText(cue,small).Width+16);
                int pad=full?62:classic?16:31;
                int w=Math.Max(full?180:120,Math.Min(classic?440:312,label+pad+14)),h=full?60:classic?42:34;
                var bmp=new Bitmap((int)Math.Ceiling((w+8)*dpi),(int)Math.Ceiling((h+9)*dpi),PixelFormat.Format32bppPArgb);
                using(var g=Graphics.FromImage(bmp))
                using(var ink=new SolidBrush(Color.FromArgb(25,39,58)))
                using(var accent=new SolidBrush(Color.FromArgb(0,92,178))){
                    g.ScaleTransform(dpi,dpi);g.TranslateTransform(4,3);
                    g.SmoothingMode=SmoothingMode.AntiAlias;g.TextRenderingHint=TextRenderingHint.AntiAliasGridFit;
                    g.InterpolationMode=InterpolationMode.HighQualityBicubic;
                    for(int i=3;i>=1;i--)Round(g,Color.FromArgb(12,15,32,58),-i,1-i,w+i*2,h+i*2,7+i);
                    Round(g,classic?Color.FromArgb(246,13,47,73):Color.FromArgb(242,251,252,254),0,0,w,h,7);
                    if(classic)Round(g,Color.Turquoise,4,7,3,h-14,1);
                    if(full){
                        g.DrawImage(FileIcon(file,folder),new Rectangle(8,9,42,42));
                        if(count>1){
                            string badge=count>99?"99+":count.ToString();
                            int bw=badge.Length>2?28:22;
                            Round(g,Color.White,55-bw,35,bw+2,20,10);
                            Round(g,accent.Color,56-bw,36,bw,18,9);
                            using(var center=new StringFormat{Alignment=StringAlignment.Center,LineAlignment=StringAlignment.Center})
                                g.DrawString(badge,small,Brushes.White,new RectangleF(56-bw,35,bw,19),center);
                        }
                    }
                    g.DrawString(caption,title,classic?Brushes.White:full?ink:accent,
                        new RectangleF(pad,full?7:0,w-pad-9,full?22:h),format);
                    if(!classic){
                        float x=full?pad:11,y=full?40:17;
                        using(var pen=new Pen(accent,1.6f)){
                            g.DrawLine(pen,x,y,x+11,y);
                            g.DrawLines(pen,new[]{new PointF(x+6,y-5),new PointF(x+11,y),new PointF(x+6,y+5)});
                        }
                        if(full)g.DrawString(cue,small,accent,new RectangleF(pad+17,29,w-pad-24,21),format);
                    }
                }
                return bmp;
            }
        }
        static Point LocationFor(Rectangle screen,Point p,Size size,int gap){
            int x=p.X+gap+size.Width<=screen.Width?p.X+gap:p.X-gap-size.Width;
            int y=p.Y+gap+size.Height<=screen.Height?p.Y+gap:p.Y-gap-size.Height;
            return new Point(screen.X+Math.Max(0,x),screen.Y+Math.Max(0,y));
        }
        internal void Display(Rectangle screen,Point p,string name,string target,string file,bool folder,int count,int style){
            if(monitor!=screen){
                monitor=screen;lastKey=null;
                uint x,y;
                scale=GetDpiForMonitor(MonitorFromPoint(screen.Location,2),0,out x,out y)==0?Math.Max(1,Math.Min(3,x/96f)):1;
            }
            var key=style+"\n"+name+"\n"+target+"\n"+count;
            int gap=(int)(18*scale);
            if(key!=lastKey||!Visible){
                using(var bmp=Render(name,target,file,folder,count,style,scale)){
                    var point=LocationFor(screen,p,bmp.Size,gap);
                    var size=bmp.Size;var origin=Point.Empty;
                    var dc=CreateCompatibleDC(IntPtr.Zero);
                    var image=bmp.GetHbitmap(Color.FromArgb(0));
                    var old=SelectObject(dc,image);
                    try{
                        uint blend=0x01ff0000; // AC_SRC_ALPHA, per-pixel opacity
                        if(!UpdateLayeredWindow(Handle,IntPtr.Zero,ref point,ref size,dc,ref origin,0,ref blend,2)){
                            Hide();return;
                        }
                    }finally{SelectObject(dc,old);DeleteObject(image);DeleteDC(dc);}
                    lastKey=key;
                    if(!Visible)Show();
                }
            }else Location=LocationFor(screen,p,Size,gap);
        }
    }
}
