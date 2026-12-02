using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Net;
using System.Reflection;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;
using System.Windows.Forms;

namespace BT360Installer
{
    static class Lang
    {
        public static int Current = 0; // 0=EN, 1=ES, 2=PT, 3=FR

        private static readonly Dictionary<string, string[]> S = new Dictionary<string, string[]>
        {
            { "title", new[] {
                "BT360 v1.2.0 — Smart Guided Installer for Xbox 360",
                "BT360 v1.2.0 — Instalador Guiado Inteligente para Xbox 360",
                "BT360 v1.2.0 — Instalador Guiado Inteligente para Xbox 360",
                "BT360 v1.2.0 — Installateur Guide Intelligent pour Xbox 360"
            } },
            { "subtitle", new[] {
                "Auto-detects DashLaunch & Aurora, checks for updates, backs up launch.ini & verifies SHA-256",
                "Autodetecta DashLaunch y Aurora, revisa actualizaciones, respalda launch.ini y verifica SHA-256",
                "Autodetecta DashLaunch e Aurora, verifica atualizacoes, faz backup do launch.ini e valida SHA-256",
                "Detecte DashLaunch et Aurora, verifie les mises a jour, sauvegarde launch.ini et controle SHA-256"
            } },
            { "step1", new[] {
                "1. Choose how to install",
                "1. Elige como instalar",
                "1. Escolha como instalar",
                "1. Choisissez le mode d'installation"
            } },
            { "mode_ftp", new[] {
                "Network / FTP (Automatic — recommended)",
                "Por Red / FTP (Automatico — recomendado)",
                "Por Rede / FTP (Automatico — recomendado)",
                "Reseau / FTP (Automatique — recommande)"
            } },
            { "mode_usb", new[] {
                "USB Flash Drive (Offline)",
                "Por Memoria USB (Sin internet / offline)",
                "Por Pen Drive USB (Offline)",
                "Cle USB (Hors ligne)"
            } },
            { "ip_lbl", new[] { "Xbox 360 IP:", "IP de tu Xbox 360:", "IP do Xbox 360:", "IP de la Xbox 360 :" } },
            { "user_lbl", new[] { "FTP User:", "Usuario FTP:", "Usuario FTP:", "Utilisateur FTP :" } },
            { "pass_lbl", new[] { "FTP Password:", "Contrasena FTP:", "Senha FTP:", "Mot de passe FTP :" } },
            { "app_lbl", new[] { "Manager Path:", "Ruta de la App:", "Pasta do App:", "Chemin App :" } },
            { "detect_btn", new[] { "Detect Xbox", "Detectar Xbox", "Detectar Xbox", "Detecter Xbox" } },
            { "usb_lbl", new[] { "USB Drive:", "Memoria USB:", "Unidade USB:", "Cle USB :" } },
            { "refresh", new[] { "Refresh", "Actualizar", "Atualizar", "Actualiser" } },
            { "install_btn", new[] { "Install / Update BT360 v1.2.0", "Instalar / Actualizar BT360 v1.2.0", "Instalar / Atualizar BT360 v1.2.0", "Installer / Mettre a jour BT360 v1.2.0" } },
            { "reinstall_btn", new[] { "Reinstall / Repair", "Reinstalar / Reparar", "Reinstalar / Reparar", "Reinstaller / Reparer" } },
            { "working", new[] { "Working...", "Procesando...", "Processando...", "En cours..." } },
            { "log_lbl", new[] { "Progress & Verification Log:", "Registro de progreso y verificacion:", "Registro de progresso e verificacao:", "Journal de progression :" } },
            { "no_usb", new[] {
                "No USB drive detected. Plug in a FAT32 USB drive and click Refresh.",
                "No se detecto ninguna memoria USB. Conecta una memoria USB y pulsa Actualizar.",
                "Nenhum pen drive USB detectado. Conecte um USB e clique em Atualizar.",
                "Aucune cle USB detectee. Branchez une cle USB et cliquez sur Actualiser."
            } },
            { "bad_ip", new[] {
                "Please enter your Xbox 360 IP address (for example: 192.168.1.100).",
                "Ingresa la direccion IP de tu Xbox 360 (por ejemplo: 192.168.1.100).",
                "Digite o endereco IP do seu Xbox 360 (por exemplo: 192.168.1.100).",
                "Veuillez entrer l'adresse IP de votre Xbox 360 (ex: 192.168.1.100)."
            } },
            { "up_to_date_title", new[] {
                "BT360 Already Up to Date",
                "BT360 ya esta instalado y actualizado",
                "BT360 ja esta instalado e atualizado",
                "BT360 est deja a jour"
            } },
            { "up_to_date_msg", new[] {
                "BT360 v1.2.0 is already installed and properly configured on your Xbox 360 (plugin, app, and launch.ini verified with no conflicts).\n\nYou do not need to run the installer again. Use 'Reinstall / Repair' only if you want to overwrite everything.",
                "BT360 ya esta instalado y correctamente configurado en tu Xbox 360 (plugin, app y launch.ini verificados sin conflictos).\n\nNo es necesario volver a ejecutar el instalador. Usa 'Reinstalar / Reparar' solo si deseas sobrescribir todo.",
                "O BT360 ja esta instalado e configurado corretamente no seu Xbox 360 (plugin, app e launch.ini verificados sem conflitos).\n\nNao e necessario executar o instalador novamente.",
                "BT360 est deja installe et correctement configure sur votre Xbox 360 (plugin, app et launch.ini verifies sans conflit).\n\nIl n'est pas necessaire de relancer l'installateur."
            } },
            { "update_avail_title", new[] {
                "New BT360 Version Available (v1.2.0)",
                "Nueva version de BT360 disponible (v1.2.0)",
                "Nova versao do BT360 disponivel (v1.2.0)",
                "Nouvelle version BT360 disponible (v1.2.0)"
            } },
            { "update_avail_msg", new[] {
                "An older or mismatched BT360 installation was found on your Xbox 360.\n\nThe installer will update BOTH the plugin (bt360.xex) and the app (bt360_manager.xex) together so they stay in sync. Continue?",
                "Se detecto una version anterior o desincronizada de BT360 en tu Xbox 360.\n\nEl instalador actualizara JUNTOS tanto el plugin (bt360.xex) como la app (bt360_manager.xex) para que funcionen de la mano. Deseas continuar?",
                "Uma versao anterior ou dessincronizada do BT360 foi detectada no Xbox 360.\n\nO instalador atualizara JUNTOS o plugin (bt360.xex) e o app (bt360_manager.xex). Continuar?",
                "Une ancienne version ou une version desynchronisee de BT360 a ete detectee.\n\nL'installateur mettra a jour ENSEMBLE le plugin (bt360.xex) et l'application (bt360_manager.xex). Continuer ?"
            } },
            { "conflict_title", new[] {
                "Conflicting Plugin Found in launch.ini",
                "Plugin en conflicto encontrado en launch.ini",
                "Plugin em conflito encontrado no launch.ini",
                "Plugin en conflit detecte dans launch.ini"
            } },
            { "conflict_body", new[] {
                "The following plugin(s) conflict with BT360:\n\n{0}\nBT360 already includes UsbdSecPatch and hiddriver360 built in. Keeping them active at the same time can cause freezes or broken controllers.\n\nDo you want to disable them automatically now?",
                "Los siguientes plugins chocan con BT360:\n\n{0}\nBT360 ya trae UsbdSecPatch y hiddriver360 integrados. Dejarlos activos al mismo tiempo puede causar congelamientos o fallos en mandos.\n\nQuieres desactivarlos automaticamente ahora con un clic?",
                "Os seguintes plugins conflitam com o BT360:\n\n{0}\nO BT360 ja inclui UsbdSecPatch e hiddriver360 integrados. Mante-los ativos juntos pode causar travamentos ou falhas nos controles.\n\nDeseja desativa-los automaticamente agora?",
                "Les plugins suivants entrent en conflit avec BT360 :\n\n{0}\nBT360 integre deja UsbdSecPatch et hiddriver360. Les laisser actifs ensemble peut provoquer des blocages.\n\nVoulez-vous les desactiver automatiquement maintenant ?"
            } },
            { "slots_full_title", new[] {
                "All 5 Plugin Slots Are Full",
                "Los 5 slots de plugins estan ocupados",
                "Todos os 5 slots de plugins estao cheios",
                "Les 5 emplacements de plugins sont pleins"
            } },
            { "slots_full_body", new[] {
                "Your launch.ini already uses plugin1 to plugin5.\nPick which slot you want to replace with bt360.xex:",
                "Tu launch.ini ya tiene ocupados plugin1 a plugin5.\nElige que slot deseas liberar para instalar bt360.xex:",
                "Seu launch.ini ja usa plugin1 a plugin5.\nEscolha qual slot deseja substituir pelo bt360.xex:",
                "Votre launch.ini utilise deja plugin1 a plugin5.\nChoisissez l'emplacement a remplacer par bt360.xex :"
            } },
            { "done_title", new[] {
                "Installation Complete!",
                "Instalacion completada!",
                "Instalacao concluida!",
                "Installation terminee !"
            } },
            { "done_msg", new[] {
                "BT360 v1.2.0 was installed and verified (SHA-256 OK)!\n\nRestart your Xbox 360 and open BT360 Manager.",
                "BT360 v1.2.0 se instalo y verifico correctamente (SHA-256 OK)!\n\nReinicia tu Xbox 360 y abre BT360 Manager.",
                "BT360 v1.2.0 foi instalado e verificado (SHA-256 OK)!\n\nReinicie seu Xbox 360 e abra o BT360 Manager.",
                "BT360 v1.2.0 a ete installe et verifie (SHA-256 OK) !\n\nRedemarrez votre Xbox 360 et ouvrez BT360 Manager."
            } }
        };

        public static string T(string key)
        {
            string[] arr;
            if (S.TryGetValue(key, out arr) && Current >= 0 && Current < arr.Length)
                return arr[Current];
            return key;
        }
    }

    class SlotPickerDialog : Form
    {
        public int SelectedSlot { get; private set; }
        private readonly ListBox _list;

        public SlotPickerDialog(string[] slots)
        {
            SelectedSlot = -1;
            Text = Lang.T("slots_full_title");
            Size = new Size(460, 290);
            StartPosition = FormStartPosition.CenterParent;
            FormBorderStyle = FormBorderStyle.FixedDialog;
            MaximizeBox = false;
            MinimizeBox = false;
            BackColor = Color.FromArgb(20, 27, 38);
            ForeColor = Color.White;

            var lbl = new Label
            {
                Text = Lang.T("slots_full_body"),
                Location = new Point(16, 14),
                Size = new Size(412, 42),
                Font = new Font("Segoe UI", 9.5f)
            };
            Controls.Add(lbl);

            _list = new ListBox
            {
                Location = new Point(16, 62),
                Size = new Size(412, 130),
                BackColor = Color.FromArgb(14, 19, 28),
                ForeColor = Color.White,
                Font = new Font("Consolas", 9.5f)
            };
            for (int i = 0; i < 5; i++)
                _list.Items.Add(string.Format("plugin{0} = {1}", i + 1, slots[i]));
            _list.SelectedIndex = 4;
            Controls.Add(_list);

            var ok = new Button
            {
                Text = "OK",
                DialogResult = DialogResult.OK,
                Location = new Point(260, 206),
                Size = new Size(80, 32),
                BackColor = Color.FromArgb(116, 201, 20),
                ForeColor = Color.Black,
                FlatStyle = FlatStyle.Flat
            };
            var cancel = new Button
            {
                Text = "Cancel",
                DialogResult = DialogResult.Cancel,
                Location = new Point(348, 206),
                Size = new Size(80, 32),
                BackColor = Color.FromArgb(48, 58, 74),
                ForeColor = Color.White,
                FlatStyle = FlatStyle.Flat
            };
            ok.Click += (s, e) => { SelectedSlot = _list.SelectedIndex; };
            AcceptButton = ok;
            CancelButton = cancel;
            Controls.Add(ok);
            Controls.Add(cancel);
        }
    }

    class MainForm : Form
    {
        private Label _lblTitle, _lblSub, _lblStep1, _lblIp, _lblUser, _lblPass, _lblApp, _lblUsb, _lblLog;
        private ComboBox _cbLang, _cbUsb;
        private RadioButton _rbFtp, _rbUsb;
        private TextBox _txtIp, _txtUser, _txtPass, _txtAppPath, _txtLog;
        private Panel _pnlFtp, _pnlUsb;
        private Button _btnDetect, _btnRefresh, _btnInstall, _btnReinstall;
        private ProgressBar _progress;

        private string _detectedIniPath = "/Hdd1/launch.ini";
        private string _detectedPluginDrive = "Hdd1";

        public MainForm()
        {
            Size = new Size(660, 610);
            StartPosition = FormStartPosition.CenterScreen;
            FormBorderStyle = FormBorderStyle.FixedSingle;
            MaximizeBox = false;
            BackColor = Color.FromArgb(15, 21, 30);
            ForeColor = Color.White;
            Font = new Font("Segoe UI", 9.5f);

            var header = new Panel
            {
                Dock = DockStyle.Top,
                Height = 76,
                BackColor = Color.FromArgb(22, 32, 46)
            };
            var bar = new Panel
            {
                Dock = DockStyle.Bottom,
                Height = 3,
                BackColor = Color.FromArgb(116, 201, 20)
            };
            header.Controls.Add(bar);

            _lblTitle = new Label
            {
                Location = new Point(18, 12),
                Size = new Size(495, 26),
                Font = new Font("Segoe UI", 13.0f, FontStyle.Bold),
                ForeColor = Color.White
            };
            _lblSub = new Label
            {
                Location = new Point(18, 40),
                Size = new Size(610, 28),
                Font = new Font("Segoe UI", 8.5f),
                ForeColor = Color.FromArgb(175, 195, 215)
            };
            _cbLang = new ComboBox
            {
                Location = new Point(530, 14),
                Size = new Size(98, 26),
                DropDownStyle = ComboBoxStyle.DropDownList,
                BackColor = Color.FromArgb(30, 42, 58),
                ForeColor = Color.White
            };
            _cbLang.Items.AddRange(new object[] { "English", "Espanol", "Portugues", "Francais" });
            _cbLang.SelectedIndex = 0;
            _cbLang.SelectedIndexChanged += (s, e) => { Lang.Current = _cbLang.SelectedIndex; ApplyLanguage(); };

            header.Controls.Add(_lblTitle);
            header.Controls.Add(_lblSub);
            header.Controls.Add(_cbLang);
            Controls.Add(header);

            _lblStep1 = new Label
            {
                Location = new Point(20, 90),
                Size = new Size(600, 22),
                Font = new Font("Segoe UI", 10.5f, FontStyle.Bold),
                ForeColor = Color.FromArgb(116, 201, 20)
            };
            Controls.Add(_lblStep1);

            _rbFtp = new RadioButton { Location = new Point(24, 118), Size = new Size(340, 24), Checked = true };
            _rbUsb = new RadioButton { Location = new Point(375, 118), Size = new Size(250, 24) };
            _rbFtp.CheckedChanged += (s, e) => UpdateModePanels();
            _rbUsb.CheckedChanged += (s, e) => UpdateModePanels();
            Controls.Add(_rbFtp);
            Controls.Add(_rbUsb);

            // FTP Panel
            _pnlFtp = new Panel
            {
                Location = new Point(20, 148),
                Size = new Size(604, 128),
                BackColor = Color.FromArgb(22, 30, 42)
            };
            _lblIp = new Label { Location = new Point(14, 14), Size = new Size(130, 22) };
            _txtIp = new TextBox
            {
                Location = new Point(146, 11),
                Size = new Size(155, 24),
                Text = "",
                BackColor = Color.FromArgb(12, 17, 25),
                ForeColor = Color.White
            };
            _btnDetect = new Button
            {
                Location = new Point(312, 10),
                Size = new Size(125, 26),
                BackColor = Color.FromArgb(42, 86, 130),
                ForeColor = Color.White,
                FlatStyle = FlatStyle.Flat
            };
            _btnDetect.Click += (s, e) => RunFtpDetectOnly();

            _lblUser = new Label { Location = new Point(14, 48), Size = new Size(130, 22) };
            _txtUser = new TextBox
            {
                Location = new Point(146, 45),
                Size = new Size(130, 24),
                Text = "xboxftp",
                BackColor = Color.FromArgb(12, 17, 25),
                ForeColor = Color.White
            };
            _lblPass = new Label { Location = new Point(295, 48), Size = new Size(120, 22) };
            _txtPass = new TextBox
            {
                Location = new Point(418, 45),
                Size = new Size(170, 24),
                Text = "xboxftp",
                BackColor = Color.FromArgb(12, 17, 25),
                ForeColor = Color.White
            };

            _lblApp = new Label { Location = new Point(14, 84), Size = new Size(130, 22) };
            _txtAppPath = new TextBox
            {
                Location = new Point(146, 81),
                Size = new Size(442, 24),
                Text = "/Hdd1/Apps/BT360/bt360_manager.xex",
                BackColor = Color.FromArgb(12, 17, 25),
                ForeColor = Color.FromArgb(180, 235, 180)
            };

            _pnlFtp.Controls.AddRange(new Control[] {
                _lblIp, _txtIp, _btnDetect, _lblUser, _txtUser, _lblPass, _txtPass, _lblApp, _txtAppPath
            });
            Controls.Add(_pnlFtp);

            // USB Panel
            _pnlUsb = new Panel
            {
                Location = new Point(20, 148),
                Size = new Size(604, 128),
                BackColor = Color.FromArgb(22, 30, 42),
                Visible = false
            };
            _lblUsb = new Label { Location = new Point(14, 48), Size = new Size(120, 22) };
            _cbUsb = new ComboBox
            {
                Location = new Point(140, 45),
                Size = new Size(320, 26),
                DropDownStyle = ComboBoxStyle.DropDownList,
                BackColor = Color.FromArgb(12, 17, 25),
                ForeColor = Color.White
            };
            _btnRefresh = new Button
            {
                Location = new Point(474, 44),
                Size = new Size(112, 28),
                BackColor = Color.FromArgb(44, 58, 76),
                ForeColor = Color.White,
                FlatStyle = FlatStyle.Flat
            };
            _btnRefresh.Click += (s, e) => RefreshUsbDrives();
            _pnlUsb.Controls.AddRange(new Control[] { _lblUsb, _cbUsb, _btnRefresh });
            Controls.Add(_pnlUsb);

            _btnInstall = new Button
            {
                Location = new Point(20, 290),
                Size = new Size(424, 42),
                Font = new Font("Segoe UI", 10.5f, FontStyle.Bold),
                BackColor = Color.FromArgb(116, 201, 20),
                ForeColor = Color.Black,
                FlatStyle = FlatStyle.Flat
            };
            _btnInstall.Click += (s, e) => StartInstall(false);
            Controls.Add(_btnInstall);

            _btnReinstall = new Button
            {
                Location = new Point(454, 290),
                Size = new Size(170, 42),
                Font = new Font("Segoe UI", 9.5f, FontStyle.Bold),
                BackColor = Color.FromArgb(44, 58, 76),
                ForeColor = Color.White,
                FlatStyle = FlatStyle.Flat
            };
            _btnReinstall.Click += (s, e) => StartInstall(true);
            Controls.Add(_btnReinstall);

            _progress = new ProgressBar
            {
                Location = new Point(20, 342),
                Size = new Size(604, 16),
                Minimum = 0,
                Maximum = 100
            };
            Controls.Add(_progress);

            _lblLog = new Label
            {
                Location = new Point(20, 366),
                Size = new Size(604, 20),
                ForeColor = Color.FromArgb(175, 195, 215)
            };
            Controls.Add(_lblLog);

            _txtLog = new TextBox
            {
                Location = new Point(20, 390),
                Size = new Size(604, 166),
                Multiline = true,
                ReadOnly = true,
                ScrollBars = ScrollBars.Vertical,
                BackColor = Color.FromArgb(10, 14, 20),
                ForeColor = Color.FromArgb(210, 235, 210),
                Font = new Font("Consolas", 8.8f)
            };
            Controls.Add(_txtLog);

            ApplyLanguage();
            RefreshUsbDrives();
        }

        private void ApplyLanguage()
        {
            Text = Lang.T("title");
            _lblTitle.Text = Lang.T("title");
            _lblSub.Text = Lang.T("subtitle");
            _lblStep1.Text = Lang.T("step1");
            _rbFtp.Text = Lang.T("mode_ftp");
            _rbUsb.Text = Lang.T("mode_usb");
            _lblIp.Text = Lang.T("ip_lbl");
            _lblUser.Text = Lang.T("user_lbl");
            _lblPass.Text = Lang.T("pass_lbl");
            _lblApp.Text = Lang.T("app_lbl");
            _btnDetect.Text = Lang.T("detect_btn");
            _lblUsb.Text = Lang.T("usb_lbl");
            _btnRefresh.Text = Lang.T("refresh");
            _btnInstall.Text = Lang.T("install_btn");
            _btnReinstall.Text = Lang.T("reinstall_btn");
            _lblLog.Text = Lang.T("log_lbl");
        }

        private void UpdateModePanels()
        {
            _pnlFtp.Visible = _rbFtp.Checked;
            _pnlUsb.Visible = _rbUsb.Checked;
            if (_rbUsb.Checked) RefreshUsbDrives();
        }

        private void RefreshUsbDrives()
        {
            _cbUsb.Items.Clear();
            foreach (var d in DriveInfo.GetDrives())
            {
                if (d.DriveType == DriveType.Removable && d.IsReady)
                {
                    string lbl = string.IsNullOrEmpty(d.VolumeLabel) ? "USB" : d.VolumeLabel;
                    _cbUsb.Items.Add(string.Format("{0} ({1})", d.RootDirectory.FullName, lbl));
                }
            }
            if (_cbUsb.Items.Count > 0) _cbUsb.SelectedIndex = 0;
        }

        private void Log(string msg)
        {
            if (InvokeRequired) { Invoke(new Action<string>(Log), msg); return; }
            _txtLog.AppendText(msg + Environment.NewLine);
        }

        private void SetProgress(int pct)
        {
            if (InvokeRequired) { Invoke(new Action<int>(SetProgress), pct); return; }
            _progress.Value = Math.Max(0, Math.Min(100, pct));
        }

        private void SetBusy(bool busy)
        {
            if (InvokeRequired) { Invoke(new Action<bool>(SetBusy), busy); return; }
            _btnInstall.Enabled = !busy;
            _btnReinstall.Enabled = !busy;
            _btnDetect.Enabled = !busy;
            _btnInstall.Text = busy ? Lang.T("working") : Lang.T("install_btn");
        }

        private static byte[] LoadPayload(string fileName)
        {
            string side = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, fileName);
            if (File.Exists(side)) return File.ReadAllBytes(side);

            var asm = Assembly.GetExecutingAssembly();
            foreach (var res in asm.GetManifestResourceNames())
            {
                if (res.EndsWith(fileName, StringComparison.OrdinalIgnoreCase))
                {
                    using (var st = asm.GetManifestResourceStream(res))
                    using (var ms = new MemoryStream())
                    {
                        st.CopyTo(ms);
                        return ms.ToArray();
                    }
                }
            }
            throw new FileNotFoundException("Payload not found: " + fileName);
        }

        private static string Sha256Hex(byte[] data)
        {
            using (var sha = SHA256.Create())
            {
                byte[] h = sha.ComputeHash(data);
                var sb = new StringBuilder(64);
                foreach (byte b in h) sb.Append(b.ToString("X2"));
                return sb.ToString();
            }
        }

        private static FtpWebRequest MakeFtp(string ip, string user, string pass, string remotePath, string method)
        {
            var req = (FtpWebRequest)WebRequest.Create("ftp://" + ip + remotePath);
            req.Credentials = new NetworkCredential(user, pass);
            req.Method = method;
            req.UseBinary = true;
            req.UsePassive = true;
            req.KeepAlive = false;
            req.Timeout = 12000;
            return req;
        }

        private static void FtpMkDirSafe(string ip, string user, string pass, string path)
        {
            try
            {
                using (var resp = (FtpWebResponse)MakeFtp(ip, user, pass, path, WebRequestMethods.Ftp.MakeDirectory).GetResponse()) { }
            }
            catch { }
        }

        private static void FtpEnsureParentDirs(string ip, string user, string pass, string fullFilePath)
        {
            string[] parts = fullFilePath.Trim('/').Split('/');
            string cur = "";
            for (int i = 0; i < parts.Length - 1; i++)
            {
                cur += "/" + parts[i];
                if (i >= 1) FtpMkDirSafe(ip, user, pass, cur);
            }
        }

        private static void FtpUpload(string ip, string user, string pass, string path, byte[] data)
        {
            var req = MakeFtp(ip, user, pass, path, WebRequestMethods.Ftp.UploadFile);
            req.ContentLength = data.Length;
            using (var st = req.GetRequestStream()) st.Write(data, 0, data.Length);
            using (var resp = (FtpWebResponse)req.GetResponse()) { }
        }

        private static byte[] FtpDownloadOrNull(string ip, string user, string pass, string path)
        {
            try
            {
                var req = MakeFtp(ip, user, pass, path, WebRequestMethods.Ftp.DownloadFile);
                using (var resp = (FtpWebResponse)req.GetResponse())
                using (var st = resp.GetResponseStream())
                using (var ms = new MemoryStream())
                {
                    st.CopyTo(ms);
                    return ms.ToArray();
                }
            }
            catch
            {
                return null;
            }
        }

        private static bool FtpDirExists(string ip, string user, string pass, string path)
        {
            try
            {
                var req = MakeFtp(ip, user, pass, path.EndsWith("/") ? path : (path + "/"), WebRequestMethods.Ftp.ListDirectory);
                using (var resp = (FtpWebResponse)req.GetResponse()) { return true; }
            }
            catch
            {
                return false;
            }
        }

        private void AutoDetectXboxPaths(string ip, string user, string pass, out string iniPath, out string pluginDrive, out string appPath, out byte[] existingIni)
        {
            // 1. Auto-detect launch.ini location across any Xbox 360 model (Phat / Slim Trinity-Corona / E)
            iniPath = "/Hdd1/launch.ini";
            pluginDrive = "Hdd1";
            existingIni = null;
            string[] iniCandidates = new[] { "/Hdd1/launch.ini", "/Usb0/launch.ini", "/Usb1/launch.ini", "/IntMu/launch.ini" };
            string[] driveNames    = new[] { "Hdd1", "Usb0", "Usb1", "IntMu" };
            for (int i = 0; i < iniCandidates.Length; i++)
            {
                byte[] d = FtpDownloadOrNull(ip, user, pass, iniCandidates[i]);
                if (d != null)
                {
                    iniPath = iniCandidates[i];
                    pluginDrive = driveNames[i];
                    existingIni = d;
                    Log("Auto-detected DashLaunch config: " + iniPath);
                    break;
                }
            }

            // 2. Auto-detect Aurora Content / existing BT360 Manager folder
            string[] existingMgrCandidates = new[] {
                "/Hdd1/content/0000000000000000/BT360 Manager/default.xex",
                "/Hdd1/Content/0000000000000000/BT360 Manager/default.xex",
                "/Hdd1/Apps/BT360/bt360_manager.xex",
                "/Hdd1/Apps/BT360 Manager/default.xex"
            };
            appPath = null;
            foreach (string c in existingMgrCandidates)
            {
                if (FtpDownloadOrNull(ip, user, pass, c) != null)
                {
                    appPath = c;
                    Log("Auto-detected existing BT360 Manager: " + appPath);
                    break;
                }
            }
            if (appPath == null)
            {
                if (FtpDirExists(ip, user, pass, "/Hdd1/Content/0000000000000000") ||
                    FtpDirExists(ip, user, pass, "/Hdd1/content/0000000000000000"))
                {
                    appPath = "/Hdd1/Content/0000000000000000/BT360 Manager/default.xex";
                    Log("Auto-detected Aurora Content folder -> " + appPath);
                }
                else
                {
                    appPath = "/Hdd1/Apps/BT360/bt360_manager.xex";
                    Log("Defaulting BT360 Manager path -> " + appPath);
                }
            }

            string detectedApp = appPath;
            Invoke(new Action(() => { _txtAppPath.Text = detectedApp; }));
        }

        private static bool CheckIniHasBt360AndNoConflicts(string iniText)
        {
            bool hasBt360 = false;
            bool hasConflict = false;
            foreach (string raw in iniText.Replace("\r\n", "\n").Split('\n'))
            {
                string t = raw.Trim();
                if (t.Length == 0 || t.StartsWith(";") || t.StartsWith("#")) continue;
                var m = Regex.Match(t, @"^plugin([1-5])\s*=\s*(.*)$", RegexOptions.IgnoreCase);
                if (m.Success)
                {
                    string v = m.Groups[2].Value.Trim();
                    if (v.IndexOf("bt360.xex", StringComparison.OrdinalIgnoreCase) >= 0) hasBt360 = true;
                    if (v.IndexOf("usbdsecpatch", StringComparison.OrdinalIgnoreCase) >= 0 ||
                        v.IndexOf("hiddriver", StringComparison.OrdinalIgnoreCase) >= 0) hasConflict = true;
                }
            }
            return hasBt360 && !hasConflict;
        }

        private void RunFtpDetectOnly()
        {
            string ip = _txtIp.Text.Trim();
            string user = _txtUser.Text.Trim();
            string pass = _txtPass.Text;
            if (string.IsNullOrEmpty(ip))
            {
                MessageBox.Show(this, Lang.T("bad_ip"), Text, MessageBoxButtons.OK, MessageBoxIcon.Warning);
                return;
            }
            SetBusy(true);
            _txtLog.Clear();
            var th = new Thread(() =>
            {
                try
                {
                    string iniPath, drive, appPath;
                    byte[] iniBytes;
                    AutoDetectXboxPaths(ip, user, pass, out iniPath, out drive, out appPath, out iniBytes);
                    _detectedIniPath = iniPath;
                    _detectedPluginDrive = drive;

                    byte[] btNew = LoadPayload("bt360.xex");
                    byte[] mgrNew = LoadPayload("bt360_manager.xex");
                    byte[] btOld = FtpDownloadOrNull(ip, user, pass, "/" + drive + "/bt360.xex");
                    byte[] mgrOld = FtpDownloadOrNull(ip, user, pass, appPath);

                    bool btSame = (btOld != null && Sha256Hex(btOld) == Sha256Hex(btNew));
                    bool mgrSame = (mgrOld != null && Sha256Hex(mgrOld) == Sha256Hex(mgrNew));
                    bool iniOk = (iniBytes != null && CheckIniHasBt360AndNoConflicts(Encoding.UTF8.GetString(iniBytes)));

                    if (btSame && mgrSame && iniOk)
                    {
                        Log("STATUS: BT360 v1.2.0 is already installed, up to date, and conflict-free!");
                        Invoke(new Action(() =>
                        {
                            MessageBox.Show(this, Lang.T("up_to_date_msg"), Lang.T("up_to_date_title"),
                                MessageBoxButtons.OK, MessageBoxIcon.Information);
                        }));
                    }
                    else if (btOld != null || mgrOld != null)
                    {
                        Log(string.Format("STATUS: Update available (pluginSame={0}, managerSame={1}, iniOk={2}).", btSame, mgrSame, iniOk));
                    }
                    else
                    {
                        Log("STATUS: Ready for fresh BT360 v1.2.0 installation.");
                    }
                }
                catch (Exception ex)
                {
                    Log("ERROR: " + ex.Message);
                }
                finally
                {
                    SetBusy(false);
                }
            });
            th.IsBackground = true;
            th.SetApartmentState(ApartmentState.STA);
            th.Start();
        }

        private string ProcessLaunchIni(string iniText, string pluginPath)
        {
            var lines = new List<string>(iniText.Replace("\r\n", "\n").Split('\n'));
            var slots = new string[5];
            var slotLineIdx = new int[5] { -1, -1, -1, -1, -1 };
            int pluginsSecIdx = -1;

            for (int i = 0; i < lines.Count; i++)
            {
                string t = lines[i].Trim();
                if (t.StartsWith("[") && t.EndsWith("]"))
                {
                    if (t.Equals("[Plugins]", StringComparison.OrdinalIgnoreCase)) pluginsSecIdx = i;
                    continue;
                }
                if (t.Length == 0 || t.StartsWith(";") || t.StartsWith("#")) continue;
                var m = Regex.Match(t, @"^plugin([1-5])\s*=\s*(.*)$", RegexOptions.IgnoreCase);
                if (m.Success)
                {
                    int idx = int.Parse(m.Groups[1].Value) - 1;
                    slots[idx] = m.Groups[2].Value.Trim();
                    slotLineIdx[idx] = i;
                }
            }

            // 1. Exact conflict detection: ONLY UsbdSecPatch and hiddriver / hiddriver360
            var conflicts = new List<int>();
            var conflictDesc = new StringBuilder();
            for (int i = 0; i < 5; i++)
            {
                string v = slots[i] ?? "";
                if (v.IndexOf("usbdsecpatch", StringComparison.OrdinalIgnoreCase) >= 0 ||
                    v.IndexOf("hiddriver", StringComparison.OrdinalIgnoreCase) >= 0)
                {
                    conflicts.Add(i);
                    conflictDesc.AppendFormat("  - plugin{0} = {1}\n", i + 1, v);
                }
            }

            if (conflicts.Count > 0)
            {
                DialogResult dr = DialogResult.No;
                Invoke(new Action(() =>
                {
                    dr = MessageBox.Show(this,
                        string.Format(Lang.T("conflict_body"), conflictDesc.ToString()),
                        Lang.T("conflict_title"),
                        MessageBoxButtons.YesNo,
                        MessageBoxIcon.Warning);
                }));
                if (dr == DialogResult.Yes)
                {
                    foreach (int c in conflicts)
                    {
                        Log(string.Format("Conflict disabled: plugin{0} ({1})", c + 1, slots[c]));
                        slots[c] = "";
                        if (slotLineIdx[c] >= 0) lines[slotLineIdx[c]] = string.Format("plugin{0} = ", c + 1);
                    }
                }
            }

            // 2. Smart slot selection: update existing bt360.xex, else first empty slot, else ask user
            int targetSlot = -1;
            for (int i = 0; i < 5; i++)
            {
                if (!string.IsNullOrEmpty(slots[i]) &&
                    slots[i].IndexOf("bt360.xex", StringComparison.OrdinalIgnoreCase) >= 0)
                {
                    targetSlot = i;
                    break;
                }
            }
            if (targetSlot < 0)
            {
                for (int i = 0; i < 5; i++)
                {
                    if (string.IsNullOrEmpty(slots[i]))
                    {
                        targetSlot = i;
                        break;
                    }
                }
            }
            if (targetSlot < 0)
            {
                int picked = -1;
                Invoke(new Action(() =>
                {
                    using (var dlg = new SlotPickerDialog(slots))
                    {
                        if (dlg.ShowDialog(this) == DialogResult.OK)
                            picked = dlg.SelectedSlot;
                    }
                }));
                if (picked < 0) throw new OperationCanceledException("Cancelled by user.");
                targetSlot = picked;
            }

            string newLine = string.Format("plugin{0} = {1}", targetSlot + 1, pluginPath);
            if (slotLineIdx[targetSlot] >= 0)
            {
                lines[slotLineIdx[targetSlot]] = newLine;
            }
            else if (pluginsSecIdx >= 0)
            {
                lines.Insert(pluginsSecIdx + 1, newLine);
            }
            else
            {
                lines.Add("");
                lines.Add("[Plugins]");
                lines.Add(newLine);
            }

            Log(string.Format("launch.ini updated: {0}", newLine));
            return string.Join("\r\n", lines.ToArray());
        }

        private void StartInstall(bool forceReinstall)
        {
            bool useFtp = _rbFtp.Checked;
            string ip = _txtIp.Text.Trim();
            string user = _txtUser.Text.Trim();
            string pass = _txtPass.Text;
            string userAppPath = _txtAppPath.Text.Trim();
            string usbRoot = null;

            if (useFtp)
            {
                if (string.IsNullOrEmpty(ip))
                {
                    MessageBox.Show(this, Lang.T("bad_ip"), Text, MessageBoxButtons.OK, MessageBoxIcon.Warning);
                    return;
                }
            }
            else
            {
                if (_cbUsb.SelectedItem == null)
                {
                    MessageBox.Show(this, Lang.T("no_usb"), Text, MessageBoxButtons.OK, MessageBoxIcon.Warning);
                    return;
                }
                usbRoot = _cbUsb.SelectedItem.ToString().Split(' ')[0];
            }

            SetBusy(true);
            _txtLog.Clear();
            SetProgress(5);

            var th = new Thread(() =>
            {
                try
                {
                    byte[] btBytes = LoadPayload("bt360.xex");
                    byte[] mgrBytes = LoadPayload("bt360_manager.xex");
                    string btHash = Sha256Hex(btBytes);
                    string mgrHash = Sha256Hex(mgrBytes);
                    Log("bt360.xex SHA-256: " + btHash);
                    Log("bt360_manager.xex SHA-256: " + mgrHash);
                    SetProgress(12);

                    if (useFtp)
                    {
                        Log("Connecting via FTP to " + ip + "...");
                        string iniPath, drive, detectedApp;
                        byte[] existingIni;
                        AutoDetectXboxPaths(ip, user, pass, out iniPath, out drive, out detectedApp, out existingIni);
                        _detectedIniPath = iniPath;
                        _detectedPluginDrive = drive;

                        string targetAppPath = (!string.IsNullOrEmpty(userAppPath) && userAppPath != "/Hdd1/Apps/BT360/bt360_manager.xex")
                            ? userAppPath : detectedApp;
                        string targetPluginPath = "/" + drive + "/bt360.xex";

                        // Smart state check: Already installed & up to date vs Update available
                        if (!forceReinstall)
                        {
                            byte[] oldBt = FtpDownloadOrNull(ip, user, pass, targetPluginPath);
                            byte[] oldMgr = FtpDownloadOrNull(ip, user, pass, targetAppPath);
                            bool btSame = (oldBt != null && Sha256Hex(oldBt) == btHash);
                            bool mgrSame = (oldMgr != null && Sha256Hex(oldMgr) == mgrHash);
                            bool iniOk = (existingIni != null && CheckIniHasBt360AndNoConflicts(Encoding.UTF8.GetString(existingIni)));

                            if (btSame && mgrSame && iniOk)
                            {
                                SetProgress(100);
                                Log("Already up to date (SHA-256 MATCH + launch.ini OK). Nothing to overwrite.");
                                Invoke(new Action(() =>
                                {
                                    MessageBox.Show(this, Lang.T("up_to_date_msg"), Lang.T("up_to_date_title"),
                                        MessageBoxButtons.OK, MessageBoxIcon.Information);
                                }));
                                return;
                            }
                            if (oldBt != null || oldMgr != null)
                            {
                                DialogResult dr = DialogResult.No;
                                Invoke(new Action(() =>
                                {
                                    dr = MessageBox.Show(this, Lang.T("update_avail_msg"), Lang.T("update_avail_title"),
                                        MessageBoxButtons.YesNo, MessageBoxIcon.Question);
                                }));
                                if (dr != DialogResult.Yes) throw new OperationCanceledException();
                            }
                        }

                        FtpEnsureParentDirs(ip, user, pass, targetAppPath);
                        SetProgress(25);

                        Log("Uploading " + targetPluginPath + "...");
                        FtpUpload(ip, user, pass, targetPluginPath, btBytes);
                        SetProgress(45);

                        Log("Uploading " + targetAppPath + "...");
                        FtpUpload(ip, user, pass, targetAppPath, mgrBytes);
                        SetProgress(65);

                        Log("Verifying SHA-256 on Xbox 360...");
                        byte[] verBt = FtpDownloadOrNull(ip, user, pass, targetPluginPath);
                        byte[] verMgr = FtpDownloadOrNull(ip, user, pass, targetAppPath);
                        if (verBt == null || verMgr == null || Sha256Hex(verBt) != btHash || Sha256Hex(verMgr) != mgrHash)
                            throw new Exception("SHA-256 verification failed after FTP upload!");
                        Log("SHA-256 VERIFIED: MATCH=True (bit-for-bit)");
                        SetProgress(80);

                        string iniText = "[Plugins]\r\nplugin1 = \r\n";
                        if (existingIni != null)
                        {
                            iniText = Encoding.UTF8.GetString(existingIni);
                            string bakPath = iniPath + ".bak";
                            Log("Creating backup " + bakPath + "...");
                            FtpUpload(ip, user, pass, bakPath, existingIni);
                        }
                        else
                        {
                            Log("No existing launch.ini found; creating a new one at " + iniPath);
                        }

                        string newIni = ProcessLaunchIni(iniText, drive + @":\bt360.xex");
                        FtpUpload(ip, user, pass, iniPath, Encoding.UTF8.GetBytes(newIni));
                        SetProgress(100);
                    }
                    else
                    {
                        string dstBt = Path.Combine(usbRoot, "bt360.xex");
                        string dstApps = Path.Combine(usbRoot, "Apps", "BT360");
                        string dstMgr = Path.Combine(dstApps, "bt360_manager.xex");
                        string iniPath = Path.Combine(usbRoot, "launch.ini");

                        if (!forceReinstall && File.Exists(dstBt) && File.Exists(dstMgr))
                        {
                            bool btSame = (Sha256Hex(File.ReadAllBytes(dstBt)) == btHash);
                            bool mgrSame = (Sha256Hex(File.ReadAllBytes(dstMgr)) == mgrHash);
                            bool iniOk = (!File.Exists(iniPath) || CheckIniHasBt360AndNoConflicts(File.ReadAllText(iniPath)));
                            if (btSame && mgrSame && iniOk)
                            {
                                SetProgress(100);
                                Log("USB drive already has BT360 v1.2.0 up to date.");
                                Invoke(new Action(() =>
                                {
                                    MessageBox.Show(this, Lang.T("up_to_date_msg"), Lang.T("up_to_date_title"),
                                        MessageBoxButtons.OK, MessageBoxIcon.Information);
                                }));
                                return;
                            }
                        }

                        Directory.CreateDirectory(dstApps);
                        Log("Copying " + dstBt + "...");
                        File.WriteAllBytes(dstBt, btBytes);
                        SetProgress(45);

                        Log("Copying " + dstMgr + "...");
                        File.WriteAllBytes(dstMgr, mgrBytes);
                        SetProgress(70);

                        if (Sha256Hex(File.ReadAllBytes(dstBt)) != btHash || Sha256Hex(File.ReadAllBytes(dstMgr)) != mgrHash)
                            throw new Exception("SHA-256 verification failed on USB drive!");
                        Log("SHA-256 VERIFIED: MATCH=True (bit-for-bit)");
                        SetProgress(85);

                        if (File.Exists(iniPath))
                        {
                            byte[] oldIni = File.ReadAllBytes(iniPath);
                            string bakPath = Path.Combine(usbRoot, "launch.ini.bak");
                            File.WriteAllBytes(bakPath, oldIni);
                            Log("Backup created: " + bakPath);
                            string newIni = ProcessLaunchIni(Encoding.UTF8.GetString(oldIni), @"Usb0:\bt360.xex");
                            File.WriteAllText(iniPath, newIni, Encoding.UTF8);
                        }
                        else
                        {
                            Log("No launch.ini on USB (copy bt360.xex to Hdd1:\\ and add in DashLaunch).");
                        }
                        SetProgress(100);
                    }

                    Log("DONE!");
                    Invoke(new Action(() =>
                    {
                        MessageBox.Show(this, Lang.T("done_msg"), Lang.T("done_title"), MessageBoxButtons.OK, MessageBoxIcon.Information);
                    }));
                }
                catch (OperationCanceledException)
                {
                    Log("Installation cancelled.");
                }
                catch (Exception ex)
                {
                    Log("ERROR: " + ex.Message);
                    Invoke(new Action(() =>
                    {
                        MessageBox.Show(this, ex.Message, "Error", MessageBoxButtons.OK, MessageBoxIcon.Error);
                    }));
                }
                finally
                {
                    SetBusy(false);
                }
            });
            th.IsBackground = true;
            th.SetApartmentState(ApartmentState.STA);
            th.Start();
        }
    }

    static class Program
    {
        [STAThread]
        static void Main()
        {
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            Application.Run(new MainForm());
        }
    }
}
