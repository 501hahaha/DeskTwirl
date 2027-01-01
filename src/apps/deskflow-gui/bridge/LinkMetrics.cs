// SPDX-FileCopyrightText: 2026-2027 Windows fork contributors
// SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
using System;
using System.Threading;
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.Globalization;

internal static partial class Pair {
    // Only numeric metadata crosses into the history. No file names or clipboard payloads.
    static readonly ConcurrentQueue<string> activity=new ConcurrentQueue<string>();
    static volatile string localAddress="";
    static volatile int localWidth,localHeight,remoteWidth,remoteHeight;
    static volatile bool peerClipboard;
    static long connectedAt,lastRttAt,latestRtt=-1;
    static void MarkLink(bool up){
        Interlocked.Exchange(ref connectedAt,up?Now:0);
        Interlocked.Exchange(ref latestRtt,-1);
        Interlocked.Exchange(ref lastRttAt,0);
        if(!up){peerClipboard=false;remoteWidth=remoteHeight=0;}
    }
    static string Summarize(){
        var f=flight;long now=Now;
        bool sending=f!=null && f.ready;
        long since=Interlocked.Read(ref connectedAt),sample=Interlocked.Read(ref lastRttAt);
        return String.Join("|",new object[]{
            localAddress,sessionAddress,localWidth,localHeight,remoteWidth,remoteHeight,
            since>0?Math.Max(0,(now-since)/1000):0,
            sample>0 && now-sample<12000?Interlocked.Read(ref latestRtt):-1,
            sample,queued,peerClipboard?1:0,Lan?"LAN":"",
            sending?(f.send?1:2):0,sending?f.count:0,sending?Interlocked.Read(ref f.done):0,
            sending?Interlocked.Read(ref f.total):0,sending?Interlocked.Read(ref f.wireBytes):0,
            sending?Math.Max(0,now-Interlocked.Read(ref f.started)):0,sending?f.id:"",
            sending?f.retries:0,online?1:0
        });
    }
    static void Report(Flight f,string result){
        if(f==null || !f.ready || Interlocked.Exchange(ref f.reported,1)!=0)return;
        long total=Interlocked.Read(ref f.total),done=Interlocked.Read(ref f.done);
        string record=String.Join("|",new object[]{
            DateTimeOffset.UtcNow.ToUnixTimeSeconds(),f.send?"out":"in",
            f.clipboard?"clip":(f.manual?"manual":"drag"),f.count,
            result=="failed"?done:total,Math.Max(1,Now-f.started),result,f.retries
        });
        activity.Enqueue(record);
        while(activity.Count>120){string unused;if(!activity.TryDequeue(out unused))break;}
    }
    static string Events(){
        var result=new List<string>();
        string row;
        while(result.Count<16 && activity.TryDequeue(out row))result.Add(row);
        return String.Join("\n",result);
    }
    static void RestartFileChannel(){
        if(flight!=null)return;
        currentStatus=UiText.Get("正在重新连接文件通道…");
        Bg(()=>{
            if(flight!=null)return;
            var current=lanControl;
            if(current!=null)CloseStream(current);
        });
    }
    static bool Pulse(string line,long lastSent){
        if(line=="P")return true;
        if(line.Length>32)return false;
        if(line.StartsWith("RT ",StringComparison.Ordinal)){
            long t;
            if(long.TryParse(line.Substring(3),NumberStyles.None,CultureInfo.InvariantCulture,out t))
                Send("RT! "+t);
            return true;
        }
        if(line.StartsWith("RT! ",StringComparison.Ordinal)){
            long n;
            if(long.TryParse(line.Substring(4),out n)&&n==lastSent && n>0){
                long rtt=Now-n;
                if(rtt>=0 && rtt<=15000){
                    Interlocked.Exchange(ref latestRtt,rtt);
                    Interlocked.Exchange(ref lastRttAt,Now);
                }
            }
            return true;
        }
        return false;
    }
}
