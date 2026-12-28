// SPDX-License-Identifier: GPL-3.0-or-later
// Al desinstalar: quita de Aurora solo las imagenes que puso AnyLink. Las capturas del usuario
// y cualquier otro archivo de esas carpetas se quedan.
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace AnyLink360Installer
{
    public static class AuroraCleanup
    {
        // Capturas que puso AnyLink, segun su registro. Leerlo antes de borrar Apps\AnyLink 360.
        public static void AddOwnShots(SetFs fs, HashSet<string> shas)
        {
            try
            {
                foreach (SetRecord.Entry f in SetRecord.Parse(fs.Read(SetRecord.File)).Files)
                    if (f.Path.EndsWith("\\" + SetPlanner.AuroraShots, StringComparison.OrdinalIgnoreCase)) shas.Add(f.Sha);
            }
            catch (IOException) { }          // sin registro no se quita ninguna captura
        }

        // Archivos quitados. Una unidad que no contesta se deja a la primera.
        public static int Run(SetFs fs, HashSet<string> shots, Action<string> log)
        {
            int removed = 0;
            try
            {
                foreach (string a in Dash.AuroraFolders)
                {
                    string gd = "\\" + a + "\\Data\\GameData";
                    foreach (string leaf in fs.Names(gd, true).Where(n => n.StartsWith("FFFF3601_", StringComparison.OrdinalIgnoreCase)).ToList())
                    {
                        string dir = gd + "\\" + leaf;
                        int here = 0;
                        foreach (string n in fs.Names(dir, false).ToList())
                        {
                            bool ours = SetPlanner.AuroraAssets.Contains(n, StringComparer.OrdinalIgnoreCase);
                            if (!ours && n.Equals(SetPlanner.AuroraShots, StringComparison.OrdinalIgnoreCase) && shots.Count > 0)
                            {
                                byte[] d = fs.Read(dir + "\\" + n);
                                ours = d != null && shots.Contains(SetEngine.Sha(d));
                            }
                            if (ours && fs.Remove(dir + "\\" + n)) ++here;
                        }
                        if (here == 0) continue;
                        if (fs.Names(dir, false).Count == 0 && fs.Names(dir, true).Count == 0) fs.RemoveDir(dir);
                        removed += here;
                        log(dir + " (" + here + ")");
                    }
                }
            }
            catch (IOException) { }
            return removed;
        }
    }
}
