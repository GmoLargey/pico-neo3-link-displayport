package io.github.gmolargey.n3ldp;
import android.app.*;
import android.content.Intent;
import android.net.wifi.WifiManager;
import android.os.*;

// Reads touch sensors and Motion Trackers and sends them to the PC. A foreground service, as music players use, so it
// goes on in DisplayPort mode.
public class Link extends Service {
  static { System.loadLibrary("n3ldp"); }
  static native void run();
  static native void end();
  static native void trackers(int what);
  static native int version(int want);
  static native String problem();
  static native int[] state();
  static native boolean dp();
  static native void window(boolean open);
  static final int OFF = 0, BODY = 1, OBJECTS = 2; // what the Motion Trackers are for
  static volatile boolean running, open;
  final Handler h = new Handler(Looper.getMainLooper());
  boolean held;
  PowerManager.WakeLock cpu;
  WifiManager.WifiLock wifi;
  WifiManager.MulticastLock multi;
  Thread t;

  @Override
  public IBinder onBind(Intent i) {
    return null;
  }

  @Override
  public int onStartCommand(Intent i, int f, int id) {
    trackers(Main.what(this));
    if (t != null) return START_STICKY;
    getSystemService(NotificationManager.class)
        .createNotificationChannel(new NotificationChannel("n", "Running", NotificationManager.IMPORTANCE_LOW));
    PendingIntent p = PendingIntent.getActivity(this, 0, new Intent(this, Main.class), 0);
    startForeground(1, new Notification.Builder(this, "n")
                           .setContentTitle("Neo 3 Link touch and trackers is running")
                           .setSmallIcon(R.drawable.icon)
                           .setContentIntent(p)
                           .build());
    cpu = getSystemService(PowerManager.class).newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "n3ldp:link");
    cpu.setReferenceCounted(false);
    WifiManager w = getApplicationContext().getSystemService(WifiManager.class);
    wifi = w.createWifiLock(WifiManager.WIFI_MODE_FULL_HIGH_PERF, "n3ldp");
    wifi.setReferenceCounted(false); // no Wi-Fi power saving: it delays packets by up to 0.1 s
    multi = w.createMulticastLock("n3ldp");
    multi.setReferenceCounted(false); // lets the PC's search reach us
    h.post(hold);
    running = true;
    t = new Thread(() -> {
      android.os.Process.setThreadPriority(android.os.Process.THREAD_PRIORITY_URGENT_DISPLAY);
      run();
    });
    t.start();
    return START_STICKY;
  }

  // Keeps the headset and its Wi-Fi awake only while it matters, so running all the time does not cost battery in
  // standby.
  final Runnable hold = new Runnable() {
    public void run() {
      boolean want = open || dp();
      if (want != held) {
        held = want;
        if (want) {
          cpu.acquire();
          wifi.acquire();
          multi.acquire();
        } else
          free();
      }
      h.postDelayed(this, 1000);
    }
  };

  void free() {
    if (cpu != null) cpu.release();
    if (wifi != null) wifi.release();
    if (multi != null) multi.release();
  }

  @Override
  public void onDestroy() {
    h.removeCallbacks(hold);
    end();
    try {
      if (t != null) t.join(2000);
    } catch (InterruptedException e) {}
    running = false;
    if (held) free();
    super.onDestroy();
  }
}
