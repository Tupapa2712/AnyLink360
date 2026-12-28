// SPDX-License-Identifier: GPL-3.0-or-later
// Los textos y el asistente entero, con una consola FTP de mentira en 127.0.0.1.
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Imaging;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Text;
using System.Text.RegularExpressions;
using System.Windows.Forms;

namespace AnyLink360Installer
{
    internal static class FormTests
    {
        private const BindingFlags All = BindingFlags.Instance | BindingFlags.NonPublic | BindingFlags.Public;
        private static T F<T>(object o, string name) { return (T)o.GetType().GetField(name, All).GetValue(o); }
        private static void Set(object o, string name, object v) { o.GetType().GetField(name, All).SetValue(o, v); }
        private static void Call(object o, string name, params object[] a) { o.GetType().GetMethod(name, All).Invoke(o, a); }

        private static void Texts(string repo, Action<bool, string> ck)
        {
            string code = string.Concat(Directory.GetFiles(Path.Combine(repo, "installer", "src"), "*.cs")
                .Where(f => !f.EndsWith("InstallerText.cs")).Select(File.ReadAllText));
            foreach (Match m in Regex.Matches(code, "\\bX\\(\"(\\w+)\"")) ck(InstallerText.Table.ContainsKey(m.Groups[1].Value), "texto sin definir: " + m.Groups[1].Value);
            foreach (var t in InstallerText.Table)
            {
                ck(code.Contains("\"" + t.Key + "\""), "texto sin usar: " + t.Key);
                Func<string, string> marks = s => string.Join(",", Regex.Matches(s, "\\{\\d\\}").Select(m => m.Value).Distinct().OrderBy(x => x));
                ck(t.Value.Length == 7 && t.Value.All(s => s.Trim() != "") && t.Value.All(s => marks(s) == marks(t.Value[0])), "idiomas de " + t.Key);
            }
        }

        private static void Payload(string dir, FakeNet n)
        {
            Action<string, byte[]> put = (p, d) => { p = Path.Combine(dir, p); Directory.CreateDirectory(Path.GetDirectoryName(p)); File.WriteAllBytes(p, d); };
            foreach (string x in new[] { "RGH", "XeUnshackle", "PeerPressure" }) put("AnyLink360_" + x + ".xex", n.Files["AnyLink360_" + x + ".xex"]);
            put("Apps\\AnyLink 360 Manager\\default.xex", n.Files["AnyLink360_Manager.xex"]);
            foreach (string x in SetPlanner.AuroraAssets) put("Apps\\AnyLink 360 Manager\\aurora_assets\\" + x, Encoding.ASCII.GetBytes("p" + x));
            put("Apps\\AnyLink 360 Manager\\nxeart", new byte[] { 1 });
            put("Apps\\AnyLink 360\\xw.presets", new byte[] { 2 });
            put("Apps\\AnyLink 360\\licenses\\LICENSE", new byte[] { 3 });
            put("firmware\\a_fw.bin", new byte[] { 4 });
        }

        private static string Tree(string dir)
        {
            return string.Join("\n", Directory.GetFiles(dir, "*", SearchOption.AllDirectories).Where(f => !f.Contains("\\AnyLink\\update\\")).OrderBy(x => x)
                .Select(f => f.Substring(dir.Length) + " " + SetEngine.Sha(File.ReadAllBytes(f))));
        }

        // ANYLINK360_TEST_PKG: carpeta de package_release.ps1 -OutDir. ANYLINK360_TEST_KEY: clave publica de la firma, en hexadecimal.
        private static void RealPackage(string dir, Action<bool, string> ck)
        {
            string pkg = Environment.GetEnvironmentVariable("ANYLINK360_TEST_PKG"), hex = Environment.GetEnvironmentVariable("ANYLINK360_TEST_KEY");
            if (string.IsNullOrEmpty(pkg)) return;
            var net = new FakeNet();
            foreach (string f in Directory.GetFiles(Path.Combine(pkg, "dist"))) net.Files[Path.GetFileName(f)] = File.ReadAllBytes(f);
            byte[] key = string.IsNullOrEmpty(hex) ? new byte[64] : Convert.FromHexString(hex);
            string un = Path.Combine(dir, "real");
            System.IO.Compression.ZipFile.ExtractToDirectory(Path.Combine(pkg, "work", "payload.zip"), un);
            for (int h = Hack.Rgh; h <= Hack.Pp; ++h)
            {
                SetSource a = ReleaseSource.Fetch(net, "https://x/", h, key, null, null), b = SetSource.FromFolder(un, h);
                Func<SetSource, string> all = s => string.Join("\n", s.Files.Select(f => f.Role + " " + f.Name + " " + SetEngine.Sha(f.Data)).OrderBy(x => x, StringComparer.Ordinal));
                ck(a.Build == b.Build && a.Plugin.SequenceEqual(b.Plugin) && a.Manager.SequenceEqual(b.Manager) && all(a) == all(b), "paquete real " + h + ": GitHub e instalador llevan lo mismo");
                Console.WriteLine("paquete real " + Hack.Key(h) + ": v" + a.Version + " " + a.Build + ", " + a.Files.Count + " archivos");
            }
            if (key.All(x => x == 0)) return;
            net.Files["SHA256SUMS.txt"][3] ^= 1;
            try { ReleaseSource.Fetch(net, "https://x/", Hack.Rgh, key, null, null); ck(false, "paquete real: firma mala aceptada"); }
            catch (ReleaseException e) { ck(e.Error == RelError.BadSignature, "paquete real: firma mala: " + e.Error); }
        }

        public static void Run(string work, string repo, string shots, Action<bool, string> ck, Func<string, string, string, FakeNet> release)
        {
            Texts(repo, ck);
            string dir = Path.Combine(work, "form"), top = Path.Combine(dir, "ftp"), hdd = top + "\\Hdd1", usb = top + "\\Usb0";
            if (Directory.Exists(dir)) Directory.Delete(dir, true);
            RealPackage(dir, ck);
            Environment.SetEnvironmentVariable("ANYLINK360_SETTINGS", Path.Combine(dir, "ajustes"));
            UninstallTests.Run(dir, ck);
            const string old = "20260101-0101+aaaaaaaa", mid = "20260202-0202+bbbbbbbb", top3 = "20260303-0303+cccccccc";
            Payload(Path.Combine(dir, "payload"), release("6.0.0", mid, "local"));
            Action<string, string> put = (p, s) => { Directory.CreateDirectory(Path.GetDirectoryName(p)); File.WriteAllText(p, s); };
            Action reset = () =>
            {
                if (Directory.Exists(top)) Directory.Delete(top, true);
                Directory.CreateDirectory(usb);
                put(hdd + "\\launch.ini", "[Paths]\r\nDefault = Hdd:\\Aurora\\Aurora.xex\r\n[Plugins]\r\nplugin1 = Hdd:\\otro.xex\r\nplugin2 = \r\n");
                put(hdd + "\\Aurora\\Aurora.xex", "a");
                put(hdd + "\\Apps\\AnyLink 360\\config.ini", "vibration=1\r\n");
                File.WriteAllBytes(hdd + "\\AnyLink360.xex", release("5.3.0", old, "viejo").Files["AnyLink360_RGH.xex"]);
            };
            var asked = new List<string>();
            var answers = new Queue<DialogResult>();
            int hackAnswer = Hack.Unknown;
            bool accept = true;
            FakeNet net = null;
            string shown = "";
            using (var srv = new FtpServer(new Func<string>(() => { reset(); return top; })()))
            {
                Func<InstallerForm> open = () =>
                {
                    var f = new InstallerForm();
                    Set(f, "baseDir", Path.Combine(dir, "payload"));
                    f.Say = (t, b) => { asked.Add(t); return answers.Count > 0 ? answers.Dequeue() : DialogResult.Yes; };
                    f.AskHack = (seen, likely) => hackAnswer;
                    f.Preview = t => { shown = t; return accept; };
                    f.OpenNet = () => net;
                    F<ComboBox>(f, "cmbLang").SelectedIndex = 1;
                    F<RadioButton>(f, "rbFtp").Checked = true;
                    F<TextBox>(f, "txtIp").Text = "127.0.0.1:" + srv.Port;
                    F<TextBox>(f, "txtUser").Text = F<TextBox>(f, "txtPass").Text = "xbox";
                    asked.Clear();
                    answers.Clear();
                    return f;
                };
                Func<InstallerForm, string> log = f => F<TextBox>(f, "txtLog").Text;
                Func<string, string> ini = p => File.Exists(p) ? File.ReadAllText(p) : "";

                // 5.3 sin manifiesto en GitHub: se instala entero lo de dentro.
                net = new FakeNet();
                using (var f = open())
                {
                    Call(f, "OnNext"); Call(f, "OnNext");
                    ck(F<int>(f, "currentPage") == 2 && F<int>(f, "hack") == Hack.Rgh, "asistente: detecta RGH y llega al paso 3: " + string.Join("|", asked));
                    string before = Tree(hdd);
                    accept = false;
                    Call(f, "OnNext");
                    ck(Tree(hdd) == before && log(f).Contains("Cancelado"), "asistente: cancelar no cambia nada");
                    accept = true;
                    Call(f, "OnNext");
                    ck(F<ProgressBar>(f, "progress").Value == 100 && log(f).Contains("update_manifest.json"), "asistente: instala: " + log(f));
                    ck(File.ReadAllText(hdd + "\\AnyLink360.xex").Contains(mid) && File.ReadAllText(hdd + "\\Apps\\AnyLink 360 Manager\\default.xex").Contains(mid), "asistente: plugin y Manager");
                    ck(ini(hdd + "\\launch.ini").Contains("plugin1 = Hdd:\\otro.xex") && ini(hdd + "\\launch.ini").Contains("plugin2 = Hdd:\\AnyLink360.xex") &&
                       ini(hdd + "\\launch.ini").Contains("Default = Hdd:\\Aurora") && ini(hdd + "\\launch.ini.bak").Contains("plugin2 = \r"), "asistente: launch.ini: " + ini(hdd + "\\launch.ini"));
                    ck(shown.Contains("5.3.0") && shown.Contains("\\AnyLink360.xex"), "asistente: lo que va a cambiar: " + shown);
                    ck(ini(hdd + "\\Apps\\AnyLink 360\\config.ini") == "vibration=1\r\n", "asistente: config del usuario");
                }
                // Otra vez: nada que hacer y nada que confirmar. Despues, una mas nueva de GitHub y volver.
                using (var f = open())
                {
                    shown = "";
                    string before = Tree(hdd);
                    for (int i = 0; i < 3; ++i) Call(f, "OnNext");
                    ck(shown == "" && Tree(hdd) == before && F<ProgressBar>(f, "progress").Value == 100, "asistente: repetir no cambia nada: " + log(f));
                }
                net = release("6.0.1", top3, "nube");
                using (var f = open())
                {
                    string before = Tree(hdd);
                    for (int i = 0; i < 3; ++i) Call(f, "OnNext");
                    ck(File.ReadAllText(hdd + "\\AnyLink360.xex").Contains(top3) && File.ReadAllText(hdd + "\\Apps\\AnyLink 360 Manager\\default.xex").Contains(top3), "asistente: GitHub entero: " + log(f));
                    asked.Clear();
                    Call(f, "GoBack");
                    ck(asked.Count == 2 && File.ReadAllText(hdd + "\\AnyLink360.xex").Contains(mid) && File.ReadAllText(hdd + "\\Apps\\AnyLink 360 Manager\\default.xex").Contains(mid), "asistente: volver: " + string.Join("|", asked));
                    Func<string, string> live = t => string.Join("\n", t.Split('\n').Where(l => !l.StartsWith("\\AnyLink\\")));
                    ck(live(Tree(hdd)) == live(before), "asistente: volver lo deja igual");
                }
                // Con una mas nueva puesta y sin red: bajar pide dos veces y el no se respeta.
                using (var f = open()) for (int i = 0; i < 3; ++i) Call(f, "OnNext");
                net = new FakeNet();
                using (var f = open())
                {
                    string before = Tree(hdd);
                    answers.Enqueue(DialogResult.Yes);
                    answers.Enqueue(DialogResult.No);
                    for (int i = 0; i < 3; ++i) Call(f, "OnNext");
                    ck(asked.Count == 2 && Tree(hdd) == before, "asistente: bajar de version pregunta dos veces: " + string.Join("|", asked));
                }
                // Un archivo publicado danado no se usa.
                net = release("6.0.2", "20260404-0404+dddddddd", "rota");
                net.Files["AnyLink360_Manager.xex"][9] ^= 1;
                using (var f = open())
                {
                    accept = false;
                    for (int i = 0; i < 3; ++i) Call(f, "OnNext");
                    accept = true;
                    ck(log(f).Contains("no coinciden"), "asistente: publicado danado: " + log(f));
                }
                // Otro hack a mano: aviso y segunda confirmacion.
                net = new FakeNet();
                reset();
                using (var f = open())
                {
                    F<RadioButton>(f, "rbXeu").Checked = true;
                    answers.Enqueue(DialogResult.Yes);
                    answers.Enqueue(DialogResult.No);
                    Call(f, "OnNext"); Call(f, "OnNext");
                    ck(asked.Count == 2 && F<int>(f, "currentPage") == 1, "asistente: hack distinto, dos avisos: " + asked.Count);
                    asked.Clear();
                    for (int i = 0; i < 2; ++i) Call(f, "OnNext");
                    ck(asked.Count == 2 && F<ProgressBar>(f, "progress").Value == 100 && File.ReadAllText(hdd + "\\AnyLink360.xex").Contains("VARIANT=XE") &&
                       ini(usb + "\\launch.ini").Contains("Hdd:\\AnyLink360.xex"), "asistente: hack a mano: " + log(f));
                }
                using (var f = open())
                {
                    ck(F<RadioButton>(f, "rbXeu").Checked, "asistente: la eleccion a mano se recuerda");
                    F<RadioButton>(f, "rbAuto").Checked = true;
                    Call(f, "OnNext");
                }
                // Dentro del instalador, un Manager de otra compilacion: no se instala nada.
                string mgr = Path.Combine(dir, "payload", "Apps\\AnyLink 360 Manager\\default.xex");
                byte[] good = File.ReadAllBytes(mgr);
                File.WriteAllBytes(mgr, release("6.0.0", old, "otro").Files["AnyLink360_Manager.xex"]);
                reset();
                using (var f = open())
                {
                    string before = Tree(hdd);
                    for (int i = 0; i < 3; ++i) Call(f, "OnNext");
                    ck(Tree(hdd) == before && F<ProgressBar>(f, "progress").Value < 100 && log(f).Contains("default.xex"), "asistente: payload mezclado: " + log(f));
                }
                File.WriteAllBytes(mgr, good);
                // Consola vacia: no adivina; sin respuesta no sigue.
                Directory.Delete(top, true);
                Directory.CreateDirectory(hdd);
                using (var f = open())
                {
                    Call(f, "OnNext"); Call(f, "OnNext");
                    ck(F<int>(f, "currentPage") == 1 && Tree(hdd) == "", "asistente: sin senales pregunta");
                    hackAnswer = Hack.Rgh;
                    for (int i = 0; i < 2; ++i) Call(f, "OnNext");
                    ck(ini(hdd + "\\launch.ini").Contains("plugin1 = Hdd:\\AnyLink360.xex"), "asistente: consola nueva: " + log(f));
                }
                // Peer Pressure.
                Directory.Delete(top, true);
                put(hdd + "\\PeerPressure\\pploader.xex", "pp");
                put(hdd + "\\pploader.ini", "[Plugins]\r\nPlugin1 = Hdd:\\PeerPressure\\xbdm.xex\r\n");
                put(usb + "\\pploader.ini", "[Plugins]\r\nPlugin1 = Usb:\\x.xex\r\n");
                using (var f = open())
                {
                    Call(f, "OnNext"); Call(f, "OnNext");
                    ck(F<int>(f, "hack") == Hack.Pp && F<ProgressBar>(f, "progress").Value == 100 && File.Exists(hdd + "\\PeerPressure\\AnyLink360.xex") &&
                       ini(hdd + "\\pploader.ini").Contains("Plugin2 = Hdd:\\PeerPressure\\AnyLink360.xex") && ini(usb + "\\pploader.ini").Contains("Plugin2 = Hdd:\\PeerPressure\\AnyLink360.xex") &&
                       !File.Exists(hdd + "\\launch.ini"), "asistente: Peer Pressure: " + string.Join("|", asked) + log(f));
                }
                // Quitar todo, con un servidor que no sabe cambiar nombres.
                srv.NoRename = true;
                using (var f = open())
                {
                    put(hdd + "\\AnyLink\\firmware\\aic8800\\x.bin", "del usuario");
                    Set(f, "isUninstallMode", true);
                    Call(f, "ShowPage", 1);
                    Call(f, "OnNext");
                    string left = Tree(top);
                    ck(!left.Contains("AnyLink360.xex") && !left.Contains("\\Apps\\AnyLink") && !left.Contains("backup") && left.Contains("aic8800") &&
                       ini(hdd + "\\pploader.ini") == "[Plugins]\r\nPlugin1 = Hdd:\\PeerPressure\\xbdm.xex\r\n", "asistente: desinstalar: " + left + "\n" + log(f));
                }
            }
            if (shots == null) return;
            Directory.CreateDirectory(shots);
            Action<Form, string> shot = (w, name) =>
            {
                using (var b = new Bitmap(w.Width, w.Height)) { w.DrawToBitmap(b, new Rectangle(Point.Empty, b.Size)); b.Save(Path.Combine(shots, name + ".png"), ImageFormat.Png); }
            };
            using (var f = new InstallerForm { StartPosition = FormStartPosition.Manual, Location = new Point(-4000, 0), ShowInTaskbar = false })
            {
                f.Show();
                for (int l = 0; l < 7; ++l)
                {
                    F<ComboBox>(f, "cmbLang").SelectedIndex = l;
                    for (int p = 0; p < 4; ++p) { Call(f, "ShowPage", p); Application.DoEvents(); shot(f, "p" + p + "_" + InstallerText.Codes[l]); }
                    using (Form h = f.HackForm(Hack.SignalText(3), Hack.Xe)) { h.StartPosition = FormStartPosition.Manual; h.Location = f.Location; h.Show(); Application.DoEvents(); shot(h, "h_" + InstallerText.Codes[l]); }
                }
            }
        }
    }
}
