package com.mattg.meshmap;

import android.content.Context;
import android.util.AttributeSet;
import android.view.View;
import com.getcapacitor.CapacitorWebView;

/**
 * When the app goes to the background Android tells the web view it is
 * hidden, and Chromium then freezes the page's JavaScript. While mapping we
 * keep telling it that it is visible, so pings, Bluetooth and GPS handling
 * keep running when you switch to another app or turn the screen off.
 */
public class AwakeWebView extends CapacitorWebView {

    static volatile boolean keepAlive = false;
    private static AwakeWebView instance;

    public AwakeWebView(Context context, AttributeSet attrs) {
        super(context, attrs);
        instance = this;
    }

    @Override
    protected void onWindowVisibilityChanged(int visibility) {
        super.onWindowVisibilityChanged(keepAlive ? View.VISIBLE : visibility);
    }

    static void setKeepAlive(boolean on) {
        keepAlive = on;
        AwakeWebView v = instance;
        if (v == null) return;
        v.post(() -> {
            // Keep the page's renderer process at the app's priority even when the
            // window is hidden (screen locked). By default Android lets it drop to
            // "cached", where it gets frozen and pings stop.
            v.setRendererPriorityPolicy(RENDERER_PRIORITY_IMPORTANT, !on);
            if (on) { v.onResume(); v.resumeTimers(); }
        });
    }

    /** Called again when the screen turns off, in case Android paused anything. */
    static void reassert() {
        AwakeWebView v = instance;
        if (v == null || !keepAlive) return;
        v.post(() -> {
            v.setRendererPriorityPolicy(RENDERER_PRIORITY_IMPORTANT, false);
            v.onResume(); v.resumeTimers();
        });
    }
}
