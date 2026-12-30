// The Camera page: which USB camera SteamVR's camera view shows. The driver reads it (src/driver/webcam.h); here are
// the list and SteamVR's own switches for the view, which come back as they were when it is switched off.
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;

static class Webcams {
  [DllImport("mfplat.dll")]
  static extern int MFStartup(int version, int flags);
  [DllImport("mfplat.dll")]
  static extern int MFShutdown();
  [DllImport("mfplat.dll")]
  static extern int MFCreateAttributes(out IntPtr a, int size);
  [DllImport("mf.dll")]
  static extern int MFEnumDeviceSources(IntPtr a, out IntPtr list, out int count);
  // two methods of IMFAttributes
  [UnmanagedFunctionPointer(CallingConvention.StdCall)]
  delegate int GetText(IntPtr me, ref Guid key, out IntPtr text, out int length);
  [UnmanagedFunctionPointer(CallingConvention.StdCall)]
  delegate int SetGuid(IntPtr me, ref Guid key, ref Guid value);

  static T Method<T>(IntPtr o, int n)
      where T : class {
    var table = Marshal.ReadIntPtr(o);
    return Marshal.GetDelegateForFunctionPointer(Marshal.ReadIntPtr(table, n * IntPtr.Size), typeof(T)) as T;
  }

  public static List<string> Test { // for the tests: names split by |
    get {
      var t = Environment.GetEnvironmentVariable("N3LDP_CAMERAS");
      return t == null ? null : t.Split('|').Where(x => x != "").ToList();
    }
  }

  public static List<string> Names() { // the same names the driver sees. A camera is not switched on by this
    var l = new List<string>();
    if (Test != null) return Test;
    IntPtr a = IntPtr.Zero, all;
    int n;
    bool up = false;
    try {
      if (MFStartup(0x20070, 1) < 0) return l;
      up = true;
      Guid type = new Guid("c60ac5fe-252a-478f-a0ef-bc8fa5f7cad3"),
           video = new Guid("8ac3587a-4ae7-42d8-99e0-0a6013eef90f"),
           name = new Guid("60d0e559-52f8-4fa2-bbce-acdb34a8ec01");
      if (MFCreateAttributes(out a, 1) < 0 || Method<SetGuid>(a, 24)(a, ref type, ref video) < 0 ||
          MFEnumDeviceSources(a, out all, out n) < 0)
        return l;
      for (int i = 0; i < n; i++) {
        IntPtr d = Marshal.ReadIntPtr(all, i * IntPtr.Size), t;
        int length;
        if (Method<GetText>(d, 13)(d, ref name, out t, out length) >= 0) {
          var s = Marshal.PtrToStringUni(t).Trim();
          Marshal.FreeCoTaskMem(t);
          if (s != "" && !l.Contains(s)) l.Add(s);
        }
        Marshal.Release(d);
      }
      Marshal.FreeCoTaskMem(all);
    } catch (DllNotFoundException) { // Windows N without the Media Feature Pack
    } finally {
      if (a != IntPtr.Zero) Marshal.Release(a);
      if (up) MFShutdown();
    }
    return l;
  }
}

static class RoomCamera {
  static readonly Borrowed Switches =
      new Borrowed("camera.before.json",
                   (s, now) => s.Key == "roomViewStyle" && Convert.ToDouble(now) == 3, // the other pass-through
                   new Setting { Section = "camera", Key = "enableCamera", Value = true },
                   new Setting { Section = "camera", Key = "roomView", Value = 1 },
                   // opaque pass-through. SteamVR's default draws only edges, which stay empty with a USB camera
                   new Setting { Section = "camera", Key = "roomViewStyle", Value = 4 });

  public static string Chosen { // the name or a part of it, "" for none
    get { return Pc.Get(Pc.Ini, "usbCamera", ""); }
  }

  public static bool Is(string camera, string chosen) { // as Webcam::find in the driver
    return chosen != "" && camera.IndexOf(chosen, StringComparison.OrdinalIgnoreCase) >= 0;
  }

  public static void Set(string camera) { // throws what the user should read
    if (camera != "")
      Switches.Take();
    else
      Switches.Back();
    Pc.Set(Pc.Ini, "usbCamera", camera);
  }
}
