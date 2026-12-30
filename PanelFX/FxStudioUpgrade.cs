// =============================================================================
// FxStudioUpgrade.cs — Actualizador Nativo (Windows .NET / Linux dotnet) para FX STUDIO
// Compilar en Windows (sin Visual Studio, .NET Framework incluido):
//   %WINDIR%\Microsoft.NET\Framework64\v4.0.30319\csc.exe /optimize /out:FxStudioUpgrade.exe FxStudioUpgrade.cs
// Uso:
//   FxStudioUpgrade.exe --source "D:\...\PanelFX" [--target "%LOCALAPPDATA%\VirtualDJ\PanelFX"] [--watch] [--check]
//   FxStudioUpgrade.exe --url "https://tu-servidor/PanelFX"
// =============================================================================

using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Net;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;

namespace FxStudio
{
    public static class FxStudioUpgrade
    {
        private static readonly string[] CoreFiles = new[]
        {
            "panel_efectos_dj.html",
            "panel_fx.css",
            "iniciar_panel_vdj.py",
            "fx_studio_desktop.py",
            "fx_studio_upgrade.py",
            "FxStudioUpgrade.cs",
            "FXStudioLauncher.cs",
            "FXStudio.exe",
            "FxStudioUpgrade.exe",
            "fx-studio.ico",
            "fx-studio-logo.png",
            "studio_tools.html",
            "phone_live.html",
            "padmaster_sampler.js",
            "padmaster_sampler.css",
            "panel-fx-vdj.svg",
            "PanelFXBridge64.dll",
            "PanelFXBridge32.dll",
            "lanzar_panel.sh",
            "lanzar_windows.bat",
            "instalar_linux.sh",
            "instalar_windows.bat",
            "panel_fx_studio.html",
            "fx_sync.js",
            "vdj_waveforms.js",
            "instrument_sampler.js",
            "ventana_piano.html",
            "ventana_midi.html",
            "ventana_microfono.html",
            "ventana_demucs.html",
            "ventana_conectar.html",
            "ventana_barra.html",
            "ventana_config.html",
            "ventana_stream.html",
            "demucs_library_config.json",
            "instalar_demucs_cuda.bat",
            "version.json",
            "README.md"
        };

        public static int Main(string[] args)
        {
            Console.OutputEncoding = Encoding.UTF8;
            string sourceDir = AppDomain.CurrentDomain.BaseDirectory.TrimEnd(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar);
            string targetDir = ResolveDefaultTargetDir();
            string remoteUrl = "";
            bool watchMode = false;
            bool checkOnly = false;

            for (int i = 0; i < args.Length; i++)
            {
                string a = args[i];
                if ((a == "--source" || a == "-s") && i + 1 < args.Length) sourceDir = Path.GetFullPath(args[++i]);
                else if ((a == "--target" || a == "-t") && i + 1 < args.Length) targetDir = Path.GetFullPath(args[++i]);
                else if ((a == "--url" || a == "-u") && i + 1 < args.Length) remoteUrl = args[++i].TrimEnd('/');
                else if (a == "--watch" || a == "-w") watchMode = true;
                else if (a == "--check" || a == "-c") checkOnly = true;
                else if (a == "--help" || a == "-h")
                {
                    PrintHelp();
                    return 0;
                }
            }

            Console.WriteLine("============================================================");
            Console.WriteLine("  FX STUDIO UPGRADE — Actualizador Automático (Windows/Linux)");
            Console.WriteLine("============================================================");
            Console.WriteLine("  Origen : " + (string.IsNullOrEmpty(remoteUrl) ? sourceDir : remoteUrl));
            Console.WriteLine("  Destino: " + targetDir);
            Console.WriteLine();

            if (!string.IsNullOrEmpty(remoteUrl))
            {
                return RunRemoteUpdate(remoteUrl, targetDir, checkOnly);
            }

            if (PathsEqual(sourceDir, targetDir))
            {
                Console.WriteLine("[INFO] Origen y destino son la misma carpeta. Sincronizando DLLs de VirtualDJ...");
                SyncVdjPlugins(targetDir);
                return 0;
            }

            if (watchMode)
            {
                Console.WriteLine("[WATCH] Vigilando cambios cada 2 segundos (Ctrl+C para salir)...");
                while (true)
                {
                    int changed = SyncLocalFolder(sourceDir, targetDir, false, true);
                    if (changed > 0)
                    {
                        Console.WriteLine("[" + DateTime.Now.ToString("HH:mm:ss") + "] ✓ " + changed + " archivo(s) actualizados.");
                    }
                    Thread.Sleep(2000);
                }
            }

            int updated = SyncLocalFolder(sourceDir, targetDir, checkOnly, false);
            if (!checkOnly)
            {
                SyncVdjPlugins(targetDir);
                Console.WriteLine();
                Console.WriteLine(updated > 0
                    ? "✓ Actualización completada (" + updated + " archivo(s) actualizados)."
                    : "✓ FX Studio ya está al día (0 cambios pendientes).");
            }
            return 0;
        }

        private static void PrintHelp()
        {
            Console.WriteLine("Uso: FxStudioUpgrade [opciones]");
            Console.WriteLine("  --source <carpeta>   Carpeta fuente de desarrollo de PanelFX");
            Console.WriteLine("  --target <carpeta>   Carpeta instalada (por defecto VirtualDJ\\PanelFX)");
            Console.WriteLine("  --url <https://...>  URL base remota con version.json");
            Console.WriteLine("  --check              Solo comprobar si hay archivos modificados");
            Console.WriteLine("  --watch              Vigilar cambios y actualizar automáticamente");
        }

        private static string ResolveDefaultTargetDir()
        {
            bool isWin = Environment.OSVersion.Platform == PlatformID.Win32NT;
            if (isWin)
            {
                string localApp = Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData);
                return Path.Combine(localApp, "VirtualDJ", "PanelFX");
            }
            string home = Environment.GetFolderPath(Environment.SpecialFolder.UserProfile);
            string user = Environment.UserName;
            string wineVdj = Path.Combine(home, ".wine", "drive_c", "users", user, "AppData", "Local", "VirtualDJ", "PanelFX");
            if (Directory.Exists(Path.GetDirectoryName(wineVdj))) return wineVdj;
            return Path.Combine(home, ".local", "share", "fx-studio", "PanelFX");
        }

        private static int SyncLocalFolder(string sourceDir, string targetDir, bool checkOnly, bool quietIfNone)
        {
            if (!Directory.Exists(sourceDir))
            {
                Console.Error.WriteLine("[ERROR] No existe la carpeta origen: " + sourceDir);
                return 0;
            }
            if (!checkOnly) Directory.CreateDirectory(targetDir);

            List<string> relFiles = new List<string>(CoreFiles);
            string mixxxSrc = Path.Combine(sourceDir, "mixxx");
            if (Directory.Exists(mixxxSrc))
            {
                foreach (string f in Directory.GetFiles(mixxxSrc))
                {
                    relFiles.Add(Path.Combine("mixxx", Path.GetFileName(f)));
                }
            }

            int changed = 0;
            foreach (string rel in relFiles)
            {
                string src = Path.Combine(sourceDir, rel);
                if (!File.Exists(src)) continue;
                string dst = Path.Combine(targetDir, rel);

                string srcHash = Sha256File(src);
                string dstHash = File.Exists(dst) ? Sha256File(dst) : "";
                if (srcHash == dstHash) continue;

                changed++;
                if (checkOnly)
                {
                    Console.WriteLine("  [PENDIENTE] " + rel);
                    continue;
                }

                string parent = Path.GetDirectoryName(dst);
                if (!string.IsNullOrEmpty(parent)) Directory.CreateDirectory(parent);
                File.Copy(src, dst, true);
                Console.WriteLine("  [ACTUALIZADO] " + rel);
            }

            if (changed == 0 && !quietIfNone && checkOnly)
            {
                Console.WriteLine("  ✓ Todo está actualizado.");
            }
            return changed;
        }

        private static int RunRemoteUpdate(string baseUrl, string targetDir, bool checkOnly)
        {
            try
            {
                ServicePointManager.SecurityProtocol = (SecurityProtocolType)3072; // TLS 1.2
                using (WebClient wc = new WebClient())
                {
                    wc.Encoding = Encoding.UTF8;
                    string manifestJson = wc.DownloadString(baseUrl + "/version.json");
                    MatchCollection matches = Regex.Matches(manifestJson, "\"([^\"]+)\"\\s*:\\s*\"([a-fA-F0-9]{64})\"");
                    if (matches.Count == 0)
                    {
                        Console.Error.WriteLine("[ERROR] version.json remoto no contiene hashes válidos.");
                        return 1;
                    }

                    if (!checkOnly) Directory.CreateDirectory(targetDir);
                    int updated = 0;
                    foreach (Match m in matches)
                    {
                        string rel = m.Groups[1].Value.Replace('/', Path.DirectorySeparatorChar);
                        string remoteHash = m.Groups[2].Value.ToLowerInvariant();
                        string dst = Path.Combine(targetDir, rel);
                        string localHash = File.Exists(dst) ? Sha256File(dst) : "";
                        if (localHash == remoteHash) continue;

                        updated++;
                        if (checkOnly)
                        {
                            Console.WriteLine("  [DISPONIBLE] " + rel);
                            continue;
                        }
                        string parent = Path.GetDirectoryName(dst);
                        if (!string.IsNullOrEmpty(parent)) Directory.CreateDirectory(parent);
                        string fileUrl = baseUrl + "/" + m.Groups[1].Value;
                        wc.DownloadFile(fileUrl, dst);
                        Console.WriteLine("  [DESCARGADO] " + rel);
                    }

                    if (!checkOnly) SyncVdjPlugins(targetDir);
                    Console.WriteLine(updated > 0
                        ? "✓ " + updated + " archivo(s) actualizados desde " + baseUrl
                        : "✓ Ya tienes la última versión.");
                    return 0;
                }
            }
            catch (Exception ex)
            {
                Console.Error.WriteLine("[ERROR] Falló actualización remota: " + ex.Message);
                return 1;
            }
        }

        private static void SyncVdjPlugins(string panelDir)
        {
            string vdjDir = Path.GetDirectoryName(panelDir);
            if (string.IsNullOrEmpty(vdjDir) || !Directory.Exists(vdjDir)) return;

            string dll64 = Path.Combine(panelDir, "PanelFXBridge64.dll");
            string dll32 = Path.Combine(panelDir, "PanelFXBridge32.dll");
            CopyIfDifferent(dll64, Path.Combine(vdjDir, "Plugins64", "AutoStart", "PanelFXBridge.dll"));
            CopyIfDifferent(dll64, Path.Combine(vdjDir, "Plugins64", "SoundEffect", "PanelFXBridge.dll"));
            CopyIfDifferent(dll32, Path.Combine(vdjDir, "Plugins", "AutoStart", "PanelFXBridge.dll"));
            CopyIfDifferent(dll32, Path.Combine(vdjDir, "Plugins", "SoundEffect", "PanelFXBridge.dll"));
        }

        private static void CopyIfDifferent(string src, string dst)
        {
            if (!File.Exists(src)) return;
            if (File.Exists(dst) && Sha256File(src) == Sha256File(dst)) return;
            string dir = Path.GetDirectoryName(dst);
            if (!string.IsNullOrEmpty(dir)) Directory.CreateDirectory(dir);
            File.Copy(src, dst, true);
        }

        private static string Sha256File(string path)
        {
            using (SHA256 sha = SHA256.Create())
            using (FileStream fs = File.OpenRead(path))
            {
                byte[] hash = sha.ComputeHash(fs);
                StringBuilder sb = new StringBuilder(64);
                foreach (byte b in hash) sb.Append(b.ToString("x2"));
                return sb.ToString();
            }
        }

        private static bool PathsEqual(string a, string b)
        {
            return string.Equals(
                Path.GetFullPath(a).TrimEnd(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar),
                Path.GetFullPath(b).TrimEnd(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar),
                StringComparison.OrdinalIgnoreCase
            );
        }
    }
}
