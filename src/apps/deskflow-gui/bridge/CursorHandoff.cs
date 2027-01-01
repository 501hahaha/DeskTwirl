// SPDX-FileCopyrightText: 2026-2027 Windows fork contributors
// SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
using System;
using System.Drawing;
using System.Runtime.InteropServices;
using System.Text.RegularExpressions;
using System.Windows.Forms;

internal static partial class Pair {
    [DllImport("user32.dll")] static extern void mouse_event(uint flags,uint dx,uint dy,uint wheel,UIntPtr extra);
    static int AbsoluteAxis(int p,int origin,int span){
        return (int)Math.Min(65535,Math.Max(0,((p-origin)*65536L+span/2)/Math.Max(1,span)));
    }
    // Movement only. The paired server already handles all mouse buttons.
    static void MoveOnDesk(Rectangle bounds,Point p){
        mouse_event(0xC001,(uint)AbsoluteAxis(p.X,bounds.X,bounds.Width),
            (uint)AbsoluteAxis(p.Y,bounds.Y,bounds.Height),0,UIntPtr.Zero);
    }
    sealed partial class Agent {
        int handoffState;
        long handoffAt;
        Point handoffTarget,anchor;
        bool towardClient;
        static bool MouseFree(){return !ButtonDown&&GetAsyncKeyState(2)>=0&&GetAsyncKeyState(4)>=0;}
        static Point Center(){
            var r=Screen.PrimaryScreen.Bounds;
            return new Point(r.Left+r.Width/2,r.Top+r.Height/2);
        }
        internal void ArmHandoff(){
            // The server must have observed a physical release during this very drag.
            // A network message alone can never cause a cursor move.
            if(!Local||pointer==null||!pointer.travelled||pointer.back||pointer.stopped==0||
                Now-pointer.stopped>320||!MouseFree()||!GetCursorPos(out anchor))return;
            towardClient=flight.send;
            if(towardClient ? !edge.Bounds.Contains(anchor) : !NearCenter(anchor))return;
            handoffAt=Now;handoffState=1;handoffTarget=pos;
        }
        static bool NearCenter(Point p){
            var c=Center();return Math.Abs(p.X-c.X)<6 && Math.Abs(p.Y-c.Y)<6;
        }
        internal void HandoffTick(){
            if(handoffState==0)return;
            Point p;
            if(!online || Now-handoffAt>550 || !MouseFree() || !GetCursorPos(out p)){
                handoffState=0;return;
            }
            var b=edge.screen;
            if(handoffState==1){
                if(Now-handoffAt<18)return;
                if(Math.Abs(p.X-anchor.X)>10 || Math.Abs(p.Y-anchor.Y)>10){handoffState=0;return;}
                handoffState=2;
                if(towardClient){
                    int y=b.Top+(int)(handoffTarget.Y*(long)b.Height/Math.Max(1,otherH));
                    MoveOnDesk(b,new Point(b.Right-1,Math.Min(y,b.Bottom-1)));
                }else{
                    var c=Center();MoveOnDesk(b,new Point(c.X-110,c.Y));
                }
            }
        }
        internal bool FinishHandoff(string line){
            if(handoffState!=2||!Local||Now-handoffAt>550||!MouseFree())return false;
            var target=towardClient?Right:Left;
            if(line.IndexOf(" to \""+target+"\" at ",StringComparison.OrdinalIgnoreCase)<0)return false;
            handoffState=0;
            // Once Deskflow has switched, never push the cursor across the
            // destination in a timer loop. The user may already be moving it.
            Log("cursor crossed after drop");
            return true;
        }
    }
}
