// SPDX-License-Identifier: GPL-3.0-or-later
// Servidor FTP minimo, solo en 127.0.0.1 y sobre una carpeta de prueba.
using System;
using System.IO;
using System.Linq;
using System.Net;
using System.Net.Sockets;
using System.Text;
using System.Threading;

namespace AnyLink360Installer
{
    internal sealed class FtpServer : IDisposable
    {
        private readonly TcpListener listener = new TcpListener(IPAddress.Loopback, 0);
        private readonly string root;
        public bool NoRename, NoList;
        public volatile int DieAfter = -1;       // ordenes que cambian algo hasta "tirar del cable"
        public int Writes;
        public int Port { get { return ((IPEndPoint)listener.LocalEndpoint).Port; } }

        public FtpServer(string root)
        {
            this.root = root;
            listener.Start();
            new Thread(() =>
            {
                try { for (;;) { var c = listener.AcceptTcpClient(); new Thread(() => { try { Serve(c); } catch (Exception) { } c.Close(); }) { IsBackground = true }.Start(); } }
                catch (Exception) { }
            }) { IsBackground = true }.Start();
        }
        public void Dispose() { listener.Stop(); }

        private bool Dead() { if (DieAfter < 0) return false; if (DieAfter == 0) return true; --DieAfter; return false; }

        private void Serve(TcpClient c)
        {
            var s = c.GetStream();
            var r = new StreamReader(s, Encoding.UTF8);
            Action<string> say = t => { var b = Encoding.UTF8.GetBytes(t + "\r\n"); s.Write(b, 0, b.Length); };
            if (DieAfter == 0) return;
            string cwd = "/", from = null, line;
            TcpListener data = null;
            Func<string, string> at = p => Path.Combine(root, (p.StartsWith("/") ? p : cwd.TrimEnd('/') + "/" + p).Trim('/').Replace('/', '\\'));
            Func<Stream> open = () => { say("150 ok"); var d = data.AcceptTcpClient(); data.Stop(); return d.GetStream(); };
            say("220 test");
            while ((line = r.ReadLine()) != null)
            {
                int sp = line.IndexOf(' ');
                string cmd = (sp < 0 ? line : line.Substring(0, sp)).ToUpperInvariant(), arg = sp < 0 ? "" : line.Substring(sp + 1);
                if (new[] { "STOR", "DELE", "RNTO", "MKD", "RMD" }.Contains(cmd)) { ++Writes; if (Dead()) return; }
                switch (cmd)
                {
                    case "USER": say("331 pass"); break;
                    case "PASS": say("230 in"); break;
                    case "PWD": say("257 \"" + cwd + "\""); break;
                    case "CWD":
                        if (!Directory.Exists(at(arg))) { say("550 no"); break; }
                        cwd = arg.StartsWith("/") ? arg : cwd.TrimEnd('/') + "/" + arg;
                        say("250 ok"); break;
                    case "PASV":
                        data = new TcpListener(IPAddress.Loopback, 0); data.Start();
                        int port = ((IPEndPoint)data.LocalEndpoint).Port;
                        say("227 ok (127,0,0,1," + port / 256 + "," + port % 256 + ")"); break;
                    case "SIZE": if (File.Exists(at(arg))) say("213 " + new FileInfo(at(arg)).Length); else say("550 no"); break;
                    case "NLST":
                        string dir = at(arg == "" ? cwd : arg);
                        if (NoList) { say("502 no"); break; }
                        if (!Directory.Exists(dir)) { say("550 no"); break; }
                        using (var o = open())
                        {
                            var b = Encoding.UTF8.GetBytes(string.Concat(Directory.GetFileSystemEntries(dir).Select(f => Path.GetFileName(f) + "\r\n")));
                            o.Write(b, 0, b.Length);
                        }
                        say("226 ok"); break;
                    case "RETR":
                        if (!File.Exists(at(arg))) { say("550 no"); break; }
                        using (var o = open()) { var b = File.ReadAllBytes(at(arg)); o.Write(b, 0, b.Length); }
                        say("226 ok"); break;
                    case "STOR":
                        if (!Directory.Exists(Path.GetDirectoryName(at(arg)))) { say("550 no"); break; }
                        using (var o = open()) using (var f = File.Create(at(arg))) o.CopyTo(f);
                        say("226 ok"); break;
                    case "DELE": if (File.Exists(at(arg))) { File.Delete(at(arg)); say("250 ok"); } else say("550 no"); break;
                    case "MKD": if (Directory.Exists(at(arg))) say("550 ya"); else { Directory.CreateDirectory(at(arg)); say("257 ok"); } break;
                    case "RMD": try { Directory.Delete(at(arg), false); say("250 ok"); } catch (IOException) { say("550 no"); } break;
                    case "RNFR": from = at(arg); if (NoRename) say("502 no"); else say(File.Exists(from) ? "350 ok" : "550 no"); break;
                    case "RNTO": try { File.Move(from, at(arg), false); say("250 ok"); } catch (IOException) { say("550 no"); } break;
                    case "TYPE": case "OPTS": case "NOOP": say("200 ok"); break;
                    case "QUIT": say("221 adios"); return;
                    default: say("502 no"); break;
                }
            }
        }
    }
}
