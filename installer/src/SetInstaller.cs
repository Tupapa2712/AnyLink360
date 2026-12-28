// SPDX-License-Identifier: GPL-3.0-or-later
// Instalacion de un conjunto entero desde la PC: o quedan todos los archivos nuevos o todos
// los de antes. Mismos pasos y mismos archivos (diario, copias, registro) que src\common\set_*.h,
// asi que el Manager y el plugin pueden deshacer lo que se corto aqui, y al reves. Si cambia un
// formato alli, hay que cambiarlo aqui. Sin ventanas: tests\installer lo prueba entero.
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using System.Text.Json;
using System.Text.RegularExpressions;

namespace AnyLink360Installer
{
    // ---- versiones (semver.h) -------------------------------------------------------------
    public enum UpdVerdict { Invalid, Newer, Same, Older, ChannelOff, TooOld }

    public sealed class SemVer
    {
        public readonly long[] Part = new long[3];
        public string Pre = "";

        public static SemVer Parse(string s)
        {
            var m = Regex.Match(s ?? "", @"^[ \t]*[vV]?([0-9]{1,5})\.([0-9]{1,5})(?:\.([0-9]{1,5}))?(?:-([0-9A-Za-z.\-]{1,31}))?(?:\+[^ \t\r\n]*)?[ \t\r\n]*\z",
                                RegexOptions.CultureInvariant);
            if (!m.Success) return null;
            var v = new SemVer { Pre = m.Groups[4].Value };
            for (int i = 0; i < 3; ++i)
            {
                v.Part[i] = m.Groups[i + 1].Success ? long.Parse(m.Groups[i + 1].Value) : 0;
                if (v.Part[i] > 65535) return null;
            }
            return v;
        }

        private static int CompareId(string a, string b)
        {
            bool ad = a.All(char.IsAsciiDigit), bd = b.All(char.IsAsciiDigit);
            if (ad != bd) return ad ? -1 : 1;
            if (ad)
            {
                a = a.TrimStart('0'); b = b.TrimStart('0');
                if (a.Length != b.Length) return a.Length < b.Length ? -1 : 1;
            }
            return Math.Sign(string.CompareOrdinal(a, b));
        }

        public static int Compare(SemVer a, SemVer b)
        {
            for (int i = 0; i < 3; ++i) if (a.Part[i] != b.Part[i]) return a.Part[i] < b.Part[i] ? -1 : 1;
            if (a.Pre == "" || b.Pre == "") return a.Pre == b.Pre ? 0 : a.Pre != "" ? -1 : 1;
            string[] p = a.Pre.Split('.'), q = b.Pre.Split('.');
            for (int i = 0; i < p.Length && i < q.Length; ++i)
            {
                int c = CompareId(p[i], q[i]);
                if (c != 0) return c;
            }
            return p.Length.CompareTo(q.Length);
        }

        // build_id empieza por AAAAMMDD-HHMM. 0 = no se sabe.
        public static int CompareBuild(string a, string b)
        {
            var re = new Regex(@"^[0-9]{8}-[0-9]{4}");
            if (!re.IsMatch(a ?? "") || !re.IsMatch(b ?? "")) return 0;
            return Math.Sign(string.CompareOrdinal(a.Substring(0, 13), b.Substring(0, 13)));
        }

        public static UpdVerdict Decide(string installed, string installedBuild, string offered, string offeredBuild,
                                        string minVersion, bool testChannel)
        {
            SemVer have = Parse(installed), want = Parse(offered);
            if (have == null || want == null) return UpdVerdict.Invalid;
            int c = Compare(want, have);
            if (c < 0) return UpdVerdict.Older;
            if (c == 0)
            {
                int b = CompareBuild(offeredBuild, installedBuild);
                if (b == 0) return UpdVerdict.Same;
                if (b < 0) return UpdVerdict.Older;
            }
            if (want.Pre != "" && !testChannel) return UpdVerdict.ChannelOff;
            if (!string.IsNullOrEmpty(minVersion))
            {
                SemVer least = Parse(minVersion);
                if (least == null) return UpdVerdict.Invalid;
                if (Compare(have, least) < 0) return UpdVerdict.TooOld;
            }
            return UpdVerdict.Newer;
        }

        // Tag mas alto de releases.atom que admite el canal, o null.
        public static string BestTag(string atom, bool testChannel)
        {
            string best = null;
            SemVer bv = null;
            foreach (Match m in Regex.Matches(atom ?? "", @"/releases/tag/([^""'<>&?# \r\n\t/]{1,39})"))
            {
                SemVer v = Parse(m.Groups[1].Value);
                if (v == null || (v.Pre != "" && !testChannel)) continue;
                if (bv == null || Compare(v, bv) > 0) { bv = v; best = m.Groups[1].Value; }
            }
            return best;
        }
    }

    // ---- tipo de hack (hack_detect.h) -----------------------------------------------------
    public enum HackConfidence { None, Conflict, Weak, Sure }

    public static class Hack
    {
        public const int Unknown = -1, Rgh = 0, Xe = 1, Pp = 2;
        // Las senales que puede ver la PC; las de lo que esta en marcha son solo del Manager.
        public const int FilePpLoader = 1 << 6, FileXeUnshackle = 1 << 7, IniHdd = 1 << 8, IniUsb = 1 << 9,
                         DiskRgh = 1 << 10, DiskXe = 1 << 11, DiskPp = 1 << 12;

        public static string Key(int k) { return k == Rgh ? "rgh" : k == Xe ? "xe" : k == Pp ? "pp" : "auto"; }
        public static int Parse(string v) { return v == "rgh" ? Rgh : v == "xe" ? Xe : v == "pp" ? Pp : Unknown; }

        public static int Detect(int s, out HackConfidence conf)
        {
            bool pp = (s & (FilePpLoader | DiskPp)) != 0, xe = (s & (FileXeUnshackle | DiskXe)) != 0, rgh = (s & DiskRgh) != 0;
            int kinds = (pp ? 1 : 0) + (xe ? 1 : 0) + (rgh ? 1 : 0);
            if (kinds > 0)
            {
                conf = kinds == 1 ? HackConfidence.Sure : HackConfidence.Conflict;
                return pp ? Pp : xe ? Xe : Rgh;
            }
            conf = (s & (IniHdd | IniUsb)) != 0 ? HackConfidence.Weak : HackConfidence.None;
            return (s & IniHdd) != 0 ? Rgh : (s & IniUsb) != 0 ? Xe : Unknown;
        }

        // Elegida a mano y lo detectado es otra cosa: aviso y segunda confirmacion.
        public static bool Mismatch(int found, HackConfidence conf, int manual)
        {
            return conf == HackConfidence.Conflict || (found != Unknown && found != manual);
        }

        public static string SignalText(int s)
        {
            var t = new List<string>();
            if ((s & FilePpLoader) != 0) t.Add("pploader");
            if ((s & FileXeUnshackle) != 0) t.Add("XeUnshackle");
            if ((s & IniHdd) != 0) t.Add("Hdd:\\launch.ini");
            if ((s & IniUsb) != 0) t.Add("Usb:\\launch.ini");
            if ((s & DiskRgh) != 0) t.Add("AnyLink RGH");
            if ((s & DiskXe) != 0) t.Add("AnyLink XE");
            if ((s & DiskPp) != 0) t.Add("AnyLink PP");
            return t.Count == 0 ? "-" : string.Join(", ", t);
        }
    }

    // ---- archivos de la consola -----------------------------------------------------------
    // Rutas como en set_rollback.h: "\x" es de la unidad de AnyLink; "Usb0:\x", de otra.
    // Un fallo que no permite saber si el archivo esta lanza IOException: no es "no existe".
    public abstract class SetFs
    {
        public abstract byte[] Read(string path);              // null = no existe
        public abstract bool Exists(string path);
        public abstract bool Write(string path, byte[] data);
        public abstract bool Rename(string from, string to);   // misma carpeta
        public abstract bool Remove(string path);
        public abstract bool MakeDir(string path);             // true si ya existe
        public abstract bool RemoveDir(string path);           // solo vacia
        public abstract List<string> Names(string dir, bool dirs);
        public virtual long FreeBytes() { return -1; }         // -1 = no se sabe
        public virtual bool Mounted(string path) { return false; }   // la unidad de "Usb0:\\..." esta puesta
    }

    public sealed class DiskFs : SetFs
    {
        private readonly string root;
        public DiskFs(string root) { this.root = root.TrimEnd('\\', '/'); }

        private string At(string path)
        {
            if (string.IsNullOrEmpty(path) || path[0] != '\\' || path.Contains("..")) throw new IOException(path);
            return root + path;
        }

        public override byte[] Read(string path)
        {
            string p = At(path);
            if (!File.Exists(p)) return null;
            try { return File.ReadAllBytes(p); }
            catch (UnauthorizedAccessException e) { throw new IOException(e.Message, e); }
        }
        public override bool Exists(string path) { return File.Exists(At(path)); }

        private static bool Try(Action a)
        {
            try { a(); return true; }
            catch (IOException) { return false; }
            catch (UnauthorizedAccessException) { return false; }
        }
        private static void Writable(string p) { if (File.Exists(p)) File.SetAttributes(p, FileAttributes.Normal); }

        public override bool Write(string path, byte[] data)
        {
            string p = At(path);
            return Try(() =>
            {
                Writable(p);
                using (var f = new FileStream(p, FileMode.Create, FileAccess.Write))
                {
                    f.Write(data, 0, data.Length);
                    f.Flush(true);           // que este en el disco antes de seguir con el paso siguiente
                }
            });
        }
        public override bool Rename(string from, string to) { return Try(() => File.Move(At(from), At(to), false)); }
        public override bool Remove(string path)
        {
            string p = At(path);
            return File.Exists(p) && Try(() => { Writable(p); File.Delete(p); });
        }
        public override bool MakeDir(string path) { return Try(() => Directory.CreateDirectory(At(path))); }
        public override bool RemoveDir(string path)
        {
            string p = At(path);
            return Directory.Exists(p) && Try(() => Directory.Delete(p, false));
        }
        public override List<string> Names(string dir, bool dirs)
        {
            var r = new List<string>();
            string p = At(dir);
            if (!Directory.Exists(p)) return r;
            Try(() => r.AddRange((dirs ? Directory.GetDirectories(p) : Directory.GetFiles(p)).Select(Path.GetFileName)));
            return r;
        }
        public override long FreeBytes()
        {
            try { return new DriveInfo(Path.GetPathRoot(Path.GetFullPath(root + "\\"))).AvailableFreeSpace; }
            catch (Exception) { return -1; }
        }
    }

    // ---- conjunto -------------------------------------------------------------------------
    public enum SetKind { Data, Manager, Plugin, Loader, Keep, Delete }

    public sealed class SetItem
    {
        public string Path;
        public SetKind Kind;
        public byte[] Data;          // null en Keep y Delete
        public string Sha = "";      // Delete: "" = vale cualquiera
        // Los rellena SetEngine.Check:
        public bool Change, Had;
        internal byte[] Now;
        internal uint PrevCrc;
    }

    public enum SetResult { Ok, Nothing, Source, Space, Backup, Stage, RolledBack, RollbackFailed }
    public enum RbResult { Ok, NoBackup, Damaged, Failed, Drive }
    public enum RecoverResult { Nothing, Finished, Restored, Broken }

    public sealed class SetPlan
    {
        public readonly List<SetItem> Items = new List<SetItem>();
        public string FromVersion = "", FromBuild = "", FromVariant = "", Version = "", Build = "";
        public string Backup = "", Failed = "";
        public Action<int, int> Progress;
    }

    public sealed class SetEngine
    {
        public const string DirUpdate = "\\AnyLink\\update", DirBackup = "\\AnyLink\\backup";
        public const string Journal = DirUpdate + "\\journal.txt", Pending = DirUpdate + "\\pending.txt",
                            BackupList = DirBackup + "\\list.txt", Job = DirUpdate + "\\job.txt", Result = DirUpdate + "\\result.txt";
        private const int BackupsKept = 2, ListMax = 8, NameMax = 40, LineMax = 320;

        private readonly SetFs fs;
        private readonly HashSet<string> made = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        public SetEngine(SetFs fs) { this.fs = fs; }

        // -- piezas comunes (file_txn.h) --
        public static uint Crc(byte[] d)          // CRC-32 sin invertir al final, como FileDigest
        {
            uint c = 0xFFFFFFFFu;
            foreach (byte b in d) c = (c >> 8) ^ CrcTable[(c ^ b) & 0xFF];
            return c;
        }
        private static readonly uint[] CrcTable = Enumerable.Range(0, 256).Select(i =>
        {
            uint c = (uint)i;
            for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
            return c;
        }).ToArray();

        public static string Sha(byte[] d) { return Convert.ToHexString(SHA256.HashData(d)).ToLowerInvariant(); }

        // FATX: 42 caracteres por nombre. Si no cabe se recorta el nombre, no el sufijo.
        public static string Sidecar(string path, string suffix)
        {
            int at = path.LastIndexOfAny(new[] { '\\', '/', ':' }) + 1;
            string leaf = path.Substring(at);
            if (leaf.Length + suffix.Length > 42) leaf = leaf.Substring(0, 42 - suffix.Length);
            return path.Substring(0, at) + leaf + suffix;
        }

        private bool MakeParents(string path)
        {
            for (int i = 1; i < path.Length; ++i)
            {
                if (path[i] != '\\' || path[i - 1] == ':' || path[i - 1] == '\\') continue;
                string dir = path.Substring(0, i);
                if (made.Contains(dir)) continue;
                if (!fs.MakeDir(dir)) return false;
                made.Add(dir);
            }
            return true;
        }

        private bool Same(string path, long size, uint crc)
        {
            byte[] d = fs.Read(path);
            return d != null && d.Length == size && Crc(d) == crc;
        }
        private bool Holds(string path, byte[] want)
        {
            byte[] d = fs.Read(path);
            return d != null && d.AsSpan().SequenceEqual(want);
        }

        private void RecoverFile(string dst)
        {
            string old = Sidecar(dst, ".old");
            if (!fs.Exists(old)) return;
            if (!fs.Exists(dst)) fs.Rename(old, dst);
            else fs.Remove(old);
        }

        // Lineas de un archivo de control, o null si no esta entero (sin end=1 al final).
        private string[] Lines(string path)
        {
            foreach (string p in new[] { path, Sidecar(path, ".new") })
            {
                byte[] d = fs.Read(p);
                if (d == null) continue;
                string[] l = Encoding.Latin1.GetString(d).Split('\n').Select(x => x.TrimEnd('\r')).ToArray();
                int n = l.Length;
                if (n > 0 && l[n - 1] == "") --n;
                if (n > 0 && l[n - 1] == "end=1" && l.All(x => x.Length < LineMax - 1)) return l.Take(n).ToArray();
            }
            return null;
        }
        private static string Value(string[] lines, string key)
        {
            if (lines == null) return "";
            string hit = lines.FirstOrDefault(l => l.StartsWith(key + "=", StringComparison.Ordinal));
            return hit == null ? "" : hit.Substring(key.Length + 1);
        }

        public bool WriteControl(string path, string text)
        {
            byte[] data = Encoding.Latin1.GetBytes(text);
            string fresh = Sidecar(path, ".new");
            if (!MakeParents(path)) return false;
            if (!fs.Write(fresh, data) || !Holds(fresh, data)) { fs.Remove(fresh); return false; }
            fs.Remove(path);
            if (fs.Rename(fresh, path)) return true;
            if (!fs.Write(path, data)) return false;       // el .new completo se queda
            fs.Remove(fresh);
            return true;
        }
        public void Forget(string path)
        {
            fs.Remove(Sidecar(path, ".new"));
            fs.Remove(path);
        }

        // Sustituye un archivo suelto sin dejarlo nunca a medias.
        public bool ReplaceFile(string dst, byte[] data)
        {
            string fresh = Sidecar(dst, ".new"), old = Sidecar(dst, ".old");
            RecoverFile(dst);
            if (Holds(dst, data)) return true;
            if (!MakeParents(dst) || !fs.Write(fresh, data) || !Holds(fresh, data)) { fs.Remove(fresh); return false; }
            bool had = fs.Exists(dst);
            if (had && !fs.Rename(dst, old))
            {
                bool copied = fs.Write(dst, data) && Holds(dst, data);
                fs.Remove(fresh);
                return copied;
            }
            if (!fs.Rename(fresh, dst) || !Holds(dst, data))
            {
                fs.Remove(fresh);
                if (had) { fs.Remove(dst); fs.Rename(old, dst); }
                return false;
            }
            if (had) fs.Remove(old);
            return true;
        }

        // -- diario y copias (set_rollback.h) --
        private bool WriteJournal(string state, string backup, string build, string own = "")
        {
            return WriteControl(Journal, "state=" + state + "\r\nbackup=" + backup + "\r\nbuild=" + build + "\r\n" + own + "end=1\r\n");
        }
        private string ReadState(out string backup)
        {
            string[] l = Lines(Journal);
            backup = Value(l, "backup");
            string s = Value(l, "state");
            return backup != "" && (s == "prepare" || s == "apply" || s == "rollback" || s == "clean") ? s : "";
        }
        private static string BackupFile(string backup, string leaf)
        {
            if (backup == "" || backup.IndexOfAny(new[] { '\\', '/', ':' }) >= 0 || backup.Contains("..")) throw new IOException(backup);
            return DirBackup + "\\" + backup + "\\" + leaf;
        }

        private struct Had { public string Leaf, Path; public long Size; public uint Crc; public bool Ok; }
        private static Had ParseHad(string v)
        {
            var h = new Had();
            string[] p = v.Split(new[] { '|' }, 4);
            if (p.Length != 4 || p[0].Length != 3 || p[3] == "" || p[3].Contains("..")) return h;
            h.Leaf = p[0];
            h.Path = p[3];
            h.Ok = long.TryParse(p[1], out h.Size) &&
                   uint.TryParse(p[2], System.Globalization.NumberStyles.HexNumber, null, out h.Crc);
            return h;
        }

        // Pasadas 0 a 4, como Set_RollbackPass.
        private bool RollbackPass(string backup, int pass)
        {
            string[] lines = Lines(BackupFile(backup, "index.txt"));
            if (lines == null) return false;
            // own= del diario: ini que el usuario cambio despues de instalar.
            string[] own = (Lines(Journal) ?? new string[0]).Where(l => Is(l, "own=")).Select(l => l.Substring(4)).ToArray();
            bool gone = false;
            foreach (string line in lines)
            {
                bool had = Is(line, "had="), ini = Is(line, "ini="), fresh = Is(line, "new=");
                if (!had && !ini && !fresh) continue;
                string v = line.Substring(4), mine = had ? null : own.FirstOrDefault(o => PathOf(o) == PathOf(v));
                if (mine != null) { v = mine; ini = true; fresh = false; }
                bool away = Away(PathOf(v));
                if (!fresh)
                {
                    if ((pass == 1 && ini) || (pass == 2 && had) || pass == 3) continue;
                    Had h = ParseHad(v);
                    if (!h.Ok) return false;
                    if (away && pass > 0) { gone = true; continue; }
                    if (pass == 1 || pass == 2) { RecoverFile(h.Path); fs.Remove(Sidecar(h.Path, ".new")); }
                    if (!away && Same(h.Path, h.Size, h.Crc)) continue;
                    if (pass == 4) return false;
                    byte[] src = fs.Read(BackupFile(backup, h.Leaf));
                    if (src == null || src.Length != h.Size || Crc(src) != h.Crc) return false;
                    if (pass > 0 && !ReplaceFile(h.Path, src)) return false;
                }
                else if (pass >= 3)
                {
                    string dst = v;
                    if (dst.Contains("..")) return false;
                    if (pass == 3) { Forget(dst); fs.Remove(Sidecar(dst, ".old")); }
                    else if (fs.Exists(dst)) return false;
                }
            }
            return !gone;
        }

        // Que se hizo en GoBack con los ini que el usuario cambio despues de instalar (SETI_*).
        public const int IniKept = 1, IniPointed = 2, IniSaved = 4;
        public int Inis { get; private set; }
        private const int OwnMax = 4, IniMax = 16384;

        private static bool Is(string line, string key) { return line.StartsWith(key, StringComparison.Ordinal); }
        private static string PathOf(string v) { return v.Substring(v.LastIndexOf('|') + 1); }
        private bool Away(string path) { return path != "" && path[0] != '\\' && !fs.Mounted(path); }
        private bool DriveAway(string backup)
        {
            return (Lines(BackupFile(backup, "index.txt")) ?? new string[0])
                .Any(l => (Is(l, "had=") || Is(l, "ini=") || Is(l, "new=")) && Away(PathOf(l.Substring(4))));
        }

        private static string OldPlugin(string[] index, string now)
        {
            int c = now.IndexOf(':');
            if (c < 0 || !index.Any(l => Is(l, "new=") && string.Equals(l.Substring(4), now.Substring(c + 1), StringComparison.OrdinalIgnoreCase))) return "";
            string was = index.Where(l => Is(l, "had=")).Select(l => PathOf(l.Substring(4))).FirstOrDefault(p =>
                Regex.IsMatch(p, @"\A\\(?:.*\\)?(?!.*(?:Manager|_update)[^\\]*\z)[^\\]*AnyLink360[^\\]*\.xex\z", RegexOptions.IgnoreCase));
            return was == null ? "" : now.Substring(0, c + 1) + was;
        }

        private bool SaveIni(string path, byte[] now)
        {
            for (int i = 1; i < 10; ++i)
            {
                string side = Sidecar(path, i == 1 ? ".bak" : ".bak" + i);
                if (Holds(side, now)) return true;
                if (fs.Exists(side)) continue;
                string fresh = Sidecar(path, ".bnw");
                fs.Remove(fresh);
                return fs.Write(fresh, now) && Holds(fresh, now) && fs.Rename(fresh, side);
            }
            return false;
        }

        // Como Set_BeginRollback: decide y anota que pasa con cada ini antes de tocar nada.
        private bool BeginRollback(string backup, string build)
        {
            string[] index = Lines(BackupFile(backup, "index.txt"));
            if (index == null) return false;
            int next = index.Count(l => Is(l, "had=") || Is(l, "ini=") || Is(l, "keep=")), count = 0;
            var put = new Had();
            var own = new StringBuilder();
            foreach (string line in index)
            {
                if (Is(line, "put=")) { put = ParseHad(line.Substring(4)); continue; }
                bool ini = Is(line, "ini=");
                if (!ini && !Is(line, "new=")) continue;
                string path = PathOf(line.Substring(4));
                bool known = put.Ok && put.Path == path;
                if (!ini && !known) continue;
                Had was = ini ? ParseHad(line.Substring(4)) : new Had();
                if ((ini && !was.Ok) || path.Contains("..") || Away(path)) return false;
                RecoverFile(path);
                byte[] now = fs.Read(path);
                if (now == null || now.Length == 0) continue;
                uint crc = Crc(now);
                if ((known && now.Length == put.Size && crc == put.Crc) || (ini && now.Length == was.Size && crc == was.Crc)) continue;

                string text = IniText(now), keep = null;
                if (text != null)
                {
                    string old = ini ? IniText(fs.Read(BackupFile(backup, was.Leaf))) : null, value = old == null ? "" : new IniSpots(old, "").Value;
                    var s = new IniSpots(text, "");
                    if (value == "" && s.Value != "") value = OldPlugin(index, s.Value);
                    keep = value == "" || new IniSpots(text, value).Loads ? text : IniSpots.PointTo(text, value);
                    if (keep != null) Inis |= keep == text ? IniKept : IniKept | IniPointed;
                }
                if (keep == null)
                {
                    if (!SaveIni(path, now)) return false;
                    Inis |= IniSaved;
                    continue;
                }
                byte[] data = Encoding.Latin1.GetBytes(keep);
                string leaf = next++.ToString("000"), file = BackupFile(backup, leaf);
                if (++count > OwnMax || next > 1000 || path.Length >= 200 || !fs.Write(file, data) || !Holds(file, data)) return false;
                own.Append("own=" + leaf + "|" + data.Length + "|" + Crc(data).ToString("x8") + "|" + path + "\r\n");
            }
            return WriteJournal("rollback", backup, build, own.ToString());
        }
        private static string IniText(byte[] d)
        {
            if (d == null || d.Length >= IniMax || Array.IndexOf(d, (byte)0) >= 0) return null;
            return d.Length > 1 && ((d[0] == 0xFF && d[1] == 0xFE) || (d[0] == 0xFE && d[1] == 0xFF)) ? null : Encoding.Latin1.GetString(d);
        }

        // Como LaunchIni_FindSpots y LaunchIni_PointTo.
        private sealed class IniSpots
        {
            public readonly string Value = "";
            public readonly bool Loads;
            private readonly int at, head = -1;
            private readonly int[] line = new int[5];
            private readonly bool[] used = new bool[5];

            private static string Norm(string p) { return Regex.Replace(Regex.Replace(p, @"\Ahdd1:", "hdd:", RegexOptions.IgnoreCase), @"\Ausb0:", "usb:", RegexOptions.IgnoreCase); }

            public IniSpots(string text, string want)
            {
                bool inPlugins = false;
                int p = Is(text, "\u00EF\u00BB\u00BF") ? 3 : 0;
                while (p < text.Length)
                {
                    int nl = text.IndexOf('\n', p), end = nl < 0 ? text.Length : nl;
                    string l = text.Substring(p, end - p);
                    Match sec = Regex.Match(l, @"\A[ \t]*\[([^\]]*)\]"), key = Regex.Match(l, @"\A[ \t]*plugin([1-5])[ \t]*=", RegexOptions.IgnoreCase);
                    if (sec.Success)
                    {
                        inPlugins = string.Equals(sec.Groups[1].Value.Trim(), "Plugins", StringComparison.OrdinalIgnoreCase);
                        if (inPlugins && head < 0) head = nl < 0 ? end : nl + 1;
                    }
                    else if (inPlugins && key.Success)
                    {
                        int slot = key.Groups[1].Value[0] - '1', a = key.Length, b = l.IndexOf(';', a);
                        string raw = b < 0 ? l.Substring(a) : l.Substring(a, b - a), val = raw.Trim(' ', '\t', '\r');
                        if (val == "") { if (line[slot] == 0) line[slot] = p + a; }
                        else
                        {
                            used[slot] = true;
                            if (val.IndexOf("AnyLink360", StringComparison.OrdinalIgnoreCase) >= 0)
                            {
                                if (string.Equals(Norm(val), Norm(want), StringComparison.OrdinalIgnoreCase)) Loads = true;
                                if (Value == "") { Value = val; at = p + a + raw.IndexOf(val, StringComparison.Ordinal); }
                            }
                        }
                    }
                    if (nl < 0) break;
                    p = nl + 1;
                }
            }

            public static string PointTo(string text, string value)
            {
                var s = new IniSpots(text, value);
                if (s.Value != "") return text.Substring(0, s.at) + value + text.Substring(s.at + s.Value.Length);
                int slot = Array.IndexOf(s.used, false);
                if (s.head < 0 || slot < 0) return null;
                if (s.line[slot] > 0) return text.Insert(s.line[slot], " " + value);
                int first = text.IndexOf('\n');
                string eol = first >= 0 && (first == 0 || text[first - 1] != '\r') ? "\n" : "\r\n";
                return text.Insert(s.head, (text[s.head - 1] != '\n' ? eol : "") + "plugin" + (slot + 1) + " = " + value + eol);
            }
        }

        public RbResult Rollback(string backup)
        {
            if (Lines(BackupFile(backup, "index.txt")) == null) return RbResult.NoBackup;
            if (!RollbackPass(backup, 0)) return RbResult.Damaged;
            for (int pass = 1; pass <= 4; ++pass)
                if ((pass == 3 && DriveAway(backup)) || !RollbackPass(backup, pass)) return RbResult.Failed;
            Forget(Pending);
            Forget(Journal);
            return fs.Exists(Journal) ? RbResult.Failed : RbResult.Ok;
        }

        private List<string> ReadList()
        {
            var r = new List<string>();
            foreach (string l in Lines(BackupList) ?? new string[0])
            {
                if (r.Count >= ListMax || !l.StartsWith("b=", StringComparison.Ordinal) || l.Length < 3 || l.Length - 2 >= NameMax) continue;
                try { if (Lines(BackupFile(l.Substring(2), "index.txt")) != null) r.Add(l.Substring(2)); }
                catch (IOException) when (l.IndexOfAny(new[] { '\\', '/', ':' }) >= 0 || l.Contains("..")) { }
            }
            return r;
        }
        private bool WriteList(List<string> l)
        {
            return WriteControl(BackupList, string.Concat(l.Select(b => "b=" + b + "\r\n")) + "end=1\r\n");
        }
        private void DropBackup(string name)
        {
            Forget(BackupFile(name, "index.txt"));
            for (int i = 0; i < 1000; ++i) if (!fs.Remove(BackupFile(name, i.ToString("000")))) break;
            string dir = BackupFile(name, "").TrimEnd('\\');
            fs.RemoveDir(dir);
            made.Remove(dir);
        }
        private string BackupValue(string name, string key) { return Value(Lines(BackupFile(name, "index.txt")), key); }

        private void KeepBackup(string name, string installedBuild)
        {
            var kept = new List<string>();
            int others = 0;
            string last = "";
            foreach (string one in new[] { name }.Concat(ReadList().Where(b => b != name)))
            {
                string build = BackupValue(one, "build");
                if (build != installedBuild && (others == 0 || build != last)) { ++others; last = build; }
                if (others <= BackupsKept && kept.Count < ListMax) kept.Add(one);
                else DropBackup(one);
            }
            WriteList(kept);
        }

        private void Clean(string backup)
        {
            Had last = new Had();
            foreach (string line in Lines(BackupFile(backup, "index.txt")) ?? new string[0])
            {
                if (line.StartsWith("had=", StringComparison.Ordinal))
                {
                    last = ParseHad(line.Substring(4));
                    if (!last.Ok) break;
                    if (fs.Exists(last.Path)) fs.Remove(Sidecar(last.Path, ".old"));
                }
                else if (line.StartsWith("del=", StringComparison.Ordinal))
                {
                    string dst = line.Substring(4);
                    if (last.Ok && dst == last.Path && Same(dst, last.Size, last.Crc) && !fs.Remove(dst)) fs.Remove(dst);
                }
            }
            KeepBackup(backup, Value(Lines(Journal), "build"));
            Forget(Journal);
        }

        private void Unprepare(string backup)
        {
            foreach (string line in Lines(BackupFile(backup, "index.txt")) ?? new string[0])
            {
                string path = null;
                if (line.StartsWith("new=", StringComparison.Ordinal)) path = line.Substring(4);
                else if (line.StartsWith("had=", StringComparison.Ordinal) || line.StartsWith("ini=", StringComparison.Ordinal))
                {
                    Had h = ParseHad(line.Substring(4));
                    if (h.Ok) path = h.Path;
                }
                if (path != null && !path.Contains("..")) fs.Remove(Sidecar(path, ".new"));
            }
            DropBackup(backup);
            Forget(Journal);
        }

        // Lo primero, siempre: termina o deshace lo que se corto, aqui o en la consola.
        public RecoverResult Recover()
        {
            string backup, st = ReadState(out backup);
            if (st == "") return RecoverResult.Nothing;
            if (st == "clean") { Clean(backup); return RecoverResult.Finished; }
            if (st == "prepare") { Unprepare(backup); return RecoverResult.Nothing; }
            return Rollback(backup) == RbResult.Ok ? RecoverResult.Restored : RecoverResult.Broken;
        }

        public string Previous(string installedBuild, out string version)
        {
            foreach (string b in ReadList())
            {
                version = BackupValue(b, "version");
                if (version != "" && BackupValue(b, "build") != installedBuild) return b;
            }
            version = "";
            return null;
        }

        public RbResult GoBack(string installedBuild)
        {
            string version, target = Previous(installedBuild, out version);
            Inis = 0;
            if (target == null) return RbResult.NoBackup;
            List<string> all = ReadList();
            if (all.Take(all.IndexOf(target) + 1).Any(DriveAway)) return RbResult.Drive;
            foreach (string b in all)
            {
                if (!RollbackPass(b, 0)) return RbResult.Damaged;
                if (!BeginRollback(b, installedBuild)) return RbResult.Failed;
                RbResult r = Rollback(b);
                if (r != RbResult.Ok) return r;
                DropBackup(b);
                if (b == target) break;
            }
            WriteList(ReadList());
            return RbResult.Ok;
        }

        // -- instalacion (set_install.h) --
        private static bool Fail(SetPlan p, string what) { p.Failed = what; return false; }

        // Solo lee. Marca lo que cambiaria: es lo que se ensena antes de escribir.
        public SetResult Check(SetPlan p)
        {
            var seen = new Dictionary<string, byte[]>(StringComparer.OrdinalIgnoreCase);
            long need = 256 * 1024;
            bool any = false;
            int n = 0;
            foreach (SetItem it in p.Items)
            {
                if (p.Progress != null) p.Progress(n++, p.Items.Count * 4);
                if (it.Kind < SetKind.Keep && (it.Data == null || it.Data.Length == 0 || Sha(it.Data) != it.Sha))
                {
                    Fail(p, it.Path);
                    return SetResult.Source;
                }
                byte[] now;
                if (!seen.TryGetValue(it.Path, out now))
                {
                    now = fs.Read(it.Path);
                    // Corte entre dos cambios de nombre: el bueno es el .old.
                    if (now == null && it.Kind < SetKind.Keep) now = fs.Read(Sidecar(it.Path, ".old"));
                    seen[it.Path] = now;
                }
                it.Now = now;
                it.Had = now != null && now.Length > 0;
                it.PrevCrc = it.Had ? Crc(now) : 0;
                if (it.Kind == SetKind.Keep) it.Change = it.Had;
                else if (it.Kind == SetKind.Delete) it.Change = it.Had && (it.Sha == "" || Sha(now) == it.Sha);
                else it.Change = !(it.Had && now.AsSpan().SequenceEqual(it.Data));
                if (!it.Change) continue;
                if (it.Kind != SetKind.Keep) any = true;
                if (it.Had) need += now.Length + 32768;
                if (it.Kind < SetKind.Keep) need += it.Data.Length + 32768;
            }
            long free = any ? fs.FreeBytes() : -1;
            if (free >= 0 && free < need) return SetResult.Space;
            return any ? SetResult.Ok : SetResult.Nothing;
        }

        // El '+' de build_id no vale en FATX.
        public static string BackupName(string version, string build, int tryNo)
        {
            Func<string, int, string> part = (s, max) =>
            {
                int plus = s.IndexOf('+');
                if (plus >= 0) s = s.Substring(0, plus);
                if (s.Length > max) s = s.Substring(0, max);
                return Regex.Replace(s, @"[^0-9A-Za-z.\-]", "_");
            };
            return part(version == "" ? "0" : version, 18) + "_" + part(build, 13) + (tryNo > 0 ? "_" + tryNo : "");
        }

        private bool MakeBackup(SetPlan p)
        {
            for (int t = 0; ; ++t)
            {
                p.Backup = BackupName(p.FromVersion, p.FromBuild, t);
                if (Lines(BackupFile(p.Backup, "index.txt")) == null) break;
                if (t == 9) { p.Backup = ""; return Fail(p, DirBackup); }
            }
            if (!MakeParents(BackupFile(p.Backup, "index.txt"))) return Fail(p, DirBackup);
            if (!WriteJournal("prepare", p.Backup, p.Build)) return Fail(p, Journal);
            Forget(BackupFile(p.Backup, "index.txt"));
            var text = new StringBuilder();
            text.Append("version=" + p.FromVersion + "\r\nbuild=" + p.FromBuild + "\r\nvariant=" + p.FromVariant + "\r\n");
            int number = 0, n = 0;
            foreach (SetItem it in p.Items)
            {
                if (p.Progress != null) p.Progress(p.Items.Count + n++, p.Items.Count * 4);
                if (!it.Change) continue;
                if (it.Kind == SetKind.Loader) text.Append("put=000|" + it.Data.Length + "|" + Crc(it.Data).ToString("x8") + "|" + it.Path + "\r\n");
                if (!it.Had) { text.Append("new=" + it.Path + "\r\n"); continue; }
                string leaf = number.ToString("000"), file = BackupFile(p.Backup, leaf);
                if (++number >= 1000 || !fs.Write(file, it.Now) || !Holds(file, it.Now)) return Fail(p, it.Path);
                text.Append((it.Kind == SetKind.Loader ? "ini" : it.Kind == SetKind.Keep ? "keep" : "had") + "=" + leaf + "|" +
                            it.Now.Length + "|" + it.PrevCrc.ToString("x8") + "|" + it.Path + "\r\n");
                if (it.Kind == SetKind.Delete) text.Append("del=" + it.Path + "\r\n");
            }
            return WriteControl(BackupFile(p.Backup, "index.txt"), text + "end=1\r\n") || Fail(p, "index.txt");
        }

        private bool Stage(SetPlan p)
        {
            int n = 0;
            foreach (SetItem it in p.Items)
            {
                if (p.Progress != null) p.Progress(p.Items.Count * 2 + n++, p.Items.Count * 4);
                if (!it.Change || it.Kind >= SetKind.Keep) continue;
                string side = Sidecar(it.Path, ".new");
                if (!MakeParents(it.Path) || !fs.Write(side, it.Data) || !Holds(side, it.Data)) return Fail(p, it.Path);
            }
            return true;
        }

        private bool Swap(SetItem it)
        {
            string fresh = Sidecar(it.Path, ".new"), old = Sidecar(it.Path, ".old");
            bool here = fs.Exists(it.Path);
            // Si solo esta el .old es el bueno: no se borra hasta tener el nuevo.
            if (here) fs.Remove(old);
            if (here && !fs.Rename(it.Path, old))
            {
                if (it.Kind == SetKind.Loader) return false;    // a medias afectaria a toda la consola
                if (fs.Remove(it.Path)) return fs.Rename(fresh, it.Path);
                if (!fs.Write(it.Path, it.Data)) return false;
                fs.Remove(fresh);
                return true;
            }
            if (!fs.Rename(fresh, it.Path)) return false;
            fs.Remove(old);
            return true;
        }

        private bool Commit(SetPlan p)
        {
            int n = 0;
            for (SetKind kind = SetKind.Data; kind <= SetKind.Loader; ++kind)
            {
                foreach (SetItem it in p.Items.Where(i => i.Change && i.Kind == kind))
                {
                    if (p.Progress != null) p.Progress(p.Items.Count * 3 + n++, p.Items.Count * 4);
                    // El plugin se lee otra vez antes de tocar el ini que lo carga.
                    if (!Swap(it) || (kind == SetKind.Plugin && !Holds(it.Path, it.Data))) return Fail(p, it.Path);
                }
            }
            foreach (SetItem it in p.Items.Where(i => i.Change && i.Kind < SetKind.Keep))
                if (!Holds(it.Path, it.Data)) return Fail(p, it.Path);
            if (p.Items.Any(i => i.Kind == SetKind.Plugin && i.Change && i.Had) &&
                !WriteControl(Pending, "build=" + p.Build + "\r\nbackup=" + p.Backup + "\r\nend=1\r\n")) return Fail(p, Pending);
            return WriteJournal("clean", p.Backup, p.Build) || Fail(p, Journal);
        }

        // Quien llama ya paso por Recover y Check.
        public SetResult Install(SetPlan p)
        {
            p.Failed = p.Backup = "";
            bool saved = false, ready = false;
            try
            {
                saved = MakeBackup(p);
                ready = saved && Stage(p) && (WriteJournal("apply", p.Backup, p.Build) || Fail(p, Journal));
            }
            catch (IOException e) { if (p.Failed == "") p.Failed = e.Message; }
            if (!ready)
            {
                try
                {
                    foreach (SetItem it in p.Items.Where(i => i.Change && i.Kind < SetKind.Keep)) fs.Remove(Sidecar(it.Path, ".new"));
                    if (p.Backup != "") Unprepare(p.Backup);
                }
                catch (IOException) { }          // el diario queda; se limpia la proxima vez
                return saved ? SetResult.Stage : SetResult.Backup;
            }
            bool done = false;
            try { done = Commit(p); }
            catch (IOException e) { if (p.Failed == "") p.Failed = e.Message; }
            try
            {
                string name;
                // Si lo que fallo fue anotar "clean", puede haber quedado anotado: entonces vale.
                if (!done && ReadState(out name) != "clean")
                {
                    WriteJournal("rollback", p.Backup, p.Build);
                    if (Rollback(p.Backup) != RbResult.Ok) return SetResult.RollbackFailed;
                    DropBackup(p.Backup);
                    return SetResult.RolledBack;
                }
            }
            catch (IOException) { return SetResult.RollbackFailed; }
            try { Clean(p.Backup); }
            catch (IOException) { }              // la version nueva ya vale; el Manager termina de limpiar
            return SetResult.Ok;
        }
    }

    // ---- registro, paquetes y manifiesto (set_record.h, update_manifest.h) ----------------
    public enum Role { Other, Plugin, Manager, Firmware, Assets, Licenses }

    public sealed class SetRecord
    {
        public const string Apps = "\\Apps\\AnyLink 360", ManagerDir = "\\Apps\\AnyLink 360 Manager", File = Apps + "\\installed.txt";
        public sealed class Entry { public Role Role; public string Path, Sha; public long Size; }
        public string Version = "", Build = "", Variant = "";
        public readonly string[] Pack = new string[6];
        public readonly List<Entry> Files = new List<Entry>();

        public static bool IsSha(string s) { return s != null && Regex.IsMatch(s, @"\A[0-9a-fA-F]{64}\z"); }

        public static SetRecord Parse(byte[] data)
        {
            var r = new SetRecord();
            string[] l = Encoding.Latin1.GetString(data ?? new byte[0]).Split('\n').Select(x => x.TrimEnd('\r')).ToArray();
            if (l.Length < 2 || l[l.Length - 1] != "" || l[l.Length - 2] != "end=1") return new SetRecord();
            foreach (string s in l)
            {
                if (s.StartsWith("version=", StringComparison.Ordinal)) r.Version = s.Substring(8);
                else if (s.StartsWith("build=", StringComparison.Ordinal)) r.Build = s.Substring(6);
                else if (s.StartsWith("variant=", StringComparison.Ordinal)) r.Variant = s.Substring(8);
                else if (s.StartsWith("p=", StringComparison.Ordinal) || s.StartsWith("f=", StringComparison.Ordinal))
                {
                    string[] f = s.Substring(2).Split(new[] { '|' }, 4);
                    int role;
                    long size = 0;
                    bool pack = s[0] == 'p';
                    if (f.Length != (pack ? 2 : 4) || !int.TryParse(f[0], out role) || role < 1 || role > 5 || !IsSha(f[1]) ||
                        (!pack && (!long.TryParse(f[2], out size) || f[3] == ""))) return new SetRecord();
                    if (pack) r.Pack[role] = f[1].ToLowerInvariant();
                    else r.Files.Add(new Entry { Role = (Role)role, Sha = f[1].ToLowerInvariant(), Size = size, Path = f[3] });
                }
            }
            return r.Version == "" || r.Build == "" ? new SetRecord() : r;
        }

        public byte[] ToBytes()
        {
            var t = new StringBuilder("version=" + Version + "\r\nbuild=" + Build + "\r\nvariant=" + Variant + "\r\n");
            for (int i = 1; i < 6; ++i) if (!string.IsNullOrEmpty(Pack[i])) t.Append("p=" + i + "|" + Pack[i] + "\r\n");
            foreach (Entry f in Files) t.Append("f=" + (int)f.Role + "|" + f.Sha + "|" + f.Size + "|" + f.Path + "\r\n");
            return Encoding.Latin1.GetBytes(t + "end=1\r\n");
        }

        private static bool Under(string path, string dir) { return path.StartsWith(dir + "\\", StringComparison.OrdinalIgnoreCase); }
        private static readonly HashSet<string> UserNames = new HashSet<string>(StringComparer.OrdinalIgnoreCase) {
            "config.ini", "wifi.ini", "periph.ini", "kbm.ini", "kbm_profiles.ini", "remap.ini", "dongle.ini",
            "camera_addresses.txt", "ble_bonds.bin", "pad_modes.ini", "wii_calib.bin", "title_exceptions.txt", "xw.presets",
            "AnyLink360.log", "AnyLink360.arranque", "manager.log", "launch.ini", "pploader.ini", "AnyLink360_Report.txt" };

        // Lo que puede haber cambiado o puesto el usuario aunque un registro diga otra cosa.
        public static bool IsUserFile(string rel)
        {
            string leaf = rel.Substring(rel.LastIndexOf('\\') + 1);
            return UserNames.Contains(leaf) || (leaf.Length > 4 && (leaf.EndsWith(".bak", StringComparison.OrdinalIgnoreCase) ||
                       leaf.EndsWith(".log", StringComparison.OrdinalIgnoreCase))) ||
                   leaf.StartsWith("xone_dongle", StringComparison.Ordinal) || leaf.StartsWith("FW_ACC", StringComparison.Ordinal) ||
                   Under(rel, Apps + "\\mappings") || Under(rel, Apps + "\\profiles") || Under(rel, "\\AnyLink\\firmware");
        }

        public static bool IsStale(Entry old, SetRecord now, ICollection<string> keepNames)
        {
            if (old.Path.Contains("..") || IsUserFile(old.Path) || (!Under(old.Path, Apps) && !Under(old.Path, ManagerDir))) return false;
            if (now.Files.Any(f => string.Equals(f.Path, old.Path, StringComparison.OrdinalIgnoreCase))) return false;
            return !keepNames.Contains(old.Path.Substring(old.Path.LastIndexOf('\\') + 1));
        }

        // Nombre dentro de un paquete -> ruta en la unidad; null si no es de este paquete.
        public static string PackPath(Role role, string name)
        {
            if (string.IsNullOrEmpty(name) || name.Length > 90 || name.Contains("..") || name[0] == '/' || name.EndsWith("/")) return null;
            string[] parts = name.Split('/');
            if (parts.Length > (role == Role.Licenses ? 2 : 1) || parts.Any(p => !Regex.IsMatch(p, @"\A[0-9A-Za-z._\-]{1,42}\z"))) return null;
            string dir = null;
            if (role == Role.Firmware)
            {
                string ext = Path.GetExtension(name).ToLowerInvariant();
                if (new[] { ".bin", ".hcd", ".sfi", ".ddc", ".bseq" }.Contains(ext) && !IsUserFile(name)) dir = Apps + "\\firmware\\";
            }
            else if (role == Role.Licenses) dir = Apps + "\\licenses\\";
            else if (role == Role.Assets)
            {
                if (SetPlanner.AuroraAssets.Contains(name) || name == SetPlanner.AuroraShots) dir = ManagerDir + "\\aurora_assets\\";
                else if (name == "nxeart") dir = ManagerDir + "\\";
                else if (name == "xw.presets" || name == "pads.db") dir = Apps + "\\";
            }
            return dir == null ? null : dir + name.Replace('/', '\\');
        }
    }

    public sealed class SetFile { public Role Role; public string Name; public byte[] Data; }

    // Un conjunto completo de UNA version. No se mezcla nunca lo de una con lo de otra.
    public sealed class SetSource
    {
        public string Version = "", Build = "", MinVersion = "";
        public int Hack = AnyLink360Installer.Hack.Unknown;
        public byte[] Plugin, Manager;
        public readonly string[] Pack = new string[6];
        public readonly List<SetFile> Files = new List<SetFile>();

        // Version, build y variante que llevan escritas los .xex de AnyLink.
        public static bool ReadMarkers(byte[] xex, out int hack, out string version, out string build)
        {
            string v = Marker(xex, "ANYLINK_BUILD_VARIANT=");
            hack = v.StartsWith("PEERPRESSURE", StringComparison.Ordinal) ? AnyLink360Installer.Hack.Pp
                 : v.StartsWith("RGH", StringComparison.Ordinal) ? AnyLink360Installer.Hack.Rgh
                 : v.StartsWith("XE", StringComparison.Ordinal) ? AnyLink360Installer.Hack.Xe : AnyLink360Installer.Hack.Unknown;
            version = Marker(xex, "ANYLINK_RELEASE_VERSION=");
            build = Marker(xex, "ANYLINK_BUILD_ID=");
            return hack != AnyLink360Installer.Hack.Unknown || version != "";
        }
        private static string Marker(byte[] d, string key)
        {
            int at = d == null ? -1 : d.AsSpan().IndexOf(Encoding.ASCII.GetBytes(key));
            var s = new StringBuilder();
            for (int i = at + key.Length; at >= 0 && i < d.Length && s.Length < 47 && d[i] > 0x20 && d[i] < 0x7F; ++i) s.Append((char)d[i]);
            return s.ToString();
        }

        // Los archivos que lleva dentro el instalador (o una carpeta con la misma estructura).
        public static SetSource FromFolder(string dir, int hack)
        {
            string name = hack == AnyLink360Installer.Hack.Pp ? "AnyLink360_PeerPressure.xex"
                        : hack == AnyLink360Installer.Hack.Xe ? "AnyLink360_XeUnshackle.xex" : "AnyLink360_RGH.xex";
            string mgr = Path.Combine(dir, "Apps", "AnyLink 360 Manager"), app = Path.Combine(dir, "Apps", "AnyLink 360");
            var s = new SetSource { Hack = hack };
            s.Plugin = Need(Path.Combine(dir, name));
            s.Manager = Need(Path.Combine(mgr, "default.xex"));
            int found;
            if (!ReadMarkers(s.Plugin, out found, out s.Version, out s.Build) || found != hack || s.Build == "") throw new InvalidDataException(name);
            // El Manager lleva la compilacion como texto suelto, sin la marca del plugin.
            if (s.Manager.AsSpan().IndexOf(Encoding.ASCII.GetBytes(s.Build)) < 0) throw new InvalidDataException("default.xex / " + name + " (" + s.Build + ")");
            foreach (string a in SetPlanner.AuroraAssets) s.Add(Role.Assets, a, Need(Path.Combine(mgr, "aurora_assets", a)));
            string shots = Path.Combine(mgr, "aurora_assets", SetPlanner.AuroraShots);          // opcional
            if (File.Exists(shots)) s.Add(Role.Assets, SetPlanner.AuroraShots, File.ReadAllBytes(shots));
            s.Add(Role.Assets, "nxeart", Need(Path.Combine(mgr, "nxeart")));
            s.Add(Role.Assets, "xw.presets", Need(Path.Combine(app, "xw.presets")));
            string pads = Path.Combine(app, "pads.db");
            if (File.Exists(pads)) s.Add(Role.Assets, "pads.db", File.ReadAllBytes(pads));
            string lic = Path.Combine(app, "licenses"), fw = Path.Combine(dir, "firmware");
            if (Directory.Exists(fw)) foreach (string f in Directory.GetFiles(fw)) s.Add(Role.Firmware, Path.GetFileName(f), File.ReadAllBytes(f));
            if (Directory.Exists(lic))
                foreach (string f in Directory.GetFiles(lic, "*", SearchOption.AllDirectories))
                    s.Add(Role.Licenses, Path.GetRelativePath(lic, f).Replace('\\', '/'), File.ReadAllBytes(f));
            foreach (Role r in new[] { Role.Firmware, Role.Assets, Role.Licenses })
            {
                if (!s.Files.Any(f => f.Role == r)) throw new InvalidDataException(r.ToString());
                s.Pack[(int)r] = new string('0', 64);         // entero, pero no de un paquete
            }
            return s;
        }
        private static byte[] Need(string path)
        {
            if (!File.Exists(path) || new FileInfo(path).Length == 0) throw new InvalidDataException(Path.GetFileName(path));
            return File.ReadAllBytes(path);
        }
        private void Add(Role r, string name, byte[] data) { Files.Add(new SetFile { Role = r, Name = name, Data = data }); }

        // Paquete ALFWPACK v1 (scripts\make_firmware_pack.py).
        public void AddPack(Role role, byte[] d)
        {
            Func<int, uint> u32 = at => BitConverter.ToUInt32(d, at);
            if (d.Length < 16 || Encoding.ASCII.GetString(d, 0, 8) != "ALFWPACK" || u32(8) != 1 || u32(12) == 0 || u32(12) > 200)
                throw new InvalidDataException(role.ToString());
            int p = 16;
            for (uint i = 0, n = u32(12); i < n; ++i)
            {
                if (p + 2 > d.Length) throw new InvalidDataException(role.ToString());
                int nl = BitConverter.ToUInt16(d, p);
                p += 2;
                if (nl == 0 || nl >= 96 || p + nl + 4 > d.Length) throw new InvalidDataException(role.ToString());
                string name = Encoding.Latin1.GetString(d, p, nl);
                p += nl;
                uint size = u32(p);
                p += 4;
                if (size == 0 || size > d.Length - p) throw new InvalidDataException(name);
                Add(role, name, d.AsSpan(p, (int)size).ToArray());
                p += (int)size;
            }
            if (p != d.Length) throw new InvalidDataException(role.ToString());
        }
    }

    public enum RelError { None, Net, NoManifest, BadList, BadSignature, BadFile }

    public sealed class ReleaseException : Exception
    {
        public readonly RelError Error;
        public ReleaseException(RelError e, string what) : base(what) { Error = e; }
    }

    public interface ISetNet { int Get(string url, long max, out byte[] data); }   // 0 = sin respuesta

    public static class ReleaseSource
    {
        // La misma que en src\common\release_sig.h.
        public static readonly byte[] PublicKey =
        {
            0x95, 0x6f, 0xbe, 0xf0, 0xe4, 0xbb, 0x71, 0x58, 0x18, 0x8b, 0xe0, 0x3f, 0x37, 0x7e, 0x6c, 0x71,
            0x46, 0xff, 0x19, 0x02, 0x06, 0x9e, 0xff, 0x01, 0xf9, 0xdf, 0x81, 0x18, 0xdd, 0xa1, 0x79, 0x6e,
            0x66, 0x14, 0x08, 0x43, 0x88, 0xd1, 0xcd, 0xb9, 0x4a, 0xb6, 0x93, 0x1e, 0x32, 0x75, 0x9d, 0x8f,
            0x64, 0xd1, 0xd8, 0xf3, 0xc9, 0x6d, 0x3f, 0x82, 0x37, 0x23, 0xfe, 0x20, 0xd7, 0x44, 0xfc, 0x4c
        };

        public enum Sig { Absent, NoKey, Good, Bad }

        public static Sig CheckSignature(byte[] digest, string hex, byte[] key)
        {
            if (hex == null) return Sig.Absent;
            if (key.All(b => b == 0)) return Sig.NoKey;
            hex = hex.TrimEnd('\r', '\n', ' ');
            if (!Regex.IsMatch(hex, @"\A[0-9a-fA-F]{128}\z")) return Sig.Bad;
            try
            {
                var pub = new ECParameters { Curve = ECCurve.NamedCurves.nistP256,
                                             Q = new ECPoint { X = key.Take(32).ToArray(), Y = key.Skip(32).ToArray() } };
                using (ECDsa ec = ECDsa.Create(pub)) return ec.VerifyHash(digest, Convert.FromHexString(hex)) ? Sig.Good : Sig.Bad;
            }
            catch (CryptographicException) { return Sig.Bad; }
        }

        // "<hash>  <nombre>"; null si falta o esta repetido.
        public static string FindSum(string sums, string name)
        {
            string[] hit = sums.Split('\n').Select(l => l.TrimEnd('\r', ' '))
                .Where(l => l.Length == 66 + name.Length && l[64] == ' ' && (l[65] == ' ' || l[65] == '*') && l.EndsWith(name, StringComparison.Ordinal)).ToArray();
            return hit.Length == 1 && SetRecord.IsSha(hit[0].Substring(0, 64)) ? hit[0].Substring(0, 64).ToLowerInvariant() : null;
        }

        private sealed class Listed { public string Name, Variant, Sha; public long Size; public Role Role; }

        private static byte[] Get(ISetNet net, string url, string name, long max, RelError missing)
        {
            byte[] d;
            int st = net.Get(url + name, max, out d);
            if (st == 404) throw new ReleaseException(missing, name);
            if (st != 200) throw new ReleaseException(RelError.Net, name + (st != 0 ? " (HTTP " + st + ")" : ""));
            return d;
        }

        // Baja y comprueba en memoria lo de una variante. No escribe nada.
        public static SetSource Fetch(ISetNet net, string baseUrl, int hack, byte[] key, Func<SetSource, bool> wanted, Action<string> step)
        {
            byte[] man = Get(net, baseUrl, "update_manifest.json", 16384, RelError.NoManifest);
            byte[] sumsRaw = Get(net, baseUrl, "SHA256SUMS.txt", 8191, RelError.BadList);
            string sums = Encoding.Latin1.GetString(sumsRaw);
            byte[] sig;
            int st = net.Get(baseUrl + "SHA256SUMS.sig", 199, out sig);
            if (st != 200 && st != 404) throw new ReleaseException(RelError.Net, "SHA256SUMS.sig");
            if (CheckSignature(SHA256.HashData(sumsRaw), st == 200 ? Encoding.Latin1.GetString(sig) : null, key) == Sig.Bad)
                throw new ReleaseException(RelError.BadSignature, "SHA256SUMS.sig");
            if (FindSum(sums, "update_manifest.json") != SetEngine.Sha(man)) throw new ReleaseException(RelError.BadList, "update_manifest.json");

            var s = new SetSource { Hack = hack };
            var files = new List<Listed>();
            try
            {
                int skip = man.Length > 3 && man[0] == 0xEF ? 3 : 0;
                using (JsonDocument j = JsonDocument.Parse(man.AsMemory(skip)))
                {
                    JsonElement r = j.RootElement, x;
                    if (r.GetProperty("schema").GetInt32() != 1) throw new FormatException();
                    s.Version = r.GetProperty("version").GetString();
                    s.Build = r.GetProperty("build").GetString();
                    s.MinVersion = r.TryGetProperty("min_version", out x) ? x.GetString() : "";
                    foreach (JsonElement e in r.GetProperty("files").EnumerateArray())
                    {
                        Role role;
                        if (!e.TryGetProperty("role", out x) || !Enum.TryParse(x.GetString(), true, out role) || role == Role.Other ||
                            x.GetString() != role.ToString().ToLowerInvariant()) continue;      // de una version posterior
                        var f = new Listed { Role = role, Name = e.GetProperty("file").GetString(), Variant = e.GetProperty("variant").GetString(),
                                             Sha = e.GetProperty("sha256").GetString(), Size = e.GetProperty("size").GetInt64() };
                        if (!Regex.IsMatch(f.Name ?? "", @"\A[0-9A-Za-z._\-]{1,95}\z") || f.Name.Contains("..") || !SetRecord.IsSha(f.Sha) ||
                            f.Size <= 0 || f.Size > 32L * 1024 * 1024 || string.IsNullOrEmpty(f.Variant)) throw new FormatException();
                        f.Sha = f.Sha.ToLowerInvariant();
                        files.Add(f);
                    }
                }
                if (SemVer.Parse(s.Version) == null || string.IsNullOrEmpty(s.Build) || s.Build.Length >= 40) throw new FormatException();
            }
            catch (Exception e) when (e is JsonException || e is FormatException || e is KeyNotFoundException || e is InvalidOperationException)
            {
                throw new ReleaseException(RelError.BadList, "update_manifest.json");
            }

            // El conjunto entero o nada.
            var pick = new Listed[6];
            for (Role role = Role.Plugin; role <= Role.Licenses; ++role)
            {
                Listed[] hit = files.Where(f => f.Role == role && (f.Variant == "all" || f.Variant == Hack.Key(hack))).ToArray();
                if (hit.Length != 1 || (role == Role.Plugin && hit[0].Variant == "all") || FindSum(sums, hit[0].Name) != hit[0].Sha)
                    throw new ReleaseException(RelError.BadList, "update_manifest.json: " + role.ToString().ToLowerInvariant());
                pick[(int)role] = hit[0];
            }
            if (wanted != null && !wanted(s)) return s;
            for (Role role = Role.Plugin; role <= Role.Licenses; ++role)
            {
                Listed f = pick[(int)role];
                if (step != null) step(f.Name);
                byte[] d = Get(net, baseUrl, f.Name, f.Size, RelError.BadList);
                if (d.Length != f.Size || SetEngine.Sha(d) != f.Sha) throw new ReleaseException(RelError.BadFile, f.Name);
                if (role == Role.Plugin) s.Plugin = d;
                else if (role == Role.Manager) s.Manager = d;
                else
                {
                    s.Pack[(int)role] = f.Sha;
                    try { s.AddPack(role, d); }
                    catch (InvalidDataException) { throw new ReleaseException(RelError.BadFile, f.Name); }
                }
            }
            return s;
        }
    }

    // ---- dashboards (dash_detect.h) -------------------------------------------------------
    public sealed class DashEntry { public string Dir; public int Kind; public bool IsDefault; }

    public static class Dash
    {
        public const int Auto = 0, Aurora = 1, Omni360 = 2, Series360 = 3, Freestyle = 4, Nexus = 5, Other = 6;
        public static readonly string[] Keys = { "auto", "aurora", "omni360", "series360", "freestyle", "nexus", "other" };
        public static readonly string[] Names = { "", "Aurora", "Omni 360", "Series 360", "Freestyle", "Nexus", "" };
        public static readonly string[] AuroraFolders = { "Aurora", "AuroraLaunch", "Apps\\Aurora", "Dash\\Aurora", "Dashboard\\Aurora",
            "Dashboards\\Aurora", "Homebrew\\Aurora", "Aurora 0.7b", "Aurora 0.7b.2" };
        private static readonly string[][] OtherFolders = {
            new[] { "Apps\\Omni360", "2" }, new[] { "Omni360", "2" }, new[] { "Apps\\Series360", "3" }, new[] { "Series360", "3" },
            new[] { "Freestyle", "4" }, new[] { "Nexus", "5" } };

        public static int Classify(string xex)
        {
            Func<string, bool> has = w => xex.IndexOf(w, StringComparison.OrdinalIgnoreCase) >= 0;
            return has("omni360") ? Omni360 : has("series360") ? Series360 : has("aurora") ? Aurora
                 : has("freestyle") || has("\\fsd") ? Freestyle : has("\\nexus\\") ? Nexus : Other;
        }

        // Aurora pone el <id>; la _00000000 la inventaban versiones anteriores de AnyLink.
        public static bool IsOurTitleDir(string leaf)
        {
            return Regex.IsMatch(leaf, @"\AFFFF3601_[0-9A-F]{8}\z", RegexOptions.IgnoreCase) && !leaf.EndsWith("_00000000", StringComparison.Ordinal);
        }

        private static void Add(List<DashEntry> l, string dir, int kind, bool isDefault)
        {
            dir = dir.TrimEnd('\\');
            if (dir.Length < 2 || dir.Contains("..")) return;
            DashEntry same = l.FirstOrDefault(e => string.Equals(e.Dir, dir, StringComparison.OrdinalIgnoreCase));
            if (same != null) same.IsDefault |= isDefault;
            else l.Add(new DashEntry { Dir = dir, Kind = kind, IsDefault = isDefault });
        }

        // alias: unidad de AnyLink como la nombra launch.ini ("Hdd:"). canReach: otras unidades (FTP).
        public static List<DashEntry> Scan(SetFs fs, string launchIni, string alias, bool canReach, int setting, string manualDir)
        {
            var l = new List<DashEntry>();
            Func<string, string> local = p =>
            {
                p = p.Trim().Replace('/', '\\');
                int c = p.IndexOf(':');
                string unit = c < 0 ? "" : p.Substring(0, c + 1), rest = p.Substring(c + 1);
                if (rest == "" || (c < 0 && rest[0] != '\\')) rest = "\\" + rest;
                if (rest[0] != '\\') return null;
                if (string.Equals(unit, "Hdd1:", StringComparison.OrdinalIgnoreCase)) unit = "Hdd:";
                if (string.Equals(unit, "Usb:", StringComparison.OrdinalIgnoreCase)) unit = "Usb0:";
                if (unit == "" || string.Equals(unit, alias, StringComparison.OrdinalIgnoreCase)) return rest;
                return canReach && Regex.IsMatch(unit, @"\A(Hdd|Usb[0-3]):\z", RegexOptions.IgnoreCase)
                    ? (unit.StartsWith("H", StringComparison.OrdinalIgnoreCase) ? "Hdd1:" : unit) + rest : null;
            };
            string manual = string.IsNullOrWhiteSpace(manualDir) ? null : local(manualDir);
            if (manual != null) Add(l, manual, setting != Auto ? setting : Classify(manual + "\\"), true);
            foreach (string raw in (launchIni ?? "").Split('\n'))
            {
                var m = Regex.Match(raw, @"^\s*(Default|BUT_\w+)\s*=\s*([^;\r]+)", RegexOptions.IgnoreCase);
                if (!m.Success) continue;
                string p = local(m.Groups[2].Value.Trim().Trim('"'));
                int cut = p == null ? -1 : p.LastIndexOf('\\');
                if (cut < 1 || p.IndexOf(".xex", cut, StringComparison.OrdinalIgnoreCase) < 0) continue;
                bool def = m.Groups[1].Value.Equals("Default", StringComparison.OrdinalIgnoreCase);
                int kind = Classify(p);
                if (kind == Other && !def) continue;          // un boton suele abrir una aplicacion suelta
                Add(l, p.Substring(0, cut), kind, def);
            }
            foreach (string a in AuroraFolders) if (HasFiles(fs, "\\" + a)) Add(l, "\\" + a, Aurora, false);
            foreach (string[] o in OtherFolders) if (HasFiles(fs, "\\" + o[0])) Add(l, "\\" + o[0], int.Parse(o[1]), false);
            return l;
        }
        private static bool HasFiles(SetFs fs, string dir) { return fs.Names(dir, false).Count > 0; }

        public static int Primary(List<DashEntry> l, int setting)
        {
            if (setting != Auto) return setting;
            DashEntry d = l.FirstOrDefault(e => e.IsDefault) ?? l.FirstOrDefault();
            return d == null ? Auto : d.Kind;
        }

        // Solo carpetas que Aurora (o la elegida a mano) ya creo para el Manager.
        public static void ImageDirs(SetFs fs, List<DashEntry> l, bool manualPath, List<string> ours, List<string> gameData)
        {
            for (int i = 0; i < l.Count; ++i)
            {
                if (l[i].Kind != Aurora && l[i].Kind != Freestyle && !(manualPath && i == 0)) continue;
                string gd = l[i].Dir + "\\Data\\GameData";
                List<string> names = fs.Names(gd, true);
                if (names.Count == 0) continue;
                gameData.Add(gd);
                ours.AddRange(names.Where(IsOurTitleDir).Select(n => gd + "\\" + n));
            }
        }
    }

    // ---- lista de cambios (set_release.h) -------------------------------------------------
    public sealed class SetTarget
    {
        public string Plugin = "\\AnyLink360.xex";
        public readonly List<KeyValuePair<string, byte[]>> Inis = new List<KeyValuePair<string, byte[]>>();
        public readonly List<string> AuroraDirs = new List<string>(), GameData = new List<string>();
        public readonly HashSet<string> KeepFirmware = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
    }

    public static class SetPlanner
    {
        public static readonly string[] AuroraAssets = { "GCFFFF3601.asset", "BKFFFF3601.asset", "GLFFFF3601.asset" };
        public const string AuroraShots = "SSFFFF3601.asset";

        // Las capturas solo se ponen donde no hay ninguna o siguen las que puso AnyLink: pueden ser
        // del usuario. Hasta 2048 bytes es solo la cabecera, el archivo vacio que crea Aurora.
        private static bool MayPlaceShots(SetFs fs, string at, SetRecord before)
        {
            byte[] cur = fs.Read(at);
            if (cur == null || cur.Length <= 2048) return true;
            string sha = SetEngine.Sha(cur);
            return before.Files.Any(f => f.Path.EndsWith("\\" + AuroraShots, StringComparison.OrdinalIgnoreCase) && f.Sha == sha);
        }
        public const string FactoryPresets = "59da5a0cba3afb7167c6d55e3d90a38e3fc2572d9c183f1607ae112d8e90b8ac";

        // Copia de src\common\legacy_files.h (tests\installer compara las dos).
        public static readonly string[][] Legacy = {
            // LEGACY inicio
            new[] { "A", "firmware\\rtl8192ee_fw.bin", "40b7a23507f4190758bc616e0293c4e5bae43a8216a89f79272a654018b8e430" },
            new[] { "A", "firmware\\rtl8192eu_fw.bin", "7dcaafe1ff55322f04c100780d05f99bba434a4d584288ae10bfcc41ad52adf8" },
            new[] { "A", "firmware\\firmware.pack.tmp", null },
            new[] { "A", "firmware\\pack_manifest.tmp", null },
            new[] { "A", "assets_pack.tmp", null },
            new[] { "M", "AnyLink360_Manager_update.xex", null },
            new[] { "M", "AnyLink360_update.ini", null },
            new[] { "P", "AnyLink360_update.xex", null },
            new[] { "P", "AnyLink360.xex.dl", null },
            new[] { "G", "BKFFFF3601.asset", "a5f157e2b696633c96ffcfcae6b2101fa55f7bee2f01fce022361f0782ad3f99" },
            new[] { "G", "BKFFFF3601.asset", "e280487cdb08c3a424929bfb4c445c8572a1dab57181cd6b6c8cec2b979e4800" },
            new[] { "G", "BKFFFF3601.asset", "aadbf9144c13eb6c54ffcf6e4f739e2627101649ab9bf22ed17dd8c3071c09d1" },
            new[] { "G", "BKFFFF3601.asset", "f2920fbdc39ec4bfb7a710e1d6655dd41834bede44d60784e92877d158e1d96b" },
            new[] { "G", "BKFFFF3601.asset", "b401373ab8a75524a87e0b6220384f96761df95999ca467fd094850b256e27d2" },
            new[] { "G", "GCFFFF3601.asset", "dad95e9c51e30299183d9c68163ee7fe36500c9b30e55c9d5b50cfd397d096ce" },
            new[] { "G", "GCFFFF3601.asset", "8010ecffa890124c51ae494c4651df7504b20663cbce1d6c804108599ae48ad0" },
            new[] { "G", "GCFFFF3601.asset", "749f341b5acd2f763017582fa8725ebf9439ac42e99b26d47e54322cfc7ba6bd" },
            new[] { "G", "GCFFFF3601.asset", "e5a92befa28e82c52b0ef27ea00939c9168c531030dc1a7ab6b0312929b6fcbd" },
            new[] { "G", "GCFFFF3601.asset", "5b4c21445a1d082f625a1dd6e6c3d98f1bd845848926aee0e54f0644de2480af" },
            new[] { "G", "GLFFFF3601.asset", "20db04f8d093e1497f432fcc71bac848191bb5e60dec0f2d768863d237f9a00b" },
            new[] { "G", "GLFFFF3601.asset", "4af3d8e89f95e707459d3c288d5be19a2201d2fe9cad344083ea16fac0a39614" },
            new[] { "G", "GLFFFF3601.asset", "a49258da160274810dbb653d22666d9e511c3fbc9ef9e12e26b00362b492d9ee" },
            new[] { "G", "GLFFFF3601.asset", "8c710bcc174a9933d067e19ed0f4341605c8ac37786d1ca027b418db8d347e12" },
            new[] { "G", "GLFFFF3601.asset", "077c4bf31561cdf66f0228ec0b3031bb0ecbac30d7bcd65360396944e655f980" },
            // LEGACY fin
        };

        // Otras copias del plugin que pusieron versiones anteriores: dos cargadas a la vez chocan.
        public static readonly string[] PluginCopies = {
            "\\AnyLink360.xex", "\\Plugins\\AnyLink360.xex", "\\Apps\\AnyLink 360\\AnyLink360.xex", "\\PeerPressure\\AnyLink360.xex",
            "\\AnyLink360_RGH.xex", "\\AnyLink360_RGH_JTAG.xex", "\\AnyLink360_XeUnshackle.xex", "\\AnyLink360_PeerPressure.xex",
            "\\Plugins\\AnyLink360_RGH.xex", "\\Plugins\\AnyLink360_RGH_JTAG.xex", "\\Plugins\\AnyLink360_XeUnshackle.xex",
            "\\PeerPressure\\AnyLink360_PeerPressure.xex" };

        private static void Add(SetPlan p, SetKind kind, string path, byte[] data, string sha)
        {
            if (path.Contains("..") || path.Length >= 200) throw new InvalidDataException(path);
            if (kind != SetKind.Delete && p.Items.Any(i => i.Kind != SetKind.Delete && string.Equals(i.Path, path, StringComparison.OrdinalIgnoreCase)))
                throw new InvalidDataException(path);
            p.Items.Add(new SetItem { Kind = kind, Path = path, Data = data, Sha = sha });
        }

        // isOurs: el .xex es de AnyLink aunque sea tan viejo que no lleve marcas.
        public static SetPlan Build(SetFs fs, SetSource s, SetTarget t, Func<byte[], bool> isOurs)
        {
            var p = new SetPlan { Version = s.Version, Build = s.Build };
            SetRecord before = SetRecord.Parse(fs.Read(SetRecord.File));
            var now = new SetRecord { Version = s.Version, Build = s.Build, Variant = Hack.Key(s.Hack) };
            foreach (SetFile f in s.Files)
            {
                string path = SetRecord.PackPath(f.Role, f.Name);
                if (path == null) continue;                       // de una version posterior: no se conoce
                string leaf = path.Substring(path.LastIndexOf('\\') + 1), sha = SetEngine.Sha(f.Data);
                if (f.Role == Role.Firmware && t.KeepFirmware.Contains(leaf)) continue;
                if (f.Name == "xw.presets")
                {
                    byte[] cur = fs.Read(path);
                    if (cur != null && cur.Length > 0 && SetEngine.Sha(cur) != FactoryPresets && SetEngine.Sha(cur) != sha) continue;
                }
                Add(p, SetKind.Data, path, f.Data, sha);
                now.Files.Add(new SetRecord.Entry { Role = f.Role, Path = path, Sha = sha, Size = f.Data.Length });
                if (f.Role == Role.Assets && AuroraAssets.Contains(f.Name))
                    foreach (string dir in t.AuroraDirs) Add(p, SetKind.Data, dir + "\\" + f.Name, f.Data, sha);
                if (f.Role == Role.Assets && f.Name == AuroraShots)
                    foreach (string dir in t.AuroraDirs)
                        if (MayPlaceShots(fs, dir + "\\" + f.Name, before)) Add(p, SetKind.Data, dir + "\\" + f.Name, f.Data, sha);
            }
            string mgr = SetRecord.ManagerDir + "\\default.xex";
            Add(p, SetKind.Manager, mgr, s.Manager, SetEngine.Sha(s.Manager));
            Add(p, SetKind.Plugin, t.Plugin, s.Plugin, SetEngine.Sha(s.Plugin));
            now.Files.Insert(0, new SetRecord.Entry { Role = Role.Manager, Path = mgr, Sha = SetEngine.Sha(s.Manager), Size = s.Manager.Length });
            now.Files.Insert(0, new SetRecord.Entry { Role = Role.Plugin, Path = t.Plugin, Sha = SetEngine.Sha(s.Plugin), Size = s.Plugin.Length });
            Array.Copy(s.Pack, now.Pack, 6);
            foreach (var ini in t.Inis) Add(p, SetKind.Loader, ini.Key, ini.Value, SetEngine.Sha(ini.Value));
            Add(p, SetKind.Keep, SetRecord.Apps + "\\config.ini", null, "");

            // Lo que sobra: solo lo que se instalo y sigue sin cambios.
            foreach (SetRecord.Entry f in before.Files)
                if (SetRecord.IsStale(f, now, t.KeepFirmware)) Add(p, SetKind.Delete, f.Path, null, f.Sha);
            foreach (string[] l in Legacy.Where(x => x[2] != null))
            {
                if (l[0] == "G") foreach (string gd in t.GameData) Add(p, SetKind.Delete, gd + "\\FFFF3601_00000000\\" + l[1], null, l[2]);
                else if (!t.KeepFirmware.Contains(l[1].Substring(l[1].LastIndexOf('\\') + 1))) Add(p, SetKind.Delete, SetRecord.Apps + "\\" + l[1], null, l[2]);
            }
            foreach (string c in PluginCopies)
            {
                if (string.Equals(c, t.Plugin, StringComparison.OrdinalIgnoreCase)) continue;
                byte[] d = fs.Read(c);
                if (d != null && d.Length > 0 && isOurs(d)) Add(p, SetKind.Delete, c, null, SetEngine.Sha(d));
            }
            byte[] rec = now.ToBytes();
            Add(p, SetKind.Data, SetRecord.File, rec, SetEngine.Sha(rec));

            // Lo que habia, para poder volver.
            string v, b;
            p.FromVariant = Installed(fs, t, isOurs, out v, out b);
            p.FromVersion = v;
            p.FromBuild = b;
            return p;
        }

        // Version, compilacion y variante puestas ahora: el registro o, sin el, las marcas del plugin.
        public static string Installed(SetFs fs, SetTarget t, Func<byte[], bool> isOurs, out string version, out string build)
        {
            SetRecord before = SetRecord.Parse(fs.Read(SetRecord.File));
            version = build = "";
            foreach (string at in new[] { t.Plugin }.Concat(PluginCopies))
            {
                byte[] d = fs.Read(at);
                int hack;
                string v, b;
                if (d == null || !isOurs(d)) continue;
                SetSource.ReadMarkers(d, out hack, out v, out b);
                version = before.Version != "" ? before.Version : v != "" ? v : "0.0.0";
                build = before.Version != "" ? before.Build : b;
                return hack == Hack.Unknown ? before.Variant : Hack.Key(hack);
            }
            return "";
        }

        // Temporales nuestros de descargas anteriores, tras una instalacion buena.
        public static void DropTemps(SetFs fs, SetEngine e, SetTarget t)
        {
            foreach (string[] l in Legacy.Where(x => x[2] == null))
                fs.Remove((l[0] == "P" ? t.Plugin.Substring(0, t.Plugin.LastIndexOf('\\')) : l[0] == "M" ? SetRecord.ManagerDir : SetRecord.Apps) + "\\" + l[1]);
            foreach (string gd in t.GameData)
                if (fs.Names(gd, true).Any(n => n == "FFFF3601_00000000")) fs.RemoveDir(gd + "\\FFFF3601_00000000");
        }

        // Un trabajo a medias del Manager es de una version que ya no toca: se olvida.
        public static void DropJob(SetFs fs, SetEngine e)
        {
            if (!fs.Exists(SetEngine.Job) && !fs.Exists(SetEngine.Sidecar(SetEngine.Job, ".new"))) return;
            e.Forget(SetEngine.Job);
            foreach (string n in fs.Names(SetEngine.DirUpdate + "\\dl", false)) fs.Remove(SetEngine.DirUpdate + "\\dl\\" + n);
            fs.RemoveDir(SetEngine.DirUpdate + "\\dl");
        }

        // Lo que hay en las carpetas de AnyLink y no se conoce: se queda y se anota.
        public static List<string> Unknown(SetFs fs, SetPlan p, SetTarget t)
        {
            var known = new HashSet<string>(p.Items.Select(i => i.Path), StringComparer.OrdinalIgnoreCase);
            var r = new List<string>();
            foreach (string d in new[] { SetRecord.Apps + "\\firmware", SetRecord.Apps + "\\licenses", SetRecord.ManagerDir, SetRecord.ManagerDir + "\\aurora_assets" })
                r.AddRange(fs.Names(d, false).Select(n => d + "\\" + n).Where(x => !known.Contains(x) && !SetRecord.IsUserFile(x) &&
                    !t.KeepFirmware.Contains(x.Substring(x.LastIndexOf('\\') + 1)) &&
                    !p.Items.Any(i => i.Path.StartsWith(x + "\\", StringComparison.OrdinalIgnoreCase))));
            return r;
        }
    }
}
