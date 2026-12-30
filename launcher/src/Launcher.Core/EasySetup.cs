using System.Globalization;

namespace WweAllStars.Launcher.Core;

/// <summary>
/// What another launcher (RecompLauncher, issue #22) runs instead of this one's window:
/// <c>--setup</c> prepares the game from the player's files and reports as RecompLauncher reads
/// it, and <c>--play</c> starts the game as the window's Play does. <c>recomplauncher.json</c>
/// names both.
/// </summary>
/// <remarks>
/// The report, one line each: <c>progress &lt;0 to 1&gt; &lt;text&gt;</c>, and
/// <c>wrong-input &lt;id&gt; &lt;reason&gt;</c> for a file the player has to choose again. A check that
/// builds nothing stays on one number and ends with <c>progress 1 Already built</c>.
/// </remarks>
/// <param name="onProgress">Told every step of the way, for a window that shows it; from any thread.</param>
public sealed class EasySetup(LauncherOptions options, IPrepareRunner pipelineRunner, TextWriter output,
    Action<double, string>? onProgress = null)
{
    /// <summary>The input ids in <c>recomplauncher.json</c>.</summary>
    public const string GameInput = "game", TitleUpdateInput = "update", DlcInput = "dlc1", Dlc2Input = "dlc2", Dlc3Input = "dlc3";

    /// <summary><c>--play</c>'s own exit codes, which <c>recomplauncher.json</c> explains to the player.</summary>
    public const int NotSetUpExitCode = 20, AlreadyRunningExitCode = 21, GpuFailureExitCode = 22;

    // Where each step ends on the way from 0 to 1.
    private const double GameEnd = 0.7, TitleUpdateEnd = 0.75;
    private double _dlcEnd = 0.8, _shadersEnd = 0.93;

    private readonly PortableLayout _layout = options.Layout;
    private (int Percent, string Text) _last = (-1, "");
    private bool _built;

    /// <summary>Prepares what is missing; each step already done is left alone, its file not opened.</summary>
    /// <exception cref="LauncherException">A step the game can't run without failed.</exception>
    public void Setup()
    {
        Check("Checking your game files");
        // Where the player puts mods; its button in RecompLauncher opens it.
        Directory.CreateDirectory(_layout.ModsDirectory);
        CheckInputs();
        AddGame();
        AddTitleUpdate();
        AddDlc();
        ApplySuggestedPreset();
        // The game runs without these two (on Emulated, or with stutter), and Play tries them again.
        if (PrepareShaders(options.NewModLibrary().ShaderSources(), TryShaderStatus())) PreparePipelines();
        Report(1, _built ? "Ready to play" : "Already built");
    }

    /// <summary>Whether the disc files and Title Update 2 are in place.</summary>
    public bool IsSetUp =>
        NewGameSetup().StatusOf(_layout.GameDataDirectory) == SetupStatus.Done &&
        NewTitleUpdateSetup().StatusOf(_layout.UpdateDataDirectory) == SetupStatus.Done;

    /// <summary>Starts the game without the window and waits for it; its exit code is the game's.</summary>
    public int Play(GameLauncher launcher)
    {
        if (!IsSetUp)
        {
            output.WriteLine("The game is not set up. Run the setup again.");
            return NotSetUpExitCode;
        }
        if (launcher.AttachToRunning() is not null)
        {
            output.WriteLine("The game is already running.");
            return AlreadyRunningExitCode;
        }
        // Only these two run before a game that is set up.
        (_dlcEnd, _shadersEnd) = (0, 0.7);
        var library = options.NewModLibrary();
        // Without the window there is no switch to turn a mod on: putting it in the folder is it.
        if (options.ManagedByRecompLauncher)
            foreach (var line in library.AddDropped()) output.WriteLine(line);
        try
        {
            var mods = PrepareMods(library);
            foreach (var line in mods.Report.Lines()) output.WriteLine(line);
            // The window adds the shaders the game found after the session. Here the other launcher
            // waits for this process to end, so they are added before the next start instead.
            var status = TryShaderStatus();
            if (mods.ShadersChanged || status.NeedsPreparing) PrepareShaders(library.ShaderSources(), status, mods.ShadersChanged);
            PreparePipelines(mods);
            var session = launcher.Play(mods, options.BigPicture);
            onProgress?.Invoke(1, "Starting the game");
            var report = session.Exited.GetAwaiter().GetResult();
            output.WriteLine(report.Message);
            // The game's own code does not survive Proton, which keeps its last 8 bits.
            return report.Kind == GameExitKind.GpuFailure ? GpuFailureExitCode : report.ExitCode;
        }
        finally
        {
            library.RemoveCombinedContent();
        }
    }

    /// <summary>Opens every file that will be used, so a wrong one is refused before minutes of copying.</summary>
    private void CheckInputs()
    {
        if (NewGameSetup() is var game && game.StatusOf(_layout.GameDataDirectory) != SetupStatus.Done && options.SetupImage is { } image)
            ForInput(GameInput, () => game.Verify(image));
        if (NewTitleUpdateSetup().StatusOf(_layout.UpdateDataDirectory) != SetupStatus.Done && options.TitleUpdate is { } update)
            ForInput(TitleUpdateInput, () =>
            {
                using var intake = Scan(update);
                TitleUpdateSetup.Choose(intake);
            });
        foreach (var (id, path) in ChosenDlc)
            ForInput(id, () =>
            {
                using var intake = Scan(path);
                DlcLibrary.Choose(intake);
            });
    }

    // The copy the player set up with may be deleted since: the pack is installed then.
    private List<(string Input, string Path)> ChosenDlc =>
        options.AddDlc.Where(dlc => File.Exists(dlc.Path) || Directory.Exists(dlc.Path)).ToList();

    private static PackageIntakeResult Scan(string input) => PackageIntake.Scan([input], Path.GetTempPath(), CancellationToken.None);

    private void AddGame()
    {
        var setup = NewGameSetup();
        if (setup.StatusOf(_layout.GameDataDirectory) == SetupStatus.Done) return;
        if (options.SetupImage is not { } image)
            throw new LauncherException("The game files are not set up. Choose your disc image (.iso) and set the game up again.");
        ForInput(GameInput, () =>
        {
            LauncherState.RememberGameData(_layout.UserDataDirectory, _layout.GameDataDirectory);
            setup.Run(image, _layout.GameDataDirectory, SetupStart.Resume, Copying(0, GameEnd, "Copying the game files"), CancellationToken.None);
        });
    }

    private void AddTitleUpdate()
    {
        var setup = NewTitleUpdateSetup();
        if (setup.StatusOf(_layout.UpdateDataDirectory) == SetupStatus.Done) return;
        if (options.TitleUpdate is not { } input)
            throw new LauncherException(TitleUpdateSetup.WhatTitleUpdate2Is + " Choose it and set the game up again.");
        ForInput(TitleUpdateInput, () =>
        {
            using var intake = Scan(input);
            setup.Install(TitleUpdateSetup.Choose(intake), _layout.UpdateDataDirectory, SetupStart.Resume,
                Copying(GameEnd, TitleUpdateEnd, "Unpacking Title Update 2"), CancellationToken.None);
        });
    }

    private void AddDlc()
    {
        var chosen = ChosenDlc;
        var library = new DlcLibrary(_layout.UserDataDirectory);
        for (var i = 0; i < chosen.Count; i++)
        {
            var (id, path) = chosen[i];
            var share = (_dlcEnd - TitleUpdateEnd) / chosen.Count;
            var from = TitleUpdateEnd + share * i;
            var installed = library.Installed().Select(pack => pack.FileName).ToHashSet(StringComparer.OrdinalIgnoreCase);
            ForInput(id, () =>
            {
                using var intake = Scan(path);
                foreach (var package in DlcLibrary.Choose(intake).Where(package => !installed.Contains(Path.GetFileName(package))))
                    library.Install(package, new ProgressRelay<DlcProgress>(value =>
                        Build(from, from + share, value.Fraction, "Adding DLC")), CancellationToken.None);
            });
        }
    }

    /// <summary>As the window's setup: a new player starts on the preset the game suggests for their GPU.</summary>
    private void ApplySuggestedPreset()
    {
        try
        {
            var file = new SettingsFile(_layout.SettingsFile, SettingsSchema.Committed());
            if (!file.IsFirstSetup()) return;
            var gpus = GpuList.QueryAsync(_layout, (start, cancel) => HeadlessGame.RunAsync(start, TimeSpan.FromSeconds(30), cancel),
                CancellationToken.None).GetAwaiter().GetResult();
            file.ApplySuggestedPresetAtSetup(GpuList.SuggestionFor(gpus, GpuList.Automatic));
        }
        catch (Exception error) when (error is LauncherException or IOException or UnauthorizedAccessException)
        {
            // The game applies it at its first start.
        }
    }

    private ShaderStatus TryShaderStatus() => options.NewShaderPreparation().StatusOf(_layout.CacheDirectory);

    /// <summary>Whether Native has a usable pack afterwards.</summary>
    private bool PrepareShaders(ModShaderSources mods, ShaderStatus status, bool modsChanged = false)
    {
        if (!status.NeedsPreparing && !modsChanged) return true;
        try
        {
            options.NewShaderPreparation().Run(_layout.GameDataDirectory, _layout.CacheDirectory, new ProgressRelay<ShaderProgress>(value =>
                Build(_dlcEnd, _shadersEnd, value.Fraction, "Preparing shaders")), CancellationToken.None, mods.Folders);
            options.NewModLibrary().ShadersPrepared(mods);
            return true;
        }
        catch (ShaderPreparationException error)
        {
            output.WriteLine(error.Message);
            return status.Pack.Ready;
        }
    }

    private void PreparePipelines()
    {
        var library = options.NewModLibrary();
        try
        {
            PreparePipelines(PrepareMods(library));
        }
        finally
        {
            library.RemoveCombinedContent();
        }
    }

    private void PreparePipelines(PreparedMods mods)
    {
        var pipelines = new PipelinePreparation(_layout, pipelineRunner, mods.UpdateDataRoot);
        if (!pipelines.Check(TryShaderStatus().Pack.Ready).Rebuilds()) return;
        var result = pipelines.RunAsync(new ProgressRelay<PipelineProgress>(value =>
            Build(_shadersEnd, 1, value.Fraction, "Building pipelines for your graphics card")), CancellationToken.None).GetAwaiter().GetResult();
        if (result.Outcome != PipelineOutcome.Ready) output.WriteLine(result.Message);
    }

    private PreparedMods PrepareMods(ModLibrary library) =>
        library.PrepareForPlay(_layout.UpdateDataDirectory, SettingsFile.OnlinePlayOn(_layout.SettingsFile),
            SettingsFile.IsOn(_layout.SettingsFile, SettingsFile.SkipStartupLogosKey));

    /// <summary>Runs one file's step; when the file is what is wrong, the player is sent back to choose it again.</summary>
    private void ForInput(string id, Action step)
    {
        try
        {
            step();
        }
        catch (SetupException error)
        {
            if (error.Error is not (SetupError.DiskFull or SetupError.NoPermission or SetupError.GameDataFolderInUse))
            {
                // Shown in the file's own row, cut after 300 characters; what the update is already stands there.
                var reason = error.Message.Replace(TitleUpdateSetup.WhatTitleUpdate2Is, "Choose Title Update 2 for WWE All Stars.");
                output.WriteLine($"wrong-input {id} {reason.ReplaceLineEndings(" ")}");
            }
            throw;
        }
    }

    private GameSetup NewGameSetup() => new(options.Manifest, new DriveDiskSpace(), TimeProvider.System);

    private TitleUpdateSetup NewTitleUpdateSetup() => new(options.TitleUpdateManifest, new DriveDiskSpace(), TimeProvider.System);

    private ProgressRelay<SetupProgress> Copying(double from, double to, string text) =>
        new(value => Build(from, to, value.Step == SetupStep.Done ? 1 : value.Fraction, text));

    private void Check(string text) => Report(0.01, text);

    private void Build(double from, double to, double fraction, string text)
    {
        _built = true;
        // Past the check's 0.01, and short of 1 until everything is done.
        Report(Math.Clamp(from + (to - from) * fraction, 0.02, 0.99), text);
    }

    private void Report(double fraction, string text)
    {
        // A step can start over (checking a package, then unpacking it); the bar only goes forward.
        var percent = Math.Max((int)Math.Round(fraction * 100), _last.Percent);
        if ((percent, text) == _last) return;
        _last = (percent, text);
        output.WriteLine(string.Create(CultureInfo.InvariantCulture, $"progress {percent / 100.0:0.##} {text}"));
        output.Flush();
        onProgress?.Invoke(percent / 100.0, text);
    }
}
