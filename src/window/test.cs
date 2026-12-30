// Neo 3 Link.exe --test-shots folder | --test-autostart file. Nothing here touches SteamVR or the headset.
using System;
using System.Collections.Generic;
using System.IO;
using System.Windows.Forms;

static class Test {
  public static int Run(string[] a) {
    if (a[0] == "--test-icon") {
      using (var f = File.Create(a[1])) {
        var w = new BinaryWriter(f);
        int[] n = { 16, 24, 32, 48, 256 };
        var png = new List<byte[]>();
        foreach (int k in n) {
          using (var b = Art.Draw(k)) {
            using (var m = new MemoryStream()) {
              b.Save(m, System.Drawing.Imaging.ImageFormat.Png);
              png.Add(m.ToArray());
            }
          }
        }
        w.Write((short)0);
        w.Write((short)1);
        w.Write((short)n.Length);
        int at = 6 + 16 * n.Length;
        for (int i = 0; i < n.Length; i++) {
          w.Write((byte)n[i]);
          w.Write((byte)n[i]);
          w.Write((short)0);
          w.Write((short)1);
          w.Write((short)32);
          w.Write(png[i].Length);
          w.Write(at);
          at += png[i].Length;
        }
        foreach (var p in png) w.Write(p);
      }
      return 0;
    }
    if (a[0] == "--test-shots") {
      Func<State> good = () =>
          new State { SteamVR = true, PicoLink = true, Installed = true,    Current = true,
                      Adb = "adb",    Usb = "device",  App = Pc.AppVersion, AppSeen = Pc.AppVersion };
      var l = new List<State>();
      l.Add(new State { SteamVR = true, PicoLink = true });
      l.Add(new State { SteamVR = true });
      var s = good();
      s.Usb = "";
      s.Cable = s.Dp = true;
      l.Add(s);
      s = good();
      s.AutoDp = true;
      s.PicoLinkRuns = true;
      l.Add(s);
      s = good();
      s.PicoBack = true;
      s.App = s.AppSeen = "1.0.0-beta.3";
      l.Add(s);
      s = good();
      s.Usb = s.AppSeen = "";
      l.Add(s);
      s = good();
      s.Cable = s.Dp = true;
      s.Rate = 90;
      l.Add(s);
      s = good();
      s.Cable = s.Dp = s.VrRuns = true;
      s.Xr = "Virtual Desktop";
      l.Add(s);
      for (int i = 0; i < l.Count; i++) {
        var w = new Win();
        w.Show(l[i]);
        w.Shot(Path.Combine(a[1], "win" + i + ".png"));
      }
      foreach (var p in new[] { "Home", "Picture", "Tracking", "Camera", "Games", "System", "Advanced" }) {
        var w = new Win();
        var n = good();
        n.Cable = n.Dp = true;
        n.PicoLink = false;
        w.Show(n);
        w.Page(p);
        w.Shot(Path.Combine(a[1], "page" + p + ".png"));
      }
      new Win().ShotGestures(Path.Combine(a[1], "gestures.png"));
      new Win().ShotSteps(Path.Combine(a[1], "steps.png"));
      return 0;
    }
    // --test-games file game "problem|problem" [Yes|Partly|No]: the page as a picture, what it says and the report
    if (a[0] == "--test-games") {
      var w = new Win();
      w.Show(new State { SteamVR = true, Installed = true, Current = true, Rate = 90 });
      w.Tell(a[2], a[3].Split('|'), a.Length > 4 ? a[4] : "");
      File.WriteAllText(a[1], w.Says + "\n" + w.GameReport());
      w.Shot(Path.ChangeExtension(a[1], ".png"));
      return 0;
    }
    // --test-vive file key [undo|undoall]: "Do it for me" without the window
    if (a[0] == "--test-vive") {
      try {
        if (a.Length > 3 && a[3] == "undoall")
          Games.UndoAll();
        else if (a.Length > 3)
          Games.Undo(a[2]);
        else
          Games.Vive(new Game { Key = a[2] });
        File.WriteAllText(a[1], "done");
      } catch (Exception e) {
        File.WriteAllText(a[1], e.Message);
      }
      return 0;
    }
    if (a[0] == "--test-light") { // file on|off: "Optimise SteamVR environment" without the window
      try {
        Lighter.Set(a[2] == "on");
        File.WriteAllText(a[1], "done");
      } catch (Exception e) {
        File.WriteAllText(a[1], e.Message);
      }
      return 0;
    }
    if (a[0] == "--test-cameras") { // file: the USB cameras of this PC. None is switched on
      File.WriteAllLines(a[1], Webcams.Names());
      return 0;
    }
    // the real download of a release, without installing it
    if (a[0] == "--test-fetch") {
      try {
        var l = new List<string>();
        string x = Update.Fetch(a[1], l.Add);
        l.Add(x);
        l.Add(File.Exists(x) ? "there" : "missing");
        File.WriteAllLines(a[2], l);
        return 0;
      } catch (Exception e) {
        File.WriteAllText(a[2], e.Message);
        return 1;
      }
    }
    if (a[0] == "--test-update") { // which release counts as newer
      var o = new List<string>();
      Action<bool, string> check = (ok, t) => o.Add((ok ? "ok    " : "WRONG ") + t);
      Func<string[], string> of = l => {
        var b = new System.Text.StringBuilder("[");
        foreach (var x in l)
          b.Append(b.Length > 1 ? "," : "")
              .Append("{\"tag_name\":\"" + x.TrimStart('!') + "\",\"draft\":" + (x[0] == '!' ? "true" : "false") + "}");
        return Update.Newest(b + "]");
      };
      check(of(new[] { "v1.0.0-beta.9", "v1.0.0-beta.10", "v1.0.0-beta.08" }) == "v1.0.0-beta.10",
            "beta 10 is newer than beta 9");
      check(of(new[] { "linux-preview9", "v1.0.0-beta.3", "!v2.0.0" }) == "v1.0.0-beta.3",
            "Linux previews and drafts do not count");
      check(of(new[] { "linux-preview2" }) == "" && of(new string[0]) == "", "none at all");
      check(Update.Newer("v1.0.0", "1.0.0-beta.99") && Update.Newer("v1.0.1-beta.1", "1.0.0") &&
                Update.Newer("v1.1.0-beta.1", "1.0.9"),
            "finished versions come after their betas");
      check(!Update.Newer("v" + Pc.Version, Pc.Version) && !Update.Newer("v1.0.0-beta.011", "1.0.0-beta.11") &&
                !Update.Newer("", Pc.Version) && !Update.Newer("v1.0.0-beta.12&x=1", Pc.Version),
            "the same one, nothing and odd names are not newer");
      check(Update.Say("v1.0.0-beta.08") == "Beta 8" && Update.Say("v1.2.0") == "Version 1.2.0", "names for people");
      check(Pc.TimingFor("90") == 11.5 && Pc.TimingFor("72") == 14, "picture timing fits the refresh rate");
      bool bad = false;
      try {
        Update.Newest("{\"message\":\"limit\"}");
      } catch (FormatException) {
        bad = true;
      }
      check(bad, "an answer that is no list counts as none");
      File.WriteAllLines(a[1], o);
      return 0;
    }
    if (a[0] ==
        "--test-autostart") { // plays DisplayPort sessions against the helper: [second, cable, display, SteamVR]
      var o = new List<string>();
      var t0 = DateTime.UtcNow;
      Func<double> at = () => (DateTime.UtcNow - t0).TotalSeconds;
      bool vr = false;
      int starts = 0;
      Starter.Cable = () => at() > 1 && at() < 26;
      bool blink = a.Length > 2 && a[2] == "blink", freeze = a.Length > 2 && a[2] == "freeze";
      int again = 0;
      Starter.Frozen = () => freeze;
      Starter.Again = () => {
        again++;
        o.Add("again at " + at().ToString("0.0"));
      };
      Starter.Display = () =>
          (at() > 5 && at() < 19 && !(blink && at() > 7 && at() < 9)) || (at() > 21 && at() < 22.2) || at() > 24;
      Starter.Busy = () => vr;
      Starter.StartSteamVR = () => {
        starts++;
        o.Add("start at " + at().ToString("0.0"));
        vr = true;
        var c = new Timer { Interval = 4000 };
        c.Tick += (x, y) => {
          c.Stop();
          vr = false;
        };
        c.Start();
      };
      var poke = new Timer { Interval = 500 };
      double[] times = { 1.2, 26.2 };
      int k = 0;
      poke.Tick += (x, y) => {
        if (k < 2 && at() > times[k]) {
          k++;
          Post(0x219);
        }
        if (at() > 30) {
          poke.Stop();
          Application.ExitThread();
        }
      };
      poke.Start();
      Starter.Main_();
      File.WriteAllLines(a[1], o);
      File.AppendAllText(a[1], "starts " + starts + ", again " + again + "\r\n");
      return 0;
    }
    if (a[0] == "--test-frozen") { // the helper with a made-up headset and the real SteamVR functions, for exit_test.py
      var t0 = DateTime.UtcNow;
      Starter.Cable = () => true;
      Starter.Display = () => (DateTime.UtcNow - t0).TotalSeconds > 1;
      var end = new Timer { Interval = int.Parse(a[1]) * 1000 };
      end.Tick += (x, y) => Application.ExitThread();
      end.Start();
      Starter.Main_();
      return 0;
    }
    return 2;
  }

  [System.Runtime.InteropServices.DllImport("user32.dll", CharSet = System.Runtime.InteropServices.CharSet.Unicode)]
  static extern IntPtr FindWindowW(string c, string n);
  [System.Runtime.InteropServices.DllImport("user32.dll")]
  static extern bool PostMessageW(IntPtr w, int m, IntPtr a, IntPtr b);

  static void Post(int m) { PostMessageW(FindWindowW(null, "n3ldp tray"), m, IntPtr.Zero, IntPtr.Zero); }
}
