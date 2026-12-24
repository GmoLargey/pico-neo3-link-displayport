// The window: installs both parts, shows what is connected and holds the common settings. The work is done by pc\*.ps1 and headset\install.ps1.
using System; using System.Collections.Generic; using System.Diagnostics; using System.IO; using System.Linq; using System.Reflection; using System.Text.RegularExpressions; using System.Threading; using System.Windows; using System.Windows.Controls; using System.Windows.Media; using System.Windows.Shapes; using System.Windows.Threading;
[assembly: AssemblyTitle("Neo 3 Link")] [assembly: AssemblyProduct(Pc.Name)] [assembly: AssemblyCompany(Pc.Author)] [assembly: AssemblyVersion("1.0.0.5")] [assembly: AssemblyInformationalVersion(Pc.Version)]

class State { // read in the background, shown by Show()
  public bool SteamVR, PicoLink, PicoLinkRuns, Installed, Current, PicoBack, Cable, Dp, VrRuns; public string Adb, Usb = "" /* "", many, unauthorized, offline, device */, App = "", AppSeen = ""; public bool AutoDp, NotNeo; public int Rate /* of the headset's display, 0 unknown */; public string Xr = "" /* what is set as OpenXR runtime instead of SteamVR */;
  public static State Read(State old, bool usb) {
    var s = new State { SteamVR = Pc.HasSteamVR, PicoLink = Pc.HasPicoLink, PicoLinkRuns = Pc.Running("PICO Link"), Installed = Pc.Installed, PicoBack = Pc.PicoDriverBack, Cable = Headset.Cable(), VrRuns = Pc.SteamVRRuns, Adb = Pc.Adb(), AppSeen = Pc.Get(Pc.Own, "headsetApp", ""), Xr = Pc.XrOther() };
    s.Current = s.Installed && Pc.Current; if (s.Cable && !s.VrRuns) s.Rate = Headset.Rate(); s.Dp = s.Cable && (s.VrRuns || s.Rate > 0 || Headset.Display());
    if (!usb && old != null) { s.Usb = old.Usb; s.App = old.App; s.AutoDp = old.AutoDp; s.NotNeo = old.NotNeo; }
    else if (s.Adb != null) {
      var l = new List<string>(); Pc.Run(s.Adb, "devices", x => { if (x.Contains("\t")) l.Add(x.Split('\t')[1].Trim()); }, 15); s.Usb = l.Count == 0 ? "" : l.Count > 1 ? "many" : l[0];
      if (s.Usb == "device") {
        string o = ""; Pc.Run(s.Adb, "shell \"dumpsys package " + Pc.App + " | grep -m1 versionName; echo auto=$(getprop persist.streamassistant.dp_autostart); echo name=$(getprop pxr.vendorhw.product.name)$(getprop sys.pxr.product.name)\"", x => o += x + "\n", 15);
        var m = Regex.Match(o, @"versionName=(\S+)"); s.App = m.Success ? m.Groups[1].Value : ""; s.AutoDp = o.Contains("auto=1"); s.NotNeo = o.Contains("name=") && o.IndexOf("Neo", StringComparison.OrdinalIgnoreCase) < 0;
        if (s.App != s.AppSeen && Directory.Exists(Pc.Target)) { Pc.Set(Pc.Own, "headsetApp", s.App); s.AppSeen = s.App; }
      }
    }
    return s;
  }
}

class Win {
  readonly Window w; readonly Dictionary<string, object> found = new Dictionary<string, object>(); State s; bool busy, filling, usb = true, closed; readonly AutoResetEvent wake = new AutoResetEvent(false);
  T Get<T>(string n) { object o; if (!found.TryGetValue(n, out o)) found[n] = o = w.FindName(n); return (T)o; }
  TextBlock Text(string n) { return Get<TextBlock>(n); } Button Btn(string n) { return Get<Button>(n); }
  static Brush C(string c) { return (Brush)new BrushConverter().ConvertFromString(c); } static readonly Brush Good = C("#35C9A5"), Wait = C("#F2B84B"), Off = C("#5B737B"), Plain = C("#2B4852"), Light = C("#EAF2F3"), Dark = C("#06251F");
  void Dot(string n, Brush b) { Get<Ellipse>(n).Fill = b; }
  Action pcDo, hmdDo;

  public Win() {
    using (var x = Assembly.GetExecutingAssembly().GetManifestResourceStream("window.xaml")) w = (Window)System.Windows.Markup.XamlReader.Load(x);
    using (var b = Art.Draw(64)) { var h = b.GetHbitmap(); w.Icon = System.Windows.Interop.Imaging.CreateBitmapSourceFromHBitmap(h, IntPtr.Zero, Int32Rect.Empty, System.Windows.Media.Imaging.BitmapSizeOptions.FromEmptyOptions()); }
    Text("version").Text = Pc.Version.Replace("-beta.", " beta ") + " by " + Pc.Author;
    Btn("pcButton").Click += (o, e) => pcDo(); Btn("hmdButton").Click += (o, e) => hmdDo();
    Btn("hmdSelf").Click += (o, e) => BySelf();
    Btn("play").Click += (o, e) => { Pc.StartSteamVR(); wake.Set(); }; Btn("again").Click += (o, e) => Vr("Restarting SteamVR...", Pc.RestartSteamVR); Btn("exit").Click += (o, e) => Vr("Closing SteamVR...", Pc.StopSteamVR);
    Btn("xr").Click += (o, e) => { var t = new Thread(() => { try { Pc.XrSteamVR(); } catch (System.ComponentModel.Win32Exception) { /* permission refused */ } Tray.Log("OpenXR runtime: " + (Pc.XrOther() == "" ? "SteamVR" : Pc.XrOther())); wake.Set(); }); t.IsBackground = true; t.Start(); };
    Btn("reset").Click += (o, e) => { if (!Ask("Set everything back to the defaults?\n\nThis covers the settings in this window, the hidden area, the lens file and everything under All settings. Your current values are kept in n3ldp.before-reset.ini.")) return; Pc.Reset(); Fill(); Tray.Log("settings reset"); Show(s); };
    Btn("hidden").Click += (o, e) => Process.Start(Pc.Tool("n3ldp_hidden.exe")); Btn("mirror").Click += (o, e) => Tool("n3ldp_mirror.exe"); Btn("ini").Click += (o, e) => Process.Start("notepad.exe", "\"" + Pc.Ini + "\"");
    Btn("guide").Click += (o, e) => Process.Start(Pc.Guide + "#readme"); Btn("help").Click += (o, e) => Process.Start(Pc.Guide + "/issues");
    Btn("offPc").Click += (o, e) => { if (Ask("Take the driver out of SteamVR and put PICO Link's driver back?\n\nYour settings stay in " + Pc.Target + ". You can delete that folder afterwards.")) Work("Removing from this PC", l => { Tray.Stop(); int r = Pc.Script(@"pc\uninstall.ps1", "-Target '" + Pc.Target.Replace("'", "''") + "'", l); if (r == 0) Pc.Forget(); return r; }); };
    Btn("offHmd").Click += (o, e) => { if (Ask("Remove the app from the headset?\n\nThe headset has to be connected by USB.")) Work("Removing from the headset", l => Pc.Script(@"headset\install.ps1", "-Uninstall", l)); };
    var auto = Get<CheckBox>("auto"); Switched(auto, on => { Pc.AutoStart = on; if (on) Tray.Launch(); else Tray.Stop(); });
    Slide("photons", "vsyncToPhotonsMs", v => { Text("photonsText").Text = Num(v) + " ms"; });
    Slide("scale", "renderScale", v => { Text("scaleText").Text = v.ToString("0.0", System.Globalization.CultureInfo.InvariantCulture) + "  (" + Eye(v) + ")"; Text("scaleHelp").Text = "Raises the resolution per eye that SteamVR calls 100%. Default is 1.5. " + (v > 2.01 ? "Above 2.0 the gain is small and many games run out of graphics memory. " : "") + "In SteamVR, set Render Resolution to Custom and 100%, not Auto. Restart SteamVR to use a change."; });
    Switched(Get<CheckBox>("advanced"), on => { Pc.Set(Pc.Own, "advanced", on ? "1" : "0"); Advanced(on); });
    foreach (int hz in new[] { 72, 90 }) { int h = hz; Get<RadioButton>("hz" + h).Checked += (o, e) => { if (!filling) SetRate(h); }; }
    foreach (var p in new[] { "Hips", "Feet", "Knees", "Chest", "Elbows" }) { string key = "body" + p; var c = new CheckBox { Content = p, Margin = new Thickness(0, 0, 18, 0), Tag = key }; Switched(c, on => Pc.Set(Pc.Ini, key, on ? "1" : "0")); Get<WrapPanel>("parts").Children.Add(c); }
    w.SourceInitialized += (o, e) => System.Windows.Interop.HwndSource.FromHwnd(new System.Windows.Interop.WindowInteropHelper(w).Handle).AddHook(Hook);
    w.Activated += (o, e) => { Fill(); usb = true; wake.Set(); }; w.Closed += (o, e) => { closed = true; wake.Set(); }; Fill();
  }
  void Switched(CheckBox c, Action<bool> a) { c.Checked += (o, e) => { if (!filling) a(true); }; c.Unchecked += (o, e) => { if (!filling) a(false); }; } // not Click: screen readers switch without one
  void Slide(string name, string key, Action<double> show) { // shows at once, saves when the slider rests
    var sl = Get<Slider>(name); var save = new DispatcherTimer { Interval = TimeSpan.FromMilliseconds(300) }; save.Tick += (o, e) => { save.Stop(); Pc.Set(Pc.Ini, key, Num(sl.Value)); };
    sl.ValueChanged += (o, e) => { show(sl.Value); if (!filling) { save.Stop(); save.Start(); } }; show(sl.Value);
  }
  static string Eye(double k) { return (int)(1832 * k / 4 + 1e-6) * 4 + " × " + (int)(1920 * k / 4 + 1e-6) * 4; } // as GetRecommendedRenderTargetSize in driver.cpp
  void Advanced(bool on) { Get<StackPanel>("more").Visibility = on ? Visibility.Visible : Visibility.Collapsed; }
  string vr = ""; // while SteamVR is being closed or restarted
  void Vr(string what, Action a) { if (vr != "") return; vr = what; Tray.Log(what); Show(s); var t = new Thread(() => { try { a(); } catch (Exception e) { Tray.Log(e.Message); } w.Dispatcher.BeginInvoke((Action)(() => { vr = ""; wake.Set(); })); }); t.IsBackground = true; t.Start(); }
  int asked, missed; bool taken; DateTime askedAt; // the refresh rate just chosen, until the headset has left DisplayPort mode
  bool Changing { get { return asked != 0 && taken && s.Rate > 0 && s.Rate != asked && (DateTime.UtcNow - askedAt).TotalSeconds < 15; } }
  void SetRate(int hz) { missed = 0; asked = hz; askedAt = DateTime.UtcNow; taken = Environment.GetEnvironmentVariable("N3LDP_TARGET") != null || Headset.SetRate(hz); /* tests leave the headset alone */ if (taken && Environment.GetEnvironmentVariable("N3LDP_TARGET") == null) Repeat(hz, s.Rate > 0); Tray.Log("asked the headset for " + hz + " Hz: " + (taken ? "sent" : "failed")); if (taken) Pc.Set(Pc.Ini, "displayFrequency", hz.ToString()); Show(s); wake.Set(); }
  void Repeat(int hz, bool dp) { // one message can get lost, seen right after SteamVR was closed. The same rate again does nothing, so repeat until the headset leaves DisplayPort mode.
    var t = new Thread(() => { int n = 1; for (; n < (dp ? 30 : 10) && asked == hz && !closed; n++) { Thread.Sleep(200); if (dp && Headset.Rate() == 0) break; if (!Headset.SetRate(hz)) break; } Tray.Log("asked " + n + " times for " + hz + " Hz"); wake.Set(); }); t.IsBackground = true; t.Start();
  }
  void ShowRate() {
    bool fresh = (DateTime.UtcNow - askedAt).TotalSeconds < 15; if (asked != 0 && s.Rate > 0 && !fresh) { missed = s.Rate != asked ? asked : 0; asked = 0; } // DisplayPort mode runs again, or still
    if (s.Rate > 0 && !fresh && File.Exists(Pc.Ini) && Pc.Get(Pc.Ini, "displayFrequency", "90") != s.Rate.ToString()) Pc.Set(Pc.Ini, "displayFrequency", s.Rate.ToString()); // changed in PICO Link
    string now = fresh && taken ? asked.ToString() : s.Rate > 0 ? s.Rate.ToString() : Pc.Get(Pc.Ini, "displayFrequency", "90"); bool old = filling; filling = true; Get<RadioButton>("hz72").IsChecked = now == "72"; Get<RadioButton>("hz90").IsChecked = now == "90"; filling = old;
    Get<RadioButton>("hz72").IsEnabled = Get<RadioButton>("hz90").IsEnabled = s.Cable && !s.VrRuns;
    Text("hzText").Text = s.VrRuns ? "Close SteamVR to change this." : !s.Cable ? "Plug the DisplayPort cable into the headset to change this." : asked != 0 && !taken ? "The headset did not take it. Unplug the cable, plug it in again and try once more."
      : missed != 0 ? "The headset stayed at " + s.Rate + " Hz. Choose " + missed + " Hz again." : Changing ? "Changing to " + asked + " Hz..."
      : asked != 0 ? "Set to " + asked + " Hz. Start DisplayPort mode in the headset again, then SteamVR." : "After a change the headset goes back to standalone. Start DisplayPort mode again, then SteamVR.";
  }
  static string Num(double v) { return v.ToString("0.##", System.Globalization.CultureInfo.InvariantCulture); }
  IntPtr Hook(IntPtr h, int m, IntPtr a, IntPtr b, ref bool done) { if (m == 0x219) { usb = true; wake.Set(); } return IntPtr.Zero; }
  bool Ask(string q) { return MessageBox.Show(w, q, "Neo 3 Link", MessageBoxButton.OKCancel, MessageBoxImage.Question) == MessageBoxResult.OK; }
  void Tool(string n) { if (Pc.SteamVRRuns) Process.Start(Pc.Tool(n)); else MessageBox.Show(w, "Start SteamVR first.", "Neo 3 Link", MessageBoxButton.OK, MessageBoxImage.Information); }

  void Fill() { // settings from the files, which may have been edited by hand or from inside VR
    filling = true; bool there = File.Exists(Pc.Ini); Get<StackPanel>("settings").IsEnabled = there; Get<Slider>("photons").Value = Pc.Number("vsyncToPhotonsMs", 14); Get<Slider>("scale").Value = Pc.Number("renderScale", 1.5); bool adv = Pc.Get(Pc.Own, "advanced", "0") == "1"; Get<CheckBox>("advanced").IsChecked = adv; Advanced(adv);
    foreach (CheckBox c in Get<WrapPanel>("parts").Children) c.IsChecked = Pc.Get(Pc.Ini, (string)c.Tag, "0") == "1"; Get<CheckBox>("auto").IsChecked = Pc.AutoStart; filling = false;
  }

  public void Show(State n) {
    s = n; bool ok = false; // --- this PC
    if (!s.SteamVR) Step("pc", Wait, "SteamVR was not found. Install it in Steam and start it once.", "Check again", Again);
    else if (!s.PicoLink) Step("pc", Wait, "PICO Link was not found. The driver needs its files. Get it from the Neo 3 Link page (the program on PICO's software page is a different one), install it in the folder it suggests and leave it closed.", "Get PICO Link", GetPico);
    else if (!s.Installed) Step("pc", Off, "Puts the driver into SteamVR. Close SteamVR first.", "Install", InstallPc, true);
    else if (!s.Current) Step("pc", Wait, "An older version of the driver is installed. Your settings are kept.", "Update", InstallPc, true);
    else if (s.PicoBack) Step("pc", Wait, "PICO Link has put its own driver back into SteamVR. Close PICO Link and SteamVR, then repair this.", "Repair", InstallPc, true);
    else { ok = true; Step("pc", Good, s.PicoLinkRuns ? "Installed. PICO Link is open: close it. It has to stay installed, but it can put its own driver back." : "Installed. Keep PICO Link installed but closed, and start SteamVR from here.", "Install again", InstallPc); }

    string old = s.AppSeen == Pc.AppVersion ? "The app is installed. " : s.AppSeen != "" ? "The app on the headset is an older version. " : ""; bool here = s.Usb == "device"; // --- headset
    if (s.Adb == null) Step("hmd", Off, "Get adb opens a window that downloads Google's adb tool, so this window can install the app. Or install it yourself, without adb or USB debugging.", "Get adb", GetAdb, ok);
    else if (s.Usb == "many") Step("hmd", Wait, "More than one Android device is connected. Unplug the others.", "Check again", Again);
    else if (s.Usb == "unauthorized") Step("hmd", Wait, "Put the headset on and choose Allow at the USB debugging question.", "Check again", Again);
    else if (!here) Step("hmd", s.AppSeen == Pc.AppVersion ? Good : Off, s.AppSeen == Pc.AppVersion ? old + "Open it before you start DisplayPort mode, and again after every restart of the headset." : old + "Connect the headset by USB, without starting DisplayPort mode, and turn on USB debugging. Or install the app yourself, without USB debugging.", "Check again", Again);
    else if (s.NotNeo) Step("hmd", Wait, "The connected device is not a Pico Neo 3 Link.", "Check again", Again);
    else if (s.App != Pc.AppVersion) Step("hmd", s.App == "" ? Off : Wait, s.App == "" ? "Connected. The app sends touch and body tracking to SteamVR." : "Connected. The app on the headset is an older version.", s.App == "" ? "Install" : "Update", InstallHmd, true);
    else if (s.AutoDp) Step("hmd", Wait, "The app is installed, but PICO Link turns the headset black as soon as the cable is plugged in, before you can open it. In the headset open PICO Link, choose the gear and turn off \"Auto-Start PICO Link\".", "Check again", Again);
    else Step("hmd", Good, "The app is installed. Open it before you start DisplayPort mode, and again after every restart of the headset.", "Install again", InstallHmd);

    Dot("cableDot", s.Cable ? Good : Off); Dot("dpDot", s.Dp ? Good : Off); Dot("vrDot", s.VrRuns ? Good : Off); // --- play
    Text("playText").Text = vr != "" ? vr : s.VrRuns ? "Have fun! Restart and Exit also close the game. To leave DisplayPort mode, exit SteamVR and press the top button on the right side of the headset." : s.Dp ? "The headset is black until SteamVR runs." : s.Cable ? "In the headset open \"Neo 3 Link touch and trackers\" and choose \"Start DisplayPort mode\"." : "Plug the DisplayPort cable into the headset and the graphics card.";
    bool on = s.VrRuns || vr != ""; Btn("play").Visibility = on ? Visibility.Collapsed : Visibility.Visible; Get<StackPanel>("running").Visibility = on ? Visibility.Visible : Visibility.Collapsed; Get<StackPanel>("running").IsEnabled = vr == "" && !busy;
    Dot("xrDot", s.Xr == "" ? Good : Wait); Btn("xr").Visibility = s.Xr == "" ? Visibility.Collapsed : Visibility.Visible; Text("xrText").Text = s.Xr == "" ? "SteamVR. That is right for this headset." : "Now set to " + s.Xr + ", so many games won't find this headset. Windows asks for permission to change it.";
    Btn("play").IsEnabled = ok && !s.VrRuns && !busy && !Changing; Btn("offPc").IsEnabled = s.Installed && !busy; Btn("offHmd").IsEnabled = Btn("hmdSelf").IsEnabled = !busy; Get<CheckBox>("auto").IsEnabled = s.Installed && !busy;
    Get<StackPanel>("settings").IsEnabled = s.Installed && File.Exists(Pc.Ini); ShowRate();
  }
  void Step(string n, Brush dot, string text, string button, Action a, bool main = false) {
    Dot(n + "Dot", dot); Text(n + "Text").Text = text; var b = Btn(n + "Button"); b.Content = button; b.Background = main ? Good : Plain; b.Foreground = main ? Dark : Light; b.IsEnabled = !busy; if (n == "pc") pcDo = a; else hmdDo = a;
  }
  void Again() { usb = true; wake.Set(); }

  void GetPico() { Process.Start(Pc.PicoPage); }
  void GetAdb() { Process.Start(new ProcessStartInfo("cmd.exe", "/c \"winget install --id Google.PlatformTools --exact || (echo. & echo That did not work. See the guide for another way to get adb. & pause)\"") { UseShellExecute = true }); }
  void BySelf() { // for headsets without USB debugging: PICO's File Manager can install apps
    try { string f = Pc.AppFile(); var log = Text("log"); log.Foreground = Light; Get<Border>("logBox").Visibility = Visibility.Visible;
      log.Text = "Install the app yourself:\n1. Connect the headset by USB, without starting DisplayPort mode. If it asks, allow file transfer.\n2. Copy the file from the folder that has just opened to the headset, for example into Download. You find the headset under This PC.\n3. In the headset open File Manager, choose APKs and press Install.\nYou can also download the file with the headset's own browser. The guide shows where.";
      if (Environment.GetEnvironmentVariable("N3LDP_TARGET") == null) Process.Start("explorer.exe", "/select,\"" + f + "\""); // not in tests
    } catch (Exception e) { MessageBox.Show(w, e.Message, "Neo 3 Link", MessageBoxButton.OK, MessageBoxImage.Warning); }
  }
  void InstallPc() { Work("Installing on this PC", l => { bool tray = Tray.Alive; Tray.Stop(); int r = Pc.Script(@"pc\install.ps1", "-Target '" + Pc.Target.Replace("'", "''") + "'", l); if (r == 0) { Pc.Keep(); l("This window is now on the desktop and in the Start menu: Neo 3 Link. You can delete the unpacked download."); if (Pc.AutoStart) Pc.AutoStart = true; } if (tray && Pc.AutoStart) Tray.Launch(); return r; }); }
  void InstallHmd() { Work("Installing on the headset", l => Pc.Script(@"headset\install.ps1", "", l)); }

  void Work(string title, Func<Action<string>, int> job) {
    if (busy) return; busy = true; Show(s); var log = Text("log"); log.Text = title + "...\n"; log.Foreground = Light; Get<Border>("logBox").Visibility = Visibility.Visible;
    Action<string> line = t => w.Dispatcher.BeginInvoke((Action)(() => { log.Text += t + "\n"; Get<ScrollViewer>("logScroll").ScrollToEnd(); }));
    var th = new Thread(() => { int r; try { r = job(line); } catch (Exception e) { line(e.Message); r = 1; } w.Dispatcher.BeginInvoke((Action)(() => { log.Text += r == 0 ? "Finished." : "It did NOT finish. See the message above."; log.Foreground = r == 0 ? Light : Wait; Get<ScrollViewer>("logScroll").ScrollToEnd(); busy = false; Fill(); Again(); })); }); th.IsBackground = true; th.SetApartmentState(ApartmentState.STA); th.Start();
  }

  string noted = ""; void Note(State n) { string t = (n.Cable ? "cable in" : "cable out") + (n.Dp ? ", DisplayPort mode on" : ", DisplayPort mode off") + (n.Rate > 0 ? ", " + n.Rate + " Hz" : "") + (n.VrRuns ? ", SteamVR runs" : ""); if (t != noted) { noted = t; Tray.Log("window: " + t); } }
  void Loop() { // looks every 2 seconds; asks the headset over USB only when something was plugged in or the window came to the front
    while (!closed) { bool u = usb; if (u) usb = false; var n = State.Read(s, u && !busy); if (closed) return; Note(n); try { w.Dispatcher.Invoke((Action)(() => Show(n))); } catch (Exception) { return; } wake.WaitOne(2000); if (n.Usb == "unauthorized") usb = true; }
  }

  [STAThread] static int Main(string[] a) {
    if (a.Length > 0 && a[0] == "--tray") { Tray.Main_(); return 0; }
    if (a.Length > 0 && a[0] == "--install") { Others(true); Tray.Stop(); int r = Pc.Script(@"pc\install.ps1", "-Target '" + Pc.Target.Replace("'", "''") + "'", x => Tray.Log(x)); if (r == 0) Pc.Keep(); Tray.Log("install: " + r); return r; } // without the window
    if (a.Length > 0 && a[0] == "--exit-steamvr") { Pc.StopSteamVR(); return Pc.SteamVRRuns ? 1 : 0; } if (a.Length > 0 && a[0] == "--restart-steamvr") { Pc.RestartSteamVR(); return Pc.SteamVRRuns ? 0 : 1; }
    if (a.Length > 1 && a[0] == "--rate") { int hz; return int.TryParse(a[1], out hz) && Headset.SetRate(hz) ? 0 : 1; }
    if (a.Length > 1 && a[0] == "--seen") { File.WriteAllText(a[1], Headset.Seen()); return 0; }
    if (a.Length > 0 && a[0].StartsWith("--test")) return Test.Run(a);
    bool first; using (var m = new Mutex(true, "n3ldp-window", out first)) {
      if (!first) { if (Others(false)) return 0; try { if (!m.WaitOne(5000)) return 1; } catch (AbandonedMutexException) { } } // a newer download takes over from an older window
      if (Pc.Installed && Pc.AutoStart) Tray.Launch(); // switched on but not running, for example after an installation from the command line
      var win = new Win(); win.Show(new State { SteamVR = true, PicoLink = true, Installed = Pc.Installed, Current = true, AppSeen = Pc.Get(Pc.Own, "headsetApp", "") }); var t = new Thread(win.Loop); t.IsBackground = true; t.Start(); new Application().Run(win.w); m.ReleaseMutex(); return 0;
    }
  }
  static bool Others(bool close) { // this same program open already? Then show that. Other copies are closed, as their files may have to be replaced.
    bool same = false; int me = Process.GetCurrentProcess().Id; foreach (var p in Process.GetProcessesByName(System.IO.Path.GetFileNameWithoutExtension(Pc.Exe))) try {
      if (p.Id == me || p.MainWindowHandle == IntPtr.Zero) continue; if (!close && string.Equals(p.MainModule.FileName, Pc.Exe, StringComparison.OrdinalIgnoreCase)) { same = true; SetForegroundWindow(p.MainWindowHandle); } else { p.CloseMainWindow(); p.WaitForExit(5000); }
    } catch (Exception) { }
    return same;
  }
  [System.Runtime.InteropServices.DllImport("user32.dll")] static extern bool SetForegroundWindow(IntPtr w);

  public void Shot(string file) { // for the tests and the guide: the window as a picture, without showing it
    var c = (FrameworkElement)w.Content; w.Content = null; var b = new Border { Background = w.Background, Child = c, Width = 784 }; System.Windows.Documents.TextElement.SetForeground(b, w.Foreground); System.Windows.Documents.TextElement.SetFontFamily(b, w.FontFamily); System.Windows.Documents.TextElement.SetFontSize(b, w.FontSize); b.Resources = w.Resources;
    b.Measure(new Size(784, 2000)); b.Arrange(new Rect(b.DesiredSize)); b.UpdateLayout(); var r = new System.Windows.Media.Imaging.RenderTargetBitmap((int)(b.ActualWidth * 1.5), (int)(b.ActualHeight * 1.5), 144, 144, PixelFormats.Pbgra32); r.Render(b);
    var p = new System.Windows.Media.Imaging.PngBitmapEncoder(); p.Frames.Add(System.Windows.Media.Imaging.BitmapFrame.Create(r)); using (var f = File.Create(file)) p.Save(f);
  }
}
