// SPDX-License-Identifier: AGPL-3.0-or-later
// Stands in for adb.exe and a headset. State lives in the folder named by FAKE_ADB.
using System;
using System.IO;
using System.Linq;
using System.Text;
using System.Threading;

static class FakeAdb
{
    static string root;
    static string Setting(string name)
    {
        string file = Path.Combine(root, name);
        return File.Exists(file) ? File.ReadAllText(file).Trim() : "";
    }
    static string Local(string remote) { return Path.Combine(root, "sdcard", remote.Replace("/sdcard/", "").Replace('/', '\\')); }

    static int Main(string[] args)
    {
        root = Environment.GetEnvironmentVariable("FAKE_ADB");
        Console.OutputEncoding = new UTF8Encoding(false);
        for (int i = 0; ; ++i)
            try { File.AppendAllText(Path.Combine(root, "log"), string.Join("|", args) + "\n"); break; }
            catch (IOException) { if (i > 50) throw; Thread.Sleep(10); }
        if (args[0] == "kill-server") return 0;
        if (args[0] == "devices") { Console.WriteLine("List of devices attached\n" + Setting("devices").Replace(" ", "\t")); return 0; }
        if (args[0] != "-s" || !Setting("devices").Contains(args[1] + " device")) { Console.Error.WriteLine("adb: device 'X' not found"); return 1; }
        switch (args[2])
        {
            case "install":
                string failure = Setting("installFailure");
                if (failure != "") { Console.Error.WriteLine("adb: failed to install: Failure [" + failure + "]"); return 1; }
                File.Copy(args[4], Path.Combine(root, "installed.apk"), true);
                Console.WriteLine("Performing Streamed Install\nSuccess");
                return 0;
            case "push": return Push(args[3], Local(args[4]));
            case "shell": return Shell(args[3]);
        }
        return 2;
    }

    static int Push(string from, string to)
    {
        long stopAt = Setting("disconnectAt") == "" ? long.MaxValue : long.Parse(Setting("disconnectAt")), done = 0;
        int delay = Setting("slow") == "" ? 0 : int.Parse(Setting("slow"));
        var buffer = new byte[4 << 20];
        using (var input = File.OpenRead(from))
        using (var output = new FileStream(to, FileMode.Create, FileAccess.Write, FileShare.ReadWrite | FileShare.Delete))
        {
            int n;
            while ((n = input.Read(buffer, 0, buffer.Length)) > 0)
            {
                output.Write(buffer, 0, n); output.Flush();
                if ((done += n) >= stopAt) { Console.Error.WriteLine("adb: error: failed to copy: device offline"); return 1; }
                Thread.Sleep(delay);
            }
        }
        return 0;
    }

    static int Shell(string command)
    {
        if (command.StartsWith("getprop")) Console.WriteLine(Setting("maker") + "\n" + Setting("model"));
        else if (command.StartsWith("dumpsys")) { if (Setting("version") != "") Console.WriteLine("    versionCode=" + Setting("version") + " minSdk=29 targetSdk=34"); }
        else if (command.StartsWith("df")) Console.WriteLine("Filesystem     1K-blocks     Used Available Use% Mounted on\n/dev/fuse      110000000 50000000 " + Setting("freeKb") + "  50% /storage/emulated");
        else if (command.StartsWith("appops set")) File.WriteAllText(Path.Combine(root, "access"), "allow");
        else if (command.StartsWith("appops get")) Console.WriteLine(Setting("denyAccess") != "" || Setting("access") == "" ? "No operations." : "MANAGE_EXTERNAL_STORAGE: allow");
        else if (command.StartsWith("for f in")) Console.WriteLine(Setting("otherZips"));
        else if (command.StartsWith("mkdir -p")) File.WriteAllText(Path.Combine(root, "otherZips"), "");
        else if (command.StartsWith("rm -f ")) File.Delete(Local(command.Substring(6)));
        else if (command.StartsWith("stat -c %s "))
        {
            var file = new FileInfo(Local(command.Substring(11)));
            if (!file.Exists) { Console.Error.WriteLine("stat: No such file"); return 1; }
            Console.WriteLine(file.Length);
        }
        else if (command.StartsWith("mv -f "))
        {
            var names = command.Split(' ').Skip(2).Select(Local).ToArray();
            File.Delete(names[1]); File.Move(names[0], names[1]);
        }
        else if (command.StartsWith("am start")) Console.WriteLine("Starting: Intent { cmp=" + command.Split(' ').Last() + " }");
        else { Console.Error.WriteLine("unexpected: " + command); return 127; }
        return 0;
    }
}
