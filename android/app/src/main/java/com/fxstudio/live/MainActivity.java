package com.fxstudio.live;

import android.Manifest;
import android.annotation.SuppressLint;
import android.app.Activity;
import android.app.AlertDialog;
import android.content.ClipData;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.net.Uri;
import android.os.Bundle;
import android.os.Message;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowManager;
import android.webkit.PermissionRequest;
import android.webkit.ValueCallback;
import android.webkit.WebChromeClient;
import android.webkit.WebResourceRequest;
import android.webkit.WebResourceResponse;
import android.webkit.WebSettings;
import android.webkit.WebView;
import android.webkit.WebViewClient;
import android.widget.Button;
import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.HorizontalScrollView;
import android.widget.LinearLayout;
import android.widget.Toast;

import java.io.ByteArrayInputStream;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.util.HashMap;
import java.util.Locale;
import java.util.Map;

public class MainActivity extends Activity {
    private static final String VIRTUAL_HOST = "appassets.androidplatform.net";
    private static final String BASE_LOCAL_URL = "https://" + VIRTUAL_HOST + "/";
    private static final int FILE_CHOOSER_REQ = 2026;
    private static final int PERM_AUDIO_REQ = 101;

    private static final Map<String, String> ROUTE_MAP = new HashMap<>();
    static {
        ROUTE_MAP.put("", "panel_fx_studio.html");
        ROUTE_MAP.put("studio", "panel_fx_studio.html");
        ROUTE_MAP.put("index.html", "panel_fx_studio.html");
        ROUTE_MAP.put("panel_fx_studio.html", "panel_fx_studio.html");
        ROUTE_MAP.put("piano", "ventana_piano.html");
        ROUTE_MAP.put("ventana_piano.html", "ventana_piano.html");
        ROUTE_MAP.put("midi", "ventana_midi.html");
        ROUTE_MAP.put("ventana_midi.html", "ventana_midi.html");
        ROUTE_MAP.put("mic", "ventana_microfono.html");
        ROUTE_MAP.put("microfono", "ventana_microfono.html");
        ROUTE_MAP.put("ventana_microfono.html", "ventana_microfono.html");
        ROUTE_MAP.put("demucs", "ventana_demucs.html");
        ROUTE_MAP.put("ventana_demucs.html", "ventana_demucs.html");
        ROUTE_MAP.put("stream", "ventana_stream.html");
        ROUTE_MAP.put("restream", "ventana_stream.html");
        ROUTE_MAP.put("ventana_stream.html", "ventana_stream.html");
        ROUTE_MAP.put("conectar", "ventana_conectar.html");
        ROUTE_MAP.put("ventana_conectar.html", "ventana_conectar.html");
        ROUTE_MAP.put("barra", "ventana_barra.html");
        ROUTE_MAP.put("ventana_barra.html", "ventana_barra.html");
        ROUTE_MAP.put("config", "ventana_config.html");
        ROUTE_MAP.put("ventana_config.html", "ventana_config.html");
        ROUTE_MAP.put("clasico", "panel_efectos_dj.html");
        ROUTE_MAP.put("panel_efectos_dj.html", "panel_efectos_dj.html");
        ROUTE_MAP.put("phone", "phone_live.html");
        ROUTE_MAP.put("phone_live.html", "phone_live.html");
    }

    private WebView webView;
    private SharedPreferences prefs;
    private ValueCallback<Uri[]> filePathCallback;
    private HorizontalScrollView topBarScroll;
    private Button showBarBtn;
    private final Map<String, Button> navButtons = new HashMap<>();
    private String currentTab = "panel_fx_studio.html";

    @SuppressLint("SetJavaScriptEnabled")
    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        prefs = getSharedPreferences("fxstudio_v3", MODE_PRIVATE);

        if (checkSelfPermission(Manifest.permission.RECORD_AUDIO) != PackageManager.PERMISSION_GRANTED) {
            requestPermissions(new String[]{Manifest.permission.RECORD_AUDIO}, PERM_AUDIO_REQ);
        }

        FrameLayout outer = new FrameLayout(this);
        outer.setBackgroundColor(Color.parseColor("#0b0f17"));

        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setBackgroundColor(Color.parseColor("#0b0f17"));

        topBarScroll = new HorizontalScrollView(this);
        topBarScroll.setHorizontalScrollBarEnabled(false);
        topBarScroll.setBackgroundColor(Color.parseColor("#0f172a"));

        LinearLayout bar = new LinearLayout(this);
        bar.setOrientation(LinearLayout.HORIZONTAL);
        bar.setGravity(Gravity.CENTER_VERTICAL);
        bar.setPadding(dp(6), dp(4), dp(6), dp(4));

        addNavTab(bar, "6 Decks", "panel_fx_studio.html", "#38bdf8");
        addNavTab(bar, "Piano C1–C6", "ventana_piano.html", "#fbbf24");
        addNavTab(bar, "MIDI", "ventana_midi.html", "#a78bfa");
        addNavTab(bar, "Mic FX", "ventana_microfono.html", "#f472b6");
        addNavTab(bar, "Demucs", "ventana_demucs.html", "#34d399");
        addNavTab(bar, "Barra", "ventana_barra.html", "#94a3b8");
        addNavTab(bar, "Config", "ventana_config.html", "#38bdf8");
        addNavTab(bar, "Clásico", "panel_efectos_dj.html", "#cbd5e1");

        Button btnLan = makePillButton("PC LAN", "#0ea5e9", "#020617");
        btnLan.setOnClickListener(v -> showLanDialog());
        bar.addView(btnLan);

        Button btnHide = makePillButton("▲", "#1e293b", "#cbd5e1");
        btnHide.setOnClickListener(v -> {
            topBarScroll.setVisibility(View.GONE);
            showBarBtn.setVisibility(View.VISIBLE);
        });
        bar.addView(btnHide);

        topBarScroll.addView(bar);
        root.addView(topBarScroll, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        webView = new WebView(this);
        webView.setBackgroundColor(Color.parseColor("#0b0f17"));
        configureWebView(webView);

        root.addView(webView, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f));
        outer.addView(root, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));

        showBarBtn = makePillButton("▼ FX", "#1e293b", "#38bdf8");
        showBarBtn.setAlpha(0.84f);
        showBarBtn.setVisibility(View.GONE);
        showBarBtn.setOnClickListener(v -> {
            topBarScroll.setVisibility(View.VISIBLE);
            showBarBtn.setVisibility(View.GONE);
        });
        FrameLayout.LayoutParams lpFloat = new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        lpFloat.gravity = Gravity.TOP | Gravity.END;
        lpFloat.topMargin = dp(4);
        lpFloat.rightMargin = dp(6);
        outer.addView(showBarBtn, lpFloat);

        setContentView(outer);
        loadLocalPage("panel_fx_studio.html");
    }

    @SuppressLint("SetJavaScriptEnabled")
    private void configureWebView(WebView wv) {
        WebSettings ws = wv.getSettings();
        ws.setJavaScriptEnabled(true);
        ws.setDomStorageEnabled(true);
        ws.setDatabaseEnabled(true);
        ws.setMediaPlaybackRequiresUserGesture(false);
        ws.setAllowFileAccess(true);
        ws.setAllowContentAccess(true);
        ws.setUseWideViewPort(true);
        ws.setLoadWithOverviewMode(true);
        ws.setSupportZoom(true);
        ws.setBuiltInZoomControls(true);
        ws.setDisplayZoomControls(false);
        ws.setSupportMultipleWindows(true);
        ws.setJavaScriptCanOpenWindowsAutomatically(true);
        ws.setMixedContentMode(WebSettings.MIXED_CONTENT_ALWAYS_ALLOW);

        wv.setWebViewClient(new WebViewClient() {
            @Override
            public WebResourceResponse shouldInterceptRequest(WebView view, WebResourceRequest request) {
                Uri uri = request.getUrl();
                if (uri != null && VIRTUAL_HOST.equalsIgnoreCase(uri.getHost())) {
                    return serveLocalAsset(uri.getPath());
                }
                return super.shouldInterceptRequest(view, request);
            }

            @Override
            public boolean shouldOverrideUrlLoading(WebView view, WebResourceRequest request) {
                Uri uri = request.getUrl();
                if (uri == null) return false;
                String scheme = uri.getScheme() == null ? "" : uri.getScheme().toLowerCase(Locale.US);
                String host = uri.getHost() == null ? "" : uri.getHost().toLowerCase(Locale.US);

                if (VIRTUAL_HOST.equals(host)) {
                    syncActiveTabFromPath(uri.getPath());
                    return false;
                }
                if ("http".equals(scheme) && (host.startsWith("192.168.") || host.startsWith("10.")
                        || host.startsWith("172.") || "127.0.0.1".equals(host) || "localhost".equals(host))) {
                    return false;
                }
                if ("https".equals(scheme) || "http".equals(scheme)) {
                    try {
                        startActivity(new Intent(Intent.ACTION_VIEW, uri));
                        return true;
                    } catch (Exception ignored) {}
                }
                return false;
            }

            @Override
            public void onPageFinished(WebView view, String url) {
                super.onPageFinished(view, url);
                if (url != null) {
                    Uri u = Uri.parse(url);
                    if (VIRTUAL_HOST.equalsIgnoreCase(u.getHost())) {
                        syncActiveTabFromPath(u.getPath());
                    }
                }
            }

            @Override
            public void onReceivedError(WebView view, int errorCode, String description, String failingUrl) {
                if (failingUrl != null && !failingUrl.contains(VIRTUAL_HOST)) {
                    Toast.makeText(MainActivity.this, "Sin conexión con PC, volviendo a modo local", Toast.LENGTH_SHORT).show();
                    loadLocalPage("panel_fx_studio.html");
                }
            }
        });

        wv.setWebChromeClient(new WebChromeClient() {
            @Override
            public void onPermissionRequest(PermissionRequest request) {
                runOnUiThread(() -> {
                    try {
                        request.grant(request.getResources());
                    } catch (Exception ignored) {}
                });
            }

            @Override
            public boolean onCreateWindow(WebView view, boolean isDialog, boolean isUserGesture, Message resultMsg) {
                WebView transportView = new WebView(MainActivity.this);
                transportView.setWebViewClient(new WebViewClient() {
                    @Override
                    public boolean shouldOverrideUrlLoading(WebView v, WebResourceRequest req) {
                        handlePopupUri(req.getUrl());
                        v.destroy();
                        return true;
                    }

                    @Override
                    public boolean shouldOverrideUrlLoading(WebView v, String url) {
                        if (url != null) handlePopupUri(Uri.parse(url));
                        v.destroy();
                        return true;
                    }
                });
                WebView.WebViewTransport transport = (WebView.WebViewTransport) resultMsg.obj;
                transport.setWebView(transportView);
                resultMsg.sendToTarget();
                return true;
            }

            @Override
            public boolean onShowFileChooser(WebView webView, ValueCallback<Uri[]> filePathCallback, FileChooserParams fileChooserParams) {
                if (MainActivity.this.filePathCallback != null) {
                    MainActivity.this.filePathCallback.onReceiveValue(null);
                }
                MainActivity.this.filePathCallback = filePathCallback;

                Intent intent = new Intent(Intent.ACTION_GET_CONTENT);
                intent.addCategory(Intent.CATEGORY_OPENABLE);
                String[] acceptTypes = fileChooserParams != null ? fileChooserParams.getAcceptTypes() : null;
                boolean wantsAudio = false;
                if (acceptTypes != null) {
                    for (String t : acceptTypes) {
                        if (t != null && t.toLowerCase(Locale.US).contains("audio")) {
                            wantsAudio = true;
                            break;
                        }
                    }
                }
                intent.setType(wantsAudio ? "audio/*" : "*/*");
                if (fileChooserParams != null && fileChooserParams.getMode() == FileChooserParams.MODE_OPEN_MULTIPLE) {
                    intent.putExtra(Intent.EXTRA_ALLOW_MULTIPLE, true);
                }
                try {
                    startActivityForResult(Intent.createChooser(intent, "Seleccionar audio / archivo"), FILE_CHOOSER_REQ);
                    return true;
                } catch (Exception e) {
                    MainActivity.this.filePathCallback = null;
                    return false;
                }
            }
        });
    }

    private void handlePopupUri(Uri uri) {
        if (uri == null) return;
        String host = uri.getHost() == null ? "" : uri.getHost().toLowerCase(Locale.US);
        String scheme = uri.getScheme() == null ? "" : uri.getScheme().toLowerCase(Locale.US);

        if (VIRTUAL_HOST.equals(host)) {
            loadLocalPage(normalizeRoute(uri.getPath()));
            return;
        }
        if ("http".equals(scheme) && (host.startsWith("192.168.") || host.startsWith("10.")
                || host.startsWith("172.") || "127.0.0.1".equals(host) || "localhost".equals(host))) {
            webView.loadUrl(uri.toString());
            return;
        }
        if ("https".equals(scheme) || "http".equals(scheme)) {
            try {
                startActivity(new Intent(Intent.ACTION_VIEW, uri));
            } catch (Exception ignored) {}
        }
    }

    private WebResourceResponse serveLocalAsset(String rawPath) {
        String path = rawPath == null ? "" : rawPath;
        while (path.startsWith("/")) path = path.substring(1);

        Map<String, String> headers = new HashMap<>();
        headers.put("Access-Control-Allow-Origin", "*");
        headers.put("Access-Control-Allow-Methods", "GET, POST, OPTIONS");
        headers.put("Cache-Control", "no-cache");

        if ("favicon.ico".equalsIgnoreCase(path)) {
            return new WebResourceResponse("image/x-icon", "UTF-8", 204, "No Content", headers,
                    new ByteArrayInputStream(new byte[0]));
        }

        if (path.startsWith("api/")) {
            String json = "{\"ok\":false,\"offline\":true,\"demucs\":false,\"error\":\"Modo local Android (usa PC LAN para Demucs/VDJ)\"}";
            if (path.equals("api/update/check")) {
                json = "{\"ok\":true,\"currentVersion\":\"3.4.6\",\"latestVersion\":\"3.4.6\",\"updateAvailable\":false}";
            }
            return new WebResourceResponse("application/json", "UTF-8", 200, "OK", headers,
                    new ByteArrayInputStream(json.getBytes(StandardCharsets.UTF_8)));
        }

        String mapped = ROUTE_MAP.get(path.toLowerCase(Locale.US));
        String rel = mapped != null ? mapped : path;
        if (rel.contains("..")) {
            return new WebResourceResponse("text/plain", "UTF-8", 403, "Forbidden", headers,
                    new ByteArrayInputStream("Forbidden".getBytes(StandardCharsets.UTF_8)));
        }

        try {
            InputStream is = getAssets().open("fxstudio/" + rel);
            String mime = guessMime(rel);
            String encoding = mime.startsWith("text/") || mime.contains("javascript") || mime.contains("json") || mime.contains("svg")
                    ? "UTF-8" : null;
            return new WebResourceResponse(mime, encoding, 200, "OK", headers, is);
        } catch (Exception e) {
            return new WebResourceResponse("text/plain", "UTF-8", 404, "Not Found", headers,
                    new ByteArrayInputStream(("Not found: " + rel).getBytes(StandardCharsets.UTF_8)));
        }
    }

    private String normalizeRoute(String rawPath) {
        String p = rawPath == null ? "" : rawPath;
        while (p.startsWith("/")) p = p.substring(1);
        String mapped = ROUTE_MAP.get(p.toLowerCase(Locale.US));
        return mapped != null ? mapped : (p.isEmpty() ? "panel_fx_studio.html" : p);
    }

    private String guessMime(String path) {
        String low = path.toLowerCase(Locale.US);
        if (low.endsWith(".html") || low.endsWith(".htm")) return "text/html";
        if (low.endsWith(".js")) return "application/javascript";
        if (low.endsWith(".css")) return "text/css";
        if (low.endsWith(".json")) return "application/json";
        if (low.endsWith(".mp3")) return "audio/mpeg";
        if (low.endsWith(".wav")) return "audio/wav";
        if (low.endsWith(".ogg")) return "audio/ogg";
        if (low.endsWith(".svg")) return "image/svg+xml";
        if (low.endsWith(".png")) return "image/png";
        return "application/octet-stream";
    }

    private void addNavTab(LinearLayout bar, String label, String page, String accentHex) {
        Button b = makePillButton(label, "#1e293b", "#f8fafc");
        b.setTag(accentHex);
        b.setOnClickListener(v -> loadLocalPage(page));
        navButtons.put(page, b);
        bar.addView(b);
    }

    private Button makePillButton(String text, String bgHex, String fgHex) {
        Button b = new Button(this);
        b.setText(text);
        b.setAllCaps(false);
        b.setTextSize(11f);
        b.setTypeface(Typeface.DEFAULT_BOLD);
        b.setTextColor(Color.parseColor(fgHex));
        b.setMinHeight(0);
        b.setMinimumHeight(0);
        b.setMinWidth(0);
        b.setMinimumWidth(0);
        b.setPadding(dp(9), dp(5), dp(9), dp(5));

        GradientDrawable gd = new GradientDrawable();
        gd.setColor(Color.parseColor(bgHex));
        gd.setCornerRadius(dp(6));
        b.setBackground(gd);

        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.rightMargin = dp(5);
        b.setLayoutParams(lp);
        return b;
    }

    private void styleNavButtons() {
        for (Map.Entry<String, Button> entry : navButtons.entrySet()) {
            boolean active = entry.getKey().equalsIgnoreCase(currentTab);
            Button b = entry.getValue();
            String accent = String.valueOf(b.getTag());
            GradientDrawable gd = new GradientDrawable();
            gd.setCornerRadius(dp(6));
            if (active) {
                gd.setColor(Color.parseColor(accent));
                b.setTextColor(Color.parseColor("#020617"));
            } else {
                gd.setColor(Color.parseColor("#1e293b"));
                b.setTextColor(Color.parseColor("#e2e8f0"));
            }
            b.setBackground(gd);
        }
    }

    private void syncActiveTabFromPath(String rawPath) {
        currentTab = normalizeRoute(rawPath);
        runOnUiThread(this::styleNavButtons);
    }

    private String pcBase = null; // p.ej. http://192.168.1.50:8770 cuando está conectado a la PC

    private void loadLocalPage(String page) {
        currentTab = normalizeRoute(page);
        styleNavButtons();
        if (pcBase != null) {
            webView.loadUrl(pcBase + "/" + currentTab);
        } else {
            webView.loadUrl(BASE_LOCAL_URL + currentTab);
        }
    }

    private void goOffline() {
        pcBase = null;
        loadLocalPage("panel_fx_studio.html");
        Toast.makeText(this, "Modo Local (sin PC)", Toast.LENGTH_SHORT).show();
    }

    private void showLanDialog() {
        EditText input = new EditText(this);
        input.setHint("Ej: 192.168.1.50");
        input.setText(prefs.getString("pc_lan_host", "192.168.1."));
        input.setSingleLine(true);
        input.setSelection(input.getText().length());

        new AlertDialog.Builder(this)
                .setTitle("Conectar a FX Studio en tu PC")
                .setMessage("Wi-Fi: escribe la IP que muestra la ventana negra de FX Studio en la PC (\"Celular por Wi-Fi\"). "
                        + "Teléfono y PC deben estar en la misma red.\n\nUSB: activa Depuración USB, conecta el cable y pulsa \"USB (ADB)\".")
                .setView(input)
                .setPositiveButton("Wi-Fi LAN", (d, w) -> {
                    String base = normalizePcBase(input.getText().toString());
                    if (base == null) {
                        Toast.makeText(this, "IP inválida", Toast.LENGTH_SHORT).show();
                        return;
                    }
                    prefs.edit().putString("pc_lan_host", input.getText().toString().trim()).apply();
                    connectToPc(base, "Wi-Fi");
                })
                .setNeutralButton("USB (ADB)", (d, w) -> connectToPc("http://127.0.0.1:8770", "USB ADB"))
                .setNegativeButton("Modo Local", (d, w) -> goOffline())
                .show();
    }

    private String normalizePcBase(String raw) {
        String r = raw == null ? "" : raw.trim();
        if (r.isEmpty()) return null;
        r = r.replaceFirst("^https?://", "");
        int slash = r.indexOf('/');
        if (slash >= 0) r = r.substring(0, slash);
        if (r.isEmpty()) return null;
        if (!r.contains(":")) r = r + ":8770";
        return "http://" + r;
    }

    private void connectToPc(String base, String label) {
        Toast.makeText(this, "Buscando FX Studio en " + base + " ...", Toast.LENGTH_SHORT).show();
        new Thread(() -> {
            String err = null;
            java.net.HttpURLConnection conn = null;
            try {
                java.net.URL url = new java.net.URL(base + "/api/ping");
                conn = (java.net.HttpURLConnection) url.openConnection();
                conn.setConnectTimeout(3500);
                conn.setReadTimeout(3500);
                conn.setUseCaches(false);
                int code = conn.getResponseCode();
                if (code != 200) err = "El puente respondió HTTP " + code;
            } catch (java.net.ConnectException e) {
                err = "Conexión rechazada";
            } catch (java.net.SocketTimeoutException e) {
                err = "Sin respuesta (tiempo agotado)";
            } catch (Exception e) {
                err = e.getClass().getSimpleName() + ": " + e.getMessage();
            } finally {
                if (conn != null) conn.disconnect();
            }
            final String error = err;
            runOnUiThread(() -> {
                if (error == null) {
                    prefs.edit().putString("pc_lan_url", base + "/studio").apply();
                    pcBase = base;
                    loadLocalPage("panel_fx_studio.html");
                    Toast.makeText(this, "Conectado a la PC por " + label, Toast.LENGTH_SHORT).show();
                } else {
                    String hint = "USB ADB".equals(label)
                            ? "• Activa Opciones de desarrollador > Depuración USB y acepta la huella RSA en el teléfono.\n"
                              + "• En la PC debe estar abierto FX Studio (iniciar_panel_vdj.py) y tener adb (platform-tools).\n"
                              + "• O ejecuta en la PC: adb reverse tcp:8770 tcp:8770"
                            : "• Abre FX Studio en la PC (la ventana negra muestra la IP correcta).\n"
                              + "• Teléfono y PC en la MISMA red Wi-Fi (no datos móviles ni red de invitados).\n"
                              + "• Permite Python en el Firewall de Windows, o como Administrador:\n"
                              + "  netsh advfirewall firewall add rule name=\"FX Studio Bridge 8770\" dir=in action=allow protocol=TCP localport=8770 profile=any";
                    new AlertDialog.Builder(this)
                            .setTitle("No se pudo conectar (" + label + ")")
                            .setMessage(base + "\n" + error + "\n\n" + hint)
                            .setPositiveButton("Reintentar", (d2, w2) -> connectToPc(base, label))
                            .setNeutralButton("Cambiar IP", (d2, w2) -> showLanDialog())
                            .setNegativeButton("Cerrar", null)
                            .show();
                }
            });
        }).start();
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (requestCode == FILE_CHOOSER_REQ) {
            if (filePathCallback == null) return;
            Uri[] results = null;
            if (resultCode == RESULT_OK && data != null) {
                ClipData clip = data.getClipData();
                if (clip != null && clip.getItemCount() > 0) {
                    results = new Uri[clip.getItemCount()];
                    for (int i = 0; i < clip.getItemCount(); i++) {
                        results[i] = clip.getItemAt(i).getUri();
                    }
                } else if (data.getData() != null) {
                    results = new Uri[]{data.getData()};
                }
            }
            filePathCallback.onReceiveValue(results);
            filePathCallback = null;
        }
    }

    @Override
    public void onBackPressed() {
        if (webView != null && webView.canGoBack()) {
            webView.goBack();
            return;
        }
        if (!"panel_fx_studio.html".equals(currentTab)) {
            loadLocalPage("panel_fx_studio.html");
            return;
        }
        super.onBackPressed();
    }

    @Override
    protected void onDestroy() {
        if (webView != null) {
            try {
                webView.loadUrl("about:blank");
                webView.destroy();
            } catch (Exception ignored) {}
            webView = null;
        }
        super.onDestroy();
    }

    private int dp(int v) {
        return Math.round(v * getResources().getDisplayMetrics().density);
    }
}
