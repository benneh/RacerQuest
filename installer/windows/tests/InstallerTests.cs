// SPDX-License-Identifier: AGPL-3.0-or-later
// InstallerTests logic <temp>                 small fixtures and a pretend headset
// InstallerTests game <game folder> <zip>     checks and packs a real installation
// InstallerTests find                         lists what is found on this PC
// InstallerTests download <empty folder>       fetches the real latest release from GitHub
// InstallerTests screens <temp> <png folder>  drives the real window and saves each screen
using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Net;
using System.Security.Cryptography;
using System.Text;
using System.Threading;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using System.Windows.Threading;

namespace RacerQuestSetup
{
    static class InstallerTests
    {
        static readonly CancellationToken None = CancellationToken.None;
        static int checks;
        static void Require(bool value, string message)
        {
            ++checks;
            if (!value) throw new Exception("FAIL " + message);
        }

        sealed class Device
        {
            public readonly string Root;
            public UsbState Usb = UsbState.NoHeadset;
            public readonly Installer Installer;
            public bool Offline;
            public Device(string temp)
            {
                Root = Path.Combine(temp, "device-" + Guid.NewGuid().ToString("N"));
                Directory.CreateDirectory(Path.Combine(Root, "sdcard", "Download"));
                Environment.SetEnvironmentVariable("FAKE_ADB", Root);
                Set("maker", "Oculus"); Set("model", "Quest 3"); Set("freeKb", "50000000"); Set("devices", "Q3 device");
                Installer = new Installer(new Adb(Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "adb.exe")), Fetch, () => Usb);
            }
            AppPackage Fetch(string folder, Action<double> progress, CancellationToken cancel)
            {
                if (Offline) throw new SetupException("offline");
                string apk = Path.Combine(Root, "test.apk"); File.WriteAllText(apk, "apk");
                return new AppPackage { Version = "9.8.7", Path = apk };
            }
            public void Set(string name, string value) { File.WriteAllText(Path.Combine(Root, name), value); }
            public string Log { get { return File.Exists(Path.Combine(Root, "log")) ? File.ReadAllText(Path.Combine(Root, "log")) : ""; } }
            public string Zip { get { return Path.Combine(Root, @"sdcard\Download\RacerQuest-game-files.zip"); } }
            public HeadsetState State { get { return Installer.Look(None).State; } }
            public InstallOutcome Install(string game, string work, bool move, CancellationToken cancel)
            {
                return Installer.Install(Installer.Look(None), game, work, z => move, (p, t) => { }, cancel);
            }
        }

        static string Fails<T>(Action action) where T : Exception
        {
            try { action(); } catch (T error) { ++checks; return error.Message; }
            throw new Exception("FAIL expected " + typeof(T).Name);
        }

        /// <summary>Layout only: the program file is a dummy, so packing works but the version check must refuse it.</summary>
        static string MakeGame(string folder, int megabytes)
        {
            Directory.CreateDirectory(Path.Combine(folder, @"data\lev01"));
            foreach (var name in new[] { "modelblock", "textureblock", "splineblock", "spriteblock" })
                File.WriteAllBytes(Path.Combine(folder, @"data\lev01\out_" + name + ".bin"), new byte[64]);
            File.WriteAllBytes(Path.Combine(folder, @"data\sounds.map"), new byte[64]);
            var noise = new byte[megabytes << 20]; new Random(1).NextBytes(noise);
            File.WriteAllBytes(Path.Combine(folder, @"data\noise.znm"), noise);
            File.WriteAllBytes(Path.Combine(folder, "SWEP1RCR.EXE"), new byte[4096]);
            File.WriteAllText(Path.Combine(folder, "unrelated.txt"), "not packed");
            return folder;
        }

        static void Logic(string temp)
        {
            // Finding: escaped library paths, a stale app list, a renamed folder and a second drive.
            string steam = Path.Combine(temp, "Steam"), library = Path.Combine(temp, "Lib rary");
            Directory.CreateDirectory(Path.Combine(steam, "steamapps")); Directory.CreateDirectory(Path.Combine(library, "steamapps"));
            File.WriteAllText(Path.Combine(steam, @"steamapps\libraryfolders.vdf"),
                "\"libraryfolders\"\n{\n\"1\"\n{\n\"path\"\t\t\"" + library.Replace("\\", "\\\\") + "\"\n\"apps\"\n{\n}\n}\n}");
            File.WriteAllText(Path.Combine(library, @"steamapps\appmanifest_808910.acf"), "\"AppState\"\n{\n\"installdir\"\t\t\"Racer Renamed\"\n}");
            string game = MakeGame(Path.Combine(library, @"steamapps\common\Racer Renamed"), 12);
            Require(GameFinder.SteamGameFolders(steam).Contains(game), "Steam library on another drive");
            var copies = GameFinder.Check(new[] {
                new KeyValuePair<string, string>("Steam", game + "\\"), new KeyValuePair<string, string>("GOG", game.ToUpperInvariant()),
                new KeyValuePair<string, string>("GOG", @"C:\not\there"), new KeyValuePair<string, string>("GOG", "bad|path\0") });
            Require(copies.Count == 1 && !copies[0].Usable && copies[0].Problem.Contains("not supported"), "duplicates, missing folders and wrong version");
            File.Delete(Path.Combine(game, @"data\sounds.map"));
            Require(GameFiles.Problem(game).Contains("missing"), "incomplete game");
            File.WriteAllBytes(Path.Combine(game, @"data\sounds.map"), new byte[64]);
            Require(Adb.Quote("a b\\") == "\"a b\\\\\"" && Adb.Quote("say \"hi\"") == "\"say \\\"hi\\\"\"", "Windows quoting");
            Require(Installer.ShellQuote("it's") == "'it'\\''s'", "headset quoting");

            // Every connection state.
            var device = new Device(temp);
            Require(device.State == HeadsetState.Ready && device.Installer.Look(None).InstalledVersion == 0, "ready");
            device.Set("version", "206"); Require(device.Installer.Look(None).InstalledVersion == 206, "installed version");
            device.Set("devices", "Q3 unauthorized"); Require(device.State == HeadsetState.WaitingForAllow, "unauthorized");
            device.Set("devices", "Q3 offline"); Require(device.State == HeadsetState.Reconnect, "offline");
            device.Set("devices", "Q3 device\nQ4 device"); Require(device.State == HeadsetState.Several, "two headsets");
            device.Set("devices", "Q3 device"); device.Set("model", "Quest"); Require(device.State == HeadsetState.Unsupported, "first Quest");
            device.Set("maker", "Google"); device.Set("model", "Pixel 9"); Require(device.State == HeadsetState.Unsupported, "phone");
            device.Set("devices", ""); Require(device.State == HeadsetState.NotConnected, "nothing connected");
            device.Usb = UsbState.HeadsetWithoutDebugging; Require(device.State == HeadsetState.DeveloperModeOff, "developer mode off");
            device.Usb = UsbState.DebuggingWithoutDriver; Require(device.State == HeadsetState.DriverMissing, "no driver");
            device.Usb = UsbState.DebuggingReady; Require(device.State == HeadsetState.Reconnect, "driver present, no answer");

            // A clean install.
            string work = Path.Combine(temp, "work space"); Directory.CreateDirectory(work);
            device = new Device(temp);
            var outcome = device.Install(game, work, false, None);
            Require(outcome.GameCopied && outcome.AccessGranted && outcome.Started && !outcome.KeptNewerVersion && outcome.Version == "9.8.7", "clean install");
            Require(File.ReadAllText(Path.Combine(device.Root, "installed.apk")) == "apk", "installs the downloaded app");
            using (var zip = ZipFile.OpenRead(device.Zip))
            {
                var names = zip.Entries.Select(e => e.FullName).ToList();
                Require(names.Contains("SWEP1RCR.EXE") && names.Contains("data/lev01/out_modelblock.bin") && names.Count == 7, "ZIP holds only the game");
            }
            Require(!File.Exists(device.Zip + ".part") && Directory.GetFiles(work).Length == 0, "no leftovers");
            Require(device.Log.IndexOf("|push|") < device.Log.IndexOf("am start") && device.Log.IndexOf("appops set") < device.Log.IndexOf("am start"), "starts last");
            Require(!device.Log.Contains("uninstall") && !device.Log.Contains("pm clear"), "never uninstalls or clears data");
            device.Installer.RemoveCopiedZip("Q3", None); Require(!File.Exists(device.Zip), "tidy up");

            // Update without the game; access refused; newer version already there.
            device = new Device(temp); device.Set("installFailure", "INSTALL_FAILED_VERSION_DOWNGRADE: older"); device.Set("denyAccess", "1");
            outcome = device.Install(null, work, false, None);
            Require(outcome.KeptNewerVersion && !outcome.GameCopied && !outcome.AccessGranted && !device.Log.Contains("|push|"), "update only");

            // Problems the player can act on.
            device = new Device(temp); device.Set("installFailure", "INSTALL_FAILED_UPDATE_INCOMPATIBLE: signatures");
            Require(Fails<SetupException>(() => device.Install(game, work, false, None)).Contains("erases"), "different signing key");
            Require(!device.Log.Contains("uninstall") && !device.Log.Contains("|push|"), "different key changes nothing");
            device = new Device(temp); device.Set("freeKb", "1000");
            Require(Fails<SetupException>(() => device.Install(game, work, false, None)).Contains("free space"), "headset full");
            Require(!device.Log.Contains("|install|"), "space is checked first");
            device = new Device(temp); device.Set("disconnectAt", "4194304");
            Require(Fails<SetupException>(() => device.Install(game, work, false, None)).Contains("disconnected"), "cable pulled out");
            Require(!File.Exists(device.Zip) && Directory.GetFiles(work).Length == 0, "half a copy is never offered to the app");

            device = new Device(temp) { Offline = true }; device.Set("otherZips", "/sdcard/Download/racer.zip");
            Fails<SetupException>(() => device.Install(game, work, true, None));
            Require(!device.Log.Contains("|install|") && !device.Log.Contains("mv ") && !device.Log.Contains("|push|"), "a failed download leaves the headset alone");

            // Another game ZIP in Downloads.
            device = new Device(temp); device.Set("otherZips", "/sdcard/Download/Ben's racer.zip");
            Fails<OperationCanceledException>(() => device.Install(game, work, false, None));
            Require(!device.Log.Contains("|install|") && !device.Log.Contains("mv "), "declining changes nothing");
            Require(device.Install(game, work, true, None).GameCopied && device.Log.Contains("mv -n '/sdcard/Download/Ben'\\''s racer.zip'"), "older ZIP set aside");

            // Cancel during the copy.
            device = new Device(temp); device.Set("slow", "1500");
            using (var cancel = new CancellationTokenSource())
            {
                var running = device;
                var watch = Task.Run(delegate { while (!running.Log.Contains("|push|")) Thread.Sleep(50); Thread.Sleep(300); cancel.Cancel(); });
                Fails<OperationCanceledException>(() => running.Install(game, work, false, cancel.Token));
                watch.Wait();
            }
            Require(!File.Exists(device.Zip) && !device.Log.Contains("am start") && Directory.GetFiles(work).Length == 0, "cancelled copy");
            Console.WriteLine("PASS logic: " + checks + " checks");
        }

        /// <summary>A pretend GitHub on this PC.</summary>
        sealed class Site : IDisposable
        {
            readonly HttpListener listener = new HttpListener();
            public readonly string Releases;
            public readonly Dictionary<string, byte[]> Files = new Dictionary<string, byte[]>();
            public readonly List<string> Asked = new List<string>();
            public string Tag = "v2.3.4";
            public bool Stall;
            public Site()
            {
                var free = new System.Net.Sockets.TcpListener(IPAddress.Loopback, 0); free.Start();
                int port = ((IPEndPoint)free.LocalEndpoint).Port; free.Stop();
                Releases = "http://localhost:" + port + "/me/app/releases";
                listener.Prefixes.Add("http://localhost:" + port + "/"); listener.Start();
                new Thread(Serve) { IsBackground = true }.Start();
            }
            void Serve()
            {
                try
                {
                    while (true)
                    {
                        var call = listener.GetContext();
                        string path = call.Request.Url.AbsolutePath.Replace("/me/app/releases", "");
                        lock (Asked) Asked.Add(path);
                        byte[] data;
                        if (path == "/latest" && Tag != null) call.Response.Redirect(Releases + "/tag/" + Tag);
                        // GitHub also sends downloads on to another address.
                        else if (path.StartsWith("/download/" + Tag + "/")) call.Response.Redirect(Releases + path.Replace("/download/", "/stored/"));
                        else if (path.StartsWith("/stored/") && Files.TryGetValue(path.Substring(path.LastIndexOf('/') + 1), out data))
                        {
                            call.Response.ContentLength64 = data.Length;
                            if (Stall && path.EndsWith(".apk")) { call.Response.OutputStream.Write(data, 0, 10); call.Response.OutputStream.Flush(); continue; }
                            call.Response.OutputStream.Write(data, 0, data.Length);
                        }
                        else call.Response.StatusCode = 404;
                        call.Response.Close();
                    }
                }
                catch (HttpListenerException) { }
                catch (ObjectDisposedException) { }
            }
            public void Publish(string name, byte[] apk)
            {
                Files.Clear(); Files[name] = apk;
                Files["SHA256SUMS.txt"] = Encoding.UTF8.GetBytes(new string('a', 64) + "  RacerQuest-Setup.exe\r\n" + Hash(apk) + "  " + name + "\r\n" + new string('b', 64) + "  source.zip\r\n");
            }
            public void Dispose() { listener.Close(); }
        }

        static string Hash(byte[] data) { using (var sha = SHA256.Create()) return string.Concat(sha.ComputeHash(data).Select(b => b.ToString("x2"))); }
        static byte[] Join(params byte[][] parts) { return parts.SelectMany(p => p).ToArray(); }
        static byte[] Sized(params byte[][] parts) { var all = Join(parts); return Join(BitConverter.GetBytes(all.Length), all); }

        /// <summary>The outline of a signed APK: contents, signing block, end record.</summary>
        static byte[] FakeApk(byte[] certificate, params uint[] schemes)
        {
            var signer = Sized(Sized(Sized(new byte[8]), Sized(Sized(certificate)), new byte[12]), new byte[8], Sized(new byte[4]));
            var value = Sized(signer);
            var pairs = Join(schemes.Select(id => Join(BitConverter.GetBytes((long)value.Length + 4), BitConverter.GetBytes(id), value)).ToArray());
            var size = BitConverter.GetBytes((long)pairs.Length + 24);
            var body = Join(new byte[100], size, pairs, size, Encoding.ASCII.GetBytes("APK Sig Block 42"));
            return Join(body, BitConverter.GetBytes(0x06054b50), new byte[12], BitConverter.GetBytes(body.Length), new byte[2]);
        }

        static void Releases(string temp)
        {
            Directory.CreateDirectory(temp);
            byte[] mine = { 1, 2, 3 }, other = { 4, 5, 6 };
            const uint v3 = 0xf05368c0, v31 = 0x1b93ad61, padding = 0x42726577;
            using (var site = new Site())
            {
                var source = new ReleaseDownload(site.Releases, Hash(mine));
                Func<AppPackage> fetch = () => source.Fetch(temp, p => { }, None);
                var good = FakeApk(mine, v3, padding);
                site.Publish("RacerQuest-v2.3.4.apk", good);
                double last = 0;
                var package = source.Fetch(temp, p => last = p, None);
                Require(package.Version == "2.3.4" && File.ReadAllBytes(package.Path).SequenceEqual(good) && last == 1, "latest release");
                site.Asked.Clear(); fetch();
                Require(!site.Asked.Any(a => a.EndsWith(".apk")), "trying again reuses the download");
                site.Tag = "v2.4.0"; site.Publish("RacerQuest-v2.4.0.apk", FakeApk(mine, v3));
                Require(fetch().Version == "2.4.0", "a newer release needs no new installer");

                foreach (var bad in new[] { FakeApk(other, v3), FakeApk(mine, padding), FakeApk(mine, v3, v31), FakeApk(mine, v3, v3), new byte[5], new byte[500] })
                {
                    site.Publish("bad.apk", bad);
                    Require(Fails<SetupException>(() => fetch()).Contains("not signed by"), "someone else's app");
                }
                site.Publish("bad.apk", good); site.Files["bad.apk"] = FakeApk(mine, v3);
                Require(Fails<SetupException>(() => fetch()).Contains("damaged"), "damaged download");
                site.Publish("bad.apk", good); site.Files.Remove("bad.apk");
                Require(Fails<SetupException>(() => fetch()).Contains("404"), "missing file");
                site.Files["SHA256SUMS.txt"] = Encoding.UTF8.GetBytes(Hash(good) + "  ../up.apk\n");
                Require(Fails<SetupException>(() => fetch()).Contains("too old"), "unusable list");
                site.Publish("slow.apk", good); site.Stall = true;
                using (var cancel = new CancellationTokenSource(700))
                    Fails<OperationCanceledException>(() => source.Fetch(temp, p => { }, cancel.Token));
                site.Tag = null;
                Require(Fails<SetupException>(() => fetch()).Contains("GitHub"), "no release");
                Require(Directory.GetFiles(temp).Select(Path.GetFileName).OrderBy(n => n).SequenceEqual(new[] { "RacerQuest-v2.3.4.apk", "RacerQuest-v2.4.0.apk" }), "nothing unchecked is kept");
            }
            var gone = new ReleaseDownload("http://localhost:9/releases", "");
            Require(Fails<SetupException>(() => gone.Fetch(temp, p => { }, None)).Contains("internet connection"), "offline");
            Console.WriteLine("PASS releases: " + checks + " checks");
        }

        static void Download(string folder)
        {
            Directory.CreateDirectory(folder);
            var package = new ReleaseDownload(ReleaseDownload.Releases, BuildInfo.Signer).Fetch(folder, p => { }, None);
            Console.WriteLine("PASS downloaded " + package.Version + " to " + package.Path);
        }

        static void Game(string folder, string zip)
        {
            Require(GameFiles.Problem(folder) == null, "supported game: " + GameFiles.Problem(folder));
            var clock = System.Diagnostics.Stopwatch.StartNew();
            GameFiles.Pack(folder, zip, p => { }, None);
            Console.WriteLine("PASS " + folder + ": " + GameFiles.TotalBytes(folder) / 1048576 + " MB packed to " + new FileInfo(zip).Length / 1048576 +
                " MB in " + clock.Elapsed.TotalSeconds.ToString("0.0") + " s");
        }

        static async Task Until(Func<bool> done, string what)
        {
            for (int i = 0; i < 400; ++i) { if (done()) return; await Task.Delay(50); }
            throw new Exception("FAIL timed out: " + what);
        }

        static void Screens(string temp, string images)
        {
            string work = Path.Combine(temp, "ui"); Directory.CreateDirectory(work); Directory.CreateDirectory(images);
            string game = MakeGame(Path.Combine(temp, "game"), 24);
            var device = new Device(temp); device.Set("devices", ""); device.Set("slow", "250");
            var found = new List<GameCopy>();
            var setup = new SetupWindow(device.Installer, work, () => found.ToList(), BuildInfo.Version);
            var window = setup.Window;
            window.WindowStartupLocation = WindowStartupLocation.Manual; window.Left = -4000; window.ShowInTaskbar = false; window.ShowActivated = false;
            setup.AskToMoveOverride = z => true;
            Func<string, string> text = name => ((TextBlock)window.FindName(name)).Text;
            Func<string, Button> button = name => (Button)window.FindName(name);
            Action<Button> click = b => b.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
            Action<string> save = delegate(string name)
            {
                window.UpdateLayout();
                var bitmap = new RenderTargetBitmap((int)window.ActualWidth, (int)window.ActualHeight, 96, 96, PixelFormats.Pbgra32);
                bitmap.Render(window);
                var png = new PngBitmapEncoder(); png.Frames.Add(BitmapFrame.Create(bitmap));
                using (var file = File.Create(Path.Combine(images, name + ".png"))) png.Save(file);
            };
            Exception failure = null;
            window.Loaded += async delegate
            {
                try
                {
                    await Until(() => text("GameTitle") == "Game not found", "no game");
                    Require(!button("InstallButton").IsEnabled, "install needs a game and a headset");
                    save("1-nothing-yet");
                    found.Add(new GameCopy { Store = "Steam", Folder = game });
                    found.Add(new GameCopy { Store = "GOG", Folder = @"C:\GOG Games\STAR WARS Racer" });
                    click(button("RescanButton"));
                    device.Usb = UsbState.HeadsetWithoutDebugging;
                    await Until(() => text("HeadsetTitle").StartsWith("Turn on developer") && text("GameTitle").Contains("Steam"), "developer mode");
                    Require(!button("InstallButton").IsEnabled, "install needs a ready headset");
                    save("2-developer-mode");
                    device.Set("devices", "Q3 unauthorized");
                    await Until(() => text("HeadsetTitle").Contains("Allow"), "allow");
                    save("3-allow");
                    device.Set("version", "206"); device.Set("devices", "Q3 device");
                    await Until(() => button("InstallButton").IsEnabled, "ready");
                    save("4-ready");
                    click(button("InstallButton"));
                    await Until(() => text("WorkTitle").StartsWith("Copying"), "copying");
                    await Task.Delay(1600);
                    Require(((ProgressBar)window.FindName("WorkBar")).Value > 0.4, "copy progress moves");
                    save("5-copying");
                    await Until(() => text("ResultTitle") == "RacerQuest 9.8.7 is on your headset", "finished");
                    save("6-finished");
                    click(button("TidyButton"));
                    await Until(() => text("ResultText").Contains("removed"), "tidied");
                    Require(!File.Exists(device.Zip), "ZIP removed");
                    save("7-tidied");
                }
                catch (Exception error) { failure = error; }
                window.Close();
            };
            new Application().Run(window);
            if (failure != null) throw failure;
            Console.WriteLine("PASS screens: " + checks + " checks");
        }

        [STAThread]
        static int Main(string[] args)
        {
            try
            {
                if (args[0] == "logic") { Releases(Path.Combine(args[1], "releases")); Logic(args[1]); }
                else if (args[0] == "download") Download(args[1]);
                else if (args[0] == "game") Game(args[1], args[2]);
                else if (args[0] == "screens") Screens(args[1], args[2]);
                else if (args[0] == "find")
                {
                    foreach (var copy in GameFinder.Find()) Console.WriteLine(copy.Store + " | " + copy.Folder + " | " + (copy.Problem ?? "OK"));
                    Console.WriteLine("USB: " + UsbProbe.Look());
                }
                return 0;
            }
            catch (Exception error) { Console.WriteLine(error); return 1; }
        }
    }
}
