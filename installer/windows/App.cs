// SPDX-License-Identifier: AGPL-3.0-or-later
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Reflection;
using System.Threading;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Markup;
using System.Windows.Media;
using System.Windows.Media.Imaging;

namespace RacerQuestSetup
{
    /// <summary>One window: find the game, find the headset, press Install.</summary>
    public sealed class SetupWindow
    {
        const string DeveloperModeGuide = "https://developers.meta.com/horizon/documentation/android-apps/enable-developer-mode";
        const string DriverPage = "https://developers.meta.com/horizon/downloads/package/oculus-adb-drivers/";
        static readonly Brush Good = new SolidColorBrush(Color.FromRgb(74, 222, 128));
        static readonly Brush Waiting = new SolidColorBrush(Color.FromRgb(251, 191, 36));

        public readonly Window Window;
        readonly Installer installer;
        readonly string workFolder;
        readonly Func<List<GameCopy>> findGames;
        readonly CancellationTokenSource closing = new CancellationTokenSource();
        CancellationTokenSource installing;
        List<GameCopy> games = new List<GameCopy>();
        GameCopy game;
        Headset headset;
        string helpLink, copiedTo;
        bool searching, busy;
        public Task HeadsetLoop, InstallTask;

        T Get<T>(string name) where T : class { return (T)Window.FindName(name); }
        TextBlock Text(string name) { return Get<TextBlock>(name); }
        Button Press(string name) { return Get<Button>(name); }
        static void Show(UIElement element, bool visible) { element.Visibility = visible ? Visibility.Visible : Visibility.Collapsed; }

        public SetupWindow(Installer installer, string workFolder, Func<List<GameCopy>> findGames, string version)
        {
            this.installer = installer; this.workFolder = workFolder; this.findGames = findGames;
            Window = (Window)XamlReader.Load(Resource("MainWindow.xaml"));
            var logo = new BitmapImage();
            logo.BeginInit(); logo.StreamSource = Resource("logo.png"); logo.CacheOption = BitmapCacheOption.OnLoad; logo.EndInit();
            Get<Image>("Logo").Source = logo;
            Text("Footer").Text = "RacerQuest Setup " + version + ". Free, unofficial fan project, not affiliated with Lucasfilm, Disney or Meta. " +
                "You need your own copy of STAR WARS Episode I: Racer. Source code: github.com/benneh/RacerQuest. " +
                "Includes Android Debug Bridge, which uses libusb.";
            Press("BrowseButton").Click += delegate { Browse(); };
            Press("RescanButton").Click += delegate { SearchGames(); };
            Press("HeadsetHelpButton").Click += delegate { Open(helpLink); };
            Press("InstallButton").Click += delegate { StartInstall(); };
            Press("CancelButton").Click += delegate { if (installing != null) installing.Cancel(); };
            Press("RetryButton").Click += delegate { ShowPage("PreparePage"); };
            Press("LicencesButton").Click += delegate { OpenLicences(); };
            Press("CloseButton").Click += delegate { Window.Close(); };
            Press("TidyButton").Click += delegate { Tidy(); };
            Window.Closing += delegate(object s, System.ComponentModel.CancelEventArgs e)
            {
                if (busy && MessageBox.Show(Window, "RacerQuest is still being installed. Stop and close?", "RacerQuest Setup",
                        MessageBoxButton.YesNo, MessageBoxImage.Warning, MessageBoxResult.No) != MessageBoxResult.Yes) { e.Cancel = true; return; }
                closing.Cancel();
                if (installing != null) installing.Cancel();
            };
            ShowHeadset(new Headset { State = HeadsetState.NotConnected });
            Window.Loaded += delegate { SearchGames(); HeadsetLoop = WatchHeadset(); };
        }

        public static Stream Resource(string name)
        {
            var stream = Assembly.GetExecutingAssembly().GetManifestResourceStream(name);
            if (stream == null) throw new InvalidOperationException("Missing resource " + name);
            return stream;
        }

        static void Open(string link) { Process.Start(new ProcessStartInfo(link) { UseShellExecute = true }); }

        void OpenLicences()
        {
            foreach (var name in new[] { "LICENSE-RacerQuest.txt", "NOTICE-adb.txt", "THIRD-PARTY.txt" })
                Process.Start("notepad.exe", "\"" + Path.Combine(workFolder, name) + "\"");
        }

        void ShowPage(string page)
        {
            foreach (var name in new[] { "PreparePage", "WorkPage", "ResultPage" }) Show(Get<FrameworkElement>(name), name == page);
        }

        // ---- Game ----

        async void SearchGames()
        {
            if (searching) return;
            searching = true;
            Mark("GameMark", false);
            Text("GameTitle").Text = "Looking for the game on this PC...";
            Text("GameText").Text = "";
            try { games = await Task.Run(findGames); }
            finally { searching = false; }
            game = games.Count > 0 && games[0].Usable ? games[0] : null;
            ShowGames();
        }

        void ShowGames()
        {
            var choices = Get<StackPanel>("GameChoices");
            choices.Children.Clear();
            Mark("GameMark", game != null);
            if (game != null)
            {
                Text("GameTitle").Text = "Game found" + (game.Store == "GOG" || game.Store == "Steam" ? " (" + game.Store + " version)" : "");
                Text("GameText").Text = game.Folder;
            }
            else if (games.Count > 0)
            {
                Text("GameTitle").Text = "This copy of the game can't be used";
                Text("GameText").Text = games[0].Folder + "\n" + games[0].Problem;
            }
            else
            {
                Text("GameTitle").Text = "Game not found";
                Text("GameText").Text = "Install STAR WARS Episode I: Racer from GOG or Steam on this PC, then click Look again. " +
                    "If it is already installed, click Choose the game myself and pick SWEP1RCR.EXE in its folder.";
            }
            var usable = games.FindAll(g => g.Usable);
            if (usable.Count > 1)
                foreach (var copy in usable)
                {
                    var chosen = copy;
                    var option = new RadioButton { Content = "Use the " + copy.Store + " copy", IsChecked = copy == game, Foreground = Window.Foreground, Margin = new Thickness(0, 2, 0, 2) };
                    option.Checked += delegate { game = chosen; ShowGames(); };
                    choices.Children.Add(option);
                }
            Show(Press("RescanButton"), game == null);
            UpdateInstall();
        }

        void Browse()
        {
            var dialog = new Microsoft.Win32.OpenFileDialog { Title = "Find SWEP1RCR.EXE in the game's folder", Filter = "Episode I Racer (SWEP1RCR.EXE)|SWEP1RCR.EXE" };
            if (dialog.ShowDialog(Window) != true) return;
            var copy = GameFinder.Inspect("chosen", Path.GetDirectoryName(dialog.FileName));
            games.RemoveAll(g => string.Equals(g.Folder, copy.Folder, StringComparison.OrdinalIgnoreCase));
            games.Insert(0, copy);
            game = copy.Usable ? copy : null;
            ShowGames();
        }

        // ---- Headset ----

        async Task WatchHeadset()
        {
            while (!closing.IsCancellationRequested)
            {
                if (!busy)
                {
                    Headset now;
                    try { now = await Task.Run(() => installer.Look(closing.Token)); }
                    catch (OperationCanceledException) { return; }
                    catch (Exception) { now = new Headset { State = HeadsetState.Reconnect }; }
                    if (!busy) ShowHeadset(now);
                }
                try { await Task.Delay(2000, closing.Token); } catch (OperationCanceledException) { return; }
            }
        }

        void ShowHeadset(Headset now)
        {
            headset = now;
            string title, text; helpLink = null;
            switch (now.State)
            {
                case HeadsetState.Ready:
                    title = "Meta " + now.Model + " connected";
                    text = now.InstalledVersion > 0 ? "RacerQuest is already on this headset. It will be updated and your saved racers are kept." : "Ready to install.";
                    break;
                case HeadsetState.WaitingForAllow:
                    title = "Put on your headset and choose Allow";
                    text = "The headset is asking whether to allow USB debugging. Tick \"Always allow from this computer\", then choose Allow. " +
                        "If you don't see the question, unplug the cable and plug it back in.";
                    break;
                case HeadsetState.DeveloperModeOff:
                    title = "Turn on developer mode";
                    text = "Your headset is plugged in, but it only accepts apps like this one in developer mode. You do this once:\n" +
                        "1. Click Show me how, sign in with your Meta account and verify it as a developer. It's free.\n" +
                        "2. In the Meta Horizon app on your phone, tap the headset icon, choose your headset, then Headset Settings, then Developer Mode, and switch it on.\n" +
                        "3. Restart the headset and plug it back in.\n" +
                        "Already on? Put on the headset and accept any message about USB.";
                    helpLink = DeveloperModeGuide;
                    break;
                case HeadsetState.DriverMissing:
                    title = "Windows needs Meta's headset driver";
                    text = "Click Show me how to open Meta's driver page. Download the ZIP and unpack it, right-click android_winusb.inf, choose Install, then plug the headset back in.";
                    helpLink = DriverPage;
                    break;
                case HeadsetState.Reconnect:
                    title = "Unplug the headset and plug it back in";
                    text = "The headset is there but isn't answering. Make sure it is switched on and awake.";
                    break;
                case HeadsetState.Several:
                    title = "More than one headset is connected";
                    text = "Unplug all but the one you want to use.";
                    break;
                case HeadsetState.Unsupported:
                    title = "This device isn't supported";
                    text = "RacerQuest needs a Meta Quest 2, Quest Pro, Quest 3 or Quest 3S. Unplug other Android devices.";
                    break;
                default:
                    title = "Connect your headset";
                    text = "Switch on your Quest and plug it into this PC with a USB cable. Some charging cables carry power only, so try another cable if nothing happens.";
                    break;
            }
            bool ready = now.State == HeadsetState.Ready;
            Mark("HeadsetMark", ready);
            if (Text("HeadsetTitle").Text != title) Text("HeadsetTitle").Text = title;
            Text("HeadsetText").Text = text;
            Show(Press("HeadsetHelpButton"), helpLink != null);
            Show(Get<CheckBox>("CopyGame"), ready && now.InstalledVersion > 0);
            UpdateInstall();
        }

        void Mark(string name, bool good)
        {
            Text(name).Text = good ? "\u2713" : "\u25CB";
            Text(name).Foreground = good ? Good : Waiting;
        }

        void UpdateInstall()
        {
            Press("InstallButton").IsEnabled = !busy && game != null && headset != null && headset.State == HeadsetState.Ready;
        }

        // ---- Install ----

        public void StartInstall() { InstallTask = InstallNow(); }

        async Task InstallNow()
        {
            if (busy || game == null || headset.State != HeadsetState.Ready) return;
            var target = headset;
            string folder = target.InstalledVersion > 0 && Get<CheckBox>("CopyGame").IsChecked != true ? null : game.Folder;
            busy = true;
            installing = new CancellationTokenSource();
            var token = installing.Token;
            Press("CancelButton").IsEnabled = true;
            Get<ProgressBar>("WorkBar").Value = 0;
            Text("WorkTitle").Text = "Getting ready";
            ShowPage("WorkPage");
            Action<double, string> progress = delegate(double part, string label)
            {
                Window.Dispatcher.BeginInvoke(new Action(delegate
                {
                    Get<ProgressBar>("WorkBar").Value = part;
                    if (Text("WorkTitle").Text != label) Text("WorkTitle").Text = label;
                }));
            };
            Func<List<string>, bool> moveOlder = zips => (bool)Window.Dispatcher.Invoke(new Func<bool>(() => AskToMove(zips)));
            try
            {
                var outcome = await Task.Run(() => installer.Install(target, folder, workFolder, moveOlder, progress, token));
                copiedTo = outcome.GameCopied ? target.Serial : null;
                ShowFinished(outcome);
            }
            catch (OperationCanceledException) { ShowProblem("Installation stopped", "You can start again whenever you like."); }
            catch (SetupException error) { ShowProblem("That didn't work", error.Message); }
            catch (Exception error) { ShowProblem("That didn't work", "Something unexpected happened.\n\nDetails: " + error.Message); }
            finally { busy = false; installing = null; UpdateInstall(); }
        }

        public Func<List<string>, bool> AskToMoveOverride;
        bool AskToMove(List<string> zips)
        {
            if (AskToMoveOverride != null) return AskToMoveOverride(zips);
            var names = zips.ConvertAll(z => z.Substring(z.LastIndexOf('/') + 1));
            return MessageBox.Show(Window, "The headset's Download folder already has another copy of the game:\n\n" + string.Join("\n", names) +
                "\n\nRacerQuest needs to see only one. Move it into a folder named \"" + Installer.OlderCopies + "\"? Nothing is deleted.",
                "RacerQuest Setup", MessageBoxButton.OKCancel, MessageBoxImage.Question) == MessageBoxResult.OK;
        }

        void ShowFinished(InstallOutcome outcome)
        {
            var steps = new List<string>();
            if (outcome.Started) steps.Add("Put on your headset. RacerQuest should be open.");
            else steps.Add("Put on your headset, open your app library, choose Unknown Sources and start RacerQuest.");
            if (outcome.GameCopied)
                steps.Add(outcome.AccessGranted
                    ? "The first start unpacks the game by itself. That can take a minute or two."
                    : "Choose Set up game from Downloads, allow file access, then return to the game.");
            if (outcome.GameCopied) steps.Add("When you see the game's title screen, click the button below to remove the copied ZIP from the headset. The game stays.");
            for (int i = 0; i < steps.Count; ++i) steps[i] = (i + 1) + ". " + steps[i];
            if (outcome.KeptNewerVersion) steps.Add("The headset already had a newer RacerQuest, so that version was kept.");
            Result(true, "RacerQuest " + (outcome.KeptNewerVersion ? "" : outcome.Version + " ") + "is on your headset", string.Join("\n", steps));
            Show(Press("TidyButton"), outcome.GameCopied);
            Press("TidyButton").IsEnabled = true;
        }

        void ShowProblem(string title, string text)
        {
            Result(false, title, text);
            Show(Press("TidyButton"), false);
        }

        void Result(bool good, string title, string text)
        {
            Text("ResultMark").Text = good ? "\u2713" : "!";
            Text("ResultMark").Foreground = good ? Good : Waiting;
            Text("ResultTitle").Text = title;
            Text("ResultText").Text = text;
            Show(Press("RetryButton"), !good);
            ShowPage("ResultPage");
        }

        async void Tidy()
        {
            Press("TidyButton").IsEnabled = false;
            string serial = copiedTo;
            try
            {
                await Task.Run(() => installer.RemoveCopiedZip(serial, closing.Token));
                Show(Press("TidyButton"), false);
                Text("ResultText").Text = "The copied ZIP has been removed from the headset. You can unplug it now. Have fun!";
            }
            catch (OperationCanceledException) { }
            catch (Exception)
            {
                Press("TidyButton").IsEnabled = true;
                Text("ResultText").Text = "The headset isn't connected. Plug it back in and wake it, then click the button again.";
            }
        }
    }

    public static class Program
    {
        [STAThread]
        public static int Main()
        {
            string folder = Path.Combine(Path.GetTempPath(), "RacerQuestSetup-" + Guid.NewGuid().ToString("N"));
            Adb adb = null;
            SetupWindow setup = null;
            try
            {
                Directory.CreateDirectory(folder);
                using (var payload = new ZipArchive(SetupWindow.Resource("payload.zip"))) payload.ExtractToDirectory(folder);
                adb = new Adb(Path.Combine(folder, "adb.exe"));
                var installer = new Installer(adb, new ReleaseDownload(ReleaseDownload.Releases, BuildInfo.Signer).Fetch, UsbProbe.Look);
                setup = new SetupWindow(installer, folder, GameFinder.Find, BuildInfo.Version);
                new Application().Run(setup.Window);
                return 0;
            }
            catch (Exception error)
            {
                MessageBox.Show("RacerQuest Setup could not start.\n\n" + error.Message, "RacerQuest Setup", MessageBoxButton.OK, MessageBoxImage.Error);
                return 1;
            }
            finally
            {
                // Let a cancelled copy release its files before the folder is removed.
                if (setup != null && setup.InstallTask != null) Thread.Sleep(1500);
                if (adb != null) adb.Close();
                for (int i = 0; i < 5 && Directory.Exists(folder); ++i)
                    try { Directory.Delete(folder, true); } catch (Exception) { Thread.Sleep(400); }
            }
        }
    }
}
