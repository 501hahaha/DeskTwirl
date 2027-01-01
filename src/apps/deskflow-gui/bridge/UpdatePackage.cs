// SPDX-FileCopyrightText: 2027 DeskTwirl contributors
// SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Reflection;
using System.Security.Cryptography;
using System.ServiceProcess;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;
using Microsoft.Win32;

internal static class UpdatePackage {
    const string PublicKey="<RSAKeyValue><Modulus>l9yBY99w7S+8cbipaczoqhQmyih+UfMNiyZo1WgyLtSXKhM8W3cawlnaKNWCN5nNDgseyvLvMf+jRpfKVJFLRioNARScDGS4OVjXwZxWCXGBir6F1tzAyipMQqWr+z182FkhECxHZzgK1TBfajiGuI0Ph+Xho7yYYKp8HMxjyHieEbGMrldnuR2HE94jpry+6q1whhWNfNEixl/2logTrowsRotvICT31aO/E/w0Olqajz6ETc20uXif9tLbq+z5gGpBZpJKfrkXwNzcuKZB/0KD3NCd70KIaupj/rZFXsMqajsOKKywORCH8YU+WQMOeGR+emu6pIIdfj8BPmz+GA5Nc7xF462HntiiqBJ4LtzVG9m6xX7LnxWt5zCbesoZWPqH4KXSJ3tYqohSiK3Q8uoIXNS5VsVjh/OOv0qUSIOnoDJK1sbPCpQKX54XYYTrgNlz4Yyhqk2YjIWstsLU2KfaZtebqKo6YWRTpD0la7Y6R7J2t4ezknlvfDZLtY6d</Modulus><Exponent>AQAB</Exponent></RSAKeyValue>";
    internal const int MaxBytes=96*1024*1024;
    internal const string ServiceHelper="DeskTwirl.ServiceUpdate.exe";
    static readonly string[] Core={"deskflow-server.exe","deskflow-client.exe","deskflow-daemon.exe"};
    static readonly string[] Libraries={"Qt6Core.dll","Qt6Gui.dll","Qt6Network.dll","Qt6Svg.dll","Qt6Widgets.dll","libcrypto-3-x64.dll","libssl-3-x64.dll"};
    static readonly HashSet<string> Allowed=new HashSet<string>(Core.Concat(Libraries).Concat(new[]{
        "DeskTwirl.exe","DeskTwirl.exe.config","DeskflowUI.dll","LICENSE","LICENSE_EXCEPTION","NOTICE.md","OpenSSL-LICENSE.txt",
        "README.md","SECURITY.md","THIRD-PARTY.txt","sha256.csv","iconengines/qsvgicon.dll","imageformats/qico.dll",
        "imageformats/qjpeg.dll","imageformats/qsvg.dll","networkinformation/qnetworklistmanager.dll","platforms/qwindows.dll",
        "styles/qmodernwindowsstyle.dll","tls/qcertonlybackend.dll","tls/qopensslbackend.dll","tls/qschannelbackend.dll",
        "LICENSES/GPL-2.0-only.txt","LICENSES/LGPL-2.1-only.txt","LICENSES/LicenseRef-OpenSSL-Exception.txt","LICENSES/MIT.txt"
    }),StringComparer.Ordinal);
    internal static Version Parse(string s){
        Version v;
        if(s==null || !Regex.IsMatch(s,@"\A(0|[1-9]\d{0,4})\.(0|[1-9]\d{0,4})\.(0|[1-9]\d{0,4})\z") ||
           !Version.TryParse(s,out v) || v.ToString()!=s || Math.Max(v.Major,Math.Max(v.Minor,v.Build))>65535)
            throw new InvalidDataException("Invalid version");
        return v;
    }
    internal static string Folder(Version version){
        return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
            "DeskTwirl","Updates",version.ToString());
    }
    internal static string ServiceDir(){
        string path=Registry.GetValue(@"HKEY_LOCAL_MACHINE\SYSTEM\CurrentControlSet\Services\Deskflow","ImagePath","") as string;
        if(string.IsNullOrWhiteSpace(path))return null;
        path=path.Trim('"');
        if(!Path.IsPathRooted(path)||!string.Equals(Path.GetFileName(path),"deskflow-daemon.exe",StringComparison.OrdinalIgnoreCase))return null;
        string dir=Path.GetDirectoryName(path);
        return File.Exists(Path.Combine(dir,"BridgeService.ini"))?dir:null;
    }
    internal static byte[] ReadBounded(string path,int limit){
        using(var file=File.OpenRead(path)){
            if(file.Length<1 || file.Length>limit)throw new InvalidDataException("Size");
            var data=new byte[(int)file.Length];
            for(int pos=0;pos<data.Length;){
                int n=file.Read(data,pos,data.Length-pos);
                if(n==0)throw new EndOfStreamException();
                pos+=n;
            }
            return data;
        }
    }
    internal static void Authenticate(byte[] data,byte[] signature){
        using(var rsa=new RSACryptoServiceProvider(3072)){
            rsa.PersistKeyInCsp=false;
            rsa.FromXmlString(PublicKey);
            if(data.Length>MaxBytes || signature.Length!=384 || !rsa.VerifyData(data,"SHA256",signature))
                throw new InvalidDataException("Signature");
        }
    }
    internal static Dictionary<string,byte[]> Unpack(byte[] bytes){
        var files=new Dictionary<string,byte[]>(StringComparer.Ordinal);
        long remaining=192L*1024*1024;
        using(var zip=new ZipArchive(new MemoryStream(bytes,false),ZipArchiveMode.Read)){
            if(zip.Entries.Count!=Allowed.Count)throw new InvalidDataException("File count");
            foreach(var entry in zip.Entries){
                var name=entry.FullName.Replace('\\','/');
                if(!Allowed.Contains(name)||files.ContainsKey(name)||entry.Length<=0||entry.Length>remaining)
                    throw new InvalidDataException("Invalid entry");
                remaining-=entry.Length;
                using(var stream=entry.Open())
                using(var reader=new BinaryReader(stream)){
                    var content=reader.ReadBytes((int)entry.Length);
                    if(content.Length!=entry.Length || stream.ReadByte()!=-1)throw new InvalidDataException("Length");
                    files.Add(name,content);
                }
            }
        }
        return files;
    }
    internal static Dictionary<string,byte[]> Load(Version version){
        string dir=Folder(version);
        byte[] bytes=ReadBounded(Path.Combine(dir,"package.zip"),MaxBytes);
        Authenticate(bytes,ReadBounded(Path.Combine(dir,"package.sig"),384));
        return Unpack(bytes);
    }
    static Version Product(string file){
        var item=FileVersionInfo.GetVersionInfo(file);
        return new Version(item.FileMajorPart,item.FileMinorPart,item.FileBuildPart);
    }
    static void CheckPath(string path){
        if((File.GetAttributes(path)&FileAttributes.ReparsePoint)!=0)throw new IOException("Unexpected link");
    }
    // Write under the installation root only. Nothing from the downloaded
    // archive can select the root, service name, command line or destination list.
    sealed class Transaction {
        readonly string root,backup,stage;
        readonly List<string> applied=new List<string>();
        readonly List<string> names;
        internal Transaction(string dir,Dictionary<string,byte[]> files,Version version,bool service){
            root=dir;
            CheckPath(root);
            string tmp=Path.Combine(root,"DeskTwirl-Backup-"+DateTime.UtcNow.ToString("yyyyMMddHHmmss")+"-"+Guid.NewGuid().ToString("N"));
            backup=Path.Combine(tmp,"previous");
            stage=Path.Combine(tmp,"incoming");
            names=service?Core.Concat(Libraries.Where(n=>File.Exists(Path.Combine(dir,n)))).ToList():files.Keys.ToList();
            foreach(string name in names){
                var path=Path.Combine(stage,name);
                Directory.CreateDirectory(Path.GetDirectoryName(path));
                File.WriteAllBytes(path,files[name]);
                var target=Path.Combine(root,name);
                if(File.Exists(target)){
                    CheckPath(target);CheckPath(Path.GetDirectoryName(target));
                }
                if((Core.Contains(name)||name=="DeskTwirl.exe"||name=="DeskflowUI.dll") && Product(path)!=version)
                    throw new InvalidDataException("Version mismatch");
            }
        }
        internal void Replace(){
            foreach(string name in names){
                string target=Path.Combine(root,name), saved=Path.Combine(backup,name);
                Directory.CreateDirectory(Path.GetDirectoryName(target));
                CheckPath(Path.GetDirectoryName(target));
                Directory.CreateDirectory(Path.GetDirectoryName(saved));
                if(File.Exists(target))File.Replace(Path.Combine(stage,name),target,saved);
                else File.Move(Path.Combine(stage,name),target);
                applied.Add(name);
            }
        }
        internal void Restore(){
            applied.Reverse();
            foreach(string name in applied){
                string target=Path.Combine(root,name), saved=Path.Combine(backup,name);
                if(File.Exists(saved))File.Replace(saved,target,null);
                else File.Delete(target);
            }
        }
    }
    static void Stop(ServiceController svc){
        svc.Refresh();
        if(svc.Status==ServiceControllerStatus.Stopped)return;
        if(svc.Status!=ServiceControllerStatus.StopPending)svc.Stop();
        svc.WaitForStatus(ServiceControllerStatus.Stopped,TimeSpan.FromSeconds(35));
    }
    static void Start(ServiceController svc){
        svc.Start();
        svc.WaitForStatus(ServiceControllerStatus.Running,TimeSpan.FromSeconds(35));
        Thread.Sleep(1500);svc.Refresh();
        if(svc.Status!=ServiceControllerStatus.Running)throw new IOException("Service startup");
    }
    // This mode only runs from the administrator-installed copy. It never
    // loads Qt or executes an update script supplied by the user session.
    internal static int Service(string text){
        var v=Parse(text);
        var root=ServiceDir();
        if(root==null || !Assembly.GetExecutingAssembly().Location.Equals(Path.Combine(root,ServiceHelper),StringComparison.OrdinalIgnoreCase))
            return 2;
        var installed=Product(Path.Combine(root,"deskflow-daemon.exe"));
        if(v<=installed)return v==installed?0:3;
        var tx=new Transaction(root,Load(v),v,true);
        using(var svc=new ServiceController("Deskflow")){
            bool running=svc.Status==ServiceControllerStatus.Running;
            if(!running && svc.Status!=ServiceControllerStatus.Stopped)return 4;
            if(running)Stop(svc);
            try{
                tx.Replace();
                if(running)Start(svc);
            }catch{
                Stop(svc);
                tx.Restore();
                if(running)Start(svc);
                throw;
            }
        }
        return 0;
    }
    internal static void Launch(Version v){
        string root=AppDomain.CurrentDomain.BaseDirectory;
        string runner=Path.Combine(Folder(v),"Apply-"+Guid.NewGuid().ToString("N")+".exe");
        File.Copy(Assembly.GetExecutingAssembly().Location,runner);
        string args="--apply-update "+Process.GetCurrentProcess().Id+" "+v+" "+Convert.ToBase64String(Encoding.UTF8.GetBytes(root));
        Process.Start(new ProcessStartInfo(runner,args){UseShellExecute=false,WorkingDirectory=Folder(v)});
    }
    internal static int Apply(string[] args){
        var version=Parse(args[2]);
        string runner=Assembly.GetExecutingAssembly().Location;
        if(!Path.GetDirectoryName(runner).Equals(Folder(version),StringComparison.OrdinalIgnoreCase) ||
           !Regex.IsMatch(Path.GetFileName(runner),@"\AApply-[0-9a-f]{32}\.exe\z"))return 5;
        string root=Path.GetFullPath(Encoding.UTF8.GetString(Convert.FromBase64String(args[3])));
        string app=Path.Combine(root,"DeskTwirl.exe");
        if(root.StartsWith(@"\\")||!File.Exists(app)||Product(app)>=version)return 5;
        using(var sha=SHA256.Create()){
            if(!sha.ComputeHash(ReadBounded(app,MaxBytes)).SequenceEqual(sha.ComputeHash(ReadBounded(runner,MaxBytes))))return 5;
        }
        try{
            using(var parent=Process.GetProcessById(int.Parse(args[1]))){
                if(!parent.WaitForExit(20000))return 6;
            }
        }catch(ArgumentException){/* already shut down */}
        string result="--updated";
        try{
            var tx=new Transaction(root,Load(version),version,false);
            try{
                tx.Replace();
                string service=ServiceDir();
                if(service!=null && Product(Path.Combine(service,"deskflow-daemon.exe"))<version){
                    var helper=Path.Combine(service,ServiceHelper);
                    if(!File.Exists(helper))throw new FileNotFoundException();
                    using(var p=Process.Start(new ProcessStartInfo(helper,"--service-update "+version){
                        Verb="runas",UseShellExecute=true,WorkingDirectory=service,WindowStyle=ProcessWindowStyle.Hidden})){
                        p.WaitForExit();
                        if(p.ExitCode!=0)throw new IOException("Service update");
                    }
                }
            }catch{tx.Restore();throw;}
        }catch{result="--update-failed";}
        Process.Start(new ProcessStartInfo(app,result){UseShellExecute=false,WorkingDirectory=root});
        return result=="--updated"?0:7;
    }
}
