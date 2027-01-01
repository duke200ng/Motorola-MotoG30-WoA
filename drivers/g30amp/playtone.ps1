param([string]$Match = 'Aqstic', [double]$Db = -40, [int]$Seconds = 5)
if ($Db -gt -4) { $Db = -4 }; if ($Seconds -gt 10) { $Seconds = 10 }
Add-Type -TypeDefinition @'
using System; using System.Collections.Generic; using System.Diagnostics; using System.Runtime.InteropServices; using System.Threading;
public static class CapTone {
  [ComImport, Guid("BCDE0395-E52F-467C-8E3D-C4579291692E")] class Enumerator { }
  [ComImport, Guid("A95664D2-9614-4F35-A746-DE8DB63617E6"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface IEnum { [PreserveSig] int EnumAudioEndpoints(int flow, int mask, out IColl c); }
  [ComImport, Guid("0BD7A1BE-7A1A-44DB-8397-CC5392387B5E"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface IColl { [PreserveSig] int GetCount(out int n); [PreserveSig] int Item(int i, out IDev d); }
  [ComImport, Guid("D666063F-1587-4E43-81F1-B948E807363F"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface IDev { [PreserveSig] int Activate(ref Guid iid, int ctx, IntPtr p, [MarshalAs(UnmanagedType.IUnknown)] out object o); [PreserveSig] int OpenPropertyStore(int access, out IProps p); }
  [ComImport, Guid("886D8EEB-8CF2-4446-8D02-CDBA1DBDCF99"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface IProps { [PreserveSig] int GetCount(out int n); [PreserveSig] int GetAt(int i, out Key k); [PreserveSig] int GetValue(ref Key k, out Var v); }
  [StructLayout(LayoutKind.Sequential, Pack = 4)] struct Key { public Guid F; public int Id; }
  [StructLayout(LayoutKind.Sequential)] struct Var { public short Vt, A, B, C; public IntPtr P, Q; }
  [ComImport, Guid("1CB9AD4C-DBFA-4C32-B178-C2F568A703B2"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface IClient {
    [PreserveSig] int Initialize(int mode, int flags, long dur, long period, IntPtr fmt, IntPtr session); [PreserveSig] int GetBufferSize(out int n); [PreserveSig] int GetStreamLatency(out long l); [PreserveSig] int GetCurrentPadding(out int n);
    [PreserveSig] int IsFormatSupported(int mode, IntPtr f, out IntPtr c); [PreserveSig] int GetMixFormat(out IntPtr f); [PreserveSig] int GetDevicePeriod(out long d, out long m); [PreserveSig] int Start(); [PreserveSig] int Stop(); [PreserveSig] int Reset(); [PreserveSig] int SetEventHandle(IntPtr h);
    [PreserveSig] int GetService(ref Guid iid, [MarshalAs(UnmanagedType.IUnknown)] out object o); }
  [ComImport, Guid("F294ACFC-3146-4483-A7BF-ADDCA7C260E2"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface IRender { [PreserveSig] int GetBuffer(int n, out IntPtr p); [PreserveSig] int ReleaseBuffer(int n, int flags); }
  [ComImport, Guid("CD63314F-3FBA-4A1B-812C-EF96358728E7"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface IClock { [PreserveSig] int GetFrequency(out ulong f); [PreserveSig] int GetPosition(out ulong p, out ulong q); }
  [ComImport, Guid("5CDF2C82-841E-4546-9722-0CF74078229A"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface IVol { [PreserveSig] int R1(IntPtr a); [PreserveSig] int R2(IntPtr a); [PreserveSig] int GetChannelCount(out int n); [PreserveSig] int S1(float a, IntPtr g); [PreserveSig] int S2(float a, IntPtr g);
    [PreserveSig] int GetDb(out float a); [PreserveSig] int GetScalar(out float a); [PreserveSig] int S3(int c, float a, IntPtr g); [PreserveSig] int S4(int c, float a, IntPtr g); [PreserveSig] int G3(int c, out float a); [PreserveSig] int G4(int c, out float a); [PreserveSig] int S5(int m, IntPtr g); [PreserveSig] int GetMute(out int m); }
  static void P(string s) { Console.WriteLine("   " + s); Console.Out.Flush(); }
  static bool Bad(string what, int hr) { if (hr >= 0) return false; P(string.Format("{0}: error 0x{1:X8}", what, hr)); return true; }
  static object Get(IDev d, string iid, string what) { Guid g = new Guid(iid); object o; return Bad(what, d.Activate(ref g, 23, IntPtr.Zero, out o)) ? null : o; }
  static object Svc(IClient c, string iid, string what) { Guid g = new Guid(iid); object o; return Bad(what, c.GetService(ref g, out o)) ? null : o; }
  static string Name(IDev d) { IProps p; Var v; Key k; k.F = new Guid("a45c254e-df1c-4efd-8020-67d146a850e0"); k.Id = 14; if (d.OpenPropertyStore(0, out p) < 0 || p.GetValue(ref k, out v) < 0 || v.Vt != 31) return "?"; return Marshal.PtrToStringUni(v.P); }
  public static int Run(string match, double db, int seconds) {
    IColl list; int n; IDev dev = null; IEnum e = (IEnum)new Enumerator();
    if (Bad("list of outputs", e.EnumAudioEndpoints(0, 1, out list)) || Bad("list of outputs", list.GetCount(out n))) return 2;
    for (int i = 0; i < n; i++) { IDev d; if (list.Item(i, out d) < 0) continue; string s = Name(d); bool hit = dev == null && s.IndexOf(match, StringComparison.OrdinalIgnoreCase) >= 0; P("output: " + s + (hit ? "  <- used" : "")); if (hit) dev = d; }
    if (dev == null) { P("this output is not in the list"); return 3; }
    IVol vol = (IVol)Get(dev, "5CDF2C82-841E-4546-9722-0CF74078229A", "volume control"); if (vol != null) { float s, d; int m, c; vol.GetScalar(out s); vol.GetDb(out d); vol.GetMute(out m); vol.GetChannelCount(out c); P(string.Format("Windows volume {0:0}% = {1:0.0} dB, mute {2}, {3} channels", s * 100, d, m, c)); }
    IClient cl = (IClient)Get(dev, "1CB9AD4C-DBFA-4C32-B178-C2F568A703B2", "audio client"); if (cl == null) return 4;
    IntPtr f; if (Bad("format", cl.GetMixFormat(out f))) return 4;
    int tag = Marshal.ReadInt16(f) & 0xFFFF, ch = Marshal.ReadInt16(f, 2), rate = Marshal.ReadInt32(f, 4), align = Marshal.ReadInt16(f, 12), bits = Marshal.ReadInt16(f, 14); if (tag == 0xFFFE) tag = Marshal.ReadInt16(f, 24) & 0xFFFF;
    long dp, mp; cl.GetDevicePeriod(out dp, out mp); P(string.Format("format {0} Hz, {1} channels, {2} bit {3}, period {4:0.0} ms", rate, ch, bits, tag == 3 ? "float" : "integer", dp / 10000.0));
    if (!(tag == 3 && bits == 32) && !(tag == 1 && (bits == 16 || bits == 32))) { P("format not handled by this test"); return 5; }
    if (Bad("open the stream", cl.Initialize(0, 0, 2000000, 0, f, IntPtr.Zero))) return 6;
    int buf; cl.GetBufferSize(out buf); long lat; cl.GetStreamLatency(out lat); P(string.Format("stream open, buffer {0} samples, latency {1:0.0} ms", buf, lat / 10000.0));
    IRender r = (IRender)Svc(cl, "F294ACFC-3146-4483-A7BF-ADDCA7C260E2", "sample writer"); IClock k = (IClock)Svc(cl, "CD63314F-3FBA-4A1B-812C-EF96358728E7", "position"); if (r == null || k == null) return 7;
    long total = (long)rate * seconds, sent = 0; int fade = rate / 20; double peak = Math.Pow(10, Math.Min(db, -4) / 20); float[] fl = new float[buf * ch]; int[] it = new int[buf * ch]; short[] st = new short[buf * ch]; double top = 0;
    Stopwatch w = new Stopwatch(); bool run = false; ulong fr, p0 = 0, q0 = 0, p = 0, q = 0, pe = 0, qe = 0; k.GetFrequency(out fr); double said = 0; int hr;
    while (true) {
      int pad; if (Bad("fill level", cl.GetCurrentPadding(out pad))) return 8;
      int free = (int)Math.Min(buf - pad, total - sent);
      if (free > 0) {
        IntPtr b; if (Bad("write samples", r.GetBuffer(free, out b))) return 8;
        for (int i = 0; i < free; i++) { long t = sent + i; double g = Math.Min(1.0, Math.Min((double)t / fade, (double)(total - 1 - t) / fade)), v = peak * g * Math.Sin(2 * Math.PI * 1000 * t / rate); if (Math.Abs(v) > top) top = Math.Abs(v); for (int c = 0; c < ch; c++) { fl[i * ch + c] = (float)v; it[i * ch + c] = (int)(v * 2147483647.0); st[i * ch + c] = (short)(v * 32767); } }
        if (tag == 3) Marshal.Copy(fl, 0, b, free * ch); else if (bits == 32) Marshal.Copy(it, 0, b, free * ch); else Marshal.Copy(st, 0, b, free * ch);
        if (Bad("write samples", r.ReleaseBuffer(free, 0))) return 8; sent += free;
      }
      if (!run) { hr = cl.Start(); if (Bad("start", hr)) return 9; run = true; w.Start(); P("started"); }
      k.GetPosition(out p, out q); if (p0 == 0 && p > 0) { p0 = p; q0 = q; P(string.Format("first samples played after {0} ms", w.ElapsedMilliseconds)); }
      if (sent < total && p > 0) { pe = p; qe = q; }
      if (w.Elapsed.TotalSeconds >= said + 1) { said++; P(string.Format("{0:0} s: sent {1}, played {2:0}", said, sent, (double)p / fr * rate)); }
      if (sent >= total && (pad == 0 || (double)p / fr * rate >= total)) break;
      if (w.Elapsed.TotalSeconds > seconds + 4) { P("the output does not take the samples in time"); break; }
      Thread.Sleep(10);
    }
    Thread.Sleep(300); k.GetPosition(out p, out q); cl.Stop();
    double played = (double)p / fr * rate, speed = qe > q0 ? ((double)(pe - p0) / fr) / ((qe - q0) / 1e7) : 0;
    P(string.Format("sent {0} samples, played {1:0}, speed {2:0.000} of normal, highest peak {3:0.0} dB", sent, played, speed, 20 * Math.Log10(Math.Max(top, 1e-9))));
    return (sent == total && played >= total * 0.98 && speed > 0.97 && speed < 1.03) ? 0 : 10;
  }
}
'@
try { $c = [CapTone]::Run($Match, $Db, $Seconds) } catch { "   test failed: $($_.Exception.Message)"; $c = 99 }
"   code $c"; exit $c
