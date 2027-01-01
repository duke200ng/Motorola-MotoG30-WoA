using System;
using System.Collections.Generic;
using System.IO;
using System.Security.Cryptography;
using System.Text;

public static class Delta
{
    const int Win = 16, Keep = 8;

    public static string Hash(byte[] d)
    {
        using (SHA256 s = SHA256.Create()) return BitConverter.ToString(s.ComputeHash(d)).Replace("-", "").ToLowerInvariant();
    }

    static ulong Key(byte[] d, int i) { return BitConverter.ToUInt64(d, i) * 0x9E3779B97F4A7C15UL ^ BitConverter.ToUInt64(d, i + 8); }

    static int Run(byte[] a, int i, byte[] b, int j)
    {
        int n = 0;
        while (i + n < a.Length && j + n < b.Length && a[i + n] == b[j + n]) n++;
        return n;
    }

    static void Data(List<string> ops, byte[] n, int from, int to)
    {
        if (to > from) ops.Add("D " + BitConverter.ToString(n, from, to - from).Replace("-", ""));
    }

    public static string[] Make(byte[] o, byte[] n)
    {
        Dictionary<ulong, int> at = new Dictionary<ulong, int>();
        for (int i = 0; i + Win <= o.Length; i += 4) { ulong k = Key(o, i); if (!at.ContainsKey(k)) at[k] = i; }
        List<string> ops = new List<string>();
        int pos = 0, lit = 0; long shift = 0;
        while (pos < n.Length)
        {
            int src = -1, len = 0; long s = pos + shift;
            if (s >= 0 && s < o.Length) { int r = Run(o, (int)s, n, pos); if (r >= Keep || pos + r == n.Length && r > 0) { src = (int)s; len = r; } }
            if (len < 64 && pos + Win <= n.Length)
            {
                int c;
                if (at.TryGetValue(Key(n, pos), out c)) { int r = Run(o, c, n, pos); if (r >= Win && r > len * 4) { src = c; len = r; } }
            }
            if (src < 0) { pos++; continue; }
            Data(ops, n, lit, pos);
            ops.Add("C " + src + " " + len);
            shift = (long)src - pos; pos += len; lit = pos;
        }
        Data(ops, n, lit, n.Length);
        return ops.ToArray();
    }

    public static string[] MakeText(byte[] o, byte[] n)
    {
        string[] ops = Make(o, n);
        for (int i = 0; i < ops.Length; i++) if (ops[i][0] == 'D') ops[i] = "T " + Encoding.GetEncoding(28591).GetString(Apply(o, new string[] { ops[i] }));
        return ops;
    }

    public static byte[] Apply(byte[] o, string[] ops)
    {
        MemoryStream m = new MemoryStream();
        foreach (string op in ops)
        {
            if (op.StartsWith("T ")) { byte[] t = Encoding.GetEncoding(28591).GetBytes(op.Substring(2)); m.Write(t, 0, t.Length); continue; }
            string[] p = op.Split(' ');
            if (p[0] == "C") m.Write(o, int.Parse(p[1]), int.Parse(p[2]));
            else if (p[0] == "D") for (int i = 0; i < p[1].Length; i += 2) m.WriteByte(Convert.ToByte(p[1].Substring(i, 2), 16));
            else throw new InvalidDataException("unknown step " + p[0]);
        }
        return m.ToArray();
    }

    public static byte[] Unsign(byte[] src)
    {
        byte[] d = (byte[])src.Clone();
        int pe = BitConverter.ToInt32(d, 60), opt = pe + 24, dir = opt + (BitConverter.ToUInt16(d, opt) == 0x20B ? 112 : 96) + 32;
        int off = BitConverter.ToInt32(d, dir);
        if (off > 0) Array.Resize(ref d, off);
        Array.Clear(d, dir, 8); Array.Clear(d, opt + 64, 4);
        uint sum = 0;
        for (int i = 0; i < d.Length; i += 2) { sum += (uint)(d[i] | (i + 1 < d.Length ? d[i + 1] << 8 : 0)); sum = (sum & 0xFFFF) + (sum >> 16); }
        sum = (sum & 0xFFFF) + (sum >> 16);
        BitConverter.GetBytes(sum + (uint)d.Length).CopyTo(d, opt + 64);
        return d;
    }

    public static string[] Lines(byte[] d)
    {
        bool wide = d.Length > 1 && d[0] == 0xFF && d[1] == 0xFE;
        string t = wide ? Encoding.Unicode.GetString(d, 2, d.Length - 2) : Encoding.GetEncoding(28591).GetString(d);
        return t.Replace("\r", "").TrimEnd('\n').Split('\n');
    }

    public static byte[] Join(string[] l) { return Encoding.GetEncoding(28591).GetBytes(string.Join("\r\n", l) + "\r\n"); }

    public static string[] MakeLines(string[] a, string[] b)
    {
        int[,] t = new int[a.Length + 1, b.Length + 1];
        for (int i = a.Length - 1; i >= 0; i--) for (int j = b.Length - 1; j >= 0; j--)
            t[i, j] = a[i] == b[j] ? t[i + 1, j + 1] + 1 : Math.Max(t[i + 1, j], t[i, j + 1]);
        List<string> ops = new List<string>(); int x = 0, y = 0, from = -1;
        while (y < b.Length)
        {
            if (x < a.Length && a[x] == b[y]) { if (from < 0) from = x; x++; y++; continue; }
            if (from >= 0) { ops.Add("C " + from + " " + (x - from)); from = -1; }
            if (x < a.Length && t[x + 1, y] >= t[x, y + 1]) x++; else ops.Add("A " + b[y++]);
        }
        if (from >= 0) ops.Add("C " + from + " " + (x - from));
        return ops.ToArray();
    }

    public static string[] ApplyLines(string[] a, string[] ops)
    {
        List<string> r = new List<string>();
        foreach (string op in ops)
        {
            if (op.StartsWith("A ")) { r.Add(op.Substring(2)); continue; }
            string[] p = op.Split(' '); int s = int.Parse(p[1]), n = int.Parse(p[2]);
            for (int i = 0; i < n; i++) r.Add(a[s + i]);
        }
        return r.ToArray();
    }
}
