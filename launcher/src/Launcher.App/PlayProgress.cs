using Avalonia;
using Avalonia.Controls;
using Avalonia.Controls.ApplicationLifetimes;
using Avalonia.Media;
using Avalonia.Threading;
using WweAllStars.Launcher.Core;

namespace WweAllStars.Launcher;

/// <summary>
/// <c>--play</c>: the game starts without this launcher's window. Only when something has to be
/// prepared first (a mod's shaders, pipelines after a driver update) a small window shows how far
/// it is, so the player isn't left looking at nothing; it closes by itself when the game starts.
/// </summary>
internal static class PlayProgress
{
    private static readonly TaskCompletionSource<bool> _needsWindow = new(TaskCreationOptions.RunContinuationsAsynchronously);
    private static readonly Lock _gate = new();
    private static (double Fraction, string Text) _now;
    private static bool _started;
    private static Action? _update;

    public static int Run(LauncherOptions options)
    {
        var play = Task.Run(() => Program.RunHeadless(options, Report));
        play.ContinueWith(_ => Report(1, ""), TaskScheduler.Default);
        if (_needsWindow.Task.GetAwaiter().GetResult())
        {
            App.Options = options;
            // Without the app's own exit, closing the window would end the game's session.
            Program.BuildAvaloniaApp().StartWithClassicDesktopLifetime([], ShutdownMode.OnExplicitShutdown);
        }
        return play.GetAwaiter().GetResult();
    }

    private static void Report(double fraction, string text)
    {
        lock (_gate)
        {
            if (_started) return;
            _started = fraction >= 1;
            _now = (fraction, text);
            _needsWindow.TrySetResult(!_started);
            if (_update is { } update) Dispatcher.UIThread.Post(update);
        }
    }

    internal static void OnAppReady(IClassicDesktopStyleApplicationLifetime desktop)
    {
        var bar = new ProgressBar
        {
            Minimum = 0, Maximum = 1, Height = 8, Foreground = Brush("GoldBrush"), Background = new SolidColorBrush(Color.Parse("#22305A")),
        };
        var step = new TextBlock { FontSize = 20, Foreground = Brush("TextBrush") };
        var title = new TextBlock { Text = "GETTING THE GAME READY", FontSize = 34, Foreground = Brush("GoldBrush") };
        title.Classes.Add("display");
        var note = new TextBlock
        {
            Text = "The game starts by itself. This happens after an update, a new graphics driver or a new mod.",
            FontSize = 16, TextWrapping = TextWrapping.Wrap, Foreground = Brush("MutedBrush"),
        };
        var window = new Window
        {
            Title = "WWE All Stars Recomp",
            Width = 640, Height = 250, CanResize = false, WindowStartupLocation = WindowStartupLocation.CenterScreen,
            Background = Brush("BaseBrush"),
            // On a TV or a handheld a small window looks broken.
            WindowState = App.Options.BigPicture ? WindowState.FullScreen : WindowState.Normal,
            Content = new StackPanel
            {
                Spacing = 14, MaxWidth = 560, Margin = new Thickness(40, 0), VerticalAlignment = Avalonia.Layout.VerticalAlignment.Center,
                Children = { title, step, bar, note },
            },
        };
        void Update()
        {
            (double fraction, string text) now;
            bool started;
            lock (_gate) (now, started) = (_now, _started);
            if (started)
            {
                desktop.Shutdown();
                return;
            }
            bar.Value = now.fraction;
            step.Text = now.text;
        }
        lock (_gate) _update = Update;
        window.Show();
        // Not right away: the game may have started by now, and a shutdown before the app's loop runs is lost.
        Dispatcher.UIThread.Post(Update);
    }

    private static IBrush? Brush(string key) =>
        Application.Current!.TryGetResource(key, null, out var value) ? value as IBrush : null;
}
