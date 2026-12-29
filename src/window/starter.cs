// Starts SteamVR when the headset enters DisplayPort mode. Runs as a program of its own without a window, "Neo 3 Link
// Auto-Start.exe", so that Task Manager tells it apart from the window; also part of the window, which starts and stops
// it. Does nothing at all until Windows reports a device change, and looks once a second or two only while the cable is
// plugged in and SteamVR is not running.
using System;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Runtime.InteropServices;
using System.Windows.Forms;

class Starter : NativeWindow {
  [DllImport("user32.dll", CharSet = CharSet.Unicode)]
  static extern int RegisterWindowMessageW(string s);
  [DllImport("user32.dll")]
  static extern bool PostMessageW(IntPtr w, int m, IntPtr a, IntPtr b);
  [DllImport("kernel32.dll")]
  static extern bool SetProcessWorkingSetSize(IntPtr p, IntPtr a, IntPtr b);
  static readonly int Quit = RegisterWindowMessageW("n3ldp tray quit");
  public static bool Alive {
    get {
      System.Threading.Mutex m;
      if (!System.Threading.Mutex.TryOpenExisting("n3ldp-tray", out m)) return false;
      m.Dispose();
      return true;
    }
  }

  public static void Stop() {
    if (!Alive) return;
    PostMessageW((IntPtr)0xFFFF, Quit, IntPtr.Zero, IntPtr.Zero);
    for (int i = 0; i < 40 && Alive; i++) System.Threading.Thread.Sleep(50);
  }

  public static void Launch() {
    if (!Alive && File.Exists(Pc.StarterFile))
      Process.Start(new ProcessStartInfo(Pc.StarterFile) { UseShellExecute = false });
  }

  readonly Timer timer = new Timer();
  bool? on;
  bool cable;
  DateTime since, gone, began;
  int stuck; // gone: when the display last went away; began: when it started SteamVR, as long as it watches that start
  public static Action StartSteamVR = Pc.StartSteamVR;
  public static Func<bool> Cable = Headset.Cable, Display = Headset.Display, Busy = () => Pc.SteamVRRuns,
                           Frozen = Pc.SteamVRFrozen;
  public static Action Again = Pc.ReplaceFrozen; // replaced by the test

  public static void Log(string s) {
    try {
      string f = Path.Combine(Pc.Target, "window.log");
      if (File.Exists(f) && new FileInfo(f).Length > 200000) File.Delete(f);
      File.AppendAllText(f, DateTime.Now.ToString("yyyy-MM-dd HH:mm:ss.f ") + s + "\r\n");
    } catch (Exception) {}
  }

  public static void Main_() {
    bool first;
    using (var m = new System.Threading.Mutex(true, "n3ldp-tray", out first)) {
      if (!first) return;
      var t = new Starter();
      Application.Run();
      t.DestroyHandle();
      m.ReleaseMutex();
    }
  }

  Starter() {
    // an ordinary hidden window: only those hear about device changes. Its name and the two above are from the older
    // versions, so that a new one can end an old one
    CreateHandle(new CreateParams { Caption = "n3ldp tray" });
    timer.Tick += (o, e) => Look();
    Log("auto-start waits for the headset");
    Look();
    SetProcessWorkingSetSize(Process.GetCurrentProcess().Handle, (IntPtr)(-1), (IntPtr)(-1));
  }

  protected override void WndProc(ref Message m) {
    // WM_DEVICECHANGE, usually several in a row
    if (m.Msg == 0x219) {
      timer.Stop();
      timer.Interval = 400;
      timer.Start();
    } else if (m.Msg == Quit && Quit != 0)
      Application.ExitThread();
    base.WndProc(ref m);
  }

  // At the start of DisplayPort mode the display shows up, goes away after 1 to 3 seconds and comes back 2 seconds
  // later (8 of 9 starts in the log; the ninth was started into, and stayed black). So 5 seconds after it has come
  // back, or 10 if it never went away.
  void Look() {
    timer.Stop();
    bool c = Cable();
    if (c != cable) {
      cable = c;
      Log(c ? "cable plugged in" : "cable out");
    }
    bool shown = c && Display(), busy = c && (shown || on == true) && Busy(),
         now = shown || busy; // looking for SteamVR is the slow part: only in DisplayPort mode
    if (now != on) {
      Log((now ? "DisplayPort mode on" : "DisplayPort mode off") + (busy ? ", SteamVR runs" : ""));
      if (!now && on == true) gone = DateTime.UtcNow;
      since = on == null ? DateTime.MaxValue : DateTime.UtcNow;
      on = now; // already on when it starts: leave it to the user
    }
    // once per DisplayPort session: closing SteamVR stays closed
    if (now && !busy && since != DateTime.MaxValue &&
        (DateTime.UtcNow - since).TotalSeconds >= ((since - gone).TotalSeconds < 10 ? 5 : 10)) {
      since = DateTime.MaxValue;
      began = DateTime.UtcNow;
      stuck = 0;
      Log("starting SteamVR");
      try {
        StartSteamVR();
      } catch (Exception e) {
        Log("SteamVR did not start: " + e.Message);
      }
    }
    if (busy) since = DateTime.MaxValue;
    // only the first minute of a start of its own, and only once: later it can be a game that keeps the PC busy
    bool watch = busy && (DateTime.UtcNow - began).TotalSeconds < 60;
    if (watch) {
      stuck = Frozen() ? stuck + 1 : 0;
      if (stuck == 2) {
        began = DateTime.MinValue;
        Log("SteamVR hangs at its start, starting it again");
        try {
          Again();
        } catch (Exception e) {
          Log("SteamVR did not start: " + e.Message);
        }
      }
    }
    if (c) {
      timer.Interval = watch ? 2000 : busy ? 5000 : now ? 1000 : 2000;
      timer.Start();
    }
  }
}

static class Art { // the icon of both programs, drawn here so that no picture file is needed

  public static Bitmap Draw(int n) {
    var b = new Bitmap(n, n);
    using (var g = Graphics.FromImage(b)) {
      g.SmoothingMode = System.Drawing.Drawing2D.SmoothingMode.AntiAlias;
      g.ScaleTransform(n / 32f, n / 32f);
      using (var p = new System.Drawing.Drawing2D.GraphicsPath()) {
        p.AddArc(1, 8, 10, 10, 180, 90);
        p.AddArc(21, 8, 10, 10, 270, 90);
        p.AddArc(21, 15, 10, 10, 0, 90);
        p.AddLine(20, 25, 16, 20);
        p.AddLine(16, 20, 12, 25);
        p.AddArc(1, 15, 10, 10, 90, 90);
        p.CloseFigure();
        using (var f = new SolidBrush(Color.FromArgb(0x35, 0xC9, 0xA5))) g.FillPath(f, p);
      }
      using (var f = new SolidBrush(Color.FromArgb(0x0F, 0x22, 0x29))) {
        g.FillEllipse(f, 6, 12, 7, 7);
        g.FillEllipse(f, 19, 12, 7, 7);
      }
    }
    return b;
  }
}
