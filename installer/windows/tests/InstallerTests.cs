// SPDX-License-Identifier: AGPL-3.0-or-later
// InstallerTests logic <temp>                 small fixtures and a pretend headset
// InstallerTests game <game folder> <zip>     checks and packs a real installation
// InstallerTests find                         lists what is found on this PC
// InstallerTests screens <temp> <png folder>  drives the real window and saves each screen
using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Linq;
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
            public Device(string temp)
            {
                Root = Path.Combine(temp, "device-" + Guid.NewGuid().ToString("N"));
                Directory.CreateDirectory(Path.Combine(Root, "sdcard", "Download"));
                Environment.SetEnvironmentVariable("FAKE_ADB", Root);
                Set("maker", "Oculus"); Set("model", "Quest 3"); Set("freeKb", "50000000"); Set("devices", "Q3 device");
                string apk = Path.Combine(Root, "test.apk"); File.WriteAllText(apk, "apk");
                Installer = new Installer(new Adb(Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "adb.exe")), apk, () => Usb);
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
            Require(outcome.GameCopied && outcome.AccessGranted && outcome.Started && !outcome.KeptNewerVersion, "clean install");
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
                    await Until(() => text("ResultTitle").Contains("on your headset"), "finished");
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
                if (args[0] == "logic") Logic(args[1]);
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
