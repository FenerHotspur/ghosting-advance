package dk.sefblood.ghosting;

import android.app.Activity;
import android.content.Intent;
import android.content.SharedPreferences;
import android.os.Bundle;
import android.os.Vibrator;
import android.view.View;
import android.view.WindowManager;
import android.webkit.JavascriptInterface;
import android.webkit.ValueCallback;
import android.webkit.WebChromeClient;
import android.webkit.WebSettings;
import android.webkit.WebView;

/** Hosts the single-file game (assets/index.html) in a full-screen WebView. */
public class MainActivity extends Activity {
    private WebView web;

    /** Exposed to the page as window.Android: save slot and haptics. */
    public class Bridge {
        @JavascriptInterface public String load() {
            return getSharedPreferences("ghosting", MODE_PRIVATE).getString("save", "");
        }
        @JavascriptInterface public void save(String s) {
            SharedPreferences.Editor e = getSharedPreferences("ghosting", MODE_PRIVATE).edit();
            e.putString("save", s);
            e.apply();
        }
        /** Opens the phone's share sheet (WhatsApp, Messages, ...) with a room code. */
        @JavascriptInterface public void share(final String code) {
            runOnUiThread(new Runnable() {
                @Override public void run() {
                    Intent i = new Intent(Intent.ACTION_SEND);
                    i.setType("text/plain");
                    i.putExtra(Intent.EXTRA_TEXT, "GHOSTING: " + code);
                    try { startActivity(Intent.createChooser(i, "GHOSTING")); } catch (Exception ignored) { }
                }
            });
        }
        @JavascriptInterface public void vibrate(int ms) {
            try {
                Vibrator v = (Vibrator) getSystemService(VIBRATOR_SERVICE);
                if (v != null && v.hasVibrator()) v.vibrate(ms);
            } catch (Exception ignored) { }
        }
    }

    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        web = new WebView(this);
        web.setBackgroundColor(0xFF1B1B1F);
        web.setOverScrollMode(View.OVER_SCROLL_NEVER);
        web.setVerticalScrollBarEnabled(false);
        web.setHorizontalScrollBarEnabled(false);
        WebSettings s = web.getSettings();
        s.setJavaScriptEnabled(true);
        s.setDomStorageEnabled(true);
        s.setMediaPlaybackRequiresUserGesture(false);
        s.setSupportZoom(false);
        web.setWebChromeClient(new WebChromeClient());   /* lets the page show the room-code paste dialog */
        web.addJavascriptInterface(new Bridge(), "Android");
        setContentView(web);
        immersive();
        web.loadUrl("file:///android_asset/index.html");
    }

    @SuppressWarnings("deprecation")
    private void immersive() {
        getWindow().getDecorView().setSystemUiVisibility(
            View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_FULLSCREEN
            | View.SYSTEM_UI_FLAG_LAYOUT_STABLE | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN);
    }

    @Override public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) immersive();
    }

    @Override protected void onPause() {
        web.evaluateJavascript("window.ghostPause && ghostPause()", null);
        web.onPause();
        super.onPause();
    }

    @Override protected void onResume() {
        super.onResume();
        web.onResume();
        immersive();
    }

    /** Back leaves the current room; on the title screen it closes the app. */
    @Override public void onBackPressed() {
        web.evaluateJavascript("window.ghostBack ? ghostBack() : false", new ValueCallback<String>() {
            @Override public void onReceiveValue(String v) {
                if (!"true".equals(v)) finish();
            }
        });
    }

    @Override protected void onDestroy() {
        web.destroy();
        super.onDestroy();
    }
}
