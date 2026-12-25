// Is there a newer release on GitHub? Only asks for the list of releases; downloading and installing stay with the user.
using System; using System.Collections.Generic; using System.Diagnostics; using System.IO; using System.Net; using System.Text.RegularExpressions; using System.Threading;

static class Update {
  static readonly string List = Pc.Env("N3LDP_UPDATES", "https://api.github.com/repos/GmoLargey/pico-neo3-link-displayport/releases?per_page=30"); // the variable is for the tests
  static readonly Regex Form = new Regex(@"^v?(\d{1,4})\.(\d{1,4})\.(\d{1,4})(?:-beta\.(\d{1,4}))?$"); // the Linux previews have other names and are left out
  static long Rank(string v) { var m = Form.Match(v ?? ""); if (!m.Success) return -1; long r = 0; for (int i = 1; i < 5; i++) r = r * 10000 + (m.Groups[i].Success ? int.Parse(m.Groups[i].Value) : 9999); return r; } // the finished version comes after all of its betas
  public static bool Newer(string a, string than) { return Rank(a) > Rank(than); }
  public static string Newest(string json) { // the tag of the newest release, "" without any
    string best = ""; var all = new System.Web.Script.Serialization.JavaScriptSerializer { MaxJsonLength = 20000000 }.DeserializeObject(json) as object[]; if (all == null) throw new FormatException("not a list of releases");
    foreach (var o in all) { var d = o as Dictionary<string, object>; object t, draft; if (d == null || !d.TryGetValue("tag_name", out t) || d.TryGetValue("draft", out draft) && draft is bool && (bool)draft) continue; string s = t as string; if (Rank(s) >= 0 && (best == "" || Newer(s, best))) best = s; }
    return best;
  }
  public static string Say(string tag) { var m = Form.Match(tag); return m.Groups[4].Success ? "Beta " + int.Parse(m.Groups[4].Value) : "Version " + m.Groups[1].Value + "." + m.Groups[2].Value + "." + m.Groups[3].Value; }
  public static bool Auto { get { return Pc.Get(Pc.Own, "updates", "1") != "0"; } set { Keep("updates", value ? "1" : "0"); } }
  static volatile string heard; // kept here too: before the installation there is no file to keep it in
  public static string Known { get { string t = heard ?? Pc.Get(Pc.Own, "newest", ""); return Newer(t, Pc.Version) ? t : ""; } } // a newer one found earlier
  public static bool Due(double hours) { long t; return !long.TryParse(Pc.Get(Pc.Own, "updatesAsked", ""), out t) || Math.Abs((DateTime.UtcNow - new DateTime(1970, 1, 1)).TotalSeconds - t) > hours * 3600; }
  static void Keep(string key, string v) { try { if (Directory.Exists(Pc.Target)) Pc.Set(Pc.Own, key, v); } catch (IOException) { } catch (UnauthorizedAccessException) { } }
  public static void Told(string tag) { Keep("updateTold", tag); } public static bool WasTold(string tag) { return Pc.Get(Pc.Own, "updateTold", "") == tag; }
  public static void Page() { string t = Known; Process.Start(Pc.Guide + (t == "" ? "/releases" : "/releases/tag/" + t)); } // the address is put together here, never taken from the answer
  public static void Ask(Action<bool> done) { // on a thread of its own; true: there was an answer, see Known
    var th = new Thread(() => { bool ok = false; try {
      ServicePointManager.SecurityProtocol |= (SecurityProtocolType)3072; /* TLS 1.2 */ var r = WebRequest.Create(List); r.Timeout = 10000; var h = r as HttpWebRequest; if (h != null) { h.UserAgent = "Neo3Link"; h.Accept = "application/vnd.github+json"; h.ReadWriteTimeout = 10000; }
      using (var a = r.GetResponse()) using (var s = new StreamReader(a.GetResponseStream())) { string t = Newest(s.ReadToEnd()); heard = t; Keep("newest", t); Keep("updatesAsked", ((long)(DateTime.UtcNow - new DateTime(1970, 1, 1)).TotalSeconds).ToString()); ok = true; Tray.Log("updates: newest is " + (t == "" ? "unknown" : t)); }
    } catch (Exception e) { Tray.Log("updates: no answer, " + e.Message); } try { done(ok); } catch (Exception) { /* the window has closed */ } }); th.IsBackground = true; th.Start();
  }
}
