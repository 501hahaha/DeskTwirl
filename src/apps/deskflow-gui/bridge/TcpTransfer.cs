// SPDX-FileCopyrightText: 2027 DeskTwirl contributors
// SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Net;
using System.Net.Sockets;
using System.Security.Cryptography.X509Certificates;
using System.Threading;

internal static partial class Pair {
    const int TcpProtocol=0x44505431;
    const int DataPort=24801;

    // The keyboard client opts in locally. Old clients ignore the extra field
    // on A/F and never request T1. No listening socket while idle.
    static string DataCapability(){
        return Peer && File.Exists(Path.Combine(AppDomain.CurrentDomain.BaseDirectory,"lan.tcp"))?" T1":"";
    }

    // Both endpoints come from the current keyboard connection. The addresses
    // limit where we connect/listen, never which certificate we trust.
    static bool DataAddresses(out IPAddress here,out IPAddress there){
        IPAddress.TryParse(localAddress,out here);
        IPAddress.TryParse(sessionAddress,out there);
        return here!=null && there!=null && here.AddressFamily==AddressFamily.InterNetwork &&
            there.AddressFamily==AddressFamily.InterNetwork && !here.Equals(IPAddress.Any) &&
            !there.Equals(IPAddress.Any) && !here.Equals(there) && !IPAddress.IsLoopback(there);
    }
    static Stream OpenDataSocket(Socket socket,bool server,byte[] ticket,X509Certificate2 own,string expected){
        try{
            socket.NoDelay=true;
            socket.SendBufferSize=512*1024;
            socket.ReceiveBufferSize=512*1024;
            // Detect an unreachable peer even when waiting for an ACK. Do not
            // time out a live peer re-hashing a large partial file on disk.
            var keepAlive=new byte[12];
            BitConverter.GetBytes(1).CopyTo(keepAlive,0);
            BitConverter.GetBytes(15000).CopyTo(keepAlive,4);
            BitConverter.GetBytes(2000).CopyTo(keepAlive,8);
            socket.IOControl(IOControlCode.KeepAliveValues,keepAlive,null);
            var raw=new NetworkStream(socket,true);
            using(var timeout=new Timer(_=>CloseStream(raw),null,5000,Timeout.Infinite)){
                var tls=Authenticate(raw,server,own,expected);
                try{
                    if(server){
                        using(var reader=new BinaryReader(tls,Utf,true))
                            Require(ReadN(reader,ticket.Length).SequenceEqual(ticket),UiText.Get("文件连接与当前批次不匹配。"));
                    }else{
                        tls.Write(ticket,0,ticket.Length);tls.Flush();
                    }
                    return tls;
                }catch{tls.Dispose();throw;}
            }
        }catch{socket.Dispose();throw;}
    }

    // Called only after the existing mutually authenticated pipe accepted the
    // current drop ID. A one-use ticket binds the second TLS session to it.
    static Stream AcceptData(BinaryWriter w,bool request){
        IPAddress here,there;
        if(request && DataAddresses(out here,out there)){
            using(var listener=new Socket(AddressFamily.InterNetwork,SocketType.Stream,ProtocolType.Tcp)){
                try{
                    listener.ExclusiveAddressUse=true;
                    listener.Bind(new IPEndPoint(here,DataPort));
                    listener.Listen(1);
                }catch(SocketException){
                    w.Write(Protocol);w.Flush();return null;
                }
                byte[] ticket=Guid.NewGuid().ToByteArray();
                w.Write(TcpProtocol);w.Write(ticket);w.Flush();
                if(listener.Poll(1800000,SelectMode.SelectRead)){
                    var accepted=listener.Accept();
                    if(!there.Equals(((IPEndPoint)accepted.RemoteEndPoint).Address))accepted.Dispose();
                    else{
                        var stream=OpenDataSocket(accepted,true,ticket,identity.Value,profile.ServerPin);
                        try{w.Write((byte)1);w.Flush();return stream;}
                        catch{stream.Dispose();throw;}
                    }
                }
                // A blocked port uses the already authenticated pipe in place.
                w.Write((byte)0);w.Flush();
                return null;
            }
        }
        w.Write(Protocol);w.Flush();return null;
    }
    static Stream ConnectData(BinaryReader r,bool requested){
        int reply=r.ReadInt32();
        if(reply==Protocol)return null;
        Require(requested && reply==TcpProtocol,UiText.Get("对端未确认当前传输。"));
        byte[] ticket=ReadN(r,16);
        IPAddress here,there;
        Stream tcp=null;
        try{
            if(DataAddresses(out here,out there)){
                var socket=new Socket(AddressFamily.InterNetwork,SocketType.Stream,ProtocolType.Tcp);
                bool connected=false;
                try{
                    socket.Bind(new IPEndPoint(here,0));
                    var pending=socket.BeginConnect(there,DataPort,null,null);
                    using(var signal=pending.AsyncWaitHandle){
                        if(signal.WaitOne(1200)){socket.EndConnect(pending);connected=true;}
                    }
                }catch(SocketException){/* listener can decline over the pipe */}
                finally{if(!connected)socket.Dispose();}
                if(connected)tcp=OpenDataSocket(socket,false,ticket,identity.Value,profile.ClientPin);
            }
            int selected=r.ReadByte();
            if(selected==0){CloseStream(tcp);return null;}
            Require(selected==1 && tcp!=null,UiText.Get("高速文件通道未就绪。"));
            return tcp;
        }catch{CloseStream(tcp);throw;}
    }

    // Acknowledgements travel in the reverse direction on the same TLS
    // connection. Multiple frames are in flight. No extra reader thread or
    // unbounded buffer, and the last ACK precedes the next file header.
    sealed class SendWindow {
        internal const int Frame=60*1024,InteractiveFrame=8*1024;
        const int Maximum=10;
        readonly Queue<long> sent=new Queue<long>(Maximum);
        int window=6,remaining=6,interactive=1;
        long total;
        bool remoteActive;
        internal static int ReadFrame(BinaryReader reader,long left){
            int length=reader.ReadInt32();
            Require(length>0 && (length==Math.Min(left,Frame) ||
                length==Math.Min(left,InteractiveFrame)),UiText.Get("文件数据块长度无效。"));
            return length;
        }
        internal int Limit(bool active){return active||remoteActive?interactive:window;}
        internal void Sent(long time){sent.Enqueue(time);}
        internal void Acknowledge(byte feedback,long now){
            Require(feedback==1||feedback==2,UiText.Get("文件窗口确认无效。"));
            remoteActive=feedback==2;
            long elapsed=Math.Max(1,now-sent.Dequeue());
            if(elapsed>=12)interactive=1;
            total+=elapsed;
            if(--remaining>0)return;
            // React to sustained queuing, not one late ACK. A large queue at
            // the instant input starts would delay the first mouse movement.
            if(total>window*9L)interactive=1;
            else if(total<window*7L)interactive=2;
            if(total>window*42L)window=Math.Max(2,window/2);
            else if(total<window*30L)window=Math.Min(Maximum,window+1);
            remaining=window;total=0;
        }
        void ReadAck(BinaryReader reader){
            byte feedback=reader.ReadByte();
            Acknowledge(feedback,Now);
        }
        internal int NextFrame(BinaryReader reader){
            while(true){
                int limit=Limit(DataPipeStream.RecentInput());
                if(sent.Count<limit)return limit<=2?InteractiveFrame:Frame;
                ReadAck(reader);
            }
        }
        internal void Drain(BinaryReader reader){
            while(sent.Count>0)ReadAck(reader);
        }
    }
}
