// SPDX-FileCopyrightText: 2026-2027 Windows fork contributors
// SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
// This harness must run only in a disposable copy with isolated pipe names,
// inbox, state and simulated pointer acquisition. No clipboard listener or hooks.
using System;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Threading;
using System.Windows.Forms;

internal static partial class Pair {
    sealed partial class Agent {
        bool issued,simulated,arrived,validated;
        string source;
        long enteredAt;
        void Simulate(){
            simulated=true;
            int stamp=1000,sign=Offering?1:-1;
            // Equal raw travel, with precise, accelerated and precise Windows
            // distances. Both desktops must receive exactly the same pixels.
            var distances=new int[3];
            for(int phase=0;phase<3;phase++){
                int initial=pointer.x,step=phase==1?32:2;
                for(int i=0;i<384/step;i++){
                    pointer.Accumulate(sign*(phase==1?104:2),0,false,stamp);
                    pointer.Accumulate(sign*step,0,true,stamp);
                    stamp+=8;
                    FlushMove();
                    if(i%10==0)Thread.Sleep(2);
                }
                distances[phase]=Math.Abs(pointer.x-initial);
            }
            int end=pos.X;
            for(int i=0;i<50;i++){pointer.Accumulate(-250,10,false,Now);FlushMove();}
            Require(!pointer.back && pos.X==end,"drift or early return");
            Require(distances.SequenceEqual(new[]{384,1248,384}) && pointer.motion.fallback==0,"Windows displacement mismatch");
            Console.WriteLine("Final local sample: "+pos+" distances="+string.Join(",",distances));
        }
        string CheckedTarget(){
            int distance=Local?5119-pos.X:pos.X;
            validated=distance==2016 && pos.Y==(Local?1080:540) && travelled &&
                     appearance.style==(Local?2:1) && dragFile=="拖动测试.txt";
            Console.WriteLine("Destination "+pos+" style="+appearance.style+" valid="+validated);
            if(!validated)throw new InvalidDataException("stale target");
            return Inbox;
        }
        public void Verify(){
            Require(Lan && NameFor("ui").StartsWith("DeskflowBridge-DragCheck-") &&
                    Home.StartsWith(AppDomain.CurrentDomain.BaseDirectory) && Inbox.StartsWith(Home),"isolation");
            Require(!Directory.Exists(Inbox),"use a new empty QA directory");
            UserDirectory(Home);UserDirectory(DragRoot);UserDirectory(Inbox);
            var hwnd=edge.Handle;
            edge.screen=Local?new Rectangle(0,0,5120,2160):new Rectangle(-1920,0,3840,1080);
            InstallProgress();Bg(PipeLoop);if(Peer)Bg(DataListener);
            long begin=Now;
            while(Now-begin<35000){
                Application.DoEvents();
                if(flight==null && !arrived && Directory.GetFiles(Inbox,"拖动测试.txt",SearchOption.AllDirectories).Length>0){
                    string input=Directory.GetFiles(Inbox,"拖动测试.txt",SearchOption.AllDirectories).Single();
                    Require(File.ReadAllText(input)==(Local?Right:Left).ToUpperInvariant()+new string('测',100000),"file mismatch");
                    arrived=true;
                }
                if(online && !issued && (Local || arrived) && flight==null){
                    source=Path.Combine(AppDomain.CurrentDomain.BaseDirectory,"拖动测试.txt");
                    File.WriteAllText(source,Environment.MachineName+new string('测',100000),Utf);
                    dragOptions=Local?new DragOptions(1):new DragOptions(2);
                    Require(Offer(new[]{source},edge.screen.Height/2),"offer");
                    issued=true;enteredAt=Now;
                }
                if(pointer!=null && !simulated && (Offering || dragFile!="")){
                    // Each direction has its own pointer object on the keyboard host.
                    Simulate();
                }
                if(Offering && Now-enteredAt>1200){
                    Require(Commit(new[]{source}),"commit");simulated=false;
                }
                if(issued && arrived && flight==null && validated){
                    Require(File.Exists(source),"original deleted");
                    Require(Events().Split('\n').Count(x=>x.Contains("|drag|1|")&&x.Contains("|ok|"))==2,"telemetry");
                    Console.WriteLine("PASS: both directions, positions, metadata, contents, originals retained");
                    return;
                }
                Thread.Sleep(5);
            }
            throw new TimeoutException("status "+currentStatus);
        }
    }
    public static class DragIntegration{
        [STAThread]public static int Main(){
            try{app=new Agent();app.Verify();return 0;}
            catch(Exception e){Console.WriteLine(e);return 1;}
            finally{exiting=true;}
        }
    }
}
