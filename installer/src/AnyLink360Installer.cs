// SPDX-License-Identifier: GPL-3.0-or-later
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Net;
using System.Net.Http;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
using System.Windows.Forms;
using Microsoft.Win32;

namespace AnyLink360Installer
{
    public partial class InstallerForm : Form
    {
        private readonly Color Bg = Color.FromArgb(24, 26, 32);
        private readonly Color Card = Color.FromArgb(34, 38, 48);
        private readonly Color Green = Color.FromArgb(16, 185, 129);
        private readonly Color Red = Color.FromArgb(239, 68, 68);
        private readonly Color Amber = Color.FromArgb(245, 158, 11);

        private Panel pnlContent;
        private Button btnNext, btnBack, btnCancel;
        private Button btnUninstallMode;
        private bool isUninstallMode = false;
        private Label lblTitle, lblSub;
        private int currentPage = 0;

        // Paso 1: tipo de hack
        private RadioButton rbAuto, rbRgh, rbXeu, rbPP;
        private CheckBox chkXboxWirelessFw;
        private Label lblP1FwHint;
        // Origen de los archivos: ultima release de GitHub o archivos locales integrados
        private RadioButton rbSrcGitHub, rbSrcLocal;
        private Label lblSource, lblSourceHint;
        // Paso 2: destino
        private RadioButton rbDrive, rbFtp;
        private ComboBox cmbDrive;
        private Label lblDriveInfo;
        private TextBox txtIp, txtUser, txtPass;
        // Paso 3: conflictos
        private ListView lvConflicts;
        private CheckBox chkRemove;
        private Label lblConflictInfo;
        private Label lblLaunchSource;
        // Paso 4: instalacion
        private ProgressBar progress;
        private TextBox txtLog;
        // Etiquetas traducibles (para poder actualizar su texto al cambiar idioma)
        private Label lblP1Title, lblP1Hint;
        private Label lblP2Title, lblP2FtpData, lblP2Ip, lblP2User, lblP2Pass;
        private Label lblP3Title, lblP4Title;

        private string baseDir;
        private string tempPayloadDir;
        private bool isInstalling = false;
        private bool useFtp;
        private bool ftpUsePassive = true;
        private string driveRoot = "";
        private string ftpHost = "", ftpUser = "xbox", ftpPass = "xbox";
        private string launchRaw = "";
        private byte[] launchBackup = new byte[0];   // bytes originales, para el .bak
        private Encoding launchEncoding = new UTF8Encoding(false);
        private sealed class PploaderIniTarget
        {
            public bool IsFtp;
            public string Path = "";
            public string Raw = "";
            public byte[] Original = new byte[0];
            public Encoding Encoding = new UTF8Encoding(false);
            public string UpdatedRaw = "";
            public bool Existed;
            public int Slot;
        }
        private readonly List<PploaderIniTarget> ppIniTargets = new List<PploaderIniTarget>();
        private string lastLaunchStatus = "";
        private bool launchIniFound = false;
        private bool launchIniDownloadError = false;
        private List<string> ftpDiscoveredRoots = new List<string>();
        private string launchSourceFtpPath = "";
        private string launchFtpPath = "/Hdd1/launch.ini";
        private string ftpRootPath = "/Hdd1";
        private bool isUpdatingExisting = false;
        private string activePluginRel = "AnyLink360.xex";
        private readonly PluginRow[] slotRow = new PluginRow[6];   // plugin conocido de cada slot, 1..5
        private readonly string[] slotPath = new string[6];
        private bool fillingSlots;

        // Copia de src\plugin_table.h. test_plugin_table compara las dos: si cambia una,
        // hay que cambiar la otra.
        private const int PM_SUB = 0, PM_FILE = 1;
        private const int PA_REMOVE = 0, PA_WARN = 1, PA_YIELD = 2, PA_COEXIST = 3;
        private const int PT_USB = 1, PT_BT = 2, PT_PAD = 4, PT_GUIDE = 8, PT_NET = 16, PT_AUDIO = 32,
                          PT_KERNEL = 64, PT_MEMORY = 128;
        private sealed class PluginRow
        {
            public string Pattern;
            public int Match, Action, Touches;
            public string Label;
        }
        private static PluginRow Row(string pattern, int match, int action, int touches, string label)
        {
            return new PluginRow { Pattern = pattern, Match = match, Action = action, Touches = touches, Label = label };
        }
        private static readonly PluginRow[] kPluginRows = {
            // PLUGIN_TABLE inicio
            Row("blue360", PM_SUB, PA_REMOVE, PT_USB | PT_BT | PT_PAD | PT_AUDIO, "Blue360/BT360"),
            Row("bt360", PM_SUB, PA_REMOVE, PT_USB | PT_BT | PT_PAD | PT_AUDIO, "Blue360/BT360"),
            Row("bt_plugin", PM_SUB, PA_REMOVE, PT_USB | PT_BT | PT_PAD | PT_AUDIO, "Blue360/BT360"),
            Row("xbox360bt", PM_SUB, PA_REMOVE, PT_USB | PT_BT | PT_PAD | PT_AUDIO, "Blue360/BT360"),
            Row("usbdsecpatch", PM_SUB, PA_REMOVE, PT_KERNEL, "UsbdSecPatch"),
            Row("xinputcapspatch", PM_SUB, PA_REMOVE, PT_KERNEL, "XInputCapsPatch"),
            Row("hiddriver", PM_SUB, PA_REMOVE, PT_USB | PT_PAD, "hiddriver360"),
            Row("hid_filter", PM_SUB, PA_REMOVE, PT_USB | PT_PAD, "USB HID"),
            Row("hidfilter", PM_SUB, PA_REMOVE, PT_USB | PT_PAD, "USB HID"),
            Row("usbhid", PM_SUB, PA_REMOVE, PT_USB | PT_PAD, "USB HID"),
            Row("xboxhid", PM_SUB, PA_REMOVE, PT_USB | PT_PAD, "USB HID"),
            Row("x360remap", PM_SUB, PA_REMOVE, PT_USB | PT_PAD | PT_KERNEL, "X360Remap"),
            Row("netusb360", PM_SUB, PA_REMOVE, PT_USB | PT_NET, "NetUsb360"),
            Row("usbnet360", PM_SUB, PA_REMOVE, PT_USB | PT_NET, "NetUsb360"),
            Row("cusbenet", PM_SUB, PA_REMOVE, PT_USB | PT_NET, "CUsbEnet"),
            Row("usbenet", PM_SUB, PA_REMOVE, PT_USB | PT_NET, "CUsbEnet"),
            Row("ampjack", PM_SUB, PA_REMOVE, PT_USB | PT_PAD | PT_AUDIO, "AmpJack"),
            Row("xw.xex", PM_FILE, PA_REMOVE, PT_USB | PT_PAD | PT_AUDIO, "AmpJack"),
            Row("xw1.xex", PM_FILE, PA_REMOVE, PT_USB | PT_PAD | PT_AUDIO, "AmpJack"),
            Row("xa.xex", PM_FILE, PA_REMOVE, PT_USB | PT_PAD | PT_AUDIO, "AmpJack"),
            Row("usb_audio", PM_SUB, PA_REMOVE, PT_USB | PT_AUDIO, "USB Audio"),
            Row("usbaudio", PM_SUB, PA_REMOVE, PT_USB | PT_AUDIO, "USB Audio"),
            Row("xbaudio", PM_SUB, PA_REMOVE, PT_USB | PT_AUDIO, "USB Audio"),
            Row("wirelessinput360", PM_SUB, PA_WARN, PT_PAD, "WirelessInput360"),
            Row("inputbridge", PM_SUB, PA_WARN, PT_PAD, "Omni360 Input Bridge"),
            Row("godstixtools", PM_SUB, PA_WARN, PT_MEMORY, "GodStixTools"),
            Row("omni360guide", PM_SUB, PA_YIELD, PT_GUIDE, "Omni360 Guide"),
            Row("guia360", PM_SUB, PA_YIELD, PT_GUIDE, "Series360 guia360"),
            Row("nexusplugin", PM_SUB, PA_YIELD, PT_GUIDE, "NexusPlugin"),
            Row("hidmouse", PM_SUB, PA_YIELD, PT_USB, "hidmouse"),
            Row("nexuslink", PM_SUB, PA_COEXIST, PT_NET, "NexusLink"),
            Row("gsnetiso", PM_SUB, PA_COEXIST, PT_NET, "GsNetIso"),
            // PLUGIN_TABLE fin
        };

        private static PluginRow LookupPlugin(string value)
        {
            if (string.IsNullOrEmpty(value) ||
                value.IndexOf("AnyLink360", StringComparison.OrdinalIgnoreCase) >= 0) return null;
            foreach (var row in kPluginRows)
            {
                bool hit = row.Match == PM_SUB
                    ? value.IndexOf(row.Pattern, StringComparison.OrdinalIgnoreCase) >= 0
                    : Regex.IsMatch(value, @"(?:^|[\\/:= \t""])" + Regex.Escape(row.Pattern) + @"(?:[""\s;]|$)",
                                    RegexOptions.IgnoreCase | RegexOptions.CultureInvariant);
                if (hit) return row;
            }
            return null;
        }

        // Se puede marcar para quitar: choca o puede chocar. Los demas plugins no se tocan.
        private static bool Removable(PluginRow row)
        {
            return row != null && (row.Action == PA_REMOVE || row.Action == PA_WARN);
        }

        private static readonly Regex kPluginLine =
            new Regex(@"^\s*plugin\s*([1-5])\s*=\s*(.*)$", RegexOptions.IgnoreCase | RegexOptions.CultureInvariant);

        private static string Eol(string raw)
        {
            return raw != null && raw.Contains('\n') && !raw.Contains("\r\n") ? "\n" : "\r\n";
        }

        // Quita las lineas pluginN que diga drop(slot, valor). Un comentario detras del valor
        // se queda en su propia linea; el resto del archivo no cambia.
        private static string DropPluginLines(string raw, Func<int, string, bool> drop)
        {
            string eol = Eol(raw);
            var keep = new List<string>();
            foreach (var line in (raw ?? "").Split('\n'))
            {
                string l = line.TrimEnd('\r');
                var m = kPluginLine.Match(l);
                if (m.Success && drop(int.Parse(m.Groups[1].Value), m.Groups[2].Value))
                {
                    int note = m.Groups[2].Value.IndexOf(';');
                    if (note >= 0) keep.Add(m.Groups[2].Value.Substring(note));
                    continue;
                }
                keep.Add(l);
            }
            return string.Join(eol, keep.ToArray());
        }

        private bool SlotTicked(int slot)
        {
            return lvConflicts != null && slot >= 1 && slot < lvConflicts.Items.Count &&
                   Removable(slotRow[slot]) && lvConflicts.Items[slot].Checked;
        }

        private int selectedSlot = -1; // -1 = auto (primer slot vacio); 1..5 = slot manual
        private ComboBox cmbLang;
        private int currentLang = 0;   // orden de InstallerText.Languages

        private string X(string key, params object[] args) { return InstallerText.Get(currentLang, key, args); }

        public InstallerForm()
        {
            settings = InstallerSettings.Load();
            currentLang = settings.Lang;
            Text = X("title");
            Size = new Size(680, 670);
            StartPosition = FormStartPosition.CenterScreen;
            FormBorderStyle = FormBorderStyle.FixedDialog;
            MaximizeBox = false;
            BackColor = Bg;
            ForeColor = Color.White;
            Font = new Font("Segoe UI", 9.5f);
            baseDir = ResolvePayloadDir();

            InitDialogs();
            BuildShell();
            BuildWelcomePage();
            BuildDestPage();
            BuildConflictPage();
            BuildInstallPage();
            ShowPage(0);
        }

        private string ResolvePayloadDir()
        {
            string exeDir = Path.GetDirectoryName(Environment.ProcessPath) ?? AppDomain.CurrentDomain.BaseDirectory;
            bool hasPlugin = File.Exists(Path.Combine(exeDir, "AnyLink360_RGH.xex")) &&
                             File.Exists(Path.Combine(exeDir, "AnyLink360_XeUnshackle.xex")) &&
                             File.Exists(Path.Combine(exeDir, "AnyLink360_PeerPressure.xex"));
            bool hasManager = File.Exists(Path.Combine(exeDir, "Apps", "AnyLink 360 Manager", "default.xex"));
            bool hasFirmware = Directory.Exists(Path.Combine(exeDir, "firmware"));
            // El payload embebido es la fuente de verdad del instalador. Antes se
            // preferian los archivos que habia junto al .exe; si el usuario lo
            // ejecutaba desde una carpeta de proyecto con un Apps/ viejo, se
            // instalaba un Manager antiguo con el plugin nuevo y el Manager
            // mostraba "PLUGIN ON DISK - REBOOT CONSOLE". Solo se usa el modo
            // local si se pide expresamente para desarrollo.
            bool useLocalPayload = string.Equals(
                Environment.GetEnvironmentVariable("ANYLINK360_USE_LOCAL_PAYLOAD"),
                "1",
                StringComparison.Ordinal);
            if (useLocalPayload && hasPlugin && hasManager && hasFirmware)
            {
                return exeDir;
            }

            try
            {
                using (var stream = Assembly.GetExecutingAssembly().GetManifestResourceStream("AnyLink360.payload.zip"))
                {
                    if (stream != null)
                    {
                        string tmp = Path.Combine(Path.GetTempPath(), "AnyLink360_Setup_" + Process.GetCurrentProcess().Id);
                        if (Directory.Exists(tmp)) Directory.Delete(tmp, true);
                        Directory.CreateDirectory(tmp);
                        string fullTmp = Path.GetFullPath(tmp) + Path.DirectorySeparatorChar;
                        using (var zip = new ZipArchive(stream, ZipArchiveMode.Read))
                        {
                            foreach (var entry in zip.Entries)
                            {
                                if (string.IsNullOrEmpty(entry.Name)) continue;
                                string dst = Path.GetFullPath(Path.Combine(tmp, entry.FullName));
                                if (!dst.StartsWith(fullTmp, StringComparison.OrdinalIgnoreCase)) continue;
                                Directory.CreateDirectory(Path.GetDirectoryName(dst));
                                using (var es = entry.Open())
                                using (var fs = File.Create(dst))
                                    es.CopyTo(fs);
                            }
                        }
                        tempPayloadDir = tmp;
                        return tmp;
                    }
                }
            }
            catch { }
            return exeDir;
        }

        protected override void OnFormClosing(FormClosingEventArgs e)
        {
            if (isInstalling)
            {
                e.Cancel = true;
                return;
            }
            base.OnFormClosing(e);
        }

        protected override void OnFormClosed(FormClosedEventArgs e)
        {
            base.OnFormClosed(e);
            if (!string.IsNullOrEmpty(tempPayloadDir))
            {
                try { if (Directory.Exists(tempPayloadDir)) Directory.Delete(tempPayloadDir, true); } catch { }
            }
        }

        // ----------------------------------------------------------------
        // Shell: cabecera + botones Next/Back
        // ----------------------------------------------------------------
        private void BuildShell()
        {
            lblTitle = new Label
            {
                Text = X("title"),
                Font = new Font("Segoe UI", 13f, FontStyle.Bold),
                ForeColor = Green,
                Location = new Point(24, 18),
                AutoSize = true
            };
            lblSub = new Label
            {
                ForeColor = Color.LightGray,
                Location = new Point(24, 46),
                Size = new Size(430, 40),
                AutoSize = false
            };
            cmbLang = new ComboBox
            {
                Location = new Point(520, 18),
                Width = 120,
                DropDownStyle = ComboBoxStyle.DropDownList,
                BackColor = Card,
                ForeColor = Color.White,
                FlatStyle = FlatStyle.Flat
            };
            cmbLang.Items.AddRange(InstallerText.Languages);
            cmbLang.SelectedIndex = currentLang;
            cmbLang.SelectedIndexChanged += (s, e) => { if (cmbLang.SelectedIndex >= 0) { currentLang = settings.Lang = cmbLang.SelectedIndex; settings.Save(); ApplyLanguage(); } };

            pnlContent = new Panel { Location = new Point(24, 92), Size = new Size(620, 465) };

            btnBack = MakeButton(X("back"), new Point(24, 572), 110, Color.FromArgb(45, 52, 66), Color.White);
            btnBack.Click += (s, e) =>
            {
                if (isUninstallMode && currentPage == 1)
                {
                    isUninstallMode = false;
                    ShowPage(0);
                }
                else if (isUninstallMode && currentPage == 3)
                {
                    ShowPage(1);
                }
                else
                {
                    ShowPage(currentPage == 3 && IsPp ? 1 : currentPage - 1);   // Peer Pressure no pasa por el paso 3
                }
            };
            btnNext = MakeButton(X("next"), new Point(534, 572), 110, Green, Color.Black);
            btnNext.Click += (s, e) => OnNext();
            btnCancel = MakeButton(X("exit"), new Point(144, 572), 110, Color.FromArgb(60, 26, 26), Color.White);
            btnCancel.Click += (s, e) => Close();

            Controls.AddRange(new Control[] { lblTitle, lblSub, cmbLang, pnlContent, btnBack, btnNext, btnCancel });
        }

        private void ApplyLanguage()
        {
            Text = isUninstallMode ? X("un_title") : X("title");
            lblTitle.Text = isUninstallMode ? X("un_title") : X("title");
            lblTitle.ForeColor = isUninstallMode ? Red : Green;
            lblSub.Text = isUninstallMode ? X("un_sub") : "";
            btnBack.Text = X("back");
            if (isUninstallMode)
            {
                btnNext.Text = (currentPage == 1) ? X("un_do") : X("exit");
                btnNext.BackColor = (currentPage == 1) ? Red : Green;
                btnNext.ForeColor = (currentPage == 1) ? Color.White : Color.Black;
            }
            else
            {
                btnNext.Text = currentPage != pages.Length - 1 ? X("next") : progress != null && progress.Value >= 100 ? X("exit") : X("install");
                btnNext.BackColor = Green;
                btnNext.ForeColor = Color.Black;
            }
            btnCancel.Text = X("exit");
            if (btnUninstallMode != null) btnUninstallMode.Text = X("un_btn");

            // Actualizar textos sin reconstruir (conserva el estado del usuario).
            if (lblP1Title != null) lblP1Title.Text = X("hack_title");
            if (chkXboxWirelessFw != null) chkXboxWirelessFw.Text = X("xw_opt");
            if (lblP1FwHint != null) lblP1FwHint.Text = X("xw_hint");
            if (rbAuto != null) rbAuto.Text = X("hack_auto");
            if (rbRgh != null) rbRgh.Text = X("rgh");
            if (rbXeu != null) rbXeu.Text = X("xe");
            if (rbPP != null) rbPP.Text = X("pp");
            RefreshVariantHint();

            if (lblP2Title != null) lblP2Title.Text = X("dest_title");
            if (lblP2FtpData != null) lblP2FtpData.Text = X("ftp_data");
            if (lblP2Ip != null) lblP2Ip.Text = X("ip");
            if (lblP2User != null) lblP2User.Text = X("user");
            if (lblP2Pass != null) lblP2Pass.Text = X("pass");
            if (rbDrive != null) rbDrive.Text = X("drive");
            if (rbFtp != null) rbFtp.Text = X("ftp");

            if (lblDash != null) lblDash.Text = X("dash_label");
            if (lblDashDir != null) lblDashDir.Text = X("dash_dir");
            if (btnGoBack != null) btnGoBack.Text = X("back_btn");
            if (cmbDash != null) FillDashes();
            if (rbDrive != null) ToggleDest();

            if (lblP3Title != null) lblP3Title.Text = X("slot_title");
            if (chkRemove != null) chkRemove.Text = X("remove_all");
            if (lblConflictInfo != null) lblConflictInfo.Text = X("slot_info");

            if (lblP4Title != null) lblP4Title.Text = isUninstallMode ? X("un_progress") : X("progress");
            if (lblSource != null) lblSource.Text = X("src_title");
            if (rbSrcGitHub != null) rbSrcGitHub.Text = X("src_github");
            if (rbSrcLocal != null) rbSrcLocal.Text = X("src_local");
            if (lblSourceHint != null) lblSourceHint.Text = X("src_hint");

            // Refrescar la lista de slots si estamos en esa página (conservando la selección).
            if (currentPage == 2 && !string.IsNullOrEmpty(launchRaw))
            {
                int prev = selectedSlot;
                DetectConflicts();
                selectedSlot = prev;
                int selIdx = (prev < 0) ? 0 : prev;
                if (lvConflicts.Items.Count > selIdx)
                    lvConflicts.Items[selIdx].Selected = true;
            }
        }

        private Button MakeButton(string text, Point loc, int w, Color bg, Color fg)
        {
            return new Button
            {
                Text = text,
                Location = loc,
                Width = w,
                Height = 34,
                BackColor = bg,
                ForeColor = fg,
                FlatStyle = FlatStyle.Flat,
                Font = new Font("Segoe UI", 9.5f, FontStyle.Bold),
                Cursor = Cursors.Hand
            };
        }

        private void ShowPage(int idx)
        {
            currentPage = idx;
            if (idx == 0) isUninstallMode = false;
            pnlContent.Controls.Clear();
            Panel p = pages[idx];
            p.Location = Point.Empty;
            pnlContent.Controls.Add(p);
            btnBack.Visible = idx > 0;
            ApplyLanguage();
        }

        private Panel[] pages;

        private Panel WrapPage(Control[] controls)
        {
            var p = new Panel { Dock = DockStyle.Fill };
            p.Controls.AddRange(controls);
            return p;
        }

        // ----------------------------------------------------------------
        // Paso 1: tipo de hack
        // ----------------------------------------------------------------
        private void BuildWelcomePage()
        {
            lblP1Title = new Label
            {
                Text = X("hack_title"),
                Location = new Point(8, 10), AutoSize = true, Font = new Font("Segoe UI", 10.5f, FontStyle.Bold)
            };
            // Cada grupo de radios va en su propio Panel: en WinForms los
            // RadioButton del mismo contenedor son mutuamente excluyentes.
            var pnlVariants = new Panel { Location = new Point(0, 36), Size = new Size(610, 136) };
            rbAuto = MakeRadio(X("hack_auto"), new Point(16, 8));
            rbRgh = MakeRadio(X("rgh"), new Point(16, 40));
            rbXeu = MakeRadio(X("xe"), new Point(16, 72));
            rbPP = MakeRadio(X("pp"), new Point(16, 104));
            (settings.Hack == Hack.Rgh ? rbRgh : settings.Hack == Hack.Xe ? rbXeu : settings.Hack == Hack.Pp ? rbPP : rbAuto).Checked = true;
            pnlVariants.Controls.AddRange(new Control[] { rbAuto, rbRgh, rbXeu, rbPP });
            lblP1Hint = new Label
            {
                Text = X("hack_hint"),
                Location = new Point(16, 174), Size = new Size(590, 34), AutoSize = false, ForeColor = Color.LightGray
            };
            chkXboxWirelessFw = new CheckBox
            {
                Text = X("xw_opt"),
                Location = new Point(12, 210),
                Size = new Size(596, 44),
                AutoSize = false,
                Checked = false,
                ForeColor = Color.White
            };
            lblP1FwHint = new Label
            {
                Text = X("xw_hint"),
                Location = new Point(36, 256),
                Size = new Size(570, 24),
                ForeColor = Color.LightGray
            };
            var pnlSourceGroup = new Panel { Location = new Point(0, 286), Size = new Size(610, 124) };
            lblSource = new Label
            {
                Text = X("src_title"),
                Location = new Point(16, 6),
                AutoSize = true,
                Font = new Font("Segoe UI", 10f, FontStyle.Bold),
                ForeColor = Color.White
            };
            rbSrcGitHub = MakeRadio(X("src_github"), new Point(24, 34));
            rbSrcLocal = MakeRadio(X("src_local"), new Point(24, 60));
            rbSrcGitHub.Checked = true;
            lblSourceHint = new Label
            {
                Text = X("src_hint"),
                Location = new Point(40, 90),
                Size = new Size(566, 34),
                AutoSize = false,
                ForeColor = Color.LightGray,
                Font = new Font("Segoe UI", 8.5f)
            };
            pnlSourceGroup.Controls.AddRange(new Control[] { lblSource, rbSrcGitHub, rbSrcLocal, lblSourceHint });
            EventHandler refreshVariantHint = (s, e) => RefreshVariantHint();
            rbAuto.CheckedChanged += refreshVariantHint;
            rbRgh.CheckedChanged += refreshVariantHint;
            rbXeu.CheckedChanged += refreshVariantHint;
            rbPP.CheckedChanged += refreshVariantHint;

            btnUninstallMode = new Button
            {
                Text = X("un_btn"),
                Location = new Point(16, 418),
                Size = new Size(588, 38),
                BackColor = Color.FromArgb(130, 32, 36),
                ForeColor = Color.White,
                FlatStyle = FlatStyle.Flat,
                Font = new Font("Segoe UI", 9.5f, FontStyle.Bold),
                Cursor = Cursors.Hand
            };
            btnUninstallMode.FlatAppearance.BorderColor = Red;
            btnUninstallMode.Click += (s, e) =>
            {
                isUninstallMode = true;
                ShowPage(1);
            };

            pages = new Panel[4];
            pages[0] = WrapPage(new Control[] { lblP1Title, pnlVariants, lblP1Hint, chkXboxWirelessFw, lblP1FwHint, pnlSourceGroup, btnUninstallMode });
        }

        private RadioButton MakeRadio(string text, Point loc)
        {
            return new RadioButton
            {
                Text = text,
                Location = loc,
                AutoSize = true,
                Font = new Font("Segoe UI", 10f),
                ForeColor = Color.White
            };
        }

        // ----------------------------------------------------------------
        // Paso 2: destino
        // ----------------------------------------------------------------
        private void BuildDestPage()
        {
            lblP2Title = new Label { Text = X("dest_title"), Location = new Point(8, 10), AutoSize = true, Font = new Font("Segoe UI", 10.5f, FontStyle.Bold) };
            rbDrive = MakeRadio(X("drive"), new Point(16, 55));
            rbFtp = MakeRadio(X("ftp"), new Point(16, 95));
            rbFtp.Checked = true;

            cmbDrive = new ComboBox
            {
                Location = new Point(40, 130), Width = 180, DropDownStyle = ComboBoxStyle.DropDownList,
                BackColor = Card, ForeColor = Color.White, FlatStyle = FlatStyle.Flat
            };
            string sysRoot = Path.GetPathRoot(Environment.SystemDirectory) ?? "C:\\";
            int firstFixedIndex = -1;
            int firstOtherIndex = -1;
            foreach (var d in DriveInfo.GetDrives())
            {
                if (!d.IsReady) continue;
                if (string.Equals(d.Name, sysRoot, StringComparison.OrdinalIgnoreCase)) continue;
                try { if (Directory.Exists(Path.Combine(d.Name, "Windows", "System32"))) continue; } catch { }
                int idx = cmbDrive.Items.Add(d.Name + "  (" + d.DriveType + ")");
                if (firstOtherIndex < 0) firstOtherIndex = idx;
                if (firstFixedIndex < 0 && d.DriveType == DriveType.Fixed) firstFixedIndex = idx;
            }
            if (firstFixedIndex >= 0) cmbDrive.SelectedIndex = firstFixedIndex;
            else if (firstOtherIndex >= 0) cmbDrive.SelectedIndex = firstOtherIndex;

            lblDriveInfo = new Label
            {
                Location = new Point(240, 132), Size = new Size(360, 80), ForeColor = Color.LightGray
            };
            cmbDrive.SelectedIndexChanged += (s, e) => UpdateDriveInfo();

            lblP2FtpData = new Label { Text = X("ftp_data"), Location = new Point(16, 220), AutoSize = true };
            lblP2Ip = new Label { Text = X("ip"), Location = new Point(16, 250), AutoSize = true };
            txtIp = new TextBox { Location = new Point(90, 246), Width = 150, Text = "192.168.1.100" };
            lblP2User = new Label { Text = X("user"), Location = new Point(250, 250), AutoSize = true };
            txtUser = new TextBox { Location = new Point(318, 246), Width = 80, Text = "xbox" };
            lblP2Pass = new Label { Text = X("pass"), Location = new Point(408, 250), AutoSize = true };
            txtPass = new TextBox { Location = new Point(494, 246), Width = 100, Text = "xbox", UseSystemPasswordChar = true };

            rbDrive.CheckedChanged += (s, e) => ToggleDest();
            rbFtp.CheckedChanged += (s, e) => ToggleDest();
            ToggleDest();

            BuildDashAndBack();
            pages[1] = WrapPage(new Control[] { lblDash, cmbDash, lblDashDir, txtDash, btnGoBack, lblP2Title, rbDrive, rbFtp, cmbDrive, lblDriveInfo, lblP2FtpData, lblP2Ip, txtIp, lblP2User, txtUser, lblP2Pass, txtPass });
        }

        private void ToggleDest()
        {
            bool ftp = rbFtp.Checked;
            cmbDrive.Enabled = !ftp;
            lblDriveInfo.Enabled = !ftp;
            txtIp.Enabled = txtUser.Enabled = txtPass.Enabled = ftp;
            if (!ftp)
            {
                if (cmbDrive.Items.Count == 0)
                {
                    lblDriveInfo.ForeColor = Amber;
                    lblDriveInfo.Text = X("no_drives");
                }
                else
                {
                    UpdateDriveInfo();
                }
            }
        }

        private void UpdateDriveInfo()
        {
            if (cmbDrive.SelectedIndex < 0) return;
            string driveName = cmbDrive.SelectedItem.ToString().Substring(0, 2);
            var di = new DriveInfo(driveName);
            string cls = ClassifyDrive(di);
            if (cls == "usb")
            {
                lblDriveInfo.ForeColor = Red;
                lblDriveInfo.Text = X("usb", driveName);
            }
            else if (cls == "external")
            {
                lblDriveInfo.ForeColor = Amber;
                lblDriveInfo.Text = X("usb", driveName);
            }
            else
            {
                lblDriveInfo.ForeColor = Green;
                lblDriveInfo.Text = X("fixed", driveName);
            }
        }

        private string ClassifyDrive(DriveInfo di)
        {
            try
            {
                // Nota: los discos externos USB/SATA que Windows reporta como "Fixed"
                // no se distinguen de un HDD interno sin WMI (System.Management).
                // El script PowerShell (AnyLink360_Installer.ps1) si lo hace via CIM.
                switch (di.DriveType)
                {
                    case DriveType.Removable: return "usb";
                    case DriveType.Fixed:     return "hdd";
                    case DriveType.CDRom:     return "cd";
                    case DriveType.Network:   return "network";
                    default:                  return "unknown";
                }
            }
            catch { return "unknown"; }
        }

        // Devuelve el alias de unidad Xbox (Hdd:, Usb0:, Usb1:...) del destino
        // real elegido (unidad montada o raiz FTP), sin forzar Hdd1:.
        private string TargetDriveAlias()
        {
            if (useFtp)
            {
                string r = (ftpRootPath ?? "/Hdd1").Trim().TrimEnd('/');
                if (r.StartsWith("/Usb", StringComparison.OrdinalIgnoreCase))
                {
                    string num = r.Substring(4);
                    if (num.Length == 1 && char.IsDigit(num[0])) return "Usb" + num + ":";
                    return "Usb0:";
                }
                if (r.StartsWith("/IntMu", StringComparison.OrdinalIgnoreCase) ||
                    r.StartsWith("/OnBoardMU", StringComparison.OrdinalIgnoreCase)) return "IntMu:";
                return "Hdd:";
            }
            try
            {
                if (!string.IsNullOrEmpty(driveRoot) && driveRoot.Length >= 2)
                {
                    string root = driveRoot.Substring(0, 2) + "\\";
                    var di = new DriveInfo(root);
                    if (ClassifyDrive(di) == "usb") return "Usb0:";
                }
            }
            catch { }
            return "Hdd:";
        }

        private bool HasExistingInstallAtDriveRoot(string root)
        {
            try
            {
                string[] probes = {
                    "AnyLink360.xex", "Plugins\\AnyLink360.xex", "Apps\\AnyLink 360\\AnyLink360.xex",
                    "PeerPressure\\AnyLink360.xex",
                    "Apps\\AnyLink 360 Manager\\default.xex",
                    "Apps\\AnyLink 360\\firmware\\AnyLink360_firmware.pack",
                    "Apps\\AnyLink 360\\config.ini"
                };
                foreach (var p in probes)
                    if (File.Exists(Path.Combine(root, p))) return true;
                string fw = Path.Combine(root, "Apps\\AnyLink 360\\firmware");
                if (Directory.Exists(fw) && Directory.GetFiles(fw).Length > 0) return true;
            }
            catch { }
            return false;
        }

        private bool HasFtpRoot(string rootName)
        {
            string want = "/" + rootName.Trim('/');
            if (ftpDiscoveredRoots.Any(d => string.Equals("/" + d, want, StringComparison.OrdinalIgnoreCase)))
                return true;
            try { return FtpFileExists(want + "/", 2500); } catch { return false; }
        }

        private bool HasExistingInstallAtFtpRoot(string root)
        {
            try
            {
                string[] probes = {
                    "/AnyLink360.xex", "/Plugins/AnyLink360.xex", "/Apps/AnyLink 360/AnyLink360.xex",
                    "/PeerPressure/AnyLink360.xex",
                    "/Apps/AnyLink 360 Manager/default.xex",
                    "/Apps/AnyLink 360/firmware/pack_manifest.txt",
                    "/Apps/AnyLink 360/config.ini"
                };
                foreach (var p in probes)
                    if (FtpFileExists(root + p, 3000)) return true;
            }
            catch { }
            return false;
        }

        // ----------------------------------------------------------------
        // Paso 3: conflictos (se detectan al pulsar Siguiente)
        // ----------------------------------------------------------------
        private void BuildConflictPage()
        {
            lblP3Title = new Label { Text = X("slot_title"), Location = new Point(8, 10), AutoSize = true, Font = new Font("Segoe UI", 10.5f, FontStyle.Bold) };
            lblLaunchSource = new Label
            {
                Text = "",
                Location = new Point(8, 36),
                Size = new Size(600, 20),
                ForeColor = Color.LightGray
            };
            lvConflicts = new ListView
            {
                Location = new Point(8, 60), Size = new Size(600, 185), View = View.Details,
                FullRowSelect = true, GridLines = true, BackColor = Card, ForeColor = Color.White,
                HideSelection = false, MultiSelect = false, CheckBoxes = true
            };
            lvConflicts.Columns.Add("Slot", 90);
            lvConflicts.Columns.Add("Plugin", 500);
            lvConflicts.SelectedIndexChanged += (s, e) =>
            {
                if (lvConflicts.SelectedIndices.Count > 0)
                {
                    int idx = lvConflicts.SelectedIndices[0];
                    selectedSlot = (idx == 0) ? -1 : idx; // 0 -> auto; 1..5 -> plugin1..plugin5
                }
            };

            chkRemove = new CheckBox
            {
                Text = X("remove_all"),
                Location = new Point(8, 255), AutoSize = true, Checked = false,
                ForeColor = Color.White
            };
            // Nada se quita sin elegirlo: solo se pueden marcar los plugins que chocan.
            lvConflicts.ItemCheck += (s, e) =>
            {
                if (!fillingSlots && !Removable(e.Index >= 1 && e.Index <= 5 ? slotRow[e.Index] : null))
                    e.NewValue = CheckState.Unchecked;
            };
            chkRemove.CheckedChanged += (s, e) =>
            {
                for (int i = 1; i <= 5 && i < lvConflicts.Items.Count; i++)
                    if (slotRow[i] != null && slotRow[i].Action == PA_REMOVE) lvConflicts.Items[i].Checked = chkRemove.Checked;
            };
            lblConflictInfo = new Label
            {
                Text = X("slot_info"),
                Location = new Point(8, 285), Size = new Size(600, 52), ForeColor = Color.LightGray
            };
            pages[2] = WrapPage(new Control[] { lblP3Title, lblLaunchSource, lvConflicts, chkRemove, lblConflictInfo });
        }

        private void DetectConflicts()
        {
            var ticked = new List<string>();
            for (int i = 1; i <= 5; i++) if (SlotTicked(i)) ticked.Add(slotPath[i]);
            fillingSlots = true;
            lvConflicts.Items.Clear();

            // Fila 0: Auto
            var autoItem = new ListViewItem("Auto");
            autoItem.SubItems.Add(X("slot_auto"));
            autoItem.BackColor = Color.FromArgb(16, 80, 40);
            lvConflicts.Items.Add(autoItem);

            Array.Clear(slotRow, 0, slotRow.Length);
            Array.Clear(slotPath, 0, slotPath.Length);
            int occupiedCount = 0;
            foreach (var line in (launchRaw ?? "").Split(new[] { '\r', '\n' }, StringSplitOptions.RemoveEmptyEntries))
            {
                var m = kPluginLine.Match(line);
                if (!m.Success) continue;
                int slotNum = int.Parse(m.Groups[1].Value);
                string path = m.Groups[2].Value;
                int semi = path.IndexOf(';');
                if (semi >= 0) path = path.Substring(0, semi);
                path = path.Trim().Trim('"');
                if (string.IsNullOrEmpty(path)) continue;
                if (string.IsNullOrEmpty(slotPath[slotNum])) occupiedCount++;
                slotPath[slotNum] = path;
                slotRow[slotNum] = LookupPlugin(path);
                int colon = path.IndexOf(':');
                if (!useFtp && colon > 0 && !path.Contains("..") &&
                    path.IndexOf("AnyLink360", StringComparison.OrdinalIgnoreCase) < 0)
                {
                    try
                    {
                        string inner = XexInternalName(
                            Path.Combine(driveRoot, path.Substring(colon + 1).TrimStart('\\', '/').Replace('/', '\\')));
                        if (inner.IndexOf("AnyLink360", StringComparison.OrdinalIgnoreCase) >= 0) slotRow[slotNum] = null;
                        else if (slotRow[slotNum] == null) slotRow[slotNum] = LookupPlugin(inner);
                    }
                    catch (ArgumentException) { }
                }
            }

            if (lblLaunchSource != null)
            {
                lblLaunchSource.Text = string.IsNullOrEmpty(lastLaunchStatus)
                    ? ""
                    : (lastLaunchStatus + "  (" + occupiedCount + "/5)");
                lblLaunchSource.ForeColor = launchIniDownloadError ? Red : (launchIniFound ? Green : Amber);
            }

            for (int i = 1; i <= 5; i++)
            {
                var it = new ListViewItem("plugin" + i);
                var row = slotRow[i];
                if (row != null && row.Action != PA_REMOVE)
                {
                    it.SubItems.Add(slotPath[i] + "   [" + row.Label + ": " + X(row.Action == PA_WARN ? "act_clash" : row.Action == PA_YIELD ? "act_adapt" : "act_ok") + "]");
                    if (row.Action == PA_WARN) it.ForeColor = Amber;
                }
                else if (row != null)
                {
                    it.SubItems.Add(slotPath[i] + "   " + X("conflict") + " " + row.Label);
                    it.BackColor = Color.FromArgb(200, 45, 45);
                    it.ForeColor = Color.White;
                    it.Font = new Font("Segoe UI", 9.5f, FontStyle.Bold);
                }
                else if (string.IsNullOrEmpty(slotPath[i]))
                {
                    it.SubItems.Add(X("empty"));
                    it.BackColor = Color.FromArgb(16, 60, 40);
                }
                else
                {
                    it.SubItems.Add(slotPath[i]);
                }
                it.Checked = Removable(row) && ticked.Contains(slotPath[i]);
                lvConflicts.Items.Add(it);
            }
            fillingSlots = false;

            lvConflicts.Items[0].Selected = true;
            selectedSlot = -1;
        }

        // ----------------------------------------------------------------
        // Paso 4: instalacion
        // ----------------------------------------------------------------
        private void BuildInstallPage()
        {
            lblP4Title = new Label { Text = X("progress"), Location = new Point(8, 10), AutoSize = true, Font = new Font("Segoe UI", 10.5f, FontStyle.Bold) };
            progress = new ProgressBar { Location = new Point(8, 45), Width = 600, Height = 26, Minimum = 0, Maximum = 100, Style = ProgressBarStyle.Continuous };
            txtLog = new TextBox
            {
                Location = new Point(8, 86),
                Size = new Size(600, 218),
                Multiline = true,
                ReadOnly = true,
                ScrollBars = ScrollBars.Vertical,
                BackColor = Card,
                ForeColor = Color.LightGray,
                BorderStyle = BorderStyle.FixedSingle,
                Font = new Font("Consolas", 9f)
            };
            pages[3] = WrapPage(new Control[] { lblP4Title, progress, txtLog });
        }

        private static string DecodeTextSmart(byte[] data)
        {
            if (data == null || data.Length == 0) return "";
            string s;
            if (data.Length >= 2 && data[0] == 0xFF && data[1] == 0xFE)
            {
                s = Encoding.Unicode.GetString(data, 2, data.Length - 2);
            }
            else if (data.Length >= 2 && data[0] == 0xFE && data[1] == 0xFF)
            {
                s = Encoding.BigEndianUnicode.GetString(data, 2, data.Length - 2);
            }
            else if (data.Length >= 3 && data[0] == 0xEF && data[1] == 0xBB && data[2] == 0xBF)
            {
                s = new UTF8Encoding(false).GetString(data, 3, data.Length - 3);
            }
            else
            {
                int sample = Math.Min(data.Length - (data.Length % 2), 128);
                int evenNulls = 0, oddNulls = 0, pairs = sample / 2;
                for (int i = 0; i < sample; i += 2)
                {
                    if (data[i] == 0) evenNulls++;
                    if (data[i + 1] == 0) oddNulls++;
                }
                if (pairs >= 2 && oddNulls > pairs / 3 && evenNulls == 0)
                    s = Encoding.Unicode.GetString(data);
                else if (pairs >= 2 && evenNulls > pairs / 3 && oddNulls == 0)
                    s = Encoding.BigEndianUnicode.GetString(data);
                else
                    s = IniEncoding(data, false).GetString(data);
            }
            if (s.Length > 0 && s[0] == '\uFEFF') s = s.Substring(1);
            return s.Replace("\0", "");
        }

        // Codificacion con la que hay que volver a guardar un ini. Lo que no es UTF-8 valido es
        // ANSI: Latin1 devuelve los mismos bytes. UTF-16 pasa a UTF-8, que es lo que leen
        // DashLaunch y pploader.
        private static Encoding IniEncoding(byte[] data, bool keepBom)
        {
            bool bom = data.Length >= 3 && data[0] == 0xEF && data[1] == 0xBB && data[2] == 0xBF;
            bool utf16 = data.Length >= 2 && ((data[0] == 0xFF && data[1] == 0xFE) || (data[0] == 0xFE && data[1] == 0xFF));
            if (!bom && !utf16)
            {
                try { new UTF8Encoding(false, true).GetString(data); }
                catch (ArgumentException) { return Encoding.Latin1; }
            }
            return new UTF8Encoding(bom && keepBom);
        }

        private static byte[] EncodeIni(string text, Encoding encoding)
        {
            return encoding.GetPreamble().Concat(encoding.GetBytes(text)).ToArray();
        }

        private void ReadLaunchIni()
        {
            launchRaw = "";
            launchBackup = new byte[0];
            launchEncoding = new UTF8Encoding(false);
            lastLaunchStatus = "";
            launchIniFound = false;
            launchIniDownloadError = false;
            launchSourceFtpPath = "";
            bool isBadAvatar = IsXe;
            launchFtpPath = isBadAvatar ? "/Usb0/launch.ini" : (ftpRootPath + "/launch.ini");
            if (useFtp)
            {
                var probeRoots = new List<string>();
                Action<string> addProbe = (r) =>
                {
                    if (string.IsNullOrWhiteSpace(r)) return;
                    string norm = "/" + r.Trim().Trim('/', '\\');
                    if (norm == "/" ||
                        norm.Equals("/Flash", StringComparison.OrdinalIgnoreCase) ||
                        norm.Equals("/Game", StringComparison.OrdinalIgnoreCase) ||
                        norm.Equals("/DVD", StringComparison.OrdinalIgnoreCase) ||
                        norm.Equals("/System", StringComparison.OrdinalIgnoreCase) ||
                        norm.Equals("/SysExt", StringComparison.OrdinalIgnoreCase) ||
                        norm.Equals("/HddX", StringComparison.OrdinalIgnoreCase)) return;
                    if (!probeRoots.Any(x => string.Equals(x, norm, StringComparison.OrdinalIgnoreCase)))
                        probeRoots.Add(norm);
                };

                string[] preferred = isBadAvatar
                    ? new[] { "/Usb0", "/Usb1", ftpRootPath, "/Hdd1", "/OnBoardMU", "/IntMu", "/IntMU", "/Hdd" }
                    : new[] { ftpRootPath, "/Hdd1", "/OnBoardMU", "/IntMu", "/IntMU", "/Usb0", "/Usb1", "/Hdd" };

                if (ftpDiscoveredRoots.Count > 0)
                {
                    foreach (var p in preferred)
                    {
                        var hit = ftpDiscoveredRoots.FirstOrDefault(d => string.Equals("/" + d, p, StringComparison.OrdinalIgnoreCase));
                        if (hit != null) addProbe("/" + hit);
                    }
                    foreach (var d in ftpDiscoveredRoots)
                    {
                        if (isBadAvatar && d.StartsWith("Usb", StringComparison.OrdinalIgnoreCase)) addProbe(d);
                    }
                    foreach (var d in ftpDiscoveredRoots) addProbe(d);
                }
                foreach (var p in preferred) addProbe(p);

                string primaryRoot = isBadAvatar ? "/Usb0" : ftpRootPath;
                bool hadNetworkErrorOnPrimary = false;
                foreach (var root in probeRoots)
                {
                    bool isPrimary = string.Equals(root, primaryRoot, StringComparison.OrdinalIgnoreCase);
                    int maxAttempts = isPrimary ? 2 : 1;
                    for (int attempt = 0; attempt < maxAttempts && !launchIniFound; ++attempt)
                    {
                        try
                        {
                            var data = FtpDownload(root + "/launch.ini", 6000);
                            launchRaw = DecodeTextSmart(data);
                            launchBackup = data;
                            launchEncoding = IniEncoding(data, true);
                            launchIniFound = true;
                            launchSourceFtpPath = root + "/launch.ini";
                            if (isBadAvatar)
                            {
                                // ABadAvatar / XeUnshackle boots from USB and reads Usb0:\launch.ini.
                                launchFtpPath = "/Usb0/launch.ini";
                                lastLaunchStatus = X("ini_from", root, "/Usb0");
                            }
                            else
                            {
                                // Escribir en la unidad destino real, sin forzar Hdd1:.
                                launchFtpPath = ftpRootPath + "/launch.ini";
                                lastLaunchStatus = X("ini_from", root, ftpRootPath);
                            }
                        }
                        catch (WebException wex) when (IsPermanentFtpError(wex))
                        {
                            break;
                        }
                        catch
                        {
                            if (isPrimary && attempt == maxAttempts - 1)
                                hadNetworkErrorOnPrimary = true;
                        }
                    }
                    if (launchIniFound || (isPrimary && hadNetworkErrorOnPrimary)) break;
                }
                if (!launchIniFound)
                {
                    if (hadNetworkErrorOnPrimary)
                    {
                        launchIniDownloadError = true;
                        lastLaunchStatus = X("ini_unreadable", launchFtpPath);
                    }
                    else
                    {
                        lastLaunchStatus = X("ini_none");
                    }
                }
            }
            else
            {
                string iniPath = null;
                try
                {
                    foreach (var f in Directory.GetFiles(driveRoot))
                    {
                        if (string.Equals(Path.GetFileName(f), "launch.ini", StringComparison.OrdinalIgnoreCase))
                        {
                            iniPath = f;
                            break;
                        }
                    }
                }
                catch { }
                if (iniPath == null && File.Exists(Path.Combine(driveRoot, "launch.ini")))
                    iniPath = Path.Combine(driveRoot, "launch.ini");

                if (iniPath != null)
                {
                    try
                    {
                        byte[] data = File.ReadAllBytes(iniPath);
                        launchRaw = DecodeTextSmart(data);
                        launchBackup = data;
                        launchEncoding = IniEncoding(data, true);
                        launchIniFound = true;
                        lastLaunchStatus = X("ini_from", driveRoot, driveRoot);
                    }
                    catch
                    {
                        launchIniDownloadError = true;
                        lastLaunchStatus = X("ini_unreadable", iniPath);
                    }
                }
                else
                {
                    lastLaunchStatus = X("ini_none");
                }
            }
        }

        private string DetectAuroraDefaultPath()
        {
            string[] candidates = {
                "Aurora/Aurora.xex",
                "Apps/Aurora/Aurora.xex",
                "AuroraLaunch/Aurora.xex",
                "Dashboard/Aurora/Aurora.xex",
                "Aurora 0.7b/Aurora.xex",
                "Aurora 0.7b.2/Aurora.xex"
            };
            foreach (var rel in candidates)
            {
                string dirRel = Path.GetDirectoryName(rel).Replace('\\', '/');
                if (useFtp)
                {
                    if (FtpFileExists(ftpRootPath + "/" + rel, 4000))
                    {
                        return TargetDriveAlias() + "\\" + rel.Replace('/', '\\');
                    }
                    var entries = FtpListNames(ftpRootPath + "/" + dirRel + "/");
                    if (entries.Any(n => string.Equals(n, "Aurora.xex", StringComparison.OrdinalIgnoreCase)))
                    {
                        return TargetDriveAlias() + "\\" + rel.Replace('/', '\\');
                    }
                }
                else
                {
                    if (File.Exists(Path.Combine(driveRoot, rel.Replace('/', '\\'))))
                    {
                        return TargetDriveAlias() + "\\" + rel.Replace('/', '\\');
                    }
                }
            }
            return null;
        }

        private string PploaderDefaultIni(bool xbdmFound)
        {
            // pploader crea por defecto Plugin1 = xbdm. Si no hay ini,
            // conservamos ese comportamiento y anadimos AnyLink despues.
            return xbdmFound
                ? "[Plugins]\r\nPlugin1 = " + TargetDriveAlias() + "\\PeerPressure\\xbdm.xex\r\n"
                : "";
        }

        private bool AddFtpPploaderTarget(string path, bool existed, string newRaw)
        {
            var target = new PploaderIniTarget { IsFtp = true, Path = path, Existed = existed };
            if (existed)
            {
                try { target.Original = FtpDownload(path, 8000); }
                catch (Exception ex)
                {
                    Say(X("pp_unreadable", path, ex.Message), MessageBoxButtons.OK);
                    return false;
                }
                target.Raw = DecodeTextSmart(target.Original);
                target.Encoding = IniEncoding(target.Original, false);   // pploader no salta la marca BOM
            }
            else
            {
                target.Raw = newRaw ?? "";
            }
            ppIniTargets.Add(target);
            return true;
        }

        private bool AddDrivePploaderTarget(string path, bool existed, string newRaw)
        {
            var target = new PploaderIniTarget { IsFtp = false, Path = path, Existed = existed };
            if (existed)
            {
                try { target.Original = File.ReadAllBytes(path); }
                catch (Exception ex)
                {
                    Say(X("pp_unreadable", path, ex.Message), MessageBoxButtons.OK);
                    return false;
                }
                target.Raw = DecodeTextSmart(target.Original);
                target.Encoding = IniEncoding(target.Original, false);   // pploader no salta la marca BOM
            }
            else
            {
                target.Raw = newRaw ?? "";
            }
            ppIniTargets.Add(target);
            return true;
        }

        private static bool TryFindPploaderSlot(string raw, out int slot)
        {
            slot = 0;
            string[] lines = (raw ?? "").Replace("\r\n", "\n").Replace('\r', '\n').Split('\n');
            int header = -1;
            for (int i = 0; i < lines.Length; ++i)
            {
                if (Regex.IsMatch(lines[i], @"^\s*\[\s*Plugins\s*\]\s*$", RegexOptions.IgnoreCase))
                {
                    header = i;
                    break;
                }
            }
            if (header < 0)
            {
                slot = 1;
                return true;
            }

            bool[] occupied = new bool[5];
            int existing = 0;
            for (int i = header + 1; i < lines.Length; ++i)
            {
                if (Regex.IsMatch(lines[i], @"^\s*\[.+\]\s*$")) break;
                var m = Regex.Match(lines[i], @"^\s*Plugin([1-5])\s*=\s*(.*)$", RegexOptions.IgnoreCase);
                if (!m.Success) continue;
                string value = m.Groups[2].Value.Trim();
                int comment = value.IndexOfAny(new[] { ';', '#' });
                if (comment >= 0) value = value.Substring(0, comment).Trim();
                if (value.Length == 0) continue;
                int n = int.Parse(m.Groups[1].Value);
                if (value.IndexOf("AnyLink360", StringComparison.OrdinalIgnoreCase) >= 0)
                {
                    existing = n;
                    break;
                }
                if (n >= 1 && n <= 5) occupied[n - 1] = true;
            }
            if (existing != 0)
            {
                slot = existing;
                return true;
            }
            for (int i = 0; i < 5; ++i)
            {
                if (!occupied[i])
                {
                    slot = i + 1;
                    return true;
                }
            }
            return false;
        }

        private string BuildPploaderIniContent(string raw, int targetSlot)
        {
            var lines = new List<string>(
                (raw ?? "").Replace("\r\n", "\n").Replace('\r', '\n').Split('\n'));

            // Localizar lineas dentro de secciones [Plugins] antes de quitar
            // duplicados. pploader solo lee claves PluginN dentro de [Plugins].
            bool[] inPlugins = new bool[lines.Count];
            bool inside = false;
            for (int i = 0; i < lines.Count; ++i)
            {
                var headerMatch = Regex.Match(lines[i], @"^\s*\[\s*(.*?)\s*\]\s*$");
                if (headerMatch.Success)
                {
                    inside = string.Equals(headerMatch.Groups[1].Value.Trim(),
                        "Plugins", StringComparison.OrdinalIgnoreCase);
                    continue;
                }
                inPlugins[i] = inside;
            }

            bool[] remove = new bool[lines.Count];
            for (int i = 0; i < lines.Count; ++i)
            {
                if (!inPlugins[i]) continue;
                var m = Regex.Match(lines[i], @"^\s*Plugin[1-5]\s*=\s*(.*)$", RegexOptions.IgnoreCase);
                if (!m.Success) continue;
                string value = m.Groups[1].Value.Trim();
                if (value.IndexOf("AnyLink360", StringComparison.OrdinalIgnoreCase) >= 0)
                    remove[i] = true;
            }
            for (int i = lines.Count - 1; i >= 0; --i)
            {
                if (remove[i]) lines.RemoveAt(i);
            }

            int header = -1;
            for (int i = 0; i < lines.Count; ++i)
            {
                if (Regex.IsMatch(lines[i], @"^\s*\[\s*Plugins\s*\]\s*$", RegexOptions.IgnoreCase))
                {
                    header = i;
                    break;
                }
            }
            if (header < 0)
            {
                lines.Insert(0, "[Plugins]");
                header = 0;
            }

            int targetIndex = -1;
            bool targetEmpty = true;
            for (int i = header + 1; i < lines.Count; ++i)
            {
                if (Regex.IsMatch(lines[i], @"^\s*\[.+\]\s*$"))
                    break;
                var m = Regex.Match(lines[i], @"^\s*Plugin([1-5])\s*=\s*(.*)$", RegexOptions.IgnoreCase);
                if (!m.Success) continue;
                if (int.Parse(m.Groups[1].Value) != targetSlot) continue;
                targetIndex = i;
                string value = m.Groups[2].Value.Trim();
                int comment = value.IndexOfAny(new[] { ';', '#' });
                if (comment >= 0) value = value.Substring(0, comment).Trim();
                targetEmpty = value.Length == 0;
                break;
            }

            if (targetIndex >= 0 && !targetEmpty)
                throw new InvalidOperationException(X("pp_full"));

            string newLine = "Plugin" + targetSlot + " = " + TargetDriveAlias() + "\\PeerPressure\\AnyLink360.xex";
            if (targetIndex >= 0)
            {
                lines[targetIndex] = newLine;
            }
            else
            {
                int sectionEnd = lines.Count;
                for (int i = header + 1; i < lines.Count; ++i)
                {
                    if (Regex.IsMatch(lines[i], @"^\s*\[.+\]\s*$"))
                    {
                        sectionEnd = i;
                        break;
                    }
                }
                int insertAt = header + 1;
                for (int i = header + 1; i < sectionEnd; ++i)
                {
                    if (Regex.IsMatch(lines[i], @"^\s*Plugin[1-5]\s*=", RegexOptions.IgnoreCase))
                        insertAt = i + 1;
                }
                lines.Insert(insertAt, newLine);
            }

            string eol = Eol(raw);
            string newRaw = string.Join(eol, lines.ToArray());
            if (!newRaw.EndsWith(eol, StringComparison.Ordinal)) newRaw += eol;
            return newRaw;
        }

        private bool PreparePeerPressureInstall()
        {
            ppIniTargets.Clear();

            bool pploaderFound;
            bool xbdmFound;
            if (useFtp)
            {
                pploaderFound = false;
                string targetIni = ftpRootPath.TrimEnd('/') + "/pploader.ini";
                try
                {
                    pploaderFound = FtpFileExists(ftpRootPath.TrimEnd('/') + "/PeerPressure/pploader.xex", 5000) ||
                                    FtpFileExists("/Hdd1/PeerPressure/pploader.xex", 5000);
                }
                catch { }
                if (!pploaderFound)
                {
                    Say(X("pp_missing"), MessageBoxButtons.OK);
                    return false;
                }

                bool usbIni = false, targetIniExists = false;
                xbdmFound = false;
                try
                {
                    usbIni = FtpFileExists("/Usb0/pploader.ini", 4000) &&
                             !string.Equals(targetIni, "/Usb0/pploader.ini", StringComparison.OrdinalIgnoreCase);
                    targetIniExists = FtpFileExists(targetIni, 4000);
                    xbdmFound = FtpFileExists(ftpRootPath.TrimEnd('/') + "/PeerPressure/xbdm.xex", 4000) ||
                                FtpFileExists("/Hdd1/PeerPressure/xbdm.xex", 4000);
                }
                catch { }

                if (usbIni)
                {
                    if (!AddFtpPploaderTarget("/Usb0/pploader.ini", true, "")) return false;
                }
                if (targetIniExists)
                {
                    if (!AddFtpPploaderTarget(targetIni, true, "")) return false;
                }
                else
                {
                    if (!AddFtpPploaderTarget(targetIni, false,
                                              PploaderDefaultIni(xbdmFound))) return false;
                }
            }
            else
            {
                pploaderFound = File.Exists(Path.Combine(driveRoot, "PeerPressure", "pploader.xex"));
                if (!pploaderFound)
                {
                    Say(X("pp_missing"), MessageBoxButtons.OK);
                    return false;
                }
                xbdmFound = File.Exists(Path.Combine(driveRoot, "PeerPressure", "xbdm.xex"));
                string newHddRaw = PploaderDefaultIni(xbdmFound);
                string selectedIni = Path.Combine(driveRoot, "pploader.ini");
                if (File.Exists(selectedIni))
                {
                    if (!AddDrivePploaderTarget(selectedIni, true, "")) return false;
                }
                else
                {
                    if (!AddDrivePploaderTarget(selectedIni, false, newHddRaw)) return false;
                }

                // pploader prefiere Usb:\pploader.ini. En modo disco el usuario
                // puede tener el HDD y el USB conectados al PC; actualizamos
                // tambien cualquier pploader.ini de otras unidades montadas.
                try
                {
                    string selectedRoot = Path.GetPathRoot(Path.GetFullPath(selectedIni));
                    string systemRoot = Path.GetPathRoot(Environment.SystemDirectory);
                    foreach (var d in DriveInfo.GetDrives())
                    {
                        if (!d.IsReady) continue;
                        if (d.DriveType == DriveType.CDRom || d.DriveType == DriveType.Network) continue;
                        string root = Path.GetPathRoot(d.RootDirectory.FullName);
                        if (string.Equals(root, selectedRoot, StringComparison.OrdinalIgnoreCase)) continue;
                        if (string.Equals(root, systemRoot, StringComparison.OrdinalIgnoreCase)) continue;
                        string extraIni = Path.Combine(d.Name, "pploader.ini");
                        if (!File.Exists(extraIni)) continue;
                        if (!AddDrivePploaderTarget(extraIni, true, "")) return false;
                    }
                }
                catch { }
            }

            if (ppIniTargets.Count == 0)
            {
                Say(X("pp_missing"), MessageBoxButtons.OK);
                return false;
            }

            foreach (var target in ppIniTargets)
            {
                int slot;
                if (!TryFindPploaderSlot(target.Raw, out slot))
                {
                    Say(X("pp_full") + "\n\n" + target.Path, MessageBoxButtons.OK);
                    return false;
                }
                target.Slot = slot;
                if (AlreadyThere(target.Raw, slot, TargetDriveAlias() + "\\PeerPressure\\AnyLink360.xex"))
                {
                    target.UpdatedRaw = target.Raw;      // no hace falta reescribirlo
                    continue;
                }
                try
                {
                    target.UpdatedRaw = BuildPploaderIniContent(target.Raw, slot);
                }
                catch (Exception ex)
                {
                    Say(ex.Message + "\n\n" + target.Path, MessageBoxButtons.OK);
                    return false;
                }
                if (target.Encoding.GetByteCount(target.UpdatedRaw) >= 16384)
                {
                    Say(X("pp_too_big", target.Path), MessageBoxButtons.OK);
                    return false;
                }
            }
            return true;
        }

        private void InstallXboxWirelessFirmware()
        {
            var specs = new[]
            {
                Tuple.Create(
                    "xone_dongle_02fe.bin",
                    "FW_ACC_00U.bin",
                    "48084D9FA53B9BB04358F3BB127B7495DC8F7BB0B3CA1437BD24EF2B6EABDF66",
                    "https://catalog.s.download.windowsupdate.com/c/msdownload/update/driver/drvs/2017/07/1cd6a87c-623f-4407-a52d-c31be49e925c_e19f60808bdcbfbd3c3df6be3e71ffc52e43261e.cab"
                ),
                Tuple.Create(
                    "xone_dongle_02e6.bin",
                    "FW_ACC_00U.bin",
                    "080CE4091E53A4EF3E5FE29939F51FD91F46D6A88BE6D67EB6E99A5723B3A223",
                    "https://catalog.s.download.windowsupdate.com/d/msdownload/update/driver/drvs/2017/03/2ea9591b-f751-442c-80ce-8f4692cdc67b_6b555a3a288153cf04aec6e03cba360afe2fce34.cab"
                )
            };

            string tmp = Path.Combine(Path.GetTempPath(), "AnyLink360_XAdapter_" + Guid.NewGuid().ToString("N"));
            Directory.CreateDirectory(tmp);
            try
            {
                using (var http = new HttpClient { Timeout = TimeSpan.FromSeconds(30) })
                {
                    foreach (var spec in specs)
                    {
                        string outName = spec.Item1;
                        string cabEntry = spec.Item2;
                        string expectedHash = spec.Item3;
                        string url = spec.Item4;
                        try
                        {
                            Log(X("xw_dl", outName));
                            string cabPath = Path.Combine(tmp, outName + ".cab");
                            string extractDir = Path.Combine(tmp, outName + "_dir");
                            Directory.CreateDirectory(extractDir);

                            byte[] cabBytes = http.GetByteArrayAsync(url).GetAwaiter().GetResult();
                            File.WriteAllBytes(cabPath, cabBytes);

                            string extractedPath = Path.Combine(extractDir, cabEntry);
                            string sys32 = Environment.GetFolderPath(Environment.SpecialFolder.System);
                            string tarExe = Path.Combine(sys32, "tar.exe");
                            bool extracted = false;

                            if (File.Exists(tarExe))
                            {
                                var psiTar = new ProcessStartInfo
                                {
                                    FileName = tarExe,
                                    Arguments = "-xf \"" + cabPath + "\" -C \"" + extractDir + "\" " + cabEntry,
                                    CreateNoWindow = true,
                                    UseShellExecute = false
                                };
                                using (var proc = Process.Start(psiTar))
                                {
                                    proc.WaitForExit();
                                    extracted = (proc.ExitCode == 0 && File.Exists(extractedPath));
                                }
                            }

                            if (!extracted)
                            {
                                string expandExe = Path.Combine(sys32, "expand.exe");
                                var psiExp = new ProcessStartInfo
                                {
                                    FileName = expandExe,
                                    Arguments = "\"" + cabPath + "\" -F:" + cabEntry + " \"" + extractDir + "\"",
                                    CreateNoWindow = true,
                                    UseShellExecute = false
                                };
                                using (var proc = Process.Start(psiExp))
                                {
                                    proc.WaitForExit();
                                    extracted = (proc.ExitCode == 0 && File.Exists(extractedPath));
                                }
                            }

                            if (!extracted)
                                throw new Exception(X("extract_bad", cabEntry));

                            string gotHash;
                            using (var sha = SHA256.Create())
                            using (var fs = File.OpenRead(extractedPath))
                            {
                                gotHash = BitConverter.ToString(sha.ComputeHash(fs)).Replace("-", "");
                            }
                            if (!string.Equals(gotHash, expectedHash, StringComparison.OrdinalIgnoreCase))
                                throw new Exception(X("sha_bad", gotHash));

                            if (!engine.ReplaceFile(SetRecord.Apps + "\\firmware\\" + outName, File.ReadAllBytes(extractedPath)))
                                throw new IOException(outName);
                            Log(X("xw_ok", outName));
                        }
                        catch (Exception ex)
                        {
                            Log(X("xw_fail", outName, ex.Message));
                        }
                    }
                }
            }
            finally
            {
                try { if (Directory.Exists(tmp)) Directory.Delete(tmp, true); } catch { }
            }
        }

        private string ResolvePluginRelativePath()
        {
            // 1. Misma ruta/ubicacion registrada en launch.ini (update-in-place).
            if (!string.IsNullOrEmpty(launchRaw))
            {
                foreach (var rawLine in launchRaw.Split('\n'))
                {
                    var m = Regex.Match(rawLine.TrimEnd('\r'), @"^\s*plugin\s*[1-5]\s*=\s*(.*)$", RegexOptions.IgnoreCase);
                    if (!m.Success) continue;
                    string val = m.Groups[1].Value;
                    int comment = val.IndexOfAny(new[] { ';', '#' });
                    if (comment >= 0) val = val.Substring(0, comment);
                    val = val.Trim().Trim('"');
                    if (val.IndexOf("AnyLink360", StringComparison.OrdinalIgnoreCase) < 0) continue;
                    val = val.Replace('/', '\\').Trim();
                    int colon = val.IndexOf(':');
                    if (colon >= 0) val = val.Substring(colon + 1);
                    val = val.TrimStart('\\');
                    if (val.Length == 0 || val.Contains("..")) continue;
                    if (!val.EndsWith(".xex", StringComparison.OrdinalIgnoreCase)) continue;
                    return val.Replace('\\', '/');
                }
            }
            // 2. Archivo existente en el destino.
            foreach (var cand in new[] { "Plugins/AnyLink360.xex", "AnyLink360.xex", "Apps/AnyLink 360/AnyLink360.xex" })
            {
                if (fs.Exists("\\" + cand.Replace('/', '\\'))) return cand;
            }
            return "AnyLink360.xex";
        }

        private HashSet<string> LoadDongleProtectedFirmwareNames()
        {
            var prot = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            prot.Add("xone_dongle_02fe.bin");
            prot.Add("xone_dongle_02e6.bin");
            var texts = new List<string>();
            string[] rels = { "Apps/AnyLink 360/dongle.ini", "Apps/AnyLink 360/firmware/dongle.ini" };
            foreach (var rel in rels)
            {
                try
                {
                    if (useFtp)
                    {
                        string p = ftpRootPath.TrimEnd('/') + "/" + rel;
                        if (FtpFileExists(p, 3000)) texts.Add(DecodeTextSmart(FtpDownload(p, 6000)));
                    }
                    else
                    {
                        string p = Path.Combine(driveRoot, rel.Replace('/', '\\'));
                        if (File.Exists(p)) texts.Add(DecodeTextSmart(File.ReadAllBytes(p)));
                    }
                }
                catch { }
            }
            foreach (var text in texts)
            {
                foreach (var rawLine in text.Replace("\r\n", "\n").Replace('\r', '\n').Split('\n'))
                {
                    string line = rawLine.Trim();
                    if (line.Length == 0 || line[0] == '#' || line[0] == ';' || line[0] == '[') continue;
                    int hash = line.IndexOf('#'), semi = line.IndexOf(';');
                    int cut = -1;
                    if (hash >= 0) cut = hash;
                    if (semi >= 0 && (cut < 0 || semi < cut)) cut = semi;
                    if (cut >= 0) line = line.Substring(0, cut).Trim();
                    int eq = line.IndexOf('=');
                    if (eq <= 0) continue;
                    string key = line.Substring(0, eq).Trim();
                    string val = line.Substring(eq + 1).Trim();
                    if (!key.Equals("firmware", StringComparison.OrdinalIgnoreCase) &&
                        !key.Equals("config", StringComparison.OrdinalIgnoreCase)) continue;
                    if (val.Length >= 2 && ((val[0] == '"' && val[val.Length - 1] == '"') ||
                                            (val[0] == '\'' && val[val.Length - 1] == '\'')))
                        val = val.Substring(1, val.Length - 2);
                    val = val.Replace('/', '\\');
                    int slash = val.LastIndexOf('\\');
                    if (slash >= 0) val = val.Substring(slash + 1);
                    val = val.Trim();
                    if (val.Length > 0) prot.Add(val);
                }
            }
            return prot;
        }

        private FtpWebRequest MakeFtp(string path, string method, bool passive, int timeoutMs = 15000)
        {
#pragma warning disable SYSLIB0014
            string normPath = (path ?? "/").Replace('\\', '/');
            if (!normPath.StartsWith("/")) normPath = "/" + normPath;
            var req = (FtpWebRequest)WebRequest.Create("ftp://" + ftpHost + normPath);
#pragma warning restore SYSLIB0014
            req.Credentials = new NetworkCredential(ftpUser, ftpPass);
            req.Method = method;
            req.UseBinary = true;
            req.UsePassive = passive;
            req.KeepAlive = false;
            req.Proxy = null;
            req.Timeout = timeoutMs;
            req.ReadWriteTimeout = timeoutMs;
            return req;
        }

        private static bool IsPermanentFtpError(WebException wex)
        {
            var resp = wex.Response as FtpWebResponse;
            if (resp == null) return false;
            return resp.StatusCode == FtpStatusCode.NotLoggedIn ||
                   resp.StatusCode == FtpStatusCode.ActionNotTakenFileUnavailable;
        }

        private T FtpWithPassiveFallback<T>(Func<bool, T> op)
        {
            try
            {
                return op(ftpUsePassive);
            }
            catch (WebException wex) when (!IsPermanentFtpError(wex))
            {
                bool alt = !ftpUsePassive;
                T res = op(alt);
                ftpUsePassive = alt;
                return res;
            }
        }

        private void FtpUpload(string path, byte[] data)
        {
            FtpWithPassiveFallback(passive =>
            {
                var req = MakeFtp(path, WebRequestMethods.Ftp.UploadFile, passive);
                req.ContentLength = data.Length;
                using (var s = req.GetRequestStream()) s.Write(data, 0, data.Length);
                using (var r = (FtpWebResponse)req.GetResponse()) { }
                return true;
            });
        }

        private byte[] FtpDownload(string path, int timeoutMs = 15000)
        {
            return FtpWithPassiveFallback(passive =>
            {
                var req = MakeFtp(path, WebRequestMethods.Ftp.DownloadFile, passive, timeoutMs);
                using (var resp = (FtpWebResponse)req.GetResponse())
                using (var ms = new MemoryStream())
                {
                    resp.GetResponseStream().CopyTo(ms);
                    return ms.ToArray();
                }
            });
        }

        private void FtpTestConnection(int timeoutMs = 6000)
        {
            var req = MakeFtp("/", WebRequestMethods.Ftp.PrintWorkingDirectory, ftpUsePassive, timeoutMs);
            using (var resp = (FtpWebResponse)req.GetResponse()) { }
        }

        private bool FtpFileExists(string path, int timeoutMs = 4000)
        {
            try
            {
                var req = MakeFtp(path, WebRequestMethods.Ftp.GetFileSize, ftpUsePassive, timeoutMs);
                using (var resp = (FtpWebResponse)req.GetResponse()) { return true; }
            }
            catch { return false; }
        }

        private static string ParseFtpListName(string line)
        {
            if (string.IsNullOrWhiteSpace(line)) return "";
            string s = line.Trim();
            if (Regex.IsMatch(s, @"^total\s+\d+$", RegexOptions.IgnoreCase)) return "";
            var unixMatch = Regex.Match(s, @"^[drwx\-lbcps]{10}\s+\d+\s+\S+\s+\S+\s+\d+\s+[A-Za-z]{3}\s+\d{1,2}\s+(?:\d{4}|\d{1,2}:\d{2})\s+(.+)$");
            if (unixMatch.Success)
            {
                s = unixMatch.Groups[1].Value.Trim();
            }
            else
            {
                var dosMatch = Regex.Match(s, @"^\d{2}-\d{2}-\d{2,4}\s+\d{2}:\d{2}(?:AM|PM)?\s+(?:<DIR>|\d+)\s+(.+)$", RegexOptions.IgnoreCase);
                if (dosMatch.Success) s = dosMatch.Groups[1].Value.Trim();
            }
            s = s.TrimEnd('/').Replace('\\', '/');
            int slash = s.LastIndexOf('/');
            if (slash >= 0) s = s.Substring(slash + 1);
            if (s.Length == 0 || s == "." || s == "..") return "";
            return s;
        }

        private List<string> FtpListNamesStrict(string dirPath, int timeoutMs = 8000)
        {
            return FtpWithPassiveFallback(passive =>
            {
                var names = new List<string>();
                var req = MakeFtp(dirPath, WebRequestMethods.Ftp.ListDirectory, passive, timeoutMs);
                using (var resp = (FtpWebResponse)req.GetResponse())
                using (var sr = new StreamReader(resp.GetResponseStream()))
                {
                    string line;
                    while ((line = sr.ReadLine()) != null)
                    {
                        string clean = ParseFtpListName(line);
                        if (clean.Length == 0) continue;
                        names.Add(clean);
                    }
                }
                return names;
            });
        }

        private List<string> FtpListNames(string dirPath, int timeoutMs = 8000)
        {
            try
            {
                return FtpListNamesStrict(dirPath, timeoutMs);
            }
            catch
            {
                return new List<string>();
            }
        }

        private void FtpCommand(string path, string method)
        {
            FtpWithPassiveFallback(passive =>
            {
                var req = MakeFtp(path, method, passive);
                using (var r = (FtpWebResponse)req.GetResponse()) { }
                return true;
            });
        }

        private void FtpDeleteFile(string path)
        {
            try
            {
                FtpWithPassiveFallback(passive =>
                {
                    var req = MakeFtp(path, WebRequestMethods.Ftp.DeleteFile, passive);
                    using (var r = (FtpWebResponse)req.GetResponse()) { }
                    return true;
                });
            }
            catch { }
        }

        private bool FtpDeleteFileChecked(string path)
        {
            try
            {
                FtpWithPassiveFallback(passive =>
                {
                    var req = MakeFtp(path, WebRequestMethods.Ftp.DeleteFile, passive, 6000);
                    using (var r = (FtpWebResponse)req.GetResponse()) { }
                    return true;
                });
                return true;
            }
            catch { return false; }
        }

        private bool FtpRemoveDirectoryChecked(string path)
        {
            try
            {
                FtpWithPassiveFallback(passive =>
                {
                    var req = MakeFtp(path, WebRequestMethods.Ftp.RemoveDirectory, passive, 6000);
                    using (var r = (FtpWebResponse)req.GetResponse()) { }
                    return true;
                });
                return true;
            }
            catch { return false; }
        }

        private static bool IsSafeUninstallDirPath(string p)
        {
            if (string.IsNullOrWhiteSpace(p)) return false;
            string n = p.Replace('\\', '/');
            if (n.Contains("..")) return false;
            return n.IndexOf("/Apps/AnyLink 360", StringComparison.OrdinalIgnoreCase) >= 0 ||
                   n.IndexOf("/AnyLink/update", StringComparison.OrdinalIgnoreCase) >= 0 ||
                   n.IndexOf("/AnyLink/backup", StringComparison.OrdinalIgnoreCase) >= 0 ||
                   n.IndexOf("/Apps/BT360", StringComparison.OrdinalIgnoreCase) >= 0;
        }

        private int FtpDeleteDirectoryRecursive(string ftpDir, int depth)
        {
            if (depth > 5 || !IsSafeUninstallDirPath(ftpDir)) return 0;
            string cleanDir = ftpDir.TrimEnd('/');
            int removed = 0;
            List<string> entries;
            try
            {
                entries = FtpListNamesStrict(cleanDir + "/", 6000);
            }
            catch
            {
                return 0;
            }
            foreach (var name in entries)
            {
                if (string.IsNullOrWhiteSpace(name) || name == "." || name == "..") continue;
                string child = cleanDir + "/" + name;
                if (FtpDeleteFileChecked(child))
                {
                    removed++;
                }
                else
                {
                    removed += FtpDeleteDirectoryRecursive(child, depth + 1);
                }
            }
            if (FtpRemoveDirectoryChecked(cleanDir))
                removed++;
            return removed;
        }

        private static bool DeleteLocalDirectoryForce(string path)
        {
            if (!Directory.Exists(path)) return false;
            try
            {
                foreach (var f in Directory.GetFiles(path, "*", SearchOption.AllDirectories))
                {
                    try { File.SetAttributes(f, FileAttributes.Normal); } catch { }
                }
                Directory.Delete(path, true);
                return true;
            }
            catch
            {
                return false;
            }
        }

        private static string StripAnyLinkFromIniText(string raw, bool isPploader, out int removedLines)
        {
            removedLines = 0;
            if (string.IsNullOrEmpty(raw)) return raw;
            bool useCrlf = raw.Contains("\r\n");
            string nl = useCrlf ? "\r\n" : "\n";
            var lines = raw.Replace("\r\n", "\n").Replace('\r', '\n').Split('\n');
            var outLines = new List<string>(lines.Length);
            foreach (var line in lines)
            {
                string trimmed = line.Trim();
                if (trimmed.Length > 0 && trimmed[0] != ';' && trimmed[0] != '#')
                {
                    var m = Regex.Match(trimmed, @"^(plugin\s*[1-5])\s*=\s*(.*)$", RegexOptions.IgnoreCase);
                    if (m.Success)
                    {
                        string val = m.Groups[2].Value;
                        int cmt = val.IndexOfAny(new[] { ';', '#' });
                        if (cmt >= 0) val = val.Substring(0, cmt);
                        if (val.IndexOf("AnyLink360", StringComparison.OrdinalIgnoreCase) >= 0)
                        {
                            removedLines++;
                            if (isPploader)
                            {
                                // En pploader.ini se omite la linea del plugin AnyLink.
                                continue;
                            }
                            outLines.Add(m.Groups[1].Value.Trim() + " = ");
                            continue;
                        }
                    }
                }
                outLines.Add(line);
            }
            return string.Join(nl, outLines);
        }

        private void RunUninstall()
        {
            isInstalling = true;
            btnBack.Enabled = false;
            btnNext.Enabled = false;
            btnCancel.Enabled = false;
            progress.Value = 0;
            if (txtLog != null) txtLog.Clear();

            int totalRemoved = 0;
            try
            {
                Log(X("un_start"));
                SetProgress(8);

                var ftpRoots = new List<string>();
                if (useFtp)
                {
                    Action<string> addRoot = (r) =>
                    {
                        if (string.IsNullOrWhiteSpace(r)) return;
                        string norm = "/" + r.Trim().Trim('/', '\\');
                        if (norm == "/" ||
                            norm.Equals("/Flash", StringComparison.OrdinalIgnoreCase) ||
                            norm.Equals("/Game", StringComparison.OrdinalIgnoreCase) ||
                            norm.Equals("/DVD", StringComparison.OrdinalIgnoreCase) ||
                            norm.Equals("/System", StringComparison.OrdinalIgnoreCase) ||
                            norm.Equals("/SysExt", StringComparison.OrdinalIgnoreCase) ||
                            norm.Equals("/HddX", StringComparison.OrdinalIgnoreCase)) return;
                        if (!ftpRoots.Any(x => string.Equals(x, norm, StringComparison.OrdinalIgnoreCase)))
                            ftpRoots.Add(norm);
                    };
                    foreach (var d in ftpDiscoveredRoots) addRoot(d);
                    foreach (var fb in new[] { "/Hdd1", "/Usb0", "/Usb1", "/Usb2", "/Usb3", "/IntMu", "/OnBoardMU" }) addRoot(fb);
                }

                // Las unidades con Aurora, y el registro de lo que puso AnyLink: el paso 3 lo borra.
                var auroraDrives = useFtp
                    ? ftpRoots.Select(r => new KeyValuePair<string, SetFs>(r, new FtpFs(ftpHost, ftpUser, ftpPass, r))).ToList()
                    : new List<KeyValuePair<string, SetFs>> { new KeyValuePair<string, SetFs>(driveRoot.TrimEnd('\\', '/'), new DiskFs(driveRoot)) };
                var ownShots = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
                foreach (var d in auroraDrives) AuroraCleanup.AddOwnShots(d.Value, ownShots);

                // 1. Limpiar entradas AnyLink360 de launch.ini y pploader.ini (conservando Default = y otros plugins).
                SetProgress(18);
                if (useFtp)
                {
                    foreach (var root in ftpRoots)
                    {
                        foreach (var iniPair in new[] {
                            Tuple.Create(root + "/launch.ini", false),
                            Tuple.Create(root + "/PeerPressure/pploader.ini", true),
                            Tuple.Create(root + "/pploader.ini", true)
                        })
                        {
                            string iniPath = iniPair.Item1;
                            bool isPp = iniPair.Item2;
                            try
                            {
                                if (!FtpFileExists(iniPath, 2500)) continue;
                                byte[] rawBytes = FtpDownload(iniPath, 6000);
                                string text = DecodeTextSmart(rawBytes);
                                int removed = 0;
                                string cleaned = StripAnyLinkFromIniText(text, isPp, out removed);
                                if (removed > 0)
                                {
                                    var one = new FtpFs(ftpHost, ftpUser, ftpPass, root);
                                    if (!one.Probe()) throw new IOException(iniPath);
                                    string rel = iniPath.Substring(root.Length).Replace('/', '\\');
                                    one.Write(rel + ".bak", rawBytes);
                                    if (!new SetEngine(one).ReplaceFile(rel, EncodeIni(cleaned, IniEncoding(rawBytes, !isPp)))) throw new IOException(iniPath);
                                    totalRemoved += removed;
                                    Log(X("un_ini", removed, iniPath));
                                }
                            }
                            catch { }
                        }
                    }
                }
                else
                {
                    foreach (var iniPair in new[] {
                        Tuple.Create(Path.Combine(driveRoot, "launch.ini"), false),
                        Tuple.Create(Path.Combine(driveRoot, "PeerPressure", "pploader.ini"), true),
                        Tuple.Create(Path.Combine(driveRoot, "pploader.ini"), true)
                    })
                    {
                        string iniPath = iniPair.Item1;
                        bool isPp = iniPair.Item2;
                        if (!File.Exists(iniPath)) continue;
                        try
                        {
                            byte[] rawBytes = File.ReadAllBytes(iniPath);
                            string text = DecodeTextSmart(rawBytes);
                            int removed = 0;
                            string cleaned = StripAnyLinkFromIniText(text, isPp, out removed);
                            if (removed > 0)
                            {
                                var one = new DiskFs(driveRoot);
                                string rel = "\\" + Path.GetRelativePath(driveRoot, iniPath);
                                one.Write(rel + ".bak", rawBytes);
                                if (!new SetEngine(one).ReplaceFile(rel, EncodeIni(cleaned, IniEncoding(rawBytes, !isPp)))) throw new IOException(iniPath);
                                totalRemoved += removed;
                                Log(X("un_ini", removed, iniPath));
                            }
                        }
                        catch { }
                    }
                }

                // 2. Eliminar todos los binarios, respaldos y logs sueltos de AnyLink.
                SetProgress(42);
                string[] pluginAndRootFiles = {
                    "AnyLink360.xex", "AnyLink360.xex.bak", "AnyLink360.xex.old", "AnyLink360.xex.tmp", "AnyLink360.xex.new",
                    "AnyLink360_RGH.xex", "AnyLink360_RGH_JTAG.xex", "AnyLink360_XeUnshackle.xex", "AnyLink360_PeerPressure.xex",
                    "Plugins/AnyLink360.xex", "Plugins/AnyLink360.xex.bak",
                    "Plugins/AnyLink360_RGH.xex", "Plugins/AnyLink360_RGH_JTAG.xex", "Plugins/AnyLink360_XeUnshackle.xex",
                    "PeerPressure/AnyLink360.xex", "PeerPressure/AnyLink360.xex.bak", "PeerPressure/AnyLink360_PeerPressure.xex",
                    "AnyLink360.log", "AnyLink360.log.old", "manager.log", "manager.log.old", "boot.lock"
                };

                if (useFtp)
                {
                    foreach (var root in ftpRoots)
                    {
                        foreach (var rel in pluginAndRootFiles)
                        {
                            string p = root + "/" + rel;
                            if (FtpDeleteFileChecked(p))
                            {
                                totalRemoved++;
                                Log(X("un_file", p));
                            }
                        }
                    }
                }
                else
                {
                    foreach (var rel in pluginAndRootFiles)
                    {
                        string fp = Path.Combine(driveRoot, rel.Replace('/', '\\'));
                        if (!File.Exists(fp)) continue;
                        try
                        {
                            File.SetAttributes(fp, FileAttributes.Normal);
                            File.Delete(fp);
                            totalRemoved++;
                            Log(X("un_file", fp));
                        }
                        catch { }
                    }
                }

                // 3. Eliminar carpetas completas Apps\AnyLink 360 y Apps\AnyLink 360 Manager (incluye firmware, configs, logs).
                SetProgress(68);
                string[] anylinkFolders = {
                    "Apps/AnyLink 360",
                    "Apps/AnyLink 360 Manager",
                    "AnyLink/update",            // \AnyLink\firmware es del usuario y se queda
                    "AnyLink/backup"
                };
                if (useFtp)
                {
                    foreach (var root in ftpRoots)
                    {
                        foreach (var rel in anylinkFolders)
                        {
                            string dir = root + "/" + rel;
                            int n = FtpDeleteDirectoryRecursive(dir, 0);
                            if (n > 0)
                            {
                                totalRemoved += n;
                                Log(X("un_dir", dir + " (" + n + ")"));
                            }
                        }
                    }
                }
                else
                {
                    foreach (var rel in anylinkFolders)
                    {
                        string dp = Path.Combine(driveRoot, rel.Replace('/', '\\'));
                        if (DeleteLocalDirectoryForce(dp))
                        {
                            totalRemoved++;
                            Log(X("un_dir", dp));
                        }
                    }
                }

                // 4. Las imagenes de AnyLink en Aurora (GameData/FFFF3601_*). Lo del usuario se queda.
                SetProgress(88);
                foreach (var d in auroraDrives)
                    totalRemoved += AuroraCleanup.Run(d.Value, ownShots,
                        t => Log(X("un_dir", d.Key + (useFtp ? t.Replace('\\', '/') : t))));

                SetProgress(100);
                if (totalRemoved > 0)
                    Log(X("un_done", totalRemoved));
                else
                    Log(X("un_none"));
            }
            catch (Exception ex)
            {
                Log(X("error", ex.Message));
            }
            finally
            {
                isInstalling = false;
                btnBack.Enabled = true;
                btnNext.Enabled = true;
                btnCancel.Enabled = true;
                btnNext.Text = X("exit");
                btnNext.BackColor = Green;
                btnNext.ForeColor = Color.Black;
            }
        }

        private void SetProgress(int value)
        {
            if (progress == null) return;
            progress.Value = Math.Max(0, Math.Min(100, value));
            Application.DoEvents();
        }

        private void Log(string text)
        {
            if (txtLog != null)
            {
                if (txtLog.TextLength > 0) txtLog.AppendText("\r\n");
                txtLog.AppendText(text);
            }
            settings.AppendLog(text);
            Application.DoEvents();
        }

        [STAThread]
        public static void Main()
        {
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            Application.Run(new InstallerForm());
        }
    }
}
