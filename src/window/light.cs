// "Optimise SteamVR environment": what SteamVR draws around the games, made cheaper. What was set before is kept in
// light.before.json next to the driver's settings and comes back when it is switched off.
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

using Json = System.Collections.Generic.Dictionary<string, object>;

class Setting { // one of SteamVR's own
  public string Section, Key;
  public object Value; // null: not set, so SteamVR's default counts
}

static class Lighter {
  // SteamVR Home off, the picture instead of the aurora, the "Medium" grid ("Sparse" would be 3), Room Setup at 20 %
  static readonly Setting[] Want = {
    new Setting { Section = "steamvr", Key = "enableHomeApp", Value = false },
    new Setting { Section = "steamvr", Key = "environmentMode", Value = 0 },
    new Setting { Section = "collisionBounds", Key = "CollisionBoundsStyle", Value = 1 },
    new Setting { Section = "openvr.tool.steamvr_room_setup", Key = "resolutionScale", Value = 20 },
  };

  static string Before {
    get { return Path.Combine(Pc.Target, "light.before.json"); }
  }

  public static bool On {
    get { return Pc.Get(Pc.Ini, "lightSteamVR", "0") != "0"; }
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

  static bool Fine(Setting s) { // the user's own choice is already as light or lighter
    object n = Now(s);
    if (Same(n, s.Value)) return true;
    if (n == null || n is string) return false;
    return s.Key == "CollisionBoundsStyle" ? Convert.ToDouble(n) >= 3
                                           : s.Key == "resolutionScale" && Convert.ToDouble(n) < 20;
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

  public static void Set(bool on) { // throws what the user should read
    if (Games.Config == null) throw new Exception("SteamVR was not found. Start it once.");
    if (on) {
      var old = Games.Read(Before);
      var l = Want.Where(s => !Fine(s)).ToList();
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
    } else {
      Back();
    }
    Pc.Set(Pc.Ini, "lightSteamVR", on ? "1" : "0");
  }

  static void Back() {
    var old = Games.Read(Before);
    // something else chosen in SteamVR since then: that stays. Now, not Own: SteamVR drops an entry that is the same as
    // its default, as with Home switched off
    Apply(Want.Where(s => old.ContainsKey(s.Section + "/" + s.Key) && Same(Now(s), s.Value))
              .Select(s => new Setting { Section = s.Section, Key = s.Key, Value = old[s.Section + "/" + s.Key] })
              .Where(s => !Same(Own(s), s.Value))
              .ToList());
    File.Delete(Before);
  }
}
