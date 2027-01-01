// SPDX-FileCopyrightText: 2026-2027 Windows fork contributors
// SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
// Two disposable processes, two test certificates, local pipes and loopback TCP only.
#if !BRIDGE_ISOLATED_TEST
#error Build with BRIDGE_ISOLATED_TEST in a new directory
#endif
using System;
using System.Diagnostics;
using System.IO;
using System.IO.Pipes;
using System.Linq;
using System.Net;
using System.Net.Sockets;
using System.Reflection;
using System.Security.Cryptography;
using System.Security.Cryptography.X509Certificates;
using System.Security.Principal;
using System.Threading;

internal static partial class Pair {
    public static class TransferChecks {
        const int MiB = 1024 * 1024;
#if BRIDGE_LARGE_FILE_TEST
        // Exercise a 64-bit resume offset and a final partial block.
        const long SampleBytes = 4096L*MiB + 16*MiB + 137;
        const long Checkpoint = 4096L*MiB + 2*MiB;
        const int VerifyTimeoutMs = 300000;
#else
        const long SampleBytes = 16L*MiB;
        const long Checkpoint = 2L*MiB;
        const int VerifyTimeoutMs = 10000;
#endif
        static readonly string Root = AppDomain.CurrentDomain.BaseDirectory;
        static bool tcp;
        static bool fallback;
        static string TestDir { get { return Path.Combine(Root, "文件与空目录"); } }
        static string Job { get { return Path.Combine(Root, "sample.drop"); } }

        static X509Certificate2 TestCertificate() {
            using (var rsa = RSA.Create()) {
                rsa.KeySize = 2048;
                var req = new CertificateRequest("CN=BridgeLocalCheck", rsa, HashAlgorithmName.SHA256, RSASignaturePadding.Pkcs1);
                var now = DateTimeOffset.UtcNow;
                using (var temp = req.CreateSelfSigned(now.AddMinutes(-2), now.AddHours(1))) {
                    return new X509Certificate2(temp.Export(X509ContentType.Pfx));
                }
            }
        }
        static void CheckProfile() {
            Require(!Lan && !Paired(), "Missing profile must disable the channel");
            StartAgent(false);
            Require(agentThread == null, "No automatic fallback allowed");
            var path = Path.Combine(Root, "test-profile.tmp");
            var a = new string('a',64);
            var b = new string('b',64);
            foreach (string[] rows in new[] {
                new[]{"A","B",a}, new[]{"A","a",a,b}, new[]{"A","B",a,a.ToUpperInvariant()},
                new[]{"A","B","?",b}, new[]{"A","B",a,b,"extra"},new[]{"A","bad/host",a,b}
            }) {
                File.WriteAllLines(path,rows);
                Require(Profile.Load(path)==null, "Invalid profile accepted");
            }
            File.WriteAllLines(path,new[]{"TEST-A","TEST-B",a,b});
            Require(Profile.Load(path)!=null,"Valid test profile rejected");
            File.Delete(path);
        }
        sealed class CountingStream : MemoryStream {
            internal int maxWrite, maxRead;
            internal bool closed;
            public override void Write(byte[] data,int offset,int count){
                maxWrite=Math.Max(maxWrite,count);
                base.Write(data,offset,count);
            }
            public override int Read(byte[] data,int offset,int count){
                maxRead=Math.Max(maxRead,count);
                return base.Read(data,offset,count);
            }
            protected override void Dispose(bool disposing){
                closed=true;
                base.Dispose(disposing);
            }
        }
        static void CheckDataStream(){
            var raw=new CountingStream();
            bool active=false;
            var data=new byte[DataPipeStream.BulkSize*3+137];
            new Random(188).NextBytes(data);
            using(var pipe=new DataPipeStream(raw,()=>active)){
                pipe.Write(data,0,9);
                Require(raw.Length==9,"Handshake was buffered");
                pipe.Ready=true;
                raw.SetLength(0);
                int first=DataPipeStream.BulkSize-1;
                pipe.Write(data,0,first);
                Require(raw.Length==0,"Unexpected early flush");
                active=true;
                pipe.Write(data,first,data.Length-first);
                pipe.Flush();
                Require(raw.maxWrite<=DataPipeStream.ActiveSize,"Backlog released as a large write");
                Require(raw.ToArray().SequenceEqual(data),"Coalescing changed order");
                raw.Position=0;
                var result=new byte[data.Length];
                int used=0;
                while(used<result.Length){
                    int n=pipe.Read(result,used,Math.Min(137,result.Length-used));
                    Require(n>0,"Unexpected EOF");
                    used+=n;
                }
                Require(pipe.Read(result,0,1)==0 && raw.maxRead<=DataPipeStream.ActiveSize,"Read limit");
                Require(data.SequenceEqual(result),"Read-ahead mismatch");
                raw.SetLength(0);
                active=false;
                pipe.Write(data,0,data.Length);
                pipe.Flush();
                Require(raw.maxWrite==DataPipeStream.BulkSize && raw.ToArray().SequenceEqual(data),"Bulk mode");
                pipe.Write(data,0,1);
            }
            Require(raw.closed && raw.ToArray().Length==data.Length,"Abort must discard unsent bytes");
            Console.WriteLine("PASS handshake, bulk, input priority, tail flush, EOF, abort");
        }
        static void CheckWindow(){
            var window=new SendWindow();
            for(int step=0;step<80;step++){
                window.Sent(0);window.Acknowledge(1,5);
            }
            Require(window.Limit(false)==10 && window.Limit(true)==2,"bulk or local input limit");
            window.Sent(0);window.Acknowledge(2,5);
            Require(window.Limit(false)==2,"remote input ignored");
            window.Sent(0);window.Acknowledge(2,16);
            Require(window.Limit(false)==1,"late ACK did not limit in-flight data");
            for(int step=0;step<40;step++){
                window.Sent(0);window.Acknowledge(1,60);
            }
            Require(window.Limit(false)==2 && window.Limit(true)==1,"slow link did not back off");
            try{window.Sent(0);window.Acknowledge(0,1);throw new Exception("bad feedback accepted");}
            catch(InvalidDataException){}
            foreach(int n in new[]{-1,0,1,138,SendWindow.Frame+1}){
                using(var reader=new BinaryReader(new MemoryStream(BitConverter.GetBytes(n)))){
                    try{SendWindow.ReadFrame(reader,137);throw new Exception("invalid TCP frame accepted");}
                    catch(InvalidDataException){}
                }
            }
            using(var mem=new MemoryStream()){
                var w=new BinaryWriter(mem,Utf,true);
                Require(AcceptData(w,false)==null,"legacy TCP offer");
                mem.Position=0;
                Require(ConnectData(new BinaryReader(mem,Utf,true),true)==null,"legacy response");
            }
            Console.WriteLine("PASS TCP window, local and remote input, backoff, invalid length/ACK, legacy negotiation");
        }
        static Stream Loopback(Stream pipe,bool server,X509Certificate2 own,string expected){
            if(server){
                using(var listener=new Socket(AddressFamily.InterNetwork,SocketType.Stream,ProtocolType.Tcp)){
                    listener.Bind(new IPEndPoint(IPAddress.Loopback,0));listener.Listen(1);
                    var ticket=Guid.NewGuid().ToByteArray();
                    var writer=new BinaryWriter(pipe,Utf,true);
                    writer.Write(((IPEndPoint)listener.LocalEndPoint).Port);
                    writer.Write(ticket);writer.Flush();
                    Require(listener.Poll(5000000,SelectMode.SelectRead),"TCP accept timeout");
                    return OpenDataSocket(listener.Accept(),true,ticket,own,expected);
                }
            }
            var reader=new BinaryReader(pipe,Utf,true);
            int port=reader.ReadInt32();
            byte[] nonce=ReadN(reader,16);
            var sock=new Socket(AddressFamily.InterNetwork,SocketType.Stream,ProtocolType.Tcp);
            try{sock.Connect(IPAddress.Loopback,port);}
            catch{sock.Dispose();throw;}
            return OpenDataSocket(sock,false,nonce,own,expected);
        }
        static bool Fast(int pass){return tcp && (!fallback||pass==0);}
        static void MakeSample() {
            var drive = new DriveInfo(Path.GetPathRoot(Root));
            Require(drive.AvailableFreeSpace > 2*SampleBytes + 512L*MiB, "Not enough space in the temporary directory");
            Directory.CreateDirectory(Path.Combine(TestDir, "子目录", "空"));
            File.WriteAllBytes(Path.Combine(TestDir, "zero"), new byte[0]);
            var data = new byte[MiB];
            using (var rng=RandomNumberGenerator.Create())
            using (var output=File.Create(Path.Combine(TestDir,"样本.bin"))) {
                for (long left=SampleBytes;left>0;left-=data.Length) {
                    rng.GetBytes(data);
                    output.Write(data,0,(int)Math.Min(left,data.Length));
                }
            }
            File.WriteAllLines(Job, new[]{TestDir}, Utf);
        }
        static void VerifySample(string received) {
            using (var source=File.OpenRead(Path.Combine(TestDir,"样本.bin")))
            using (var destination=File.OpenRead(received))
            using (var sha=SHA256.Create()) {
                Require(source.Length==SampleBytes && destination.Length==SampleBytes,"File length mismatch");
                Require(sha.ComputeHash(source).SequenceEqual(sha.ComputeHash(destination)),"SHA-256 mismatch");
            }
        }
        static void Receive(string tag, string expected, X509Certificate2 cert) {
            Console.WriteLine(Pin(cert));
            for (int pass=0; pass<2; pass++) {
                using (var listener=ListenLan(tag+pass)) {
                    listener.WaitForConnection();
                    using (var pipe=AuthenticateData(listener,true,cert,expected))
                    using (var tls=Fast(pass)?Loopback(pipe,true,cert,expected):pipe) {
                        var r=new BinaryReader(new BufferedStream(tls,131072),Utf);
                        var w=new BinaryWriter(new BufferedStream(tls,131072),Utf);
                        Require(r.ReadByte()==1,"Unexpected request");
                        Progress=(done,total,name)=>{
                            if(pass==0 && done>=Checkpoint)throw new OperationCanceledException();
                        };
                        try {
                            var dest=ReceiveOne(r,w,Fast(pass));
                            Require(pass==1,"No interruption");
                            var dir=Path.Combine(dest,Path.GetFileName(TestDir));
                            Require(Directory.Exists(Path.Combine(dir,"子目录","空")),"Empty directory missing");
                            Require(new FileInfo(Path.Combine(dir,"zero")).Length==0,"Empty file missing");
                            VerifySample(Path.Combine(dir,"样本.bin"));
                            Require(r.ReadByte()==9,"No sender acknowledgement");
                        } catch(OperationCanceledException) {
                            Require(pass==0, "Unexpected cancellation");
                            var partial=Directory.GetFiles(Inbox,"样本.bin", SearchOption.AllDirectories).Single();
                            long saved=new FileInfo(partial).Length;
                            Require(saved>=Checkpoint && saved<Checkpoint+Buffer.Length,"Wrong checkpoint");
                            Console.WriteLine(saved);
                            Console.Out.Flush();
                        }
                    }
                }
            }
        }
        static long SendSample(string tag, string expected, X509Certificate2 cert, StreamReader receiver) {
            long saved=0;
            for (int pass=0; pass<2; pass++) {
                using(var client=new NamedPipeClientStream(".",NameFor(tag+pass),PipeDirection.InOut,
                            PipeOptions.Asynchronous,TokenImpersonationLevel.Identification)) {
                    client.Connect(6000);
                    using(var pipe=AuthenticateData(client,false,cert,expected))
                    using(var tls=Fast(pass)?Loopback(pipe,false,cert,expected):pipe) {
                        var r=new BinaryReader(new BufferedStream(tls,131072),Utf);
                        var w=new BinaryWriter(new BufferedStream(tls,131072),Utf);
                        long sent=0;
                        BytesOnWire=n=>sent+=n;
                        try { SendOne(Job,r,w,Fast(pass)); }
                        catch(IOException) {
                            if(pass!=0 || !File.Exists(Job))throw;
                            var checkpoint=receiver.ReadLineAsync();
                            Require(checkpoint.Wait(10000) && long.TryParse(checkpoint.Result,out saved),"Missing checkpoint");
                            Require(saved>=Checkpoint && saved<SampleBytes,"Invalid saved length");
                            Console.WriteLine("Checkpoint bytes: "+saved);
                            continue;
                        }
                        Require(pass==1 && sent==SampleBytes-saved && !File.Exists(Job),"Unexpected resume length");
                        w.Write((byte)9);
                        w.Flush();
                    }
                }
            }
            return saved;
        }
        public static int Main(string[] args) {
            try {
                tcp=args.Contains("--tcp");
                fallback=args.Contains("--fallback");
                using(var cert=TestCertificate()) {
                    if(args.Length>=2 && args[0].StartsWith("LocalTest-")) {
                        Receive(args[0],args[1],cert);
                        return 0;
                    }
                    Require(!Directory.Exists(Home) && !Directory.Exists(TestDir),"Use a fresh test directory");
                    CheckDataStream();
                    CheckWindow();
                    CheckProfile();
                    Require(!Pinned(cert,new string('0',64)),"Mismatched certificate accepted");
                    MakeSample();
                    string tag="LocalTest-"+Guid.NewGuid().ToString("N");
                    string mode=(tcp?" --tcp":"")+(fallback?" --fallback":"");
                    var info=new ProcessStartInfo(Assembly.GetExecutingAssembly().Location,tag+" "+Pin(cert)+mode) {
                        UseShellExecute=false,CreateNoWindow=true,RedirectStandardOutput=true
                    };
                    using(var child=Process.Start(info)) {
                        try {
                            var answer=child.StandardOutput.ReadLineAsync();
                            Require(answer.Wait(10000) && answer.Result!=null,"Test receiver did not start");
                            long saved=SendSample(tag,answer.Result,cert,child.StandardOutput);
                            Require(child.WaitForExit(VerifyTimeoutMs) && child.ExitCode==0,"Receiver failed");
                            Console.WriteLine("PASS bytes="+SampleBytes+" checkpoint="+saved+" resumed="+(SampleBytes-saved)+" SHA-256 matched");
                        } finally { if(!child.HasExited)child.Kill(); }
                    }
                    Console.WriteLine("PASS profile gating, mismatched pin, mutual TLS, resumption, original, empty file and directory");
                    return 0;
                }
            } catch(Exception e) { Console.Error.WriteLine(e); return 1; }
        }
    }
}
