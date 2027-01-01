// =============================================================================
// FXStudioLauncher.cs — Ejecutable Nativo Principal para Windows (FXStudio.exe)
// Compilar sin dependencias externas (.NET Framework incluido en Windows 10/11):
//   %WINDIR%\Microsoft.NET\Framework64\v4.0.30319\csc.exe /nologo /optimize /target:winexe /win32icon:fx-studio.ico /r:System.Windows.Forms.dll /r:System.Drawing.dll /out:FXStudio.exe FXStudioLauncher.cs
//
// Funciones de FXStudio.exe:
//   1. Instala/sincroniza PanelFXBridge64.dll y PanelFXBridge32.dll en VirtualDJ.
//   2. Localiza Python 3 automáticamente (PATH, py.exe o rutas estándar de Windows).
//   3. Si tiene PySide6.QtWebEngineWidgets instalado, lanza fx_studio_desktop.py.
//   4. Si no, levanta iniciar_panel_vdj.py en segundo plano (sin ventana negra CMD)
//      en http://127.0.0.1:8770, espera a que responda y abre FX Studio en modo App
//      independiente (--app=...) con Microsoft Edge, Chrome o Brave.
//   5. Opciones CLI opcionales:
//        --port <puerto>    Puerto del servidor local (por defecto 8770)
//        --classic          Abrir interfaz clásica (/panel_efectos_dj.html)
//        --no-browser       Solo levantar el servidor e instalar DLLs sin abrir ventana
//        --stop             Detener servidor FX Studio en ejecución
// =============================================================================

using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Net;
using System.Reflection;
using System.Security.Cryptography;
using System.Text;
using System.Threading;
using System.Windows.Forms;

[assembly: AssemblyTitle("FX Studio — Consola DJ 6 Decks & VirtualDJ Bridge")]
[assembly: AssemblyDescription("Lanzador nativo de FX Studio para VirtualDJ y Mixxx")]
[assembly: AssemblyCompany("FX Studio")]
[assembly: AssemblyProduct("FX Studio")]
[assembly: AssemblyVersion("3.4.6.0")]
[assembly: AssemblyFileVersion("3.4.6.0")]

namespace FxStudio
{
    public static class FXStudioLauncher
    {
        private const int DefaultPort = 8770;

        [STAThread]
        public static int Main(string[] args)
        {
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);

            int port = DefaultPort;
            bool noBrowser = false;
            bool classicUi = false;
            bool stopOnly = false;
            string customRoute = "/";
            string customVdjDir = "";

            for (int i = 0; i < args.Length; i++)
            {
                string a = args[i];
                if ((a == "--port" || a == "-p") && i + 1 < args.Length)
                {
                    int parsed;
                    if (int.TryParse(args[++i], out parsed) && parsed > 0 && parsed < 65536)
                        port = parsed;
                }
                else if ((a == "--vdj-dir") && i + 1 < args.Length)
                {
                    customVdjDir = args[++i];
                }
                else if (a == "--classic")
                {
                    classicUi = true;
                    customRoute = "/panel_efectos_dj.html";
                }
                else if ((a == "--route" || a == "-r") && i + 1 < args.Length)
                {
                    customRoute = args[++i];
                    if (!customRoute.StartsWith("/")) customRoute = "/" + customRoute;
                }
                else if (a == "--no-browser")
                {
                    noBrowser = true;
                }
                else if (a == "--stop")
                {
                    stopOnly = true;
                }
            }

            string appDir = ResolveAppDirectory();

            if (stopOnly)
            {
                StopExistingServer();
                return 0;
            }

            // 1. Detectar carpeta VirtualDJ e instalar/actualizar PanelFXBridge DLLs
            string vdjDir = !string.IsNullOrEmpty(customVdjDir) ? customVdjDir : DetectVirtualDjDir();
            InstallVirtualDjPlugins(appDir, vdjDir);

            string baseUrl = "http://127.0.0.1:" + port;
            string targetUrl = baseUrl + (classicUi ? "/panel_efectos_dj.html" : customRoute);

            // 2. Si el servidor ya está corriendo, abrir directamente la ventana en modo App
            if (IsServerUp(baseUrl, 500))
            {
                if (!noBrowser)
                {
                    OpenAppWindow(targetUrl);
                }
                return 0;
            }

            // 3. Buscar Python 3 en el sistema
            string pythonArgsPrefix;
            string pythonExe = FindPythonExecutable(false, out pythonArgsPrefix);
            string pythonwArgsPrefix;
            string pythonwExe = FindPythonExecutable(true, out pythonwArgsPrefix);

            if (string.IsNullOrEmpty(pythonExe))
            {
                DialogResult res = MessageBox.Show(
                    "No se encontró Python 3 instalado en Windows.\n\n" +
                    "FX Studio utiliza Python 3 para el puente en tiempo real con VirtualDJ, audio Stems y MIDI.\n\n" +
                    "¿Deseas abrir la página oficial de Python para descargarlo?",
                    "FX Studio — Python 3 requerido",
                    MessageBoxButtons.YesNo,
                    MessageBoxIcon.Warning
                );
                if (res == DialogResult.Yes)
                {
                    try
                    {
                        Process.Start(new ProcessStartInfo("https://www.python.org/downloads/") { UseShellExecute = true });
                    }
                    catch { }
                }
                return 1;
            }

            // 4. Si existe PySide6.QtWebEngineWidgets y no se pidió --no-browser ni ruta especial, usar fx_studio_desktop.py
            string desktopScript = Path.Combine(appDir, "fx_studio_desktop.py");
            if (!noBrowser && !classicUi && customRoute == "/" && File.Exists(desktopScript) && HasPySide6WebEngine(pythonExe, pythonArgsPrefix))
            {
                string guiExe = !string.IsNullOrEmpty(pythonwExe) ? pythonwExe : pythonExe;
                string guiPrefix = !string.IsNullOrEmpty(pythonwExe) ? pythonwArgsPrefix : pythonArgsPrefix;
                StartHiddenProcess(guiExe, CombineArgs(guiPrefix, Quote(desktopScript)), appDir);
                return 0;
            }

            // 5. Iniciar iniciar_panel_vdj.py en segundo plano sin ventana CMD
            string serverScript = Path.Combine(appDir, "iniciar_panel_vdj.py");
            if (!File.Exists(serverScript))
            {
                MessageBox.Show(
                    "No se encontró 'iniciar_panel_vdj.py' junto a FXStudio.exe.\n\nCarpeta actual:\n" + appDir,
                    "FX Studio — Archivo faltante",
                    MessageBoxButtons.OK,
                    MessageBoxIcon.Error
                );
                return 1;
            }

            string runExe = !string.IsNullOrEmpty(pythonwExe) ? pythonwExe : pythonExe;
            string runPrefix = !string.IsNullOrEmpty(pythonwExe) ? pythonwArgsPrefix : pythonArgsPrefix;

            StringBuilder serverArgs = new StringBuilder();
            if (!string.IsNullOrEmpty(runPrefix))
            {
                serverArgs.Append(runPrefix).Append(" ");
            }
            serverArgs.Append(Quote(serverScript));
            serverArgs.Append(" --port ").Append(port);
            serverArgs.Append(" --no-browser");
            if (!string.IsNullOrEmpty(vdjDir))
            {
                serverArgs.Append(" --vdj-dir ").Append(Quote(vdjDir));
            }

            Process serverProc = StartHiddenProcess(runExe, serverArgs.ToString(), appDir);
            if (serverProc == null)
            {
                MessageBox.Show(
                    "No se pudo iniciar el servidor local de FX Studio con Python.",
                    "FX Studio — Error de inicio",
                    MessageBoxButtons.OK,
                    MessageBoxIcon.Error
                );
                return 1;
            }

            // 6. Esperar hasta ~8 segundos a que el servidor HTTP esté listo
            DateTime deadline = DateTime.UtcNow.AddSeconds(8.5);
            bool ready = false;
            while (DateTime.UtcNow < deadline)
            {
                if (IsServerUp(baseUrl, 400))
                {
                    ready = true;
                    break;
                }
                if (serverProc.HasExited)
                {
                    break;
                }
                Thread.Sleep(150);
            }

            if (!ready)
            {
                // Reintentar con python.exe capturando error para diagnosticar
                string errDetail = CaptureStartupError(pythonExe, CombineArgs(pythonArgsPrefix, Quote(serverScript) + " --port " + port + " --no-browser"), appDir);
                MessageBox.Show(
                    "El servidor local de FX Studio no respondió en " + baseUrl + ".\n\n" +
                    (string.IsNullOrEmpty(errDetail) ? "Verifica que el puerto " + port + " esté disponible." : "Detalle:\n" + errDetail),
                    "FX Studio — Error del servidor",
                    MessageBoxButtons.OK,
                    MessageBoxIcon.Error
                );
                return 1;
            }

            // 7. Abrir ventana de escritorio en modo App (--app=...)
            if (!noBrowser)
            {
                OpenAppWindow(targetUrl);
            }

            return 0;
        }

        private static string ResolveAppDirectory()
        {
            string exeDir = AppDomain.CurrentDomain.BaseDirectory.TrimEnd(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar);
            if (File.Exists(Path.Combine(exeDir, "iniciar_panel_vdj.py")))
                return exeDir;

            string parent = Path.GetDirectoryName(exeDir);
            if (!string.IsNullOrEmpty(parent) && File.Exists(Path.Combine(parent, "iniciar_panel_vdj.py")))
                return parent;

            return exeDir;
        }

        private static string DetectVirtualDjDir()
        {
            string localApp = Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData);
            string docs = Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments);
            string userProfile = Environment.GetFolderPath(Environment.SpecialFolder.UserProfile);

            string[] candidates = new[]
            {
                !string.IsNullOrEmpty(localApp) ? Path.Combine(localApp, "VirtualDJ") : "",
                !string.IsNullOrEmpty(docs) ? Path.Combine(docs, "VirtualDJ") : "",
                !string.IsNullOrEmpty(userProfile) ? Path.Combine(userProfile, "Documents", "VirtualDJ") : "",
                !string.IsNullOrEmpty(userProfile) ? Path.Combine(userProfile, "Documentos", "VirtualDJ") : ""
            };

            foreach (string c in candidates)
            {
                if (!string.IsNullOrEmpty(c) && Directory.Exists(c))
                    return c;
            }

            return !string.IsNullOrEmpty(localApp) ? Path.Combine(localApp, "VirtualDJ") : "";
        }

        private static void InstallVirtualDjPlugins(string appDir, string vdjDir)
        {
            if (string.IsNullOrEmpty(vdjDir) || !Directory.Exists(vdjDir))
                return;

            string dll64 = Path.Combine(appDir, "PanelFXBridge64.dll");
            string dll32 = Path.Combine(appDir, "PanelFXBridge32.dll");

            if (File.Exists(dll64))
            {
                CopyIfDifferent(dll64, Path.Combine(vdjDir, "Plugins64", "AutoStart", "PanelFXBridge.dll"));
                CopyIfDifferent(dll64, Path.Combine(vdjDir, "Plugins64", "SoundEffect", "PanelFXBridge.dll"));
            }
            if (File.Exists(dll32))
            {
                CopyIfDifferent(dll32, Path.Combine(vdjDir, "Plugins", "AutoStart", "PanelFXBridge.dll"));
                CopyIfDifferent(dll32, Path.Combine(vdjDir, "Plugins", "SoundEffect", "PanelFXBridge.dll"));
            }
        }

        private static void CopyIfDifferent(string src, string dst)
        {
            try
            {
                if (!File.Exists(src)) return;
                if (File.Exists(dst) && Sha256File(src) == Sha256File(dst)) return;
                string parent = Path.GetDirectoryName(dst);
                if (!string.IsNullOrEmpty(parent)) Directory.CreateDirectory(parent);
                File.Copy(src, dst, true);
            }
            catch
            {
                // Si VirtualDJ tiene bloqueada la DLL porque ya está abierto y cargada, ignorar silenciosamente
            }
        }

        private static string Sha256File(string path)
        {
            using (SHA256 sha = SHA256.Create())
            using (FileStream fs = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite))
            {
                byte[] hash = sha.ComputeHash(fs);
                StringBuilder sb = new StringBuilder(64);
                for (int i = 0; i < hash.Length; i++) sb.Append(hash[i].ToString("x2"));
                return sb.ToString();
            }
        }

        private static bool IsServerUp(string baseUrl, int timeoutMs)
        {
            try
            {
                HttpWebRequest req = (HttpWebRequest)WebRequest.Create(baseUrl + "/api/demucs/status");
                req.Method = "GET";
                req.Timeout = timeoutMs;
                req.ReadWriteTimeout = timeoutMs;
                req.Proxy = null;
                using (HttpWebResponse resp = (HttpWebResponse)req.GetResponse())
                {
                    return (int)resp.StatusCode >= 200 && (int)resp.StatusCode < 400;
                }
            }
            catch
            {
                try
                {
                    HttpWebRequest req2 = (HttpWebRequest)WebRequest.Create(baseUrl + "/");
                    req2.Method = "GET";
                    req2.Timeout = timeoutMs;
                    req2.ReadWriteTimeout = timeoutMs;
                    req2.Proxy = null;
                    using (HttpWebResponse resp2 = (HttpWebResponse)req2.GetResponse())
                    {
                        return (int)resp2.StatusCode >= 200 && (int)resp2.StatusCode < 400;
                    }
                }
                catch
                {
                    return false;
                }
            }
        }

        private static string FindPythonExecutable(bool windowless, out string argsPrefix)
        {
            argsPrefix = "";
            string exeName = windowless ? "pythonw.exe" : "python.exe";

            // 1. Buscar en carpetas estándar de Python (C:\Python3xx y %LOCALAPPDATA%\Programs\Python\Python3xx)
            List<string> candidates = new List<string>();

            try
            {
                string sysDrive = Path.GetPathRoot(Environment.SystemDirectory) ?? @"C:\";
                if (Directory.Exists(sysDrive))
                {
                    string[] rootDirs = Directory.GetDirectories(sysDrive, "Python3*");
                    Array.Sort(rootDirs);
                    Array.Reverse(rootDirs);
                    foreach (string d in rootDirs)
                        candidates.Add(Path.Combine(d, exeName));
                }
            }
            catch { }

            try
            {
                string localProgramsPy = Path.Combine(
                    Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
                    "Programs", "Python"
                );
                if (Directory.Exists(localProgramsPy))
                {
                    string[] userDirs = Directory.GetDirectories(localProgramsPy, "Python3*");
                    Array.Sort(userDirs);
                    Array.Reverse(userDirs);
                    foreach (string d in userDirs)
                        candidates.Add(Path.Combine(d, exeName));
                }
            }
            catch { }

            try
            {
                string progFilesPy = Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles);
                if (!string.IsNullOrEmpty(progFilesPy) && Directory.Exists(progFilesPy))
                {
                    string[] pfDirs = Directory.GetDirectories(progFilesPy, "Python3*");
                    Array.Sort(pfDirs);
                    Array.Reverse(pfDirs);
                    foreach (string d in pfDirs)
                        candidates.Add(Path.Combine(d, exeName));
                }
            }
            catch { }

            // 2. Buscar en PATH (ignorando el stub vacío de WindowsApps si no está instalado)
            string pathEnv = Environment.GetEnvironmentVariable("PATH") ?? "";
            foreach (string dir in pathEnv.Split(Path.PathSeparator))
            {
                if (string.IsNullOrEmpty(dir)) continue;
                string trimmed = dir.Trim();
                if (trimmed.IndexOf("WindowsApps", StringComparison.OrdinalIgnoreCase) >= 0)
                    continue;
                try
                {
                    candidates.Add(Path.Combine(trimmed, exeName));
                }
                catch { }
            }

            foreach (string cand in candidates)
            {
                if (!string.IsNullOrEmpty(cand) && File.Exists(cand))
                {
                    return cand;
                }
            }

            // 3. Fallback al lanzador oficial de Windows (py.exe / pyw.exe)
            string launcher = windowless ? "pyw.exe" : "py.exe";
            string winLauncher = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.Windows), launcher);
            if (File.Exists(winLauncher))
            {
                argsPrefix = "-3";
                return winLauncher;
            }

            // 4. Último intento probando ejecución real de python en PATH
            if (!windowless && CanRunCommand("python", "--version"))
            {
                return "python";
            }

            return "";
        }

        private static bool CanRunCommand(string fileName, string arguments)
        {
            try
            {
                ProcessStartInfo psi = new ProcessStartInfo(fileName, arguments)
                {
                    UseShellExecute = false,
                    CreateNoWindow = true,
                    RedirectStandardOutput = true,
                    RedirectStandardError = true
                };
                using (Process p = Process.Start(psi))
                {
                    if (p == null) return false;
                    p.WaitForExit(2500);
                    return p.HasExited && p.ExitCode == 0;
                }
            }
            catch
            {
                return false;
            }
        }

        private static bool HasPySide6WebEngine(string pythonExe, string argsPrefix)
        {
            return CanRunCommand(pythonExe, CombineArgs(argsPrefix, "-c \"import PySide6.QtWebEngineWidgets\""));
        }

        private static Process StartHiddenProcess(string fileName, string arguments, string workingDir)
        {
            try
            {
                ProcessStartInfo psi = new ProcessStartInfo(fileName, arguments)
                {
                    WorkingDirectory = workingDir,
                    UseShellExecute = false,
                    CreateNoWindow = true,
                    WindowStyle = ProcessWindowStyle.Hidden
                };
                return Process.Start(psi);
            }
            catch
            {
                return null;
            }
        }

        private static string CaptureStartupError(string pythonExe, string arguments, string workingDir)
        {
            try
            {
                ProcessStartInfo psi = new ProcessStartInfo(pythonExe, arguments)
                {
                    WorkingDirectory = workingDir,
                    UseShellExecute = false,
                    CreateNoWindow = true,
                    RedirectStandardError = true,
                    RedirectStandardOutput = true
                };
                using (Process p = Process.Start(psi))
                {
                    if (p == null) return "";
                    if (!p.WaitForExit(2000))
                    {
                        return "";
                    }
                    string err = (p.StandardError.ReadToEnd() ?? "").Trim();
                    if (string.IsNullOrEmpty(err))
                        err = (p.StandardOutput.ReadToEnd() ?? "").Trim();
                    if (err.Length > 450)
                        err = err.Substring(err.Length - 450);
                    return err;
                }
            }
            catch (Exception ex)
            {
                return ex.Message;
            }
        }

        private static void OpenAppWindow(string url)
        {
            string pf86 = Environment.GetEnvironmentVariable("ProgramFiles(x86)") ?? @"C:\Program Files (x86)";
            string pf = Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles);
            string localApp = Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData);

            string[] browsers = new[]
            {
                Path.Combine(pf86, @"Microsoft\Edge\Application\msedge.exe"),
                Path.Combine(pf, @"Microsoft\Edge\Application\msedge.exe"),
                Path.Combine(pf, @"Google\Chrome\Application\chrome.exe"),
                Path.Combine(pf86, @"Google\Chrome\Application\chrome.exe"),
                Path.Combine(localApp, @"Google\Chrome\Application\chrome.exe"),
                Path.Combine(pf, @"BraveSoftware\Brave-Browser\Application\brave.exe"),
                Path.Combine(localApp, @"BraveSoftware\Brave-Browser\Application\brave.exe")
            };

            foreach (string browser in browsers)
            {
                if (!string.IsNullOrEmpty(browser) && File.Exists(browser))
                {
                    try
                    {
                        ProcessStartInfo psi = new ProcessStartInfo(
                            browser,
                            "--app=" + url + " --autoplay-policy=no-user-gesture-required --enable-features=WebMidi"
                        )
                        {
                            UseShellExecute = false
                        };
                        Process.Start(psi);
                        return;
                    }
                    catch { }
                }
            }

            try
            {
                Process.Start(new ProcessStartInfo(url) { UseShellExecute = true });
            }
            catch { }
        }

        private static void StopExistingServer()
        {
            try
            {
                ProcessStartInfo psi = new ProcessStartInfo(
                    "powershell.exe",
                    "-NoProfile -WindowStyle Hidden -Command \"Get-CimInstance Win32_Process | Where-Object { $_.CommandLine -like '*iniciar_panel_vdj.py*' -or $_.CommandLine -like '*fx_studio_desktop.py*' } | ForEach-Object { Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue }\""
                )
                {
                    UseShellExecute = false,
                    CreateNoWindow = true
                };
                using (Process p = Process.Start(psi))
                {
                    if (p != null) p.WaitForExit(4000);
                }
            }
            catch { }
        }

        private static string CombineArgs(string prefix, string rest)
        {
            if (string.IsNullOrEmpty(prefix)) return rest;
            return prefix + " " + rest;
        }

        private static string Quote(string value)
        {
            return "\"" + value + "\"";
        }
    }
}
