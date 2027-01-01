// SPDX-FileCopyrightText: 2026-2027 Windows fork contributors
// SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
using System;
using System.IO;
using System.IO.Pipes;
using System.Threading;
using System.Text;
using System.Security.Principal;
internal static partial class Pair {
  public static class TlsCheck {
    public static int Main(){try{return Check();}catch(Exception ex){Console.WriteLine(ex.GetType().Name+" "+ex.HResult+" "+ex.StackTrace);return 4;}}
  }
  static int Check(){
    string pipe="BridgeTest"+Guid.NewGuid().ToString("N");
    using(var cert=LoadIdentity()){
      Console.WriteLine("Identity "+cert.NotAfter+" has key "+cert.HasPrivateKey);
      var pin=Pin(cert);
      Exception error=null;
      var th=new Thread(()=>{
        try{
          using(var server=new NamedPipeServerStream(pipe,PipeDirection.InOut,1,PipeTransmissionMode.Byte,PipeOptions.Asynchronous,131072,131072)){
            server.WaitForConnection();
            using(var s=Authenticate(server,true,cert,pin)){
              int value=s.ReadByte();s.WriteByte((byte)(value+1));s.Flush();
              server.WaitForPipeDrain();
            }
          }
        }catch(Exception ex){error=ex;Console.WriteLine("server "+ex);}
      });
      th.Start();
      using(var client=new NamedPipeClientStream(".",pipe,PipeDirection.InOut,PipeOptions.Asynchronous,TokenImpersonationLevel.Identification)){
        client.Connect(4000);
        using(var c=Authenticate(client,false,cert,pin)){c.WriteByte(41);c.Flush();if(c.ReadByte()!=42)throw new IOException("bad echo");}
      }
      if(!th.Join(3000)||error!=null)return 1;
      if(Pinned(cert,new string('0',64)))return 2;
      Console.WriteLine("mTLS, duplex data and pin mismatch test passed");return 0;
    }
  }
}
