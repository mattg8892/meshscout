package com.mattg.meshmap;

import android.app.PendingIntent;
import android.appwidget.AppWidgetManager;
import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.net.Uri;
import android.view.View;
import android.widget.RemoteViews;
import java.io.File;
import java.io.FileOutputStream;
import org.json.JSONArray;
import org.json.JSONObject;

/**
 * Home-screen widgets. The app pushes a small JSON snapshot (status, messages)
 * and a map image; every widget is redrawn from that snapshot. Widgets don't
 * poll: they refresh whenever MeshMap is running and has something new.
 */
public final class MeshWidgets {

    static final String PREFS = "meshmap_widgets";
    static final String MAP_FILE = "widget_map.png";
    static final int[] MSG_IDS = { R.id.w_m1, R.id.w_m2, R.id.w_m3, R.id.w_m4 };
    static final int[] MSG_IDS5 = { R.id.w_m1, R.id.w_m2, R.id.w_m3, R.id.w_m4, R.id.w_m5 };

    private MeshWidgets() {}

    static void save(Context c, String json, byte[] png) {
        SharedPreferences.Editor e = c.getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit();
        if (json != null) e.putString("data", json);
        e.apply();
        if (png != null) {
            try (FileOutputStream o = new FileOutputStream(new File(c.getFilesDir(), MAP_FILE))) { o.write(png); }
            catch (Exception ignored) { }
        }
    }

    static JSONObject data(Context c) {
        try { return new JSONObject(c.getSharedPreferences(PREFS, Context.MODE_PRIVATE).getString("data", "{}")); }
        catch (Exception e) { return new JSONObject(); }
    }

    static int[] ids(Context c, Class<?> cls) {
        return AppWidgetManager.getInstance(c).getAppWidgetIds(new ComponentName(c, cls));
    }

    static int count(Context c, Class<?> cls) { return ids(c, cls).length; }

    static void updateAll(Context c) {
        AppWidgetManager m = AppWidgetManager.getInstance(c);
        for (int id : ids(c, LiveWidget.class)) m.updateAppWidget(id, live(c));
        for (int id : ids(c, StatusWidget.class)) m.updateAppWidget(id, status(c));
        for (int id : ids(c, MessagesWidget.class)) m.updateAppWidget(id, messages(c));
        for (int id : ids(c, MappingWidget.class)) m.updateAppWidget(id, mapping(c));
    }

    /** Opens MeshMap at a meshmap:// address (the app routes it to a tab or action). */
    static PendingIntent open(Context c, String uri, int req) {
        Intent i = new Intent(Intent.ACTION_VIEW, Uri.parse(uri), c, MainActivity.class);
        i.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_SINGLE_TOP);
        return PendingIntent.getActivity(c, req, i, PendingIntent.FLAG_UPDATE_CURRENT | PendingIntent.FLAG_IMMUTABLE);
    }

    static void messagesInto(RemoteViews v, JSONArray msgs, int[] ids) {
        for (int i = 0; i < ids.length; i++) {
            if (msgs != null && i < msgs.length()) {
                v.setTextViewText(ids[i], msgs.optString(i, ""));
                v.setViewVisibility(ids[i], View.VISIBLE);
            } else if (i == 0) {
                v.setTextViewText(ids[i], "No messages yet");
                v.setViewVisibility(ids[i], View.VISIBLE);
            } else v.setViewVisibility(ids[i], View.GONE);
        }
    }

    static RemoteViews live(Context c) {
        JSONObject d = data(c);
        RemoteViews v = new RemoteViews(c.getPackageName(), R.layout.widget_live);
        v.setTextViewText(R.id.w_title, d.optString("liveTitle", "MeshMap · Live"));
        v.setTextViewText(R.id.w_rate, d.optString("rate", ""));
        v.setTextViewText(R.id.w_asof, d.optString("asof", ""));
        File f = new File(c.getFilesDir(), MAP_FILE);
        Bitmap b = f.exists() ? BitmapFactory.decodeFile(f.getAbsolutePath()) : null;
        if (b != null) { v.setImageViewBitmap(R.id.w_map, b); v.setViewVisibility(R.id.w_empty, View.GONE); }
        else v.setViewVisibility(R.id.w_empty, View.VISIBLE);
        messagesInto(v, d.optJSONArray("messages"), MSG_IDS);
        v.setOnClickPendingIntent(R.id.w_root, open(c, "meshmap://tab/live", 1));
        return v;
    }

    static RemoteViews messages(Context c) {
        JSONObject d = data(c);
        RemoteViews v = new RemoteViews(c.getPackageName(), R.layout.widget_messages);
        messagesInto(v, d.optJSONArray("messages"), MSG_IDS5);
        v.setTextViewText(R.id.w_asof, d.optString("asof", ""));
        v.setOnClickPendingIntent(R.id.w_root, open(c, "meshmap://tab/chat", 2));
        return v;
    }

    static RemoteViews status(Context c) {
        JSONObject d = data(c);
        RemoteViews v = new RemoteViews(c.getPackageName(), R.layout.widget_status);
        v.setTextViewText(R.id.w_title, d.optString("statusTitle", "Radio offline"));
        v.setTextViewText(R.id.w_line1, d.optString("statusBig", "–"));
        v.setTextViewText(R.id.w_line2, d.optString("statusSmall", "Open MeshMap to connect"));
        v.setOnClickPendingIntent(R.id.w_root, open(c, "meshmap://tab/dash", 3));
        return v;
    }

    static RemoteViews mapping(Context c) {
        JSONObject d = data(c);
        boolean on = d.optBoolean("mapping", false);
        RemoteViews v = new RemoteViews(c.getPackageName(), R.layout.widget_mapping);
        v.setTextViewText(R.id.w_line1, d.optString("mapLine", "Idle"));
        v.setTextViewText(R.id.w_btn, on ? "Stop" : "Start");
        v.setInt(R.id.w_btn, "setBackgroundResource", on ? R.drawable.widget_btn_stop : R.drawable.widget_btn);
        v.setTextColor(R.id.w_btn, on ? 0xFFFFFFFF : 0xFF1B1600);
        v.setOnClickPendingIntent(R.id.w_btn, open(c, on ? "meshmap://mapping/stop" : "meshmap://mapping/start", 4));
        v.setOnClickPendingIntent(R.id.w_root, open(c, "meshmap://tab/map", 5));
        return v;
    }
}
