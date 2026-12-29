// Is there a newer release on GitHub? Looking only asks for the list of releases. Nothing is downloaded or installed
// before the user presses "Update now": Fetch() gets the zip, compares it with GitHub's checksum and unpacks it into a
// folder of its own; the new version then installs itself ("--update", see Main).
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Net;
using System.Text.RegularExpressions;
using System.Threading;

static class Update {
  // the variable is for the tests
  static readonly string List =
      Pc.Env("N3LDP_UPDATES", "https://api.github.com/repos/GmoLargey/pico-neo3-link-displayport/releases?per_page=30");
  // the Linux previews have other names and are left out
  static readonly Regex Form = new Regex(@"^v?(\d{1,4})\.(\d{1,4})\.(\d{1,4})(?:-beta\.(\d{1,4}))?$");

  // the finished version comes after all of its betas
  static long Rank(string v) {
    var m = Form.Match(v ?? "");
    if (!m.Success) return -1;
    long r = 0;
    for (int i = 1; i < 5; i++) r = r * 10000 + (m.Groups[i].Success ? int.Parse(m.Groups[i].Value) : 9999);
    return r;
  }

  public static bool Newer(string a, string than) { return Rank(a) > Rank(than); }

  public static string Newest(string json) { // the tag of the newest release, "" without any
    string best = "";
    var all = new System.Web.Script.Serialization.JavaScriptSerializer { MaxJsonLength = 20000000 }.DeserializeObject(
        json) as object[];
    if (all == null) throw new FormatException("not a list of releases");
    foreach (var o in all) {
      var d = o as Dictionary<string, object>;
      object t, draft;
      if (d == null || !d.TryGetValue("tag_name", out t) ||
          d.TryGetValue("draft", out draft) && draft is bool && (bool)draft)
        continue;
      string s = t as string;
      if (Rank(s) >= 0 && (best == "" || Newer(s, best))) best = s;
    }
    return best;
  }

  public static string Say(string tag) {
    var m = Form.Match(tag);
    return m.Groups[4].Success ? "Beta " + int.Parse(m.Groups[4].Value)
                               : "Version " + m.Groups[1].Value + "." + m.Groups[2].Value + "." + m.Groups[3].Value;
  }

  public static bool Auto {
    get { return Pc.Get(Pc.Own, "updates", "1") != "0"; }
    set { Keep("updates", value ? "1" : "0"); }
  }
  static volatile string heard; // kept here too: before the installation there is no file to keep it in
  // a newer one found earlier
  public static string Known {
    get {
      string t = heard ?? Pc.Get(Pc.Own, "newest", "");
      return Newer(t, Pc.Version) ? t : "";
    }
  }

  public static bool Due(double hours) {
    long t;
    return !long.TryParse(Pc.Get(Pc.Own, "updatesAsked", ""), out t) ||
           Math.Abs((DateTime.UtcNow - new DateTime(1970, 1, 1)).TotalSeconds - t) > hours * 3600;
  }

  static void Keep(string key, string v) {
    try {
      if (Directory.Exists(Pc.Target)) Pc.Set(Pc.Own, key, v);
    } catch (IOException) {
    } catch (UnauthorizedAccessException) {}
  }

  // the address is put together here, never taken from the answer
  public static void Page() {
    string t = Known;
    Process.Start(Pc.Guide + (t == "" ? "/releases" : "/releases/tag/" + t));
  }

  public static void News() { Process.Start(Pc.Guide + "/releases/tag/v" + Pc.Version); }

  static WebRequest Request(string address) {
    ServicePointManager.SecurityProtocol |= (SecurityProtocolType)3072; /* TLS 1.2 */
    var r = WebRequest.Create(address);
    r.Timeout = 10000;
    var h = r as HttpWebRequest;
    if (h != null) {
      h.UserAgent = "Neo3Link";
      h.Accept = "application/vnd.github+json, */*";
      h.ReadWriteTimeout = 20000;
    }
    return r;
  }

  static string Releases() {
    using (var a = Request(List).GetResponse()) {
      using (var s = new StreamReader(a.GetResponseStream())) return s.ReadToEnd();
    }
  }

  // --- the update itself
  static readonly string Downloads = Pc.Env("N3LDP_DOWNLOADS", Pc.Guide + "/releases/download/"),
                         Temp = Path.GetTempPath();
  const string Folder = "n3ldp-update-",
               Self = " Nothing has been changed. Try again later, or press What's new and download it yourself.";

  // size and SHA-256 of one file of a release
  static void Asset(string json, string tag, string name, out long size, out string sum) {
    size = 0;
    sum = "";
    foreach (var o in (object[]) new System.Web.Script.Serialization.JavaScriptSerializer { MaxJsonLength = 20000000 }
                 .DeserializeObject(json)) {
      var d = o as Dictionary<string, object>;
      object v;
      if (d == null || !d.TryGetValue("tag_name", out v) || v as string != tag || !d.TryGetValue("assets", out v) ||
          !(v is object[]))
        continue;
      foreach (var x in (object[])v) {
        var f = x as Dictionary<string, object>;
        object n, z, g;
        if (f == null || !f.TryGetValue("name", out n) || n as string != name || !f.TryGetValue("size", out z) ||
            !f.TryGetValue("digest", out g))
          continue;
        var m = Regex.Match(g as string ?? "", "^sha256:([0-9a-f]{64})$");
        if (m.Success) {
          size = Convert.ToInt64(z);
          sum = m.Groups[1].Value;
        }
      }
    }
    if (sum == "" || size <= 0 || size > 100000000)
      throw new InvalidDataException("This version can't be installed from here." + Self);
  }

  // the new version's program, unpacked and checked. Throws with a text for the user
  public static string Fetch(string tag, Action<string> say) {
    if (Rank(tag) < 0) throw new InvalidDataException("Unknown version.");
    string v = tag.TrimStart('v'), name = "Neo3Link-DisplayPort-" + v,
           dir = Path.Combine(Temp, Folder + Guid.NewGuid().ToString("N"));
    try {
      long size;
      string sum;
      byte[] all;
      try {
        Asset(Releases(), tag, name + ".zip", out size, out sum);
        say("Downloading " + Say(tag) + " from GitHub (" +
            (size / 1048576.0).ToString("0.0", System.Globalization.CultureInfo.InvariantCulture) + " MB)...");
        using (var a = Request(Downloads + tag + "/" + name + ".zip").GetResponse()) {
          using (var s = a.GetResponseStream()) {
            using (var m = new MemoryStream()) {
              var b = new byte[65536];
              int n;
              while ((n = s.Read(b, 0, b.Length)) > 0) {
                m.Write(b, 0, n);
                if (m.Length > size) break;
              }
              all = m.ToArray();
            }
          }
        }
      } catch (WebException e) {
        Starter.Log("update: " + e.Message);
        throw new IOException("The download from GitHub did not work." + Self);
      }
      string got;
      using (var h = System.Security.Cryptography.SHA256.Create()) {
        got = BitConverter.ToString(h.ComputeHash(all)).Replace("-", "").ToLowerInvariant();
      }
      if (all.Length != size || got != sum) {
        Starter.Log("update: " + all.Length + " bytes, " + got + " instead of " + size + ", " + sum);
        throw new InvalidDataException("The download is damaged or incomplete, so it was not used." + Self);
      }
      say("The download is complete and matches GitHub's checksum.");
      Directory.CreateDirectory(dir);
      using (var z = new System.IO.Compression.ZipArchive(new MemoryStream(all)))
          System.IO.Compression.ZipFileExtensions.ExtractToDirectory(z, dir);
      string exe = Path.Combine(dir, name, Pc.WindowFile);
      if (!File.Exists(exe) || !Directory.Exists(Path.Combine(dir, name, "files")))
        throw new InvalidDataException("This version can't be installed from here." + Self);
      return exe;
    } catch (Exception) {
      Drop(dir);
      throw;
    }
  }

  static void Drop(string dir) {
    for (int i = 0; i < 20 && Directory.Exists(dir); i++) try {
        Directory.Delete(dir, true);
      } catch (IOException) {
        Thread.Sleep(250);
      } catch (UnauthorizedAccessException) {
        Thread.Sleep(250);
      }
  }

  // what earlier updates have left behind; only one window is open at a time, so none of them is still in use
  public static void Clean() {
    var th = new Thread(() => {
      try {
        foreach (var d in Directory.GetDirectories(Temp, Folder + "*"))
          if (Pc.Exe.IndexOf("\\" + Path.GetFileName(d) + "\\", StringComparison.OrdinalIgnoreCase) < 0) Drop(d);
      } catch (Exception) {}
    });
    th.IsBackground = true;
    th.Start();
  }

  public static void Ask(Action<bool> done) { // on a thread of its own; true: there was an answer, see Known
    var th = new Thread(() => {
      bool ok = false;
      try {
        {
          string t = Newest(Releases());
          heard = t;
          Keep("newest", t);
          Keep("updatesAsked", ((long)(DateTime.UtcNow - new DateTime(1970, 1, 1)).TotalSeconds).ToString());
          ok = true;
          Starter.Log("updates: newest is " + (t == "" ? "unknown" : t));
        }
      } catch (Exception e) {
        Starter.Log("updates: no answer, " + e.Message);
      }
      try {
        done(ok);
      } catch (Exception) { /* the window has closed */
      }
    });
    th.IsBackground = true;
    th.Start();
  }
}
