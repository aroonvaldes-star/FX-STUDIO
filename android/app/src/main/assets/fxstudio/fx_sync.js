/* FX STUDIO 6 DECKS — Bus de sincronización entre ventanas separadas + puente API/VDJ/Demucs */
(function (global) {
  'use strict';

  const CHANNEL_NAME = 'fxstudio_6decks_sync_v3';
  const SETTINGS_KEY = 'fxstudio_6decks_settings_v3';
  const DECKS_KEY = 'fxstudio_6decks_state_v3';
  const BUS_KEY = 'fxstudio_6decks_bus_pkt_v3';
  const WINDOW_ID = 'win_' + Math.random().toString(36).slice(2, 10);

  const ACCENTS = {
    cyber:   '#38bdf8',
    neon:    '#ec4899',
    amber:   '#f59e0b',
    emerald: '#10b981',
    crimson: '#ef4444',
    violet:  '#a855f7'
  };

  const DEFAULT_SETTINGS = {
    vdjBaseUrl: 'http://127.0.0.1:8088',
    vdjToken: '',
    vdjConnected: false,
    vdjAutoReconnect: true,
    mixxxConnected: false,
    mixxxPortName: '',
    fxMode: 'multi',
    visibleDecks: 6,
    fxRows: 4,
    accent: 'cyber',
    obsMode: false,
    sketchMode: false,
    postFader: true,
    assignMode: false,
    showMidiBox: true,
    showWaveforms: true,
    waveTopDeck: 'A',
    waveBottomDeck: 'B',
    waveZoom: 1,
    masterVol: 85,
    demucsModel: 'htdemucs_ft',
    demucsMode: '5stems'
  };

  const listeners = new Set();
  const openedWindows = new Map();
  let channel = null;
  let resolvedApiBase = null;
  let probingPromise = null;

  try {
    if (typeof BroadcastChannel !== 'undefined') {
      channel = new BroadcastChannel(CHANNEL_NAME);
      channel.onmessage = (ev) => {
        const msg = ev.data;
        if (!msg || msg.sender === WINDOW_ID) return;
        dispatch(msg);
      };
    }
  } catch (_) {}

  window.addEventListener('storage', (ev) => {
    if (ev.key === BUS_KEY && ev.newValue) {
      try {
        const msg = JSON.parse(ev.newValue);
        if (msg && msg.sender !== WINDOW_ID) dispatch(msg);
      } catch (_) {}
    } else if (ev.key === SETTINGS_KEY && ev.newValue) {
      try {
        const s = JSON.parse(ev.newValue);
        applyTheme(s.accent || 'cyber');
        dispatch({ type: 'settings:changed', payload: s, sender: 'storage' });
      } catch (_) {}
    }
  });

  function dispatch(msg) {
    if (msg.type === 'settings:changed' && msg.payload && msg.payload.accent) {
      applyTheme(msg.payload.accent);
    }
    listeners.forEach((fn) => {
      try { fn(msg); } catch (_) {}
    });
  }

  function emit(type, payload) {
    const pkt = { type, payload: payload || {}, sender: WINDOW_ID, ts: Date.now() };
    try { if (channel) channel.postMessage(pkt); } catch (_) {}
    try { localStorage.setItem(BUS_KEY, JSON.stringify(pkt)); } catch (_) {}
  }

  function on(fn) {
    listeners.add(fn);
    return () => listeners.delete(fn);
  }

  function getSettings() {
    try {
      const saved = JSON.parse(localStorage.getItem(SETTINGS_KEY) || 'null');
      return Object.assign({}, DEFAULT_SETTINGS, saved || {});
    } catch (_) {
      return Object.assign({}, DEFAULT_SETTINGS);
    }
  }

  function saveSettings(patch, broadcast = true) {
    const next = Object.assign(getSettings(), patch || {});
    try { localStorage.setItem(SETTINGS_KEY, JSON.stringify(next)); } catch (_) {}
    applyTheme(next.accent || 'cyber');
    if (broadcast) emit('settings:changed', next);
    return next;
  }

  function applyTheme(accentKey) {
    const hex = ACCENTS[accentKey] || ACCENTS.cyber;
    document.documentElement.style.setProperty('--primary', hex);
    document.documentElement.style.setProperty('--accent', hex);
  }

  const PC_BASE_KEY = 'fxstudio_pc_base';

  function isSameOriginBridge() {
    // Cualquier página servida por http(s) desde el propio puente (127.0.0.1, localhost o IP LAN de la PC)
    // usa rutas relativas. Solo el modo local de Android (appassets) o file:// necesitan sondear.
    if (location.protocol !== 'http:' && location.protocol !== 'https:') return false;
    if (/appassets\.androidplatform\.net$/i.test(location.hostname)) return false;
    return true;
  }

  async function probeBase(base, timeoutMs) {
    try {
      const ctrl = new AbortController();
      const t = setTimeout(() => ctrl.abort(), timeoutMs);
      const r = await fetch(base + '/api/ping', { signal: ctrl.signal, cache: 'no-store' });
      clearTimeout(t);
      if (r.ok) return true;
    } catch (_) {}
    return false;
  }

  async function resolveApiBase() {
    if (resolvedApiBase !== null) return resolvedApiBase;
    if (isSameOriginBridge()) {
      resolvedApiBase = '';
      return resolvedApiBase;
    }
    if (probingPromise) return probingPromise;
    probingPromise = (async () => {
      const candidates = [];
      try {
        const saved = (localStorage.getItem(PC_BASE_KEY) || '').trim().replace(/\/+$/, '');
        if (saved) candidates.push(saved);
      } catch (_) {}
      // 127.0.0.1 funciona en el teléfono cuando la PC aplica `adb reverse tcp:8770 tcp:8770` (USB / ADB Wi-Fi)
      candidates.push('http://127.0.0.1:8770', 'http://127.0.0.1:8765');
      for (const base of candidates) {
        if (await probeBase(base, 2500)) {
          resolvedApiBase = base;
          probingPromise = null;
          return base;
        }
      }
      // Sin puente: no se cachea para volver a intentar en la siguiente llamada (tras 8 s)
      setTimeout(() => { probingPromise = null; }, 8000);
      return candidates[0];
    })();
    return probingPromise;
  }

  function setPcBase(base) {
    const clean = String(base || '').trim().replace(/\/+$/, '');
    try {
      if (clean) localStorage.setItem(PC_BASE_KEY, clean);
      else localStorage.removeItem(PC_BASE_KEY);
    } catch (_) {}
    resolvedApiBase = null;
    probingPromise = null;
  }

  function apiUrlSync(path) {
    let saved = '';
    try { saved = (localStorage.getItem(PC_BASE_KEY) || '').replace(/\/+$/, ''); } catch (_) {}
    const base = resolvedApiBase !== null ? resolvedApiBase : (isSameOriginBridge() ? '' : (saved || 'http://127.0.0.1:8770'));
    return base + path;
  }

  async function apiFetch(path, options) {
    const base = await resolveApiBase();
    return fetch(base + path, options);
  }

  async function sendVdj(mode, script) {
    const cfg = getSettings();
    const baseUrl = (cfg.vdjBaseUrl || 'http://127.0.0.1:8088').replace(/\/+$/, '');
    const token = (cfg.vdjToken || '').trim();
    const t0 = performance.now();
    try {
      const resp = await apiFetch('/api/vdj', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ baseUrl, token, mode: mode === 'query' ? 'query' : 'execute', script })
      });
      const data = await resp.json();
      const ms = Math.round(performance.now() - t0);
      if (!data.ok) {
        return { ok: false, error: data.error || 'VirtualDJ no responde', ms };
      }
      return { ok: true, result: data.result, ms };
    } catch (err) {
      return { ok: false, error: err && err.message ? err.message : 'Puente local no disponible', ms: 0 };
    }
  }

  function showPopupFallbackBanner(url, title) {
    let bar = document.getElementById('fxstudio-popup-fallback');
    if (!bar) {
      bar = document.createElement('div');
      bar.id = 'fxstudio-popup-fallback';
      bar.style.cssText = 'position:fixed;bottom:16px;right:16px;z-index:99999;background:#111827;border:1px solid #38bdf8;border-radius:10px;padding:10px 14px;color:#f8fafc;font-size:12px;display:flex;align-items:center;gap:10px;box-shadow:0 10px 30px rgba(0,0,0,0.6);';
      document.body.appendChild(bar);
    }
    bar.innerHTML = '';
    const txt = document.createElement('span');
    txt.textContent = 'Ventana emergente bloqueada:';
    const link = document.createElement('a');
    link.href = url;
    link.target = '_blank';
    link.rel = 'noopener';
    link.textContent = 'Abrir ' + (title || url) + ' ↗';
    link.style.cssText = 'background:#38bdf8;color:#020617;font-weight:800;padding:4px 10px;border-radius:6px;text-decoration:none;';
    link.onclick = () => { bar.remove(); };
    const close = document.createElement('button');
    close.type = 'button';
    close.textContent = '✕';
    close.style.cssText = 'background:transparent;color:#94a3b8;border:0;cursor:pointer;font-weight:bold;';
    close.onclick = () => bar.remove();
    bar.appendChild(txt);
    bar.appendChild(link);
    bar.appendChild(close);
  }

  function openSeparateWindow(url, winName, opts) {
    const o = opts || {};
    const w = o.width || 1260;
    const h = o.height || 840;
    const title = o.title || winName;
    const existing = openedWindows.get(winName);
    if (existing && !existing.closed) {
      try {
        if (o.reloadUrl) existing.location.href = url;
        existing.focus();
        return existing;
      } catch (_) {}
    }
    const left = Math.max(20, Math.round((window.screen.width - w) / 2));
    const top = Math.max(20, Math.round((window.screen.height - h) / 2));
    const features = `width=${w},height=${h},left=${left},top=${top},resizable=yes,scrollbars=yes`;
    const child = window.open(url, winName, features);
    if (child) {
      openedWindows.set(winName, child);
      try { child.focus(); } catch (_) {}
      return child;
    }
    showPopupFallbackBanner(url, title);
    return null;
  }

  // Aplicar tema guardado al cargar
  applyTheme(getSettings().accent);

  global.FXSync = {
    WINDOW_ID,
    ACCENTS,
    DEFAULT_SETTINGS,
    SETTINGS_KEY,
    DECKS_KEY,
    emit,
    on,
    getSettings,
    saveSettings,
    applyTheme,
    resolveApiBase,
    setPcBase,
    apiUrlSync,
    apiFetch,
    sendVdj,
    openSeparateWindow
  };
})(window);
