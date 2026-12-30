using System.Security.Cryptography;
using WweAllStars.Launcher.Core;

namespace WweAllStars.Launcher.Tests;

/// <summary>The windowless setup and Play another launcher runs (issue #22).</summary>
public sealed class EasySetupTests : IDisposable
{
    private readonly string _root = Directory.CreateTempSubdirectory("wwe-easy-setup-").FullName;
    private string Install => Path.Combine(_root, "install");
    private string Data => Path.Combine(Install, "recompdata");
    private string Iso => Path.Combine(_root, "my disc.iso");
    private string Update => Path.Combine(_root, "tu00000005_00000000");

    public EasySetupTests()
    {
        var disc = new TestDisc();
        disc.WriteImage(Iso);
        File.WriteAllText(Path.Combine(_root, "disc.tsv"), disc.ManifestText());
        (string Path, byte[] Data)[] files = [("default.xexp", TestStfs.Content(4000, 31)), ("Coalesced.ini", TestStfs.Content(9000, 32))];
        var package = new TestStfs { ContentType = 0x000B0000, MediaId = TitleUpdateSetup.MediaId, Version = 5, BaseVersion = 5 };
        package.Files.AddRange(files);
        package.WriteTo(Update);
        File.WriteAllText(Path.Combine(_root, "tu.tsv"), "manifest_version\ttest-tu2\n" + string.Join('\n', files.Select(f =>
            $"{Convert.ToHexStringLower(SHA256.HashData(f.Data))}\t{f.Data.Length}\t{f.Path}")) + "\n");
    }

    public void Dispose() => Directory.Delete(_root, recursive: true);

    private LauncherOptions Options(params string[] args) => LauncherOptions.Parse(
        [.. args, "--manifest=" + Path.Combine(_root, "disc.tsv"), "--tu-manifest=" + Path.Combine(_root, "tu.tsv")], Install,
        name => name == "RECOMPLAUNCHER_DATA" ? Data : name == "RECOMPLAUNCHER" ? "1" : null);

    private (string[] Lines, LauncherException? Error) Setup(params string[] args)
    {
        var output = new StringWriter();
        LauncherException? error = null;
        try
        {
            HeadlessCommands.Run(Options(["--setup", .. args]), output, () => DateTimeOffset.UnixEpoch);
        }
        catch (LauncherException thrown)
        {
            error = thrown;
        }
        return (output.ToString().Split(Environment.NewLine, StringSplitOptions.RemoveEmptyEntries), error);
    }

    [Fact]
    public void Setup_puts_everything_in_the_data_folder_and_reports_its_progress()
    {
        var (lines, error) = Setup("--iso=" + Iso, "--title-update=" + Update);

        Assert.Null(error);
        Assert.True(File.Exists(Path.Combine(Data, "gamedata", ".wweallstars-setup")));
        Assert.True(File.Exists(Path.Combine(Data, "updatedata", ".wweallstars-update")));
        Assert.Equal([Data], Directory.EnumerateFileSystemEntries(Install));
        Assert.Equal("progress 0.01 Checking your game files", lines[0]);
        Assert.Contains("progress 0.7 Copying the game files", lines);
        Assert.Equal("progress 1 Ready to play", lines[^1]);
        var numbers = lines.Where(line => line.StartsWith("progress ")).Select(line => double.Parse(line.Split(' ')[1], System.Globalization.CultureInfo.InvariantCulture)).ToList();
        Assert.Equal(numbers.Order(), numbers);
    }

    [Fact]
    public void Setup_again_needs_no_files_and_copies_nothing()
    {
        Setup("--iso=" + Iso, "--title-update=" + Update);
        File.Delete(Iso);
        File.Delete(Update);

        var (lines, error) = Setup("--title-update=" + Update, "--add-dlc=" + Path.Combine(_root, "deleted pack"));

        Assert.Null(error);
        Assert.DoesNotContain(lines, line => line.Contains("Copying") || line.Contains("Unpacking"));
    }

    private string Dlc(string name, string file)
    {
        var package = new TestStfs { DisplayName = name };
        package.Files.Add((name + "/Shared.xxx", TestStfs.Content(9000, 51)));
        return package.WriteTo(Path.Combine(_root, "dumps", file));
    }

    [Fact]
    public void Every_dlc_file_is_added()
    {
        var (lines, error) = Setup("--iso=" + Iso, "--title-update=" + Update,
            "--add-dlc=" + Dlc("PACK 1", "AAAA"), "--add-dlc2=" + Dlc("PACK 2", "BBBB"), "--add-dlc3=" + Dlc("PACK 3", "CCCC"));

        Assert.Null(error);
        Assert.Equal(["PACK 1", "PACK 2", "PACK 3"],
            new DlcLibrary(Path.Combine(Data, "userdata")).Installed().Select(pack => pack.DisplayName));
        Assert.Contains(lines, line => line.EndsWith("Adding DLC"));
    }

    [Fact]
    public void A_wrong_dlc_file_sends_the_player_back_to_its_own_row()
    {
        var wrong = Path.Combine(_root, "wrong");
        File.WriteAllText(wrong, "not a pack");

        var (lines, error) = Setup("--iso=" + Iso, "--title-update=" + Update, "--add-dlc=" + Dlc("PACK 1", "AAAA"), "--add-dlc3=" + wrong);

        Assert.NotNull(error);
        Assert.StartsWith("wrong-input dlc3 ", lines[^1]);
        Assert.DoesNotContain(lines, line => line.Contains("Copying"));
    }

    [Fact]
    public void A_wrong_disc_sends_the_player_back_to_the_disc()
    {
        File.WriteAllText(Iso, "not a disc");

        var (lines, error) = Setup("--iso=" + Iso, "--title-update=" + Update);

        Assert.NotNull(error);
        Assert.Equal("wrong-input game " + error.Message, lines[^1]);
    }

    [Fact]
    public void A_wrong_update_sends_the_player_back_to_the_update()
    {
        File.WriteAllText(Update, "not an update");

        var (lines, error) = Setup("--iso=" + Iso, "--title-update=" + Update);

        Assert.NotNull(error);
        Assert.Equal("wrong-input update No title update found there. Choose Title Update 2 for WWE All Stars.", lines[^1]);
        // Said before the game is copied.
        Assert.DoesNotContain(lines, line => line.Contains("Copying"));
    }

    [Fact]
    public void Setup_without_a_disc_asks_for_it()
    {
        var (lines, error) = Setup("--title-update=" + Update);

        Assert.Contains("Choose your disc image", error!.Message);
        Assert.DoesNotContain(lines, line => line.StartsWith("wrong-input"));
    }

    [Fact]
    public void Play_before_setup_exits_with_its_own_code()
    {
        var output = new StringWriter();

        Assert.Equal(20, HeadlessCommands.Run(Options("--play"), output, () => DateTimeOffset.UnixEpoch));
        Assert.Contains("not set up", output.ToString());
    }

    [Fact]
    public void Play_starts_the_game_on_the_data_folder_and_returns_its_exit_code()
    {
        Setup("--iso=" + Iso, "--title-update=" + Update);
        var options = Options("--play");
        Directory.CreateDirectory(options.Layout.GameDirectory);
        File.WriteAllText(options.Layout.GameExecutable, "");
        var starter = new Starter(7);

        var code = new EasySetup(options, new NoRunner(), TextWriter.Null)
            .Play(new GameLauncher(options.Layout, starter, () => DateTimeOffset.UnixEpoch));

        Assert.Equal(7, code);
        Assert.Equal(Path.Combine(Install, "game", "wweallstars.exe"), starter.Started!.Executable);
        foreach (var (flag, folder) in new[] { ("game_data_root", "gamedata"), ("user_data_root", "userdata"), ("cache_root", "cache") })
            Assert.Contains($"--{flag}={Path.Combine(Data, folder)}", starter.Started.Arguments);
    }

    [Fact]
    public void A_gpu_failure_exits_with_a_code_that_survives_Proton()
    {
        Setup("--iso=" + Iso, "--title-update=" + Update);
        var options = Options("--play");
        Directory.CreateDirectory(options.Layout.GameDirectory);
        File.WriteAllText(options.Layout.GameExecutable, "");

        Assert.Equal(22, new EasySetup(options, new NoRunner(), TextWriter.Null)
            .Play(new GameLauncher(options.Layout, new Starter(GameExitReport.GpuFailureExitCode), () => DateTimeOffset.UnixEpoch)));
    }

    [Theory]
    [InlineData("bigpicture", true)]
    [InlineData("desktop", false)]
    public void Big_picture_mode_starts_the_game_fullscreen(string mode, bool fullscreen)
    {
        Setup("--iso=" + Iso, "--title-update=" + Update);
        var options = Options("--play") with
        {
            BigPicture = LauncherOptions.Parse([], Install, name => name == "RECOMPLAUNCHER_MODE" ? mode : null).BigPicture,
        };
        Directory.CreateDirectory(options.Layout.GameDirectory);
        File.WriteAllText(options.Layout.GameExecutable, "");
        var starter = new Starter(0);

        new EasySetup(options, new NoRunner(), TextWriter.Null).Play(new GameLauncher(options.Layout, starter, () => DateTimeOffset.UnixEpoch));

        Assert.Equal(fullscreen, starter.Started!.Arguments.Contains("--fullscreen=true"));
    }

    [Fact]
    public void Mods_the_player_puts_in_the_folder_are_turned_on()
    {
        Setup("--iso=" + Iso, "--title-update=" + Update);
        var options = Options("--play");
        var mods = options.Layout.ModsDirectory;
        Assert.True(Directory.Exists(mods));
        const string manifest = "name = \"Zipped\"\nauthor = \"a\"\nversion = \"1\"\ndescription = \"d\"\ngame = \"TU2\"\nkind = \"gameplay\"\n";
        using (var zip = System.IO.Compression.ZipFile.Open(Path.Combine(mods, "zipped.zip"), System.IO.Compression.ZipArchiveMode.Create))
        {
            using (var entry = new StreamWriter(zip.CreateEntry("Zipped/mod.toml").Open())) entry.Write(manifest);
            using (var entry = new StreamWriter(zip.CreateEntry("Zipped/config/Coalesced.ini").Open())) entry.Write("[Core.System]\na=1\n");
        }
        File.WriteAllText(Path.Combine(mods, "broken.zip"), "not a zip");

        var lines = options.NewModLibrary().AddDropped(TestContext.Current.CancellationToken);

        var added = Assert.Single(options.NewModLibrary().List());
        Assert.Equal(("Zipped", true, false), (added.Id, added.Enabled, added.IsNew));
        Assert.Contains("Mod Zipped is on.", lines);
        Assert.Contains(lines, line => line.StartsWith("Mod broken.zip was not added"));
        Assert.False(File.Exists(Path.Combine(mods, "zipped.zip")));
        Assert.True(File.Exists(Path.Combine(mods, ".added", "zipped.zip")));
        Assert.True(File.Exists(Path.Combine(mods, "broken.zip")));
    }

    [Fact]
    public void The_launcher_opened_by_hand_finds_what_RecompLauncher_set_up()
    {
        Directory.CreateDirectory(Path.Combine(Data, "userdata"));

        Assert.Equal(Data, LauncherOptions.Parse([], Install).Layout.DataRoot);

        // Its own setup beside it comes first.
        Directory.CreateDirectory(Path.Combine(Install, "userdata"));
        Assert.Equal(Install, LauncherOptions.Parse([], Install).Layout.DataRoot);
    }

    [Fact]
    public void Only_RecompLauncher_turns_the_update_check_off()
    {
        using var http = new HttpClient();
        Assert.True(Options().ManagedByRecompLauncher);
        Assert.False(LauncherOptions.Parse([], Install).ManagedByRecompLauncher);
        Assert.False(UpdateChecker.ForProject(http, new Version(1, 0), managed: true).IsAvailable);
        Assert.True(UpdateChecker.ForProject(http, new Version(1, 0)).IsAvailable);
    }

    private sealed class Starter(int code) : IProcessStarter
    {
        public ProcessStart? Started { get; private set; }

        public IRunningGame Start(ProcessStart start)
        {
            Started = start;
            return new Exited(code);
        }

        public IRunningGame? FindRunning(string executable) => null;

        private sealed class Exited(int code) : IRunningGame
        {
            public Task<int> ExitCode => Task.FromResult(code);
        }
    }

    private sealed class NoRunner : IPrepareRunner
    {
        public Task<int> RunAsync(ProcessStart start, Action<string> onLine, CancellationToken cancel) => Task.FromResult(1);
    }
}
