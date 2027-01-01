// SPDX-FileCopyrightText: 2027 DeskTwirl contributors
// SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
using System;
using System.Collections.Generic;
using System.Globalization;
using System.Text;
using Microsoft.Win32;

// The Qt UI and the STA file agent share one catalogue. Never translate wire
// fields, job identifiers, persistent folder names or text supplied by users.
internal static partial class UiText {
    const string Settings=@"HKEY_CURRENT_USER\Software\DeskflowBridge\Interface";
    internal static readonly string[] Codes={"zh-CN","zh-TW","en","ja","ko"};
    internal static readonly string Preference=Read();
    internal static readonly string Language=Resolve(Preference,WindowsLanguage());
    static readonly Dictionary<string,string> Captions=Build(Language);

    [System.Runtime.InteropServices.DllImport("kernel32.dll")]
    static extern ushort GetUserDefaultUILanguage();
    static string WindowsLanguage(){
        // The Framework may choose its own resource fallback language on this PC.
        try{return CultureInfo.GetCultureInfo((int)GetUserDefaultUILanguage()).Name;}
        catch(CultureNotFoundException){return CultureInfo.CurrentUICulture.Name;}
    }

    internal static string Read(){
        string[] args=Environment.GetCommandLineArgs();
        if(args.Length>1 && args[1]=="--preview"){
            foreach(string arg in args)if(arg.StartsWith("--language="))return arg.Substring(11);
            return "zh-CN";
        }
#if BRIDGE_ISOLATED_TEST
        return "zh-CN";
#else
        string pref=Registry.GetValue(Settings,"Language","auto") as string;
        return Array.IndexOf(Codes,pref)>=0?pref:"auto";
#endif
    }
    internal static string Resolve(string pref,string system){
        if(Array.IndexOf(Codes,pref)>=0)return pref;
        string code=system.ToLowerInvariant();
        if(code.StartsWith("zh"))return code.Contains("hant")||code.EndsWith("-tw")||code.EndsWith("-hk")||code.EndsWith("-mo")?"zh-TW":"zh-CN";
        if(code.StartsWith("ja"))return "ja";
        if(code.StartsWith("ko"))return "ko";
        return "en";
    }
    internal static void Save(string pref){
        if(pref!="auto" && Array.IndexOf(Codes,pref)<0)throw new ArgumentException("language");
        Registry.SetValue(Settings,"Language",pref,RegistryValueKind.String);
    }
    internal static Dictionary<string,string> Build(string code){
        int column=Array.IndexOf(Codes,code);
        var map=new Dictionary<string,string>(StringComparer.Ordinal);
        foreach(var row in Catalog())map.Add(row[0],row[column]);
        return map;
    }
    internal static string Get(string key){
        string translated;
        return Captions.TryGetValue(key,out translated)?translated:key;
    }
    internal static string Export(){
        var text=new StringBuilder(Language);
        foreach(var pair in Captions)
            text.Append('\n').Append(pair.Key.Replace("\n","\\n")).Append('\t').Append(pair.Value.Replace("\n","\\n"));
        return text.ToString();
    }
}
