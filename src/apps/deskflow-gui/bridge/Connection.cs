// SPDX-FileCopyrightText: 2026-2027 Windows fork contributors
// SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
using System;
using System.IO;
internal static partial class Pair {
    const int Protocol=0x44504631;
    static T Exclusive<T>(Func<T> action) {
        Directory.CreateDirectory(Home);
        FileStream held;
        try { held=new FileStream(Path.Combine(Home,"transfer.lock"),FileMode.OpenOrCreate,FileAccess.Write,FileShare.None); }
        catch(IOException){throw new InvalidOperationException(UiText.Get("正在传输其他批次，请稍后再试。"));}
        using(held) return action();
    }
}
