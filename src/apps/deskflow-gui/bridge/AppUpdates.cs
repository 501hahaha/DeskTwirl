// SPDX-FileCopyrightText: 2027 DeskTwirl contributors
// SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
using System;
using System.Collections.Generic;
using System.IO;
using System.Net;
using System.Reflection;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
using System.Web.Script.Serialization;
using Microsoft.Win32;

internal static partial class Pair {
    static class Updates {
        const string Repo="501hahaha/DeskTwirl";
        const string Endpoint="https://api.github.com/repos/"+Repo+"/releases/latest";
        const string Settings=@"HKEY_CURRENT_USER\Software\DeskflowBridge\Interface";
        static readonly object gate=new object();
        static readonly Version installed=UpdatePackage.Parse(Assembly.GetExecutingAssembly().GetName().Version.ToString(3));
        static Version latest;
        static string state="idle",message="";
        static int percent;
        internal static bool Automatic {
            get{return Convert.ToString(Registry.GetValue(Settings,"CheckAtStartup",0))=="1";}
            set{Registry.SetValue(Settings,"CheckAtStartup",value?1:0,RegistryValueKind.DWord);}
        }
        internal static string Status(){
            lock(gate)return state+"|"+percent+"|"+message;
        }
        static void Set(string next,string key,string suffix=""){
            lock(gate){state=next;message=UiText.Get(key)+suffix;percent=0;}
        }
        internal static bool IsTrusted(Uri url){
            return url.IsAbsoluteUri && url.Scheme==Uri.UriSchemeHttps && url.IsDefaultPort &&
                url.UserInfo=="" && (url.Host=="github.com" || url.Host=="api.github.com" ||
                url.Host=="release-assets.githubusercontent.com" || url.Host=="objects.githubusercontent.com");
        }
        internal static byte[] Fetch(string address,int limit,bool progress){
            // The Framework compiler targets the old CLR defaults unless explicitly set.
            ServicePointManager.SecurityProtocol=SecurityProtocolType.Tls12;
            var url=new Uri(address);
            for(int redirect=0;redirect<5;redirect++){
                if(!IsTrusted(url))throw new InvalidDataException("Update origin");
                var request=(HttpWebRequest)WebRequest.Create(url);
                request.Method="GET";request.AllowAutoRedirect=false;
                request.Timeout=20000;request.ReadWriteTimeout=30000;
                request.UserAgent="DeskTwirl-Updater";
                using(var response=(HttpWebResponse)request.GetResponse()){
                    int code=(int)response.StatusCode;
                    if(code==301 || code==302 || code==307 || code==308){
                        url=new Uri(url,response.Headers[HttpResponseHeader.Location]);continue;
                    }
                    if(code!=200 || response.ContentLength>limit)throw new InvalidDataException("Update response");
                    using(var input=response.GetResponseStream())
                    using(var output=new MemoryStream()){
                        var block=new byte[65536];
                        for(;;){
                            int n=input.Read(block,0,block.Length);
                            if(n==0)break;
                            if(output.Length+n>limit)throw new InvalidDataException("Size");
                            output.Write(block,0,n);
                            if(progress && response.ContentLength>0)lock(gate)percent=(int)(100*output.Length/response.ContentLength);
                        }
                        if(response.ContentLength>=0 && output.Length!=response.ContentLength)throw new EndOfStreamException();
                        return output.ToArray();
                    }
                }
            }
            throw new InvalidDataException("Redirects");
        }
        internal static string FileName(Version version){return "DeskTwirl-"+version+"-x64.zip";}
        internal static Version ReadRelease(byte[] data,out bool complete){
            var serializer=new JavaScriptSerializer{MaxJsonLength=1048576,RecursionLimit=24};
            var json=serializer.Deserialize<Dictionary<string,object>>(Encoding.UTF8.GetString(data));
            string tag=(string)json["tag_name"];
            if(!tag.StartsWith("v",StringComparison.Ordinal) || (bool)json["draft"] || (bool)json["prerelease"])
                throw new InvalidDataException("Not a release");
            var v=UpdatePackage.Parse(tag.Substring(1));
            var names=new HashSet<string>(StringComparer.Ordinal);
            foreach(Dictionary<string,object> asset in (System.Collections.IEnumerable)json["assets"])
                if((string)asset["state"]=="uploaded")names.Add((string)asset["name"]);
            string name=FileName(v);
            complete=names.Contains(name)&&names.Contains(name+".sig")&&names.Contains(name+".sha256");
            return v;
        }
        internal static void Check(bool startup){
            lock(gate){
                if(state=="download"||state=="check"||state=="verify"||state=="ready"||exiting)return;
                if(startup && (state!="idle"||flight!=null||!Automatic))return;
                Set("check","检查中…");
            }
            Bg(()=>{
                try{
                    bool complete;
                    var v=ReadRelease(Fetch(Endpoint,1048576,false),out complete);
                    if(v<=installed){Set("done","当前已是最新版本。");return;}
                    if(!complete){Set("done","该版本仅提供源码，请查看发布说明。");return;}
                    latest=v;
                    Set("available","发现新版本 ",v.ToString());
                    if(startup)notice=UiText.Get("软件更新")+"\n"+UiText.Get("发现新版本 ")+v;
                }catch(Exception){Set("error","无法检查更新，请检查网络或稍后重试。");}
            },System.Threading.ThreadPriority.BelowNormal);
        }
        internal static void Download(){
            Version v;
            lock(gate){
                if(state!="available")return;
                v=latest;Set("download","正在下载…");
            }
            Bg(()=>{
                try{
                    string link="https://github.com/"+Repo+"/releases/download/v"+v+"/"+FileName(v);
                    string checksum=Encoding.ASCII.GetString(Fetch(link+".sha256",1024,false)).Trim();
                    byte[] signature=Fetch(link+".sig",384,false);
                    byte[] zip=Fetch(link,UpdatePackage.MaxBytes,true);
                    Set("verify","正在验证更新包…");
                    using(var sha=SHA256.Create()){
                        string hash=Hex(sha.ComputeHash(zip));
                        if(!String.Equals(checksum,hash+"  "+FileName(v),StringComparison.OrdinalIgnoreCase))
                            throw new InvalidDataException("Checksum");
                    }
                    UpdatePackage.Authenticate(zip,signature);
                    UpdatePackage.Unpack(zip);
                    var dir=UpdatePackage.Folder(v);
                    Directory.CreateDirectory(dir);
                    File.WriteAllBytes(Path.Combine(dir,"package.zip"),zip);
                    File.WriteAllBytes(Path.Combine(dir,"package.sig"),signature);
                    string service=UpdatePackage.ServiceDir();
                    if(service!=null && !File.Exists(Path.Combine(service,UpdatePackage.ServiceHelper))){
                        Set("error","请从发布页获取适用于此安装的更新。");return;
                    }
                    Set("ready","更新包验证通过。",service==null?"":"\n"+UiText.Get("需要管理员确认以更新 Windows 服务。"));
                }catch(Exception){
                    lock(gate)Set("error",state=="verify"?"更新包验证失败，已停止安装。":"下载失败，请稍后重试。");
                }
            },System.Threading.ThreadPriority.BelowNormal);
        }
        internal static bool Install(){
            lock(gate){
                if(state!="ready" || flight!=null || exiting)return false;
                UpdatePackage.Launch(latest);
                exiting=true;
                return true;
            }
        }
    }
}
