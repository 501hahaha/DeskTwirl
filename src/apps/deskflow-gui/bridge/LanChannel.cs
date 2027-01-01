// SPDX-FileCopyrightText: 2026-2027 Windows fork contributors
// SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
using System;
using System.IO;
using System.IO.Pipes;
using System.Linq;
using System.Net.Security;
using System.Security.Authentication;
using System.Security.Cryptography;
using System.Security.Cryptography.X509Certificates;
using System.Security.Principal;
using System.Security.AccessControl;
using System.Text.RegularExpressions;
using System.Threading;
using Microsoft.Win32;
using System.Runtime.InteropServices;

internal static partial class Pair {
    // The installation profile contains only machine names and public certificate pins.
    internal sealed class Profile {
        internal string Server, Client, ServerPin, ClientPin;
        internal static Profile Load(string path) {
            string[] s;
            try {
                var file = new FileInfo(path);
                if (!file.Exists || file.Length > 1024 || (file.Attributes & FileAttributes.ReparsePoint) != 0) return null;
                s = File.ReadAllLines(path);
            } catch (IOException) { return null; }
              catch (UnauthorizedAccessException) { return null; }
              catch (System.Security.SecurityException) { return null; }
            if(s.Length!=4 || !s.Take(2).All(x=>Regex.IsMatch(x,@"\A[a-zA-Z0-9][a-zA-Z0-9_.-]{0,62}\z"))
                || !s.Skip(2).All(x=>Regex.IsMatch(x,@"\A[0-9a-fA-F]{64}\z")) || s[0].Equals(s[1],StringComparison.OrdinalIgnoreCase) || s[2].Equals(s[3],StringComparison.OrdinalIgnoreCase))return null;
            return new Profile{Server=s[0],Client=s[1],ServerPin=s[2],ClientPin=s[3]};
        }
    }
#if !BRIDGE_CLIPBOARD_TEST
    static readonly Profile profile=Profile.Load(Path.Combine(AppDomain.CurrentDomain.BaseDirectory,"lan.pair"));
#endif
    internal static string Pin(X509Certificate cert){
        using(var sha=SHA256.Create())return BitConverter.ToString(sha.ComputeHash(cert.GetRawCertData())).Replace("-","");
    }
    static bool Pinned(X509Certificate cert,string fingerprint){
        if(cert==null || !String.Equals(Pin(cert),fingerprint,StringComparison.OrdinalIgnoreCase))return false;
        using(var c=new X509Certificate2(cert))return c.NotBefore<=DateTime.Now && c.NotAfter>=DateTime.Now;
    }
    // Load the same PEM that Deskflow uses. OpenSSL handles PEM and in-memory
    // PKCS#12 conversion. No key material is sent to the peer or exported to disk.
    const string Crypto="libcrypto-3-x64.dll";
    [DllImport(Crypto)]static extern IntPtr BIO_new_mem_buf(IntPtr data,int n);
    [DllImport(Crypto)]static extern int BIO_free(IntPtr bio);
    [DllImport(Crypto)]static extern IntPtr PEM_read_bio_PrivateKey(IntPtr bio,IntPtr a,IntPtr b,IntPtr c);
    [DllImport(Crypto)]static extern IntPtr PEM_read_bio_X509(IntPtr bio,IntPtr a,IntPtr b,IntPtr c);
    [DllImport(Crypto)]static extern IntPtr PKCS12_create(string pwd,string name,IntPtr key,IntPtr cert,IntPtr ca,int k,int c,int iter,int mac,int type);
    [DllImport(Crypto,EntryPoint="i2d_PKCS12")]static extern int EncodedSize(IntPtr bundle,IntPtr empty);
    [DllImport(Crypto)]static extern int i2d_PKCS12(IntPtr bundle,ref IntPtr dest);
    [DllImport(Crypto)]static extern void PKCS12_free(IntPtr p);
    [DllImport(Crypto)]static extern void X509_free(IntPtr p);
    [DllImport(Crypto)]static extern void EVP_PKEY_free(IntPtr p);
    internal static X509Certificate2 LoadIdentity(){
        string defaultPath=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.CommonApplicationData),"Deskflow","tls","deskflow.pem");
        string path=Registry.GetValue(@"HKEY_CURRENT_USER\Software\Deskflow\Deskflow\security","certificate",defaultPath) as string;
        if(String.IsNullOrWhiteSpace(path)||!Path.IsPathRooted(path)||path.StartsWith(@"\\")||!File.Exists(path))path=defaultPath;
        byte[] pem=File.ReadAllBytes(path),pfx=null;
        IntPtr z=IntPtr.Zero,cert=z,key=z,bundle=z,bio=z;
        var data=GCHandle.Alloc(pem,GCHandleType.Pinned);
        try{
            bio=BIO_new_mem_buf(data.AddrOfPinnedObject(),pem.Length);
            if(bio==z)throw new InvalidDataException(UiText.Get("无法载入证书。"));
            key=PEM_read_bio_PrivateKey(bio,z,z,z);
            BIO_free(bio);bio=z;
            bio=BIO_new_mem_buf(data.AddrOfPinnedObject(),pem.Length);
            if(bio==z)throw new InvalidDataException(UiText.Get("无法载入证书。"));
            cert=PEM_read_bio_X509(bio,z,z,z);
            if(key==z||cert==z)throw new InvalidDataException(UiText.Get("无法读取本机键鼠证书。"));
            string pwd=Guid.NewGuid().ToString("N");
            bundle=PKCS12_create(pwd,"Deskflow",key,cert,z,0,0,0,0,0);
            if(bundle==z)throw new InvalidDataException(UiText.Get("无法加载本机 TLS 身份。"));
            int len=EncodedSize(bundle,z);
            if(len<=0)throw new InvalidDataException(UiText.Get("证书数据无效。"));
            pfx=new byte[len];
            var bytes=GCHandle.Alloc(pfx,GCHandleType.Pinned);
            try{
                var ptr=bytes.AddrOfPinnedObject();
                if(i2d_PKCS12(bundle,ref ptr)!=len)throw new InvalidDataException(UiText.Get("无法导入 TLS 身份。"));
                return new X509Certificate2(pfx,pwd,X509KeyStorageFlags.UserKeySet);
            }finally{bytes.Free();}
        }finally{
            if(bio!=z)BIO_free(bio);
            if(bundle!=z)PKCS12_free(bundle);
            if(key!=z)EVP_PKEY_free(key);
            if(cert!=z)X509_free(cert);
            Array.Clear(pem,0,pem.Length);
            if(pfx!=null)Array.Clear(pfx,0,pfx.Length);
            data.Free();
        }
    }
    static readonly Lazy<X509Certificate2> identity=new Lazy<X509Certificate2>(LoadIdentity);
    internal static SslStream Authenticate(Stream raw,bool server,X509Certificate2 own,string expected){
        var secure=new SslStream(raw,false,(sender,cert,chain,err)=>Pinned(cert,expected),
            (sender,target,certs,remote,issuers)=>own);
        try{
            using(var timer=new System.Threading.Timer(_=>{try{raw.Dispose();}catch{}},null,14000,Timeout.Infinite)){
                if(server)secure.AuthenticateAsServer(own,true,SslProtocols.Tls12,false);
                else secure.AuthenticateAsClient("Deskflow",new X509CertificateCollection{own},SslProtocols.Tls12,false);
            }
            if(!secure.IsEncrypted||!secure.IsMutuallyAuthenticated||!Pinned(secure.RemoteCertificate,expected))
                throw new AuthenticationException(UiText.Get("未能确认文件通道两端身份。"));
            return secure;
        }catch{secure.Dispose();throw;}
    }
    static string NameFor(string role){return "DeskflowBridge-LAN-v1-"+role;}
    static NamedPipeServerStream ListenLan(string role){
        var acl=new PipeSecurity();
        acl.SetAccessRuleProtection(true,false);
        acl.AddAccessRule(new PipeAccessRule(WindowsIdentity.GetCurrent().User,PipeAccessRights.FullControl,AccessControlType.Allow));
        return new NamedPipeServerStream(NameFor(role),PipeDirection.InOut,1,PipeTransmissionMode.Byte,
              PipeOptions.Asynchronous,131072,131072,acl);
    }
    // A file connection alternates writes and reads, with explicit flushes at
    // protocol boundaries. Merge TLS fragments *below* SslStream so reading a
    // header and then its payload doesn't require two remote pipe round trips.
    // No extra framing and no unbounded write queue: older peers see the same bytes.
    sealed class DataPipeStream : Stream {
        internal const int BulkSize = 60 * 1024;
        internal const int ActiveSize = 28 * 1024;
        const uint InteractiveMs = 500;

        [StructLayout(LayoutKind.Sequential)]
        struct LastInput { internal uint size, tick; }
        [DllImport("user32.dll")]
        static extern bool GetLastInputInfo(ref LastInput input);

        // Only query the time of the last input in this session. No key or
        // position data is collected. Prefer small requests if the query fails.
        internal static bool RecentInput(){
            var input=new LastInput { size=8 };
            return !GetLastInputInfo(ref input) ||
                unchecked((uint)Environment.TickCount-input.tick)<InteractiveMs;
        }

        readonly Stream pipe;
        readonly Func<bool> active;
        readonly byte[] input=new byte[BulkSize], output=new byte[BulkSize];
        int start, end, used;
        internal bool Ready;

        internal DataPipeStream(Stream pipe, Func<bool> interactive=null){
            this.pipe=pipe;
            active=interactive ?? RecentInput;
        }
        public override bool CanRead {get{return pipe.CanRead;}}
        public override bool CanWrite {get{return pipe.CanWrite;}}
        public override bool CanSeek {get{return false;}}
        public override long Length {get{throw new NotSupportedException();}}
        public override long Position {get{throw new NotSupportedException();} set{throw new NotSupportedException();}}
        public override void SetLength(long length){throw new NotSupportedException();}
        public override long Seek(long offset,SeekOrigin origin){throw new NotSupportedException();}

        int Limit(){return active()?ActiveSize:BulkSize;}
        static void Validate(byte[] data,int offset,int count){
            if(data==null)throw new ArgumentNullException("data");
            if(offset<0 || count<0 || offset>data.Length-count)throw new ArgumentOutOfRangeException();
        }
        void Drain(){
            // Activity may start while a bulk block is partially filled.
            for(int offset=0;offset<used;){
                int n=Math.Min(used-offset,Limit());
                pipe.Write(output,offset,n);
                offset+=n;
            }
            used=0;
        }
        public override void Flush(){Drain();pipe.Flush();}
        public override int Read(byte[] data,int offset,int count){
            Validate(data,offset,count);
            if(!Ready)return pipe.Read(data,offset,count);
            if(count==0)return 0;
            Drain();
            if(start==end){
                start=0;
                end=pipe.Read(input,0,Limit());
            }
            int n=Math.Min(end-start,count);
            System.Buffer.BlockCopy(input,start,data,offset,n);
            start+=n;
            return n;
        }
        public override void Write(byte[] data,int offset,int count){
            Validate(data,offset,count);
            if(!Ready){pipe.Write(data,offset,count);return;}
            while(count>0){
                int limit=Limit();
                if(used>=limit)Drain();
                int n=Math.Min(limit-used,count);
                System.Buffer.BlockCopy(data,offset,output,used,n);
                used+=n;offset+=n;count-=n;
                if(used==limit)Drain();
            }
        }
        protected override void Dispose(bool disposing){
            // An abort must close a blocked pipe immediately, without sending
            // any buffered tail. All successful protocol writes flush explicitly.
            if(disposing)pipe.Dispose();
            base.Dispose(disposing);
        }
    }
    internal static SslStream AuthenticateData(Stream pipe,bool server,X509Certificate2 own,string expected){
        var data=new DataPipeStream(pipe);
        var tls=Authenticate(data,server,own,expected);
        data.Ready=true;
        return tls;
    }
    internal static SslStream LanStream(bool receive,string role){
        if (!Lan || receive != Peer) throw new AuthenticationException(UiText.Get("未配置此电脑的文件传输。"));
        var own=identity.Value;
        if(!Pinned(own,receive?profile.ClientPin:profile.ServerPin))throw new AuthenticationException(UiText.Get("本机键鼠证书不匹配。"));
        Stream stream=null;
        try{
            if(receive){
                var p=ListenLan(role);stream=p;
                p.WaitForConnection();
            }else{
                var p=new NamedPipeClientStream(profile.Client,NameFor(role),PipeDirection.InOut,PipeOptions.Asynchronous,TokenImpersonationLevel.Identification);
                stream=p;p.Connect(3500);
            }
            // Handshakes and the full-duplex control connection stay unbuffered.
            string expected=receive?profile.ServerPin:profile.ClientPin;
            return role=="data" ? AuthenticateData(stream,receive,own,expected)
                                : Authenticate(stream,receive,own,expected);
        }catch{if(stream!=null)stream.Dispose();throw;}
    }
}
