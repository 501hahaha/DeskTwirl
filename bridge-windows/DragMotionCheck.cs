// SPDX-FileCopyrightText: 2026-2027 Windows fork contributors
// SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
// Exercise the paired drag state with synthetic deltas, without moving a cursor,
// intercepting buttons, or altering existing desktop items.
using System;
using System.Drawing;
using System.Windows.Forms;
using System.Runtime.InteropServices;
internal static partial class Pair {
    public static class DragCheck {
        // Feed the same physical counts with three different Windows
        // displacements. Changing the desktop or the timer cannot rescale them.
        static void CheckResponse(bool forward){
            int sign=forward?1:-1;
            foreach(int width in new[]{3840,5120}){
                foreach(int step in new[]{3,8,36}){
                    using(var p=new Pointer(width,1080,5000,forward,12)){
                        int start=p.x;
                        for(int i=0;i<64;i++){
                            int t=1000+i*8;
                            if(i%2==0)p.Accumulate(sign*step,0,false,t);
                            p.Accumulate(sign*8,0,true,t);
                            if(i%2==1)p.Accumulate(sign*step,0,false,t+1);
                            if(forward || i%8==7)p.Drain(t+2);
                        }
                        int end=p.x;
                        Require(end==start+sign*step*64 && p.y==540 && p.motion.matched==64 && p.motion.fallback==0,
                            "not following Windows pixels");
                        for(int i=0;i<100;i++){p.Accumulate(sign*30,0,false,2000+i);p.Drain(2001+i);}
                        Require(p.x==end && p.y==540 && !p.back,"orphan hook replay");
                        Console.WriteLine("width={0} direction={1} Windows={2} preview={3}",width,sign,step*64,Math.Abs(end-start));
                    }
                }
            }
            using(var p=new Pointer(3840,1080,5000,forward,12)){
                int initial=p.x;
                // Stale, wrong direction, impossible jump, then a genuine pair
                // across a 32-bit message timestamp wrap.
                p.Accumulate(sign*100,0,false,100);
                p.Accumulate(sign*10,0,true,120);p.Drain(120);
                p.Accumulate(-sign*30,0,false,130);
                p.Accumulate(sign*10,0,true,130);p.Drain(130);
                p.Accumulate(sign*600,0,false,140);
                p.Accumulate(sign*10,0,true,140);p.Drain(140);
                Require(p.x==initial+sign*45 && p.motion.fallback==3 && p.motion.rejected==2,"bad native sample");
                p.Accumulate(sign*27,6,false,uint.MaxValue);
                p.Accumulate(sign*8,2,true,1);p.Drain(201);
                Require(p.x==initial+sign*72 && p.y==546,"timestamp rollover");
                p.Accumulate(-sign,0,false,4);p.Accumulate(-sign,0,true,4);
                p.Drain(210);
                Require(p.x==initial+sign*71 && p.y==546,"reversal");
                p.Accumulate(sign*30,0,false,31);p.Accumulate(sign*10,0,true,31);
                p.ReleaseAt(220);p.Drain(222);
                Require(p.x==initial+sign*101 && p.motion.matched==3,"release must flush exact final point");
            }
        }
        [STAThread] public static int Main(){
            try{
                using(var p=new Pointer(5120,2160,5000,false,10)){
                    Require(p.x==5119 && p.y==1080,"reverse origin");
                    p.Accumulate(-120,-34,true,1000);p.Drain(1005);
                    Require(p.x==4999 && p.y==1046 && p.travelled,"frozen cursor raw path");
                    p.Accumulate(-90,11,false,1010);p.Accumulate(-90,11,true,1010);p.Drain(1018);
                    int after=p.x;
                    Require(after==4909 && p.y==1057,"mixed stream counted twice");
                    p.Accumulate(-90,11,false,1022);p.Drain(1030);
                    Require(p.x==after,"late duplicate from hook");
                    p.Accumulate(-250,68,true,1100);p.Drain(1106);
                    Require(p.x==after-250,"hook stalled");
                    for(int i=0;i<50;i++){p.Accumulate(-125,0,true,1200+i*20);p.Drain(1201+i*20);}
                    Require(p.x==0 && !p.back,"lost at far edge");
                    int lastY=p.y;
                    p.Accumulate(70,500,true,2300);p.ReleaseAt(2301);p.Drain(2302);
                    Require(p.x==70 && p.y==lastY+500,"final motion");
                    p.Accumulate(-40,40,true,2400);p.Drain(2403);
                    Require(p.x==70 && p.y==lastY+500,"movement after mouse up");
                }
                using(var p=new Pointer(5120,2160,0,false)){
                    p.MoveBy(-120,40,1000);p.MoveBy(120,0,1012);
                    for(int i=0;i<7;i++)p.MoveBy(8,0,1050+i*20);
                    Require(!p.back,"minor reverse motion");
                    p.MoveBy(8,0,1220);Require(p.back,"intentional return");
                }
                using(var p=new Pointer(3840,1080,5000,true)){
                    p.Accumulate(220,18,false,100);p.Drain(102);
                    Require(p.x==0,"hook did not wait for matching raw packet");
                    p.Drain(150);
                    Require(p.x==220&&p.y==558&&!p.back&&p.travelled,"forward direction");
                    p.Accumulate(220,18,true,151);p.Drain(160);
                    Require(p.x==220,"late raw replay");
                }
                foreach(bool forward in new[]{false,true}){
                    CheckResponse(forward);
                    int sign=forward?1:-1;
                    using(var p=new Pointer(5120,2160,5000,forward,10)){
                        p.engaged=1000;
                        int start=p.x;
                        p.Accumulate(220*sign,12,false,1005);p.Drain(1007);
                        p.Accumulate(225*sign,12,true,1012);p.Drain(1017);
                        Require(p.x==start+225*sign,"stream selection");
                        for(int i=0;i<220;i++){
                            // Repeated bias from a stale cursor center, vertical physical input.
                            p.Accumulate(180*sign,1,false,1020+i*12);
                            p.Accumulate(0,1,true,1020+i*12);p.Drain(1022+i*12);
                        }
                        Require(p.x==start+225*sign && p.y==1312,"drift under vertical motion");
                        p.Accumulate(1500*sign,0,true,4000);p.Drain(4005);
                        for(int i=0;i<250;i++){p.Accumulate(82*sign,0,false,4010+i);p.Drain(4010+i);}
                        Require(p.x==start+1725*sign,"fast move followed by idle drift");
                        p.Accumulate(-2200*sign,0,true,4300);p.Drain(4305);
                        Require(p.x==start&&!p.back,"single fast overshoot");
                        p.Accumulate(150*sign,0,true,4310);p.Drain(4315);
                        Require(p.x==start+sign*150&&!p.back,"failed to recover from edge");
                    }
                    using(var p=new Pointer(5120,2160,5000,forward)){
                        int start=p.x;p.engaged=1000;
                        for(int i=0;i<7;i++)p.MoveBy(-90*sign,1,1005+i*12);
                        Require(!p.back&&p.x==start,"false return within first 90 ms");
                        p.MoveBy(70*sign,0,1100);
                        p.MoveBy(-135*sign,0,1250);
                        p.MoveBy(-25*sign,0,1280);
                        Require(!p.back,"accidental exit");
                        p.MoveBy(-25*sign,0,1310);
                        Require(p.back,"deliberate return");
                    }
                }
                var desktop=new Rectangle(-1920,0,3840,1080);
                Require(!ClearOfStrip(desktop,new Point(-1910,80),false)&&ClearOfStrip(desktop,new Point(-1800,80),false),"negative desktop rearm");
                Require(!ClearOfStrip(desktop,new Point(1918,80),true)&&ClearOfStrip(desktop,new Point(1700,80),true),"right edge rearm");
                Require(DragOptions.Parse("2,125").ToString()=="2,100" && DragOptions.Parse("3,-1").ToString()=="0,100" &&
                        DragOptions.Parse("1").style==1,"legacy speed ignored, style retained");
                string move="M "+new string('a',32)+" ";
                var batch=new MoveBatch{line=move+"23 25 1"};
                for(int i=0;i<500;i++)Require(batch.Replace(move+i+" 40 1"),"dropped latest position");
                Require(batch.line==move+"499 40 1" && !batch.Replace("F "+new string('a',32)) &&
                    !batch.Replace("M "+new string('b',32)+" 50 50 1"),"message boundaries");
                using(var tip=new Tip()){
                    for(int style=0;style<3;style++){
                        using(var bmp=tip.Render("测试资料 等 3 项","桌面","测试资料",true,3,style,2)){
                            Require(bmp.Width>200 && bmp.GetPixel(0,0).A==0,"drag preview alpha");
                            bmp.Save("drag-check-"+style+".png",System.Drawing.Imaging.ImageFormat.Png);
                        }
                        var off=new Rectangle(-28000,-28000,1920,1080);
                        tip.Display(off,new Point(100,100),"报告.txt","桌面","报告.txt",false,1,style);
                        Require(tip.Visible && tip.Width>100 && tip.Left<0,"layered drag window");
                        tip.Hide();
                    }
                }
                Require(DragMotion.PacketSize==48,"Win64 packet size");
                using(var e=new Edge()){
                    uint before=0,after=0;
                    GetRegisteredRawInputDevices(null,ref before,DragMotion.DeviceSize);
                    using(var r=new DragMotion(e.Handle))Console.WriteLine("mouse raw registration: "+r.subscribed);
                    GetRegisteredRawInputDevices(null,ref after,DragMotion.DeviceSize);
                    Require(before==after,"registration leak");e.tip.Dispose();e.ghost.Dispose();
                }
                int code=BridgeDesktopPoint("",0,0);
                Console.WriteLine("Explorer view check: "+code+" (2 = manual, 0 = automatic)");
                Require(code==0||code==2,"desktop COM unavailable");
                Console.WriteLine("PASS: both directions, fast overshoot, drift, fallback, release, return, rearm, speed, queue, three previews, cleanup");
                return 0;
            }catch(Exception e){Console.WriteLine(e.Message);return 1;}
        }
    }
}
