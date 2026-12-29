package io.github.gmolargey.n3ldp;
import android.app.Activity;
import android.content.*;
import android.content.res.ColorStateList;
import android.graphics.Typeface;
import android.graphics.drawable.*;
import android.net.wifi.WifiManager;
import android.os.*;
import android.view.*;
import android.widget.*;

// Status window. The Neo 3 gives an app a window of only 640 x 360 dp, so everything has to fit into that without
// scrolling.
public class Main extends Activity {
  static final int BACK = 0xFF0F2229, CARD = 0xFF1A333C, LINE = 0xFF2B4852, TEXT = 0xFFEAF2F3, DIM = 0xFF9DB4BA,
                   GOOD = 0xFF35C9A5, WAIT = 0xFFF2B84B, OFF = 0xFF5B737B, DARK = 0xFF06251F;
  static final String[][] SENSOR = {{"Stick", "X", "Y", "Trigger", "Rest"}, {"Stick", "A", "B", "Trigger", "Rest"}};
  static final int[] BIT = {4, 1, 2, 8, 16};
  final Handler h = new Handler(Looper.getMainLooper());
  final View[] dot = new View[4];
  final TextView[] value = new TextView[4], hand = new TextView[2];
  final TextView[][] chip = new TextView[2][5];
  TextView pill, power, tip, start;
  final TextView[] use = new TextView[3];
  int job;
  TextView old;
  View[] normal;
  View ask;
  boolean dk, helper; // dk: PICO's service works with the old trackers

  int dp(float v) { return Math.round(v * getResources().getDisplayMetrics().density); }

  static GradientDrawable shape(int color, float r) {
    GradientDrawable d = new GradientDrawable();
    d.setColor(color);
    d.setCornerRadius(r);
    return d;
  }

  TextView text(String s, float size, int color) {
    TextView t = new TextView(this);
    t.setText(s);
    t.setTextSize(size);
    t.setTextColor(color);
    return t;
  }

  LinearLayout box(int way) {
    LinearLayout l = new LinearLayout(this);
    l.setOrientation(way);
    if (way == LinearLayout.HORIZONTAL) l.setGravity(Gravity.CENTER_VERTICAL);
    return l;
  }

  LinearLayout.LayoutParams size(int w, int ht, float weight, int left, int top) {
    LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(w < 0 ? w : dp(w), ht < 0 ? ht : dp(ht), weight);
    p.setMargins(dp(left), dp(top), 0, 0);
    return p;
  }

  static final int FILL = -1, WRAP = -2;

  TextView button(String s, float size, int color, int back, Runnable r) {
    TextView b = text(s, size, color);
    b.setTypeface(Typeface.DEFAULT_BOLD);
    b.setGravity(Gravity.CENTER);
    b.setPadding(dp(14), 0, dp(14), 0);
    b.setClickable(true);
    b.setFocusable(true);
    b.setBackground(new RippleDrawable(ColorStateList.valueOf(0x40FFFFFF), shape(back, dp(8)), null));
    b.setOnClickListener(v -> r.run());
    return b;
  }

  LinearLayout card(String title) {
    LinearLayout l = box(LinearLayout.VERTICAL);
    l.setBackground(shape(CARD, dp(10)));
    l.setPadding(dp(14), dp(9), dp(14), dp(9));
    TextView t = text(title, 12, DIM);
    l.addView(t);
    return l;
  }

  @Override
  protected void onCreate(Bundle b) {
    super.onCreate(b);
    setContentView(build());
    start();
  }

  View build() {
    LinearLayout all = box(LinearLayout.VERTICAL);
    all.setPadding(dp(16), dp(10), dp(16), dp(12));

    LinearLayout top = box(LinearLayout.HORIZONTAL);
    TextView name = text("Neo 3 Link", 19, TEXT);
    name.setTypeface(Typeface.DEFAULT_BOLD);
    top.addView(name);
    top.addView(text("touch and trackers", 13, DIM), size(WRAP, WRAP, 0, 10, 2));
    top.addView(new View(this), size(0, 1, 1, 0, 0));
    pill = text("", 13, GOOD);
    top.addView(pill);
    power = button("Stop", 13, TEXT, LINE, () -> {
      if (Link.running)
        stopService(new Intent(this, Link.class));
      else
        start();
    });
    top.addView(power, size(WRAP, 30, 0, 12, 0));
    all.addView(top, size(FILL, 32, 0, 0, 0));

    LinearLayout mid = box(LinearLayout.HORIZONTAL);
    LinearLayout a = card("Connections"), c = card("Controllers: touch them to check");
    String[] what = {"DisplayPort cable", "Wi-Fi", "SteamVR on the PC", "Motion trackers"};
    for (int i = 0; i < 4; i++) {
      LinearLayout r = box(LinearLayout.HORIZONTAL);
      dot[i] = new View(this);
      r.addView(dot[i], size(9, 9, 0, 0, 0));
      r.addView(text(what[i], 14, TEXT), size(WRAP, WRAP, 0, 9, 0));
      value[i] = text("", 13, DIM);
      value[i].setGravity(Gravity.END);
      value[i].setMaxLines(1);
      r.addView(value[i], size(0, WRAP, 1, 8, 0));
      a.addView(r, size(FILL, 0, 1, 0, 0));
    }
    for (int k = 0; k < 2; k++) {
      hand[k] = text("", 14, TEXT);
      c.addView(hand[k], size(FILL, WRAP, 0, 0, k == 0 ? 4 : 7));
      LinearLayout r = box(LinearLayout.HORIZONTAL);
      for (int i = 0; i < 5; i++) {
        TextView t = chip[k][i] = text(SENSOR[k][i], 12, DIM);
        t.setGravity(Gravity.CENTER);
        t.setMaxLines(1);
        r.addView(t, size(0, 24, i == 1 || i == 2 ? 0.6f : 1.1f, i == 0 ? 0 : 5, 0));
      }
      c.addView(r, size(FILL, WRAP, 0, 0, 3));
    }
    LinearLayout t = box(LinearLayout.HORIZONTAL);
    job = what(this);
    String[] uses = {"Off", "Body", "Objects"}; // what the Motion Trackers are for: PICO's system does one or the other
    for (int i : new int[] {1, 2, 0}) {
      final int n = i;
      use[i] = button(uses[i], 13, TEXT, LINE, () -> choose(n));
      use[i].setPadding(dp(9), 0, dp(9), 0);
      t.addView(use[i], size(WRAP, 30, 0, i == 1 ? 0 : 5, 0));
    }
    t.addView(new View(this), size(0, 1, 1, 0, 0));
    t.addView(button("Set up", 13, TEXT, LINE, () -> {
                Intent i = getPackageManager().getLaunchIntentForPackage("com.pvr.swift");
                if (i != null)
                  startActivity(i);
                else
                  toast("PICO's Motion Tracker app is not on this headset");
              }), size(WRAP, 30, 0, 0, 0));
    c.addView(new View(this), size(1, 0, 1, 0, 0));
    LinearLayout u = box(LinearLayout.HORIZONTAL);
    u.addView(text("Use the motion trackers for", 12, DIM));
    u.addView(new View(this), size(0, 24, 1, 0, 0));
    old = button("Old DK trackers", 12, TEXT, LINE, () -> {
      if (dk)
        change(2, true);
      else
        ask(true);
    });
    old.setPadding(dp(9), 0, dp(9), 0);
    u.addView(old, size(WRAP, 24, 0, 0, 0));
    c.addView(u, size(FILL, WRAP, 0, 0, 0));
    c.addView(t, size(FILL, WRAP, 0, 0, 4));
    paint();
    mid.addView(a, size(0, FILL, 1, 0, 0));
    mid.addView(c, size(0, FILL, 1, 10, 0));
    all.addView(mid, size(FILL, 0, 1, 0, 8));

    tip = text("", 13, DIM);
    tip.setGravity(Gravity.CENTER_VERTICAL);
    tip.setPadding(dp(12), 0, dp(12), 0);
    all.addView(tip, size(FILL, 42, 0, 0, 8));
    // with the cable plugged in PICO Link then asks, or starts at once if its Auto-Start is on
    start = button("Start DisplayPort mode", 16, DARK, GOOD, () -> {
      Intent i = new Intent("com.picovr.picolinkassistant.DPOPEN")
                     .setComponent(new ComponentName("com.picovr.picolinkassistant",
                                                     "com.picovr.streamingapplication.ui.MainActivity"))
                     .putExtra("AUTO_START", 1)
                     .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
      try {
        startActivity(i);
      } catch (Exception e) {
        toast("PICO Link did not open. Start it from the app library.");
      }
    });
    all.addView(start, size(FILL, 42, 0, 0, 8));

    try {
      getPackageManager().getPackageInfo("com.pvr.btperipheral", 0);
      helper = true;
    } catch (Exception e) {
      helper = false;
    }
    LinearLayout q = card("Old PICO Motion Tracker DK, for body tracking only");
    q.addView(
        text(
            "Untested. DK trackers need PICO's Bluetooth service com.pvr.btperipheral, which is not present on the latest firmware (5.13.7).",
            14, TEXT),
        size(FILL, WRAP, 0, 0, 8));
    q.addView(text(helper ? "This headset has the service."
                          : "This headset does not have the service: PICO's app will keep searching and find nothing.",
                   14, helper ? GOOD : WAIT),
              size(FILL, WRAP, 0, 0, 10));
    q.addView(text("Your new trackers have to be unpaired first, and paired again when you go back.", 14, TEXT),
              size(FILL, WRAP, 0, 0, 10));
    q.addView(new View(this), size(1, 0, 1, 0, 0));
    LinearLayout z = box(LinearLayout.HORIZONTAL);
    z.addView(button("Cancel", 14, DARK, GOOD, () -> ask(false)), size(0, 38, 1, 0, 0));
    z.addView(button("Use DK trackers", 14, TEXT, LINE, () -> {
                ask(false);
                change(1, true);
              }), size(0, 38, 1, 10, 0));
    q.addView(z, size(FILL, WRAP, 0, 0, 0));
    ask = q;
    all.addView(q, size(FILL, 0, 1, 0, 8));
    normal = new View[] {mid, tip, start};
    ask(false);

    ScrollView s = new ScrollView(this);
    s.setBackgroundColor(BACK);
    s.setFillViewport(true);
    s.addView(all);
    return s; // scrolls only if a system version gives less room
  }

  // up to beta 6 only a switch for the body
  static int what(Context c) {
    SharedPreferences p = c.getSharedPreferences("n", 0);
    return p.getInt("trackers", p.getBoolean("body", true) ? Link.BODY : Link.OFF);
  }

  void ask(boolean on) {
    for (View v : normal) v.setVisibility(on ? View.GONE : View.VISIBLE);
    ask.setVisibility(on ? View.VISIBLE : View.GONE);
  }

  @Override
  public void onBackPressed() {
    if (ask.getVisibility() == View.VISIBLE)
      ask(false);
    else
      super.onBackPressed();
  }

  boolean change(int want, boolean show) { // 1 old DK trackers, 2 new ones
    int r = Link.running ? Link.version(want) : 0;
    if (r == 1) {
      dk = want == 1;
      paint();
    }
    toast(r == 1   ? want == 1 ? "Pair and calibrate your DK trackers in PICO's app."
                               : "Back to the new trackers. Pair them again in PICO's app."
          : r == 0 ? "Press Start first."
          : r == 2 ? "Unpair your new trackers in PICO's app first."
          : r == 3 ? want == 1 ? "PICO's service refused the DK trackers."
                               : "PICO's service refused. Switch the DK trackers off and try again."
                   : "This system version has no choice of trackers.");
    if (show && (r == 1 || r == 2)) pico(0);
    return r == 1;
  }

  void pico(int mode) { // opens PICO's tracker app: 2 asks for its body mode, 3 for its object mode, 0 for nothing
    Intent i = new Intent()
                   .setComponent(new ComponentName("com.pvr.swift", "com.pvr.swift.MainActivity"))
                   .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
    if (mode != 0) i.putExtra("enter_mode", mode).putExtra("enter_app_name", "Neo 3 Link");
    try {
      startActivity(i);
    } catch (Exception e) {
      toast("PICO's Motion Tracker app is not on this headset");
    }
  }

  void paint() {
    old.setVisibility(job == Link.BODY ? View.VISIBLE : View.INVISIBLE);
    old.setTextColor(dk ? DARK : TEXT);
    old.setBackground(new RippleDrawable(ColorStateList.valueOf(0x40FFFFFF), shape(dk ? GOOD : LINE, dp(8)), null));
    for (int i = 0; i < 3; i++) {
      boolean me = i == job;
      use[i].setTextColor(me ? DARK : TEXT);
      use[i].setBackground(
          new RippleDrawable(ColorStateList.valueOf(0x40FFFFFF), shape(me ? GOOD : LINE, dp(8)), null));
    }
  }

  // PICO's own tracker app asks before it changes the mode, and shows nothing if it is in that mode already
  void choose(int n) {
    if (n == Link.OBJECTS && dk && !change(2, false)) return; // the old ones cannot do that
    int was = job;
    job = n;
    getSharedPreferences("n", 0).edit().putInt("trackers", n).apply();
    paint();
    if (Link.running) start();
    if (n == Link.OFF || n == Link.BODY && was != Link.OBJECTS) return;
    pico(n == Link.OBJECTS ? 3 : 2);
  }

  void toast(String s) { Toast.makeText(this, s, Toast.LENGTH_LONG).show(); }

  void start() { startForegroundService(new Intent(this, Link.class)); }

  @Override
  protected void onResume() {
    super.onResume();
    Link.open = true;
    Link.window(true);
    h.post(show);
  }

  @Override
  protected void onPause() {
    super.onPause();
    Link.open = false;
    Link.window(false);
    h.removeCallbacks(show);
  }

  void row(int i, int color, String s) {
    dot[i].setBackground(shape(color, dp(5)));
    value[i].setText(s);
  }

  final Runnable show = new Runnable() {
    public void run() {
      boolean on = Link.running;
      draw(on, on ? Link.state() : new int[17], on ? Link.problem() : "",
           getApplicationContext().getSystemService(WifiManager.class).getConnectionInfo().getIpAddress());
      h.postDelayed(this, 150);
    }
  };

  void draw(boolean on, int[] v, String problem, int ip) { // v: see state() in link.c
    pill.setText(!on ? "Stopped" : problem.isEmpty() ? "Running" : "Problem");
    pill.setTextColor(!on ? DIM : problem.isEmpty() ? GOOD : WAIT);
    power.setText(on ? "Stop" : "Start");
    row(0, v[0] == 1 ? GOOD : OFF, !on ? "" : v[0] == 1 ? "plugged in" : "not plugged in");
    row(1, ip != 0 ? GOOD : WAIT, ip != 0 ? address(ip) : "not connected");
    row(2, v[2] == 1 ? GOOD : OFF, !on ? "" : v[2] == 1 ? address(v[3]) : "not running yet");
    if (on && dk != (v[16] == 1)) {
      dk = !dk;
      paint();
    }
    if (dk && job == Link.BODY)
      row(3, v[11] == 1 ? GOOD : WAIT,
          !on          ? ""
          : v[12] == 1 ? "DK, tracking"
          : v[11] == 1 ? "DK, calibrated"
          : helper     ? "DK, not calibrated"
                       : "DK, service missing");
    else if (job != Link.BODY)
      row(3,
          v[10] == 0 || job == Link.OFF ? OFF
          : v[15] > 0                   ? GOOD
                                        : WAIT,
          !on          ? ""
          : v[10] == 0 ? "none"
                       : v[10] + (job == Link.OFF ? ", not used"
                                  : v[15] > 0     ? v[15] < v[10] ? ", " + v[15] + " tracking" : ", tracking"
                                                  : ", no position"));
    else
      row(3,
          v[10] == 0   ? OFF
          : v[11] == 1 ? GOOD
                       : WAIT,
          !on          ? ""
          : v[10] == 0 ? "none"
                       : v[10] + (v[11] == 1 ? v[12] == 1 ? ", tracking" : ", calibrated" : ", not calibrated"));
    for (int k = 0; k < 2; k++) {
      boolean there = v[4 + 3 * k] == 1;
      int bits = v[5 + 3 * k];
      hand[k].setText((k == 0 ? "Left" : "Right") + (!on ? "" : there ? "" : ": switched off"));
      hand[k].setTextColor(there ? TEXT : DIM);
      for (int i = 0; i < 5; i++) {
        boolean t = there && (bits & BIT[i]) != 0;
        chip[k][i].setBackground(shape(t ? GOOD : LINE, dp(6)));
        chip[k][i].setTextColor(t ? DARK : there ? TEXT : OFF);
      }
    }
    boolean auto = v[1] == 1, lost = on && job == Link.OBJECTS && v[10] > 0 && v[15] == 0;
    String s =
        !problem.isEmpty() ? problem
        : ip == 0          ? "Connect the headset to the same network as your PC. Touch and trackers travel over Wi-Fi."
        : auto
            ? "PICO Link goes black by itself when you plug in the cable. To stop that, open PICO Link, choose the gear and turn off \"Auto-Start PICO Link\"."
        : lost
            ? "Look at the trackers. Still no position? Choose \"Objects\" again and agree to Object Tracking in PICO's app."
            : "To leave DisplayPort mode, press the top button on the right side of the headset. You can close this window, it keeps running.";
    boolean loud = !problem.isEmpty() || ip == 0 || auto || lost;
    tip.setText(s);
    tip.setTextColor(loud ? WAIT : DIM);
    tip.setBackground(shape(loud ? 0xFF33301F : BACK, dp(8)));
  }

  static String address(int a) {
    return (a & 255) + "." + (a >> 8 & 255) + "." + (a >> 16 & 255) + "." + (a >> 24 & 255);
  }
}
