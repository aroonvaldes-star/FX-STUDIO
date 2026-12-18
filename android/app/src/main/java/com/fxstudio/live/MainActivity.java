package com.fxstudio.live;

import android.Manifest;
import android.annotation.SuppressLint;
import android.app.Activity;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.graphics.Color;
import android.os.Bundle;
import android.view.Gravity;
import android.view.ViewGroup;
import android.webkit.PermissionRequest;
import android.webkit.WebChromeClient;
import android.webkit.WebSettings;
import android.webkit.WebView;
import android.webkit.WebViewClient;
import android.widget.Button;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.Toast;

public class MainActivity extends Activity {
    private WebView webView;
    private EditText urlInput;
    private SharedPreferences prefs;

    @SuppressLint("SetJavaScriptEnabled")
    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        prefs = getSharedPreferences("fxstudio_live", MODE_PRIVATE);

        if (checkSelfPermission(Manifest.permission.RECORD_AUDIO) != PackageManager.PERMISSION_GRANTED) {
            requestPermissions(new String[]{Manifest.permission.RECORD_AUDIO}, 101);
        }

        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setBackgroundColor(Color.parseColor("#05080d"));

        LinearLayout bar = new LinearLayout(this);
        bar.setOrientation(LinearLayout.HORIZONTAL);
        bar.setGravity(Gravity.CENTER_VERTICAL);
        bar.setPadding(12, 8, 12, 8);
        bar.setBackgroundColor(Color.parseColor("#0c121b"));

        urlInput = new EditText(this);
        urlInput.setText(prefs.getString("last_url", "http://127.0.0.1:8089/phone"));
        urlInput.setTextColor(Color.WHITE);
        urlInput.setHintTextColor(Color.GRAY);
        urlInput.setTextSize(13f);
        urlInput.setSingleLine(true);
        LinearLayout.LayoutParams lpIn = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
        bar.addView(urlInput, lpIn);

        Button btnUsb = new Button(this);
        btnUsb.setText("USB");
        btnUsb.setTextSize(11f);
        btnUsb.setOnClickListener(v -> loadTarget("http://127.0.0.1:8089/phone"));
        bar.addView(btnUsb);

        Button btnGo = new Button(this);
        btnGo.setText("LAN / Ir");
        btnGo.setTextSize(11f);
        btnGo.setOnClickListener(v -> loadTarget(urlInput.getText().toString().trim()));
        bar.addView(btnGo);

        Button btnLocal = new Button(this);
        btnLocal.setText("Offline");
        btnLocal.setTextSize(11f);
        btnLocal.setOnClickListener(v -> webView.loadUrl("file:///android_asset/phone_live.html"));
        bar.addView(btnLocal);

        root.addView(bar);

        webView = new WebView(this);
        WebSettings ws = webView.getSettings();
        ws.setJavaScriptEnabled(true);
        ws.setDomStorageEnabled(true);
        ws.setMediaPlaybackRequiresUserGesture(false);
        webView.setWebViewClient(new WebViewClient() {
            @Override
            public void onReceivedError(WebView view, int errorCode, String description, String failingUrl) {
                if (failingUrl != null && !failingUrl.startsWith("file://")) {
                    Toast.makeText(MainActivity.this, "Sin conexión con PC, abriendo modo Offline", Toast.LENGTH_SHORT).show();
                    view.loadUrl("file:///android_asset/phone_live.html");
                }
            }
        });
        webView.setWebChromeClient(new WebChromeClient() {
            @Override
            public void onPermissionRequest(PermissionRequest request) {
                request.grant(request.getResources());
            }
        });

        root.addView(webView, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f));
        setContentView(root);

        loadTarget(urlInput.getText().toString().trim());
    }

    private void loadTarget(String target) {
        if (!target.startsWith("http://") && !target.startsWith("https://")) {
            target = "http://" + target + ":8089/phone";
        }
        urlInput.setText(target);
        prefs.edit().putString("last_url", target).apply();
        webView.loadUrl(target);
    }
}
