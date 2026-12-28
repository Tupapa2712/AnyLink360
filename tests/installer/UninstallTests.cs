// SPDX-License-Identifier: GPL-3.0-or-later
// Desinstalar, por USB y por FTP: en las carpetas de Aurora solo se quita lo que puso AnyLink.
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Text;

namespace AnyLink360Installer
{
    internal static class UninstallTests
    {
        private const BindingFlags All = BindingFlags.Instance | BindingFlags.NonPublic;

        public static void Run(string work, Action<bool, string> ck)
        {
            byte[] mine = Encoding.ASCII.GetBytes(new string('s', 5000)), user = Encoding.ASCII.GetBytes(new string('u', 5000));
            foreach (bool ftp in new[] { false, true })
                foreach (bool record in new[] { true, false })
                {
                    string tag = (ftp ? "ftp" : "usb") + (record ? "" : " sin registro") + ": ";
                    string top = Path.Combine(work, "quitar"), hdd = top + "\\Hdd1", usb = top + "\\Usb0";
                    if (Directory.Exists(top)) Directory.Delete(top, true);
                    Directory.CreateDirectory(usb);
                    Action<string, byte[]> put = (p, d) => { Directory.CreateDirectory(Path.GetDirectoryName(p)); File.WriteAllBytes(p, d); };
                    Action<string, byte[], string> game = (dir, shot, more) =>
                    {
                        foreach (string a in SetPlanner.AuroraAssets) put(dir + "\\" + a, new byte[] { 1 });
                        if (shot != null) put(dir + "\\" + SetPlanner.AuroraShots, shot);
                        if (more != null) put(dir + "\\" + more, new byte[] { 2 });
                    };
                    var rec = new SetRecord { Version = "6.0.0", Build = "20260101-0101+aaaaaaaa", Variant = "rgh" };
                    rec.Files.Add(new SetRecord.Entry { Role = Role.Assets, Path = SetRecord.ManagerDir + "\\aurora_assets\\" + SetPlanner.AuroraShots, Sha = SetEngine.Sha(mine), Size = mine.Length });
                    if (record) put(hdd + SetRecord.File, rec.ToBytes());
                    put(hdd + "\\Apps\\AnyLink 360\\config.ini", new byte[] { 1 });
                    string gd = hdd + "\\Aurora\\Data\\GameData\\";
                    game(gd + "FFFF3601_00000001", mine, null);          // todo de AnyLink
                    game(gd + "FFFF3601_00000002", user, null);          // capturas del usuario
                    game(gd + "FFFF3601_00000003", mine, "notas.txt");   // algo mas del usuario
                    game(gd + "FFFF3601_00000000", null, null);          // la que inventaban versiones viejas
                    game(gd + "415607E6_00000004", mine, null);          // otro juego
                    game(usb + "\\Apps\\Aurora\\Data\\GameData\\FFFF3601_00000005", mine, null);   // Aurora en la otra unidad

                    using (var srv = new FtpServer(top))
                    using (var f = new InstallerForm())
                    {
                        Action<string, object> set = (n, v) => typeof(InstallerForm).GetField(n, All).SetValue(f, v);
                        set("useFtp", ftp);
                        set("driveRoot", hdd + "\\");
                        set("ftpHost", "127.0.0.1:" + srv.Port);
                        set("ftpUser", "x");
                        set("ftpPass", "x");
                        set("ftpDiscoveredRoots", new List<string> { "/Hdd1", "/Usb0" });
                        typeof(InstallerForm).GetMethod("RunUninstall", All).Invoke(f, null);
                    }
                    Func<string, string> left = d => !Directory.Exists(d) ? "-" : string.Join(",", Directory.GetFiles(d).Select(Path.GetFileName).OrderBy(x => x, StringComparer.Ordinal));
                    const string shotName = SetPlanner.AuroraShots;
                    ck(!Directory.Exists(hdd + SetRecord.Apps), tag + "carpeta de AnyLink");
                    ck(left(gd + "FFFF3601_00000001") == (record ? "-" : shotName), tag + "lo de AnyLink: " + left(gd + "FFFF3601_00000001"));
                    ck(left(gd + "FFFF3601_00000002") == shotName && File.ReadAllBytes(gd + "FFFF3601_00000002\\" + shotName).SequenceEqual(user), tag + "capturas del usuario");
                    ck(left(gd + "FFFF3601_00000003") == (record ? "notas.txt" : shotName + ",notas.txt"), tag + "otros archivos: " + left(gd + "FFFF3601_00000003"));
                    ck(left(gd + "FFFF3601_00000000") == "-", tag + "carpeta vacia");
                    ck(Directory.GetFiles(gd + "415607E6_00000004").Length == 4, tag + "otro juego");
                    ck(Directory.Exists(usb + "\\Apps\\Aurora\\Data\\GameData\\FFFF3601_00000005") == !(ftp && record), tag + "otra unidad");
                }
        }
    }
}
