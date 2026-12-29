/* FX STUDIO 6 DECKS — Motor Multi-Sample HD Acústico Real (MuseScore General HQ) */
(function (global) {
  'use strict';

  const manifestState = {
    loaded: false,
    loadingPromise: null,
    soundfont: '',
    instruments: new Map() // instId -> { id, name, release, isPerc, gain, zones: [{ midi, file, buffer, loading }] }
  };

  function resolveSampleUrl(relFile) {
    if (!relFile) return '';
    if (/^https?:\/\//i.test(relFile) || relFile.startsWith('/')) return relFile;
    return './' + relFile.replace(/^\.\//, '');
  }

  async function loadManifest() {
    if (manifestState.loaded) return manifestState;
    if (manifestState.loadingPromise) return manifestState.loadingPromise;
    manifestState.loadingPromise = (async () => {
      const candidates = ['./samples/manifest.json'];
      if (global.FXSync && typeof global.FXSync.apiUrlSync === 'function') {
        const apiU = global.FXSync.apiUrlSync('/samples/manifest.json');
        if (apiU && !candidates.includes(apiU)) candidates.push(apiU);
      }
      for (const url of candidates) {
        try {
          const resp = await fetch(url);
          if (!resp.ok) continue;
          const data = await resp.json();
          manifestState.soundfont = data.soundfontName || data.soundfont || 'MuseScore General HQ';
          const list = Array.isArray(data.instruments) ? data.instruments : [];
          list.forEach((item) => {
            const zones = Array.isArray(item.zones) && item.zones.length
              ? item.zones.map((z) => ({ midi: Number(z.midi), file: z.file, buffer: null, promise: null }))
              : (item.file ? [{ midi: Number(item.baseMidi || 60), file: item.file, buffer: null, promise: null }] : []);
            const entry = {
              id: item.id,
              name: item.name || item.id,
              release: Number(item.release || 0.28),
              isPerc: Boolean(item.isPerc),
              gain: Number(item.gain || 1.0),
              zones
            };
            manifestState.instruments.set(item.id, entry);
            if (Array.isArray(item.aliases)) {
              item.aliases.forEach((al) => manifestState.instruments.set(al, entry));
            }
          });
          manifestState.loaded = true;
          return manifestState;
        } catch (_) {}
      }
      return manifestState;
    })();
    return manifestState.loadingPromise;
  }

  async function decodeZone(audioCtx, zone) {
    if (zone.buffer) return zone.buffer;
    if (zone.promise) return zone.promise;
    zone.promise = (async () => {
      const urls = [resolveSampleUrl(zone.file)];
      if (global.FXSync && typeof global.FXSync.apiUrlSync === 'function') {
        const alt = global.FXSync.apiUrlSync('/' + zone.file.replace(/^\.?\//, ''));
        if (alt && !urls.includes(alt)) urls.push(alt);
      }
      for (const u of urls) {
        try {
          const resp = await fetch(u);
          if (!resp.ok) continue;
          const ab = await resp.arrayBuffer();
          zone.buffer = await audioCtx.decodeAudioData(ab);
          return zone.buffer;
        } catch (_) {}
      }
      zone.promise = null;
      return null;
    })();
    return zone.promise;
  }

  const MAX_CACHED_INSTRUMENTS = 3;
  const cachedOrder = []; // LRU list of unique entry objects

  function touchCacheEntry(entry) {
    if (!entry) return;
    const idx = cachedOrder.indexOf(entry);
    if (idx >= 0) cachedOrder.splice(idx, 1);
    cachedOrder.push(entry);
    while (cachedOrder.length > MAX_CACHED_INSTRUMENTS) {
      const oldest = cachedOrder.shift();
      if (oldest && oldest !== entry) {
        oldest.zones.forEach((z) => {
          z.buffer = null;
          z.promise = null;
        });
      }
    }
  }

  function clearCache() {
    while (cachedOrder.length) {
      const entry = cachedOrder.pop();
      if (entry && Array.isArray(entry.zones)) {
        entry.zones.forEach((z) => {
          z.buffer = null;
          z.promise = null;
        });
      }
    }
  }

  async function preloadInstrument(audioCtx, instId) {
    await loadManifest();
    const entry = manifestState.instruments.get(instId);
    if (!entry || !entry.zones.length) return false;
    await Promise.all(entry.zones.map((z) => decodeZone(audioCtx, z)));
    const ok = entry.zones.some((z) => Boolean(z.buffer));
    if (ok) touchCacheEntry(entry);
    return ok;
  }

  function isReady(instId) {
    const entry = manifestState.instruments.get(instId);
    return Boolean(entry && entry.zones.some((z) => Boolean(z.buffer)));
  }

  function getInfo(instId) {
    const entry = manifestState.instruments.get(instId);
    if (!entry) return null;
    return {
      id: entry.id,
      name: entry.name,
      zoneCount: entry.zones.length,
      readyCount: entry.zones.filter((z) => Boolean(z.buffer)).length,
      soundfont: manifestState.soundfont
    };
  }

  function pickNearestZone(entry, midi) {
    let best = null;
    let bestDist = Infinity;
    for (const z of entry.zones) {
      if (!z.buffer) continue;
      const dist = Math.abs(midi - z.midi);
      if (dist < bestDist) {
        bestDist = dist;
        best = z;
      }
    }
    return best;
  }

  function playNote(audioCtx, destNode, instId, midi, opts) {
    const entry = manifestState.instruments.get(instId);
    if (!entry) return null;
    const zone = pickNearestZone(entry, midi);
    if (!zone || !zone.buffer) {
      // Disparar carga en segundo plano si aún no se ha descargado
      preloadInstrument(audioCtx, instId).catch(() => {});
      return null;
    }
    touchCacheEntry(entry);

    const o = opts || {};
    const now = audioCtx.currentTime;
    const vel = Math.max(0.08, Math.min(1.0, Number(o.velocity ?? 0.9)));
    const gainScale = (entry.gain || 1.0) * vel * 0.92;
    const rate = Math.pow(2, (midi - zone.midi) / 12);
    const release = Number(o.release ?? entry.release ?? 0.28);

    const src = audioCtx.createBufferSource();
    src.buffer = zone.buffer;
    src.playbackRate.setValueAtTime(rate, now);

    // Filtro dinámico sensible a la velocidad (notas suaves = más cálidas, notas fuertes = más brillantes)
    const dynFilter = audioCtx.createBiquadFilter();
    dynFilter.type = 'lowpass';
    dynFilter.Q.value = 0.5;
    dynFilter.frequency.setValueAtTime(Math.min(20000, 3200 + vel * 16800), now);

    const env = audioCtx.createGain();
    env.gain.setValueAtTime(0.0005, now);
    env.gain.linearRampToValueAtTime(gainScale, now + 0.004);

    src.connect(dynFilter);
    dynFilter.connect(env);
    env.connect(destNode);
    src.start(now);

    if (typeof o.durSec === 'number' && o.durSec > 0) {
      const naturalDur = zone.buffer.duration / Math.max(0.25, rate);
      if (entry.isPerc) {
        // Instrumentos de golpe/pulsación (marimba, piano, guitarra, arpa, xilófono, campana, kalimba):
        // dejar respirar su cola acústica natural y cerrar suavemente si el paso es corto
        const holdEnd = now + Math.min(naturalDur, Math.max(o.durSec, 0.35));
        const rel = Math.max(0.18, release);
        env.gain.setValueAtTime(gainScale, holdEnd);
        env.gain.exponentialRampToValueAtTime(0.0005, holdEnd + rel);
        src.stop(holdEnd + rel + 0.04);
      } else {
        // Instrumentos sostenidos (violín, cello, flauta, sax, trompeta, órgano, strings, pad)
        const holdEnd = now + Math.min(naturalDur - 0.05, Math.max(0.08, o.durSec));
        const rel = Math.max(0.10, release);
        env.gain.setValueAtTime(gainScale, holdEnd);
        env.gain.exponentialRampToValueAtTime(0.0005, holdEnd + rel);
        src.stop(holdEnd + rel + 0.04);
      }
      return { src, env, release };
    }

    return { src, env, release };
  }

  global.FXInstrumentSampler = {
    loadManifest,
    preloadInstrument,
    isReady,
    getInfo,
    playNote,
    clearCache
  };
})(window);
