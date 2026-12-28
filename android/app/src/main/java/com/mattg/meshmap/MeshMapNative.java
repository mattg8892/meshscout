package com.mattg.meshmap;

import android.content.Context;
import android.content.Intent;
import android.net.Uri;
import android.content.BroadcastReceiver;
import android.content.IntentFilter;
import android.os.Handler;
import android.os.Looper;
import android.os.PowerManager;
import android.provider.Settings;
import android.util.Base64;
import com.getcapacitor.JSObject;
import com.getcapacitor.Plugin;
import com.getcapacitor.PluginCall;
import com.getcapacitor.PluginMethod;
import com.getcapacitor.annotation.CapacitorPlugin;
import java.util.concurrent.TimeUnit;
import okhttp3.OkHttpClient;
import okhttp3.Request;
import okhttp3.Response;
import okhttp3.WebSocket;
import okhttp3.WebSocketListener;

/** Small native helpers MeshMap needs to keep mapping in the background. */
@CapacitorPlugin(name = "MeshMapNative")
public class MeshMapNative extends Plugin {

    private PowerManager.WakeLock wakeLock;

    // ---- heartbeat while mapping ----
    // A native 2-second tick that wakes the page's ping loop. Android keeps
    // delivering it with the screen off (we hold a partial wake lock), even
    // when Chromium throttles the page's own timers.
    private final Handler handler = new Handler(Looper.getMainLooper());
    private boolean ticking = false;
    private final Runnable tick = new Runnable() {
        @Override public void run() {
            if (!ticking) return;
            notifyListeners("tick", new JSObject());
            handler.postDelayed(this, 2000);
        }
    };
    private BroadcastReceiver screenRx;

    private void startTicking() {
        if (!ticking) { ticking = true; handler.postDelayed(tick, 2000); }
        if (screenRx == null) {
            screenRx = new BroadcastReceiver() {
                @Override public void onReceive(Context c, Intent i) {
                    boolean on = Intent.ACTION_SCREEN_ON.equals(i.getAction());
                    if (!on) AwakeWebView.reassert();
                    JSObject d = new JSObject(); d.put("on", on);
                    notifyListeners("screen", d);
                }
            };
            IntentFilter f = new IntentFilter(Intent.ACTION_SCREEN_OFF);
            f.addAction(Intent.ACTION_SCREEN_ON);
            getContext().registerReceiver(screenRx, f);
        }
    }

    private void stopTicking() {
        ticking = false;
        handler.removeCallbacks(tick);
        if (screenRx != null) { try { getContext().unregisterReceiver(screenRx); } catch (Exception e) { } screenRx = null; }
    }

    // ---- live feed WebSockets (CoreScope, one per region) ----
    // Opened natively so no browser Origin header is sent; CoreScope only
    // accepts browser connections from its own site.
    private OkHttpClient http;
    private final java.util.Map<String, WebSocket> sockets = new java.util.concurrent.ConcurrentHashMap<>();
    private final java.util.Map<String, Integer> gens = new java.util.concurrent.ConcurrentHashMap<>();

    @PluginMethod
    public void wsOpen(PluginCall call) {
        String url = call.getString("url");
        String id = call.getString("id", "default");
        if (url == null) { call.reject("no url"); return; }
        closeOne(id);
        if (http == null) http = new OkHttpClient.Builder().pingInterval(25, TimeUnit.SECONDS).readTimeout(0, TimeUnit.MILLISECONDS).build();
        final int gen = gens.getOrDefault(id, 0) + 1;
        gens.put(id, gen);
        Request req = new Request.Builder().url(url).header("User-Agent", "MeshMap/Android").build();
        sockets.put(id, http.newWebSocket(req, new WebSocketListener() {
            boolean current() { return gens.getOrDefault(id, 0) == gen; }
            @Override public void onOpen(WebSocket w, Response r) { if (current()) state(id, "open", null); }
            @Override public void onMessage(WebSocket w, String text) {
                if (!current()) return;
                JSObject d = new JSObject(); d.put("id", id); d.put("data", text);
                notifyListeners("wsMessage", d);
            }
            @Override public void onClosed(WebSocket w, int code, String reason) { if (current()) state(id, "closed", reason); }
            @Override public void onFailure(WebSocket w, Throwable t, Response r) {
                if (current()) state(id, "error", t.getMessage() + (r != null ? " (HTTP " + r.code() + ")" : ""));
            }
        }));
        call.resolve();
    }

    /** Close one region's socket, or all of them when no id is given. */
    @PluginMethod
    public void wsClose(PluginCall call) {
        String id = call.getString("id");
        if (id == null) for (String k : new java.util.ArrayList<>(sockets.keySet())) closeOne(k);
        else closeOne(id);
        call.resolve();
    }

    private void closeOne(String id) {
        gens.put(id, gens.getOrDefault(id, 0) + 1);
        WebSocket w = sockets.remove(id);
        if (w != null) { try { w.close(1000, "bye"); } catch (Exception e) { } }
    }

    private void state(String id, String s, String msg) {
        JSObject d = new JSObject(); d.put("id", id); d.put("state", s); if (msg != null) d.put("message", msg);
        notifyListeners("wsState", d);
    }

    // ---- TCP link to a WiFi companion radio (MeshCore companion_radio_wifi, port 5000) ----
    private java.net.Socket tcp;
    private volatile int tcpGen = 0;
    private final java.util.concurrent.ExecutorService tcpIo = java.util.concurrent.Executors.newSingleThreadExecutor();

    @PluginMethod
    public void tcpOpen(PluginCall call) {
        final String host = call.getString("host");
        final int port = call.getInt("port", 5000);
        if (host == null || host.isEmpty()) { call.reject("no host"); return; }
        new Thread(() -> {
            closeTcp();
            final int gen = ++tcpGen;
            try {
                java.net.Socket s = new java.net.Socket();
                s.connect(new java.net.InetSocketAddress(host, port), 10000);
                s.setTcpNoDelay(true); s.setKeepAlive(true);
                tcp = s;
                call.resolve();
                java.io.InputStream in = s.getInputStream();
                byte[] buf = new byte[4096];
                int n;
                while ((n = in.read(buf)) > 0) {
                    if (gen != tcpGen) return;
                    JSObject d = new JSObject(); d.put("data", Base64.encodeToString(buf, 0, n, Base64.NO_WRAP));
                    notifyListeners("tcpData", d);
                }
            } catch (Exception e) {
                if (tcp == null) { call.reject(e.getMessage() != null ? e.getMessage() : "Could not connect"); return; }
            }
            if (gen == tcpGen) { tcp = null; notifyListeners("tcpClosed", new JSObject()); }
        }).start();
    }

    @PluginMethod
    public void tcpWrite(PluginCall call) {
        final byte[] bytes = Base64.decode(call.getString("data", ""), Base64.DEFAULT);
        tcpIo.execute(() -> {
            try { java.net.Socket s = tcp; if (s == null) throw new Exception("not connected"); s.getOutputStream().write(bytes); s.getOutputStream().flush(); call.resolve(); }
            catch (Exception e) { call.reject(e.getMessage() != null ? e.getMessage() : "write failed"); }
        });
    }

    @PluginMethod
    public void tcpClose(PluginCall call) { tcpGen++; closeTcp(); call.resolve(); }

    private void closeTcp() {
        java.net.Socket s = tcp; tcp = null;
        if (s != null) { try { s.close(); } catch (Exception e) { } }
    }

    @Override
    protected void handleOnPause() {
        JSObject d = new JSObject(); d.put("active", false);
        notifyListeners("appState", d);
    }

    @Override
    protected void handleOnResume() {
        JSObject d = new JSObject(); d.put("active", true);
        notifyListeners("appState", d);
    }

    /** While on: hold a partial wake lock (CPU stays up with the screen off) and keep the web view running. */
    @PluginMethod
    public void keepAlive(PluginCall call) {
        boolean on = Boolean.TRUE.equals(call.getBoolean("on", false));
        AwakeWebView.setKeepAlive(on);
        PowerManager pm = (PowerManager) getContext().getSystemService(Context.POWER_SERVICE);
        if (on) {
            if (wakeLock == null) {
                wakeLock = pm.newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "MeshMap::mapping");
                wakeLock.setReferenceCounted(false);
            }
            // safety cap: 10 hours; the app re-arms it each time mapping starts
            wakeLock.acquire(10 * 60 * 60 * 1000L);
            startTicking();
        } else {
            stopTicking();
        }
        if (!on && wakeLock != null && wakeLock.isHeld()) {
            wakeLock.release();
        }
        call.resolve();
    }

    @PluginMethod
    public void batteryStatus(PluginCall call) {
        PowerManager pm = (PowerManager) getContext().getSystemService(Context.POWER_SERVICE);
        JSObject r = new JSObject();
        r.put("unrestricted", pm.isIgnoringBatteryOptimizations(getContext().getPackageName()));
        call.resolve(r);
    }

    /** Pushes the latest snapshot to every home-screen widget. */
    @PluginMethod
    public void updateWidgets(PluginCall call) {
        String json = call.getString("data");
        String png = call.getString("mapPng");
        byte[] bytes = null;
        if (png != null && !png.isEmpty()) {
            try { bytes = Base64.decode(png.substring(png.indexOf(',') + 1), Base64.DEFAULT); } catch (Exception ignored) { }
        }
        MeshWidgets.save(getContext(), json, bytes);
        MeshWidgets.updateAll(getContext());
        call.resolve();
    }

    /** How many of each widget are on the home screen. */
    @PluginMethod
    public void widgetCounts(PluginCall call) {
        JSObject r = new JSObject();
        r.put("live", MeshWidgets.count(getContext(), LiveWidget.class));
        r.put("status", MeshWidgets.count(getContext(), StatusWidget.class));
        r.put("messages", MeshWidgets.count(getContext(), MessagesWidget.class));
        r.put("mapping", MeshWidgets.count(getContext(), MappingWidget.class));
        call.resolve(r);
    }

    /** Shows Android's "let this app run in the background?" prompt. */
    @PluginMethod
    public void requestUnrestricted(PluginCall call) {
        try {
            Intent i = new Intent(Settings.ACTION_REQUEST_IGNORE_BATTERY_OPTIMIZATIONS);
            i.setData(Uri.parse("package:" + getContext().getPackageName()));
            i.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
            getContext().startActivity(i);
        } catch (Exception e) {
            Intent i = new Intent(Settings.ACTION_IGNORE_BATTERY_OPTIMIZATION_SETTINGS);
            i.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
            getContext().startActivity(i);
        }
        call.resolve();
    }
}
