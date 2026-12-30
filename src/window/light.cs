// SteamVR's own settings that a switch in this window changes: what was there is kept in a file next to the driver's
// settings and comes back when it is switched off. And one such switch, "Optimise SteamVR environment".
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

class Setting { // one of SteamVR's own
  public string Section, Key;
  public object Value; // null: not set, so SteamVR's default counts
}

class Borrowed {
  readonly Setting[] want;
  readonly string file;
  readonly Func<Setting, object, bool> asGood; // the user's own number does the same, so it stays

  public Borrowed(string file, Func<Setting, object, bool> asGood, params Setting[] want) {
    this.file = file;
    this.asGood = asGood;
    this.want = want;
  }

  string Before {
    get { return Path.Combine(Pc.Target, file); }
  }

  static object Own(Setting s) { // as the user has it, null if never set
    return Games.At(Games.Read(Path.Combine(Games.Config, "steamvr.vrsettings")), s.Section, s.Key);
  }

  static object Now(Setting s) {
    var vr = Pc.SteamVRPath("runtime");
    return Own(s) ?? (vr == null ? null
                                 : Games.At(Games.Read(Path.Combine(vr, "resources", "settings", "default.vrsettings")),
                                            s.Section, s.Key));
  }

  static bool Same(object a, object b) {
    if (a == null || b == null) return a == b;
    if (a is string || b is string) return a.Equals(b);
    return Math.Abs(Convert.ToDouble(a) - Convert.ToDouble(b)) < 1e-6;
  }

  bool Fine(Setting s) {
    object n = Now(s);
    return Same(n, s.Value) || n != null && !(n is string) && asGood(s, n);
  }

  static void Apply(List<Setting> l) {
    if (l.Count == 0) return;
    Settings.Put(l);
    for (int i = 0; i < 50; i++) { // SteamVR writes its file a moment later
      if (l.All(s => s.Value == null ? Own(s) == null : Same(Now(s), s.Value))) return;
      System.Threading.Thread.Sleep(100);
    }
    throw new Exception("SteamVR did not save the change. Try again.");
  }

  static void Ready() {
    if (Games.Config == null) throw new Exception("SteamVR was not found. Start it once.");
  }

  public void Take() { // throws what the user should read
    Ready();
    var old = Games.Read(Before);
    var l = want.Where(s => !Fine(s)).ToList();
    foreach (var s in l)
      if (!old.ContainsKey(s.Section + "/" + s.Key)) old[s.Section + "/" + s.Key] = Own(s);
    Directory.CreateDirectory(Pc.Target);
    File.WriteAllText(Before, new System.Web.Script.Serialization.JavaScriptSerializer().Serialize(old));
    try {
      Apply(l);
    } catch (Exception) {
      try {
        Back();
      } catch (Exception) {} // the first reason is the one to show. The file stays, for the next try
      throw;
    }
  }

  public void Back() {
    Ready();
    var old = Games.Read(Before);
    // something else chosen in SteamVR since then: that stays. Now, not Own: SteamVR drops an entry that is the same as
    // its default, as with Home switched off
    Apply(want.Where(s => old.ContainsKey(s.Section + "/" + s.Key) && Same(Now(s), s.Value))
              .Select(s => new Setting { Section = s.Section, Key = s.Key, Value = old[s.Section + "/" + s.Key] })
              .Where(s => !Same(Own(s), s.Value))
              .ToList());
    File.Delete(Before);
  }
}

static class Lighter { // what SteamVR draws around the games, made cheaper
  // SteamVR Home off, the picture instead of the aurora, the "Medium" grid ("Sparse" would be 3), Room Setup at 20 %
  static readonly Borrowed Environment = new Borrowed(
      "light.before.json",
      (s, now) => s.Key == "CollisionBoundsStyle" ? Convert.ToDouble(now) >= 3
                                                  : s.Key == "resolutionScale" && Convert.ToDouble(now) < 20,
      new Setting { Section = "steamvr", Key = "enableHomeApp", Value = false },
      new Setting { Section = "steamvr", Key = "environmentMode", Value = 0 },
      new Setting { Section = "collisionBounds", Key = "CollisionBoundsStyle", Value = 1 },
      new Setting { Section = "openvr.tool.steamvr_room_setup", Key = "resolutionScale", Value = 20 });

  public static bool On {
    get { return Pc.Get(Pc.Ini, "lightSteamVR", "0") != "0"; }
  }

  public static void Set(bool on) { // throws what the user should read
    if (on)
      Environment.Take();
    else
      Environment.Back();
    Pc.Set(Pc.Ini, "lightSteamVR", on ? "1" : "0");
  }
}
