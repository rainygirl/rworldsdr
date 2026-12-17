// Native wrapper, as the Mac app: index.html (next to the exe) in a WebView2 that
// fills a window without a title bar. The page reports where the window may be
// dragged from (the empty strip above the panel + the radio panel, minus its controls).
using System;
using System.Collections.Generic;
using System.IO;
using System.Runtime.InteropServices;
using System.Text.Json;
using System.Threading.Tasks;
using Microsoft.UI;
using Microsoft.UI.Input;
using Microsoft.UI.Windowing;
using Microsoft.UI.Xaml;
using Microsoft.Web.WebView2.Core;
using Windows.Graphics;

namespace RWorldSDR;

public sealed partial class MainWindow : Window
{
    const string AppName = "R WorldSDR";
    const int TopBar = 32; // room for the caption buttons above the panel

    // Runs in the page: reserve the top strip and report drag rects whenever the layout changes.
    static readonly string PageJs = @"
(() => {
  const go = () => {
    const st = document.createElement('style');
    // Windows has no flag emoji: country flags from the Twemoji Country Flags font (CC-BY 4.0)
    st.textContent = '.band{padding-top:" + TopBar + @"px!important}' +
      '@font-face{font-family:""Twemoji Country Flags"";src:url(TwemojiCountryFlags.woff2) format(""woff2"");unicode-range:U+1F1E6-1F1FF,U+1F3F4,U+E0062-E007F}' +
      'body{font-family:""Twemoji Country Flags"",Geist,system-ui,sans-serif}';
    document.head.appendChild(st);
    const NO = 'button,input,a,[role=slider],#bars,.bandsel';
    const rect = el => { const r = el.getBoundingClientRect(); return [r.left, r.top, r.width, r.height]; };
    const dark = matchMedia('(prefers-color-scheme: dark)');
    const send = () => {
      const v = document.querySelector('.vfd'); if (!v) return;
      window.chrome.webview.postMessage(JSON.stringify({
        dark: dark.matches,
        top: v.getBoundingClientRect().top,
        drag: [rect(v)],
        no: [...v.querySelectorAll(NO)].map(rect)
      }));
    };
    new ResizeObserver(send).observe(document.body);
    dark.addEventListener('change', send);
    addEventListener('load', send); setTimeout(send, 500);
  };
  if (document.readyState === 'loading') addEventListener('DOMContentLoaded', go); else go();
})();";

    static readonly string DataDir = Path.Combine(
        Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "RWorldSDR");
    static readonly string PlacementFile = Path.Combine(DataDir, "window.json");

    double pageTop = TopBar;
    double[][] dragRects = [], noRects = [];
    bool loadedOnce;

    public MainWindow()
    {
        InitializeComponent();
        Title = AppName;
        ExtendsContentIntoTitleBar = true;
        AppWindow.TitleBar.PreferredHeightOption = TitleBarHeightOption.Standard;
        // the page follows the system light/dark setting, and so do the caption buttons
        var bg = new Windows.UI.ViewManagement.UISettings().GetColorValue(Windows.UI.ViewManagement.UIColorType.Background);
        ApplyTheme(bg.R < 128);
        AppWindow.SetIcon(Path.Combine(AppContext.BaseDirectory, "app.ico"));

        double s = Scale();
        if (AppWindow.Presenter is OverlappedPresenter op)
        {
            op.PreferredMinimumWidth = (int)(420 * s);
            op.PreferredMinimumHeight = (int)(500 * s);
        }
        RestorePlacement(s);
        AppWindow.Closing += (_, _) => SavePlacement();
        AppWindow.Changed += (_, e) => { if (e.DidSizeChange) ApplyRegions(); };

        _ = InitWebAsync();
    }

    bool? dark;

    void ApplyTheme(bool isDark)
    {
        if (dark == isDark) return;
        dark = isDark;
        // --bg, --mute and --ink of the page
        var bg = isDark ? ColorHelper.FromArgb(255, 0x14, 0x15, 0x17) : ColorHelper.FromArgb(255, 0xe9, 0xea, 0xec);
        var fg = isDark ? ColorHelper.FromArgb(255, 0x9a, 0x9e, 0xa6) : ColorHelper.FromArgb(255, 0x5d, 0x61, 0x68);
        var ink = isDark ? ColorHelper.FromArgb(255, 0xec, 0xec, 0xee) : ColorHelper.FromArgb(255, 0x10, 0x12, 0x14);
        byte w = isDark ? (byte)255 : (byte)0;
        Root.Background = new Microsoft.UI.Xaml.Media.SolidColorBrush(bg);
        Environment.SetEnvironmentVariable("WEBVIEW2_DEFAULT_BACKGROUND_COLOR", $"FF{bg.R:X2}{bg.G:X2}{bg.B:X2}");
        var tb = AppWindow.TitleBar;
        tb.ButtonBackgroundColor = Colors.Transparent;
        tb.ButtonInactiveBackgroundColor = Colors.Transparent;
        tb.ButtonForegroundColor = fg;
        tb.ButtonInactiveForegroundColor = ColorHelper.FromArgb(150, fg.R, fg.G, fg.B);
        tb.ButtonHoverBackgroundColor = ColorHelper.FromArgb(30, w, w, w);
        tb.ButtonHoverForegroundColor = ink;
        tb.ButtonPressedBackgroundColor = ColorHelper.FromArgb(60, w, w, w);
        tb.ButtonPressedForegroundColor = ink;
    }

    double Scale() => GetDpiForWindow(WinRT.Interop.WindowNative.GetWindowHandle(this)) / 96.0;

    async Task InitWebAsync()
    {
        Directory.CreateDirectory(DataDir);
        CoreWebView2Environment env;
        try
        {
            env = await CoreWebView2Environment.CreateWithOptionsAsync(null, Path.Combine(DataDir, "WebView2"),
                new CoreWebView2EnvironmentOptions { AdditionalBrowserArguments = "--autoplay-policy=no-user-gesture-required" });
        }
        catch (Exception)
        {
            MessageBoxW(IntPtr.Zero,
                "R WorldSDR needs the Microsoft Edge WebView2 Runtime.\nGet it from https://developer.microsoft.com/microsoft-edge/webview2/",
                AppName, 0x10);
            Application.Current.Exit();
            return;
        }
        await Web.EnsureCoreWebView2Async(env);
        var core = Web.CoreWebView2;
        core.Settings.AreDevToolsEnabled = Environment.GetEnvironmentVariable("WEBSDR_DEVTOOLS") != null;
        core.Settings.IsStatusBarEnabled = false;
        core.Settings.AreBrowserAcceleratorKeysEnabled = false;
        core.Settings.IsZoomControlEnabled = false;
        await core.AddScriptToExecuteOnDocumentCreatedAsync(PageJs);
        core.WebMessageReceived += OnPageMessage;
        core.NavigationCompleted += OnLoaded;
        // links (receiver pages) open in the browser
        core.NewWindowRequested += (_, e) => { e.Handled = true; OpenInBrowser(e.Uri); };
        core.NavigationStarting += (_, e) =>
        {
            if (!e.Uri.StartsWith("file:", StringComparison.OrdinalIgnoreCase)) { e.Cancel = true; OpenInBrowser(e.Uri); }
        };
        core.Navigate(new Uri(Path.Combine(AppContext.BaseDirectory, "index.html")).AbsoluteUri);
    }

    static void OpenInBrowser(string uri)
    {
        try { System.Diagnostics.Process.Start(new System.Diagnostics.ProcessStartInfo(uri) { UseShellExecute = true }); }
        catch (Exception) { }
    }

    void OnPageMessage(CoreWebView2 sender, CoreWebView2WebMessageReceivedEventArgs e)
    {
        try
        {
            var d = JsonDocument.Parse(e.TryGetWebMessageAsString()).RootElement;
            static double[][] Rects(JsonElement a)
            {
                var l = new List<double[]>();
                foreach (var r in a.EnumerateArray())
                {
                    var v = new double[4];
                    int i = 0;
                    foreach (var n in r.EnumerateArray()) if (i < 4) v[i++] = n.GetDouble();
                    l.Add(v);
                }
                return l.ToArray();
            }
            if (d.TryGetProperty("dark", out var dk)) ApplyTheme(dk.GetBoolean());
            pageTop = d.GetProperty("top").GetDouble();
            dragRects = Rects(d.GetProperty("drag"));
            noRects = Rects(d.GetProperty("no"));
            ApplyRegions();
        }
        catch (Exception) { }
    }

    // drag the window from the empty top strip and the radio panel (not its controls); double-click maximizes
    void ApplyRegions()
    {
        double s = Scale();
        RectInt32 Px(double x, double y, double w, double h) =>
            new((int)Math.Round(x * s), (int)Math.Round(y * s), (int)Math.Round(w * s), (int)Math.Round(h * s));
        var caption = new List<RectInt32> { new(0, 0, AppWindow.ClientSize.Width, (int)Math.Round(Math.Max(TopBar, pageTop) * s)) };
        foreach (var r in dragRects) caption.Add(Px(r[0], r[1], r[2], r[3]));
        var pass = new List<RectInt32>();
        foreach (var r in noRects) pass.Add(Px(r[0], r[1], r[2], r[3]));
        var src = InputNonClientPointerSource.GetForWindowId(AppWindow.Id);
        src.SetRegionRects(NonClientRegionKind.Caption, caption.ToArray());
        src.SetRegionRects(NonClientRegionKind.Passthrough, pass.ToArray());
    }

    void OnLoaded(CoreWebView2 sender, CoreWebView2NavigationCompletedEventArgs e)
    {
        if (loadedOnce) return;
        loadedOnce = true;
        // WEBSDR_EVAL=<js> runs that script once the page has loaded (screenshots, demos)
        var js = Environment.GetEnvironmentVariable("WEBSDR_EVAL");
        if (!string.IsNullOrEmpty(js)) _ = sender.ExecuteScriptAsync(js);
        // self-test: WEBSDR_SELFTEST=<file> clicks the first station and writes the status line there
        var test = Environment.GetEnvironmentVariable("WEBSDR_SELFTEST");
        if (string.IsNullOrEmpty(test)) return;
        _ = sender.ExecuteScriptAsync("document.querySelector('#grid tr[data-r] td.nm').click()");
        _ = Task.Delay(15000).ContinueWith(_ => DispatcherQueue.TryEnqueue(async () =>
        {
            var r = await sender.ExecuteScriptAsync(
                "document.getElementById('status').textContent + ' | ' + document.getElementById('ps').textContent + ' | top ' + document.querySelector('.vfd').getBoundingClientRect().top");
            File.WriteAllText(test, "SELFTEST " + r + " drag " + dragRects.Length + " no " + noRects.Length + "\n");
            if (Environment.GetEnvironmentVariable("WEBSDR_SELFTEST_STAY") == null) Close();
        }));
    }

    record Placement(int X, int Y, int W, int H, bool Max);

    void RestorePlacement(double s)
    {
        try
        {
            var p = JsonSerializer.Deserialize<Placement>(File.ReadAllText(PlacementFile));
            if (p != null && p.W > 200 && p.H > 200 &&
                DisplayArea.GetFromRect(new RectInt32(p.X, p.Y, p.W, p.H), DisplayAreaFallback.None) != null)
            {
                AppWindow.MoveAndResize(new RectInt32(p.X, p.Y, p.W, p.H));
                if (p.Max && AppWindow.Presenter is OverlappedPresenter op) op.Maximize();
                return;
            }
        }
        catch (Exception) { }
        // first run: 1200 x 820, centred on the primary display's work area
        var area = DisplayArea.Primary.WorkArea;
        int w = Math.Min((int)(1200 * s), area.Width), h = Math.Min((int)(820 * s), area.Height);
        AppWindow.MoveAndResize(new RectInt32(area.X + (area.Width - w) / 2, area.Y + (area.Height - h) / 2, w, h));
    }

    void SavePlacement()
    {
        try
        {
            bool max = AppWindow.Presenter is OverlappedPresenter { State: OverlappedPresenterState.Maximized };
            if (max && AppWindow.Presenter is OverlappedPresenter op) op.Restore();
            var p = new Placement(AppWindow.Position.X, AppWindow.Position.Y, AppWindow.Size.Width, AppWindow.Size.Height, max);
            Directory.CreateDirectory(DataDir);
            File.WriteAllText(PlacementFile, JsonSerializer.Serialize(p));
        }
        catch (Exception) { }
    }

    [DllImport("user32.dll")] static extern uint GetDpiForWindow(IntPtr hwnd);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int MessageBoxW(IntPtr h, string text, string caption, uint type);
}
