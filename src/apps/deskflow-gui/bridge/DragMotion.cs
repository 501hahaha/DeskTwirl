// SPDX-FileCopyrightText: 2026-2027 Windows fork contributors
// SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Runtime.InteropServices;
using System.Windows.Forms;

internal static partial class Pair {
    // Subscribe only to relative mouse input during an actual Explorer file drag.
    // No keyboard devices, no global cursor polling after a drag ends.
    [StructLayout(LayoutKind.Sequential)]
    struct RawDevice {
        internal ushort page,usage;
        internal uint flags;
        internal IntPtr target;
    }
    [StructLayout(LayoutKind.Sequential)]
    struct RawPacket {
        internal uint type,size;
        internal IntPtr device,param;
        internal ushort flags,padding;
        internal uint buttons,extraButtons;
        internal int dx,dy;
        internal uint extra;
    }
    [DllImport("user32.dll",SetLastError=true)]
    static extern bool RegisterRawInputDevices([In] RawDevice[] devices,uint count,uint size);
    [DllImport("user32.dll",SetLastError=true)]
    static extern uint GetRegisteredRawInputDevices([Out] RawDevice[] devices,ref uint count,uint size);
    [DllImport("user32.dll",SetLastError=true)]
    static extern uint GetRawInputData(IntPtr input,uint cmd,out RawPacket packet,ref uint size,uint headerSize);
    [DllImport("user32.dll")] static extern uint GetMessageTime();
    [DllImport("user32.dll")] static extern bool GetPhysicalCursorPos(out Point point);
    [DllImport("user32.dll",EntryPoint="SystemParametersInfoW")]
    static extern bool ReadPointerSpeed(uint action,uint unused,out int speed,uint flags);

    sealed class DragMotion:IDisposable {
        internal static readonly uint DeviceSize=(uint)Marshal.SizeOf(typeof(RawDevice));
        internal static readonly uint PacketSize=(uint)Marshal.SizeOf(typeof(RawPacket));
        readonly IntPtr hwnd;
        internal bool subscribed;
        internal DragMotion(IntPtr h){
            hwnd=h;
            // A process can have only one target per HID class. Never replace Qt's
            // registration if it already owns the mouse.
            uint count=0;
            if(GetRegisteredRawInputDevices(null,ref count,DeviceSize)==uint.MaxValue)return;
            if(count!=0){
                var devices=new RawDevice[count];
                if(GetRegisteredRawInputDevices(devices,ref count,DeviceSize)==uint.MaxValue)return;
                foreach(var dev in devices)if(dev.page==1&&(dev.usage==2 || dev.usage==0))return;
            }
            subscribed=RegisterRawInputDevices(new[]{new RawDevice{page=1,usage=2,flags=0x100,target=h}},1,DeviceSize);
        }
        internal void Read(IntPtr handle,Pointer pointer){
            if(!subscribed||pointer==null||pointer.stopped!=0||!online||exiting)return;
            RawPacket p;
            uint size=PacketSize;
            if(GetRawInputData(handle,0x10000003,out p,ref size,(uint)(8+2*IntPtr.Size))!=PacketSize||
                p.type!=0 || (p.flags&1)!=0)return; // ignore absolute warps and injected tablet coordinates
            // Use the input timestamp, not the time this STA finally drained
            // the queue. Release time stays on the same clock as ArmHandoff.
            pointer.Accumulate(p.dx,p.dy,true,GetMessageTime());
            if((p.buttons&2)!=0)pointer.ReleaseAt(Now);
        }
        public void Dispose(){
            if(!subscribed)return;
            subscribed=false;
            uint count=0;
            if(GetRegisteredRawInputDevices(null,ref count,DeviceSize)==uint.MaxValue||count==0)return;
            var devices=new RawDevice[count];
            if(GetRegisteredRawInputDevices(devices,ref count,DeviceSize)==uint.MaxValue)return;
            foreach(var d in devices)if(d.page==1&&d.usage==2&&d.target==hwnd)
                RegisterRawInputDevices(new[]{new RawDevice{page=1,usage=2,flags=1}},1,DeviceSize);
        }
    }

    // The target marker has a transparent hit-test and is offset by one pixel.
    // Destination lookup always probes the uncovered hotspot, not this window.
    sealed class DropCursor:Form{
        protected override bool ShowWithoutActivation {get{return true;}}
        protected override CreateParams CreateParams {get{var p=base.CreateParams;p.ExStyle|=0x080800a0;return p;}}
        bool flipX,flipY,native;
        internal DropCursor(){
            FormBorderStyle=FormBorderStyle.None;ShowInTaskbar=false;StartPosition=FormStartPosition.Manual;
            TopMost=true;DoubleBuffered=true;BackColor=Color.Magenta;TransparencyKey=BackColor;
            AutoScaleMode=AutoScaleMode.None;
        }
        internal void ShowAt(Rectangle screen,Point p,int style){
            bool system=style!=2;
            int w=system?Cursors.Arrow.Size.Width:32,h=system?Cursors.Arrow.Size.Height:36;
            bool right=p.X+w+2>screen.Right,bottom=p.Y+h+2>screen.Bottom;
            bool repaint=flipX!=right||flipY!=bottom||native!=system;
            native=system;
            flipX=right;flipY=bottom;
            SetBounds(right?p.X-w-1:p.X+1,bottom?p.Y-h-1:p.Y+1,w,h);
            if(!Visible)Show();if(repaint)Invalidate();
        }
        protected override void OnPaint(PaintEventArgs e){
            var g=e.Graphics;
            if(native && !flipX && !flipY){
                Cursors.Arrow.Draw(g,ClientRectangle);return;
            }
            if(flipX)g.TranslateTransform(Width-1,0);
            if(flipY)g.TranslateTransform(0,Height-1);
            g.ScaleTransform(flipX?-1:1,flipY?-1:1);
            var arrow=new[]{new Point(1,1),new Point(1,25),new Point(7,19),new Point(12,31),new Point(17,29),new Point(12,17),new Point(22,17)};
            g.FillPolygon(Brushes.White,arrow);using(var edge=new Pen(Color.FromArgb(13,37,66),2))g.DrawPolygon(edge,arrow);
            using(var blue=new SolidBrush(Color.FromArgb(23,104,213)))g.FillEllipse(blue,16,19,15,15);
            using(var plus=new Pen(Color.White,2)){g.DrawLine(plus,19,26,27,26);g.DrawLine(plus,23,22,23,30);}
        }
    }
    // The hook reports Windows pointer pixels, including its speed and
    // acceleration. Raw input supplies the physical direction and event count.
    // Pair the two streams without ever adding their distances together.
    sealed class SystemMotion {
        struct Sample {
            internal int dx,dy;
            internal uint stamp;
            internal Sample(int x,int y,uint time){dx=x;dy=y;stamp=time;}
        }
        readonly Queue<Sample> pixels=new Queue<Sample>(32);
        readonly Queue<Sample> counts=new Queue<Sample>(32);
        internal int matched,fallback,rejected;
        readonly double initial;
        double ratio,carryX,carryY;
        uint last;
        internal SystemMotion(int sensitivity){
            // A fallback estimate only. A measured Windows displacement is
            // passed through exactly, with no acceleration curve or speed cap.
            initial=ratio=Math.Max(1.0,1+(sensitivity-10)*0.25);
        }
        internal void Add(int dx,int dy,bool raw,uint stamp){
            if(raw)counts.Enqueue(new Sample(dx,dy,stamp));
            else{
                if(pixels.Count==128)pixels.Dequeue();
                pixels.Enqueue(new Sample(dx,dy,stamp));
            }
        }
        static int Estimate(int count,double gain,ref double remainder){
            if(count==0)return 0;
            double exact=count*gain+remainder;
            int value=(int)Math.Round(exact,MidpointRounding.AwayFromZero);
            remainder=exact-value;
            return value;
        }
        bool PairPixels(Sample raw,out Sample win){
            win=default(Sample);
            while(pixels.Count>0){
                var next=pixels.Peek();
                int dt=unchecked((int)(next.stamp-raw.stamp));
                if(dt>3)break;
                pixels.Dequeue();
                if(dt < -3)continue;
                // A warp or a stale reference must never add motion on an
                // idle axis. Allow legitimate subpixel rounding to zero.
                int x=raw.dx==0?0:next.dx,y=raw.dy==0?0:next.dy;
                if((x|y)==0 || x*raw.dx<0 || y*raw.dy<0 ||
                   Math.Abs(x)>12*Math.Abs(raw.dx)+3 || Math.Abs(y)>12*Math.Abs(raw.dy)+3){
                    rejected++;return false;
                }
                win=new Sample(x,y,next.stamp);
                return true;
            }
            return false;
        }
        internal void Take(out int x,out int y){
            x=y=0;
            while(counts.Count>0){
                var raw=counts.Dequeue();
                if(unchecked(raw.stamp-last)>60){ratio=initial;carryX=carryY=0;}
                last=raw.stamp;
                Sample win;
                if(PairPixels(raw,out win)){
                    x+=win.dx;y+=win.dy;matched++;
                    carryX=carryY=0;
                    // Learn the current Windows response only to bridge
                    // isolated missing pixel reports, never for native moves.
                    double measured=Math.Sqrt((double)(win.dx*win.dx+win.dy*win.dy)/(raw.dx*raw.dx+raw.dy*raw.dy));
                    ratio+=0.35*(Math.Max(1,Math.Min(6,measured))-ratio);
                }else{
                    fallback++;
                    x+=Estimate(raw.dx,ratio,ref carryX);
                    y+=Estimate(raw.dy,ratio,ref carryY);
                }
            }
        }
    }

    sealed partial class Pointer:IDisposable {
        readonly MouseProc proc;
        IntPtr handle;
        internal int x,y,width,height;
        internal bool changed,back,travelled;
        internal long stopped,engaged;
        internal DragMotion raw;
        readonly bool rightward;
        int hookX,hookY,retreat,retreatFrames;
        int hookMoves,rawMoves,hookFrames,rawFrames;
        long firstHook,retreatStart,lastRetreat;
        bool entered,disposed;
        enum Source { Waiting, Raw, Hook }
        Source source;
        internal readonly SystemMotion motion;
        internal Pointer(int w,int h,int relativeY,bool fromLeft,int sensitivity=0){
            rightward=fromLeft;width=w;height=h;x=fromLeft?0:w-1;
            if(sensitivity==0 && !ReadPointerSpeed(0x0070,0,out sensitivity,0))sensitivity=10;
            motion=new SystemMotion(sensitivity);
            y=Math.Max(0,Math.Min(h-1,(int)((long)relativeY*h/10000)));changed=true;proc=Movement;
        }
        internal void Start(){
            if(disposed||!Local||!app.DragLive||engaged!=0)return;
            if(rightward){
                var b=app.edge.screen;Point p;
                if(!GetCursorPos(out p)||!app.edge.Bounds.Contains(p)||!ButtonDown)return;
                // Keep Explorer's drag over the real drop target. No repeated warping.
                SetCursorPos(b.Right-22,p.Y);
            }
            engaged=Now;
            raw=new DragMotion(app.edge.Handle);
            if(!raw.subscribed)source=Source.Hook;
            handle=SetWindowsHookEx(14,proc,GetModuleHandle(null),0);
            Log("drag tracking dir="+(rightward?"out":"in")+" hook="+(handle!=IntPtr.Zero)+" raw="+(raw!=null&&raw.subscribed));
        }
        internal void ReleaseAt(long now){if(stopped==0)stopped=now;}
        internal void Accumulate(int dx,int dy,bool fromRaw,long now,uint? packetTime=null){
            if(disposed || stopped!=0 || back || (dx==0&&dy==0))return;
            if(dx < -4096 || dx > 4096 || dy < -4096 || dy > 4096)return;
            if(fromRaw){
                rawMoves++;
                if(source==Source.Hook)return;
                source=Source.Raw;
            }else{
                hookMoves++;
                if(source!=Source.Raw){
                    if(firstHook==0)firstHook=now;
                    hookX+=dx;hookY+=dy;
                }
            }
            if(source!=Source.Hook)motion.Add(dx,dy,fromRaw,packetTime??unchecked((uint)now));
        }
        internal void Drain(long now){
            // Only fall back to hook-only input when the device produces no
            // relative packets. Once paired, orphan hook events cannot move us.
            if(source==Source.Waiting){
                if(firstHook==0 || (stopped==0 && now-firstHook<45))return;
                source=Source.Hook;
            }
            bool physical=source==Source.Raw;
            int dx=hookX,dy=hookY;
            if(physical)motion.Take(out dx,out dy);
            hookX=hookY=0;
            if((dx|dy)==0 || disposed || back)return;
            if(physical)rawFrames++;else hookFrames++;
            MoveBy(dx,dy,now);
        }
        internal void MoveBy(int dx,int dy,long now){
            int nx=x+dx;
            int overflow=rightward?-nx:nx-width+1;
            // Only a sustained outward push through the entry edge can return
            // control. A warp, a vertical twitch or one fast overshoot cannot.
            if(dx!=0 && (overflow<=0 || now-lastRetreat>110)){
                retreat=retreatFrames=0;
            }
            if(overflow>0 && now-engaged>=(entered?100:200)){
                if(retreatFrames++==0)retreatStart=now;
                lastRetreat=now;
                retreat+=Math.Min(overflow,40);
                if(retreat>=64 && retreatFrames>=3 && now-retreatStart>=40){back=true;return;}
            }
            int oldX=x,oldY=y;
            x=Math.Max(0,Math.Min(width-1,nx));y=Math.Max(0,Math.Min(height-1,y+dy));
            int distance=rightward?x:width-1-x;
            if(distance>=24)entered=true;
            if(distance>=8||oldY!=y)travelled=true;
            changed|=oldX!=x||oldY!=y;
        }
        IntPtr Movement(int n,IntPtr w,IntPtr l){
            if(n>=0 && handle!=IntPtr.Zero && stopped==0 && !disposed){
                int msg=w.ToInt32();
                if(msg==0x202)ReleaseAt(Now);
                else if(msg==0x200 && online && !exiting && !back){
                    // Deskflow recenters the hidden cursor asynchronously. A fixed
                    // reference would add that offset again on every subsequent event.
                    if((Marshal.ReadInt32(l,12)&1)!=0)return CallNextHookEx(handle,n,w,l);
                    Point p;
                    if(GetPhysicalCursorPos(out p)){
                        int dx=Marshal.ReadInt32(l)-p.X,dy=Marshal.ReadInt32(l,4)-p.Y;
                        uint stamp=unchecked((uint)Marshal.ReadInt32(l,16));
                        if(dx>-900&&dx<900&&dy>-900&&dy<900)Accumulate(dx,dy,false,Now,stamp);
                    }
                    // Even a zero delta must not leak to Deskflow while Explorer
                    // still owns the drag on the source computer.
                    return new IntPtr(1);
                }
            }
            return CallNextHookEx(handle,n,w,l);
        }
        public void Dispose(){
            if(disposed)return;disposed=true;
            if(handle!=IntPtr.Zero){UnhookWindowsHookEx(handle);handle=IntPtr.Zero;}
            if(raw==null)return;
            raw.Dispose();raw=null;
            Log("drag tracking end dir="+(rightward?"out":"in")+" hookMoves="+hookMoves+" rawMoves="+rawMoves+
              " frames="+hookFrames+"/"+rawFrames+" source="+source+" pixels="+motion.matched+" fallback="+motion.fallback+
              " rejected="+motion.rejected+" entered="+entered+
              " travelled="+travelled+" released="+(stopped!=0)+" returned="+back);
        }
    }
}
