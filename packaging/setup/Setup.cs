using Microsoft.Win32;
using System;
using System.Diagnostics;
using System.IO;
using System.Reflection;
using System.Security.Cryptography;
using System.Windows.Forms;

[assembly: AssemblyTitle("Light Control Room Setup")]
[assembly: AssemblyCompany("QuicqDev")]
public static class Setup
{
    const string Title = "Light Control Room Setup";
    const string Driver = "PawnIO_setup.exe";
    const string App = "LightControlRoom.msi";

    public static bool HasDriver(string displayVersion, int serviceType, int start)
    {
        Version version;
        return Version.TryParse(displayVersion, out version) && version >= new Version(2, 1)
            && serviceType == 1 && start >= 0 && start < 4;
    }

    static bool DriverInstalled()
    {
        const string key = @"HKEY_LOCAL_MACHINE\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\PawnIO";
        const string service = @"HKEY_LOCAL_MACHINE\SYSTEM\CurrentControlSet\Services\PawnIO";
        return HasDriver(Registry.GetValue(key, "DisplayVersion", null) as string,
            Convert.ToInt32(Registry.GetValue(service, "Type", 0)),
            Convert.ToInt32(Registry.GetValue(service, "Start", 4)));
    }

    // Keep the installer chain testable without starting a process.
    public static int Install(bool needDriver, Func<string, string, int> run)
    {
        int app = run(App, "/passive /norestart");
        if (app != 0 && app != 3010)
            throw new Exception("Windows Installer returned " + app +
                ". Check Codeberg connectivity, PowerShell policy and the OpenRGB folder, then retry.");
        if (!needDriver) return app;
        int driver = run(Driver, "-install -silent");
        if (driver != 0 && driver != 3010)
            throw new Exception("Light Control Room is installed. PawnIO setup returned " + driver +
                ". Check any existing driver installation and visit pawnio.eu for RAM support.");
        return driver == 3010 ? driver : app;
    }

    static void Extract(string folder, string name, string expected)
    {
        using (var input = typeof(Setup).Assembly.GetManifestResourceStream(name))
        using (var output = new FileStream(Path.Combine(folder, name), FileMode.CreateNew, FileAccess.ReadWrite))
        using (var sha = SHA256.Create())
        {
            input.CopyTo(output);
            output.Position = 0;
            if (BitConverter.ToString(sha.ComputeHash(output)).Replace("-", "") != expected)
                throw new InvalidDataException("Damaged setup payload " + name);
        }
    }

    [STAThread]
    static int Main()
    {
        try
        {
            bool needDriver = !DriverInstalled();
            string driver = needDriver
                ? "Setup will install the signed PawnIO 2.2.0 kernel driver for RAM control. It requires administrator access and stays installed after you remove Light Control Room."
                : "Setup detected PawnIO and will leave it installed.";
            if (MessageBox.Show("Install Light Control Room for all users?\n\n" +
                "Setup checks for compatible OpenRGB 1.1 files and downloads them from Codeberg if needed (22 MB).\n\n" +
                driver, Title, MessageBoxButtons.OKCancel, MessageBoxIcon.Information,
                MessageBoxDefaultButton.Button2) != DialogResult.OK) return 1602;

            // Stage under protected Program Files, never a user-writable temp folder.
            string folder = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles),
                "LightControlRoom-Setup-" + Guid.NewGuid().ToString("N"));
            Directory.CreateDirectory(folder);
            int result;
            try
            {
                Extract(folder, App, Payload.MsiHash);
                if (needDriver) Extract(folder, Driver, Payload.DriverHash);
                result = Install(needDriver, delegate(string name, string args) {
                    string path = Path.Combine(folder, name);
                    if (name == App)
                    {
                        args = "/i \"" + path + "\" " + args;
                        path = Path.Combine(Environment.SystemDirectory, "msiexec.exe");
                    }
                    using (var p = Process.Start(new ProcessStartInfo(path, args) {
                        WorkingDirectory = folder, UseShellExecute = false }))
                    {
                        p.WaitForExit();
                        return p.ExitCode;
                    }
                });
            }
            finally
            {
                File.Delete(Path.Combine(folder, App));
                File.Delete(Path.Combine(folder, Driver));
                Directory.Delete(folder);
            }
            MessageBox.Show(result == 3010 ? "Installed. Restart Windows before using Light Control Room."
                : "Installed. Open Light Control Room from the Start menu.", Title);
            return result;
        }
        catch (Exception e)
        {
            MessageBox.Show(e.Message, Title, MessageBoxButtons.OK, MessageBoxIcon.Error);
            return 1;
        }
    }
}
