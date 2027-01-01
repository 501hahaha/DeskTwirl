// SPDX-FileCopyrightText: 2026-2027 Windows fork contributors
// SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
// Two disposable processes, two test certificates, local named pipes only.
#if !BRIDGE_ISOLATED_TEST
#error Build with BRIDGE_ISOLATED_TEST in a new directory
#endif
using System;
using System.Diagnostics;
using System.IO;
using System.IO.Pipes;
using System.Linq;
using System.Reflection;
using System.Security.Cryptography;
using System.Security.Cryptography.X509Certificates;
using System.Security.Principal;
using System.Threading;

internal static partial class Pair {
    public static class TransferChecks {
        const int MiB = 1024 * 1024;
        static readonly string Root = AppDomain.CurrentDomain.BaseDirectory;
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
        static void MakeSample() {
            Directory.CreateDirectory(Path.Combine(TestDir, "子目录", "空"));
            File.WriteAllBytes(Path.Combine(TestDir, "zero"), new byte[0]);
            var data = new byte[16*MiB];
            new Random(681).NextBytes(data);
            File.WriteAllBytes(Path.Combine(TestDir, "样本.bin"), data);
            File.WriteAllLines(Job, new[]{TestDir}, Utf);
        }
        static void Receive(string tag, string expected, X509Certificate2 cert) {
            Console.WriteLine(Pin(cert));
            for (int pass=0; pass<2; pass++) {
                using (var listener=ListenLan(tag+pass)) {
                    listener.WaitForConnection();
                    using (var tls=Authenticate(listener,true,cert,expected)) {
                        var r=new BinaryReader(new BufferedStream(tls,131072),Utf);
                        var w=new BinaryWriter(new BufferedStream(tls,131072),Utf);
                        Require(r.ReadByte()==1,"Unexpected request");
                        Progress=(done,total,name)=>{
                            if(pass==0 && done>=2*MiB)throw new OperationCanceledException();
                        };
                        try {
                            var dest=ReceiveOne(r,w);
                            Require(pass==1,"No interruption");
                            var dir=Path.Combine(dest,Path.GetFileName(TestDir));
                            Require(Directory.Exists(Path.Combine(dir,"子目录","空")),"Empty directory missing");
                            Require(new FileInfo(Path.Combine(dir,"zero")).Length==0,"Empty file missing");
                            Require(File.ReadAllBytes(Path.Combine(dir,"样本.bin"))
                                .SequenceEqual(File.ReadAllBytes(Path.Combine(TestDir,"样本.bin"))),"Byte mismatch");
                            Require(r.ReadByte()==9,"No sender acknowledgement");
                        } catch(OperationCanceledException) {
                            Require(pass==0, "Unexpected cancellation");
                            var partial=Directory.GetFiles(Inbox,"样本.bin", SearchOption.AllDirectories).Single();
                            Require(new FileInfo(partial).Length==2*MiB, "Wrong checkpoint");
                        }
                    }
                }
            }
        }
        static void SendSample(string tag, string expected, X509Certificate2 cert) {
            for (int pass=0; pass<2; pass++) {
                using(var client=new NamedPipeClientStream(".",NameFor(tag+pass),PipeDirection.InOut,
                            PipeOptions.Asynchronous,TokenImpersonationLevel.Identification)) {
                    client.Connect(6000);
                    using(var tls=Authenticate(client,false,cert,expected)) {
                        var r=new BinaryReader(new BufferedStream(tls,131072),Utf);
                        var w=new BinaryWriter(new BufferedStream(tls,131072),Utf);
                        long sent=0;
                        BytesOnWire=n=>sent+=n;
                        try { SendOne(Job,r,w); }
                        catch(IOException) {
                            if(pass!=0 || !File.Exists(Job))throw;
                            continue;
                        }
                        Require(pass==1 && sent==14*MiB && !File.Exists(Job),"Expected resume from 2 MiB");
                        w.Write((byte)9);
                        w.Flush();
                    }
                }
            }
        }
        public static int Main(string[] args) {
            try {
                using(var cert=TestCertificate()) {
                    if(args.Length==2) {
                        Receive(args[0],args[1],cert);
                        return 0;
                    }
                    Require(!Directory.Exists(Home) && !Directory.Exists(TestDir),"Use a fresh test directory");
                    CheckProfile();
                    Require(!Pinned(cert,new string('0',64)),"Mismatched certificate accepted");
                    MakeSample();
                    string tag="LocalTest-"+Guid.NewGuid().ToString("N");
                    var info=new ProcessStartInfo(Assembly.GetExecutingAssembly().Location,tag+" "+Pin(cert)) {
                        UseShellExecute=false,CreateNoWindow=true,RedirectStandardOutput=true
                    };
                    using(var child=Process.Start(info)) {
                        try {
                            var answer=child.StandardOutput.ReadLineAsync();
                            Require(answer.Wait(10000) && answer.Result!=null,"Test receiver did not start");
                            SendSample(tag,answer.Result,cert);
                            Require(child.WaitForExit(10000) && child.ExitCode==0,"Receiver failed");
                        } finally { if(!child.HasExited)child.Kill(); }
                    }
                    Console.WriteLine("PASS profile gating, mismatched pin, mutual TLS, 16 MiB with 2 MiB checkpoint and 14 MiB resumed, original, empty file and directory");
                    return 0;
                }
            } catch(Exception e) { Console.Error.WriteLine(e); return 1; }
        }
    }
}
