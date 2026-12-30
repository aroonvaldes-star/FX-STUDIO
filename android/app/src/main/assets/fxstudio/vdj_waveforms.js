/* FX STUDIO 6 DECKS — Motor de Formas de Onda estilo VirtualDJ (Dual Beat-Match + Overview por Deck) */
(function (global) {
  'use strict';

  const DECK_PALETTES = {
    A: { halo: 'rgba(14, 116, 144, 0.42)', body: '#1298d3', core: '#7dd3fc', spike: '#e0f2fe', tick: '#38bdf8' },
    B: { halo: 'rgba(159, 18, 57, 0.42)',  body: '#e54354', core: '#fda4af', spike: '#ffe4e6', tick: '#f43f5e' },
    C: { halo: 'rgba(6, 95, 70, 0.42)',    body: '#10b981', core: '#6ee7b7', spike: '#d1fae5', tick: '#10b981' },
    D: { halo: 'rgba(146, 64, 14, 0.42)',  body: '#f59e0b', core: '#fcd34d', spike: '#fef3c7', tick: '#f59e0b' },
    '5': { halo: 'rgba(107, 33, 168, 0.42)', body: '#a855f7', core: '#d8b4fe', spike: '#f3e8ff', tick: '#a855f7' },
    '6': { halo: 'rgba(154, 52, 18, 0.42)',  body: '#fb923c', core: '#fdba74', spike: '#ffedd5', tick: '#fb923c' }
  };

  function getPalette(letter) {
    return DECK_PALETTES[String(letter || 'A').toUpperCase()] || DECK_PALETTES.A;
  }

  /**
   * Extrae envolvente multicapa (peaks, cores, transients) de un AudioBuffer o mapa de AudioBuffers (5 stems).
   */
  function extractFromAudioBuffer(bufferOrMap, targetBins) {
    const bins = Math.max(256, Math.min(4096, targetBins || 1800));
    let buffers = [];
    if (!bufferOrMap) return null;
    if (typeof bufferOrMap.getChannelData === 'function') {
      buffers = [bufferOrMap];
    } else if (typeof bufferOrMap === 'object') {
      buffers = Object.values(bufferOrMap).filter((b) => b && typeof b.getChannelData === 'function');
    }
    if (!buffers.length) return null;

    let maxLen = 0;
    let sr = 44100;
    buffers.forEach((b) => {
      if (b.length > maxLen) {
        maxLen = b.length;
        sr = b.sampleRate || 44100;
      }
    });
    if (maxLen <= 0) return null;

    const actualBins = Math.min(bins, Math.max(64, Math.floor(maxLen / 32)));
    const step = Math.max(1, Math.floor(maxLen / actualBins));
    const stride = Math.max(1, Math.floor(step / 56));
    const peaks = new Float32Array(actualBins);
    const cores = new Float32Array(actualBins);
    const transients = new Float32Array(actualBins);

    const chanArrays = buffers.map((b) => {
      const ch0 = b.getChannelData(0);
      const ch1 = b.numberOfChannels > 1 ? b.getChannelData(1) : ch0;
      return { ch0, ch1, len: b.length };
    });

    let globalMax = 0.001;
    for (let i = 0; i < actualBins; i++) {
      const start = i * step;
      const end = Math.min(maxLen, start + step);
      let mx = 0;
      let acc = 0;
      let diffAcc = 0;
      let cnt = 0;
      let prev = 0;

      for (let s = start; s < end; s += stride) {
        let sampleSum = 0;
        for (let bIdx = 0; bIdx < chanArrays.length; bIdx++) {
          const ca = chanArrays[bIdx];
          if (s < ca.len) {
            sampleSum += 0.5 * (ca.ch0[s] + ca.ch1[s]);
          }
        }
        const av = sampleSum < 0 ? -sampleSum : sampleSum;
        if (av > mx) mx = av;
        acc += av;
        if (cnt > 0) {
          const df = sampleSum - prev;
          diffAcc += df < 0 ? -df : df;
        }
        prev = sampleSum;
        cnt++;
      }
      cnt = Math.max(1, cnt);
      const pk = Math.min(1.5, mx);
      const avg = Math.min(pk, (acc / cnt) * 1.38);
      const hf = Math.min(pk, (diffAcc / cnt) * 1.9);
      peaks[i] = pk;
      cores[i] = avg;
      transients[i] = hf;
      if (pk > globalMax) globalMax = pk;
    }

    const norm = globalMax > 0.01 ? (0.96 / globalMax) : 1;
    for (let i = 0; i < actualBins; i++) {
      peaks[i] = Math.min(1, peaks[i] * norm);
      cores[i] = Math.min(peaks[i], cores[i] * norm);
      transients[i] = Math.min(peaks[i], transients[i] * norm);
    }

    const duration = maxLen / sr;
    let kickOnsets = null;
    if (bufferOrMap && typeof bufferOrMap === 'object' && typeof bufferOrMap.getChannelData !== 'function' && bufferOrMap.kick) {
      kickOnsets = extractKickEnvelope(bufferOrMap.kick, actualBins);
    }

    return {
      duration,
      bins: actualBins,
      peaks,
      cores,
      transients,
      kickOnsets
    };
  }

  function extractKickEnvelope(kickBuf, bins) {
    if (!kickBuf || typeof kickBuf.getChannelData !== 'function') return null;
    const ch0 = kickBuf.getChannelData(0);
    const len = ch0.length;
    if (!len) return null;
    const env = new Float32Array(bins);
    const step = Math.max(1, Math.floor(len / bins));
    const stride = Math.max(1, Math.floor(step / 32));
    let mxGlobal = 0.001;
    for (let i = 0; i < bins; i++) {
      const start = i * step;
      const end = Math.min(len, start + step);
      let mx = 0;
      for (let s = start; s < end; s += stride) {
        const av = ch0[s] < 0 ? -ch0[s] : ch0[s];
        if (av > mx) mx = av;
      }
      env[i] = mx;
      if (mx > mxGlobal) mxGlobal = mx;
    }
    const g = 1 / mxGlobal;
    for (let i = 0; i < bins; i++) env[i] *= g;
    return env;
  }

  /**
   * Estima la fase del primer beat (beatOffset en segundos dentro de [0, beatSec))
   * buscando el alineamiento que maximiza la energía de bombos/transientes en la rejilla del BPM.
   */
  function estimateBeatOffsetSec(wave, bpm) {
    if (!wave || !wave.peaks || !wave.peaks.length || wave.duration <= 0) return 0;
    const safeBpm = Number(bpm) > 40 ? Number(bpm) : 128;
    const beatSec = 60 / safeBpm;
    if (wave._cachedBeatBpm === safeBpm && typeof wave._cachedBeatOffset === 'number') {
      return wave._cachedBeatOffset;
    }
    const src = wave.kickOnsets || wave.transients || wave.peaks;
    const bins = src.length;
    const dur = wave.duration;
    const maxScanSec = Math.min(dur, Math.max(12, beatSec * 32));
    const phases = 48;
    let bestPhase = 0;
    let bestScore = -1;

    for (let p = 0; p < phases; p++) {
      const offset = (p / phases) * beatSec;
      let score = 0;
      let count = 0;
      for (let t = offset; t < maxScanSec; t += beatSec) {
        const idx = Math.min(bins - 1, Math.max(0, Math.round((t / dur) * bins)));
        const prevIdx = Math.max(0, idx - 1);
        const val = src[idx];
        const rise = Math.max(0, val - src[prevIdx] * 0.65);
        score += val + rise * 0.9;
        count++;
      }
      if (count > 0) score /= count;
      if (score > bestScore) {
        bestScore = score;
        bestPhase = offset;
      }
    }
    wave._cachedBeatBpm = safeBpm;
    wave._cachedBeatOffset = bestPhase;
    return bestPhase;
  }

  function normalizePayload(payload) {
    if (!payload || !payload.peaks || !payload.peaks.length) return null;
    const peaks = Float32Array.from(payload.peaks);
    const cores = payload.cores && payload.cores.length === peaks.length
      ? Float32Array.from(payload.cores)
      : peaks.map((v) => v * 0.62);
    const transients = payload.transients && payload.transients.length === peaks.length
      ? Float32Array.from(payload.transients)
      : peaks.map((v, i) => (i > 0 && v - peaks[i - 1] > 0.18 ? v : v * 0.35));
    return {
      duration: Number(payload.duration) || 180,
      bins: peaks.length,
      peaks,
      cores,
      transients
    };
  }

  /**
   * Genera una onda sintética rítmica realista sincronizada al BPM cuando VirtualDJ está reproduciendo
   * una canción cuya ruta aún no ha sido leída localmente o en canales MIDI/Piano en vivo.
   */
  function createSyntheticBeatWave(bpm, durationSec, seedStr) {
    const dur = Math.max(30, Number(durationSec) || 180);
    const bins = 1600;
    const peaks = new Float32Array(bins);
    const cores = new Float32Array(bins);
    const transients = new Float32Array(bins);
    const beatSec = 60 / Math.max(60, Math.min(200, Number(bpm) || 128));
    let hash = 2166136261;
    const s = String(seedStr || 'vdj');
    for (let i = 0; i < s.length; i++) {
      hash ^= s.charCodeAt(i);
      hash = Math.imul(hash, 16777619);
    }
    for (let i = 0; i < bins; i++) {
      const t = (i / bins) * dur;
      const beatPhase = (t % beatSec) / beatSec;
      const barPhase = (t % (beatSec * 16)) / (beatSec * 16);
      const kick = Math.exp(-beatPhase * 8.5);
      const hat = Math.exp(-(((beatPhase + 0.5) % 1) * 14)) * 0.55;
      const env = barPhase < 0.08 ? 0.55 : (barPhase > 0.88 ? 0.72 : 0.92);
      const pseudo = 0.78 + 0.22 * Math.sin(i * 0.37 + (hash & 255));
      const pk = Math.min(1, (0.36 + 0.56 * kick + 0.22 * hat) * env * pseudo);
      peaks[i] = pk;
      cores[i] = Math.min(pk, pk * (0.52 + 0.28 * pseudo));
      transients[i] = Math.min(pk, kick > 0.55 ? pk * 0.98 : hat * 0.85);
    }
    return { duration: dur, bins, peaks, cores, transients, synthetic: true };
  }

  function resizeCanvasIfNeeded(canvas) {
    const dpr = Math.min(2, window.devicePixelRatio || 1);
    const rect = canvas.getBoundingClientRect();
    const w = Math.max(120, Math.round(rect.width * dpr));
    const h = Math.max(28, Math.round(rect.height * dpr));
    if (canvas.width !== w || canvas.height !== h) {
      canvas.width = w;
      canvas.height = h;
    }
    return { w, h, dpr };
  }

  /**
   * Dibuja una pista desplazándose alrededor del cabezal central dentro de un carril [laneTop..laneTop+laneH],
   * idéntico a la vista de ondas apiladas de VirtualDJ (con rejilla de beats, marcadores de compás 4/4,
   * halo oscuro, cuerpo principal, núcleo claro, picos verticales de bombo/transiente y región de loop).
   */
  function drawScrollingLane(ctx, opts) {
    const {
      w, laneTop, laneH, playheadX,
      wave, curTime, bpm, baseBpm, playbackRate, beatOffset, palette,
      windowSec, loopOn, loopStart, loopLen,
      isTopLane, showBeatMarkers
    } = opts;

    const midY = laneTop + laneH * 0.5;
    const maxAmp = laneH * 0.44;
    const pxPerSec = w / Math.max(2, windowSec);
    // rate convierte segundos reales de pantalla -> segundos del AudioBuffer original
    const safeBpm = Number(bpm) > 40 ? Number(bpm) : 128;
    const safeBaseBpm = Number(baseBpm) > 40 ? Number(baseBpm) : safeBpm;
    const rate = Math.max(0.25, Math.min(4, Number(playbackRate) || (safeBpm / safeBaseBpm) || 1));
    const leftRealDt = -(playheadX / pxPerSec);
    const rightRealDt = (w - playheadX) / pxPerSec;
    const startSec = curTime + leftRealDt * rate;
    const endSec = curTime + rightRealDt * rate;

    // 1. Beatgrid estilo VirtualDJ alineado al tempo real y fase de beat (beatOffset)
    const gridBpm = rate !== 1 ? safeBaseBpm : safeBpm;
    const beatSecBuf = 60 / gridBpm;
    const resolvedOffset = (typeof beatOffset === 'number' && Number.isFinite(beatOffset))
      ? beatOffset
      : (wave ? estimateBeatOffsetSec(wave, gridBpm) : 0);
    const firstBeatIdx = Math.floor((startSec - resolvedOffset) / beatSecBuf) - 1;
    const lastBeatIdx = Math.ceil((endSec - resolvedOffset) / beatSecBuf) + 1;

    for (let b = firstBeatIdx; b <= lastBeatIdx; b++) {
      const bt = resolvedOffset + b * beatSecBuf;
      if (bt < -0.05) continue;
      if (wave && wave.duration > 0 && bt > wave.duration + 0.05) continue;
      const x = Math.round(playheadX + ((bt - curTime) / rate) * pxPerSec) + 0.5;
      if (x < 0 || x > w) continue;

      const isDownbeat = ((b % 4) + 4) % 4 === 0;
      ctx.beginPath();
      ctx.strokeStyle = isDownbeat ? 'rgba(226, 232, 240, 0.24)' : 'rgba(148, 163, 184, 0.10)';
      ctx.lineWidth = isDownbeat ? 1.15 : 1;
      ctx.moveTo(x, laneTop + 2);
      ctx.lineTo(x, laneTop + laneH - 2);
      ctx.stroke();

      if (showBeatMarkers) {
        const markerY = isTopLane ? (laneTop + laneH - 5) : (laneTop + 1);
        if (isDownbeat) {
          ctx.fillStyle = palette.tick;
          ctx.fillRect(x - 2, markerY, 4, 4.5);
        } else {
          ctx.fillStyle = 'rgba(148, 163, 184, 0.45)';
          ctx.fillRect(x - 0.5, markerY + (isTopLane ? 1 : 0), 1, 3.5);
        }
      }
    }

    // 2. Región de Loop activa (barra azulada redondeada estilo VirtualDJ)
    if (loopOn && loopLen > 0.05) {
      const lx1 = playheadX + ((loopStart - curTime) / rate) * pxPerSec;
      const lx2 = playheadX + ((loopStart + loopLen - curTime) / rate) * pxPerSec;
      const rx = Math.max(0, lx1);
      const rw = Math.min(w, lx2) - rx;
      if (rw > 1) {
        ctx.fillStyle = 'rgba(14, 116, 144, 0.22)';
        ctx.fillRect(rx, laneTop + 1, rw, laneH - 2);
        ctx.fillStyle = 'rgba(12, 74, 110, 0.88)';
        ctx.fillRect(rx, laneTop + 1, rw, Math.max(4, laneH * 0.13));
      }
    }

    // Línea base sutil en silencio
    ctx.strokeStyle = 'rgba(148, 163, 184, 0.12)';
    ctx.lineWidth = 1;
    ctx.beginPath();
    ctx.moveTo(0, midY);
    ctx.lineTo(w, midY);
    ctx.stroke();

    if (!wave || !wave.peaks || !wave.peaks.length || wave.duration <= 0) {
      return;
    }

    const dur = wave.duration;
    const bins = wave.peaks.length;
    const stepPx = w > 1200 ? 2 : 1;

    // 3. Capa exterior oscura (halo de graves/cuerpo)
    ctx.fillStyle = palette.halo;
    for (let x = 0; x < w; x += stepPx) {
      const t = curTime + ((x - playheadX) / pxPerSec) * rate;
      if (t < 0 || t > dur) continue;
      const fIdx = (t / dur) * bins;
      const idx = Math.min(bins - 1, Math.max(0, fIdx | 0));
      const amp = wave.peaks[idx] * maxAmp * 1.07;
      if (amp > 0.4) {
        ctx.fillRect(x, midY - amp, stepPx, amp * 2);
      }
    }

    // 4. Cuerpo principal de la forma de onda (color característico del Deck: Cian / Rojo / Esmeralda / Ámbar)
    ctx.fillStyle = palette.body;
    for (let x = 0; x < w; x += stepPx) {
      const t = curTime + ((x - playheadX) / pxPerSec) * rate;
      if (t < 0 || t > dur) continue;
      const idx = Math.min(bins - 1, Math.max(0, ((t / dur) * bins) | 0));
      const amp = wave.peaks[idx] * maxAmp * 0.88;
      if (amp > 0.4) {
        ctx.fillRect(x, midY - amp, stepPx, amp * 2);
      }
    }

    // 5. Núcleo interior brillante (energía RMS / frecuencias medias-altas) + picos verticales en ataques de beat
    ctx.fillStyle = palette.core;
    for (let x = 0; x < w; x += stepPx) {
      const t = curTime + ((x - playheadX) / pxPerSec) * rate;
      if (t < 0 || t > dur) continue;
      const idx = Math.min(bins - 1, Math.max(0, ((t / dur) * bins) | 0));
      const coreAmp = wave.cores[idx] * maxAmp * 0.56;
      if (coreAmp > 0.35) {
        ctx.fillRect(x, midY - coreAmp, stepPx, coreAmp * 2);
      }
    }

    // 6. Líneas verticales afiladas de transiente/kick (idénticas a los golpes verticales claros de VirtualDJ)
    ctx.fillStyle = palette.spike;
    let lastSpikeX = -10;
    for (let x = 0; x < w; x += stepPx) {
      const t = curTime + ((x - playheadX) / pxPerSec) * rate;
      if (t < 0 || t > dur) continue;
      const idx = Math.min(bins - 1, Math.max(0, ((t / dur) * bins) | 0));
      const prevPk = idx > 0 ? wave.peaks[idx - 1] : 0;
      const curPk = wave.peaks[idx];
      const tr = wave.transients[idx];
      if ((curPk - prevPk > 0.20 || (tr > 0.78 && curPk > 0.72)) && x - lastSpikeX >= 5) {
        const spikeH = Math.min(laneH * 0.48, curPk * maxAmp * 1.14);
        ctx.fillRect(x, midY - spikeH, Math.max(1.2, stepPx), spikeH * 2);
        lastSpikeX = x;
      }
    }
  }

  /**
   * Renderiza el visor doble de Beat-Match estilo VirtualDJ (2 ondas paralelas sincronizadas al cabezal central).
   */
  function renderDualBeatVisualizer(canvas, topTrack, bottomTrack, opts) {
    if (!canvas) return;
    const { w, h, dpr } = resizeCanvasIfNeeded(canvas);
    const ctx = canvas.getContext('2d');
    const zoom = Math.max(0.35, Math.min(4, Number(opts?.zoom) || 1));
    const windowSec = 14 / zoom; // ~14 segundos visibles en zoom 1x
    const playheadX = Math.round(w * 0.5) + 0.5;

    // Fondo negro profundo de VirtualDJ (#05070b)
    ctx.fillStyle = '#05070b';
    ctx.fillRect(0, 0, w, h);

    const midBand = Math.max(8 * dpr, Math.round(h * 0.10));
    const laneH = Math.floor((h - midBand) / 2);
    const topLaneY = 0;
    const botLaneY = laneH + midBand;

    // Franja central divisoria para los cuadritos de beatmatching
    ctx.fillStyle = '#080c14';
    ctx.fillRect(0, laneH, w, midBand);

    if (topTrack) {
      drawScrollingLane(ctx, {
        w,
        laneTop: topLaneY,
        laneH,
        playheadX,
        wave: topTrack.wave,
        curTime: topTrack.curTime || 0,
        bpm: topTrack.bpm || 128,
        baseBpm: topTrack.baseBpm || topTrack.bpm || 128,
        playbackRate: topTrack.playbackRate || 1,
        beatOffset: topTrack.beatOffset,
        palette: getPalette(topTrack.letter || 'A'),
        windowSec,
        loopOn: Boolean(topTrack.loopOn),
        loopStart: topTrack.loopStart || 0,
        loopLen: topTrack.loopLen || 0,
        isTopLane: true,
        showBeatMarkers: true
      });
    }

    if (bottomTrack) {
      drawScrollingLane(ctx, {
        w,
        laneTop: botLaneY,
        laneH,
        playheadX,
        wave: bottomTrack.wave,
        curTime: bottomTrack.curTime || 0,
        bpm: bottomTrack.bpm || 128,
        baseBpm: bottomTrack.baseBpm || bottomTrack.bpm || 128,
        playbackRate: bottomTrack.playbackRate || 1,
        beatOffset: bottomTrack.beatOffset,
        palette: getPalette(bottomTrack.letter || 'B'),
        windowSec,
        loopOn: Boolean(bottomTrack.loopOn),
        loopStart: bottomTrack.loopStart || 0,
        loopLen: bottomTrack.loopLen || 0,
        isTopLane: false,
        showBeatMarkers: true
      });
    }

    // Etiquetas flotantes discretas de Deck a la izquierda
    ctx.font = `900 ${Math.round(10 * dpr)}px ui-monospace, SFMono-Regular, Menlo, monospace`;
    if (topTrack) {
      const pTop = getPalette(topTrack.letter || 'A');
      ctx.fillStyle = 'rgba(5, 7, 11, 0.78)';
      ctx.fillRect(6 * dpr, 5 * dpr, 210 * dpr, 16 * dpr);
      ctx.fillStyle = pTop.core;
      const lblA = `DECK ${topTrack.letter} · ${(topTrack.bpm || 0).toFixed(1)} BPM · ${(topTrack.title || '').slice(0, 22)}`;
      ctx.fillText(lblA, 10 * dpr, 16 * dpr);
    }
    if (bottomTrack) {
      const pBot = getPalette(bottomTrack.letter || 'B');
      ctx.fillStyle = 'rgba(5, 7, 11, 0.78)';
      ctx.fillRect(6 * dpr, botLaneY + 5 * dpr, 210 * dpr, 16 * dpr);
      ctx.fillStyle = pBot.core;
      const lblB = `DECK ${bottomTrack.letter} · ${(bottomTrack.bpm || 0).toFixed(1)} BPM · ${(bottomTrack.title || '').slice(0, 22)}`;
      ctx.fillText(lblB, 10 * dpr, botLaneY + 16 * dpr);
    }

    // Línea blanca vertical central (Playhead fijo de VirtualDJ + triángulo indicador central)
    ctx.strokeStyle = 'rgba(248, 250, 252, 0.92)';
    ctx.lineWidth = Math.max(1.2, 1.3 * dpr);
    ctx.beginPath();
    ctx.moveTo(playheadX, 0);
    ctx.lineTo(playheadX, h);
    ctx.stroke();

    const triY = laneH + midBand * 0.5;
    const triSz = 4.5 * dpr;
    ctx.fillStyle = '#e2e8f0';
    ctx.beginPath();
    ctx.moveTo(playheadX - triSz, triY - triSz * 0.7);
    ctx.lineTo(playheadX + triSz, triY - triSz * 0.7);
    ctx.lineTo(playheadX, triY + triSz * 0.9);
    ctx.closePath();
    ctx.fill();
  }

  /**
   * Renderiza la barra de onda completa (Overview / Seek Strip) dentro de cada tarjeta de Deck,
   * mostrando la canción entera con la parte reproducida iluminada y clic para saltar (needle-drop).
   */
  function renderDeckOverviewStrip(canvas, track) {
    if (!canvas) return;
    const { w, h, dpr } = resizeCanvasIfNeeded(canvas);
    const ctx = canvas.getContext('2d');
    const palette = getPalette(track?.letter || 'A');

    ctx.fillStyle = '#05070b';
    ctx.fillRect(0, 0, w, h);

    const midY = h * 0.5;
    const maxAmp = h * 0.44;
    const wave = track?.wave;
    const dur = Math.max(0.01, Number(track?.duration || wave?.duration || 0));
    const cur = Math.max(0, Math.min(dur, Number(track?.curTime || 0)));
    const progressX = dur > 0 ? Math.round((cur / dur) * w) : 0;

    if (!wave || !wave.peaks || !wave.peaks.length) {
      ctx.strokeStyle = 'rgba(148, 163, 184, 0.16)';
      ctx.beginPath();
      ctx.moveTo(0, midY);
      ctx.lineTo(w, midY);
      ctx.stroke();
      ctx.fillStyle = 'rgba(148, 163, 184, 0.55)';
      ctx.font = `600 ${Math.round(10 * dpr)}px system-ui, sans-serif`;
      ctx.fillText('Carga un audio (📂 Audio / Demucs) o reproduce en VirtualDJ para ver la onda', 10 * dpr, midY + 3.5 * dpr);
      return;
    }

    const bins = wave.peaks.length;
    const stepPx = 2;
    for (let x = 0; x < w; x += stepPx) {
      const idx = Math.min(bins - 1, Math.floor((x / w) * bins));
      const played = x <= progressX;
      const pk = wave.peaks[idx] * maxAmp;
      const cr = wave.cores[idx] * maxAmp * 0.58;

      ctx.globalAlpha = played ? 0.42 : 0.92;
      ctx.fillStyle = palette.body;
      if (pk > 0.35) ctx.fillRect(x, midY - pk, stepPx - 0.3, pk * 2);

      ctx.fillStyle = palette.core;
      if (cr > 0.3) ctx.fillRect(x, midY - cr, stepPx - 0.3, cr * 2);
    }
    ctx.globalAlpha = 1;

    // Región de Loop si está activa
    if (track.loopOn && track.loopLen > 0.05 && dur > 0) {
      const lx = (track.loopStart / dur) * w;
      const lw = Math.max(3, (track.loopLen / dur) * w);
      ctx.fillStyle = 'rgba(56, 189, 248, 0.25)';
      ctx.fillRect(lx, 0, lw, h);
    }

    // Aguja de posición actual
    ctx.fillStyle = '#f8fafc';
    ctx.fillRect(Math.max(0, progressX - 1), 0, Math.max(2, 1.8 * dpr), h);
  }

  global.VDJWaveforms = {
    DECK_PALETTES,
    getPalette,
    extractFromAudioBuffer,
    estimateBeatOffsetSec,
    normalizePayload,
    createSyntheticBeatWave,
    renderDualBeatVisualizer,
    renderDeckOverviewStrip
  };
})(window);
