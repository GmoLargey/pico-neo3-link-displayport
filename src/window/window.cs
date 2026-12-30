// The window: installs both parts, shows what is connected and holds the common settings. The work is done by pc\*.ps1
// and headset\install.ps1.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Text.RegularExpressions;
using System.Threading;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Controls.Primitives;
using System.Windows.Media;
using System.Windows.Shapes;
using System.Windows.Threading;

[assembly:AssemblyTitle("Neo 3 Link")]

class State { // read in the background, shown by Show()
  public bool SteamVR, PicoLink /* installed */, PicoLinkRuns, Installed, Current, PicoBack, Cable, Dp, VrRuns;
  public string Adb, Usb = "" /* "", many, unauthorized, offline, device */, App = "", AppSeen = "";
  public bool AutoDp, NotNeo;
  public int Rate /* of the headset's display, 0 unknown */;
  public string Xr = "" /* what is set as OpenXR runtime instead of SteamVR */;

  public static State Read(State old, bool usb) {
    var s = new State { SteamVR = Pc.HasSteamVR,
                        PicoLink = Pc.HasPicoLink,
                        PicoLinkRuns = Pc.Running("PICO Link"),
                        Installed = Pc.Installed,
                        PicoBack = Pc.PicoDriverBack,
                        Cable = Headset.Cable(),
                        VrRuns = Pc.SteamVRRuns,
                        Adb = Pc.Adb(),
                        AppSeen = Pc.Get(Pc.Own, "headsetApp", ""),
                        Xr = Pc.XrOther() };
    s.Current = s.Installed && Pc.Current;
    if (s.Cable && !s.VrRuns) s.Rate = Headset.Rate();
    s.Dp = s.Cable && (s.VrRuns || s.Rate > 0 || Headset.Display());
    if (!usb && old != null) {
      s.Usb = old.Usb;
      s.App = old.App;
      s.AutoDp = old.AutoDp;
      s.NotNeo = old.NotNeo;
    } else if (s.Adb != null) {
      var l = new List<string>();
      Pc.Run(s.Adb, "devices", x => {
        if (x.Contains("\t")) l.Add(x.Split('\t') [1].Trim());
      }, 15);
      s.Usb = l.Count == 0 ? "" : l.Count > 1 ? "many" : l[0];
      if (s.Usb == "device") {
        string o = "";
        Pc.Run(
            s.Adb,
            "shell \"dumpsys package " + Pc.App +
                " | grep -m1 versionName; echo auto=$(getprop persist.streamassistant.dp_autostart); echo name=$(getprop pxr.vendorhw.product.name)$(getprop sys.pxr.product.name)\"",
            x => o += x + "\n", 15);
        var m = Regex.Match(o, @"versionName=(\S+)");
        s.App = m.Success ? m.Groups[1].Value : "";
        s.AutoDp = o.Contains("auto=1");
        s.NotNeo = o.Contains("name=") && o.IndexOf("Neo", StringComparison.OrdinalIgnoreCase) < 0;
        if (s.App != s.AppSeen && Directory.Exists(Pc.Target)) {
          Pc.Set(Pc.Own, "headsetApp", s.App);
          s.AppSeen = s.App;
        }
      }
    }
    return s;
  }
}

class Win {
  readonly Window w;
  readonly Dictionary<string, object> found = new Dictionary<string, object>();
  State s;
  bool busy, filling, usb = true, closed;
  readonly AutoResetEvent wake = new AutoResetEvent(false);

  T Get<T>(string n) {
    object o;
    if (!found.TryGetValue(n, out o)) found[n] = o = w.FindName(n);
    return (T)o;
  }

  TextBlock Text(string n) { return Get<TextBlock>(n); }

  Button Btn(string n) { return Get<Button>(n); }

  static Brush C(string c) { return (Brush) new BrushConverter().ConvertFromString(c); }

  static readonly Brush Good = C("#35C9A5"), Wait = C("#F2B84B"), Off = C("#5B737B"), Plain = C("#2B4852"),
                        Light = C("#EAF2F3"), Dark = C("#06251F");

  void Dot(string n, Brush b) { Get<Ellipse>(n).Fill = b; }

  Action pcDo, hmdDo;

  public Win() {
    using (var x = Assembly.GetExecutingAssembly().GetManifestResourceStream("window.xaml")) {
      w = (Window)System.Windows.Markup.XamlReader.Load(x);
    }
    using (var b = Art.Draw(64)) {
      var h = b.GetHbitmap();
      w.Icon = System.Windows.Interop.Imaging.CreateBitmapSourceFromHBitmap(
          h, IntPtr.Zero, Int32Rect.Empty, System.Windows.Media.Imaging.BitmapSizeOptions.FromEmptyOptions());
    }
    Text("version").Text = Pc.Version.Replace("-beta.", " beta ") + " by " + Pc.Author;
    Btn("pcButton").Click += (o, e) => pcDo();
    Btn("hmdButton").Click += (o, e) => hmdDo();
    Btn("hmdSelf").Click += (o, e) => BySelf();
    Btn("play").Click += (o, e) => {
      Pc.StartSteamVR();
      wake.Set();
    };
    Btn("again").Click += (o, e) => Vr("Restarting SteamVR...", Pc.RestartSteamVR);
    Btn("exit").Click += (o, e) => Vr("Closing SteamVR...", Pc.StopSteamVR);
    Btn("xr").Click += (o, e) => {
      var t = new Thread(() => {
        try {
          Pc.XrSteamVR();
        } catch (System.ComponentModel.Win32Exception) { /* permission refused */
        }
        Starter.Log("OpenXR runtime: " + (Pc.XrOther() == "" ? "SteamVR" : Pc.XrOther()));
        wake.Set();
      });
      t.IsBackground = true;
      t.Start();
    };
    Btn("reset").Click += (o, e) => {
      if (!Ask(
              "Set everything back to the defaults?\n\nThis covers the settings in this window, the hidden area, the lens file and everything under All settings. Your current values are kept in n3ldp.before-reset.ini."))
        return;
      if (Lighter.On || RoomCamera.Chosen != "") try {
          if (Lighter.On) Lighter.Set(false);
          if (RoomCamera.Chosen != "") RoomCamera.Set("");
        } catch (Exception x) {
          MessageBox.Show(w, "SteamVR's own settings could not be put back, so nothing was reset.\n\n" + x.Message,
                          "Neo 3 Link");
          return;
        }
      Pc.Reset();
      Fill();
      Starter.Log("settings reset");
      Show(s);
    };
    Btn("hidden").Click += (o, e) => Process.Start(Pc.Tool("n3ldp_hidden.exe"));
    Btn("mirror").Click += (o, e) => Tool("n3ldp_mirror.exe");
    Btn("ini").Click += (o, e) => Process.Start("notepad.exe", "\"" + Pc.Ini + "\"");
    Btn("update").Click += (o, e) => {
      did = "";
      if (Update.Known != "") {
        later = false;
        wanted = true;
        ShowUpdate("");
      } else
        LookForUpdate(true);
    };
    Btn("newsGet").Click += (o, e) => UpdateNow();
    Btn("newsPage").Click += (o, e) => {
      if (did != "")
        Update.News();
      else
        Update.Page();
    };
    Btn("newsLater").Click += (o, e) => {
      if (did != "")
        did = "";
      else
        later = true;
      ShowUpdate("");
    };
    Switched(Get<CheckBox>("updates"), on => {
      Update.Auto = on;
      ShowUpdate("");
      if (on) LookForUpdate(false);
    });
    ShowUpdate("");
    foreach (var n in new[] { "kofi", "sponsor" }) {
      var link = Btn(n);
      link.Click += (o, e) => Process.Start((string)link.ToolTip);
    }
    Btn("guide").Click += (o, e) => Process.Start(Pc.Guide + "#readme");
    Btn("help").Click += (o, e) => Process.Start(Pc.Guide + "/issues");
    GamesPage();
    Btn("offPc").Click += (o, e) => {
      if (Ask("Take the driver out of SteamVR" + (Pc.HasPicoLink ? " and put PICO Link's driver back" : "") +
              "?\n\nYour settings and the driver's files stay in " + Pc.Target +
              ". You can delete that folder afterwards."))
        Work("Removing from this PC", l => {
          Starter.Stop();
          int back = Games.UndoAll();
          if (back > 0) l("Games set to a Vive are back as they were: " + back);
          if (Lighter.On) {
            Lighter.Set(false);
            l("SteamVR's environment is back as it was.");
          }
          if (RoomCamera.Chosen != "") {
            RoomCamera.Set("");
            l("SteamVR's camera view is back as it was.");
          }
          int r = Pc.Script(@"pc\uninstall.ps1", "-Target '" + Pc.Target.Replace("'", "''") + "'", l);
          if (r == 0) Pc.Forget();
          return r;
        });
    };
    Btn("offHmd").Click += (o, e) => {
      if (Ask("Remove the app from the headset?\n\nThe headset has to be connected by USB."))
        Work("Removing from the headset", l => Pc.Script(@"headset\install.ps1", "-Uninstall", l));
    };
    var auto = Get<CheckBox>("auto");
    Switched(auto, on => {
      Pc.AutoStart = on;
      if (on)
        Starter.Launch();
      else
        Starter.Stop();
    });
    Slide("photons", "vsyncToPhotonsMs", v => { Text("photonsText").Text = Num(v) + " ms"; });
    Slide("scale", "renderScale", v => {
      Text("scaleText").Text =
          v.ToString("0.0", System.Globalization.CultureInfo.InvariantCulture) + "  (" + Eye(v) + ")";
      Text("scaleHelp").Text =
          "Raises the resolution per eye that SteamVR calls 100%. Default is 1.5. " +
          (v > 2.01 ? "Above 2.0 the gain is small and many games run out of graphics memory. " : "") +
          "In SteamVR, set Render Resolution to Custom and 100%, not Auto. Restart SteamVR to use a change.";
    });
    Switched(Get<CheckBox>("desktop"), on => Pc.Set(Pc.Ini, "desktopAtStart", on ? "1" : "0"));
    Switched(Get<CheckBox>("light"), Lighten);
    Switched(Get<CheckBox>("pads"), on => Pc.Set(Pc.Ini, "picoControllers", on ? "1" : "0"));
    foreach (var p in Pages) {
      string page = p;
      Get<RadioButton>("nav" + p).Checked += (o, e) => {
        foreach (var q in Pages)
          Get<StackPanel>("page" + q).Visibility = q == page ? Visibility.Visible : Visibility.Collapsed;
      };
    }
    foreach (int hz in new[] { 72, 90 }) {
      int h = hz;
      Get<RadioButton>("hz" + h).Checked += (o, e) => {
        if (!filling) SetRate(h);
      };
    }
    foreach (var p in new[] { "Hips", "Feet", "Knees", "Chest", "Elbows" }) {
      string key = "body" + p;
      var c = new CheckBox { Content = p, Margin = new Thickness(0, 0, 18, 0), Tag = key };
      Switched(c, on => Pc.Set(Pc.Ini, key, on ? "1" : "0"));
      Get<WrapPanel>("parts").Children.Add(c);
    }
    Switched(Get<CheckBox>("handsOn"), on => {
      Pc.Set(Pc.Ini, "handTracking", on ? "1" : "0");
      HandsOn(on);
    });
    Switched(Get<CheckBox>("handPads"), on => {
      Pc.Set(Pc.Ini, "handsAsControllers", on ? "1" : "0");
      HandsOn(true);
    });
    Btn("gestures").Click += (o, e) => {
      if (hands == null) hands = Gestures();
      if (hands.Owner == null) hands.Owner = w;
      hands.Show();
      hands.Activate();
    };
    Small("pictureMore", "Sharpening", "sharpness", 0, 100, 5, 0, 100, " %");
    Small("pictureMore", "Brightness", "brightness", 50, 150, 5, 1, 100, " %");
    Small("pictureMore", "Contrast", "contrast", 50, 150, 5, 1, 100, " %");
    Small("pictureMore", "Saturation", "saturation", 0, 200, 5, 1, 100, " %");
    Small("pictureMore", "Vibrance", "vibrance", -100, 100, 5, 0, 100, " %");
    Small("fringes", "Red", "fringeRed", -40, 40, 1, 0, 1, "");
    Small("fringes", "Blue", "fringeBlue", -40, 40, 1, 0, 1, "");
    Small("tracking", "Smoothing", "controllerSmoothMs", 0, 200, 5, 60, 1, " ms");
    Small("tracking", "Sensitivity", "controllerSensitivity", 25, 300, 5, 1, 100, " %");
    Small("tracking", "Fast lead", "controllerExtraMs", 0, 40, 1, 0, 1, " ms");
    Small("depth", "Eye depth", "eyeDepthMm", 0, 60, 1, 38, 1, " mm");
    Small("cameraMore", "Camera angle", "usbCameraAngle", 40, 120, 1, 70, 1, "°");
    foreach (var d in new[] { "0", "90", "180", "270" }) {
      string turn = d;
      Get<RadioButton>("turn" + d).Checked += (o, e) => {
        if (!filling) CameraLook("usbCameraTurn", turn);
      };
    }
    Switched(Get<CheckBox>("cameraMirror"), on => Pc.Set(Pc.Ini, "usbCameraMirror", on ? "1" : "0"));
    Switched(Get<CheckBox>("cameraFill"), on => CameraLook("usbCameraFill", on ? "1" : "0"));
    Get<RadioButton>("navCamera").Checked += (o, e) => {
      cameraSaid = "";
      LookForCameras();
    };
    Small("room", "Floor height", "floorHeightCm", -30, 30, 1, 0, 1, " cm");
    w.MaxHeight = SystemParameters.WorkArea.Height;
    w.SourceInitialized += (o, e) =>
        System.Windows.Interop.HwndSource.FromHwnd(new System.Windows.Interop.WindowInteropHelper(w).Handle)
            .AddHook(Hook);
    w.Activated += (o, e) => {
      Fill();
      usb = true;
      wake.Set();
    };
    w.Closing += (o, e) => closed = true;
    w.Closed += (o, e) => wake.Set();
    Fill();
  }

  // not Click: screen readers switch without one
  void Switched(CheckBox c, Action<bool> a) {
    c.Checked += (o, e) => {
      if (!filling) a(true);
    };
    c.Unchecked += (o, e) => {
      if (!filling) a(false);
    };
  }

  void Lighten(bool on) { // takes a few seconds with SteamVR closed
    var c = Get<CheckBox>("light");
    var t = Text("lightText");
    c.IsEnabled = false;
    t.Text = "Changing SteamVR's settings...";
    t.Visibility = Visibility.Visible;
    var th = new Thread(() => {
      string bad = "";
      try {
        Lighter.Set(on);
      } catch (Exception e) {
        bad = e.Message;
      }
      Starter.Log("SteamVR environment " + (on ? "optimised" : "put back") + (bad != "" ? ": " + bad : ""));
      bool runs = Pc.SteamVRRuns;
      w.Dispatcher.BeginInvoke((Action)(() => {
        filling = true;
        c.IsChecked = Lighter.On;
        filling = false;
        c.IsEnabled = true;
        t.Text = bad != "" ? bad : runs ? "Restart SteamVR to finish." : "Done.";
      }));
    });
    th.IsBackground = true;
    th.Start();
  }

  // ---- the Camera page: one button for each USB camera on this PC
  List<string> cameras = Webcams.Test; // null: still looking
  string camerasShown;                 // what the buttons were made for
  bool looking, lookAgain, choosing;

  void LookForCameras() { // when the page is opened, and while it is open, when something is plugged in
    if (Get<StackPanel>("pageCamera").Visibility != Visibility.Visible) return;
    if (looking) {
      lookAgain = true;
      return;
    }
    looking = true;
    var t = new Thread(() => {
      var l = Webcams.Names();
      w.Dispatcher.BeginInvoke((Action)(() => {
        looking = false;
        cameras = l;
        ShowCameras();
        if (lookAgain) {
          lookAgain = false;
          LookForCameras();
        }
      }));
    });
    t.IsBackground = true;
    t.Start();
  }

  void CameraLook(string key, string value) { // SteamVR keeps the shape of the picture until it is restarted
    Pc.Set(Pc.Ini, key, value);
    Text("cameraEdges").Visibility =
        Pc.SteamVRRuns && RoomCamera.Chosen != "" ? Visibility.Visible : Visibility.Collapsed;
  }

  void ShowCameras() {
    if (choosing) return;
    string chosen = RoomCamera.Chosen;
    var there = cameras ?? new List<string>();
    string all = chosen + "\n" + string.Join("\n", there);
    bool gone = chosen != "" && !there.Any(x => RoomCamera.Is(x, chosen));
    var p = Get<WrapPanel>("cameras");
    if (all != camerasShown) {
      camerasShown = all;
      p.Children.Clear();
      var names = new List<string> { "" };
      names.AddRange(there);
      if (gone) names.Add(chosen);
      string on = names.FirstOrDefault(x => RoomCamera.Is(x, chosen)) ?? "";
      foreach (var n in names) {
        string name = n;
        var b = new RadioButton { GroupName = "camera", Content = name == "" ? "Off" : name, IsChecked = name == on,
                                  Margin = new Thickness(0, 0, 8, 8) };
        System.Windows.Automation.AutomationProperties.SetAutomationId(b, "camera_" + (name == "" ? "off" : name));
        b.Checked += (o, e) => ChooseCamera(name);
        p.Children.Add(b);
      }
    }
    Say("cameraText", cameras == null      ? "Looking for cameras..."
                      : gone               ? "This camera is not connected to the PC."
                      : cameras.Count == 0 ? "No USB camera found. Plug one into this PC."
                                           : cameraSaid);
  }

  string cameraSaid = "";

  void Say(string text, string what) {
    Text(text).Text = what;
    Text(text).Visibility = what == "" ? Visibility.Collapsed : Visibility.Visible;
  }

  void ChooseCamera(string name) { // takes a few seconds with SteamVR closed
    bool was = RoomCamera.Chosen != "";
    choosing = true;
    Get<WrapPanel>("cameras").IsEnabled = false;
    Say("cameraText", "Changing SteamVR's settings...");
    var t = new Thread(() => {
      string bad = "";
      try {
        RoomCamera.Set(name);
      } catch (Exception e) {
        bad = e.Message;
      }
      Starter.Log("camera: " + (name == "" ? "off" : name) + (bad != "" ? ", " + bad : ""));
      bool runs = Pc.SteamVRRuns;
      w.Dispatcher.BeginInvoke((Action)(() => {
        choosing = false;
        Get<WrapPanel>("cameras").IsEnabled = true;
        cameraSaid = bad != "" ? bad : runs && name != "" && !was ? "Restart SteamVR to finish." : "Done.";
        camerasShown = null;
        ShowCameras();
      }));
    });
    t.IsBackground = true;
    t.Start();
  }

  void Slide(string name, string key, Action<double> show) { // shows at once, saves when the slider rests
    var sl = Get<Slider>(name);
    var save = new DispatcherTimer { Interval = TimeSpan.FromMilliseconds(300) };
    save.Tick += (o, e) => {
      save.Stop();
      Pc.Set(Pc.Ini, key,
             name == "photons" && sl.Value == Pc.TimingFor(Pc.Get(Pc.Ini, "displayFrequency", "90")) ? "0"
                                                                                                     : Num(sl.Value));
    };
    sl.ValueChanged += (o, e) => {
      show(sl.Value);
      if (!filling) {
        save.Stop();
        save.Start();
      }
    };
    show(sl.Value);
  }

  static readonly string[] Pages = { "Home", "Picture", "Tracking", "Camera", "Games", "System", "Advanced" };
  readonly List<Slider> small = new List<Slider>(); // the short ones: Tag is {key, default, factor}

  void Small(string panel, string label, string key, double lo, double hi, double step, double def, double factor,
             string unit) {
    bool quick = panel == "pictureMore" || panel == "fringes" || panel == "cameraMore"; // seen at once in the headset
    var name = new TextBlock { Text = label, Width = 130, VerticalAlignment = VerticalAlignment.Center };
    var value =
        new TextBlock { Width = 64, TextAlignment = TextAlignment.Right, VerticalAlignment = VerticalAlignment.Center };
    var sl = new Slider { Minimum = lo,
                          Maximum = hi,
                          SmallChange = step,
                          LargeChange = step,
                          TickFrequency = step,
                          IsSnapToTickEnabled = true,
                          VerticalAlignment = VerticalAlignment.Center,
                          Tag = new object[] { key, def, factor } };
    System.Windows.Automation.AutomationProperties.SetAutomationId(sl, key);
    System.Windows.Automation.AutomationProperties.SetName(sl, label);
    DockPanel.SetDock(value, Dock.Right);
    var row = new DockPanel { Margin = new Thickness(0, 10, 0, 0) };
    row.Children.Add(name);
    row.Children.Add(value);
    row.Children.Add(sl);
    Get<StackPanel>(panel).Children.Add(row);
    small.Add(sl);
    var save = new DispatcherTimer { Interval = TimeSpan.FromMilliseconds(quick ? 60 : 300) };
    save.Tick += (o, e) => {
      save.Stop();
      if (panel == "cameraMore")
        CameraLook(key, Num(sl.Value / factor));
      else
        Pc.Set(Pc.Ini, key, Num(sl.Value / factor));
    };
    Action show = () => value.Text = Num(sl.Value) + unit;
    sl.ValueChanged += (o, e) => {
      show();
      if (!filling) {
        save.Stop();
        save.Start();
      }
    };
    show();
  }

  // as GetRecommendedRenderTargetSize in hmd.h
  static string Eye(double k) { return (int)(1832 * k / 4 + 1e-6) * 4 + " × " + (int)(1920 * k / 4 + 1e-6) * 4; }

  void HandsOn(bool on) {
    Get<CheckBox>("handPads").IsEnabled = on;
    if (hands == null) return;
    bool pads = on && Pc.Get(Pc.Ini, "handsAsControllers", "0") != "0";
    pointing.Visibility = pads ? Visibility.Collapsed : Visibility.Visible;
    pointingOff.Visibility = pads ? Visibility.Visible : Visibility.Collapsed;
  }

  // ---- what the gestures of the bare hands do, in a window of its own. One row of buttons for each choice, Tag is
  // {key in n3ldp.ini, value, default}
  Window hands;
  UIElement pointing, pointingOff;
  readonly List<RadioButton> choices = new List<RadioButton>();

  Window Gestures() {
    string[] palm = { "none",     "Nothing",    "menu",       "SteamVR menu", "recenter",
                      "Recentre", "screenshot", "Screenshot", "mute",         "Mute mic" },
             point = { "none", "Nothing", "click", "Click", "rightclick", "Right click" };
    var all = new StackPanel { Margin = new Thickness(24, 18, 24, 22) };
    all.Children.Add(Words("Hand gestures", "Title", 0, 0));
    ((TextBlock)all.Children[0]).Margin = new Thickness(2, 0, 0, 0);
    all.Children.Add(Words("Changes work at once, also while you play.", "Dim", 2, 14));
    var up = new StackPanel();
    up.Children.Add(Words("Palm to your face", "Head", 0, 0));
    up.Children.Add(Beside("palm_index", "Index finger pinch", Choice("Right hand", "gestureRightPalm", "menu", palm),
                           Choice("Left hand", "gestureLeftPalm", "none", palm)));
    up.Children.Add(Beside("palm_middle", "Middle finger pinch",
                           Choice("Right hand", "gestureRightPalmMiddle", "none", palm),
                           Choice("Left hand", "gestureLeftPalmMiddle", "none", palm)));
    up.Children.Add(Words(
        "Gets in the way in a game? Set it to Nothing. VRChat uses the left palm and index finger for its own menu.",
        "Small", 10, 0));
    all.Children.Add(Card(up, 0));
    var three = new UniformGrid { Columns = 3, Margin = new Thickness(0, 6, 0, 0) };
    three.Children.Add(Below("point_index", "Index finger pinch", Choice(null, "gesturePinch", "click", point)));
    three.Children.Add(Below("point_middle", "Middle finger pinch", Choice(null, "gesturePinchMiddle", "none", point)));
    three.Children.Add(Below("fist", "Fist", Choice(null, "gestureFist", "none", point)));
    var down = new StackPanel();
    down.Children.Add(Words("Pointing at SteamVR's menu, either hand", "Head", 0, 0));
    down.Children.Add(pointing = three);
    down.Children.Add(
        pointingOff = Words("Your hands act as controllers: a pinch is the trigger, a fist is the grip.", "Dim", 6, 0));
    all.Children.Add(Card(down, 12));
    var g = Extra("Hand gestures", 820, all);
    hands = g;
    bool old = filling;
    filling = true;
    foreach (var b in choices) {
      var t = (string[])b.Tag;
      b.IsChecked = Pc.Get(Pc.Ini, t[0], t[2]) == t[1];
    }
    filling = old;
    HandsOn(Pc.Get(Pc.Ini, "handTracking", "0") != "0");
    return g;
  }

  // a second window, which is only hidden when it is closed
  Window Extra(string title, double wide, UIElement all) {
    var g = new Window { Title = "Neo 3 Link - " + title,
                         Width = wide,
                         SizeToContent = SizeToContent.Height,
                         MaxHeight = SystemParameters.WorkArea.Height,
                         ResizeMode = ResizeMode.NoResize,
                         ShowInTaskbar = false,
                         WindowStartupLocation = WindowStartupLocation.CenterOwner,
                         Background = w.Background,
                         Foreground = w.Foreground,
                         FontFamily = w.FontFamily,
                         FontSize = w.FontSize,
                         UseLayoutRounding = true,
                         Icon = w.Icon,
                         Content = new ScrollViewer { VerticalScrollBarVisibility = ScrollBarVisibility.Auto,
                                                      Content = all } };
    foreach (var k in w.Resources.Keys) g.Resources[k] = w.Resources[k];
    TextOptions.SetTextFormattingMode(g, TextFormattingMode.Display);
    g.Closing += (o, e) => {
      if (!closed) {
        e.Cancel = true;
        g.Hide();
        w.Activate();
      }
    };
    g.PreviewKeyDown += (o, e) => {
      if (e.Key == System.Windows.Input.Key.Escape) g.Close();
    };
    return g;
  }

  TextBlock Words(string text, string style, double top, double bottom) {
    return new TextBlock { Text = text, Style = (Style)w.Resources[style], Margin = new Thickness(0, top, 0, bottom) };
  }

  Border Card(UIElement child, double top) {
    return new Border { Style = (Style)w.Resources["Card"], Margin = new Thickness(0, top, 0, 0), Child = child };
  }

  // made by tools/gen_hands.cpp. The fingers that count are green
  static Image Hand(string name, double size) { return Picture(name, size, size); }

  static Image Picture(string name, double wide, double high) {
    using (var s = Assembly.GetExecutingAssembly().GetManifestResourceStream(name + ".png")) {
      var p = new System.Windows.Media.Imaging
                  .PngBitmapDecoder(s, System.Windows.Media.Imaging.BitmapCreateOptions.None,
                                    System.Windows.Media.Imaging.BitmapCacheOption.OnLoad)
                  .Frames[0];
      var i = new Image { Source = p, Width = wide, Height = high };
      RenderOptions.SetBitmapScalingMode(i, BitmapScalingMode.HighQuality);
      return i;
    }
  }

  UIElement Beside(string picture, string title, params UIElement[] rows) {
    var d = new DockPanel { Margin = new Thickness(0, 8, 0, 0) };
    var i = Hand(picture, 116);
    DockPanel.SetDock(i, Dock.Left);
    d.Children.Add(i);
    var s = new StackPanel { Margin = new Thickness(18, 0, 0, 0), VerticalAlignment = VerticalAlignment.Center };
    s.Children.Add(new TextBlock { Text = title });
    foreach (var r in rows) s.Children.Add(r);
    d.Children.Add(s);
    return d;
  }

  UIElement Below(string picture, string title, UIElement row) {
    var s = new StackPanel();
    s.Children.Add(Hand(picture, 116));
    s.Children.Add(new TextBlock { Text = title, HorizontalAlignment = HorizontalAlignment.Center,
                                   Margin = new Thickness(0, 6, 0, 0) });
    ((FrameworkElement)row).HorizontalAlignment = HorizontalAlignment.Center;
    s.Children.Add(row);
    return s;
  }

  UIElement Choice(string label, string key, string def, string[] what) {
    var row = new StackPanel { Orientation = Orientation.Horizontal, Margin = new Thickness(0, 8, 0, 0) };
    if (label != null)
      row.Children.Add(new TextBlock { Text = label, Width = 88, Foreground = C("#9DB4BA"),
                                       VerticalAlignment = VerticalAlignment.Center });
    for (int i = 0; i < what.Length; i += 2) {
      string value = what[i];
      var b = new RadioButton { Content = what[i + 1],
                                GroupName = key,
                                Tag = new[] { key, value, def },
                                Padding = new Thickness(10, 4, 10, 4),
                                Margin = new Thickness(0, 0, i + 2 < what.Length ? 6 : 0, 0),
                                VerticalAlignment = VerticalAlignment.Center,
                                Style = (Style)w.Resources[typeof(RadioButton)] };
      System.Windows.Automation.AutomationProperties.SetAutomationId(b, key + "_" + value);
      System.Windows.Automation.AutomationProperties.SetName(b, (label ?? key) + ": " + what[i + 1]);
      b.Checked += (o, e) => {
        if (!filling) Pc.Set(Pc.Ini, key, value);
      };
      row.Children.Add(b);
      choices.Add(b);
    }
    return row;
  }

  // ---- the page for games that need something else than Oculus Touch, see games.cs
  Window steps;
  bool listed;

  void GamesPage() {
    foreach (var t in new[] { "No hands", "Hands in wrong place", "Wrong height", "Doesn't start" }) {
      var b = new ToggleButton { Content = t, Style = (Style)w.Resources["Pick"] };
      System.Windows.Automation.AutomationProperties.SetName(b, t);
      b.Click += (o, e) => GameShown();
      Get<WrapPanel>("wrong").Children.Add(b);
    }
    var c = Get<ComboBox>("game");
    c.AddHandler(TextBoxBase.TextChangedEvent, new TextChangedEventHandler((o, e) => {
                   trouble = "";
                   GameShown();
                 }));
    c.SelectionChanged += (o, e) => w.Dispatcher.BeginInvoke((Action)GameShown);
    foreach (var n in new[] { "Yes", "Partly", "No" }) Get<RadioButton>("helped" + n).Checked += (o, e) => GameShown();
    Get<RadioButton>("navGames").Checked += (o, e) => {
      if (!listed) c.ItemsSource = Games.All();
      if (!listed && c.Items.Count > 0 && ((Game)c.Items[0]).Last > 0) c.SelectedIndex = 0; // the one just played
      listed = true;
      GameShown();
    };
    w.Activated += (o, e) => { // back from SteamVR's settings
      if (listed) GameShown();
    };
    Btn("steps").Click += (o, e) => {
      if (steps == null) {
        steps = Steps();
        steps.Owner = w;
      }
      steps.Show();
      steps.Activate();
    };
    Btn("report").Click += (o, e) => Process.Start(GameReport());
    Btn("vive").Click += (o, e) => GameSet(false);
    Btn("viveUndo").Click += (o, e) => GameSet(true);
    var look =
        new DispatcherTimer { Interval = TimeSpan.FromSeconds(1) }; // the driver writes each fit into its settings
    look.Tick += (o, e) => {
      GameShown();
      if (!Fitting) look.Stop();
    };
    Btn("fit").Click += (o, e) => {
      Pc.Set(Pc.Ini, "fitHands", Fitting ? "0" : "1");
      if (Fitting) look.Start();
      GameShown();
    };
    Btn("fitUndo").Click += (o, e) => {
      Games.FitUndo(Chosen());
      GameShown();
    };
  }

  static bool Fitting {
    get { return Pc.Number("fitHands", 0) != 0; }
  }

  bool setting;                     // SteamVR's settings are being changed
  string trouble = "", undone = ""; // undone: the game put back last
  const string Apply = "Restart the game to apply. If nothing changes, restart SteamVR too.";

  void GameSet(bool undo) {
    var g = Chosen();
    if (g == null || setting) return;
    setting = true;
    trouble = "";
    GameShown();
    var t = new Thread(() => {
      string bad = "";
      try {
        if (undo)
          Games.Undo(g.Key);
        else
          Games.Vive(g);
      } catch (Exception e) {
        bad = e.Message;
      }
      Starter.Log((undo ? "Vive undone for " : "Vive set for ") + g.Key + (bad != "" ? ": " + bad : ""));
      w.Dispatcher.BeginInvoke((Action)(() => {
        setting = false;
        trouble = bad;
        undone = undo && bad == "" ? g.Key : "";
        GameShown();
      }));
    });
    t.IsBackground = true;
    t.Start();
  }

  Game Chosen() {
    string t = Get<ComboBox>("game").Text.Trim();
    return Get<ComboBox>("game").Items.Cast<Game>().FirstOrDefault(
        g => string.Equals(g.Name, t, StringComparison.CurrentCultureIgnoreCase));
  }

  IEnumerable<string> Wrong() {
    return Get<WrapPanel>("wrong")
        .Children.Cast<ToggleButton>()
        .Where(b => b.IsChecked == true)
        .Select(b => (string)b.Content);
  }

  string Helped() {
    return new[] { "Yes", "Partly", "No" }.FirstOrDefault(n => Get<RadioButton>("helped" + n).IsChecked == true) ?? "";
  }

  void GameShown() {
    string name = Get<ComboBox>("game").Text.Trim();
    var g = Chosen();
    var n = Games.Look(g);
    bool vive = n.Vive && n.Hmd, undo = Games.CanUndo(g), can = !undo && !vive && !n.Driver && Games.Can(g);
    Text("shown").Text = setting                        ? "One moment..."
                         : trouble != ""                ? trouble
                         : g != null && undone == g.Key ? "Back as it was. " + Apply
                         : name == ""                   ? "Choose the game first."
                         : g == null                    ? "Not in Steam's list. You can report it all the same."
                         : n.Driver                     ? "The driver has its own setting for this game already."
                         : vive                         ? "This game now sees a Vive. " + Apply
                         : n.Vive                       ? "The controllers pass for a Vive's, the headset does not."
                         : n.As != ""                   ? "This game sees " + Games.Called(n.As) + " controllers."
                         : can                          ? "Not changed for this game yet."
                                                        : "A newer game. It only works by hand: Show me how.";
    Get<Ellipse>("shownDot").Fill = g != null && (n.Driver || vive)        ? Good
                                    : trouble != "" || g != null && n.Vive ? Wait
                                                                           : Off;
    Btn("vive").Visibility = undo ? Visibility.Collapsed : Visibility.Visible;
    Btn("viveUndo").Visibility = undo ? Visibility.Visible : Visibility.Collapsed;
    Btn("vive").IsEnabled = can && !setting;
    Btn("viveUndo").IsEnabled = !setting;
    string fit = Games.Fit(g);
    bool runs = Pc.SteamVRRuns;
    Text("fitText").Text = Fitting     ? "Hold grip in the game now. As often as you like, then press Done."
                           : fit != "" ? "Moved for this game."
                           : runs      ? "Start the game first."
                                       : "Start SteamVR and the game first.";
    Get<Ellipse>("fitDot").Fill = Fitting ? Wait : fit != "" ? Good : Off;
    Btn("fit").Content = Fitting ? "Done" : "Fit my hands";
    Btn("fit").IsEnabled = runs || Fitting;
    Btn("fitUndo").Visibility = fit != "" && !Fitting ? Visibility.Visible : Visibility.Collapsed;
    Btn("report").IsEnabled = name != "" && Wrong().Any() && Helped() != "";
  }

  public string GameReport() {
    var g = Chosen();
    return Games.Report(g != null ? g.Name : Get<ComboBox>("game").Text.Trim(), g, Wrong(), Helped(), Games.Look(g),
                        s.Rate);
  }

  Window Steps() {
    var all = new StackPanel { Margin = new Thickness(24, 18, 24, 22) };
    all.Children.Add(Words("Show a game a Vive", "Title", 0, 0));
    ((TextBlock)all.Children[0]).Margin = new Thickness(2, 0, 0, 0);
    all.Children.Add(
        Words("Start SteamVR and the game first. All of this is in SteamVR's own settings.", "Dim", 2, 12));
    var four = new UniformGrid { Columns = 2, Margin = new Thickness(-6, 0, -6, 0) };
    four.Children.Add(Step(1, "SteamVR > Settings > Controllers > Manage Controller Bindings."));
    four.Children.Add(Step(2, "Choose your game. Not there? Show More Applications."));
    four.Children.Add(Step(3, "Press Edit, then Options at the top right."));
    four.Children.Add(Step(4, "Compatibility Mode: Vive Controller. Tick Simulate HMD. Close, then restart the game."));
    all.Children.Add(four);
    all.Children.Add(
        Words("Hands there, but in the wrong place? Controller Offsets, in the same list, moves and turns them.", "Dim",
              10, 0));
    all.Children.Add(Words("To undo it, choose the default binding of that game again.", "Dim", 2, 0));
    return Extra("Show a game a Vive", 860, all);
  }

  UIElement Step(int n, string text) {
    var p = new StackPanel();
    p.Children.Add(Picture("step" + n, 380, 200));
    var t = Words(n + ".  " + text, "Dim", 8, 0);
    t.Foreground = Light;
    p.Children.Add(t);
    var c = Card(p, 0);
    c.Margin = new Thickness(6);
    c.Padding = new Thickness(9, 9, 9, 11);
    return c;
  }

  void Ready(bool on) {
    foreach (var p in new[] { "Picture", "Tracking", "Camera", "Advanced" }) Get<StackPanel>("page" + p).IsEnabled = on;
    Get<Border>("files").IsEnabled = on;
  }

  string vr = ""; // while SteamVR is being closed or restarted

  void Vr(string what, Action a) {
    if (vr != "") return;
    vr = what;
    Starter.Log(what);
    Show(s);
    var t = new Thread(() => {
      try {
        a();
      } catch (Exception e) {
        Starter.Log(e.Message);
      }
      w.Dispatcher.BeginInvoke((Action)(() => {
        vr = "";
        wake.Set();
      }));
    });
    t.IsBackground = true;
    t.Start();
  }

  int asked, missed;
  bool taken;
  DateTime askedAt; // the refresh rate just chosen, until the headset has left DisplayPort mode
  bool Changing {
    get {
      return asked != 0 && taken && s.Rate > 0 && s.Rate != asked && (DateTime.UtcNow - askedAt).TotalSeconds < 15;
    }
  }

  void SetRate(int hz) {
    missed = 0;
    asked = hz;
    askedAt = DateTime.UtcNow;
    taken = Environment.GetEnvironmentVariable("N3LDP_TARGET") != null ||
            Headset.SetRate(hz); /* tests leave the headset alone */
    if (taken && Environment.GetEnvironmentVariable("N3LDP_TARGET") == null) Repeat(hz, s.Rate > 0);
    Starter.Log("asked the headset for " + hz + " Hz: " + (taken ? "sent" : "failed"));
    if (taken) Pc.Set(Pc.Ini, "displayFrequency", hz.ToString());
    Show(s);
    wake.Set();
  }

  // one message can get lost, seen right after SteamVR was closed. The same rate again does nothing, so repeat until
  // the headset leaves DisplayPort mode.
  void Repeat(int hz, bool dp) {
    var t = new Thread(() => {
      int n = 1;
      for (; n < (dp ? 30 : 10) && asked == hz && !closed; n++) {
        Thread.Sleep(200);
        if (dp && Headset.Rate() == 0) break;
        if (!Headset.SetRate(hz)) break;
      }
      Starter.Log("asked " + n + " times for " + hz + " Hz");
      wake.Set();
    });
    t.IsBackground = true;
    t.Start();
  }

  string timedFor = "";

  void ShowRate() {
    bool fresh = (DateTime.UtcNow - askedAt).TotalSeconds < 15;
    // DisplayPort mode runs again, or still
    if (asked != 0 && s.Rate > 0 && !fresh) {
      missed = s.Rate != asked ? asked : 0;
      asked = 0;
    }
    if (s.Rate > 0 && !fresh && File.Exists(Pc.Ini) && Pc.Get(Pc.Ini, "displayFrequency", "90") != s.Rate.ToString())
      Pc.Set(Pc.Ini, "displayFrequency", s.Rate.ToString()); // changed in PICO Link
    string hz = Pc.Get(Pc.Ini, "displayFrequency", "90");
    // the usual timing goes with the rate
    if (hz != timedFor) {
      bool was = filling;
      filling = true;
      Get<Slider>("photons").Value = Pc.Timing;
      filling = was;
      timedFor = hz;
    }
    string now = fresh && taken ? asked.ToString()
                 : s.Rate > 0   ? s.Rate.ToString()
                                : Pc.Get(Pc.Ini, "displayFrequency", "90");
    bool old = filling;
    filling = true;
    Get<RadioButton>("hz72").IsChecked = now == "72";
    Get<RadioButton>("hz90").IsChecked = now == "90";
    filling = old;
    Get<RadioButton>("hz72").IsEnabled = Get<RadioButton>("hz90").IsEnabled = s.Cable && !s.VrRuns;
    Text("hzText").Text =
        s.VrRuns               ? "Close SteamVR to change this."
        : !s.Cable             ? "Plug the DisplayPort cable into the headset to change this."
        : asked != 0 && !taken ? "The headset did not take it. Unplug the cable, plug it in again and try once more."
        : missed != 0          ? "The headset stayed at " + s.Rate + " Hz. Choose " + missed + " Hz again."
        : Changing             ? "Changing to " + asked + " Hz..."
        : asked != 0
            ? "Set to " + asked + " Hz. Start DisplayPort mode in the headset again, then SteamVR."
            : "After a change the headset goes back to standalone. Start DisplayPort mode again, then SteamVR.";
  }

  bool later, asking, wanted;
  // the bar was put away; a question to GitHub is under way; the user asked to see the bar; what an update has just
  // done
  string did = "";

  void ShowUpdate(string answer) { // the line under the version, and the bar on top when there is something newer
    string t = Update.Known;
    var b = Btn("update");
    b.Content = t != "" ? Update.Say(t) + " is out" : answer != "" ? answer : "Check for updates";
    b.Foreground = t != "" ? Good : C("#9DB4BA");
    b.IsEnabled = !asking;
    Text("newsText").Text =
        t == "" ? "" : Update.Say(t) + " is out. You have " + Update.Say(Pc.Version).ToLowerInvariant() + ".";
    if (did != "") Text("newsText").Text = did;
    Get<Border>("news").Visibility =
        did != "" || t != "" && !later && (Update.Auto || wanted) ? Visibility.Visible : Visibility.Collapsed;
    Btn("newsGet").Visibility = did == "" ? Visibility.Visible : Visibility.Collapsed;
    Btn("newsGet").IsEnabled = !busy;
    Btn("newsLater").Content = did == "" ? "Later" : "OK";
  }

  // by hand it always asks and says what came out; by itself at most once an hour, and quietly
  void LookForUpdate(bool asked) {
    if (asking || !asked && (!Update.Auto || !Update.Due(1))) return;
    asking = true;
    if (asked) {
      later = false;
      wanted = true;
    }
    ShowUpdate(asked ? "Checking..." : "");
    Update.Ask(ok => w.Dispatcher.BeginInvoke((Action)(() => {
      asking = false;
      ShowUpdate(!asked ? "" : ok ? "You have the newest version" : "GitHub can't be reached. Try again");
    })));
  }

  void UpdateNow() { // SteamVR stays open until the download is there and has been checked
    string tag = Update.Known;
    if (busy || tag == "") return;
    if (Pc.SteamVRRuns && !Ask("SteamVR has to close for the update. Save your game first.\n\nUpdate now?")) return;
    later = true;
    ShowUpdate("");
    Work("Updating to " + Update.Say(tag).ToLowerInvariant(), l => {
      bool ok = false;
      try {
        string exe = Update.Fetch(tag, l);
        if (Pc.SteamVRRuns) {
          l("Closing SteamVR...");
          Pc.StopSteamVR();
        }
        Pc.CloseTools();
        l("Starting the new version. It takes over from this window.");
        Starter.Log("update: " + Pc.Version + " hands over to " + tag);
        Process.Start(new ProcessStartInfo(exe, "--update") { UseShellExecute = false });
        ok = true;
        return 0;
      } finally {
        if (!ok)
          w.Dispatcher.BeginInvoke((Action)(() => {
            later = false;
            wanted = true;
            ShowUpdate("");
          }));
      }
    });
  }

  void Updated() {
    did = "Updated to " + Update.Say(Pc.Version).ToLowerInvariant() + ".";
    string app = Pc.Get(Pc.Own, "headsetApp", "");
    if (app != "" && app != Pc.AppVersion)
      did += " The headset app has an update too: connect the headset by USB and press Update.";
    ShowUpdate("");
  }

  static string Num(double v) { return v.ToString("0.##", System.Globalization.CultureInfo.InvariantCulture); }

  IntPtr Hook(IntPtr h, int m, IntPtr a, IntPtr b, ref bool done) {
    if (m == 0x219) {
      usb = true;
      wake.Set();
      LookForCameras();
    }
    return IntPtr.Zero;
  }

  bool Ask(string q) {
    return MessageBox.Show(w, q, "Neo 3 Link", MessageBoxButton.OKCancel, MessageBoxImage.Question) ==
           MessageBoxResult.OK;
  }

  void Tool(string n) {
    if (Pc.SteamVRRuns)
      Process.Start(Pc.Tool(n));
    else
      MessageBox.Show(w, "Start SteamVR first.", "Neo 3 Link", MessageBoxButton.OK, MessageBoxImage.Information);
  }

  void Fill() { // settings from the files, which may have been edited by hand or from inside VR
    filling = true;
    bool there = File.Exists(Pc.Ini);
    Ready(there);
    Get<Slider>("photons").Value = Pc.Timing;
    timedFor = Pc.Get(Pc.Ini, "displayFrequency", "90");
    Get<Slider>("scale").Value = Pc.Number("renderScale", 1.5);
    foreach (var sl in small) {
      var t = (object[])sl.Tag;
      sl.Value = Pc.Number((string)t[0], (double)t[1]) * (double)t[2];
    }
    bool bare = Pc.Get(Pc.Ini, "handTracking", "0") != "0";
    Get<CheckBox>("handsOn").IsChecked = bare;
    HandsOn(bare);
    Get<CheckBox>("handPads").IsChecked = Pc.Get(Pc.Ini, "handsAsControllers", "0") != "0";
    foreach (var b in choices) {
      var t = (string[])b.Tag;
      b.IsChecked = Pc.Get(Pc.Ini, t[0], t[2]) == t[1];
    }
    foreach (CheckBox c in Get<WrapPanel>("parts").Children) c.IsChecked = Pc.Get(Pc.Ini, (string)c.Tag, "0") == "1";
    if (Get<CheckBox>("light").IsEnabled) Get<CheckBox>("light").IsChecked = Lighter.On;
    ShowCameras();
    LookForCameras();
    string turned = Pc.Get(Pc.Ini, "usbCameraTurn", "0");
    Get<RadioButton>(turned == "90" || turned == "180" || turned == "270" ? "turn" + turned : "turn0").IsChecked = true;
    Get<CheckBox>("cameraMirror").IsChecked = Pc.Get(Pc.Ini, "usbCameraMirror", "0") != "0";
    Get<CheckBox>("cameraFill").IsChecked = Pc.Get(Pc.Ini, "usbCameraFill", "0") != "0";
    Get<CheckBox>("pads").IsChecked = Pc.Get(Pc.Ini, "picoControllers", "1") != "0";
    Get<CheckBox>("desktop").IsChecked = Pc.Get(Pc.Ini, "desktopAtStart", "0") != "0";
    Get<CheckBox>("auto").IsChecked = Pc.AutoStart;
    Get<CheckBox>("updates").IsChecked = Update.Auto;
    filling = false;
  }

  public void Show(State n) {
    s = n;
    bool ok = false; // --- this PC
    if (!s.SteamVR)
      Step("pc", Wait, "SteamVR was not found. Install it in Steam and start it once.", "Check again", Again);
    else if (!s.Installed)
      Step("pc", Off, "Puts the driver into SteamVR. Close SteamVR first.", "Install", InstallPc, true);
    else if (!s.Current)
      Step("pc", Wait, "Another version is installed. Your settings are kept when you update.", "Update", InstallPc,
           true);
    else if (s.PicoBack)
      Step("pc", Wait,
           "PICO Link has put its own driver back into SteamVR. Close PICO Link and SteamVR, then repair this.",
           "Repair", InstallPc, true);
    else {
      ok = true;
      Step("pc", Good,
           s.PicoLinkRuns
               ? "Installed. PICO Link is open: close it, or it can put its own driver back. You can also uninstall it."
           : s.PicoLink ? "Installed. PICO Link isn't needed on this PC, you can uninstall it. Start SteamVR from here."
                        : "Installed. Start SteamVR from here.",
           "Install again", InstallPc);
    }

    string old = s.AppSeen == Pc.AppVersion ? "The app is installed. "
                 : s.AppSeen != ""          ? "The app on the headset is an older version. "
                                            : "";
    bool here = s.Usb == "device"; // --- headset
    if (s.Adb == null)
      Step(
          "hmd", Off,
          "Get adb opens a window that downloads Google's adb tool, so this window can install the app. Or install it yourself, without adb or USB debugging.",
          "Get adb", GetAdb, ok);
    else if (s.Usb == "many")
      Step("hmd", Wait, "More than one Android device is connected. Unplug the others.", "Check again", Again);
    else if (s.Usb == "unauthorized")
      Step("hmd", Wait, "Put the headset on and choose Allow at the USB debugging question.", "Check again", Again);
    else if (!here)
      Step(
          "hmd", s.AppSeen == Pc.AppVersion ? Good : Off,
          s.AppSeen == Pc.AppVersion
              ? old + "Open it before you start DisplayPort mode, and again after every restart of the headset."
              : old +
                    "Connect the headset by USB, without starting DisplayPort mode, and turn on USB debugging. Or install the app yourself, without USB debugging.",
          "Check again", Again);
    else if (s.NotNeo)
      Step("hmd", Wait, "The connected device is not a Pico Neo 3 Link.", "Check again", Again);
    else if (s.App != Pc.AppVersion)
      Step("hmd", s.App == "" ? Off : Wait,
           s.App == "" ? "Connected. The app sends touch and body tracking to SteamVR."
                       : "Connected. The app on the headset is an older version.",
           s.App == "" ? "Install" : "Update", InstallHmd, true);
    else if (s.AutoDp)
      Step(
          "hmd", Wait,
          "The app is installed, but PICO Link's automatic start is on. The headset can go black before you confirm your boundary or open the app. In the headset open PICO Link, choose the gear and turn off \"Auto-Start PICO Link\".",
          "Check again", Again);
    else
      Step(
          "hmd", Good,
          "The app is installed. Open it before you start DisplayPort mode, and again after every restart of the headset.",
          "Install again", InstallHmd);

    Dot("cableDot", s.Cable ? Good : Off);
    Dot("dpDot", s.Dp ? Good : Off);
    Dot("vrDot", s.VrRuns ? Good : Off); // --- play
    Text("playText").Text =
        vr != "" ? vr
        : s.VrRuns
            ? "Restart and Exit also close the game. No boundary, touch, hands or trackers? Press the top button on the right side of the headset, confirm your boundary, open our app and start DisplayPort mode again. SteamVR can stay open."
        : s.Dp    ? "The headset is black until SteamVR runs."
        : s.Cable ? "In the headset open \"Neo 3 Link touch and trackers\" and choose \"Start DisplayPort mode\"."
                  : "Plug the DisplayPort cable into the headset and the graphics card.";
    bool on = s.VrRuns || vr != "";
    Btn("play").Visibility = on ? Visibility.Collapsed : Visibility.Visible;
    Get<StackPanel>("running").Visibility = on ? Visibility.Visible : Visibility.Collapsed;
    Get<StackPanel>("running").IsEnabled = vr == "" && !busy;
    Dot("xrDot", s.Xr == "" ? Good : Wait);
    Btn("xr").Visibility = s.Xr == "" ? Visibility.Collapsed : Visibility.Visible;
    Text("xrText").Text =
        s.Xr == "" ? "SteamVR. That is right for this headset."
                   : "Now set to " + s.Xr +
                         ", so many games won't find this headset. Windows asks for permission to change it.";
    Btn("play").IsEnabled = ok && !s.VrRuns && !busy && !Changing;
    Btn("offPc").IsEnabled = s.Installed && !busy;
    Btn("offHmd").IsEnabled = Btn("hmdSelf").IsEnabled = !busy;
    Get<CheckBox>("auto").IsEnabled = Get<CheckBox>("desktop").IsEnabled = s.Installed && !busy;
    Ready(s.Installed && File.Exists(Pc.Ini));
    ShowRate();
  }

  void Step(string n, Brush dot, string text, string button, Action a, bool main = false) {
    Dot(n + "Dot", dot);
    Text(n + "Text").Text = text;
    var b = Btn(n + "Button");
    b.Content = button;
    b.Background = main ? Good : Plain;
    b.Foreground = main ? Dark : Light;
    b.IsEnabled = !busy;
    if (n == "pc")
      pcDo = a;
    else
      hmdDo = a;
  }

  void Again() {
    usb = true;
    wake.Set();
  }

  void GetAdb() {
    Process.Start(new ProcessStartInfo(
        "cmd.exe",
        "/c \"winget install --id Google.PlatformTools --exact || (echo. & echo That did not work. See the guide for another way to get adb. & pause)\"") {
      UseShellExecute = true
    });
  }

  void BySelf() { // for headsets without USB debugging: PICO's File Manager can install apps
    try {
      string f = Pc.AppFile();
      var log = Text("log");
      log.Foreground = Light;
      Get<Border>("logBox").Visibility = Visibility.Visible;
      log.Text =
          "Install the app yourself:\n1. Connect the headset by USB, without starting DisplayPort mode. If it asks, allow file transfer.\n2. Copy the file from the folder that has just opened to the headset, for example into Download. You find the headset under This PC.\n3. In the headset open File Manager, choose APKs and press Install.\nYou can also download the file with the headset's own browser. The guide shows where.";
      if (Environment.GetEnvironmentVariable("N3LDP_TARGET") == null)
        Process.Start("explorer.exe", "/select,\"" + f + "\""); // not in tests
    } catch (Exception e) {
      MessageBox.Show(w, e.Message, "Neo 3 Link", MessageBoxButton.OK, MessageBoxImage.Warning);
    }
  }

  void InstallPc() { InstallPc(false); }

  // the kept copy takes over and removes the unpacked one
  void InstallPc(bool update) {
    Work(update ? "Updating this PC" : "Installing on this PC", l => {
      bool tray = Starter.Alive;
      Starter.Stop();
      int r = Pc.Script(
          @"pc\install.ps1",
          "-Target '" + Pc.Target.Replace("'", "''") + "' -PicoLink '" + Pc.PicoLink.Replace("'", "''") + "'", l);
      if (r == 0) {
        Pc.Keep();
        if (!update)
          l("This window is now on the desktop and in the Start menu: Neo 3 Link. You can delete the unpacked download.");
        if (Pc.AutoStart) Pc.AutoStart = true;
      }
      Starter.Log((update ? "updated to " : "installed from the window, ") + Pc.Version + ": " + r);
      if (tray && Pc.AutoStart) Starter.Launch();
      if (update && r == 0)
        Process.Start(
            new ProcessStartInfo(Pc.Kept, "--updated") { UseShellExecute = false,
                                                         WorkingDirectory = System.IO.Path.GetDirectoryName(Pc.Kept) });
      return r;
    });
  }

  void InstallHmd() { Work("Installing on the headset", l => Pc.Script(@"headset\install.ps1", "", l)); }

  void Work(string title, Func<Action<string>, int> job) {
    if (busy) return;
    busy = true;
    Page("Home");
    Show(s);
    ShowUpdate("");
    var log = Text("log");
    log.Text = title + "...\n";
    log.Foreground = Light;
    Get<Border>("logBox").Visibility = Visibility.Visible;
    Action<string> line = t => w.Dispatcher.BeginInvoke((Action)(() => {
      log.Text += t + "\n";
      Get<ScrollViewer>("logScroll").ScrollToEnd();
    }));
    var th = new Thread(() => {
      int r;
      try {
        r = job(line);
      } catch (Exception e) {
        line(e.Message);
        r = 1;
      }
      w.Dispatcher.BeginInvoke((Action)(() => {
        log.Text += r == 0 ? "Finished." : "It did NOT finish. See the message above.";
        log.Foreground = r == 0 ? Light : Wait;
        Get<ScrollViewer>("logScroll").ScrollToEnd();
        busy = false;
        jobs++;
        Fill();
        ShowUpdate("");
        Again();
      }));
    });
    th.IsBackground = true;
    th.SetApartmentState(ApartmentState.STA);
    th.Start();
  }

  string noted = "";

  void Note(State n) {
    string t = (n.Cable ? "cable in" : "cable out") + (n.Dp ? ", DisplayPort mode on" : ", DisplayPort mode off") +
               (n.Rate > 0 ? ", " + n.Rate + " Hz" : "") + (n.VrRuns ? ", SteamVR runs" : "");
    if (t != noted) {
      noted = t;
      Starter.Log("window: " + t);
    }
  }

  volatile int jobs; // finished installs, repairs and removals

  // looks every 2 seconds; asks the headset over USB only when something was plugged in or the window came to the front
  void Loop() {
    int seen = 0;
    while (!closed) {
      int j = jobs;
      bool after = j != seen, u = usb && !after;
      if (u) usb = false;
      var n = State.Read(s, u && !busy);
      if (closed) return; // after a job first what the PC knows, the headset over USB takes longer
      // begun before the job ended: already out of date
      if (j != jobs) {
        if (u) usb = true;
        continue;
      }
      seen = j;
      Note(n);
      try {
        w.Dispatcher.Invoke((Action)(() => Show(n)));
      } catch (Exception) {
        return;
      }
      if (after) continue;
      wake.WaitOne(2000);
      if (n.Usb == "unauthorized") usb = true;
    }
  }

  [STAThread]
  static int Main(string[] a) {
    // how Windows started the helper up to beta 13
    if (a.Length > 0 && a[0] == "--tray") {
      if (Pc.AutoStart) {
        Pc.AutoStart = true;
        Starter.Launch();
      }
      return 0;
    }
    // without the window
    if (a.Length > 0 && a[0] == "--install") {
      bool tray = Starter.Alive;
      Others(true);
      Starter.Stop();
      int r = Pc.Script(@"pc\install.ps1", "-Target '" + Pc.Target.Replace("'", "''") + "'", x => Starter.Log(x));
      try {
        if (r == 0) {
          Pc.Keep();
          if (Pc.AutoStart) Pc.AutoStart = true;
        }
      } catch (Exception e) {
        Starter.Log(e.Message);
        r = 1;
      }
      Starter.Log("install: " + r);
      if (tray && Pc.AutoStart) Starter.Launch();
      return r;
    }
    if (a.Length > 0 && a[0] == "--exit-steamvr") {
      Pc.StopSteamVR();
      return Pc.SteamVRRuns ? 1 : 0;
    }
    if (a.Length > 0 && a[0] == "--restart-steamvr") {
      Pc.RestartSteamVR();
      return Pc.SteamVRRuns ? 0 : 1;
    }
    if (a.Length > 1 && a[0] == "--rate") {
      int hz;
      return int.TryParse(a[1], out hz) && Headset.SetRate(hz) ? 0 : 1;
    }
    if (a.Length > 1 && a[0] == "--seen") {
      File.WriteAllText(a[1], Headset.Seen());
      return 0;
    }
    if (a.Length > 0 && a[0].StartsWith("--test")) return Test.Run(a);
    bool first;
    using (var m = new Mutex(true, "n3ldp-window", out first)) {
      // a newer download takes over from an older window
      if (!first) {
        if (Others(false)) return 0;
        try {
          if (!m.WaitOne(5000)) return 1;
        } catch (AbandonedMutexException) {}
      }
      if (Pc.Installed && Pc.AutoStart)
        Starter.Launch(); // switched on but not running, for example after an installation from the command line
      var win = new Win();
      win.Show(new State { SteamVR = true, PicoLink = Pc.HasPicoLink, Installed = Pc.Installed, Current = true,
                           AppSeen = Pc.Get(Pc.Own, "headsetApp", "") });
      var t = new Thread(win.Loop);
      t.IsBackground = true;
      t.Start();
      win.LookForUpdate(false);
      string how = a.Length > 0 ? a[0] : "";
      if (how == "--update")
        win.InstallPc(true);
      else {
        if (how == "--updated") win.Updated();
        Update.Clean();
      }
      new Application().Run(win.w);
      m.ReleaseMutex();
      return 0;
    }
  }

  // this same program open already? Then show that. Other copies are closed, as their files may have to be replaced.
  static bool Others(bool close) {
    bool same = false;
    int me = Process.GetCurrentProcess().Id;
    foreach (var p in Process.GetProcessesByName(System.IO.Path.GetFileNameWithoutExtension(Pc.Exe))) try {
        if (p.Id == me || p.MainWindowHandle == IntPtr.Zero) continue;
        if (!close && string.Equals(p.MainModule.FileName, Pc.Exe, StringComparison.OrdinalIgnoreCase)) {
          same = true;
          SetForegroundWindow(p.MainWindowHandle);
        } else {
          p.CloseMainWindow();
          p.WaitForExit(5000);
        }
      } catch (Exception) {}
    return same;
  }

  [System.Runtime.InteropServices.DllImport("user32.dll")]
  static extern bool SetForegroundWindow(IntPtr w);

  public void Page(string name) { Get<RadioButton>("nav" + name).IsChecked = true; }

  public void Shot(string file) { Shot(w, 944, 625, file); }

  public void ShotGestures(string file) { Shot(Gestures(), 804, 0, file); }

  public void ShotSteps(string file) { Shot(Steps(), 844, 0, file); }

  public string Says {
    get {
      return Text("shown").Text + " | " +
             (Btn("vive").Visibility == Visibility.Visible ? "vive " + Btn("vive").IsEnabled : "undo") + " | " +
             Btn("report").IsEnabled;
    }
  }

  // for the tests: fills in the page for games
  public void Tell(string game, string[] wrong, string helped) {
    Page("Games");
    Get<ComboBox>("game").Text = game;
    foreach (ToggleButton b in Get<WrapPanel>("wrong").Children) b.IsChecked = wrong.Contains((string)b.Content);
    if (helped != "") Get<RadioButton>("helped" + helped).IsChecked = true;
    GameShown();
  }

  // for the tests and the guide: a window as a picture, without showing it
  static void Shot(Window w, double wide, double high, string file) {
    var c = (FrameworkElement)w.Content;
    w.Content = null;
    var b = new Border { Background = w.Background, Child = c, Width = wide };
    if (high > 0) b.Height = high;
    System.Windows.Documents.TextElement.SetForeground(b, w.Foreground);
    System.Windows.Documents.TextElement.SetFontFamily(b, w.FontFamily);
    System.Windows.Documents.TextElement.SetFontSize(b, w.FontSize);
    b.Resources = w.Resources;
    b.Measure(new Size(wide, 2000));
    b.Arrange(new Rect(b.DesiredSize));
    b.UpdateLayout();
    var r = new System.Windows.Media.Imaging.RenderTargetBitmap((int)(b.ActualWidth * 1.5), (int)(b.ActualHeight * 1.5),
                                                                144, 144, PixelFormats.Pbgra32);
    r.Render(b);
    var p = new System.Windows.Media.Imaging.PngBitmapEncoder();
    p.Frames.Add(System.Windows.Media.Imaging.BitmapFrame.Create(r));
    using (var f = File.Create(file)) p.Save(f);
  }
}
