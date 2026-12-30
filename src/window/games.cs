// Games that need something else than Oculus Touch: which games there are, what SteamVR shows them, and the report for
// GitHub. Everything is read from Steam's own files on this PC, nothing is sent: the report opens in the browser,
// filled in, and the user sends it.
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Text;
using System.Text.RegularExpressions;

using Json = System.Collections.Generic.Dictionary<string, object>;

class Game {
  public string Key = "", Name = "";
  public long Last; // when SteamVR last started it
  public string Id {
    get { return Key.StartsWith("steam.app.") ? Key.Substring(10) : ""; }
  }

  public override string ToString() { return Name; }
}

class Shown {                    // what SteamVR tells a game about headset and controllers
  public bool Own, Driver, Ours; // a binding of the user's, one the driver brings for this game, one set by this window
  public string As = "", Model = "", Offsets = ""; // "" = as always
  public bool Hmd = true;
  public bool Vive {
    get { return As.StartsWith("vive"); }
  }
}

static class Games {
  const string Pads = "pico_controller", Hands = "n3ldp_hand", Current = "_250820_CurrentURL_";

  public static Json Read(string file) {
    try {
      return new System.Web.Script.Serialization.JavaScriptSerializer { MaxJsonLength = 1 << 26 }.DeserializeObject(
                 File.ReadAllText(file)) as Json ??
             new Json();
    } catch (Exception) {
      return new Json();
    }
  }

  public static object At(object j, params string[] path) {
    foreach (var p in path) {
      var d = j as Json;
      if (d == null || !d.TryGetValue(p, out j)) return null;
    }
    return j;
  }

  public static string Config {
    get { return Pc.SteamVRPath("config"); }
  }

  public static List<Game> All() { // the last played first, the others by name
    var l = new List<Game>();
    if (Config == null) return l;
    foreach (var a in At(Read(Path.Combine(Config, "steamapps.vrmanifest")), "applications") as object[] ??
             new object[0]) {
      var g = new Game { Key = At(a, "app_key") as string ?? "",
                         Name = (At(a, "strings", "en_us", "name") as string ?? "").Trim() };
      if (g.Id == "" || g.Name == "") continue;
      long.TryParse(At(Read(Path.Combine(Config, "vrappconfig", g.Key + ".vrappconfig")), "last_launch_time") as string,
                    out g.Last);
      l.Add(g);
    }
    return l.OrderByDescending(g => g.Last).ThenBy(g => g.Name, StringComparer.CurrentCultureIgnoreCase).ToList();
  }

  // the file behind one of SteamVR's binding addresses
  static string Binding(string key, string url, string pads) {
    const string shop = "vr-input-workshop://";
    if (url.StartsWith("file:///")) {
      string f = new Uri(url).LocalPath;
      return File.Exists(f) ? f : null;
    }
    if (!url.StartsWith(shop)) return null;
    var files = new List<string>();
    var vr = Pc.SteamVRPath("runtime");
    var d =
        vr == null ? null : Path.Combine(vr, "..", "..", "workshop", "content", "250820", url.Substring(shop.Length));
    if (d != null && Directory.Exists(d)) files.AddRange(Directory.GetFiles(d));
    files.Add(Path.Combine(Pc.Env("N3LDP_DOCUMENTS", Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments)),
                           "steamvr", "input", key + "_" + pads + ".json")); // the last change, before Steam has it
    return files.Where(File.Exists).OrderByDescending(File.GetLastWriteTimeUtc).FirstOrDefault();
  }

  // the binding chosen for a game: setting and address. kind: "legacy", "steamvrinput", "openxr" or "" for any
  static KeyValuePair<string, string> Chosen(string key, string pads, string kind) {
    var j = At(Read(Path.Combine(Config, "steamvr.vrsettings")), key) as Json ?? new Json();
    return j.Where(x => x.Key.StartsWith(pads + Current + kind) && !string.IsNullOrEmpty(x.Value as string))
        .Select(x => new KeyValuePair<string, string>(x.Key, (string)x.Value))
        .FirstOrDefault();
  }

  // ---- "Fit my hands": the driver makes the correction while the game runs and keeps it in its settings as
  // "folder/program: numbers", split by |. Here only: which entry is this game's, and taking it out again.
  static string Installed(Game g) { // the game's folder below steamapps/common, "" if Steam does not have it
    if (g == null || g.Id == "" || Config == null) return "";
    string steam = Path.GetDirectoryName(Path.GetFullPath(Config).TrimEnd('\\'));
    var all = new List<string> { steam };
    try {
      string f = Path.Combine(steam, "steamapps", "libraryfolders.vdf");
      if (File.Exists(f))
        foreach (Match m in Regex.Matches(File.ReadAllText(f), "\"path\"\\s+\"([^\"]+)\""))
          all.Add(m.Groups[1].Value.Replace("\\\\", "\\"));
      foreach (var l in all) {
        string a = Path.Combine(l, "steamapps", "appmanifest_" + g.Id + ".acf");
        if (!File.Exists(a)) continue;
        var m = Regex.Match(File.ReadAllText(a), "\"installdir\"\\s+\"([^\"]+)\"");
        if (m.Success) return m.Groups[1].Value;
      }
    } catch (IOException) {}
    return "";
  }

  static IEnumerable<string> Fits() {
    return Pc.Get(Pc.Ini, "handFit", "").Split('|').Select(x => x.Trim()).Where(x => x != "");
  }

  static bool FitOf(Game g, string entry) {
    string d = Installed(g);
    return d != "" && entry.StartsWith(d + "/", StringComparison.OrdinalIgnoreCase);
  }

  public static string Fit(Game g) { // the numbers, "" for none
    var e = Fits().FirstOrDefault(x => FitOf(g, x));
    return e == null ? "" : e.Substring(e.LastIndexOf(':') + 1).Trim();
  }

  public static void FitUndo(Game g) { Pc.Set(Pc.Ini, "handFit", string.Join(" | ", Fits().Where(x => !FitOf(g, x)))); }

  public static Shown Look(Game g) {
    var s = new Shown();
    if (g == null || g.Key == "" || Config == null) return s;
    string url = Chosen(g.Key, Pads, "").Value, file = url == null ? null : Binding(g.Key, url, Pads);
    s.Ours = file != null && Same(file, Made(g.Key, Pads));
    s.Own = file != null;
    if (!s.Own) {
      string input = Path.Combine(Pc.Target, "resources", "input");
      foreach (var b in At(Read(Path.Combine(input, "n3ldp_controller_profile.json")), "default_bindings")
                   as object[] ??
               new object[0])
        if (At(b, "app_key") as string == g.Key) {
          s.Driver = true;
          file = Path.Combine(input, At(b, "binding_url") as string ?? "");
        }
    }
    if (file == null) return s;
    var o = At(Read(file), "options");
    s.As = At(o, "simulated_controller_type") as string ?? "";
    if (s.As == "none") s.As = "";
    s.Hmd = !(At(o, "simulate_hmd") is bool h) || h;
    s.Model = Convert.ToString(At(o, "simulate_rendermodel"));
    s.Offsets = string.Join("; ", (At(o, "device_offsets") as object[] ?? new object[0])
                                      .Select(x => At(x, "role") + " " + Three(At(x, "offset_position"), 1000) +
                                                   " mm, " + Three(At(x, "offset_rotation"), 1) + " deg"));
    return s;
  }

  // ---- "Do it for me": a copy of the game's binding that says Vive, chosen for this game in SteamVR's settings, and
  // back. The bare hands get one too, as the controllers loaded last decide what the headset is called.
  static string Folder {
    get { return Path.Combine(Pc.Target, "games"); }
  }

  static string Made(string key, string pads) { return Path.Combine(Folder, key + "_" + pads + ".json"); }

  static string Before(string key) { return Path.Combine(Folder, key + ".before.json"); } // what was chosen until then

  static bool Same(string a, string b) {
    return string.Equals(Path.GetFullPath(a), Path.GetFullPath(b), StringComparison.OrdinalIgnoreCase);
  }

  // which of SteamVR's three ways a game uses. SteamVR leaves this in its files after the first start of the game
  static string Kind(string key) {
    foreach (var k in new[] { "openxr", "steamvrinput" })
      if (Chosen(key, Pads, k).Key != null) return k;
    var x = Path.Combine(Config, "openxr");
    if (Directory.Exists(x) && Directory.GetFiles(x, key + "_*").Length > 0) return "openxr";
    foreach (var a in At(Read(Path.Combine(Config, "steamapps.vrmanifest")), "applications") as object[] ??
             new object[0])
      if (At(a, "app_key") as string == key) {
        if (At(a, "is_openxr") != null && Convert.ToInt32(At(a, "is_openxr")) != 0) return "openxr";
        if (!string.IsNullOrEmpty(At(a, "action_manifest_path") as string)) return "steamvrinput";
      }
    var log = Pc.SteamVRPath("log");
    if (log != null)
      foreach (var f in Directory.GetFiles(log, "vrclient_*.txt")) {
        bool it = false;
        try {
          using (var r = new StreamReader(new FileStream(
                     f, FileMode.Open, FileAccess.Read,
                     FileShare.ReadWrite | FileShare.Delete))) for (string l; (l = r.ReadLine()) != null;) {
            if (l.Contains("App key after connect message:")) it = l.TrimEnd().EndsWith(":" + key);
            if (it && l.Contains("SetActionManifest: Action Manifest Path set")) return "steamvrinput";
          }
        } catch (IOException) {}
      }
    return "legacy";
  }

  // the binding to start from: setting and file. null: a newer game without a binding of the user's own. SteamVR makes
  // one for it while it runs, and only its own pages can change that
  static KeyValuePair<string, string>? From(string key, string pads) {
    string kind = Kind(key);
    if (kind == "openxr") return null;
    var c = Chosen(key, pads, kind);
    string f = c.Key == null ? null : Binding(key, c.Value, pads);
    if (f == null && kind == "legacy") {
      string input = Path.Combine(Pc.Target, "resources", "input");
      string profile = pads == Pads ? "n3ldp_controller_profile.json" : pads + "_profile.json";
      f = Path.Combine(input,
                       Path.GetFileName(At(Read(Path.Combine(input, profile)), "legacy_binding") as string ?? "?"));
    }
    if (f == null || !File.Exists(f)) return null;
    return new KeyValuePair<string, string>(pads + Current + kind, f);
  }

  public static bool Can(Game g) { return g != null && g.Key != "" && Config != null && From(g.Key, Pads) != null; }

  public static bool CanUndo(Game g) { return g != null && g.Key != "" && File.Exists(Before(g.Key)); }

  public static void Vive(Game g) { // throws what the user should read
    var set = new Dictionary<string, string>();
    var old = new Json();
    Directory.CreateDirectory(Folder);
    foreach (var pads in new[] { Pads, Hands }) {
      var from = From(g.Key, pads);
      if (from == null && pads == Pads) throw new Exception("This game's buttons could not be read.");
      if (from == null) continue;
      var j = Read(from.Value.Value);
      if (At(j, "bindings") == null) throw new Exception("This game's buttons could not be read.");
      var o = At(j, "options") as Json ?? new Json();
      o["simulated_controller_type"] = "vive_controller";
      o["simulate_hmd"] = true;
      o["simulate_rendermodel"] = "full";
      j["options"] = o;
      j["name"] = "Neo 3 Link, as a Vive";
      j["description"] = "Set by the Neo 3 Link window";
      j["app_key"] = g.Key;
      // without it SteamVR takes the binding for one of the other kind and drops it again
      j["category"] = from.Value.Key.EndsWith("legacy") ? "legacy" : "steamvr_input";
      string f = Made(g.Key, pads);
      File.WriteAllText(
          f, new System.Web.Script.Serialization.JavaScriptSerializer { MaxJsonLength = 1 << 26 }.Serialize(j));
      old[from.Value.Key] = Chosen(g.Key, pads, from.Value.Key.Substring((pads + Current).Length)).Value ?? "";
      set[from.Value.Key] = new Uri(f).AbsoluteUri;
    }
    File.WriteAllText(Before(g.Key), new System.Web.Script.Serialization.JavaScriptSerializer().Serialize(old));
    try {
      Choose(g.Key, set);
    } catch (Exception) {
      Undo(g.Key);
      throw;
    }
  }

  static void Choose(string key, Dictionary<string, string> set) {
    Settings.Put(key, set);
    for (int i = 0; i < 50; i++) { // SteamVR writes its file a moment later, and everything here is read from there
      var j = At(Read(Path.Combine(Config, "steamvr.vrsettings")), key) as Json ?? new Json();
      if (set.All(x => (At(j, x.Key) as string ?? "") == (x.Value ?? ""))) return;
      System.Threading.Thread.Sleep(100);
    }
    throw new Exception("SteamVR did not save the change. Try again.");
  }

  public static void Undo(string key) {
    var set = new Dictionary<string, string>();
    foreach (var x in Read(Before(key))) {
      string pads = x.Key.StartsWith(Pads) ? Pads : Hands;
      var now = Chosen(key, pads, x.Key.Substring((pads + Current).Length)).Value;
      // something else chosen in SteamVR since then: that stays
      if (now != null && now == new Uri(Made(key, pads)).AbsoluteUri) set[x.Key] = x.Value as string;
    }
    if (set.Count > 0) Choose(key, set);
    File.Delete(Before(key));
    foreach (var pads in new[] { Pads, Hands }) File.Delete(Made(key, pads));
  }

  // before the driver is removed: a game whose binding is gone would have no buttons at all
  public static int UndoAll() {
    if (!Directory.Exists(Folder)) return 0;
    var l = Directory.GetFiles(Folder, "*.before.json");
    foreach (var f in l) Undo(Path.GetFileName(f).Replace(".before.json", ""));
    return l.Length;
  }

  static string Three(object a, double k) {
    return string.Join("/", (a as object[] ?? new object[0])
                                .Select(x => Math.Round(Convert.ToDouble(x) * k, 1)
                                                 .ToString(System.Globalization.CultureInfo.InvariantCulture)));
  }

  public static string Called(string type) { // SteamVR's names for its controllers
    switch (type) {
    case "vive_controller": return "Vive";
    case "vive_cosmos_controller": return "Vive Cosmos";
    case "knuckles": return "Valve Index";
    case "oculus_touch": return "Oculus Touch";
    case "holographic_controller": return "Windows Mixed Reality";
    }
    return type;
  }

  // the filled-in report. Only what is written here goes into it, and the user sees it before it is sent
  public static string Report(string name, Game g, IEnumerable<string> problems, string helped, Shown s, int hz) {
    string what = string.Join(", ", problems), id = g == null ? "" : g.Id;
    var b = new StringBuilder();
    b.Append("**Game:** " + name + "\n");
    b.Append("**Steam:** " + (id != "" ? "https://store.steampowered.com/app/" + id : "not found in Steam's list") +
             "\n");
    b.Append("**Problem:** " + what + "\n");
    b.Append("**Fixed by the setting below:** " + helped + "\n\n");
    b.Append("**Controllers shown as:** " + (s.As == "" ? "not changed" : Called(s.As)) + "\n");
    if (s.As != "") b.Append("**Headset shown as the same:** " + (s.Hmd ? "yes" : "no") + "\n");
    if (s.Model != "" && s.As != "") b.Append("**Render model:** " + s.Model + "\n");
    if (s.Offsets != "") b.Append("**Controller offsets:** " + s.Offsets + "\n");
    if (Fit(g) != "") b.Append("**Hands fitted (mm, degrees, left):** " + Fit(g) + "\n");
    b.Append("**Binding:** " +
             (s.Ours     ? "set by the PC window"
              : s.Own    ? "own"
              : s.Driver ? "the driver's for this game"
                         : "default") +
             "\n");
    b.Append("**Driver:** " + Pc.Version + (hz > 0 ? ", " + hz + " Hz" : "") + "\n\n");
    b.Append("**Anything else?**\n");
    string title = "Game: " + name + (id != "" ? " (" + id + ")" : "") + ": " + what;
    return Pc.Guide + "/issues/new?title=" + Uri.EscapeDataString(title) +
           "&body=" + Uri.EscapeDataString(b.ToString());
  }
}

// SteamVR's settings through its public interface, OpenVR. Works while SteamVR runs, and when it does not
static class Settings {
  [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
  static extern IntPtr LoadLibraryExW(string file, IntPtr none, uint how);
  [DllImport("kernel32.dll", CharSet = CharSet.Ansi)]
  static extern IntPtr GetProcAddress(IntPtr lib, string name);
  [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
  delegate uint Init(out int error, int type, IntPtr none);
  [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
  delegate void Shutdown();
  [UnmanagedFunctionPointer(CallingConvention.Cdecl, CharSet = CharSet.Ansi)]
  delegate IntPtr Interface(string name, out int error);
  [UnmanagedFunctionPointer(CallingConvention.StdCall)]
  delegate void SetOnOff(byte[] section, byte[] key, [MarshalAs(UnmanagedType.I1)] bool value, out int error);
  [UnmanagedFunctionPointer(CallingConvention.StdCall)]
  delegate void SetWhole(byte[] section, byte[] key, int value, out int error);
  [UnmanagedFunctionPointer(CallingConvention.StdCall)]
  delegate void SetNumber(byte[] section, byte[] key, float value, out int error);
  [UnmanagedFunctionPointer(CallingConvention.StdCall)]
  delegate void SetText(byte[] section, byte[] key, byte[] value, out int error);
  [UnmanagedFunctionPointer(CallingConvention.StdCall)]
  delegate void Remove(byte[] section, byte[] key, out int error);

  static T Get<T>(IntPtr p)
      where T : class {
    if (p == IntPtr.Zero) throw new Exception("SteamVR's settings could not be opened.");
    return Marshal.GetDelegateForFunctionPointer(p, typeof(T)) as T;
  }

  static byte[] Utf8(string s) { return Encoding.UTF8.GetBytes(s + "\0"); }

  public static void Put(string section, Dictionary<string, string> values) {
    Put(values.Select(x => new Setting { Section = section, Key = x.Key, Value = x.Value }));
  }

  public static void Put(IEnumerable<Setting> values) { // "" or null takes the entry out
    var vr = Pc.SteamVRPath("runtime");
    var lib =
        vr == null ? IntPtr.Zero : LoadLibraryExW(Path.Combine(vr, "bin", "win64", "openvr_api.dll"), IntPtr.Zero, 8);
    if (lib == IntPtr.Zero) throw new Exception("SteamVR was not found.");
    bool ran = Pc.SteamVRRuns;
    int e;
    Get<Init>(GetProcAddress(lib, "VR_InitInternal2"))(out e, 4, IntPtr.Zero); // 4: a utility, needs no headset
    if (e != 0) throw new Exception("SteamVR's settings could not be opened (" + e + ").");
    try {
      var t = Get<Interface>(GetProcAddress(lib, "VR_GetGenericInterface"))("FnTable:IVRSettings_003", out e);
      if (t == IntPtr.Zero || e != 0) throw new Exception("SteamVR's settings could not be opened (" + e + ").");
      foreach (var x in values) {
        byte[] section = Utf8(x.Section), key = Utf8(x.Key);
        Func<int, IntPtr> f = i => Marshal.ReadIntPtr(t, i * IntPtr.Size);
        if (x.Value == null || x.Value as string == "")
          Get<Remove>(f(10))(section, key, out e);
        else if (x.Value is string)
          Get<SetText>(f(4))(section, key, Utf8((string)x.Value), out e);
        else if (x.Value is bool)
          Get<SetOnOff>(f(1))(section, key, (bool)x.Value, out e);
        else if (x.Value is int)
          Get<SetWhole>(f(2))(section, key, (int)x.Value, out e);
        else
          Get<SetNumber>(f(3))(section, key, Convert.ToSingle(x.Value), out e);
        if (e != 0) throw new Exception("SteamVR did not take the change (" + e + ").");
      }
    } finally {
      Get<Shutdown>(GetProcAddress(lib, "VR_ShutdownInternal"))();
      // with SteamVR closed, its server was started for this (without any driver) and ends by itself after 2 seconds.
      // Until then the scripts that install or remove the driver would take it for a running SteamVR
      for (int i = 0; i < 60 && !ran && Pc.SteamVRRuns; i++) System.Threading.Thread.Sleep(100);
    }
  }
}
