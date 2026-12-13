// SPDX-License-Identifier: GPL-2.0-or-later
// Build with the Windows .NET Framework C# compiler. No elevated permissions needed.
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using System.Web.Script.Serialization;
using System.Windows.Forms;
using System.Drawing;
using System.Reflection;

public class PackageFile { public string path; public string sha256; }
public class PackageManifest {
    public int schema;
    public string release;
    public string folderName;
    public string upstreamCommit;
    public string engineRevision;
    public string[] requiredGameFiles;
    public PackageFile[] files;
}
public static class BroodInstaller {
    static string CreateShortcut(string destination, string desktop) {
        Directory.CreateDirectory(desktop);
        string link = Path.Combine(desktop, "Brood Swarm v26.lnk");
        int suffix = 2;
        while (File.Exists(link)) link = Path.Combine(desktop, "Brood Swarm v26 (" + suffix++ + ").lnk");
        Type shellType = Type.GetTypeFromProgID("WScript.Shell", true);
        object shell = Activator.CreateInstance(shellType);
        object shortcut = shellType.InvokeMember("CreateShortcut", BindingFlags.InvokeMethod, null, shell, new object[] { link });
        Type t = shortcut.GetType();
        foreach (var pair in new [] {
            new [] { "TargetPath", Path.Combine(destination, "Launch-Brood-Standalone.cmd") },
            new [] { "WorkingDirectory", destination },
            new [] { "IconLocation", Path.Combine(destination, "s25client.exe") + ",0" },
            new [] { "Description", "Play Brood Swarm release 19" } })
            t.InvokeMember(pair[0], BindingFlags.SetProperty, null, shortcut, new object[] { pair[1] });
        t.InvokeMember("Save", BindingFlags.InvokeMethod, null, shortcut, null);
        System.Runtime.InteropServices.Marshal.FinalReleaseComObject(shortcut);
        System.Runtime.InteropServices.Marshal.FinalReleaseComObject(shell);
        return link;
    }
    static bool ChooseFolders(string defaultDestination, out string source, out string destination, out bool shortcut) {
        Application.EnableVisualStyles();
        using (var form = new Form()) {
            form.Text = "Install Brood Swarm v26";
            form.ClientSize = new Size(700, 390);
            form.FormBorderStyle = FormBorderStyle.FixedDialog;
            form.MaximizeBox = false; form.MinimizeBox = false; form.StartPosition = FormStartPosition.CenterScreen;
            form.AutoScaleMode = AutoScaleMode.Dpi;
            var sourceBox = new TextBox { Left=24, Top=88, Width=540 };
            var destinationBox = new TextBox { Left=24, Top=210, Width=540, Text=defaultDestination };
            form.Controls.Add(new Label { Left=24, Top=20, Width=650, Height=24, Text="1. SOURCE — your existing RTTR / Settlers II installation" });
            form.Controls.Add(new Label { Left=24, Top=48, Width=650, Height=36, Text="We copy the original DATA and GFX from here. This folder and its saves stay unchanged." });
            form.Controls.Add(sourceBox);
            var sourceBrowse = new Button { Left=576, Top=86, Width=100, Text="Browse…" };
            sourceBrowse.Click += delegate { using(var d=new FolderBrowserDialog()) { d.Description="SOURCE: choose your existing RTTR / Settlers II folder (DATA and GFX)."; d.ShowNewFolderButton=false; if(d.ShowDialog(form)==DialogResult.OK) sourceBox.Text=d.SelectedPath; } };
            form.Controls.Add(sourceBrowse);
            form.Controls.Add(new Label { Left=24, Top=140, Width=650, Height=24, Text="2. DESTINATION — where the NEW Brood game will be installed" });
            form.Controls.Add(new Label { Left=24, Top=168, Width=650, Height=36, Text="Enter a new folder, or choose its parent with Browse. Browse adds a Brood-v26 subfolder." });
            form.Controls.Add(destinationBox);
            var destBrowse = new Button { Left=576, Top=208, Width=100, Text="Browse…" };
            destBrowse.Click += delegate { using(var d=new FolderBrowserDialog()) { d.Description="DESTINATION parent: Brood-v26 will be created inside the folder you select."; if(d.ShowDialog(form)==DialogResult.OK) destinationBox.Text=Path.Combine(d.SelectedPath,"Brood-v26"); } };
            form.Controls.Add(destBrowse);
            var desktop = new CheckBox { Left=24, Top=260, Width=650, Text="Create a desktop shortcut: Brood Swarm v26", Checked=true };
            form.Controls.Add(desktop);
            var install = new Button { Left=446, Top=330, Width=110, Text="Install" };
            install.Click += delegate {
                if(String.IsNullOrWhiteSpace(sourceBox.Text) || String.IsNullOrWhiteSpace(destinationBox.Text)) { MessageBox.Show(form,"Choose both the source and destination folders."); return; }
                if(Directory.Exists(destinationBox.Text) || File.Exists(destinationBox.Text)) { MessageBox.Show(form,"The destination already exists. Enter a NEW folder name. Your existing installation will not be overwritten."); return; }
                form.DialogResult=DialogResult.OK; form.Close();
            };
            form.Controls.Add(install);
            var cancel=new Button { Left=566, Top=330, Width=110, Text="Cancel", DialogResult=DialogResult.Cancel };
            form.Controls.Add(cancel); form.CancelButton=cancel; form.AcceptButton=install;
            bool accepted=form.ShowDialog()==DialogResult.OK;
            source=sourceBox.Text.Trim().Trim('"'); destination=destinationBox.Text.Trim().Trim('"'); shortcut=desktop.Checked;
            return accepted;
        }
    }
    static readonly JavaScriptSerializer Json = new JavaScriptSerializer { MaxJsonLength = 64 * 1024 * 1024 };
    static string Full(string path) { return Path.GetFullPath(path).TrimEnd(Path.DirectorySeparatorChar); }
    static bool Inside(string path, string root) {
        return path.Equals(root, StringComparison.OrdinalIgnoreCase) || path.StartsWith(root + Path.DirectorySeparatorChar, StringComparison.OrdinalIgnoreCase);
    }
    static string Hash(string path) {
        using (var input = File.OpenRead(path)) using (var sha = SHA256.Create())
            return BitConverter.ToString(sha.ComputeHash(input)).Replace("-", "").ToLowerInvariant();
    }
    static string SafeJoin(string root, string relative) {
        if (String.IsNullOrWhiteSpace(relative) || Path.IsPathRooted(relative) || relative.Contains(':') || relative.Split('/', '\\').Any(s => s == ".."))
            throw new InvalidDataException("Unsafe package path: " + relative);
        string path = Full(Path.Combine(root, relative.Replace('/', Path.DirectorySeparatorChar)));
        if (!Inside(path, root) || path.Equals(root, StringComparison.OrdinalIgnoreCase))
            throw new InvalidDataException("Path escapes the package: " + relative);
        return path;
    }
    static List<string> RegularFiles(string root) {
        var files = new List<string>();
        var pending = new Stack<string>(); pending.Push(root);
        while (pending.Count > 0) {
            var dir = pending.Pop();
            if ((File.GetAttributes(dir) & FileAttributes.ReparsePoint) != 0)
                throw new IOException("Linked folders are unsupported; select a regular copy: " + dir);
            foreach (var entry in Directory.EnumerateFileSystemEntries(dir)) {
                var attr = File.GetAttributes(entry);
                if ((attr & FileAttributes.ReparsePoint) != 0) throw new IOException("Linked data is unsupported: " + entry);
                if ((attr & FileAttributes.Directory) != 0) pending.Push(entry); else files.Add(entry);
            }
        }
        return files;
    }
    static void Copy(string source, string target) {
        Directory.CreateDirectory(Path.GetDirectoryName(target));
        File.Copy(source, target, false);
    }
    [STAThread]
    public static int Main(string[] args) {
        bool interactive = args.Length == 0;
        string stage = null;
        try {
            string source = null, destination = null;
            bool desktopShortcut = true;
            string shortcutDirectory = Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory);
            for (int i = 0; i < args.Length; i++) {
                if (args[i] == "--source" && i + 1 < args.Length) source = args[++i];
                else if (args[i] == "--destination" && i + 1 < args.Length) destination = args[++i];
                else if (args[i] == "--no-shortcut") desktopShortcut = false;
                else if (args[i] == "--shortcut-directory" && i + 1 < args.Length) shortcutDirectory = args[++i];
                else throw new ArgumentException("Usage: Install-Brood.exe --source <RTTR or S2 folder> [--destination <new folder>]");
            }
            if (!Environment.Is64BitOperatingSystem) throw new PlatformNotSupportedException("This release requires 64-bit Windows.");
            string packageRoot = Full(AppDomain.CurrentDomain.BaseDirectory);
            string payload = Full(Path.Combine(packageRoot, "payload"));
            var manifest = Json.Deserialize<PackageManifest>(File.ReadAllText(Path.Combine(packageRoot, "package-manifest.json"), Encoding.UTF8));
            if (manifest == null || manifest.schema != 1 || manifest.files == null || manifest.files.Length == 0 || manifest.requiredGameFiles == null)
                throw new InvalidDataException("Invalid package manifest.");
            Console.WriteLine("Brood Swarm " + manifest.release + " - separate installation");
            if (interactive && !ChooseFolders(Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "BroodSwarm", manifest.folderName), out source, out destination, out desktopShortcut)) return 0;
            if (String.IsNullOrEmpty(source)) throw new ArgumentException("--source is required.");
            source = Full(source);
            string gameData = new [] { source, Path.Combine(source, "S2") }.FirstOrDefault(p => Directory.Exists(Path.Combine(p, "DATA")) && Directory.Exists(Path.Combine(p, "GFX")));
            if (gameData == null) throw new DirectoryNotFoundException("No DATA and GFX folders found. Select a working RTTR installation with Settlers II Gold data, or the original game folder.");
            gameData = Full(gameData);
            foreach (var relative in manifest.requiredGameFiles) {
                var file = SafeJoin(gameData, relative);
                if (!File.Exists(file) || new FileInfo(file).Length == 0) throw new FileNotFoundException("Required Settlers II file is missing or empty: " + relative);
            }
            if (String.IsNullOrEmpty(destination)) {
                destination = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "BroodSwarm", manifest.folderName);
            }
            destination = Full(destination);
            Console.WriteLine("SOURCE (read only): " + gameData);
            Console.WriteLine("DESTINATION (new game): " + destination);
            if (Directory.Exists(destination) || File.Exists(destination)) throw new IOException("Destination already exists. Choose a new folder; existing installations and saves are never overwritten: " + destination);
            if (Inside(destination, gameData) || Inside(destination, packageRoot)) throw new IOException("Choose a destination outside the source game and installer package.");
            Console.WriteLine("Checking package integrity...");
            var actualPayload = RegularFiles(payload);
            if (actualPayload.Count != manifest.files.Length) throw new InvalidDataException("Payload file count does not match the manifest.");
            var seen = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            foreach (var entry in manifest.files) {
                string file = SafeJoin(payload, entry.path);
                if (!seen.Add(file)) throw new InvalidDataException("Duplicate payload path.");
                if (!File.Exists(file) || !Hash(file).Equals(entry.sha256, StringComparison.OrdinalIgnoreCase)) throw new InvalidDataException("Package file damaged or missing: " + entry.path);
            }
            var originalFiles = new List<string>();
            foreach (var name in new [] { "DATA", "GFX", "WORLDS" }) {
                string folder = Path.Combine(gameData, name);
                if (Directory.Exists(folder)) originalFiles.AddRange(RegularFiles(folder));
            }
            Directory.CreateDirectory(Path.GetDirectoryName(destination));
            stage = destination + ".installing-" + Guid.NewGuid().ToString("N");
            Directory.CreateDirectory(stage);
            Console.WriteLine("Copying Brood engine and artwork...");
            foreach (var entry in manifest.files) Copy(SafeJoin(payload, entry.path), SafeJoin(stage, entry.path));
            Console.WriteLine("Importing your original game data...");
            var imported = new List<PackageFile>();
            foreach (var input in originalFiles) {
                string relative = input.Substring(gameData.Length + 1);
                string output = SafeJoin(stage, relative);
                Copy(input, output);
                string sha = Hash(input);
                if (Hash(output) != sha) throw new IOException("Copied game data failed verification: " + relative);
                imported.Add(new PackageFile { path = relative, sha256 = sha });
            }
            Console.WriteLine("Verifying the installed release...");
            foreach (var entry in manifest.files)
                if (!Hash(SafeJoin(stage, entry.path)).Equals(entry.sha256, StringComparison.OrdinalIgnoreCase)) throw new IOException("Installed file failed verification: " + entry.path);
            var record = new { release = manifest.release, upstreamCommit = manifest.upstreamCommit, engineRevision = manifest.engineRevision,
                packageFiles = manifest.files.Length, importedFiles = imported, sourceData = gameData, installedUtc = DateTime.UtcNow.ToString("o") };
            File.WriteAllText(Path.Combine(stage, "BROOD-INSTALL.json"), Json.Serialize(record), Encoding.UTF8);
            // A scanner can briefly hold the just-verified executable during the final rename.
            // Retry the same atomic move; never replace a destination created by somebody else.
            for (int attempt = 0; ; ++attempt)
            {
                try { Directory.Move(stage, destination); break; }
                catch (System.IO.IOException)
                {
                    if (attempt >= 9 || Directory.Exists(destination)) throw;
                    System.Threading.Thread.Sleep(200);
                }
                catch (UnauthorizedAccessException)
                {
                    if (attempt >= 9 || Directory.Exists(destination)) throw;
                    System.Threading.Thread.Sleep(200);
                }
            }
            stage = null;
            Console.WriteLine("Installed successfully: " + destination);
            Console.WriteLine("Open that folder and run Launch-Brood-Standalone.cmd.");
            Console.WriteLine("All multiplayer participants need this same release.");
            string shortcutMessage = "Desktop shortcut was not requested.";
            if(desktopShortcut) {
                try { shortcutMessage = "Desktop shortcut: " + CreateShortcut(destination, shortcutDirectory); }
                catch(Exception e) { shortcutMessage = "Game installed, but the desktop shortcut could not be created: " + e.Message + "\nUse Launch-Brood-Standalone.cmd in the installed folder."; }
            }
            Console.WriteLine(shortcutMessage);
            if (interactive) MessageBox.Show("Brood installed successfully in:\n\n" + destination + "\n\n" + shortcutMessage, "Brood installation complete", MessageBoxButtons.OK, MessageBoxIcon.Information);
            return 0;
        } catch (Exception error) {
            Console.Error.WriteLine("Installation stopped: " + error.Message);
            if (stage != null) Console.Error.WriteLine("Incomplete files were retained for diagnosis at: " + stage);
            if (interactive) MessageBox.Show(error.Message + (stage == null ? "" : "\nIncomplete files: " + stage), "Brood installation stopped", MessageBoxButtons.OK, MessageBoxIcon.Error);
            return 1;
        }
    }
}
