// The helper next to the clock: starts SteamVR when the headset enters DisplayPort mode. Does nothing at all until Windows reports a device change,
// and looks once a second or two only while the cable is plugged in and SteamVR is not running.
using System; using System.Diagnostics; using System.Drawing; using System.IO; using System.Runtime.InteropServices; using System.Windows.Forms;

class Tray : NativeWindow {
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int RegisterWindowMessageW(string s); [DllImport("user32.dll")] static extern bool PostMessageW(IntPtr w, int m, IntPtr a, IntPtr b);
  [DllImport("kernel32.dll")] static extern bool SetProcessWorkingSetSize(IntPtr p, IntPtr a, IntPtr b);
  static readonly int Quit = RegisterWindowMessageW("n3ldp tray quit");
  public static bool Alive { get { System.Threading.Mutex m; if (!System.Threading.Mutex.TryOpenExisting("n3ldp-tray", out m)) return false; m.Dispose(); return true; } }
  public static void Stop() { if (!Alive) return; PostMessageW((IntPtr)0xFFFF, Quit, IntPtr.Zero, IntPtr.Zero); for (int i = 0; i < 40 && Alive; i++) System.Threading.Thread.Sleep(50); }
  public static void Launch() { if (!Alive) Process.Start(new ProcessStartInfo(File.Exists(Pc.Kept) ? Pc.Kept : Pc.Exe, "--tray") { UseShellExecute = false }); }

  readonly NotifyIcon icon = new NotifyIcon(); readonly Timer timer = new Timer(); bool? on; bool cable; DateTime since;
  public static Action StartSteamVR = Pc.StartSteamVR; public static Func<bool> Cable = Headset.Cable, Display = Headset.Display, Busy = () => Pc.SteamVRRuns; // replaced by the test
  public static void Log(string s) { try { string f = Path.Combine(Pc.Target, "window.log"); if (File.Exists(f) && new FileInfo(f).Length > 200000) File.Delete(f); File.AppendAllText(f, DateTime.Now.ToString("yyyy-MM-dd HH:mm:ss.f ") + s + "\r\n"); } catch (Exception) { } }

  public static void Main_() {
    bool first; using (var m = new System.Threading.Mutex(true, "n3ldp-tray", out first)) { if (!first) return; var t = new Tray(); Application.Run(); t.icon.Visible = false; t.icon.Dispose(); t.DestroyHandle(); m.ReleaseMutex(); }
  }
  Tray() {
    CreateHandle(new CreateParams { Caption = "n3ldp tray" }); // an ordinary hidden window: only those hear about device changes
    var menu = new ContextMenu(); MenuItem open = new MenuItem("Open Neo 3 Link", (o, e) => Open()) { DefaultItem = true }; menu.MenuItems.Add(open);
    menu.MenuItems.Add("Start SteamVR now", (o, e) => { if (!Busy()) StartSteamVR(); }); menu.MenuItems.Add("-");
    menu.MenuItems.Add("Check for updates", (o, e) => News(true)); menu.MenuItems.Add("-");
    menu.MenuItems.Add("Stop starting SteamVR by itself", (o, e) => { Pc.AutoStart = false; Application.ExitThread(); });
    icon.Icon = Art.Icon(); icon.Text = "Neo 3 Link: waiting for DisplayPort mode"; icon.ContextMenu = menu; icon.DoubleClick += (o, e) => Open(); icon.Visible = true;
    icon.BalloonTipClicked += (o, e) => { if (Update.Known != "") Update.Page(); }; daily.Interval = First; daily.Tick += (o, e) => { daily.Interval = 3600000; if (Update.Auto && Update.Due(24) && !Busy()) News(false); }; daily.Start();
    timer.Tick += (o, e) => Look(); Log("helper started"); Look();
    SetProcessWorkingSetSize(Process.GetCurrentProcess().Handle, (IntPtr)(-1), (IntPtr)(-1));
  }
  readonly Timer daily = new Timer(); public static int First = 60000; // a minute after the start, then a look every hour whether a day has gone by; never while SteamVR runs
  void News(bool asked) { // one message for each new version; asked for by hand there is always an answer
    Update.Ask(ok => PostMessageW(Handle, 0x8001, (IntPtr)(asked ? 1 : 0), (IntPtr)(ok ? 1 : 0)));
  }
  void Tell(bool asked, bool ok) {
    string t = Update.Known; if (t != "" && (asked || Update.Auto && !Update.WasTold(t) && !Busy())) { Update.Told(t); Log("told about " + t); icon.ShowBalloonTip(10000, "Neo 3 Link: " + Update.Say(t).ToLowerInvariant() + " is out", "Click here to get it.", ToolTipIcon.Info); }
    else if (asked) icon.ShowBalloonTip(5000, "Neo 3 Link", ok ? "You have the newest version." : "GitHub can't be reached. Try again later.", ToolTipIcon.None);
    SetProcessWorkingSetSize(Process.GetCurrentProcess().Handle, (IntPtr)(-1), (IntPtr)(-1));
  }
  static void Open() { Process.Start(new ProcessStartInfo(Pc.Exe) { UseShellExecute = false }); }
  protected override void WndProc(ref Message m) {
    if (m.Msg == 0x219) { timer.Stop(); timer.Interval = 400; timer.Start(); } // WM_DEVICECHANGE, usually several in a row
    else if (m.Msg == 0x8001) Tell(m.WParam != IntPtr.Zero, m.LParam != IntPtr.Zero);
    else if (m.Msg == Quit && Quit != 0) Application.ExitThread();
    base.WndProc(ref m);
  }
  void Look() {
    timer.Stop(); bool c = Cable(); if (c != cable) { cable = c; Log(c ? "cable plugged in" : "cable out"); }
    bool shown = c && Display(), busy = c && (shown || on == true) && Busy(), now = shown || busy; // looking for SteamVR is the slow part: only in DisplayPort mode
    if (now != on) {
      Log((now ? "DisplayPort mode on" : "DisplayPort mode off") + (busy ? ", SteamVR runs" : ""));
      since = on == null ? DateTime.MaxValue : DateTime.UtcNow; on = now; // already on when the helper starts: leave it to the user
    }
    if (now && !busy && since != DateTime.MaxValue && (DateTime.UtcNow - since).TotalSeconds >= 3) { since = DateTime.MaxValue; Log("starting SteamVR"); try { StartSteamVR(); } catch (Exception e) { Log("SteamVR did not start: " + e.Message); } } // once per DisplayPort session: closing SteamVR stays closed
    if (busy) since = DateTime.MaxValue;
    icon.Text = busy ? "Neo 3 Link: SteamVR runs" : now ? "Neo 3 Link: DisplayPort mode is on" : c ? "Neo 3 Link: cable plugged in, waiting for DisplayPort mode" : "Neo 3 Link: waiting for the headset";
    if (c) { timer.Interval = busy ? 5000 : now ? 1000 : 2000; timer.Start(); }
  }
}

static class Art { // the icon, drawn here so that no picture file is needed
  public static Bitmap Draw(int n) {
    var b = new Bitmap(n, n); using (var g = Graphics.FromImage(b)) { g.SmoothingMode = System.Drawing.Drawing2D.SmoothingMode.AntiAlias; g.ScaleTransform(n / 32f, n / 32f);
      using (var p = new System.Drawing.Drawing2D.GraphicsPath()) { p.AddArc(1, 8, 10, 10, 180, 90); p.AddArc(21, 8, 10, 10, 270, 90); p.AddArc(21, 15, 10, 10, 0, 90); p.AddLine(20, 25, 16, 20); p.AddLine(16, 20, 12, 25); p.AddArc(1, 15, 10, 10, 90, 90); p.CloseFigure(); using (var f = new SolidBrush(Color.FromArgb(0x35, 0xC9, 0xA5))) g.FillPath(f, p); }
      using (var f = new SolidBrush(Color.FromArgb(0x0F, 0x22, 0x29))) { g.FillEllipse(f, 6, 12, 7, 7); g.FillEllipse(f, 19, 12, 7, 7); } }
    return b;
  }
  public static Icon Icon() { return System.Drawing.Icon.FromHandle(Draw(SystemInformation.SmallIconSize.Width).GetHicon()); }
}
