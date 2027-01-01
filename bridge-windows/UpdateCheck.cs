// SPDX-FileCopyrightText: 2027 DeskTwirl contributors
// SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
#if !BRIDGE_ISOLATED_TEST
#error Must be built as an isolated test
#endif
using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
internal static partial class Pair {
    public static class UpdateChecks {
        static void Reject(Action test){
            try{test();}catch(InvalidDataException){return;}
            throw new Exception("Expected refusal");
        }
        static void CheckRelease(string tag,bool assets,bool newer){
            string file="DeskTwirl-"+tag.Substring(1)+"-x64.zip";
            string list=assets?string.Join(",",new[]{"",".sha256",".sig"}.Select(x=>
                "{\"state\":\"uploaded\",\"name\":\""+file+x+"\"}")):"";
            string json="{\"tag_name\":\""+tag+"\",\"draft\":false,\"prerelease\":false,\"assets\":["+list+"]}";
            bool complete;
            var v=Updates.ReadRelease(Encoding.UTF8.GetBytes(json),out complete);
            Require(complete==assets && ((v>new Version(1,7,0))==newer),"release classification");
        }
        public static int Main(string[] args){
            foreach(var name in UiText.Codes){
                var map=UiText.Build(name);
                Require(map.Count>=430,"Incomplete dictionary");
                foreach(var row in map){
                    Require(!string.IsNullOrWhiteSpace(row.Value) &&
                       Regex.Matches(row.Key,@"%\d").Cast<Match>().Select(x=>x.Value).OrderBy(x=>x)
                       .SequenceEqual(Regex.Matches(row.Value,@"%\d").Cast<Match>().Select(x=>x.Value).OrderBy(x=>x)),"Translation placeholders");
                }
                Console.WriteLine("PASS language "+name+" entries="+map.Count);
            }
            Require(UiText.Resolve("auto","zh-HK")=="zh-TW" && UiText.Resolve("auto","zh-CN")=="zh-CN" &&
              UiText.Resolve("auto","ja-JP")=="ja" && UiText.Resolve("auto","ko-KR")=="ko" &&
              UiText.Resolve("auto","fr-FR")=="en" && UiText.Resolve("en","zh-CN")=="en","locale");
            CheckRelease("v1.5.0",false,false);
            CheckRelease("v1.7.0",true,false);
            CheckRelease("v1.10.0",false,true);
            CheckRelease("v1.10.0",true,true);
            foreach(string bad in new[]{"1.2","v1.2.3","1.7.0-preview","1.2.3/..","01.2.3","1.2.3.4","-1.2.3"})
                Reject(()=>UpdatePackage.Parse(bad));
            foreach(string bad in new[]{"http://github.com/","https://github.com.test/","https://a@github.com/","https://github.com:8081/"})
                Require(!Updates.IsTrusted(new Uri(bad)),"unexpected origin");
            Reject(()=>UpdatePackage.Authenticate(new byte[1],new byte[384]));
            using(var ms=new MemoryStream()){
                using(var zip=new ZipArchive(ms,ZipArchiveMode.Create,true)){
                    using(var f=zip.CreateEntry("../escape.exe").Open())f.WriteByte(1);
                }
                Reject(()=>UpdatePackage.Unpack(ms.ToArray()));
            }
            Console.WriteLine("PASS system locale, updates, version order, origins, signature and archive checks");
            if(args.Length>0 && args[0]=="--online"){
                bool complete;
                var v=Updates.ReadRelease(Updates.Fetch("https://api.github.com/repos/501hahaha/DeskTwirl/releases/latest",1048576,false),out complete);
                Console.WriteLine("GitHub latest "+v+" signed assets present="+complete);
                if(args.Length>1){
                    Require(complete && v==UpdatePackage.Parse(args[1]),"published release");
                    string url="https://github.com/501hahaha/DeskTwirl/releases/download/v"+v+"/"+Updates.FileName(v);
                    var bytes=Updates.Fetch(url,UpdatePackage.MaxBytes,false);
                    var signature=Updates.Fetch(url+".sig",384,false);
                    var checksum=Encoding.ASCII.GetString(Updates.Fetch(url+".sha256",1024,false)).Trim();
                    using(var h=SHA256.Create())Require(string.Equals(checksum,Hex(h.ComputeHash(bytes))+"  "+Updates.FileName(v),StringComparison.OrdinalIgnoreCase),"hash");
                    Verify(bytes,signature);
                }
            }else if(args.Length>0)Verify(File.ReadAllBytes(args[0]),File.ReadAllBytes(args[0]+".sig"));
            return 0;
        }
        static void Verify(byte[] bytes,byte[] sig){
            UpdatePackage.Authenticate(bytes,sig);
            var files=UpdatePackage.Unpack(bytes);
            Require(files.ContainsKey("DeskTwirl.exe")&&!files.ContainsKey("lan.pair"),"payload");
            bytes[0]^=1;
            Reject(()=>UpdatePackage.Authenticate(bytes,sig));
            Console.WriteLine("PASS signed ZIP and tamper rejection, files="+files.Count);
        }
    }
}
