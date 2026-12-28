// SPDX-License-Identifier: GPL-3.0-or-later
// Pasos del instalador: conectar, saber el hack y el dashboard, elegir la version, ensenar los
// cambios, instalar el conjunto entero con SetInstaller.cs y volver a la version anterior.
using System;
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.Drawing;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Net.Http;
using System.Runtime.ExceptionServices;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;
using System.Windows.Forms;

namespace AnyLink360Installer
{
    // Lo elegido a mano se recuerda en esta PC hasta volver a "Automatico".
    internal sealed class InstallerSettings
    {
        public int Lang, Hack = AnyLink360Installer.Hack.Unknown, Dash;
        public string DashDir = "";
        private string file;

        public static InstallerSettings Load()
        {
            var s = new InstallerSettings();
            string dir = Environment.GetEnvironmentVariable("ANYLINK360_SETTINGS");
            if (string.IsNullOrEmpty(dir)) dir = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData), "AnyLink360");
            s.file = Path.Combine(dir, "installer.ini");
            s.Lang = Math.Max(0, Array.IndexOf(InstallerText.Codes, CultureInfo.CurrentUICulture.TwoLetterISOLanguageName));
            try
            {
                foreach (string line in File.Exists(s.file) ? File.ReadAllLines(s.file) : new string[0])
                {
                    int eq = line.IndexOf('=');
                    if (eq < 1) continue;
                    string k = line.Substring(0, eq), v = line.Substring(eq + 1).Trim();
                    if (k == "lang") s.Lang = Math.Max(0, Array.IndexOf(InstallerText.Codes, v));
                    else if (k == "hack_type") s.Hack = AnyLink360Installer.Hack.Parse(v);
                    else if (k == "dashboard") s.Dash = Math.Max(0, Array.IndexOf(AnyLink360Installer.Dash.Keys, v));
                    else if (k == "dashboard_path") s.DashDir = v;
                }
            }
            catch (IOException) { }
            catch (UnauthorizedAccessException) { }
            return s;
        }
        public void Save()
        {
            Try(() => File.WriteAllText(file, "lang=" + InstallerText.Codes[Lang] + "\r\nhack_type=" + AnyLink360Installer.Hack.Key(Hack) +
                "\r\ndashboard=" + AnyLink360Installer.Dash.Keys[Dash] + "\r\ndashboard_path=" + DashDir + "\r\n"));
        }
        public void AppendLog(string text) { Try(() => File.AppendAllText(Path.ChangeExtension(file, ".log"), DateTime.Now.ToString("s") + " " + text + "\r\n")); }
        private void Try(Action a)
        {
            try { Directory.CreateDirectory(Path.GetDirectoryName(file)); a(); }
            catch (IOException) { }
            catch (UnauthorizedAccessException) { }
        }
    }

    internal sealed class HttpNet : ISetNet, IDisposable
    {
        private readonly HttpClient http = new HttpClient { Timeout = Timeout.InfiniteTimeSpan };
        public HttpNet() { http.DefaultRequestHeaders.UserAgent.ParseAdd("AnyLink360-Installer"); }
        public void Dispose() { http.Dispose(); }

        public int Get(string url, long max, out byte[] data)
        {
            data = null;
            using (var stop = new CancellationTokenSource())
            {
                try
                {
                    stop.CancelAfter(20000);              // sin un solo byte en 20 s se da por cortada
                    using (var r = http.GetAsync(url, HttpCompletionOption.ResponseHeadersRead, stop.Token).GetAwaiter().GetResult())
                    {
                        Uri end = r.RequestMessage.RequestUri;
                        if (end.Scheme != "https" && !end.IsLoopback) return 0;
                        if (!r.IsSuccessStatusCode) return (int)r.StatusCode;
                        long? length = r.Content.Headers.ContentLength;
                        if (length > max) return 0;
                        using (Stream s = r.Content.ReadAsStreamAsync(stop.Token).GetAwaiter().GetResult())
                        using (var m = new MemoryStream())
                        {
                            var buf = new byte[65536];
                            for (int n; (n = s.ReadAsync(buf, 0, buf.Length, stop.Token).GetAwaiter().GetResult()) > 0;)
                            {
                                if (m.Length + n > max) return 0;
                                m.Write(buf, 0, n);
                                stop.CancelAfter(20000);
                            }
                            if (length.HasValue && m.Length != length.Value) return 0;
                            data = m.ToArray();
                            return 200;
                        }
                    }
                }
                catch (HttpRequestException) { return 0; }
                catch (IOException) { return 0; }
                catch (OperationCanceledException) { return 0; }
            }
        }
    }

    public partial class InstallerForm
    {
        private const string Releases = "https://github.com/Tupapa2712/AnyLink360/releases";

        private InstallerSettings settings;
        private int hack = Hack.Rgh;                 // el que se instala, ya resuelto
        private bool IsPp { get { return hack == Hack.Pp; } }
        private bool IsXe { get { return hack == Hack.Xe; } }
        private SetFs fs;
        private SetEngine engine;
        private readonly List<string> notes = new List<string>();     // se ensenan al empezar el paso 4
        private bool[] ticked = new bool[6];          // plugins marcados para quitar, y origen: se leen antes de pasar a otro hilo
        private bool fromGitHub;
        private Label lblDash, lblDashDir;
        private ComboBox cmbDash;
        private TextBox txtDash;
        private Button btnGoBack;

        // Las pruebas contestan por el usuario.
        internal Func<string, MessageBoxButtons, DialogResult> Say;
        internal Func<string, int, int> AskHack;
        internal Func<string, bool> Preview;
        internal Func<ISetNet> OpenNet = () => new HttpNet();

        private void InitDialogs()
        {
            Say = (text, buttons) => MessageBox.Show(this, text, X("warning"), buttons,
                buttons == MessageBoxButtons.OK ? MessageBoxIcon.Information : MessageBoxIcon.Warning,
                buttons == MessageBoxButtons.OK ? MessageBoxDefaultButton.Button1 : MessageBoxDefaultButton.Button2);
            AskHack = AskHackDialog;
            Preview = PreviewDialog;
        }

        private string HackName(int k) { return k == Hack.Unknown ? "?" : X(k == Hack.Rgh ? "rgh" : k == Hack.Xe ? "xe" : "pp"); }
        private int ManualHack() { return rbRgh.Checked ? Hack.Rgh : rbXeu.Checked ? Hack.Xe : rbPP.Checked ? Hack.Pp : Hack.Unknown; }

        private void RefreshVariantHint()
        {
            if (lblP1Hint == null || rbPP == null) return;
            lblP1Hint.Text = X(rbPP.Checked ? "pp_hint" : "hack_hint");
            lblP1Hint.ForeColor = rbPP.Checked ? Amber : Color.LightGray;
        }

        private void BuildDashAndBack()
        {
            lblDash = new Label { Text = X("dash_label"), Location = new Point(16, 300), AutoSize = true };
            cmbDash = new ComboBox
            {
                Location = new Point(120, 296), Width = 180, DropDownStyle = ComboBoxStyle.DropDownList,
                BackColor = Card, ForeColor = Color.White, FlatStyle = FlatStyle.Flat
            };
            FillDashes();
            lblDashDir = new Label { Text = X("dash_dir"), Location = new Point(16, 332), Size = new Size(590, 20), ForeColor = Color.LightGray };
            txtDash = new TextBox { Location = new Point(16, 354), Width = 430, MaxLength = 120, Text = settings.DashDir };
            btnGoBack = MakeButton(X("back_btn"), new Point(16, 412), 588, Color.FromArgb(45, 52, 66), Color.White);
            btnGoBack.Click += (s, e) => GoBack();
        }

        private void FillDashes()
        {
            int at = cmbDash.Items.Count == 0 ? settings.Dash : cmbDash.SelectedIndex;
            cmbDash.Items.Clear();
            for (int i = 0; i < Dash.Keys.Length; ++i) cmbDash.Items.Add(DashName(i));
            cmbDash.SelectedIndex = at;
        }
        private string DashName(int k) { return k == Dash.Auto ? X("dash_auto") : k == Dash.Other ? X("dash_other") : Dash.Names[k]; }

        // La ventana sigue viva mientras otro hilo lee y escribe; los botones no.
        private readonly ConcurrentQueue<string> fromWorker = new ConcurrentQueue<string>();
        private volatile int workDone, workTotal;
        private int barFrom, barSpan;
        private T Work<T>(Func<T> job)
        {
            T result = default(T);
            Exception error = null;
            var t = new Thread(() => { try { result = job(); } catch (Exception e) { error = e; } }) { IsBackground = true };
            bool was = isInstalling;
            isInstalling = true;
            workTotal = 0;
            pnlContent.Enabled = btnBack.Enabled = btnNext.Enabled = btnCancel.Enabled = cmbLang.Enabled = false;
            Cursor = Cursors.WaitCursor;
            t.Start();
            for (bool end = false; !end;)
            {
                end = t.Join(30);
                string line;
                while (fromWorker.TryDequeue(out line)) Log(line);
                if (workTotal > 0) SetProgress(barFrom + barSpan * workDone / workTotal);
                Application.DoEvents();
            }
            Cursor = Cursors.Default;
            isInstalling = was;
            if (!was) pnlContent.Enabled = btnBack.Enabled = btnNext.Enabled = btnCancel.Enabled = cmbLang.Enabled = true;
            if (error != null) ExceptionDispatchInfo.Capture(error).Throw();
            return result;
        }
        private void Step(int done, int total) { workDone = done; workTotal = total; }
        private void Bar(int from, int span) { barFrom = from; barSpan = span; SetProgress(from); }

        // ---- paso 2: unidad ----
        private bool Connect()
        {
            useFtp = rbFtp.Checked;
            ftpDiscoveredRoots.Clear();
            if (useFtp)
            {
                ftpHost = txtIp.Text.Trim();
                ftpUser = txtUser.Text.Trim();
                ftpPass = txtPass.Text;
                if (ftpHost == "") { Say(X("need_ip"), MessageBoxButtons.OK); return false; }
                try { ftpDiscoveredRoots = Work(() => { FtpTestConnection(6000); return FtpListNames("/", 4000); }); }
                catch (Exception e) { Say(X("ftp_failed", ftpHost, e.Message), MessageBoxButtons.OK); return false; }
                return true;
            }
            if (cmbDrive.SelectedIndex < 0) { Say(X("need_drive"), MessageBoxButtons.OK); return false; }
            string root = cmbDrive.SelectedItem.ToString().Substring(0, 2) + "\\";
            bool windows = string.Equals(root, Path.GetPathRoot(Environment.SystemDirectory), StringComparison.OrdinalIgnoreCase);
            try { windows |= Directory.Exists(Path.Combine(root, "Windows", "System32")); } catch (IOException) { }
            if (windows) { Say(X("sys_drive", root), MessageBoxButtons.OK); return false; }
            driveRoot = root;
            return true;
        }

        // La unidad donde ya esta AnyLink, o donde ponerlo. fresh: se va a instalar.
        private bool Locate(bool fresh)
        {
            isUpdatingExisting = false;
            string target = driveRoot;
            if (useFtp)
            {
                string found = Work(() => new[] { "/Hdd1", "/Usb0", "/Usb1", "/Usb2", "/Usb3", "/IntMu" }.FirstOrDefault(HasExistingInstallAtFtpRoot));
                isUpdatingExisting = found != null;
                ftpRootPath = found ?? Work(() => new[] { "Hdd1", "Usb0", "Usb1", "Usb2", "Usb3" }.Where(HasFtpRoot).Select(r => "/" + r).FirstOrDefault()) ?? "/Hdd1";
                target = ftpRootPath;
            }
            else isUpdatingExisting = HasExistingInstallAtDriveRoot(driveRoot);
            if (isUpdatingExisting) notes.Add(X("existing", target));
            else if (fresh && TargetDriveAlias() != "Hdd:" && Say(X("usb_fresh", target), MessageBoxButtons.YesNo) != DialogResult.Yes) return false;
            return true;
        }

        // Abre la unidad y termina o deshace lo que se hubiera cortado antes.
        private RecoverResult OpenConsole()
        {
            RecoverResult r = Work(() =>
            {
                if (useFtp)
                {
                    var f = new FtpFs(ftpHost, ftpUser, ftpPass, ftpRootPath);
                    if (!f.Probe()) throw new IOException(X("ftp_nowrite", ftpRootPath));
                    if (!f.CanRename) notes.Add(X("ftp_norename"));
                    fs = f;
                }
                else fs = new DiskFs(driveRoot);
                engine = new SetEngine(fs);
                return engine.Recover();
            });
            if (r == RecoverResult.Restored) notes.Add(X("recovered"));
            if (r == RecoverResult.Broken) notes.Add(X("recover_bad"));
            return r;
        }

        internal static bool IsOurs(byte[] xex)
        {
            int h;
            string v, b;
            return SetSource.ReadMarkers(xex, out h, out v, out b) || XexInternalName(xex).IndexOf("AnyLink360", StringComparison.OrdinalIgnoreCase) >= 0;
        }

        // Lo que se puede saber de la consola mirando sus archivos (ver src\common\hack_detect.h).
        internal static int Signals(SetFs fs, bool isUsb, bool otherUsb)
        {
            int s = 0;
            foreach (string u in otherUsb ? new[] { "", "Usb0:" } : new[] { "" })
            {
                List<string> files = fs.Names(u + "\\", false), dirs = fs.Names(u + "\\", true);
                Func<List<string>, string, bool> has = (l, n) => l.Contains(n, StringComparer.OrdinalIgnoreCase);
                if (has(files, "pploader.ini") || (has(dirs, "PeerPressure") && fs.Exists(u + "\\PeerPressure\\pploader.xex"))) s |= Hack.FilePpLoader;
                if (has(files, "XeUnshackle.xex") || has(dirs, "BadUpdatePayload") || has(dirs, "ABadAvatar")) s |= Hack.FileXeUnshackle;
                if (has(files, "launch.ini")) s |= u == "" && !isUsb ? Hack.IniHdd : Hack.IniUsb;
            }
            // El plugin que nombra launch.ini manda sobre las copias sueltas.
            var at = new List<string>();
            byte[] ini = fs.Read("\\launch.ini");
            foreach (string line in ini == null ? new string[0] : DecodeTextSmart(ini).Split('\n'))
            {
                var m = kPluginLine.Match(line.TrimEnd('\r'));
                string v = m.Success ? m.Groups[2].Value.Split(';')[0].Trim().Trim('"').Replace('/', '\\') : "";
                if (v.IndexOf("AnyLink360", StringComparison.OrdinalIgnoreCase) >= 0 && v.IndexOf(":\\", StringComparison.Ordinal) > 0 && !v.Contains(".."))
                    at.Add(v.Substring(v.IndexOf(':') + 1));
            }
            if ((s & Hack.FilePpLoader) != 0) at.Insert(0, "\\PeerPressure\\AnyLink360.xex");
            foreach (string p in at.Concat(SetPlanner.PluginCopies))
            {
                byte[] x = fs.Read(p);
                int h;
                string ver, build;
                if (x == null || !SetSource.ReadMarkers(x, out h, out ver, out build) || h == Hack.Unknown) continue;
                return s | (h == Hack.Rgh ? Hack.DiskRgh : h == Hack.Xe ? Hack.DiskXe : Hack.DiskPp);
            }
            return s;
        }

        private bool ResolveHack()
        {
            HackConfidence conf;
            int s = Work(() => Signals(fs, TargetDriveAlias() != "Hdd:", useFtp && HasFtpRoot("Usb0") && !string.Equals(ftpRootPath, "/Usb0", StringComparison.OrdinalIgnoreCase)));
            int found = Hack.Detect(s, out conf), manual = ManualHack();
            string seen = Hack.SignalText(s);
            if (manual != Hack.Unknown)
            {
                if (Hack.Mismatch(found, conf, manual) &&
                    (Say(X("hack_warn", HackName(found), seen, HackName(manual)), MessageBoxButtons.YesNo) != DialogResult.Yes ||
                     Say(X("hack_warn2", HackName(manual)), MessageBoxButtons.YesNo) != DialogResult.Yes)) return false;
                hack = manual;
                notes.Add(X("hack_using", HackName(hack)));
            }
            else
            {
                hack = conf == HackConfidence.Sure ? found : AskHack(seen, found);
                if (hack == Hack.Unknown) return false;
                notes.Add(X("hack_found", HackName(hack), seen));
            }
            if (!IsPp) return true;
            if (TargetDriveAlias().StartsWith("Usb", StringComparison.Ordinal)) { Say(X("pp_need_hdd"), MessageBoxButtons.OK); return false; }
            return Say(X("pp_risk"), MessageBoxButtons.YesNo) == DialogResult.Yes;
        }

        private void OnNext()
        {
            if (currentPage == 0)
            {
                settings.Hack = ManualHack();
                settings.Save();
                ShowPage(1);
            }
            else if (currentPage == 1)
            {
                notes.Clear();
                settings.Dash = cmbDash.SelectedIndex;
                settings.DashDir = txtDash.Text.Trim();
                settings.Save();
                if (!Connect()) return;
                if (isUninstallMode)
                {
                    if (Say(X("un_ask"), MessageBoxButtons.YesNo) != DialogResult.Yes) return;
                    ShowPage(3);
                    RunUninstall();
                    return;
                }
                try
                {
                    if (!Locate(true)) return;
                    OpenConsole();
                    if (!ResolveHack()) return;
                    Work(() => { ReadLaunchIni(); return 0; });
                    if (IsPp && !PreparePeerPressureInstall()) return;
                }
                catch (IOException e) { Say(X("error", e.Message), MessageBoxButtons.OK); return; }
                if (IsPp) { ShowPage(3); RunInstall(); return; }
                DetectConflicts();
                ShowPage(2);
            }
            else if (currentPage == 2) { ShowPage(3); RunInstall(); }
            else if (progress.Value >= 100 || isUninstallMode) Close();
            else RunInstall();
        }

        // ---- ini que carga el plugin ----
        private static bool AlreadyThere(string raw, int slot, string path)
        {
            var hits = (raw ?? "").Split('\n').Select(l => kPluginLine.Match(l.TrimEnd('\r')))
                .Where(m => m.Success && m.Groups[2].Value.IndexOf("AnyLink360", StringComparison.OrdinalIgnoreCase) >= 0).ToArray();
            return hits.Length == 1 && int.Parse(hits[0].Groups[1].Value) == slot &&
                   string.Equals(hits[0].Groups[2].Value.Split(';', '#')[0].Trim(), path, StringComparison.OrdinalIgnoreCase);
        }

        // Texto de launch.ini con AnyLink en su sitio. slot 0 = el que ya tiene o el primero vacio.
        private string WithPlugin(string raw, bool existed, bool ticks, ref int slot)
        {
            string path = TargetDriveAlias() + "\\" + activePluginRel.Replace('/', '\\'), eol = Eol(raw);
            int removed = ticks ? Enumerable.Range(1, 5).Count(n => ticked[n]) : 0;
            if (removed > 0)
            {
                raw = DropPluginLines(raw, (n, v) => ticked[n]);
                fromWorker.Enqueue(X("conflicts_removed", string.Join(", ", Enumerable.Range(1, 5).Where(n => ticked[n]).Select(n => "plugin" + n))));
            }
            Func<string, bool> ours = v => v.IndexOf("AnyLink360", StringComparison.OrdinalIgnoreCase) >= 0;
            if (slot <= 0)
                slot = raw.Split('\n').Select(l => kPluginLine.Match(l.TrimEnd('\r'))).Where(m => m.Success && ours(m.Groups[2].Value))
                    .Select(m => int.Parse(m.Groups[1].Value)).FirstOrDefault();
            if (removed == 0 && AlreadyThere(raw, slot, path)) return raw;
            raw = DropPluginLines(raw, (n, v) => ours(v));
            if (!existed && !Regex.IsMatch(raw, @"(?im)^\s*Default\s*="))
            {
                string aurora = DetectAuroraDefaultPath();
                if (!string.IsNullOrEmpty(aurora))
                {
                    raw = "[Paths]" + eol + "Default = " + aurora + eol + eol + raw;
                    fromWorker.Enqueue(X("aurora_default", aurora));
                }
            }
            for (int i = 1; slot <= 0 && i <= 5; ++i)
                if (!Regex.IsMatch(raw, @"(?im)^[ \t]*plugin[ \t]*" + i + @"[ \t]*=[ \t]*[^;\r\n \t]")) slot = i;
            if (slot <= 0 || slot > 5) throw new InvalidOperationException(X("no_slot"));
            int target = slot;
            raw = DropPluginLines(raw, (n, v) => n == target);
            string line = "plugin" + slot + " = " + path;
            if (raw.Trim() == "") return "[Plugins]" + eol + line + eol;
            if (Regex.IsMatch(raw, @"(?im)^\[Plugins\]"))
                return new Regex(@"(?im)^(\[Plugins\])").Replace(raw, "$1" + eol + line.Replace("$", "$$"), 1);
            return "[Plugins]" + eol + line + eol + raw;
        }

        private void AddLaunchInis(SetTarget t)
        {
            if (launchIniDownloadError) { fromWorker.Enqueue(X("ini_unreadable", launchFtpPath)); return; }
            if (!launchIniFound && fs.Exists("\\launch.ini")) throw new IOException(X("ini_unreadable", "launch.ini"));
            int slot = Math.Max(0, selectedSlot);
            byte[] first = EncodeIni(WithPlugin(launchRaw, launchIniFound, true, ref slot), launchEncoding);
            bool usb = useFtp && IsXe && !string.Equals(ftpRootPath, "/Usb0", StringComparison.OrdinalIgnoreCase);
            if (usb && !HasFtpRoot("Usb0")) { fromWorker.Enqueue(X("ini_usb_fail")); usb = false; }
            string main = usb ? "Usb0:\\launch.ini" : "\\launch.ini";
            t.Inis.Add(new KeyValuePair<string, byte[]>(main, first));
            fromWorker.Enqueue(X("registered", slot, main.TrimStart('\\')));
            if (!usb) return;
            // El del disco tambien, pero cada uno con lo suyo: no se copia uno encima del otro.
            byte[] own = fs.Read("\\launch.ini");
            int slot2 = 0;
            try { if (own != null) first = EncodeIni(WithPlugin(DecodeTextSmart(own), true, false, ref slot2), IniEncoding(own, true)); }
            catch (InvalidOperationException) { return; }        // lleno: el que cuenta es el del USB
            t.Inis.Add(new KeyValuePair<string, byte[]>("\\launch.ini", first));
        }

        private void AddPploaderInis(SetTarget t, List<PploaderIniTarget> others)
        {
            foreach (var x in ppIniTargets)
            {
                fromWorker.Enqueue(X("pp_registered", x.Slot, x.Path));
                // Si antes no se vio por un fallo de red, no se crea otro encima.
                if (!x.Existed && fs.Exists("\\pploader.ini")) throw new IOException(X("ini_unreadable", x.Path));
                string root = x.IsFtp ? ftpRootPath.TrimEnd('/') : driveRoot.TrimEnd('\\');
                if (x.Path.StartsWith(root + (x.IsFtp ? "/" : "\\"), StringComparison.OrdinalIgnoreCase))
                    t.Inis.Add(new KeyValuePair<string, byte[]>(x.Path.Substring(root.Length).Replace('/', '\\'), x.Encoding.GetBytes(x.UpdatedRaw)));
                else if (x.IsFtp)
                    t.Inis.Add(new KeyValuePair<string, byte[]>(x.Path.Substring(1).Replace("/", ":\\"), x.Encoding.GetBytes(x.UpdatedRaw)));
                else others.Add(x);        // otra unidad conectada a la PC: despues, con el plugin ya puesto
            }
        }

        private SetTarget BuildTarget(List<PploaderIniTarget> others, out List<DashEntry> dashes)
        {
            activePluginRel = IsPp ? "PeerPressure/AnyLink360.xex" : ResolvePluginRelativePath();
            var t = new SetTarget { Plugin = "\\" + activePluginRel.Replace('/', '\\') };
            if (IsPp) AddPploaderInis(t, others); else AddLaunchInis(t);
            dashes = Dash.Scan(fs, launchRaw, TargetDriveAlias(), useFtp, settings.Dash, settings.DashDir);
            Dash.ImageDirs(fs, dashes, settings.DashDir != "", t.AuroraDirs, t.GameData);
            t.KeepFirmware.UnionWith(LoadDongleProtectedFirmwareNames());
            return t;
        }

        // ---- version ----
        private bool TestChannel()
        {
            byte[] c = fs.Read(SetRecord.Apps + "\\config.ini");
            return c != null && Regex.IsMatch(Encoding.Latin1.GetString(c), @"(?m)^\s*update_channel\s*=\s*test\s*\r?$");
        }

        private static string BaseUrl(ISetNet net, bool test)
        {
            string env = Environment.GetEnvironmentVariable("ANYLINK360_GITHUB_BASE");
            if (!string.IsNullOrWhiteSpace(env)) return env.Trim().TrimEnd('/') + "/";
            byte[] atom;
            string tag = test && net.Get(Releases + ".atom", 512 * 1024, out atom) == 200 ? SemVer.BestTag(Encoding.UTF8.GetString(atom), true) : null;
            return tag == null ? Releases + "/latest/download/" : Releases + "/download/" + tag + "/";
        }

        // Un conjunto entero de GitHub o el de dentro del instalador; nunca mitad y mitad.
        private SetSource PickSource(string fromVersion, string fromBuild)
        {
            SetSource local = null;
            string localError = null;
            try { local = SetSource.FromFolder(baseDir, hack); }
            catch (InvalidDataException e) { localError = e.Message; }
            if (fromGitHub)
            {
                fromWorker.Enqueue(X("github_check"));
                ISetNet net = OpenNet();
                try
                {
                    string why = null;
                    bool test = TestChannel();
                    SetSource s = ReleaseSource.Fetch(net, BaseUrl(net, test), hack, ReleaseSource.PublicKey, r =>
                    {
                        UpdVerdict v = local == null ? UpdVerdict.Newer : SemVer.Decide(local.Version, local.Build, r.Version, r.Build, "", test);
                        if (v != UpdVerdict.Newer && v != UpdVerdict.Same) why = X("rel_older", r.Version, local.Version);
                        else if (fromVersion != "" && SemVer.Decide(fromVersion, fromBuild, r.Version, r.Build, r.MinVersion, true) == UpdVerdict.TooOld)
                            why = X("rel_too_old", r.Version, fromVersion);
                        return why == null;
                    }, name => fromWorker.Enqueue(X("downloading", name)));
                    if (why == null)
                    {
                        fromWorker.Enqueue(X("github_use", s.Version, s.Build));
                        return s;
                    }
                    fromWorker.Enqueue(why);
                }
                catch (ReleaseException e)
                {
                    fromWorker.Enqueue(e.Error == RelError.NoManifest ? X("rel_no_list") : e.Error == RelError.BadSignature ? X("rel_bad_sig")
                                     : X(e.Error == RelError.Net ? "rel_net" : "rel_bad", e.Message));
                }
                finally { if (net is IDisposable) ((IDisposable)net).Dispose(); }
            }
            if (local == null) throw new InvalidDataException(X("local_bad", localError));
            fromWorker.Enqueue(X("local_use", local.Version, local.Build));
            return local;
        }

        private string PreviewText(SetPlan p)
        {
            var t = new StringBuilder(X("pv_head", p.FromVersion == "" ? X("pv_nothing") : "v" + p.FromVersion, p.Version, HackName(hack)) + "\r\n");
            Action<string, IEnumerable<SetItem>, bool> part = (key, items, list) =>
            {
                string[] l = items.Select(i => i.Path).Distinct(StringComparer.OrdinalIgnoreCase).ToArray();
                if (l.Length == 0) return;
                t.Append("\r\n" + X(key, l.Length) + "\r\n");
                if (list) foreach (string s in l) t.Append("   " + s + "\r\n");
            };
            var files = p.Items.Where(i => i.Kind < SetKind.Keep).ToArray();
            part("pv_change", files.Where(i => i.Change && i.Had).OrderByDescending(i => i.Kind), true);
            part("pv_new", files.Where(i => i.Change && !i.Had).OrderByDescending(i => i.Kind), true);
            part("pv_delete", p.Items.Where(i => i.Kind == SetKind.Delete && i.Change), true);
            part("pv_same", files.Where(i => !i.Change), false);
            return t.ToString();
        }

        private void RunInstall()
        {
            isInstalling = true;
            progress.Value = 0;
            txtLog.Clear();
            try
            {
                SetProgress(2);
                fromGitHub = rbSrcGitHub.Checked;
                ticked = Enumerable.Range(0, 6).Select(SlotTicked).ToArray();
                if (OpenConsole() == RecoverResult.Restored) Work(() => { ReadLaunchIni(); return 0; });
                foreach (string n in notes) Log(n);
                notes.Clear();
                var others = new List<PploaderIniTarget>();
                List<DashEntry> dashes = null;
                SetTarget target = null;
                SetPlan plan = null;
                SetResult result = SetResult.Ok;
                Bar(10, 20);
                SetSource source = Work(() =>
                {
                    target = BuildTarget(others, out dashes);
                    string v = "", b = "";
                    SetPlanner.Installed(fs, target, IsOurs, out v, out b);
                    return PickSource(v, b);
                });
                Log(X("dash_found", dashes.Count == 0 ? DashName(settings.Dash == 0 ? Dash.Other : settings.Dash) : string.Join(", ", dashes.Select(d => DashName(d.Kind)).Distinct())));
                if (target.AuroraDirs.Count == 0) Log(X(dashes.Any(d => d.Kind == Dash.Aurora || d.Kind == Dash.Freestyle) ? "dash_wait" : "dash_none"));
                Log(X("reading"));
                Work(() =>
                {
                    plan = SetPlanner.Build(fs, source, target, IsOurs);
                    plan.Progress = Step;
                    result = engine.Check(plan);
                    return 0;
                });
                if (result == SetResult.Ok)
                {
                    bool older = plan.FromVersion != "" &&
                                 SemVer.Decide(plan.FromVersion, plan.FromBuild, plan.Version, plan.Build, "", true) == UpdVerdict.Older;
                    if ((older && (Say(X("older_ask", plan.FromVersion, plan.FromBuild, plan.Version, plan.Build), MessageBoxButtons.YesNo) != DialogResult.Yes ||
                                   Say(X("older_ask2", plan.FromVersion, plan.Version), MessageBoxButtons.YesNo) != DialogResult.Yes)) || !Preview(PreviewText(plan)))
                    {
                        Log(X("pv_cancel"));
                        SetProgress(0);
                        return;
                    }
                    Log(X("applying", plan.Version));
                    Bar(30, 89);
                    barFrom = 8;           // Install empieza a contar en un cuarto del total
                    result = Work(() =>
                    {
                        SetPlanner.DropJob(fs, engine);
                        SetResult r = engine.Install(plan);
                        if (r == SetResult.Ok) AfterInstall(plan, target);
                        return r;
                    });
                }
                switch (result)
                {
                    case SetResult.Ok:
                    case SetResult.Nothing: break;
                    case SetResult.Source: Log(X("res_source", plan.Failed)); return;
                    case SetResult.Space: Log(X("res_space")); return;
                    case SetResult.Backup:
                    case SetResult.Stage: Log(X("res_write", plan.Failed)); return;
                    case SetResult.RolledBack: Log(X("res_undone", plan.Failed)); return;
                    default:
                        Log(X("res_broken", plan.Failed));
                        Say(X("res_broken", plan.Failed), MessageBoxButtons.OK);
                        return;
                }
                foreach (var x in others) Work(() => { WriteOtherIni(x); return 0; });
                if (chkXboxWirelessFw.Checked) InstallXboxWirelessFirmware();
                SetProgress(100);
                btnNext.Text = X("exit");
                Log(X(result == SetResult.Ok ? "res_ok" : "res_same", plan.Version));
                if (IsXe && !useFtp) Say(X("xe_note", "plugin1 = " + TargetDriveAlias() + target.Plugin), MessageBoxButtons.OK);
            }
            catch (Exception e)
            {
                Log(X("error", e.Message));
            }
            finally
            {
                isInstalling = false;
                pnlContent.Enabled = btnBack.Enabled = btnNext.Enabled = btnCancel.Enabled = cmbLang.Enabled = true;
            }
        }

        // Con la version nueva ya comprobada: copia .bak del ini si no habia, temporales y lo que se anota.
        private void AfterInstall(SetPlan plan, SetTarget target)
        {
            try
            {
                foreach (SetItem it in plan.Items.Where(i => i.Kind == SetKind.Loader && i.Change && i.Had))
                    if (!fs.Exists(it.Path + ".bak")) fs.Write(it.Path + ".bak", it.Now);
                SetPlanner.DropTemps(fs, engine, target);
                foreach (SetItem it in plan.Items.Where(i => i.Kind == SetKind.Delete && i.Change)) fromWorker.Enqueue(X("deleted", it.Path));
                foreach (string u in SetPlanner.Unknown(fs, plan, target).Take(30)) fromWorker.Enqueue(X("unknown", u));
            }
            catch (IOException e) { fromWorker.Enqueue(X("error", e.Message)); }
        }

        private void WriteOtherIni(PploaderIniTarget x)
        {
            if (x.UpdatedRaw == x.Raw) return;
            var disk = new DiskFs(Path.GetPathRoot(x.Path));
            string rel = "\\" + Path.GetFileName(x.Path);
            if (!disk.Exists(rel + ".bak")) disk.Write(rel + ".bak", x.Original);
            if (!new SetEngine(disk).ReplaceFile(rel, x.Encoding.GetBytes(x.UpdatedRaw))) throw new IOException(X("res_write", x.Path));
        }

        // ---- volver a la version anterior ----
        private void GoBack()
        {
            notes.Clear();
            if (!Connect()) return;
            try
            {
                if (!Locate(false)) return;
                OpenConsole();
                string build = "", version = "", to = "";
                string copy = Work(() =>
                {
                    SetPlanner.Installed(fs, new SetTarget { Plugin = "\\" + ResolvePluginRelativePath().Replace('/', '\\') }, IsOurs, out version, out build);
                    return engine.Previous(build, out to);
                });
                if (copy == null) { Say(X("back_none"), MessageBoxButtons.OK); return; }
                if (Say(X("back_ask", version, to), MessageBoxButtons.YesNo) != DialogResult.Yes) return;
                RbResult r = Work(() =>
                {
                    SetPlanner.DropJob(fs, engine);
                    try { return engine.GoBack(build); }
                    catch (IOException) { return RbResult.Failed; }
                });
                settings.AppendLog("volver a v" + to + ": " + r + (engine.Inis == 0 ? "" : ". Ini de plugins cambiado despues de instalar:" +
                    ((engine.Inis & SetEngine.IniKept) != 0 ? " se conserva;" : "") +
                    ((engine.Inis & SetEngine.IniPointed) != 0 ? " solo cambia la linea de AnyLink;" : "") +
                    ((engine.Inis & SetEngine.IniSaved) != 0 ? " el del usuario queda como .bak y vuelve el de antes" : "")));
                Say(r == RbResult.Ok ? X((engine.Inis & SetEngine.IniSaved) != 0 ? "back_saved" : (engine.Inis & SetEngine.IniKept) != 0 ? "back_kept" : "back_ok", to)
                    : r == RbResult.Drive ? X("back_drive") : r == RbResult.Failed ? X("res_broken", TargetDriveAlias())
                    : X(r == RbResult.Damaged ? "back_damaged" : "back_none"), MessageBoxButtons.OK);
            }
            catch (IOException e) { Say(X("error", e.Message), MessageBoxButtons.OK); }
        }

        // ---- ventanas pequenas ----
        private Form Dialog(string title, int w, int h)
        {
            return new Form { Text = title, ClientSize = new Size(w, h), FormBorderStyle = FormBorderStyle.FixedDialog, MaximizeBox = false, MinimizeBox = false,
                              ShowInTaskbar = false, StartPosition = FormStartPosition.CenterParent, BackColor = Bg, ForeColor = Color.White, Font = Font };
        }
        private Button DialogButton(Form f, string text, int x, DialogResult r)
        {
            Button b = MakeButton(text, new Point(x, f.ClientSize.Height - 46), 130, r == DialogResult.OK ? Green : Card, r == DialogResult.OK ? Color.Black : Color.White);
            b.DialogResult = r;
            f.Controls.Add(b);
            return b;
        }

        private int AskHackDialog(string seen, int likely)
        {
            using (Form f = HackForm(seen, likely))
                return f.ShowDialog(this) == DialogResult.OK
                    ? f.Controls.OfType<RadioButton>().Where(r => r.Checked).Select(r => (int)r.Tag).DefaultIfEmpty(Hack.Unknown).First() : Hack.Unknown;
        }
        internal Form HackForm(string seen, int likely)
        {
            Form f = Dialog(X("title"), 520, 300);
            f.Controls.Add(new Label { Text = X("hack_ask", seen), Location = new Point(16, 14), Size = new Size(488, 110) });
            Button ok = DialogButton(f, X("next"), 374, DialogResult.OK);
            DialogButton(f, X("cancel"), 16, DialogResult.Cancel);
            ok.Enabled = likely != Hack.Unknown;
            for (int k = Hack.Rgh; k <= Hack.Pp; ++k)
            {
                RadioButton r = MakeRadio(HackName(k), new Point(24, 132 + 34 * k));
                r.Tag = k;
                r.Checked = k == likely;
                r.CheckedChanged += (s, e) => ok.Enabled = true;
                f.Controls.Add(r);
            }
            return f;
        }

        private bool PreviewDialog(string text) { using (Form f = PreviewForm(text)) return f.ShowDialog(this) == DialogResult.OK; }
        internal Form PreviewForm(string text)
        {
            Form f = Dialog(X("pv_title"), 620, 480);
            f.Controls.Add(new TextBox { Text = text, Multiline = true, ReadOnly = true, ScrollBars = ScrollBars.Vertical, Location = new Point(12, 12),
                                         Size = new Size(596, 410), BackColor = Card, ForeColor = Color.White, TabStop = false });
            f.AcceptButton = DialogButton(f, X("install"), 478, DialogResult.OK);
            f.CancelButton = DialogButton(f, X("cancel"), 12, DialogResult.Cancel);
            return f;
        }

        // Nombre de modulo de la cabecera del XEX (clave 0x000183FF), por si renombraron el archivo.
        internal static string XexInternalName(byte[] h)
        {
            int n = Math.Min(h.Length, 4096);
            Func<int, long> be = at => ((long)h[at] << 24) | ((long)h[at + 1] << 16) | ((long)h[at + 2] << 8) | h[at + 3];
            if (n < 24 || h[0] != 'X' || h[1] != 'E' || h[2] != 'X' || h[3] != '2') return "";
            long count = be(20);
            for (long i = 0; i < count && 24 + 8 * i + 8 <= n; ++i)
            {
                int e = (int)(24 + 8 * i);
                if (be(e) != 0x000183FF) continue;
                var name = new StringBuilder();
                for (long at = be(e + 4) + 4; at < n && name.Length < 63 && h[at] >= 0x20 && h[at] < 0x7F; ++at) name.Append((char)h[at]);
                return name.ToString();
            }
            return "";
        }
        private static string XexInternalName(string path)
        {
            try
            {
                var h = new byte[4096];
                using (var f = File.OpenRead(path)) { int n = f.Read(h, 0, h.Length); Array.Resize(ref h, n); }
                return XexInternalName(h);
            }
            catch (IOException) { return ""; }
            catch (UnauthorizedAccessException) { return ""; }
        }
    }
}
