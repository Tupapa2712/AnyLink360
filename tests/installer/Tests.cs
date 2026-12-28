// SPDX-License-Identifier: GPL-3.0-or-later
// Instalador de PC: nucleo, cortes en cada paso, FTP de verdad contra un servidor local y textos.
//   installer_tests <carpeta vacia de trabajo> <raiz del repositorio> [set_tool.exe]
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;

namespace AnyLink360Installer
{
    // Disco en memoria que se corta o falla en la operacion que se diga.
    internal sealed class MemFs : SetFs
    {
        public Dictionary<string, byte[]> Files = new Dictionary<string, byte[]>(StringComparer.OrdinalIgnoreCase);
        public HashSet<string> Dirs = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        public int Ops, FailAt = -1;
        public bool Dead, Forever, Throws;
        public long Free = -1;
        public bool UsbAway;
        public override bool Mounted(string path) { return !UsbAway; }

        private bool Bad()          // true: esta operacion falla
        {
            bool hit = Dead || Ops == FailAt;
            ++Ops;
            if (hit && Forever) Dead = true;
            if (hit && (Throws || Dead)) throw new IOException("corte");
            return hit;
        }
        private void Alive() { if (Dead) throw new IOException("corte"); }
        private static string Parent(string p) { int i = p.LastIndexOf('\\'); return p.Substring(0, i); }
        private bool HasDir(string d) { return d == "" || d.EndsWith(":") || Dirs.Contains(d); }

        public override byte[] Read(string p) { Alive(); byte[] d; return Files.TryGetValue(p, out d) ? (byte[])d.Clone() : null; }
        public override bool Exists(string p) { Alive(); return Files.ContainsKey(p); }
        public override bool Write(string p, byte[] d)
        {
            Alive();
            if (!HasDir(Parent(p))) return false;
            if (Ops == FailAt) Files[p] = d.Take(d.Length / 2).ToArray();     // a medias
            if (Bad()) return false;
            Files[p] = (byte[])d.Clone();
            return true;
        }
        public override bool Rename(string a, string b)
        {
            if (Bad() || !Files.ContainsKey(a) || Files.ContainsKey(b)) return false;
            Files[b] = Files[a]; Files.Remove(a);
            return true;
        }
        public override bool Remove(string p) { Alive(); if (!Files.ContainsKey(p)) return false; if (Bad()) return false; return Files.Remove(p); }
        public override bool MakeDir(string p) { Alive(); if (Dirs.Contains(p)) return true; if (Bad() || !HasDir(Parent(p))) return false; Dirs.Add(p); return true; }
        public override bool RemoveDir(string p)
        {
            Alive();
            if (!Dirs.Contains(p) || Files.Keys.Concat(Dirs).Any(f => f.StartsWith(p + "\\", StringComparison.OrdinalIgnoreCase))) return false;
            if (Bad()) return false;
            return Dirs.Remove(p);
        }
        public override List<string> Names(string dir, bool dirs)
        {
            Alive();
            return (dirs ? (IEnumerable<string>)Dirs : Files.Keys).Where(f => f.LastIndexOf('\\') == dir.Length && f.StartsWith(dir + "\\", StringComparison.OrdinalIgnoreCase))
                .Select(f => f.Substring(dir.Length + 1)).ToList();
        }
        public override long FreeBytes() { return Free; }

        public MemFs Clone()
        {
            var m = new MemFs();
            foreach (var f in Files) m.Files[f.Key] = f.Value;
            foreach (var d in Dirs) m.Dirs.Add(d);
            return m;
        }
        public void Put(string p, string text)
        {
            for (int i = 1; i < p.Length; ++i) if (p[i] == '\\' && p[i - 1] != ':') Dirs.Add(p.Substring(0, i));
            Files[p] = Encoding.Latin1.GetBytes(text);
        }
        // Lo que ve el usuario: sin las copias ni el diario.
        public string Look()
        {
            return string.Join("\n", Files.Where(f => !f.Key.StartsWith("\\AnyLink\\", StringComparison.OrdinalIgnoreCase))
                .OrderBy(f => f.Key, StringComparer.OrdinalIgnoreCase).Select(f => f.Key.ToLowerInvariant() + "=" + SetEngine.Sha(f.Value)));
        }
    }

    internal sealed class FakeNet : ISetNet
    {
        public Dictionary<string, byte[]> Files = new Dictionary<string, byte[]>();
        public string Cut;
        public List<string> Asked = new List<string>();
        public int Get(string url, long max, out byte[] d)
        {
            string name = url.Substring(url.LastIndexOf('/') + 1);
            Asked.Add(name);
            d = null;
            if (name == Cut) return 0;
            return Files.TryGetValue(name, out d) ? (d.Length > max ? 0 : 200) : 404;
        }
    }

    internal static class Tests
    {
        private static int ok, bad;
        private static void Ck(bool c, string what) { if (c) ++ok; else { ++bad; Console.WriteLine("FALLO: " + what); } }

        private static byte[] Xex(string variant, string version, string build, string extra)
        {
            return Encoding.ASCII.GetBytes("XEX2 " + extra + " ANYLINK_BUILD_VARIANT=" + variant + " ANYLINK_RELEASE_VERSION=" + version + " ANYLINK_BUILD_ID=" + build + " fin");
        }

        private static byte[] Pack(params string[] nameData)
        {
            var m = new MemoryStream();
            var w = new BinaryWriter(m);
            w.Write(Encoding.ASCII.GetBytes("ALFWPACK")); w.Write(1u); w.Write((uint)nameData.Length / 2);
            for (int i = 0; i < nameData.Length; i += 2)
            {
                byte[] d = Encoding.ASCII.GetBytes(nameData[i + 1]);
                w.Write((ushort)nameData[i].Length); w.Write(Encoding.ASCII.GetBytes(nameData[i])); w.Write((uint)d.Length); w.Write(d);
            }
            w.Flush();
            return m.ToArray();
        }

        private static FakeNet Release(string version, string build, string tag, bool oldFw)
        {
            var n = new FakeNet();
            n.Files["AnyLink360_RGH.xex"] = Xex("RGH", version, build, tag);
            n.Files["AnyLink360_XeUnshackle.xex"] = Xex("XE", version, build, tag);
            n.Files["AnyLink360_PeerPressure.xex"] = Xex("PEERPRESSURE", version, build, tag);
            n.Files["AnyLink360_Manager.xex"] = Xex("MANAGER", version, build, "manager " + tag);
            n.Files["AnyLink360_firmware.pack"] = oldFw ? Pack("a_fw.bin", "fw a " + tag, "vieja_fw.bin", "se va") : Pack("a_fw.bin", "fw a " + tag, "nueva_fw.bin", "entra");
            n.Files["AnyLink360_assets.pack"] = Pack("GCFFFF3601.asset", "gc" + tag, "BKFFFF3601.asset", "bk" + tag, "GLFFFF3601.asset", "gl" + tag,
                                                     "nxeart", "nx" + tag, "xw.presets", "de fabrica " + tag, "pads.db", "pads" + tag);
            n.Files["AnyLink360_licenses.pack"] = Pack("LICENSE", "gpl", "mt76/BSD.txt", "bsd " + tag);
            Seal(n, version, build);
            return n;
        }
        private static void Seal(FakeNet n, string version, string build)
        {
            Func<string, string, string, string> f = (name, variant, role) => "{\"file\":\"" + name + "\",\"variant\":\"" + variant + "\",\"role\":\"" + role +
                "\",\"size\":" + n.Files[name].Length + ",\"sha256\":\"" + SetEngine.Sha(n.Files[name]) + "\"}";
            n.Files["update_manifest.json"] = Encoding.UTF8.GetBytes("{\"schema\":1,\"version\":\"" + version + "\",\"build\":\"" + build +
                "\",\"channel\":\"stable\",\"min_version\":\"4.1.0\",\"future\":[1,{\"a\":null}],\"files\":[" + string.Join(",", new[] {
                f("AnyLink360_RGH.xex", "rgh", "plugin"), f("AnyLink360_XeUnshackle.xex", "xe", "plugin"), f("AnyLink360_PeerPressure.xex", "pp", "plugin"),
                f("AnyLink360_Manager.xex", "all", "manager"), f("AnyLink360_firmware.pack", "all", "firmware"), f("AnyLink360_assets.pack", "all", "assets"),
                f("AnyLink360_licenses.pack", "all", "licenses"), f("AnyLink360_licenses.pack", "all", "algo_nuevo") }) + "]}");
            Sums(n);
        }
        private static void Sums(FakeNet n)
        {
            n.Files["SHA256SUMS.txt"] = Encoding.ASCII.GetBytes(string.Concat(n.Files.Where(x => !x.Key.StartsWith("SHA256SUMS")).Select(x => SetEngine.Sha(x.Value) + "  " + x.Key + "\n")));
        }
        private static SetSource Fetch(FakeNet n, int hack) { return ReleaseSource.Fetch(n, "https://x/", hack, new byte[64], null, null); }
        private static RelError Error(FakeNet n, byte[] key = null)
        {
            try { ReleaseSource.Fetch(n, "https://x/", Hack.Rgh, key ?? new byte[64], null, null); return RelError.None; }
            catch (ReleaseException e) { return e.Error; }
        }

        private const string B1 = "20260101-0101+aaaaaaaa", B2 = "20260202-0202+bbbbbbbb", B3 = "20260303-0303+cccccccc";
        private static bool Ours(byte[] d) { int h; string v, b; return SetSource.ReadMarkers(d, out h, out v, out b); }

        private static SetTarget Target(SetFs fs, bool usbIni = false)
        {
            var t = new SetTarget();
            string ini = "[Plugins]\r\nplugin1 = Hdd:\\AnyLink360.xex\r\n";
            t.Inis.Add(new KeyValuePair<string, byte[]>("\\launch.ini", Encoding.ASCII.GetBytes(ini)));
            if (usbIni) t.Inis.Add(new KeyValuePair<string, byte[]>("Usb0:\\launch.ini", Encoding.ASCII.GetBytes(ini)));
            var dash = Dash.Scan(fs, "Default = Hdd:\\Aurora\\Aurora.xex", "Hdd:", false, 0, "");
            Dash.ImageDirs(fs, dash, false, t.AuroraDirs, t.GameData);
            t.KeepFirmware.Add("mia_fw.bin");
            return t;
        }

        private static SetResult Install(SetFs fs, SetSource s, SetTarget t, out SetPlan p)
        {
            var e = new SetEngine(fs);
            e.Recover();
            p = SetPlanner.Build(fs, s, t, Ours);
            SetResult r = e.Check(p);
            if (r == SetResult.Ok) r = e.Install(p);
            if (r == SetResult.Ok) SetPlanner.DropTemps(fs, e, t);
            return r;
        }

        // Una consola con cosas del usuario y de otros.
        private static MemFs Console_()
        {
            var fs = new MemFs();
            fs.Put("\\launch.ini", "[Plugins]\r\nplugin2 = Hdd:\\otro.xex\r\n");
            fs.Put("\\Apps\\AnyLink 360\\config.ini", "vibration=1\r\n");
            fs.Put("\\Apps\\AnyLink 360\\wifi.ini", "ssid=casa");
            fs.Put("\\Apps\\AnyLink 360\\camera_addresses.txt", "x");
            fs.Put("\\Apps\\AnyLink 360\\xw.presets", "del usuario");
            fs.Put("\\Apps\\AnyLink 360\\mappings\\mando.ini", "a=b");
            fs.Put("\\Apps\\AnyLink 360\\profiles\\4D5307E6.ini", "[pads]");
            fs.Put("\\Apps\\AnyLink 360\\firmware\\mia_fw.bin", "mio");
            fs.Put("\\Apps\\AnyLink 360\\firmware\\xone_dongle_02fe.bin", "de microsoft");
            fs.Put("\\Apps\\AnyLink 360\\firmware\\rara.bin", "desconocido");
            fs.Put("\\AnyLink\\firmware\\aic8800\\x.bin", "del usuario");
            fs.Put("\\Aurora\\Aurora.xex", "a");
            fs.Put("\\Aurora\\Data\\GameData\\FFFF3601_0000002A\\GCFFFF3601.asset", "vieja");
            fs.Put("\\Aurora\\Data\\GameData\\41560817_00000001\\GC41560817.asset", "de un juego");
            return fs;
        }
        private static readonly string[] UserFiles = { "\\Apps\\AnyLink 360\\config.ini", "\\Apps\\AnyLink 360\\wifi.ini", "\\Apps\\AnyLink 360\\camera_addresses.txt",
            "\\Apps\\AnyLink 360\\xw.presets", "\\Apps\\AnyLink 360\\mappings\\mando.ini", "\\Apps\\AnyLink 360\\profiles\\4D5307E6.ini", "\\Apps\\AnyLink 360\\firmware\\mia_fw.bin",
            "\\Apps\\AnyLink 360\\firmware\\xone_dongle_02fe.bin", "\\Apps\\AnyLink 360\\firmware\\rara.bin", "\\AnyLink\\firmware\\aic8800\\x.bin",
            "\\Aurora\\Data\\GameData\\41560817_00000001\\GC41560817.asset" };

        private static void SemverHack()
        {
            Func<string, string, int> cmp = (a, b) => SemVer.Compare(SemVer.Parse(a), SemVer.Parse(b));
            string[] up = { "4.1.0", "5.3.0", "6.0.0-alpha", "6.0.0-alpha.1", "6.0.0-alpha.beta", "6.0.0-beta", "6.0.0-beta.2", "6.0.0-beta.11", "6.0.0-rc.1", "6.0.0", "6.0.1", "6.10.0", "10.0.0" };
            for (int i = 0; i < up.Length; ++i) for (int j = 0; j < up.Length; ++j) Ck(cmp(up[i], up[j]) == i.CompareTo(j), "orden " + up[i] + " " + up[j]);
            Ck(cmp("v6.0", "6.0.0+x") == 0, "v6.0 = 6.0.0");
            foreach (string s in new[] { "", "6", "a.b", "6.0.0-", "6..0", "6.0.0 x", "70000.0.0", null }) Ck(SemVer.Parse(s) == null, "no es version: " + s);
            Ck(SemVer.Decide("6.0.0", B1, "5.3.0", B3, "", false) == UpdVerdict.Older, "5.3 no sustituye a la 6");
            Ck(SemVer.Decide("6.0.0", B1, "6.0.0", B2, "", false) == UpdVerdict.Newer, "misma version, build posterior");
            Ck(SemVer.Decide("6.0.0", B2, "6.0.0", B1, "", false) == UpdVerdict.Older, "build anterior");
            Ck(SemVer.Decide("6.0.0", B1, "6.0.0", B1, "", false) == UpdVerdict.Same, "la misma");
            Ck(SemVer.Decide("6.0.0", B1, "6.1.0-beta.1", B2, "", false) == UpdVerdict.ChannelOff, "prerelease en estable");
            Ck(SemVer.Decide("6.0.0", B1, "6.1.0-beta.1", B2, "", true) == UpdVerdict.Newer, "prerelease en pruebas");
            Ck(SemVer.Decide("3.0.0", B1, "6.0.0", B2, "4.1.0", false) == UpdVerdict.TooOld, "min_version");
            string atom = "<link href=\"https://github.com/a/b/releases/tag/v5.3.0\"/><link href=\"/releases/tag/v6.1.0-beta.1\"/><link href=\"/releases/tag/v6.0.0\"/>";
            Ck(SemVer.BestTag(atom, false) == "v6.0.0" && SemVer.BestTag(atom, true) == "v6.1.0-beta.1", "tag por canal");

            HackConfidence c;
            Ck(Hack.Detect(0, out c) == Hack.Unknown && c == HackConfidence.None, "nada");
            Ck(Hack.Detect(Hack.DiskRgh | Hack.IniHdd, out c) == Hack.Rgh && c == HackConfidence.Sure, "rgh");
            Ck(Hack.Detect(Hack.FileXeUnshackle | Hack.IniUsb, out c) == Hack.Xe && c == HackConfidence.Sure, "xe");
            Ck(Hack.Detect(Hack.FilePpLoader | Hack.DiskPp, out c) == Hack.Pp && c == HackConfidence.Sure, "pp");
            Ck(Hack.Detect(Hack.DiskRgh | Hack.FileXeUnshackle, out c) == Hack.Xe && c == HackConfidence.Conflict, "se contradicen");
            Ck(Hack.Detect(Hack.IniHdd, out c) == Hack.Rgh && c == HackConfidence.Weak, "solo launch.ini");
            Ck(Hack.Mismatch(Hack.Xe, HackConfidence.Sure, Hack.Rgh) && !Hack.Mismatch(Hack.Rgh, HackConfidence.Sure, Hack.Rgh) &&
               Hack.Mismatch(Hack.Rgh, HackConfidence.Conflict, Hack.Rgh) && !Hack.Mismatch(Hack.Unknown, HackConfidence.None, Hack.Pp), "aviso al elegir otra");
        }

        private static void ReleaseChecks()
        {
            FakeNet n = Release("6.0.0", B2, "dos", false);
            SetSource s = Fetch(n, Hack.Xe);
            Ck(s.Version == "6.0.0" && s.Build == B2 && s.Files.Count == 10 && Encoding.ASCII.GetString(s.Plugin).Contains("VARIANT=XE"), "conjunto entero de la variante");
            Ck(!n.Asked.Contains("AnyLink360_RGH.xex") && !n.Asked.Contains("AnyLink360_PeerPressure.xex"), "solo baja su variante");
            foreach (string f in n.Files.Keys.ToArray().Where(f => f != "AnyLink360_XeUnshackle.xex" && f != "AnyLink360_PeerPressure.xex"))
            {
                n.Cut = f;
                Ck(Error(n) == RelError.Net, "red cortada en " + f);
                n.Cut = null;
                byte[] was = n.Files[f];
                n.Files[f] = was.Take(was.Length - 2).ToArray();
                Ck(Error(n) != RelError.None, "recortado: " + f);
                n.Files[f] = was.Select((b, i) => i == was.Length / 2 ? (byte)(b ^ 1) : b).ToArray();
                Ck(Error(n) != RelError.None, "alterado: " + f);
                n.Files.Remove(f);
                Ck(Error(n) != RelError.None, "falta: " + f);
                n.Files[f] = was;
            }
            Ck(Error(n) == RelError.None, "vuelve a estar bien");
            var old = new FakeNet();
            old.Files["update.txt"] = new byte[10];
            Ck(Error(old) == RelError.NoManifest, "release 5.3 sin manifiesto");
            foreach (string evil in new[] { "..", "a/b.xex", "a\\\\b.xex" })
            {
                FakeNet x = Release("6.0.0", B2, "dos", false);
                x.Files["update_manifest.json"] = Encoding.UTF8.GetBytes(Encoding.UTF8.GetString(x.Files["update_manifest.json"]).Replace("AnyLink360_RGH.xex", evil));
                Sums(x);
                Ck(Error(x) == RelError.BadList, "nombre peligroso " + evil);
            }
            // Clave de prueba que solo vive en memoria.
            using (ECDsa ec = ECDsa.Create(ECCurve.NamedCurves.nistP256))
            {
                ECPoint q = ec.ExportParameters(false).Q;
                byte[] key = q.X.Concat(q.Y).ToArray();
                Ck(Error(n, key) == RelError.None, "sin .sig se acepta");
                n.Files["SHA256SUMS.sig"] = Encoding.ASCII.GetBytes(Convert.ToHexString(ec.SignHash(SHA256.HashData(n.Files["SHA256SUMS.txt"]))) + "\r\n");
                Ck(Error(n, key) == RelError.None, "firma buena");
                Ck(Error(n) == RelError.None, "sin clave no se comprueba");
                n.Files["SHA256SUMS.txt"] = n.Files["SHA256SUMS.txt"].Concat(new[] { (byte)'\n' }).ToArray();
                Ck(Error(n, key) == RelError.BadSignature, "firma de otra lista");
                n.Files["SHA256SUMS.sig"] = Encoding.ASCII.GetBytes("zz");
                Ck(Error(n, key) == RelError.BadSignature, "firma ilegible");
            }
            // Vector publico: RFC 6979 A.2.5, P-256 con SHA-256, mensaje "sample".
            byte[] pub = Convert.FromHexString("60FED4BA255A9D31C961EB74C6356D68C049B8923B61FA6CE669622E60F29FB67903FE1008B8BC99A41AE9E95628BC64F2F1B20C2D7E9F5177A3C294D4462299");
            string sig = "EFD48B2AACB6A8FD1140DD9CD45E81D69D2C877B56AAF991C34D0EA84EAF3716F7CB1C942D657C41D436C7A1B6E29F65F3E900DBB9AFF4064DC4AB2F843ACDA8";
            Ck(ReleaseSource.CheckSignature(SHA256.HashData(Encoding.ASCII.GetBytes("sample")), sig, pub) == ReleaseSource.Sig.Good, "RFC 6979");
            Ck(ReleaseSource.CheckSignature(SHA256.HashData(Encoding.ASCII.GetBytes("Sample")), sig, pub) == ReleaseSource.Sig.Bad, "RFC 6979 otro mensaje");
            foreach (byte[] p in new[] { new byte[0], Pack(), Pack("a", "b").Take(20).ToArray(), Pack("a", "b").Concat(new byte[1]).ToArray() })
            {
                bool threw = false;
                try { new SetSource().AddPack(Role.Firmware, p); } catch (InvalidDataException) { threw = true; }
                Ck(threw, "paquete roto");
            }
            Ck(SetRecord.PackPath(Role.Firmware, "../x.bin") == null && SetRecord.PackPath(Role.Firmware, "a/b.bin") == null &&
               SetRecord.PackPath(Role.Firmware, "x.exe") == null && SetRecord.PackPath(Role.Firmware, "xone_dongle_02fe.bin") == null &&
               SetRecord.PackPath(Role.Assets, "config.ini") == null && SetRecord.PackPath(Role.Licenses, "a/b/c") == null &&
               SetRecord.PackPath(Role.Licenses, "mt76/x.txt") == "\\Apps\\AnyLink 360\\licenses\\mt76\\x.txt", "rutas de los paquetes");
        }

        private static MemFs Installed(out SetSource two)
        {
            MemFs fs = Console_();
            SetPlan p;
            Ck(Install(fs, Fetch(Release("5.9.0", B1, "uno", true), Hack.Rgh), Target(fs), out p) == SetResult.Ok, "primera instalacion: " + p.Failed);
            fs.Put("\\Plugins\\AnyLink360.xex", Encoding.ASCII.GetString(Xex("RGH", "4.1.0", "", "copia vieja")));
            fs.Put("\\Plugins\\otro.xex", "XEX2 de otra persona");
            two = Fetch(Release("6.0.0", B2, "dos", false), Hack.Rgh);
            return fs;
        }

        private static void WholeInstall()
        {
            SetSource two;
            MemFs fs = Installed(out two);
            MemFs user = Console_();
            Ck(fs.Files.ContainsKey("\\Apps\\AnyLink 360\\firmware\\vieja_fw.bin"), "la primera puso su firmware");
            Ck(!fs.Files.ContainsKey(SetEngine.Pending), "la primera no tiene a que volver");
            string before = fs.Look();
            SetPlan p;
            Ck(Install(fs, two, Target(fs), out p) == SetResult.Ok, "actualizar: " + p.Failed);
            foreach (string u in UserFiles) Ck(fs.Files.ContainsKey(u) && fs.Files[u].SequenceEqual(user.Files[u]), "del usuario: " + u);
            Ck(Encoding.ASCII.GetString(fs.Files["\\AnyLink360.xex"]).Contains("dos"), "plugin nuevo");
            Ck(Encoding.ASCII.GetString(fs.Files["\\Apps\\AnyLink 360 Manager\\default.xex"]).Contains("dos"), "Manager nuevo");
            Ck(Encoding.ASCII.GetString(fs.Files["\\Aurora\\Data\\GameData\\FFFF3601_0000002A\\GCFFFF3601.asset"]) == "gcdos", "imagen en Aurora");
            Ck(!fs.Files.ContainsKey("\\Apps\\AnyLink 360\\firmware\\vieja_fw.bin") && fs.Files.ContainsKey("\\Apps\\AnyLink 360\\firmware\\nueva_fw.bin"), "firmware que sobra");
            Ck(!fs.Files.ContainsKey("\\Plugins\\AnyLink360.xex") && fs.Files.ContainsKey("\\Plugins\\otro.xex"), "copia vieja del plugin");
            Ck(!fs.Files.Keys.Any(k => k.EndsWith(".new") || k.EndsWith(".old")) && !fs.Files.ContainsKey(SetEngine.Journal), "sin restos");
            Ck(fs.Files.ContainsKey(SetEngine.Pending), "vigila el primer arranque");
            Ck(SetPlanner.Unknown(fs, p, Target(fs)).SequenceEqual(new[] { "\\Apps\\AnyLink 360\\firmware\\rara.bin" }), "lo desconocido se anota");
            Ck(new SetEngine(fs).Check(SetPlanner.Build(fs, two, Target(fs), Ours)) == SetResult.Nothing, "repetir no cambia nada");
            string v;
            var e = new SetEngine(fs);
            Ck(e.Previous(B2, out v) != null && v == "5.9.0", "hay version anterior");
            Ck(e.GoBack(B2) == RbResult.Ok && fs.Look() == before, "volver atras deja todo como estaba");
            Ck(e.Previous(B1, out v) == null, "ya no hay mas atras");
            Ck(e.GoBack(B1) == RbResult.NoBackup && fs.Look() == before, "volver sin copia no toca nada");

            // Se guardan las dos ultimas.
            Install(fs, two, Target(fs), out p);
            Install(fs, Fetch(Release("6.1.0", B3, "tres", false), Hack.Rgh), Target(fs), out p);
            Install(fs, Fetch(Release("6.2.0", "20260404-0404+d", "cuatro", false), Hack.Rgh), Target(fs), out p);
            Ck(fs.Dirs.Count(d => d.StartsWith("\\AnyLink\\backup\\")) == 2, "dos copias");
            // Una copia danada: ni se toca.
            string at = fs.Files.Keys.First(k => k.StartsWith("\\AnyLink\\backup\\6.1.0") && k.EndsWith("\\001"));
            fs.Files[at] = new byte[] { 1 };
            string look = fs.Look();
            Ck(new SetEngine(fs).GoBack("20260404-0404+d") == RbResult.Damaged && fs.Look() == look, "copia danada");

            fs = Installed(out two);
            fs.Free = 1000;
            look = fs.Look();
            Ck(Install(fs, two, Target(fs), out p) == SetResult.Space && fs.Look() == look, "sin sitio");
            fs.Free = -1;
            two.Manager = null;
            bool threw = false;
            try { Install(fs, two, Target(fs), out p); } catch (Exception) { threw = true; }
            Ck(threw && fs.Look() == look, "conjunto incompleto");
        }

        private static void EveryCut()
        {
            SetSource two;
            MemFs start = Installed(out two);
            string before = start.Look();
            MemFs good = start.Clone();
            SetPlan p;
            Install(good, two, Target(good), out p);
            int ops = good.Ops;
            string after = good.Look();
            var count = new Dictionary<string, int>();
            for (int mode = 0; mode < 3; ++mode)       // falla una vez, falla con excepcion, y corte
            {
                for (int at = 0; at < ops + 5; ++at)
                {
                    MemFs fs = start.Clone();
                    fs.FailAt = at;
                    fs.Throws = mode == 1;
                    fs.Forever = mode == 2;
                    string id = "modo " + mode + " op " + at;
                    SetResult r = SetResult.Ok;
                    try { r = Install(fs, two, Target(fs), out p); }
                    catch (IOException) { r = SetResult.Backup; }
                    string key = mode + ":" + r;
                    count[key] = count.ContainsKey(key) ? count[key] + 1 : 1;
                    bool dead = fs.Dead;
                    fs.FailAt = -1;
                    fs.Dead = false;
                    if (!dead && r != SetResult.RollbackFailed) Ck(fs.Look() == (r == SetResult.Ok ? after : before) || r == SetResult.Ok, id + " " + r);
                    // El plugin que carga launch.ini existe siempre y es uno de los dos enteros.
                    byte[] ini, px = null;
                    if (fs.Files.TryGetValue("\\launch.ini", out ini)) fs.Files.TryGetValue("\\AnyLink360.xex", out px);
                    var e = new SetEngine(fs);
                    RecoverResult rr = e.Recover();
                    Ck(rr != RecoverResult.Broken, id + " no se recupera");
                    string look = fs.Look();
                    Ck(look == before || look == after || OnlyTemps(look, before) || OnlyTemps(look, after), id + " mezclado tras recuperar (" + r + "/" + rr + ")");
                    Ck(Install(fs, two, Target(fs), out p) != SetResult.RollbackFailed && fs.Look() == after, id + " no se puede volver a instalar");
                }
            }
            Console.WriteLine("operaciones=" + ops + "  " + string.Join(" ", count.OrderBy(k => k.Key).Select(k => k.Key + "=" + k.Value)));
        }
        // Lo unico que puede quedar de mas son .new y .old sin renombrar, que nadie carga.
        private static bool OnlyTemps(string look, string want)
        {
            return string.Join("\n", look.Split('\n').Where(l => !Regex.IsMatch(l, @"\.(new|old)="))) == want;
        }

        private static int Tool(string exe, string root, string op, string build, out byte[] text)
        {
            var i = new ProcessStartInfo(exe) { UseShellExecute = false, RedirectStandardOutput = true, CreateNoWindow = true };
            foreach (string a in new[] { root, op, build }) i.ArgumentList.Add(a);
            using (var q = Process.Start(i))
            {
                var m = new MemoryStream();
                q.StandardOutput.BaseStream.CopyTo(m);
                q.WaitForExit();
                text = m.ToArray();
                return q.ExitCode;
            }
        }
        private static void Save(MemFs fs, string dir)
        {
            if (Directory.Exists(dir)) Directory.Delete(dir, true);
            Directory.CreateDirectory(dir);
            foreach (string d in fs.Dirs) if (d[0] == '\\') Directory.CreateDirectory(dir + d);
            foreach (var f in fs.Files) File.WriteAllBytes(dir + f.Key, f.Value);
        }
        private static MemFs Load(string dir)
        {
            var fs = new MemFs();
            foreach (string d in Directory.GetDirectories(dir, "*", SearchOption.AllDirectories)) fs.Dirs.Add(d.Substring(dir.Length));
            foreach (string f in Directory.GetFiles(dir, "*", SearchOption.AllDirectories)) fs.Files[f.Substring(dir.Length)] = File.ReadAllBytes(f);
            return fs;
        }

        // Lo que deja la PC a medias lo tiene que deshacer el plugin, y lo entero lo tiene que leer el Manager.
        private static void WithConsole(string work, string exe)
        {
            SetSource two;
            MemFs start = Installed(out two);
            string before = start.Look(), dir = Path.Combine(work, "consola");
            MemFs good = start.Clone();
            SetPlan p;
            Install(good, two, Target(good), out p);
            byte[] text;
            Save(good, dir);
            Ck(Tool(exe, dir, "record", "", out text) == 0 && text.SequenceEqual(good.Files[SetRecord.File]), "el Manager lee installed.txt");
            Ck(Tool(exe, dir, "guard", B2, out text) == 10 && Load(dir).Look() == before, "arranques fallidos: el plugin vuelve a la anterior");
            Save(good, dir);
            Ck(Tool(exe, dir, "goback", B2, out text) == 0 && Load(dir).Look() == before, "el Manager vuelve atras con la copia de la PC");
            int undone = 0;
            for (int at = 0; at < good.Ops; at += 2)
            {
                MemFs fs = start.Clone();
                fs.FailAt = at;
                fs.Forever = true;
                try { Install(fs, two, Target(fs), out p); } catch (IOException) { }
                Save(fs, dir);
                int r = Tool(exe, dir, "guard", B2, out text);
                if (r != 0) { ++undone; Ck(r == 10, "corte " + at + " en la consola: " + r); }
                Ck(Tool(exe, dir, "recover", "", out text) != 3, "corte " + at + ": el Manager no lo cierra");
                string look = Load(dir).Look();
                Ck(OnlyTemps(look, before) || OnlyTemps(look, good.Look()), "corte " + at + " mezclado en la consola");
            }
            Ck(undone > 5, "cortes deshechos por el plugin: " + undone);
            Console.WriteLine("consola: cortes deshechos por el plugin=" + undone);
        }

        // launch.ini que el usuario cambia despues de instalar: la PC y la consola hacen lo mismo.
        private static void UserInis(string work, string exe)
        {
            const string ini = "\\launch.ini", other = "\\Plugins\\AnyLink360.xex", foreign = "plugin3 = Hdd:\\nuevo.xex\r\n; nota\r\n[Settings]\r\nnxemini = false\r\n";
            const string head = "[Paths]\r\nDefault = Hdd:\\Aurora\\Aurora.xex\r\n[Plugins]\r\nplugin1 = Hdd:\\otro.xex\r\n";
            string fresh = head + "plugin2 = Hdd:\\AnyLink360.xex\r\n", older = head + "plugin2 = Hdd:\\Plugins\\AnyLink360.xex\r\n";
            string full = "[plugins]\n" + string.Concat(Enumerable.Range(1, 5).Select(i => "Plugin" + i + " = Hdd:\\p" + i + ".xex\n"));
            const int kept = SetEngine.IniKept, line = SetEngine.IniKept | SetEngine.IniPointed, saved = SetEngine.IniSaved;
            var cases = new[] {
                // nombre, ini de antes (null = no habia), lo que deja el usuario (null = nada), como queda (null = no esta), que se dice
                Tuple.Create("igual", older, (string)null, older, 0),
                Tuple.Create("plugin ajeno", older, fresh + foreign, older + foreign, line),
                Tuple.Create("ya carga el que vuelve", older, older + foreign, older + foreign, kept),
                Tuple.Create("linea con nota", older, head + "Plugin2=Hdd1:\\AnyLink360.xex ; mia\r\n", head + "Plugin2=Hdd:\\Plugins\\AnyLink360.xex ; mia\r\n", line),
                Tuple.Create("sin AnyLink", older, head + foreign, head.Replace("plugin1", "plugin2 = Hdd:\\Plugins\\AnyLink360.xex\r\nplugin1") + foreign, line),
                Tuple.Create("hueco", older, head + "plugin2 = \r\n", head + "plugin2 = Hdd:\\Plugins\\AnyLink360.xex \r\n", line),
                Tuple.Create("sin salto final", older, head + "[plugins]", (string)null, -1),
                Tuple.Create("lleno", older, full, older, saved),
                Tuple.Create("utf16", older, "\u00FF\u00FE[\0P\0", older, saved),
                Tuple.Create("enorme", older, fresh + ";" + new string('x', 17000), older, saved),
                Tuple.Create("no habia", (string)null, (string)null, (string)null, 0),
                Tuple.Create("no habia y cambio", (string)null, fresh + foreign, older + foreign, line),
                Tuple.Create("bom", older, "\u00EF\u00BB\u00BF" + fresh, "\u00EF\u00BB\u00BF" + older, line),
            };
            SetSource two = Fetch(Release("6.0.0", B2, "dos", false), Hack.Rgh);
            string dir = work == null ? null : Path.Combine(work, "inis");
            int cuts = 0;
            foreach (var c in cases)
            {
                MemFs start = Console_();
                start.Put(other, Encoding.ASCII.GetString(Xex("RGH", "5.9.0", B1, "uno")));
                if (c.Item2 == null) start.Remove(ini); else start.Put(ini, c.Item2);
                var t = new SetTarget();
                t.Inis.Add(new KeyValuePair<string, byte[]>(ini, Encoding.ASCII.GetBytes(fresh)));
                MemFs fs = start.Clone();
                SetPlan p;
                Ck(Install(fs, two, t, out p) == SetResult.Ok, c.Item1 + ": instalar " + p.Failed);
                if (c.Item3 != null) fs.Put(ini, c.Item3);
                MemFs begin = fs.Clone(), want = start.Clone();
                if (c.Item4 == null) want.Remove(ini); else want.Put(ini, c.Item4);
                if (c.Item5 == saved) want.Put(ini + ".bak", c.Item3);
                fs.Ops = 0;
                var e = new SetEngine(fs);
                RbResult r = e.GoBack(B2);
                int ops = fs.Ops;
                Ck(r == RbResult.Ok, c.Item1 + ": " + r);
                if (c.Item5 >= 0) Ck(fs.Look() == want.Look() && e.Inis == c.Item5, c.Item1 + ": ini " + e.Inis + "\n" + Encoding.Latin1.GetString(fs.Read(ini) ?? new byte[0]));
                if (exe != null)
                {
                    byte[] text;
                    Save(begin, dir);
                    int q = Tool(exe, dir, "goback", B2, out text);
                    Ck(q == e.Inis * 16 && Load(dir).Look() == fs.Look(), c.Item1 + ": la consola hace otra cosa: " + q + "\n" + (File.Exists(dir + ini) ? File.ReadAllText(dir + ini, Encoding.Latin1) : ""));
                }
                for (int at = 0; at < ops; ++at)
                {
                    MemFs cut = begin.Clone();
                    cut.Ops = 0;
                    cut.FailAt = at;
                    cut.Forever = true;
                    try { new SetEngine(cut).GoBack(B2); } catch (IOException) { }
                    cut.FailAt = -1;
                    cut.Dead = false;
                    ++cuts;
                    if (exe != null && at % 5 == 0)               // lo empieza la PC y lo acaba la consola
                    {
                        byte[] text;
                        Save(cut, dir);
                        Ck(Tool(exe, dir, "recover", "", out text) != 3, c.Item1 + ": la consola no acaba el corte " + at);
                        cut = Load(dir);
                    }
                    else Ck(new SetEngine(cut).Recover() != RecoverResult.Broken, c.Item1 + ": corte " + at + " no se recupera");
                    string look = cut.Look(), whole = fs.Look();
                    Func<string, string> live = x => string.Join("\n", x.Split('\n').Where(l => !Regex.IsMatch(l, @"\.(new|old|bak|bnw)=")));
                    Ck(live(look) == live(whole) || live(look) == live(begin.Look()), c.Item1 + ": corte " + at + " mezclado");
                    if (live(look) == live(begin.Look())) new SetEngine(cut).GoBack(B2);
                    Ck(live(cut.Look()) == live(whole), c.Item1 + ": corte " + at + " no se puede repetir");
                    if (c.Item5 == saved) Ck(cut.Read(ini + ".bak").SequenceEqual(begin.Read(ini)), c.Item1 + ": corte " + at + " pierde el del usuario");
                }
            }
            // En una unidad que ya no esta.
            {
                MemFs start = Console_();
                start.Put(other, Encoding.ASCII.GetString(Xex("RGH", "5.9.0", B1, "uno")));
                start.Dirs.Add("Usb0:");
                SetPlan p;
                Ck(Install(start, two, Target(start, true), out p) == SetResult.Ok, "usb: instalar " + p.Failed);
                string look = start.Look();
                start.UsbAway = true;
                Ck(new SetEngine(start).GoBack(B2) == RbResult.Drive && start.Look() == look, "usb quitado: no se toca nada");
                string backup = start.Files.Keys.First(k => k.EndsWith("\\index.txt")).Split('\\')[3];
                start.Put(SetEngine.Journal, "state=apply\r\nbackup=" + backup + "\r\nbuild=x\r\nend=1\r\n");
                Ck(new SetEngine(start).Recover() == RecoverResult.Broken && start.Files.ContainsKey("Usb0:\\launch.ini") && start.Files.ContainsKey(SetEngine.Journal), "usb quitado: sigue pendiente");
                start.UsbAway = false;
                Ck(new SetEngine(start).Recover() == RecoverResult.Restored && !start.Files.ContainsKey("Usb0:\\launch.ini"), "usb de vuelta: se termina");
            }
            Console.WriteLine("ini del usuario: casos=" + cases.Length + " cortes=" + cuts);
        }

        private static void Disk(string work)
        {
            SetSource two;
            string dir = Path.Combine(work, "unidad");
            Save(Installed(out two), dir);
            string before = Load(dir).Look();
            File.SetAttributes(dir + "\\AnyLink360.xex", FileAttributes.ReadOnly);
            var fs = new DiskFs(dir);
            SetPlan p;
            // Un archivo abierto por otro programa: no se puede sustituir y vuelve todo.
            using (File.Open(dir + "\\Apps\\AnyLink 360 Manager\\default.xex", FileMode.Open, FileAccess.Read, FileShare.Read))
                Ck(Install(fs, two, Target(fs), out p) == SetResult.RolledBack && Load(dir).Look() == before, "archivo en uso: " + p.Failed);
            SetResult r = Install(fs, two, Target(fs), out p);
            Ck(r == SetResult.Ok, "disco: " + r + " " + p.Failed);
            Ck(new SetEngine(fs).GoBack(B2) == RbResult.Ok && Load(dir).Look() == before, "disco: volver");
            bool threw = false;
            try { fs.Read("\\..\\x"); } catch (IOException) { threw = true; }
            Ck(threw, "fuera de la unidad");
        }

        private static void Ftp(string work)
        {
            string top = Path.Combine(work, "ftp"), dir = top + "\\Hdd1";
            for (int mode = 0; mode < 3; ++mode)      // normal, sin cambiar nombres, sin listados
            {
                SetSource two;
                Save(Installed(out two), dir);
                Directory.CreateDirectory(top + "\\Usb0");
                using (var srv = new FtpServer(top) { NoRename = mode == 1, NoList = mode == 2 })
                {
                    string before = Load(dir).Look();
                    var fs = new FtpFs("127.0.0.1:" + srv.Port, "xbox", "xbox", "/Hdd1");
                    Ck(fs.Probe() && fs.CanRename == (mode != 1) && fs.CanList == (mode != 2), "ftp " + mode + ": prueba del servidor");
                    SetPlan p;
                    SetTarget t = Target(fs, true);
                    if (mode != 2) Ck(t.AuroraDirs.Count == 1, "ftp " + mode + ": carpeta de Aurora");
                    var time = Stopwatch.StartNew();
                    SetResult r = Install(fs, two, t, out p);
                    Ck(r == SetResult.Ok, "ftp " + mode + ": " + r + " " + p.Failed);
                    Console.WriteLine("ftp modo " + mode + ": " + time.ElapsedMilliseconds + " ms, " + srv.Writes + " cambios");
                    Ck(File.Exists(top + "\\Usb0\\launch.ini"), "ftp " + mode + ": launch.ini del USB");
                    Ck(File.ReadAllBytes(dir + "\\AnyLink360.xex").SequenceEqual(two.Plugin), "ftp " + mode + ": plugin");
                    fs = new FtpFs("127.0.0.1:" + srv.Port, "xbox", "xbox", "/Hdd1");
                    fs.Probe();
                    Ck(new SetEngine(fs).GoBack(B2) == RbResult.Ok && Load(dir).Look() == before && !File.Exists(top + "\\Usb0\\launch.ini"), "ftp " + mode + ": volver");
                }
            }
            for (int at = 3; at < 90; at += 29)
            {
                SetSource two;
                Save(Installed(out two), dir);
                string before = Load(dir).Look();
                using (var srv = new FtpServer(top))
                {
                    var fs = new FtpFs("127.0.0.1:" + srv.Port, "x", "x", "/Hdd1");
                    fs.Probe();
                    SetTarget t = Target(fs);
                    SetPlan p;
                    srv.DieAfter = at;
                    SetResult r = SetResult.Ok;
                    try { r = Install(fs, two, t, out p); } catch (IOException) { r = SetResult.Backup; }
                    Ck(r != SetResult.Ok, "ftp cortado en " + at + ": " + r);
                    srv.DieAfter = -1;
                    fs = new FtpFs("127.0.0.1:" + srv.Port, "x", "x", "/Hdd1");
                    Ck(new SetEngine(fs).Recover() != RecoverResult.Broken && OnlyTemps(Load(dir).Look(), before), "ftp cortado en " + at + ": al volver");
                }
            }
            Ck(FtpFs.EntryName("-rw-r--r--   1 root  root    2076672 Dec 25 2026 AnyLink360 x.xex\r") == "AnyLink360 x.xex", "listado unix");
            Ck(FtpFs.EntryName("12-25-26  10:33AM       <DIR>          Apps") == "Apps" && FtpFs.EntryName("/Hdd1/Apps/") == "Apps", "otros listados");
        }

        private static void Dashes(string repo)
        {
            var fs = new MemFs();
            fs.Put("\\Apps\\Omni360\\Omni360.xex", "x");
            fs.Put("\\Dash\\Aurora\\Aurora.xex", "x");
            fs.Put("\\Dash\\Aurora\\Data\\GameData\\FFFF3601_00000000\\GCFFFF3601.asset", "x");
            fs.Put("\\Dash\\Aurora\\Data\\GameData\\FFFF3601_0000001F\\GCFFFF3601.asset", "x");
            var l = Dash.Scan(fs, "Default = Hdd:\\Apps\\Omni360\\Omni360.xex ; x\r\nBUT_A = Hdd:\\Juegos\\cosa.xex\r\nBUT_X = Usb0:\\Series360\\default.xex", "Hdd:", false, 0, "");
            Ck(l.Count == 2 && Dash.Primary(l, 0) == Dash.Omni360 && Dash.Primary(l, Dash.Nexus) == Dash.Nexus, "varios dashboards");
            var a = new List<string>(); var g = new List<string>();
            Dash.ImageDirs(fs, l, false, a, g);
            Ck(a.Count == 1 && a[0].EndsWith("FFFF3601_0000001F") && g.Count == 1, "solo la carpeta que creo Aurora");
            Ck(Dash.Scan(fs, "Default = Usb0:\\Series360\\default.xex", "Hdd:", true, 0, "").Any(e => e.Kind == Dash.Series360 && e.Dir == "Usb0:\\Series360"), "otra unidad por FTP");
            l = Dash.Scan(fs, "", "Hdd:", false, Dash.Other, "Hdd1:/Mio/");
            Ck(l[0].Dir == "\\Mio" && l[0].Kind == Dash.Other, "carpeta elegida a mano");
            Ck(Dash.Scan(fs, "", "Hdd:", false, 0, "Hdd:\\..\\x").All(e => !e.Dir.Contains("..")), "ruta con ..");

            // Las carpetas donde buscar, iguales en C++ y en C#.
            string det = File.ReadAllText(Path.Combine(repo, "src", "common", "dash_detect.h"));
            var auroras = Regex.Matches(det, "\\{ \"([^\"]+)\", DASH_AURORA \\}").Select(m => m.Groups[1].Value.Replace("\\\\", "\\")).OrderBy(x => x);
            Ck(auroras.SequenceEqual(Dash.AuroraFolders.OrderBy(x => x)) && det.Contains("\"" + SetPlanner.AuroraShots + "\""), "dash_detect.h = SetInstaller.cs");

            // Capturas: opcionales en el paquete, y nunca encima de las del usuario.
            const string at = "\\Aurora\\Data\\GameData\\FFFF3601_0000002A\\SSFFFF3601.asset";
            foreach (byte[] was in new[] { null, new byte[2048], Encoding.ASCII.GetBytes(new string('u', 4000)) })
            {
                bool user = was != null && was.Length > 2048;
                MemFs c = Console_();
                if (was != null) c.Files[at] = was;
                foreach (string tag in new[] { "1", "2" })
                {
                    SetSource s = Fetch(Release("6.0." + tag, tag == "1" ? B1 : B2, tag, false), Hack.Rgh);
                    byte[] ss = Encoding.ASCII.GetBytes(new string(tag[0], 5000));
                    s.Files.Add(new SetFile { Role = Role.Assets, Name = SetPlanner.AuroraShots, Data = ss });
                    SetPlan p;
                    Ck(Install(c, s, Target(c), out p) == SetResult.Ok, "capturas: instalar " + tag);
                    Ck(c.Files[at].SequenceEqual(user ? was : ss), "capturas " + tag + (user ? ": las del usuario se quedan" : ": puestas"));
                    Ck(c.Files["\\Apps\\AnyLink 360 Manager\\aurora_assets\\SSFFFF3601.asset"].SequenceEqual(ss), "capturas " + tag + ": junto al Manager");
                }
            }

            // Las listas compartidas dicen lo mismo en C++ y en C#.
            string h = File.ReadAllText(Path.Combine(repo, "src", "common", "legacy_files.h"));
            var rows = Regex.Matches(h, "\\{ '(.)', \"([^\"]+)\", (?:\"([0-9a-f]{64})\"|NULL) \\}").Select(m => m.Groups[1].Value + "|" + m.Groups[2].Value.Replace("\\\\", "\\") + "|" + m.Groups[3].Value);
            Ck(rows.SequenceEqual(SetPlanner.Legacy.Select(x => x[0] + "|" + x[1] + "|" + x[2])) && h.Contains(SetPlanner.FactoryPresets), "legacy_files.h = SetInstaller.cs");
            string rec = File.ReadAllText(Path.Combine(repo, "src", "common", "set_record.h"));
            string names = rec.Substring(rec.IndexOf("kNames[] = {"));
            foreach (Match m in Regex.Matches(names.Substring(0, names.IndexOf("};")), "\"([^\"]+)\"")) Ck(SetRecord.IsUserFile("\\Apps\\AnyLink 360\\" + m.Groups[1].Value), "del usuario: " + m.Groups[1].Value);
            string key = File.ReadAllText(Path.Combine(repo, "src", "common", "release_sig.h"));
            key = key.Substring(key.IndexOf("kReleasePublicKey[64] = {"));
            byte[] pubKey = Regex.Matches(key.Substring(0, key.IndexOf("};")), "0x([0-9a-f]{2})").Select(m => Convert.ToByte(m.Groups[1].Value, 16)).ToArray();
            Ck(pubKey.SequenceEqual(ReleaseSource.PublicKey), "la misma clave publica en C++ y en C#");
            if (ReleaseSource.PublicKey.All(b => b == 0)) Console.WriteLine("AVISO: sin clave publica, la firma de las releases no se comprueba.");
        }

        [STAThread]
        public static int Main(string[] a)
        {
            string work = Path.GetFullPath(a[0]);
            SemverHack();
            ReleaseChecks();
            WholeInstall();
            EveryCut();
            Dashes(a[1]);
            Disk(work);
            UserInis(work, a.Length > 2 ? a[2] : null);
            if (a.Length > 2) WithConsole(work, a[2]);
            Ftp(work);
            FormTests.Run(work, a[1], a.Length > 3 ? a[3] : null, Ck, (v, b, tag) => Release(v, b, tag, false));
            Console.WriteLine("test_installer_pc: " + (ok + bad) + " checks, " + bad + " fallos");
            return bad == 0 ? 0 : 1;
        }
    }
}
