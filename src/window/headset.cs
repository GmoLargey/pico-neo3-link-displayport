// What the PC can see of the headset, and what belongs to SteamVR and to this driver on this PC.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Text;
using System.Text.RegularExpressions;

[assembly:System.Reflection.AssemblyProduct(Pc.Name)]
[assembly:System.Reflection.AssemblyCompany(Pc.Author)]
[assembly:System.Reflection.AssemblyVersion("1.0.0.14")]
[assembly:System.Reflection.AssemblyInformationalVersion(Pc.Version)] // for both programs

static class Headset {
  [DllImport("cfgmgr32.dll", CharSet = CharSet.Unicode)]
  static extern int CM_Get_Device_Interface_List_SizeW(out int n, ref Guid g, string id, int flags);
  [DllImport("cfgmgr32.dll", CharSet = CharSet.Unicode)]
  static extern int CM_Get_Device_Interface_ListW(ref Guid g, string id, char[] b, int n, int flags);

  static string Find(string guid, string part) { // the connected device whose path contains this
    var g = new Guid(guid);
    int n;
    if (CM_Get_Device_Interface_List_SizeW(out n, ref g, null, 0) != 0 || n < 2) return null;
    var b = new char[n];
    return CM_Get_Device_Interface_ListW(ref g, null, b, n, 0) != 0
               ? null
               : new string(b).Split('\0').FirstOrDefault(x =>
                                                              x.IndexOf(part, StringComparison.OrdinalIgnoreCase) >= 0);
  }

  static string Usb() { return Find("4d1e55b2-f16f-11cf-88cb-001111000030", "vid_2d40&pid_0016"); }

  // The headset's USB device on the DisplayPort cable. It is there as soon as the cable is plugged in, before
  // DisplayPort mode starts.
  public static bool Cable() { return Usb() != null; }

  // The headset shows its display to the graphics card only when DisplayPort mode starts. NVIDIA hides headset displays
  // from Windows, so ask the card itself too.
  public static bool Display() {
    return Find("e6f07b5f-ee97-4a90-b076-33f57bf4eaa7", "#pir0008#") != null ||
           Nvidia.Displays().ContainsKey("PIR0008");
  }

  // The refresh rate the headset's display announces, 0 if unknown. It only ever offers the one it was started with.
  public static int Rate() {
    double r;
    return Nvidia.Displays().TryGetValue("PIR0008", out r) ? (int)Math.Round(r) : 0;
  }

  [DllImport("kernel32.dll", CharSet = CharSet.Unicode)]
  static extern Microsoft.Win32.SafeHandles.SafeFileHandle CreateFileW(string f, uint access, int share, IntPtr s,
                                                                       int create, int flags, IntPtr t);
  [DllImport("kernel32.dll")]
  static extern bool WriteFile(Microsoft.Win32.SafeHandles.SafeFileHandle h, byte[] b, int n, out int done, IntPtr o);

  // The message PICO Link sends for its "72 / 90 Hz" setting. The headset remembers the rate. If it is a new one, the
  // headset leaves DisplayPort mode and uses it from the next start on.
  public static bool SetRate(int hz) {
    if (hz != 72 && hz != 90) return false;
    string p = Usb();
    if (p == null) return false;
    using (var h = CreateFileW(p, 0xC0000000, 3, IntPtr.Zero, 3, 0, IntPtr.Zero)) {
      if (h.IsInvalid) return false;
      var m = new byte[64];
      m[0] = 0xAA;
      m[1] = m[2] = 0x64;
      m[3] = m[4] = 0x72;
      m[5] = (byte)hz;
      int n;
      return WriteFile(h, m, 64, out n, IntPtr.Zero) && n == 64;
    }
  }

  // GetAllDisplayIds, not GetConnectedDisplayIds: that one leaves headset displays out. Flag bit 17 = physically
  // connected.
  static class Nvidia {
    [DllImport("nvapi64.dll", EntryPoint = "nvapi_QueryInterface", CallingConvention = CallingConvention.Cdecl)]
    static extern IntPtr Query(uint id);
    [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
    delegate int Init();
    [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
    delegate int Gpus([Out] IntPtr[] g, out int n);
    [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
    delegate int Ids(IntPtr gpu, [In, Out] uint[] ids, ref int n);
    [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
    delegate int Edid(IntPtr gpu, uint id, [In, Out] byte[] e);
    static Gpus gpus;
    static Ids ids;
    static Edid edid;
    static Dictionary<string, double> last;
    static List<KeyValuePair<IntPtr, uint>> lastOn;
    static int state; // 0 not tried, 1 works, 2 no NVIDIA card

    static T Get<T>(uint id) { return (T)(object)Marshal.GetDelegateForFunctionPointer(Query(id), typeof(T)); }

    public static Dictionary<string, double> Displays() { // name and refresh rate
      var r = new Dictionary<string, double>();
      if (state == 2) return r;
      try {
        if (state == 0) {
          state = 2;
          if (Get<Init>(0x0150E828)() != 0) return r;
          gpus = Get<Gpus>(0xE5AC921F);
          ids = Get<Ids>(0x785210A2);
          edid = Get<Edid>(0x37D32E69);
          state = 1;
        }
        var g = new IntPtr[64];
        int n;
        if (gpus(g, out n) != 0) return r;
        var on = new List<KeyValuePair<IntPtr, uint>>();
        for (int i = 0; i < n; i++) {
          int k = 0;
          if (ids(g[i], null, ref k) != 0 || k == 0) continue;
          var d = new uint[k * 4];
          for (int j = 0; j < k; j++) d[j * 4] = 16 | 3 << 16; // version, connector, id, flags
          if (ids(g[i], d, ref k) != 0) continue;
          for (int j = 0; j < k; j++) {
            if ((d[j * 4 + 3] & 1 << 17) != 0) on.Add(new KeyValuePair<IntPtr, uint>(g[i], d[j * 4 + 2]));
          }
        }
        if (last != null && on.SequenceEqual(lastOn))
          return last; // reading the descriptions is the slow part: only when a display came or went
        bool all = true;
        foreach (var x in on) {
          var e = new byte[272];
          BitConverter.GetBytes(272 | 3 << 16).CopyTo(e, 0);
          if (edid(x.Key, x.Value, e) == 0)
            r[Name(e, 4)] = Hz(e, 4 + 128 + 8);
          else
            all = false;
        }
        last = all ? r : null;
        lastOn = on;
      } catch (Exception) {
        state = 2;
      }
      return r;
    }

    static double Hz(byte[] e, int o) { // DisplayID detailed timing, the place where the headset keeps its only mode
      if (e[o - 3] != 3) return 0;
      Func<int, int> w = i => e[o + i] | e[o + i + 1] << 8;
      double total = ((double)w(4) + w(6) + 2) * (w(12) + w(14) + 2);
      return ((e[o] | e[o + 1] << 8 | e[o + 2] << 16) + 1) * 10000.0 / total;
    }

    static string Name(byte[] e, int o) {
      int v = e[o + 8] << 8 | e[o + 9];
      return "" + (char)(64 + (v >> 10 & 31)) + (char)(64 + (v >> 5 & 31)) + (char)(64 + (v & 31)) +
             (e[o + 10] | e[o + 11] << 8).ToString("X4");
    }
  }

  public static string Seen() {
    return "cable " + Cable() + ", displays " + string.Join(" ", Nvidia.Displays().Keys) + ", headset display " +
           Display() + ", " + Rate() + " Hz";
  }
}

static class Pc {
  // who made this release: put your own name here if you publish a changed version
  public const string Name = "Neo 3 Link Community DisplayPort driver", Author = "GmoLargey";
  public const string Version = "1.0.0-beta.27";
  // of the headset app, as in src/app/AndroidManifest.xml: only changes with the app, so nobody has to install the same
  // one again
  public const string AppVersion = "1.0.0-beta.7";
  public const string App = "io.github.gmolargey.n3ldp",
                      Guide = "https://github.com/GmoLargey/pico-neo3-link-displayport";

  public static string Env(string n, string other) {
    var v = Environment.GetEnvironmentVariable(n);
    return string.IsNullOrEmpty(v) ? other : v;
  }

  static readonly string Local = Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData);
  public static readonly string Exe = Process.GetCurrentProcess().MainModule.FileName,
                                Here = Path.GetDirectoryName(Exe);
  // the installers
  public static readonly string Files =
      Directory.Exists(Path.Combine(Here, "files")) ? Path.Combine(Here, "files") : Here;
  public static readonly string
      Target = Env("N3LDP_TARGET", Path.Combine(Local, "n3ldp")),
      PicoLink = Env("N3LDP_PICOLINK",
                     Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFilesX86), "PICO Link"));
  public static string Ini {
    get { return Path.Combine(Target, "n3ldp.ini"); }
  }

  public static string Tool(string name) { return Path.Combine(Target, "bin", "win64", name); }

  // --- SteamVR
  static string[] Paths(string key) {
    try {
      var j = (Dictionary<string, object>)new System.Web.Script.Serialization.JavaScriptSerializer().DeserializeObject(
          File.ReadAllText(Env("VR_PATHREG_OVERRIDE", Path.Combine(Local, "openvr", "openvrpaths.vrpath"))));
      return ((object[])j[key]).Select(x => (string)x).ToArray();
    } catch (Exception) {
      return new string[0];
    }
  }

  // "runtime": SteamVR's folder, "config": where Steam keeps its settings
  public static string SteamVRPath(string what) { return Paths(what).FirstOrDefault(Directory.Exists); }

  static bool Same(string a, string b) {
    return string.Equals(a.Replace('/', '\\').TrimEnd('\\'), b, StringComparison.OrdinalIgnoreCase);
  }

  static string Runtime(string exe) {
    return Paths("runtime").Select(p => Path.Combine(p, "bin", "win64", exe)).FirstOrDefault(File.Exists);
  }

  public static bool HasSteamVR {
    get { return Runtime("vrpathreg.exe") != null; }
  }
  public static bool HasPicoLink {
    get { return Directory.Exists(Path.Combine(PicoLink, "driver", "resources")); }
  }
  public static bool Registered {
    get { return Paths("external_drivers").Any(p => Same(p, Target)); }
  }
  public static bool PicoDriverBack {
    get { return Paths("external_drivers").Any(p => Same(p, Path.Combine(PicoLink, "driver"))); }
  }

  public static bool Running(params string[] names) {
    foreach (var n in names) {
      var p = Process.GetProcessesByName(n);
      foreach (var x in p) x.Dispose();
      if (p.Length > 0) return true;
    }
    return false;
  }

  public static bool SteamVRRuns {
    get { return Running("vrserver", "vrmonitor", "vrstartup"); }
  }

  public static void StartSteamVR() {
    // as the installer does: two drivers would claim the headset
    if (PicoDriverBack && Registered)
      Run(Runtime("vrpathreg.exe"), "removedriver \"" + Path.Combine(PicoLink, "driver") + "\"");
    if (Environment.GetEnvironmentVariable("VR_PATHREG_OVERRIDE") == null) /* not in tests */
      try {
        using (var k = Microsoft.Win32.Registry.ClassesRoot.OpenSubKey(@"steam\shell\open\command")) {
          if (k != null) {
            Process.Start("steam://rungameid/250820");
            return;
          }
        }
      } catch (Exception) {}
    var s = Runtime("vrstartup.exe");
    if (s != null) Process.Start(s);
  }

  static readonly string[] Parts = { "vrmonitor",   "vrserver",    "vrcompositor",
                                     "vrdashboard", "vrwebhelper", "vrstartup" };

  // asks SteamVR's own window to close, as a click on its X does. A SteamVR that hangs is ended after 15 seconds.
  public static void StopSteamVR() {
    string kill = Path.Combine(Environment.SystemDirectory, "taskkill.exe");
    Func<int, bool> gone = s => {
      for (int i = 0; i < s * 5; i++) {
        if (!Running(Parts)) return true;
        System.Threading.Thread.Sleep(200);
      }
      return false;
    };
    bool ok = false;
    // again, as one that is still starting does not listen
    for (int i = 0; i < 5 && !ok; i++) {
      Run(kill, "/im vrmonitor.exe");
      ok = gone(3);
    }
    if (!ok) {
      Starter.Log("SteamVR did not close by itself");
      foreach (var p in Parts)
        if (Running(p)) Run(kill, "/f /im " + p + ".exe");
      gone(3);
    }
  }

  // the mirror and the hidden area window: their files are replaced too. A recording is finished before the mirror
  // closes
  public static void CloseTools() {
    foreach (var n in new[] { "n3ldp_mirror", "n3ldp_hidden" })
      foreach (var p in Process.GetProcessesByName(n)) {
        using (p) {
          try {
            p.CloseMainWindow();
            p.WaitForExit(10000);
          } catch (Exception) {}
        }
      }
  }

  // Steam needs a moment to notice that SteamVR has ended, and ignores a start before that
  public static void RestartSteamVR() {
    StopSteamVR();
    for (int n = 0; n < 3 && !SteamVRRuns; n++) {
      System.Threading.Thread.Sleep(2000);
      StartSteamVR();
      for (int i = 0; i < 30 && !SteamVRRuns; i++) System.Threading.Thread.Sleep(200);
    }
  }

  // Steam's overlay can crash SteamVR's own window right at the start. That window then stays as it is, does not answer
  // any more, and everything else waits for it.
  static int frozen; // which one it was

  // asks its window and waits up to 5 seconds
  public static bool SteamVRFrozen() {
    bool f = false;
    foreach (var p in Process.GetProcessesByName("vrmonitor")) {
      using (p) {
        try {
          if (!f && !p.Responding) {
            f = true;
            frozen = p.Id;
          }
        } catch (Exception) {}
      }
    }
    return f;
  }

  // the rest of SteamVR ends by itself when its window is gone
  public static void ReplaceFrozen() {
    try {
      using (var p = Process.GetProcessById(frozen)) {
        if (p.ProcessName == "vrmonitor") {
          p.Kill();
          p.WaitForExit(5000);
        }
      }
    } catch (Exception) {}
    RestartSteamVR();
  }

  // --- OpenXR: one runtime for the whole PC. Games find this headset only through SteamVR's.
  // tests use a key of their own
  static string XrKey {
    get { return Env("N3LDP_XRKEY", @"HKLM\SOFTWARE\Khronos\OpenXR\1"); }
  }

  static string XrFile(int bits) {
    var d = Runtime("vrpathreg.exe");
    return d == null
               ? null
               : Path.GetFullPath(Path.Combine(Path.GetDirectoryName(d), "..", "..", "steamxr_win" + bits + ".json"));
  }

  static string XrNow(int bits) {
    string k = XrKey;
    bool own = k.StartsWith("HKCU");
    try {
      var hive = own ? Microsoft.Win32.RegistryHive.CurrentUser : Microsoft.Win32.RegistryHive.LocalMachine;
      var view = bits == 32 ? Microsoft.Win32.RegistryView.Registry32 : Microsoft.Win32.RegistryView.Registry64;
      using (var b = Microsoft.Win32.RegistryKey.OpenBaseKey(hive, view)) {
        using (var x = b.OpenSubKey(k.Substring(5) + (own ? "\\" + bits : ""))) {
          return x == null ? "" : x.GetValue("ActiveRuntime") as string ?? "";
        }
      }
    } catch (Exception) {
      return "";
    }
  }

  public static string XrOther() { // "" if SteamVR is set, otherwise the name of what is
    foreach (int bits in new[] { 64, 32 }) {
      string f = XrNow(bits), w = XrFile(bits);
      if (w == null || Same(f, w)) continue;
      string l = f.ToLowerInvariant();
      if (f == "") return "nothing";
      string[] names = { "steamxr",      "SteamVR in another folder", "virtualdesktop", "Virtual Desktop",
                         "oculus",       "Meta Quest Link",           "pico",           "PICO Connect",
                         "mixedreality", "Windows Mixed Reality" };
      for (int i = 0; i < names.Length; i += 2)
        if (l.Contains(names[i])) return names[i + 1];
      return Path.GetFileNameWithoutExtension(f);
    }
    return "";
  }

  public static void XrSteamVR() { // Windows asks for permission, because this counts for every user of the PC
    string reg = "\"" + Path.Combine(Environment.SystemDirectory, "reg.exe") + "\" add \"";
    bool own = XrKey.StartsWith("HKCU");
    Func<int, string> one = b =>
        reg + XrKey + (own ? "\\" + b : "") + "\" /v ActiveRuntime /t REG_SZ /d \"" + XrFile(b) + "\" /f /reg:" + b;
    var i = new ProcessStartInfo(Path.Combine(Environment.SystemDirectory, "cmd.exe"),
                                 "/c \"" + one(64) + " && " + one(32) +
                                     "\"") { UseShellExecute = true, WindowStyle = ProcessWindowStyle.Hidden };
    if (!own) i.Verb = "runas";
    using (var p = Process.Start(i)) p.WaitForExit(20000);
  }

  public static void Reset() { // the settings files as they come with this version; the old ones stay next to them
    foreach (var n in new[] { "n3ldp.ini", "distortion.ini" }) {
      string f = Path.Combine(Target, n), d = Path.Combine(Files, "pc", "n3ldp", n);
      if (File.Exists(f))
        File.Copy(f, Path.Combine(Target, Path.GetFileNameWithoutExtension(n) + ".before-reset.ini"), true);
      Patient(() => File.WriteAllBytes(f, File.ReadAllBytes(d)));
    }
  }

  // another program may just be reading the file
  static void Patient(Action a) {
    for (int i = 0;; i++) try {
        a();
        return;
      } catch (IOException) {
        if (i == 20) throw;
        System.Threading.Thread.Sleep(50);
      }
  }

  static bool Equal(string a, string b) {
    try {
      return File.ReadAllBytes(a).SequenceEqual(File.ReadAllBytes(b));
    } catch (Exception) {
      return false;
    }
  }

  public static bool Installed {
    get { return File.Exists(Tool("driver_n3ldp.dll")) && Registered; }
  }
  // the kept window too: the driver can be the same in two versions
  public static bool Current {
    get {
      return new[] { "driver_n3ldp.dll", "n3ldp_mirror.exe", "n3ldp_hidden.exe" }.All(
                 f => Equal(Tool(f), Path.Combine(Files, "pc", "n3ldp", "bin", "win64", f))) &&
             (!File.Exists(Kept) || Equal(Kept, Exe));
    }
  }

  // --- programs
  public static int Run(string exe, string args, Action<string> line = null, int seconds = 20) {
    var i = new ProcessStartInfo(exe, args) { UseShellExecute = false,
                                              CreateNoWindow = true,
                                              RedirectStandardOutput = true,
                                              RedirectStandardError = true,
                                              RedirectStandardInput = true,
                                              StandardOutputEncoding = Encoding.UTF8,
                                              StandardErrorEncoding = Encoding.UTF8 };
    using (var p = new Process { StartInfo = i }) {
      DataReceivedEventHandler got = (o, e) => {
        if (e.Data != null && line != null) lock (i) line(e.Data);
      };
      p.OutputDataReceived += got;
      p.ErrorDataReceived += got;
      p.Start();
      p.StandardInput.Close();
      p.BeginOutputReadLine();
      p.BeginErrorReadLine();
      if (!p.WaitForExit(seconds * 1000)) {
        try {
          p.Kill();
        } catch (Exception) {}
        return -1;
      }
      // Not the endless WaitForExit: adb leaves a server running that keeps the pipes open.
      System.Threading.Thread.Sleep(150);
      return p.ExitCode;
    }
  }

  public static int Script(string file, string args, Action<string> line) {
    string f = Path.Combine(Files, file).Replace("'", "''");
    return Run(
        "powershell.exe",
        "-NoProfile -ExecutionPolicy Bypass -Command \"[Console]::OutputEncoding = New-Object Text.UTF8Encoding $false; try { & '" +
            f + "' " + args + " } catch { Write-Host $_.Exception.Message; exit 1 }\"",
        line, 240);
  }

  public static string Adb() {
    var c = new List<string>();
    foreach (var d in (Environment.GetEnvironmentVariable("PATH") ?? "").Split(';'))
      if (d.Trim() != "") try {
          c.Add(Path.Combine(d.Trim(' ', '"'), "adb.exe"));
        } catch (ArgumentException) {}
    c.Add(Path.Combine(Files, "platform-tools", "adb.exe"));
    c.Add(Path.Combine(Local, "Android", "Sdk", "platform-tools", "adb.exe"));
    try {
      foreach (var d in Directory.GetDirectories(Path.Combine(Local, "Microsoft", "WinGet", "Packages"),
                                                 "Google.PlatformTools*"))
        c.Add(Path.Combine(d, "platform-tools", "adb.exe"));
    } catch (IOException) {}
    return c.FirstOrDefault(File.Exists);
  }

  // --- settings: the driver's n3ldp.ini, and one small file for this program
  public static string Get(string file, string key, string other) {
    try {
      foreach (var l in File.ReadAllLines(file)) {
        var m = Regex.Match(l, @"^\s*(\w+)\s*=\s*(.*?)\s*$");
        if (m.Success && m.Groups[1].Value == key) return m.Groups[2].Value;
      }
    } catch (IOException) {}
    return other;
  }

  public static double TimingFor(string hz) { return hz == "72" ? 14 : 11.5; } // as timingFor in src/driver/page.h

  public static double Timing {
    get {
      double v = Number("vsyncToPhotonsMs", 0);
      return v > 0 ? v : TimingFor(Get(Ini, "displayFrequency", "90"));
    }
  }

  public static double Number(string key, double other) {
    double v;
    return double.TryParse(Get(Ini, key, ""), System.Globalization.NumberStyles.Float,
                           System.Globalization.CultureInfo.InvariantCulture, out v)
               ? v
               : other;
  }

  [System.Runtime.CompilerServices.MethodImpl(System.Runtime.CompilerServices.MethodImplOptions.Synchronized)]
  public static void Set(string file, string key, string value) { // one at a time: several threads write window.ini
    Directory.CreateDirectory(Path.GetDirectoryName(file));
    Patient(() => {
      var l = File.Exists(file) ? File.ReadAllLines(file).ToList() : new List<string>();
      int i = l.FindIndex(x => Regex.IsMatch(x, @"^\s*" + key + @"\s*="));
      if (i < 0)
        l.Add(key + " = " + value);
      else
        l[i] = key + " = " + value;
      File.WriteAllLines(file, l, new UTF8Encoding(false));
    });
  }

  public static readonly string Own = Path.Combine(Target, "window.ini");

  // --- the copy that stays on this PC, so the unpacked download is not needed any more
  public const string WindowFile = "Neo 3 Link.exe";
  public static string Kept {
    get { return Path.Combine(Target, "setup", WindowFile); }
  }
  public static string StarterFile {
    get {
      const string n = "Neo 3 Link Auto-Start.exe";
      string k = Path.Combine(Target, "setup", "files", "pc", n);
      return File.Exists(k) ? k : Path.Combine(Files, "pc", n);
    }
  }

  // the old file may still be held for a moment: by the helper on its way out, or by a virus scanner
  static void Put(string from, string to) {
    var b = File.ReadAllBytes(from);
    for (int i = 0;; i++) try {
        File.WriteAllBytes(to, b);
        return;
      } catch (IOException) {
        if (i >= 60) throw;
        System.Threading.Thread.Sleep(250);
      }
  }

  static void Copy(string from, string to) { // contents only
    Directory.CreateDirectory(to);
    foreach (var f in Directory.GetFiles(from)) Put(f, Path.Combine(to, Path.GetFileName(f)));
    foreach (var d in Directory.GetDirectories(from)) Copy(d, Path.Combine(to, Path.GetFileName(d)));
  }

  static string Menu {
    get {
      return Path.Combine(Env("N3LDP_MENU", Environment.GetFolderPath(Environment.SpecialFolder.Programs)),
                          "Neo 3 Link.lnk");
    }
  }

  public static void Keep() {
    if (!Same(Exe, Kept)) {
      string s = Path.Combine(Target, "setup");
      Copy(Path.Combine(Files, "pc"), Path.Combine(s, "files", "pc"));
      Copy(Path.Combine(Files, "headset"), Path.Combine(s, "files", "headset"));
      Put(Exe, Kept);
    }
    Link(Menu);
    // an icon the user has deleted stays away when updating
    if (File.Exists(Desk) || Get(Own, "desktopIcon", "0") != "1") {
      Link(Desk);
      Set(Own, "desktopIcon", "1");
    }
  }

  static string Desk {
    get {
      return Path.Combine(Env("N3LDP_DESKTOP", Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory)),
                          "Neo 3 Link.lnk");
    }
  }

  static void Link(string file) {
    dynamic sh = Activator.CreateInstance(Type.GetTypeFromProgID("WScript.Shell"));
    dynamic l = sh.CreateShortcut(file);
    l.TargetPath = Kept;
    l.WorkingDirectory = Path.GetDirectoryName(Kept);
    l.Description = Name;
    l.Save();
  }

  public static string AppFile() { // the app under a name people recognise, alone in its folder
    string d = Path.Combine(Target, "headset app"), f = Path.Combine(d, "Neo 3 Link touch and trackers.apk");
    Directory.CreateDirectory(d);
    File.WriteAllBytes(f, File.ReadAllBytes(Path.Combine(Files, "headset", "n3ldp.apk")));
    return f;
  }

  public static void Forget() {
    AutoStart = false;
    Set(Own, "desktopIcon", "0");
    foreach (var f in new[] { Menu, Desk })
      if (File.Exists(f)) File.Delete(f);
  }

  static readonly string RunKey = Env("N3LDP_RUNKEY", @"Software\Microsoft\Windows\CurrentVersion\Run");
  // "start SteamVR by itself": the program that waits for it runs, and starts with Windows
  public static bool AutoStart {
    get { return Get(Own, "startSteamVR", "0") == "1"; }
    set {
      Set(Own, "startSteamVR", value ? "1" : "0");
      if (Environment.GetEnvironmentVariable("N3LDP_TARGET") != null &&
          Environment.GetEnvironmentVariable("N3LDP_RUNKEY") == null)
        return; // tests leave Windows alone

      using (var k = Microsoft.Win32.Registry.CurrentUser.CreateSubKey(RunKey)) {
        if (value)
          k.SetValue("Neo 3 Link", "\"" + StarterFile + "\"");
        else
          k.DeleteValue("Neo 3 Link", false);
      }
    }
  }
}
