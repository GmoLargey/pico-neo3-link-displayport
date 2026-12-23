package io.github.gmolargey.n3ldp;
import android.app.Activity; import android.content.Intent; import android.graphics.Color; import android.net.wifi.WifiManager; import android.os.*; import android.widget.*;
// Status window: what works right now, and what to do about the rest.
public class Main extends Activity {
  final Handler h = new Handler(Looper.getMainLooper()); TextView t; Button power;
  Button button(LinearLayout l, String s, Runnable r) { Button b = new Button(this); b.setText(s); b.setTextSize(18); b.setAllCaps(false); b.setOnClickListener(v -> r.run()); l.addView(b); return b; }
  @Override protected void onCreate(Bundle b) {
    super.onCreate(b); LinearLayout l = new LinearLayout(this); l.setOrientation(LinearLayout.VERTICAL); l.setPadding(48, 36, 48, 36); l.setBackgroundColor(0xFF0F2229);
    t = new TextView(this); t.setTextColor(Color.WHITE); t.setTextSize(19); t.setLineSpacing(8, 1); l.addView(t);
    CheckBox c = new CheckBox(this); c.setText("Use PICO Motion Trackers for body tracking"); c.setTextSize(18); c.setTextColor(Color.WHITE); c.setChecked(getSharedPreferences("n", 0).getBoolean("body", true));
    c.setOnCheckedChangeListener((v, on) -> { getSharedPreferences("n", 0).edit().putBoolean("body", on).apply(); if (Link.running) start(); }); l.addView(c);
    button(l, "Pair or calibrate the trackers (PICO's app)", () -> { Intent i = getPackageManager().getLaunchIntentForPackage("com.pvr.swift"); if (i != null) startActivity(i); else Toast.makeText(this, "PICO's Motion Tracker app is not on this headset", Toast.LENGTH_LONG).show(); });
    power = button(l, "Stop", () -> { if (Link.running) { stopService(new Intent(this, Link.class)); } else start(); });
    ScrollView s = new ScrollView(this); s.setBackgroundColor(0xFF0F2229); s.addView(l); setContentView(s); start();
  }
  void start() { startForegroundService(new Intent(this, Link.class)); }
  @Override protected void onResume() { super.onResume(); h.post(show); }
  @Override protected void onPause() { super.onPause(); h.removeCallbacks(show); }
  final Runnable show = new Runnable() { public void run() {
    int a = getApplicationContext().getSystemService(WifiManager.class).getConnectionInfo().getIpAddress();
    String ip = a == 0 ? "Wi-Fi: NOT connected. Join the same network as your PC." : "Wi-Fi: connected, this headset is " + (a & 255) + "." + (a >> 8 & 255) + "." + (a >> 16 & 255) + "." + (a >> 24 & 255);
    t.setText(Link.running ? "Running. You can leave this window, it goes on in the background.\n\n" + ip + "\n" + Link.status() : "Stopped."); power.setText(Link.running ? "Stop" : "Start"); h.postDelayed(this, 200);
  } };
}
