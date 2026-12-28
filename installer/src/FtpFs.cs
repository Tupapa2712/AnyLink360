// SPDX-License-Identifier: GPL-3.0-or-later
// Archivos de la consola por FTP para SetInstaller.cs. Los servidores de los dashboards son muy
// distintos: al empezar se prueba si dan bien los listados y si saben cambiar nombres.
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Net;
using System.Text.RegularExpressions;

namespace AnyLink360Installer
{
    public sealed class FtpFs : SetFs
    {
        private readonly string host, user, pass, root;      // root: "/Hdd1"
        private bool passive = true;
        private bool listOk = true, renameOk = true;
        private readonly Dictionary<string, HashSet<string>> lists = new Dictionary<string, HashSet<string>>(StringComparer.OrdinalIgnoreCase);

        public bool CanRename { get { return renameOk; } }
        public bool CanList { get { return listOk; } }

        public FtpFs(string host, string user, string pass, string root)
        {
            this.host = host; this.user = user; this.pass = pass; this.root = "/" + root.Trim('/');
        }

        private string At(string path)
        {
            if (string.IsNullOrEmpty(path) || path.Contains("..")) throw new IOException(path);
            int c = path.IndexOf(':');
            return ((c < 0 ? root : "/" + path.Substring(0, c)) + path.Substring(c + 1)).Replace('\\', '/');
        }

        private static bool Refused(WebException e)          // 550: no esta, o no se deja
        {
            var r = e.Response as FtpWebResponse;
            return r != null && (int)r.StatusCode >= 500 && r.StatusCode != FtpStatusCode.NotLoggedIn;
        }

        private T Run<T>(string at, string method, Func<FtpWebRequest, T> op, string renameTo = null)
        {
            for (int t = 0; ; ++t)
            {
#pragma warning disable SYSLIB0014
                var q = (FtpWebRequest)WebRequest.Create("ftp://" + host + Uri.EscapeDataString(at).Replace("%2F", "/"));
#pragma warning restore SYSLIB0014
                q.Credentials = new NetworkCredential(user, pass);
                q.Method = method;
                q.UseBinary = true;
                q.UsePassive = passive;
                q.KeepAlive = false;
                q.Proxy = null;
                q.Timeout = q.ReadWriteTimeout = 20000;
                if (renameTo != null) q.RenameTo = renameTo;
                try { return op(q); }
                catch (WebException e) when (!Refused(e))
                {
                    // Un corte pasajero no es motivo para deshacer una instalacion entera.
                    if (t >= 2) throw new IOException(e.Message, e);
                    if (t == 0) passive = !passive;
                    else { passive = !passive; System.Threading.Thread.Sleep(1500); }
                }
            }
        }
        private static bool Done(FtpWebRequest q) { using (q.GetResponse()) return true; }

        private static void Split(string at, out string dir, out string leaf)
        {
            int s = at.LastIndexOf('/');
            dir = at.Substring(0, s);
            leaf = at.Substring(s + 1);
        }

        internal static string EntryName(string line)
        {
            string s = line.Trim();
            var u = Regex.Match(s, @"^[drwx\-lbcpsStT]{10}\s+\d+\s+\S+\s+\S+\s+\d+\s+[A-Za-z]{3}\s+\d{1,2}\s+(?:\d{4}|\d{1,2}:\d{2})\s+(.+)$");
            var d = Regex.Match(s, @"^\d{2}-\d{2}-\d{2,4}\s+\d{2}:\d{2}(?:AM|PM)?\s+(?:<DIR>|\d+)\s+(.+)$", RegexOptions.IgnoreCase);
            if (u.Success) s = u.Groups[1].Value;
            else if (d.Success) s = d.Groups[1].Value;
            else if (Regex.IsMatch(s, @"^total\s+\d+$", RegexOptions.IgnoreCase)) return "";
            s = s.Replace('\\', '/').TrimEnd('/');
            s = s.Substring(s.LastIndexOf('/') + 1).Trim();
            return s == "." || s == ".." ? "" : s;
        }

        private HashSet<string> List(string dir)
        {
            HashSet<string> l;
            if (lists.TryGetValue(dir, out l)) return l;
            l = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            try
            {
                foreach (string name in Run(dir + "/", WebRequestMethods.Ftp.ListDirectory, q =>
                {
                    using (var r = q.GetResponse())
                    using (var t = new StreamReader(r.GetResponseStream()))
                        return t.ReadToEnd().Split('\n');
                }).Select(EntryName)) if (name != "") l.Add(name);
            }
            catch (WebException) { }                 // la carpeta no esta
            lists[dir] = l;
            return l;
        }

        // Comprueba el servidor con un archivo propio. false: no se puede escribir.
        public bool Probe()
        {
            const string a = SetEngine.DirUpdate + "\\probe.tmp", b = SetEngine.DirUpdate + "\\probe.new";
            MakeDir("\\AnyLink");
            MakeDir(SetEngine.DirUpdate);
            if (!Write(a, new byte[] { 1, 2, 3 })) return false;
            string dir, leaf;
            Split(At(a), out dir, out leaf);
            lists.Clear();
            listOk = List(dir).Contains(leaf);
            lists.Clear();
            Remove(b);
            renameOk = Send(At(a), WebRequestMethods.Ftp.Rename, "probe.new") && Fetch(At(b)) != null && Fetch(At(a)) == null;
            lists.Clear();
            Remove(a);
            Remove(b);
            return true;
        }

        private bool Send(string at, string method, string renameTo = null)
        {
            try { return Run(at, method, Done, renameTo); }
            catch (WebException) { return false; }
            catch (IOException) { return false; }
        }

        private byte[] Fetch(string at)
        {
            try
            {
                return Run(at, WebRequestMethods.Ftp.DownloadFile, q =>
                {
                    using (var r = q.GetResponse())
                    using (var m = new MemoryStream()) { r.GetResponseStream().CopyTo(m); return m.ToArray(); }
                });
            }
            catch (WebException) { return null; }
        }

        public override byte[] Read(string path)
        {
            string at = At(path), dir, leaf;
            Split(at, out dir, out leaf);
            if (listOk && !List(dir).Contains(leaf)) return null;
            byte[] d = Fetch(at);
            if (d == null && listOk) throw new IOException(path);   // esta en la lista y no se deja leer
            return d;
        }

        public override bool Exists(string path)
        {
            string at = At(path), dir, leaf;
            Split(at, out dir, out leaf);
            return listOk ? List(dir).Contains(leaf) : Fetch(at) != null;
        }

        private void Note(string at, bool here)
        {
            string dir, leaf;
            HashSet<string> l;
            Split(at, out dir, out leaf);
            if (!lists.TryGetValue(dir, out l)) return;
            if (here) l.Add(leaf); else l.Remove(leaf);
        }

        public override bool Write(string path, byte[] data)
        {
            string at = At(path);
            try
            {
                Run(at, WebRequestMethods.Ftp.UploadFile, q =>
                {
                    q.ContentLength = data.Length;
                    using (var s = q.GetRequestStream()) s.Write(data, 0, data.Length);
                    return Done(q);
                });
                Note(at, true);
                return true;
            }
            catch (WebException) { lists.Clear(); return false; }
            catch (IOException) { lists.Clear(); return false; }
        }

        public override bool Remove(string path)
        {
            string at = At(path), dir, leaf;
            Split(at, out dir, out leaf);
            if (listOk && !List(dir).Contains(leaf)) return false;
            if (!Send(at, WebRequestMethods.Ftp.DeleteFile)) { lists.Remove(dir); return false; }
            Note(at, false);
            return true;
        }

        public override bool Rename(string from, string to)
        {
            string a = At(from), b = At(to), dir, leaf;
            Split(b, out dir, out leaf);
            if (renameOk)
            {
                if (!Send(a, WebRequestMethods.Ftp.Rename, leaf)) { lists.Remove(dir); return false; }
                Note(a, false);
                Note(b, true);
                return true;
            }
            // Servidor sin RNFR: copiar, comprobar y borrar. La copia de seguridad cubre un corte.
            byte[] d = Read(from);
            if (d == null || !Write(to, d)) return false;
            byte[] back = Read(to);
            return back != null && back.AsSpan().SequenceEqual(d) && Remove(from);
        }

        public override bool MakeDir(string path)
        {
            string at = At(path), dir, leaf;
            Split(at, out dir, out leaf);
            if (dir == "") return true;                      // la unidad
            if (listOk && List(dir).Contains(leaf)) return true;
            bool ok = Send(at, WebRequestMethods.Ftp.MakeDirectory);
            lists.Remove(dir);
            lists.Remove(at);
            return ok || !listOk || List(dir).Contains(leaf);
        }

        public override bool RemoveDir(string path)
        {
            string at = At(path), dir, leaf;
            Split(at, out dir, out leaf);
            bool ok = Send(at, WebRequestMethods.Ftp.RemoveDirectory);
            lists.Remove(dir);
            lists.Remove(at);
            return ok;
        }

        private readonly Dictionary<string, bool> mounted = new Dictionary<string, bool>(StringComparer.OrdinalIgnoreCase);
        public override bool Mounted(string path)
        {
            string drive = At(path.Substring(0, path.IndexOf(':') + 1) + "\\");      // "/Usb0/"
            bool here;
            if (mounted.TryGetValue(drive, out here)) return here;
            try { here = Run(drive, WebRequestMethods.Ftp.ListDirectory, Done); }
            catch (WebException) { here = !listOk; }           // sin listados no se sabe
            mounted[drive] = here;
            return here;
        }

        // FTP no distingue archivos de carpetas en un NLST: quien llama filtra por nombre.
        public override List<string> Names(string dir, bool dirs) { return new List<string>(List(At(dir))); }
    }
}
