// SPDX-License-Identifier: AGPL-3.0-or-later
// Finds the player's own game, packs it, and installs RacerQuest over USB.
// C# 5 only: this is compiled by the compiler that ships with Windows.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Management;
using System.Net;
using System.Net.Sockets;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;
using Microsoft.Win32;

namespace RacerQuestSetup
{
    /// <summary>A problem worded for the player.</summary>
    public sealed class SetupException : Exception
    {
        public SetupException(string message) : base(message) { }
    }

    public sealed class GameCopy
    {
        public string Store, Folder, Problem;
        public bool Usable { get { return Problem == null; } }
    }

    public static class GameFinder
    {
        const string Exe = "SWEP1RCR.EXE", SteamAppId = "808910";

        public static List<GameCopy> Find()
        {
            var found = new List<KeyValuePair<string, string>>();
            Try(delegate { AddGog(found); });
            Try(delegate { AddSteam(found); });
            Try(delegate { AddUsualFolders(found); });
            return Check(found);
        }

        /// <summary>Usable copies first. Folders that no longer hold the game are dropped.</summary>
        public static List<GameCopy> Check(IEnumerable<KeyValuePair<string, string>> places)
        {
            var seen = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            var copies = new List<GameCopy>();
            foreach (var place in places)
            {
                string folder;
                try { folder = Path.GetFullPath(place.Value.Trim().Trim('"')).TrimEnd('\\'); }
                catch (Exception) { continue; }
                if (!File.Exists(Path.Combine(folder, Exe)) || !seen.Add(folder)) continue;
                copies.Add(Inspect(place.Key, folder));
            }
            return copies.OrderBy(c => c.Usable ? 0 : 1).ToList();
        }

        public static GameCopy Inspect(string store, string folder)
        {
            return new GameCopy { Store = store, Folder = folder, Problem = GameFiles.Problem(folder) };
        }

        static void Try(Action search)
        {
            // One unreadable registry key or drive must not stop the other searches.
            try { search(); } catch (Exception) { }
        }

        static IEnumerable<string> RegistryValues(RegistryHive hive, string key, string value, bool eachChild)
        {
            var values = new List<string>();
            foreach (var view in new[] { RegistryView.Registry32, RegistryView.Registry64 })
                using (var root = RegistryKey.OpenBaseKey(hive, view))
                using (var parent = root.OpenSubKey(key))
                {
                    if (parent == null) continue;
                    if (!eachChild) { values.Add(parent.GetValue(value) as string); continue; }
                    foreach (var name in parent.GetSubKeyNames())
                        using (var child = parent.OpenSubKey(name))
                            if (child != null) values.Add(child.GetValue(value) as string);
                }
            return values.Where(v => !string.IsNullOrWhiteSpace(v)).Distinct();
        }

        static void AddGog(List<KeyValuePair<string, string>> found)
        {
            foreach (var path in RegistryValues(RegistryHive.LocalMachine, @"SOFTWARE\GOG.com\Games", "path", true))
                found.Add(new KeyValuePair<string, string>("GOG", path));
        }

        static void AddSteam(List<KeyValuePair<string, string>> found)
        {
            var steam = RegistryValues(RegistryHive.CurrentUser, @"Software\Valve\Steam", "SteamPath", false)
                .Concat(RegistryValues(RegistryHive.LocalMachine, @"SOFTWARE\Valve\Steam", "InstallPath", false));
            foreach (var root in steam)
                foreach (var folder in SteamGameFolders(root))
                    found.Add(new KeyValuePair<string, string>("Steam", folder));
        }

        /// <summary>Checks every Steam library. The "apps" list in libraryfolders.vdf can be out of
        /// date, so each library is inspected directly.</summary>
        public static List<string> SteamGameFolders(string steamRoot)
        {
            var libraries = new List<string> { steamRoot };
            foreach (var part in new[] { @"steamapps\libraryfolders.vdf", @"config\libraryfolders.vdf" })
            {
                string file = Path.Combine(steamRoot, part);
                if (File.Exists(file)) libraries.AddRange(VdfValues(File.ReadAllText(file), "path"));
            }
            var folders = new List<string>();
            foreach (var library in libraries)
            {
                string apps = Path.Combine(library, "steamapps");
                string manifest = Path.Combine(apps, "appmanifest_" + SteamAppId + ".acf");
                var names = new List<string>();
                if (File.Exists(manifest)) names.AddRange(VdfValues(File.ReadAllText(manifest), "installdir"));
                names.Add("Star Wars Episode I Racer");
                foreach (var name in names) folders.Add(Path.Combine(apps, "common", name));
            }
            return folders;
        }

        public static IEnumerable<string> VdfValues(string text, string key)
        {
            foreach (Match match in Regex.Matches(text, "\"" + key + "\"\\s+\"((?:[^\"\\\\]|\\\\.)*)\"", RegexOptions.IgnoreCase))
                yield return Regex.Replace(match.Groups[1].Value, @"\\(.)", "$1");
        }

        static void AddUsualFolders(List<KeyValuePair<string, string>> found)
        {
            foreach (var drive in DriveInfo.GetDrives())
            {
                if (drive.DriveType != DriveType.Fixed || !drive.IsReady) continue;
                foreach (var parent in new[] { "GOG Games", @"Games", @"Program Files (x86)\GOG Galaxy\Games", @"Program Files\GOG Galaxy\Games" })
                {
                    string folder = Path.Combine(drive.RootDirectory.FullName, parent);
                    if (!Directory.Exists(folder)) continue;
                    foreach (var child in Directory.GetDirectories(folder))
                        found.Add(new KeyValuePair<string, string>(parent == "Games" ? "This PC" : "GOG", child));
                }
            }
        }
    }

    /// <summary>The same checks as the headset app, made before a long copy starts.
    /// The expected values are generated from GameExecutable.java when the installer is built.</summary>
    public static class GameFiles
    {
        const long FileLimit = 256L * 1024 * 1024;
        const uint ImageBase = 0x400000;
        static readonly string[] Required = {
            @"data\lev01\out_modelblock.bin", @"data\lev01\out_textureblock.bin",
            @"data\lev01\out_splineblock.bin", @"data\lev01\out_spriteblock.bin", @"data\sounds.map" };

        public static string Problem(string folder)
        {
            try
            {
                foreach (var name in Required)
                {
                    var file = new FileInfo(Path.Combine(folder, name));
                    if (!file.Exists || file.Length < 16)
                        return "Some game files are missing. Repair or reinstall the game, then try again.";
                }
                if (!SupportedExecutable(ReadShared(Path.Combine(folder, "SWEP1RCR.EXE"))))
                    return "This version of the game is not supported. RacerQuest needs the GOG or Steam version.";
                return null;
            }
            catch (Exception error)
            {
                return "The game folder could not be read: " + error.Message;
            }
        }

        static byte[] ReadShared(string path)
        {
            using (var input = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete))
            {
                if (input.Length > 32L * 1024 * 1024) return new byte[0];
                var data = new byte[input.Length];
                int at = 0, n;
                while (at < data.Length && (n = input.Read(data, at, data.Length - at)) > 0) at += n;
                return data;
            }
        }

        static bool SupportedExecutable(byte[] image)
        {
            using (var md5 = MD5.Create())
                if (Hex(md5.ComputeHash(image)) == ExpectedGame.GogMd5) return true;
            return Region(image, ExpectedGame.Constants, ExpectedGame.ConstantsEnd) == ExpectedGame.ConstantsSha256 &&
                   Region(image, ExpectedGame.Tables, ExpectedGame.TablesEnd) == ExpectedGame.TablesSha256;
        }

        static string Region(byte[] image, uint from, uint to)
        {
            if (image.Length < 0x40 || BitConverter.ToUInt16(image, 0) != 0x5a4d) return null;
            long pe = BitConverter.ToUInt32(image, 0x3c);
            if (pe + 56 > image.Length || BitConverter.ToUInt32(image, (int)pe) != 0x4550 ||
                BitConverter.ToUInt32(image, (int)pe + 52) != ImageBase) return null;
            int count = BitConverter.ToUInt16(image, (int)pe + 6);
            long sections = pe + 24 + BitConverter.ToUInt16(image, (int)pe + 20);
            long start = from - ImageBase, size = to - from;
            for (int i = 0; i < count; ++i)
            {
                long section = sections + i * 40L;
                if (section + 40 > image.Length) return null;
                long address = BitConverter.ToUInt32(image, (int)section + 12);
                long length = BitConverter.ToUInt32(image, (int)section + 16);
                long raw = BitConverter.ToUInt32(image, (int)section + 20);
                if (start < address || start + size > address + length) continue;
                long offset = raw + start - address;
                if (offset + size > image.Length) return null;
                using (var sha = SHA256.Create()) return Hex(sha.ComputeHash(image, (int)offset, (int)size));
            }
            return null;
        }

        static string Hex(byte[] bytes) { return string.Concat(bytes.Select(b => b.ToString("x2"))); }

        static List<string> Wanted(string folder)
        {
            var files = new List<string> { Path.Combine(folder, "SWEP1RCR.EXE") };
            files.AddRange(Directory.GetFiles(Path.Combine(folder, "data"), "*", SearchOption.AllDirectories));
            return files;
        }

        public static long TotalBytes(string folder) { return Wanted(folder).Sum(f => new FileInfo(f).Length); }

        /// <summary>Packs only the program file and the data folder. The game folder is only read.</summary>
        public static void Pack(string folder, string zipPath, Action<double> progress, CancellationToken cancel)
        {
            folder = Path.GetFullPath(folder).TrimEnd('\\');
            var files = Wanted(folder);
            long total = Math.Max(1, files.Sum(f => new FileInfo(f).Length)), done = 0;
            var buffer = new byte[1 << 20];
            using (var output = new FileStream(zipPath, FileMode.CreateNew, FileAccess.ReadWrite))
            using (var zip = new ZipArchive(output, ZipArchiveMode.Create))
                foreach (var file in files)
                {
                    if (new FileInfo(file).Length > FileLimit)
                        throw new SetupException("The game folder contains an unexpected large file: " + file);
                    var entry = zip.CreateEntry(file.Substring(folder.Length + 1).Replace('\\', '/'), CompressionLevel.Fastest);
                    using (var input = new FileStream(file, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete))
                    using (var packed = entry.Open())
                    {
                        int n;
                        while ((n = input.Read(buffer, 0, buffer.Length)) > 0)
                        {
                            cancel.ThrowIfCancellationRequested();
                            packed.Write(buffer, 0, n);
                            done += n;
                            progress(Math.Min(1, (double)done / total));
                        }
                    }
                }
        }
    }

    public enum UsbState { NoHeadset, HeadsetWithoutDebugging, DebuggingWithoutDriver, DebuggingReady }

    public static class UsbProbe
    {
        /// <summary>Asks Windows what is plugged in, so the player gets the right next step.</summary>
        public static UsbState Look()
        {
            var state = UsbState.NoHeadset;
            using (var search = new ManagementObjectSearcher(
                "SELECT DeviceID, CompatibleID, ConfigManagerErrorCode FROM Win32_PnPEntity WHERE DeviceID LIKE 'USB\\\\VID_2833%'"))
            using (var results = search.Get())
                foreach (ManagementObject device in results)
                    using (device)
                    {
                        var ids = device["CompatibleID"] as string[] ?? new string[0];
                        bool adb = ids.Any(id => id.IndexOf("Class_FF&SubClass_42&Prot_01", StringComparison.OrdinalIgnoreCase) >= 0);
                        var now = !adb ? UsbState.HeadsetWithoutDebugging :
                            Convert.ToInt32(device["ConfigManagerErrorCode"] ?? 0) != 0 ? UsbState.DebuggingWithoutDriver :
                            UsbState.DebuggingReady;
                        if (now > state) state = now;
                    }
            return state;
        }
    }

    public enum HeadsetState { NotConnected, DeveloperModeOff, DriverMissing, Reconnect, WaitingForAllow, Several, Unsupported, Ready }

    public sealed class Headset
    {
        public HeadsetState State;
        public string Serial = "", Model = "";
        public int InstalledVersion; // 0 when RacerQuest is not installed
    }

    public sealed class AdbResult
    {
        public int Exit;
        public string Output;
    }

    public sealed class Adb
    {
        readonly string path;
        readonly bool serverWasRunning;
        public Adb(string path)
        {
            this.path = path;
            serverWasRunning = ServerRunning();
        }

        static bool ServerRunning()
        {
            try { using (var client = new TcpClient()) { client.Connect("127.0.0.1", 5037); return true; } }
            catch (SocketException) { return false; }
        }

        /// <summary>Leaves a server alone when another program, such as SideQuest, started it.</summary>
        public void Close()
        {
            if (serverWasRunning) return;
            try { Run(5000, CancellationToken.None, "kill-server"); } catch (Exception) { }
        }

        public AdbResult Run(int timeout, CancellationToken cancel, params string[] arguments)
        {
            var text = new StringBuilder();
            using (var process = new Process())
            using (var outputEnded = new ManualResetEvent(false))
            using (var errorEnded = new ManualResetEvent(false))
            {
                process.StartInfo = new ProcessStartInfo(path, string.Join(" ", arguments.Select(Quote)))
                {
                    UseShellExecute = false, CreateNoWindow = true,
                    RedirectStandardOutput = true, RedirectStandardError = true,
                    StandardOutputEncoding = Encoding.UTF8, StandardErrorEncoding = Encoding.UTF8,
                    WorkingDirectory = Path.GetDirectoryName(path)
                };
                process.OutputDataReceived += delegate(object s, DataReceivedEventArgs e) { Collect(text, outputEnded, e.Data); };
                process.ErrorDataReceived += delegate(object s, DataReceivedEventArgs e) { Collect(text, errorEnded, e.Data); };
                process.Start();
                process.BeginOutputReadLine();
                process.BeginErrorReadLine();
                var clock = Stopwatch.StartNew();
                while (!process.WaitForExit(100))
                    if (cancel.IsCancellationRequested || clock.ElapsedMilliseconds > timeout)
                    {
                        try { process.Kill(); process.WaitForExit(2000); } catch (Exception) { }
                        cancel.ThrowIfCancellationRequested();
                        throw new SetupException("The headset stopped responding. Unplug the cable, plug it back in and try again.");
                    }
                // A background server can keep the pipes open, so do not wait for them forever.
                outputEnded.WaitOne(1000);
                errorEnded.WaitOne(1000);
                int exit = process.ExitCode;
                process.CancelOutputRead();
                process.CancelErrorRead();
                lock (text) return new AdbResult { Exit = exit, Output = text.ToString() };
            }
        }

        static void Collect(StringBuilder text, ManualResetEvent ended, string line)
        {
            if (line != null) { lock (text) text.AppendLine(line); return; }
            try { ended.Set(); } catch (ObjectDisposedException) { }
        }

        /// <summary>Windows command-line quoting, as parsed by the C runtime.</summary>
        public static string Quote(string value)
        {
            if (value.Length > 0 && value.IndexOfAny(new[] { ' ', '\t', '"' }) < 0) return value;
            var quoted = new StringBuilder("\"");
            int slashes = 0;
            foreach (char c in value)
            {
                if (c == '\\') { ++slashes; continue; }
                quoted.Append('\\', c == '"' ? slashes * 2 + 1 : slashes).Append(c);
                slashes = 0;
            }
            return quoted.Append('\\', slashes * 2).Append('"').ToString();
        }
    }

    public sealed class InstallOutcome
    {
        public bool AccessGranted, Started, KeptNewerVersion, GameCopied;
        public string Version; // the release that was downloaded, such as 1.1.0
    }

    public sealed class AppPackage
    {
        public string Version, Path;
    }

    /// <summary>Fetches the newest published RacerQuest from GitHub. It uses the public release
    /// pages, because GitHub's API refuses a shared internet address after 60 requests an hour.</summary>
    public sealed class ReleaseDownload
    {
        public const string Releases = "https://github.com/benneh/RacerQuest/releases";
        const string List = "SHA256SUMS.txt";
        const long ApkLimit = 512L * 1024 * 1024;

        readonly string releases, signer;
        public ReleaseDownload(string releases, string signer)
        {
            this.releases = releases; this.signer = signer;
            // Older .NET settings leave out the version GitHub requires.
            ServicePointManager.SecurityProtocol |= SecurityProtocolType.Tls12;
        }

        /// <summary>Downloads into the folder, or reuses an unchanged earlier download from it.</summary>
        public AppPackage Fetch(string folder, Action<double> progress, CancellationToken cancel)
        {
            // Settle on one release first, so its files match even if another is published meanwhile.
            string tag = LatestTag(cancel);
            string files = releases + "/download/" + Uri.EscapeDataString(tag) + "/";
            string sums;
            using (var memory = new MemoryStream())
            {
                Download(files + List, memory, 64 * 1024, p => { }, cancel);
                sums = Encoding.UTF8.GetString(memory.ToArray());
            }
            var apks = Regex.Matches(sums, @"^([0-9a-fA-F]{64}) [ *]([A-Za-z0-9][A-Za-z0-9._-]*\.apk)\r?$", RegexOptions.Multiline);
            if (apks.Count != 1)
                throw new SetupException("This RacerQuest Setup is too old for the latest release. Download the newest RacerQuest Setup and try again.");
            string expected = apks[0].Groups[1].Value.ToLowerInvariant(), name = apks[0].Groups[2].Value;

            string path = Path.Combine(folder, name);
            if (!File.Exists(path) || Sha256(path) != expected)
            {
                string part = path + ".part";
                try
                {
                    using (var output = new FileStream(part, FileMode.Create, FileAccess.Write))
                        Download(files + name, output, ApkLimit, progress, cancel);
                    if (Sha256(part) != expected) throw new SetupException("The RacerQuest download was damaged. Try again.");
                    // Android checks the signature itself; this checks whose signature it is.
                    if (ApkSigner.CertificateSha256(part) != signer)
                        throw new SetupException("The downloaded app is not signed by RacerQuest's developer, so it was not installed.");
                    File.Delete(path);
                    File.Move(part, path);
                }
                finally { try { File.Delete(part); } catch (IOException) { } }
            }
            progress(1);
            return new AppPackage { Version = tag.TrimStart('v'), Path = path };
        }

        string LatestTag(CancellationToken cancel)
        {
            string target = "";
            Request(releases + "/latest", false, cancel, delegate(HttpWebResponse response) { target = response.Headers["Location"] ?? ""; });
            var match = Regex.Match(target, @"/releases/tag/([^/?#]+)$");
            if (!match.Success) throw new SetupException("The latest RacerQuest release could not be found on GitHub. Try again later.");
            return Uri.UnescapeDataString(match.Groups[1].Value);
        }

        void Download(string address, Stream output, long limit, Action<double> progress, CancellationToken cancel)
        {
            Request(address, true, cancel, delegate(HttpWebResponse response)
            {
                if (response.ResponseUri.Scheme != new Uri(releases).Scheme) throw new SetupException("The download was redirected to an unsafe address.");
                long total = response.ContentLength, done = 0;
                var buffer = new byte[1 << 16];
                using (var input = response.GetResponseStream())
                {
                    int n;
                    while ((n = input.Read(buffer, 0, buffer.Length)) > 0)
                    {
                        cancel.ThrowIfCancellationRequested();
                        if ((done += n) > limit) throw new SetupException("The RacerQuest download is larger than expected.");
                        output.Write(buffer, 0, n);
                        if (total > 0) progress(Math.Min(1, (double)done / total));
                    }
                }
                if (total >= 0 && done != total) throw new WebException("The connection closed early.");
            });
        }

        static void Request(string address, bool follow, CancellationToken cancel, Action<HttpWebResponse> read)
        {
            cancel.ThrowIfCancellationRequested();
            var request = (HttpWebRequest)WebRequest.Create(address);
            request.UserAgent = "RacerQuest-Setup";
            request.AllowAutoRedirect = follow;
            request.Timeout = request.ReadWriteTimeout = 30000;
            try
            {
                using (cancel.Register(request.Abort))
                using (var response = (HttpWebResponse)request.GetResponse()) read(response);
            }
            catch (Exception error)
            {
                cancel.ThrowIfCancellationRequested();
                var web = error as WebException;
                if (web == null && !(error is IOException && error.InnerException is SocketException)) throw;
                var refused = web == null ? null : web.Response as HttpWebResponse;
                if (refused != null)
                    throw new SetupException("GitHub could not provide RacerQuest right now. Try again later.\n\nDetails: " + (int)refused.StatusCode + " " + address);
                throw new SetupException("RacerQuest could not be downloaded. Check this PC's internet connection and try again.\n\nDetails: " + error.Message);
            }
        }

        static string Sha256(string path)
        {
            using (var input = File.OpenRead(path))
            using (var sha = SHA256.Create()) return string.Concat(sha.ComputeHash(input).Select(b => b.ToString("x2")));
        }
    }

    /// <summary>Reads whose certificate signed an APK (signature scheme 3). Nothing here proves the
    /// signature is valid: Android does that, and refuses the app if it is not.</summary>
    public static class ApkSigner
    {
        const uint Scheme3 = 0xf05368c0, Scheme31 = 0x1b93ad61;

        /// <summary>Null when the APK is not signed by exactly one certificate in the way RacerQuest is.</summary>
        public static string CertificateSha256(string apk)
        {
            try
            {
                byte[] block = SigningBlock(apk), found = null;
                for (long at = 0; at < block.Length; )
                {
                    long size = BitConverter.ToInt64(block, (int)at);
                    if (size < 4 || size > block.Length - at - 8) return null;
                    uint id = BitConverter.ToUInt32(block, (int)at + 8);
                    // Newer Android versions prefer 3.1, so its signer would be the one that counts.
                    if (id == Scheme31 || (id == Scheme3 && found != null)) return null;
                    if (id == Scheme3) found = block.Skip((int)at + 12).Take((int)size - 4).ToArray();
                    at += 8 + size;
                }
                if (found == null) return null;
                var signers = Parts(Parts(found)[0]);
                if (signers.Count != 1) return null;
                var signedData = Parts(Parts(signers[0], 1)[0], 2);
                using (var sha = SHA256.Create())
                    return string.Concat(sha.ComputeHash(Parts(signedData[1])[0]).Select(b => b.ToString("x2")));
            }
            catch (ArgumentException) { return null; }
            catch (IOException) { return null; }
        }

        static byte[] SigningBlock(string apk)
        {
            using (var file = File.OpenRead(apk))
            using (var reader = new BinaryReader(file))
            {
                // RacerQuest APKs have no ZIP comment, so the end record is the last 22 bytes.
                file.Position = Math.Max(0, file.Length - 22);
                if (reader.ReadUInt32() != 0x06054b50) throw new IOException("No end record");
                file.Position += 12;
                long directory = reader.ReadUInt32();
                if (directory < 32 || directory > file.Length) throw new IOException("No signing block");
                file.Position = directory - 24;
                long size = reader.ReadInt64();
                if (Encoding.ASCII.GetString(reader.ReadBytes(16)) != "APK Sig Block 42" || size < 24 || size > directory - 8 || size > 1 << 24)
                    throw new IOException("No signing block");
                file.Position = directory - size;
                return reader.ReadBytes((int)size - 24);
            }
        }

        /// <summary>Splits data into its length-prefixed parts, or only the first few of them.</summary>
        static List<byte[]> Parts(byte[] data, int most = int.MaxValue)
        {
            var parts = new List<byte[]>();
            for (int at = 0; at < data.Length && parts.Count < most; )
            {
                int size = BitConverter.ToInt32(data, at);
                if (size < 0 || size > data.Length - at - 4) throw new ArgumentException("Damaged signing block");
                parts.Add(data.Skip(at + 4).Take(size).ToArray());
                at += 4 + size;
            }
            return parts;
        }
    }

    /// <summary>Supplies the app: work folder, progress from 0 to 1, cancellation.</summary>
    public delegate AppPackage AppSource(string folder, Action<double> progress, CancellationToken cancel);

    public sealed class Installer
    {
        public const string Package = "com.benhacks.racerquest";
        const string Activity = Package + "/org.racerquest.app.MainActivity";
        const string Downloads = "/sdcard/Download";
        public const string HeadsetZip = Downloads + "/RacerQuest-game-files.zip";
        const string PartialZip = HeadsetZip + ".part";
        public const string OlderCopies = "RacerQuest older copies";

        readonly Adb adb;
        readonly AppSource app;
        readonly Func<UsbState> usb;
        public Installer(Adb adb, AppSource app, Func<UsbState> usb)
        {
            this.adb = adb; this.app = app; this.usb = usb;
        }

        public Headset Look(CancellationToken cancel)
        {
            var devices = new List<string[]>();
            foreach (var line in adb.Run(20000, cancel, "devices").Output.Split('\n'))
            {
                var match = Regex.Match(line.Trim(), @"^(\S+)\t(device|unauthorized|offline|authorizing|connecting|recovery|no permissions.*)$");
                if (match.Success) devices.Add(new[] { match.Groups[1].Value, match.Groups[2].Value });
            }
            var ready = new List<Headset>();
            bool other = false;
            foreach (var device in devices.Where(d => d[1] == "device"))
            {
                string about = Shell(device[0], 10000, cancel, "getprop ro.product.manufacturer; getprop ro.product.model").Output;
                var lines = about.Split('\n').Select(l => l.Trim()).Where(l => l != "").ToArray();
                bool quest = lines.Length >= 2 && Regex.IsMatch(lines[0], "^(Oculus|Meta)$", RegexOptions.IgnoreCase);
                // The first Quest lacks the hardware RacerQuest needs.
                if (!quest || lines[1] == "Quest") { other = true; continue; }
                ready.Add(new Headset { State = HeadsetState.Ready, Serial = device[0], Model = lines[1] });
            }
            if (ready.Count == 1)
            {
                var dump = Shell(ready[0].Serial, 15000, cancel, "dumpsys package " + Package + " | grep versionCode").Output;
                var version = Regex.Match(dump, @"versionCode=(\d+)");
                if (version.Success) ready[0].InstalledVersion = int.Parse(version.Groups[1].Value);
                return ready[0];
            }
            if (ready.Count > 1) return new Headset { State = HeadsetState.Several };
            if (devices.Any(d => d[1] == "unauthorized" || d[1] == "authorizing")) return new Headset { State = HeadsetState.WaitingForAllow };
            if (other) return new Headset { State = HeadsetState.Unsupported };
            if (devices.Count > 0) return new Headset { State = HeadsetState.Reconnect };
            switch (usb())
            {
                case UsbState.HeadsetWithoutDebugging: return new Headset { State = HeadsetState.DeveloperModeOff };
                case UsbState.DebuggingWithoutDriver: return new Headset { State = HeadsetState.DriverMissing };
                case UsbState.DebuggingReady: return new Headset { State = HeadsetState.Reconnect };
                default: return new Headset { State = HeadsetState.NotConnected };
            }
        }

        AdbResult Shell(string serial, int timeout, CancellationToken cancel, string command)
        {
            return adb.Run(timeout, cancel, "-s", serial, "shell", command);
        }

        AdbResult MustShell(string serial, CancellationToken cancel, string command, string problem)
        {
            var result = Shell(serial, 30000, cancel, command);
            if (result.Exit != 0) throw Failure(problem, result.Output);
            return result;
        }

        static SetupException Failure(string problem, string output)
        {
            if (Regex.IsMatch(output, "device .*not found|no devices|device offline|unauthorized|protocol fault|closed", RegexOptions.IgnoreCase))
                return new SetupException("The headset was disconnected. Check the cable, wake the headset and try again.");
            return new SetupException(problem + "\n\nDetails: " + output.Trim());
        }

        public static string ShellQuote(string value) { return "'" + value.Replace("'", "'\\''") + "'"; }

        /// <summary>Other game ZIPs in Downloads. The app refuses to guess when it finds more than one.</summary>
        public List<string> OtherGameZips(string serial, CancellationToken cancel)
        {
            var result = Shell(serial, 60000, cancel,
                "for f in " + Downloads + "/*.[zZ][iI][pP]; do [ -f \"$f\" ] && unzip -l \"$f\" 2>/dev/null | grep -qi swep1rcr.exe && echo \"$f\"; done; true");
            return result.Output.Split('\n').Select(l => l.Trim())
                .Where(l => l.StartsWith(Downloads + "/") && l != HeadsetZip).ToList();
        }

        void SetAside(string serial, IEnumerable<string> zips, CancellationToken cancel)
        {
            string folder = Downloads + "/" + OlderCopies;
            foreach (var zip in zips)
                // -n never replaces a file that is already there.
                MustShell(serial, cancel, "mkdir -p " + ShellQuote(folder) + " && mv -n " + ShellQuote(zip) + " " + ShellQuote(folder + "/") +
                    " && [ ! -e " + ShellQuote(zip) + " ]", "An older game ZIP in the headset's Download folder could not be moved.");
        }

        /// <param name="gameFolder">Null updates the app without copying the game.</param>
        /// <param name="moveOlder">Asked only when other game ZIPs are present.</param>
        public InstallOutcome Install(Headset headset, string gameFolder, string workFolder, Func<List<string>, bool> moveOlder,
            Action<double, string> progress, CancellationToken cancel)
        {
            var outcome = new InstallOutcome();
            string serial = headset.Serial;
            progress(0, "Checking the headset");
            if (gameFolder != null)
            {
                long game = GameFiles.TotalBytes(gameFolder);
                // Room for the ZIP, the unpacked game and some working space.
                RequireHeadsetSpace(serial, game * 2 + 300L * 1024 * 1024, cancel);
                var drive = new DriveInfo(Path.GetPathRoot(Path.GetFullPath(workFolder)));
                if (drive.AvailableFreeSpace < game + 100L * 1024 * 1024)
                    throw new SetupException("This PC needs about " + Size(game + 100L * 1024 * 1024) + " of free space on drive " + drive.Name + " while installing.");
            }

            // Before anything on the headset changes, so a failed download leaves it as it was.
            const string downloading = "Downloading the latest RacerQuest";
            progress(0.01, downloading);
            var package = app(workFolder, p => progress(0.01 + 0.07 * p, downloading), cancel);
            outcome.Version = package.Version;

            if (gameFolder != null)
            {
                var older = OtherGameZips(serial, cancel);
                if (older.Count > 0)
                {
                    if (!moveOlder(older)) throw new OperationCanceledException();
                    SetAside(serial, older, cancel);
                }
            }

            progress(0.08, "Installing RacerQuest");
            InstallApk(serial, package.Path, outcome, cancel);
            // The app asks for this same access on first start to find the ZIP in Downloads.
            Shell(serial, 15000, cancel, "appops set --uid " + Package + " MANAGE_EXTERNAL_STORAGE allow");
            outcome.AccessGranted = Regex.IsMatch(
                Shell(serial, 15000, cancel, "appops get " + Package + " MANAGE_EXTERNAL_STORAGE").Output, @"MANAGE_EXTERNAL_STORAGE:\s*allow");

            if (gameFolder != null)
            {
                string zip = Path.Combine(workFolder, "game-" + Guid.NewGuid().ToString("N") + ".zip");
                try
                {
                    GameFiles.Pack(gameFolder, zip, p => progress(0.12 + 0.28 * p, "Preparing your game files"), cancel);
                    CopyZip(serial, zip, progress, cancel);
                    outcome.GameCopied = true;
                }
                finally { try { File.Delete(zip); } catch (IOException) { } }
            }

            progress(0.98, "Starting RacerQuest");
            var start = Shell(serial, 30000, cancel, "am start -n " + Activity);
            outcome.Started = start.Exit == 0 && start.Output.IndexOf("Error", StringComparison.OrdinalIgnoreCase) < 0;
            progress(1, "Finished");
            return outcome;
        }

        void RequireHeadsetSpace(string serial, long needed, CancellationToken cancel)
        {
            var output = Shell(serial, 15000, cancel, "df -k /sdcard").Output;
            var match = Regex.Match(output, @"\s\d+\s+\d+\s+(\d+)\s+\d+%");
            if (match.Success && long.Parse(match.Groups[1].Value) * 1024 < needed)
                throw new SetupException("The headset needs about " + Size(needed) + " of free space. Remove something you no longer use, then try again.");
        }

        public static string Size(long bytes) { return (bytes / 1073741824.0).ToString("0.0") + " GB"; }

        void InstallApk(string serial, string apk, InstallOutcome outcome, CancellationToken cancel)
        {
            var result = adb.Run(180000, cancel, "-s", serial, "install", "-r", apk);
            if (result.Exit == 0 && result.Output.Contains("Success")) return;
            if (result.Output.Contains("INSTALL_FAILED_VERSION_DOWNGRADE")) { outcome.KeptNewerVersion = true; return; }
            if (result.Output.Contains("INSTALL_FAILED_UPDATE_INCOMPATIBLE"))
                // Removing the app would erase saves, so that stays the player's own decision.
                throw new SetupException("The headset has a different build of RacerQuest that cannot be updated by this installer.\n\n" +
                    "Nothing was changed. You can uninstall that build in the headset and run this installer again, but uninstalling erases its saved racers and progress.");
            if (result.Output.Contains("INSTALL_FAILED_INSUFFICIENT_STORAGE"))
                throw new SetupException("The headset is full. Remove something you no longer use, then try again.");
            throw Failure("RacerQuest could not be installed on the headset.", result.Output);
        }

        void CopyZip(string serial, string zip, Action<double, string> progress, CancellationToken cancel)
        {
            const string label = "Copying your game to the headset";
            long total = new FileInfo(zip).Length;
            progress(0.4, label);
            using (var finished = new ManualResetEvent(false))
            {
                // adb only reports progress to a console, so watch the copy grow instead.
                var watcher = new Thread(delegate()
                {
                    while (!finished.WaitOne(1000))
                        try
                        {
                            long size;
                            if (long.TryParse(Shell(serial, 5000, cancel, "stat -c %s " + PartialZip).Output.Trim(), out size))
                                progress(0.4 + 0.56 * Math.Min(1, (double)size / total), label);
                        }
                        catch (Exception) { }
                }) { IsBackground = true };
                AdbResult push;
                try
                {
                    // The app ignores ".part", so it can never import a half-copied file.
                    MustShell(serial, cancel, "rm -f " + PartialZip, "The headset's Download folder is not writable.");
                    watcher.Start();
                    push = adb.Run(30 * 60 * 1000, cancel, "-s", serial, "push", zip, PartialZip);
                }
                catch (Exception)
                {
                    try { Shell(serial, 5000, CancellationToken.None, "rm -f " + PartialZip); } catch (Exception) { }
                    throw;
                }
                finally
                {
                    finished.Set();
                    if (watcher.IsAlive) watcher.Join(7000);
                }
                if (push.Exit != 0) throw Failure("The game files could not be copied.", push.Output);
            }
            var copied = Shell(serial, 15000, cancel, "stat -c %s " + PartialZip).Output.Trim();
            if (copied != total.ToString()) throw new SetupException("The copy did not finish. Check the cable and try again.");
            MustShell(serial, cancel, "mv -f " + PartialZip + " " + HeadsetZip, "The game files could not be saved on the headset.");
        }

        /// <summary>Removes only the ZIP this installer made. The imported game stays.</summary>
        public void RemoveCopiedZip(string serial, CancellationToken cancel)
        {
            MustShell(serial, cancel, "rm -f " + HeadsetZip, "The copied ZIP could not be removed.");
        }
    }
}
