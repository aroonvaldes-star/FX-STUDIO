/**
 * PADMASTER — Consola Sampler 8×8 estilo AKAI Professional Force para VirtualDJ
 * Incluye:
 *  - Soporte nativo de archivos .vdjstems (5 pistas: Voz, Melodía, Bajo, Kick, HiHat) y .vdjsample
 *  - Pausa / Continuar real con aguja de reproducción exacta (por Pad y Global)
 *  - Editor sencillo con recorte arrastrable sobre la onda + Pad de Efectos X/Y en vivo al lado
 */
(() => {
  const PM_STORAGE_KEY = 'vdj_padmaster_akai_v2';
  const LEGACY_PM_KEY = 'vdj_padmaster_akai_v1';

  const AKAI_COLORS = [
    { id: 'red', label: 'Rojo Fuego', hex: '#ff3b30' },
    { id: 'orange', label: 'Naranja Ámbar', hex: '#ff8811' },
    { id: 'yellow', label: 'Amarillo Solar', hex: '#ffd60a' },
    { id: 'lime', label: 'Verde Neón', hex: '#32d74b' },
    { id: 'emerald', label: 'Esmeralda', hex: '#10b981' },
    { id: 'cyan', label: 'Cian Hielo', hex: '#00d4ff' },
    { id: 'blue', label: 'Azul Eléctrico', hex: '#3b82f6' },
    { id: 'violet', label: 'Violeta', hex: '#8b5cf6' },
    { id: 'magenta', label: 'Magenta', hex: '#ec4899' },
    { id: 'coral', label: 'Coral', hex: '#fb7185' },
    { id: 'amber', label: 'Oro', hex: '#f59e0b' },
    { id: 'white', label: 'Blanco Puro', hex: '#e2e8f0' }
  ];

  const STEM_PARTS = [
    { id: 'vocal', label: '🎤 VOZ', short: 'VOZ', color: '#ec4899' },
    { id: 'instruments', label: '🎹 MELODÍA', short: 'INST', color: '#00d4ff' },
    { id: 'bass', label: '🎸 BAJO', short: 'BASS', color: '#ff3b30' },
    { id: 'drums', label: '🥁 BATERÍA', short: 'DRUM', color: '#ffd60a' },
    { id: 'kick', label: '💥 KICK', short: 'KICK', color: '#ff8811' },
    { id: 'hihat', label: '✨ HIHAT', short: 'HAT', color: '#32d74b' },
    { id: 'full', label: '💿 COMPLETA', short: 'FULL', color: '#e2e8f0' }
  ];

  const PAD_FX_MODES = [
    { id: 'filter_echo', label: '🌊 Filtro + Eco', xName: 'Filtro LPF/HPF', yName: 'Eco Rítmico' },
    { id: 'reverb_filter', label: '🌌 Reverb + Filtro', xName: 'Filtro LPF/HPF', yName: 'Reverb Espacial' },
    { id: 'crush_filter', label: '🔥 Drive + Filtro', xName: 'Filtro Resonante', yName: 'Saturación / Crush' },
    { id: 'jet_echo', label: '🌀 Jet + Eco', xName: 'Barrido Jet', yName: 'Eco / Cola' }
  ];

  const QUANTIZE_OPTIONS = [
    { id: 'none', num: '1', label: 'INSTANT', beats: 0, color: '#22c55e' },
    { id: '8bars', num: '2', label: '8 BARS', beats: 32, color: '#7c3aed' },
    { id: '4bars', num: '3', label: '4 BARS', beats: 16, color: '#14b8a6' },
    { id: '2bars', num: '4', label: '2 BARS', beats: 8, color: '#d946ef' },
    { id: '1bar', num: '5', label: '1 BAR', beats: 4, color: '#06b6d4' },
    { id: '1_4', num: '6', label: '1/4', beats: 1, color: '#94a3b8' },
    { id: '1_8', num: '7', label: '1/8', beats: 0.5, color: '#94a3b8' },
    { id: '1_16', num: '8', label: '1/16', beats: 0.25, color: '#94a3b8' }
  ];

  const SYNTH_KIT = [
    { id: 'kick909', name: 'Kick 909 Club', color: '#e2e8f0', choke: 0, mode: 'trigger' },
    { id: 'sub808', name: '808 Sub Boom', color: '#e2e8f0', choke: 0, mode: 'trigger' },
    { id: 'snare', name: 'Snare Punch', color: '#e2e8f0', choke: 0, mode: 'trigger' },
    { id: 'clap', name: 'Clap Arena', color: '#e2e8f0', choke: 0, mode: 'trigger' },
    { id: 'hat_closed', name: 'HiHat Closed', color: '#38bdf8', choke: 1, mode: 'trigger' },
    { id: 'hat_open', name: 'HiHat Open', color: '#38bdf8', choke: 1, mode: 'trigger' },
    { id: 'crash', name: 'Crash Shimmer', color: '#ffd60a', choke: 0, mode: 'trigger' },
    { id: 'tom_low', name: 'Tom Tribal', color: '#ff8811', choke: 0, mode: 'trigger' },
    { id: 'airhorn', name: 'DJ Airhorn', color: '#ff3b30', choke: 0, mode: 'hold' },
    { id: 'siren', name: 'Dub Siren', color: '#ff8811', choke: 0, mode: 'hold' },
    { id: 'laser', name: 'Laser Zap', color: '#32d74b', choke: 0, mode: 'trigger' },
    { id: 'riser', name: 'White Riser', color: '#00d4ff', choke: 0, mode: 'hold' },
    { id: 'impact', name: 'Sub Impact', color: '#8b5cf6', choke: 0, mode: 'trigger' },
    { id: 'rewind', name: 'Vinyl Spin', color: '#ec4899', choke: 0, mode: 'trigger' },
    { id: 'chord', name: 'Future Chord', color: '#10b981', choke: 0, mode: 'trigger' },
    { id: 'acid', name: 'Acid 303 Stab', color: '#ffd60a', choke: 0, mode: 'stutter' }
  ];

  const KEY_BINDINGS = [
    'Digit1', 'Digit2', 'Digit3', 'Digit4', 'Digit5', 'Digit6', 'Digit7', 'Digit8',
    'KeyQ', 'KeyW', 'KeyE', 'KeyR', 'KeyT', 'KeyY', 'KeyU', 'KeyI',
    'KeyA', 'KeyS', 'KeyD', 'KeyF', 'KeyG', 'KeyH', 'KeyJ', 'KeyK',
    'KeyZ', 'KeyX', 'KeyC', 'KeyV', 'KeyB', 'KeyN', 'KeyM', 'Comma'
  ];

  function defaultRowColor(row) {
    const map = ['#ff3b30', '#ff8811', '#ffd60a', '#00d4ff', '#e2e8f0', '#32d74b', '#8b5cf6', '#ec4899'];
    return map[row % map.length];
  }

  function createDefaultPadFx() {
    return {
      enabled: false,
      mode: 'filter_echo',
      x: 0.5,       // 0.5 = filtro neutro (12h)
      y: 0.0,       // 0 = sin envío
      filter: 0.5,  // 0..0.5 LPF, 0.5 off, 0.5..1 HPF
      echo: 0.0,    // 0..1
      reverb: 0.0,  // 0..1
      drive: 0.0    // 0..1
    };
  }

  function createEmptyPad(idx) {
    const row = Math.floor(idx / 8);
    return {
      id: idx,
      name: '',
      color: defaultRowColor(row),
      sourceType: 'empty', // 'empty' | 'url' | 'synth' | 'vdj_only'
      sampleId: '',
      sampleUrl: '',
      stemBaseId: '',
      stemBaseUrl: '',
      stemTrackName: '',
      stemPart: 'vocal',
      synthId: '',
      vdjBank: '',
      vdjSlot: 0,
      launchMode: 'default', // 'default' | 'trigger' | 'hold' | 'loop' | 'stutter'
      gain: 0.92,
      pitch: 0,
      trimStart: 0.0,
      trimEnd: 1.0,
      reverse: false,
      chokeGroup: 0,
      xfaderBus: 'THRU',
      muted: false,
      solo: false,
      fx: createDefaultPadFx()
    };
  }

  function createInitialPadmasterState() {
    const pads = Array.from({ length: 64 }, (_, i) => createEmptyPad(i));
    SYNTH_KIT.forEach((sk, kIdx) => {
      const pIdx = 32 + kIdx;
      pads[pIdx] = {
        ...pads[pIdx],
        name: sk.name,
        color: sk.color,
        sourceType: 'synth',
        synthId: sk.id,
        chokeGroup: sk.choke,
        launchMode: sk.mode === 'trigger' ? 'default' : sk.mode
      };
    });

    return {
      initializedFromVdj: false,
      engineMode: 'dual',
      alsoMonitorLocalInDual: false,
      globalLaunchMode: 'trigger',
      quantize: 'none',
      leftToolMode: 'launch',
      selectedPad: 0,
      keyboardEnabled: false,
      keyboardBankOffset: 0,
      manualBpm: 128.0,
      bpmSyncEnabled: false,
      punchSyncEnabled: false,
      xfader: 0.5,
      macros: {
        masterVol: 0.88,
        filter: 0.5,
        resonance: 0.18,
        globalPitch: 0.5,
        echoSend: 0.0,
        reverbSend: 0.12
      },
      sceneNames: [
        'FILA 1 · VDJ BANK A', 'FILA 2 · VDJ BANK B',
        'FILA 3 · 808 PACK A', 'FILA 4 · 808 PACK B',
        'FILA 5 · DRUMS', 'FILA 6 · FX & SYNTH',
        'FILA 7 · STEMS A', 'FILA 8 · STEMS B'
      ],
      pads
    };
  }

  function normalizePadmasterState(raw) {
    const base = createInitialPadmasterState();
    if (!raw || typeof raw !== 'object') return base;
    base.initializedFromVdj = Boolean(raw.initializedFromVdj);
    if (['dual', 'vdj', 'local'].includes(raw.engineMode)) base.engineMode = raw.engineMode;
    base.alsoMonitorLocalInDual = Boolean(raw.alsoMonitorLocalInDual);
    if (['trigger', 'hold', 'loop', 'stutter'].includes(raw.globalLaunchMode)) base.globalLaunchMode = raw.globalLaunchMode;
    if (QUANTIZE_OPTIONS.some(q => q.id === raw.quantize)) base.quantize = raw.quantize;
    base.selectedPad = Number.isInteger(raw.selectedPad) ? Math.max(0, Math.min(63, raw.selectedPad)) : 0;
    base.keyboardEnabled = Boolean(raw.keyboardEnabled);
    base.keyboardBankOffset = raw.keyboardBankOffset === 32 ? 32 : 0;
    base.manualBpm = typeof raw.manualBpm === 'number' ? Math.max(60, Math.min(200, raw.manualBpm)) : 128;
    base.xfader = typeof raw.xfader === 'number' ? Math.max(0, Math.min(1, raw.xfader)) : 0.5;

    if (raw.macros && typeof raw.macros === 'object') {
      Object.keys(base.macros).forEach(k => {
        if (typeof raw.macros[k] === 'number') base.macros[k] = Math.max(0, Math.min(1, raw.macros[k]));
      });
    }
    if (Array.isArray(raw.pads) && raw.pads.length === 64) {
      base.pads = raw.pads.map((p, i) => {
        const def = createEmptyPad(i);
        if (!p || typeof p !== 'object') return def;
        const fxRaw = p.fx && typeof p.fx === 'object' ? p.fx : {};
        return {
          ...def,
          id: i,
          name: String(p.name || ''),
          color: String(p.color || def.color),
          sourceType: ['empty', 'url', 'synth', 'vdj_only'].includes(p.sourceType) ? p.sourceType : 'empty',
          sampleId: String(p.sampleId || ''),
          sampleUrl: String(p.sampleUrl || ''),
          stemBaseId: String(p.stemBaseId || ''),
          stemBaseUrl: String(p.stemBaseUrl || ''),
          stemTrackName: String(p.stemTrackName || ''),
          stemPart: String(p.stemPart || 'vocal'),
          synthId: String(p.synthId || ''),
          vdjBank: String(p.vdjBank || ''),
          vdjSlot: Number.isInteger(p.vdjSlot) ? p.vdjSlot : 0,
          launchMode: ['default', 'trigger', 'hold', 'loop', 'stutter'].includes(p.launchMode) ? p.launchMode : 'default',
          gain: typeof p.gain === 'number' ? Math.max(0, Math.min(1.5, p.gain)) : 0.92,
          pitch: typeof p.pitch === 'number' ? Math.max(-12, Math.min(12, p.pitch)) : 0,
          trimStart: typeof p.trimStart === 'number' ? Math.max(0, Math.min(0.95, p.trimStart)) : 0,
          trimEnd: typeof p.trimEnd === 'number' ? Math.max(0.03, Math.min(1, p.trimEnd)) : 1,
          reverse: Boolean(p.reverse),
          chokeGroup: Number.isInteger(p.chokeGroup) ? Math.max(0, Math.min(4, p.chokeGroup)) : 0,
          xfaderBus: ['THRU', 'A', 'B'].includes(p.xfaderBus) ? p.xfaderBus : 'THRU',
          muted: Boolean(p.muted),
          solo: Boolean(p.solo),
          fx: {
            enabled: Boolean(fxRaw.enabled),
            mode: PAD_FX_MODES.some(m => m.id === fxRaw.mode) ? fxRaw.mode : 'filter_echo',
            x: typeof fxRaw.x === 'number' ? Math.max(0, Math.min(1, fxRaw.x)) : 0.5,
            y: typeof fxRaw.y === 'number' ? Math.max(0, Math.min(1, fxRaw.y)) : 0.0,
            filter: typeof fxRaw.filter === 'number' ? Math.max(0, Math.min(1, fxRaw.filter)) : 0.5,
            echo: typeof fxRaw.echo === 'number' ? Math.max(0, Math.min(1, fxRaw.echo)) : 0.0,
            reverb: typeof fxRaw.reverb === 'number' ? Math.max(0, Math.min(1, fxRaw.reverb)) : 0.0,
            drive: typeof fxRaw.drive === 'number' ? Math.max(0, Math.min(1, fxRaw.drive)) : 0.0
          }
        };
      });
    }
    return base;
  }

  function loadLocalPmState() {
    try {
      const raw = localStorage.getItem(PM_STORAGE_KEY) || localStorage.getItem(LEGACY_PM_KEY);
      if (!raw) return createInitialPadmasterState();
      return normalizePadmasterState(JSON.parse(raw));
    } catch (_) {
      return createInitialPadmasterState();
    }
  }

  let pmState = loadLocalPmState();
  let discoveredSamples = [];
  let discoveredStems = [];
  let discoveredBanks = [];
  let copySourcePadIdx = null;
  let lastSyncedVdjBank = '';
  let catalogTab = 'stems'; // 'stems' | 'samples' | 'synth'

  // =========================================================================
  // MOTOR WEBAUDIO DE 64 PADS + CADENA DE EFECTOS POR PAD + PAUSA EXACTA
  // =========================================================================
  let pmAudioCtx = null;
  let pmBus = null;
  const decodedBufferCache = new Map();
  const reversedBufferCache = new Map();
  const loadingPromises = new Map();

  // Voces activas y voces en PAUSA exacta (guarda posición en segundos dentro del buffer)
  const activeVoices = new Map(); // padIdx -> voiceObj
  const pausedPositions = new Map(); // padIdx -> { offsetSec, wasLoop }
  const queuedTimers = new Map();
  const tapTimes = [];

  function ensureAudioEngine() {
    if (pmAudioCtx && pmBus) {
      if (pmAudioCtx.state === 'suspended') pmAudioCtx.resume().catch(() => {});
      return pmAudioCtx;
    }
    const AC = window.AudioContext || window.webkitAudioContext;
    if (!AC) return null;
    pmAudioCtx = new AC();

    const busASum = pmAudioCtx.createGain();
    const busBSum = pmAudioCtx.createGain();
    const busThruSum = pmAudioCtx.createGain();
    const preFxMix = pmAudioCtx.createGain();

    busASum.connect(preFxMix);
    busBSum.connect(preFxMix);
    busThruSum.connect(preFxMix);

    const djFilter = pmAudioCtx.createBiquadFilter();
    djFilter.type = 'lowpass';
    djFilter.frequency.value = 20000;
    djFilter.Q.value = 1.0;

    // Bus compartido de Eco y Reverb (usado tanto por perillas globales como por envíos individuales de cada Pad)
    const sharedEchoIn = pmAudioCtx.createGain();
    const echoDelay = pmAudioCtx.createDelay(2.0);
    echoDelay.delayTime.value = 0.375;
    const echoFeedback = pmAudioCtx.createGain();
    echoFeedback.gain.value = 0.44;
    const echoTone = pmAudioCtx.createBiquadFilter();
    echoTone.type = 'bandpass';
    echoTone.frequency.value = 1450;
    echoTone.Q.value = 0.75;

    const sharedReverbIn = pmAudioCtx.createGain();
    const convolver = pmAudioCtx.createConvolver();
    convolver.buffer = buildReverbImpulse(pmAudioCtx, 2.2, 2.5);

    const globalEchoSend = pmAudioCtx.createGain();
    globalEchoSend.gain.value = 0;
    const globalReverbSend = pmAudioCtx.createGain();
    globalReverbSend.gain.value = 0.12;

    const compressor = pmAudioCtx.createDynamicsCompressor();
    compressor.threshold.value = -6;
    compressor.knee.value = 8;
    compressor.ratio.value = 6;
    compressor.attack.value = 0.003;
    compressor.release.value = 0.12;

    const masterGain = pmAudioCtx.createGain();
    masterGain.gain.value = pmState.macros.masterVol;

    preFxMix.connect(djFilter);
    djFilter.connect(compressor);

    djFilter.connect(globalEchoSend);
    globalEchoSend.connect(sharedEchoIn);

    sharedEchoIn.connect(echoDelay);
    echoDelay.connect(echoTone);
    echoTone.connect(echoFeedback);
    echoFeedback.connect(echoDelay);
    echoFilterConnect(echoTone, compressor);

    djFilter.connect(globalReverbSend);
    globalReverbSend.connect(sharedReverbIn);
    sharedReverbIn.connect(convolver);
    convolver.connect(compressor);

    compressor.connect(masterGain);
    masterGain.connect(pmAudioCtx.destination);

    pmBus = {
      busASum,
      busBSum,
      busThruSum,
      djFilter,
      echoDelay,
      globalEchoSend,
      globalReverbSend,
      sharedEchoIn,
      sharedReverbIn,
      masterGain
    };

    applyAudioBusMacros();
    return pmAudioCtx;
  }

  function echoFilterConnect(nodeA, nodeB) {
    nodeA.connect(nodeB);
  }

  function buildReverbImpulse(ctx, seconds, decay) {
    const rate = ctx.sampleRate;
    const length = Math.floor(rate * seconds);
    const impulse = ctx.createBuffer(2, length, rate);
    for (let ch = 0; ch < 2; ch++) {
      const data = impulse.getChannelData(ch);
      for (let i = 0; i < length; i++) {
        data[i] = (Math.random() * 2 - 1) * Math.pow(1 - i / length, decay);
      }
    }
    return impulse;
  }

  function makeDistortionCurve(amount) {
    const k = Math.max(0, amount) * 110;
    const n = 512;
    const curve = new Float32Array(n);
    if (k < 1) {
      for (let i = 0; i < n; i++) curve[i] = (i * 2) / n - 1;
      return curve;
    }
    for (let i = 0; i < n; i++) {
      const x = (i * 2) / n - 1;
      curve[i] = ((3 + k) * x * 20 * (Math.PI / 180)) / (Math.PI + k * Math.abs(x));
    }
    return curve;
  }

  function getReversedBuffer(ctx, buf, cacheKey) {
    if (reversedBufferCache.has(cacheKey)) return reversedBufferCache.get(cacheKey);
    const rev = ctx.createBuffer(buf.numberOfChannels, buf.length, buf.sampleRate);
    for (let ch = 0; ch < buf.numberOfChannels; ch++) {
      const src = buf.getChannelData(ch);
      const dst = rev.getChannelData(ch);
      for (let i = 0, n = src.length; i < n; i++) {
        dst[i] = src[n - 1 - i];
      }
    }
    reversedBufferCache.set(cacheKey, rev);
    return rev;
  }

  // Sintetizador integrado de baterías y FX
  function buildSynthBuffer(ctx, synthId) {
    const cacheKey = `synth::${synthId}`;
    if (decodedBufferCache.has(cacheKey)) return decodedBufferCache.get(cacheKey);

    const sr = ctx.sampleRate;
    const durations = {
      kick909: 0.42, sub808: 0.95, snare: 0.28, clap: 0.30,
      hat_closed: 0.09, hat_open: 0.38, crash: 1.35, tom_low: 0.36,
      airhorn: 0.72, siren: 0.85, laser: 0.32, riser: 1.5,
      impact: 1.25, rewind: 0.65, chord: 0.62, acid: 0.26
    };
    const dur = durations[synthId] || 0.35;
    const len = Math.floor(sr * dur);
    const buf = ctx.createBuffer(2, len, sr);
    const L = buf.getChannelData(0);
    const R = buf.getChannelData(1);

    let phase = 0, phase2 = 0, phase3 = 0;
    for (let i = 0; i < len; i++) {
      const t = i / sr;
      let sL = 0, sR = 0;
      if (synthId === 'kick909') {
        const f = 52 + 135 * Math.exp(-t * 34);
        phase += (2 * Math.PI * f) / sr;
        sL = sR = Math.tanh(Math.sin(phase) * 1.65) * Math.exp(-t * 6.8) * 0.95 + Math.exp(-t * 140) * (Math.random() * 0.4);
      } else if (synthId === 'sub808') {
        const f = 38 + 90 * Math.exp(-t * 28);
        phase += (2 * Math.PI * f) / sr;
        sL = sR = Math.tanh(Math.sin(phase) * 1.45) * Math.exp(-t * 2.4);
      } else if (synthId === 'snare') {
        const f = 185 + 95 * Math.exp(-t * 40);
        phase += (2 * Math.PI * f) / sr;
        const tone = Math.sin(phase) * Math.exp(-t * 18) * 0.55;
        sL = tone + (Math.random() * 2 - 1) * Math.exp(-t * 12) * 0.78;
        sR = tone + (Math.random() * 2 - 1) * Math.exp(-t * 12) * 0.78;
      } else if (synthId === 'clap') {
        const b = (t < 0.012 || (t > 0.018 && t < 0.030) || (t > 0.036 && t < 0.048)) ? 0.95 : Math.exp(-Math.max(0, t - 0.048) * 13) * 0.75;
        sL = (Math.random() * 2 - 1) * b;
        sR = (Math.random() * 2 - 1) * b;
      } else if (synthId === 'hat_closed' || synthId === 'hat_open') {
        const dec = synthId === 'hat_closed' ? 48 : 8.5;
        const m = Math.sin(2 * Math.PI * 6310 * t) * 0.3 + Math.sin(2 * Math.PI * 8430 * t) * 0.3 + (Math.random() * 2 - 1) * 0.65;
        sL = m * Math.exp(-t * dec);
        sR = -m * Math.exp(-t * dec) * 0.92;
      } else if (synthId === 'crash') {
        const m = (Math.random() * 2 - 1) * 0.7 + Math.sin(2 * Math.PI * 5240 * t) * 0.22;
        sL = m * Math.exp(-t * 2.6);
        sR = ((Math.random() * 2 - 1) * 0.7 + Math.sin(2 * Math.PI * 5265 * t) * 0.22) * Math.exp(-t * 2.6);
      } else if (synthId === 'tom_low') {
        const f = 92 + 75 * Math.exp(-t * 20);
        phase += (2 * Math.PI * f) / sr;
        sL = sR = Math.sin(phase) * Math.exp(-t * 8.2) * 0.95;
      } else if (synthId === 'airhorn') {
        const f1 = 392 * (1 - 0.06 * Math.exp(-t * 22));
        phase += f1 / sr; phase2 += (f1 * 1.2599) / sr; phase3 += (f1 * 1.4983) / sr;
        const saw = ((phase % 1) * 2 - 1) * 0.42 + ((phase2 % 1) * 2 - 1) * 0.34 + ((phase3 % 1) * 2 - 1) * 0.28;
        const env = Math.min(1, t * 50) * Math.exp(-Math.max(0, t - 0.45) * 7);
        sL = Math.tanh(saw * 1.8) * env * 0.75; sR = Math.tanh((saw + 0.06) * 1.8) * env * 0.75;
      } else if (synthId === 'siren') {
        const f = 580 + 260 * Math.sin(2 * Math.PI * 4.5 * t);
        phase += (2 * Math.PI * f) / sr;
        sL = sR = (Math.sin(phase) > 0 ? 0.55 : -0.55) * Math.exp(-t * 1.2);
      } else if (synthId === 'laser') {
        const f = 1900 * Math.exp(-t * 12) + 80;
        phase += (2 * Math.PI * f) / sr;
        sL = sR = Math.sin(phase) * Math.exp(-t * 6.5) * 0.85;
      } else if (synthId === 'riser') {
        const sweep = 0.15 + 0.85 * (t / dur);
        phase += (2 * Math.PI * (220 + 1800 * Math.pow(t / dur, 2))) / sr;
        sL = ((Math.random() * 2 - 1) * 0.55 + Math.sin(phase) * 0.35) * sweep;
        sR = ((Math.random() * 2 - 1) * 0.55 + Math.cos(phase) * 0.35) * sweep;
      } else if (synthId === 'impact') {
        const f = 34 + 110 * Math.exp(-t * 16);
        phase += (2 * Math.PI * f) / sr;
        const boom = Math.tanh(Math.sin(phase) * 1.9) * Math.exp(-t * 2.2);
        const tail = (Math.random() * 2 - 1) * Math.exp(-t * 3.8) * 0.45;
        sL = boom + tail; sR = boom - tail;
      } else if (synthId === 'rewind') {
        const f = 180 + 1400 * Math.pow(1 - t / dur, 1.5);
        phase += (2 * Math.PI * f) / sr;
        sL = sR = (Math.sin(phase) * 0.55 + (Math.random() * 2 - 1) * 0.25) * Math.sin(Math.PI * (t / dur));
      } else if (synthId === 'chord') {
        const freqs = [220, 261.63, 329.63, 392.0, 493.88];
        let s = 0;
        for (let n = 0; n < freqs.length; n++) s += (((t * freqs[n]) % 1) * 2 - 1) * 0.18;
        const env = Math.min(1, t * 90) * Math.exp(-t * 4.5);
        sL = Math.tanh(s * 1.7) * env; sR = Math.tanh(s * 1.65) * env * 0.96;
      } else if (synthId === 'acid') {
        const f = 110 + 220 * Math.exp(-t * 16);
        phase += f / sr;
        sL = sR = Math.tanh(((phase % 1) * 2 - 1) * 2.4) * Math.exp(-t * 9.5) * 0.8;
      }
      L[i] = sL; R[i] = sR;
    }

    decodedBufferCache.set(cacheKey, buf);
    return buf;
  }

  // Soporta decodificar .vdjsample crudo también en el cliente si lo arrastran directo
  function stripVdjsampleHeaderClient(arrayBuf) {
    const u8 = new Uint8Array(arrayBuf);
    if (u8.length > 16 && u8[0] === 0x56 && u8[1] === 0x44 && u8[2] === 0x4a && u8[3] === 0x00) {
      const lim = Math.min(4096, u8.length - 4);
      for (let i = 4; i < lim; i++) {
        // 'OggS' o 'RIFF'
        if ((u8[i] === 0x4f && u8[i + 1] === 0x67 && u8[i + 2] === 0x67 && u8[i + 3] === 0x53) ||
            (u8[i] === 0x52 && u8[i + 1] === 0x49 && u8[i + 2] === 0x46 && u8[i + 3] === 0x46)) {
          return arrayBuf.slice(i);
        }
      }
    }
    return arrayBuf;
  }

  async function resolvePadBuffer(pad) {
    const ctx = ensureAudioEngine();
    if (!ctx) return null;
    let rawBuf = null;
    let key = '';

    if (pad.sourceType === 'synth' && pad.synthId) {
      key = `synth::${pad.synthId}`;
      rawBuf = buildSynthBuffer(ctx, pad.synthId);
    } else if (pad.sourceType === 'url' && pad.sampleUrl) {
      key = pad.sampleId || pad.sampleUrl;
      if (decodedBufferCache.has(key)) {
        rawBuf = decodedBufferCache.get(key);
      } else if (loadingPromises.has(key)) {
        rawBuf = await loadingPromises.get(key);
      } else {
        const p = (async () => {
          try {
            const resp = await fetch(pad.sampleUrl);
            if (!resp.ok) throw new Error(`HTTP ${resp.status}`);
            const arr = stripVdjsampleHeaderClient(await resp.arrayBuffer());
            const audioBuf = await ctx.decodeAudioData(arr);
            decodedBufferCache.set(key, audioBuf);
            return audioBuf;
          } catch (_) {
            return null;
          } finally {
            loadingPromises.delete(key);
          }
        })();
        loadingPromises.set(key, p);
        rawBuf = await p;
      }
    }

    if (rawBuf && pad.reverse) {
      return getReversedBuffer(ctx, rawBuf, `${key}::rev`);
    }
    return rawBuf;
  }

  function applyAudioBusMacros() {
    if (!pmAudioCtx || !pmBus) return;
    const now = pmAudioCtx.currentTime;
    pmBus.masterGain.gain.setTargetAtTime(pmState.macros.masterVol * 1.15, now, 0.02);

    const xf = pmState.xfader;
    pmBus.busASum.gain.setTargetAtTime(Math.cos(xf * 0.5 * Math.PI), now, 0.02);
    pmBus.busBSum.gain.setTargetAtTime(Math.sin(xf * 0.5 * Math.PI), now, 0.02);
    pmBus.busThruSum.gain.setTargetAtTime(1.0, now, 0.02);

    const fVal = pmState.macros.filter;
    pmBus.djFilter.Q.setTargetAtTime(0.7 + pmState.macros.resonance * 10.5, now, 0.02);
    if (Math.abs(fVal - 0.5) <= 0.025) {
      pmBus.djFilter.type = 'lowpass';
      pmBus.djFilter.frequency.setTargetAtTime(20000, now, 0.02);
    } else if (fVal < 0.5) {
      pmBus.djFilter.type = 'lowpass';
      const norm = fVal / 0.5;
      pmBus.djFilter.frequency.setTargetAtTime(95 + norm * norm * 18500, now, 0.02);
    } else {
      pmBus.djFilter.type = 'highpass';
      const norm = (fVal - 0.5) / 0.5;
      pmBus.djFilter.frequency.setTargetAtTime(35 + norm * norm * 5200, now, 0.02);
    }

    const bpm = getEffectiveBpm();
    const beatSec = 60 / Math.max(60, Math.min(200, bpm));
    pmBus.echoDelay.delayTime.setTargetAtTime(Math.min(1.8, beatSec * 0.75), now, 0.03);
    pmBus.globalEchoSend.gain.setTargetAtTime(pmState.macros.echoSend * 0.75, now, 0.02);
    pmBus.globalReverbSend.gain.setTargetAtTime(pmState.macros.reverbSend * 0.85, now, 0.02);
  }

  // Actualiza EN VIVO los efectos individuales de un Pad mientras está sonando!
  function applyLivePadFxToVoice(pad, voice) {
    if (!pmAudioCtx || !voice || !voice.padFilter) return;
    const now = pmAudioCtx.currentTime;
    const fx = pad.fx || createDefaultPadFx();

    if (!fx.enabled) {
      voice.padFilter.type = 'lowpass';
      voice.padFilter.frequency.setTargetAtTime(20000, now, 0.02);
      voice.padFilter.Q.setTargetAtTime(0.8, now, 0.02);
      voice.padEchoSend.gain.setTargetAtTime(0, now, 0.02);
      voice.padReverbSend.gain.setTargetAtTime(0, now, 0.02);
      voice.shaper.curve = makeDistortionCurve(0);
      return;
    }

    const fVal = fx.filter;
    const resQ = fx.mode === 'jet_echo' ? 7.5 : (fx.mode === 'crush_filter' ? 4.2 : 2.2);
    voice.padFilter.Q.setTargetAtTime(resQ, now, 0.02);
    if (Math.abs(fVal - 0.5) <= 0.03) {
      voice.padFilter.type = 'lowpass';
      voice.padFilter.frequency.setTargetAtTime(20000, now, 0.02);
    } else if (fVal < 0.5) {
      voice.padFilter.type = 'lowpass';
      const n = fVal / 0.5;
      voice.padFilter.frequency.setTargetAtTime(110 + n * n * 18000, now, 0.02);
    } else {
      voice.padFilter.type = 'highpass';
      const n = (fVal - 0.5) / 0.5;
      voice.padFilter.frequency.setTargetAtTime(40 + n * n * 5200, now, 0.02);
    }

    voice.padEchoSend.gain.setTargetAtTime(fx.echo * 0.85, now, 0.02);
    voice.padReverbSend.gain.setTargetAtTime(fx.reverb * 0.95, now, 0.02);
    voice.shaper.curve = makeDistortionCurve(fx.drive);
  }

  // =========================================================================
  // PUENTE CON VIRTUALDJ + LÓGICA DE ENRUTAMIENTO
  // =========================================================================
  function bridge() {
    return window.PADMASTER_BRIDGE || null;
  }

  function getEffectiveBpm() {
    const b = bridge();
    if (b && typeof b.getMasterBpm === 'function') {
      const live = b.getMasterBpm();
      if (live && live > 40) return live;
    }
    return pmState.manualBpm || 128.0;
  }

  function isPadAudible(pad) {
    if (pad.muted) return false;
    const anySolo = pmState.pads.some(p => p.solo);
    if (anySolo && !pad.solo) return false;
    return true;
  }

  function getEffectiveLaunchMode(pad) {
    return pad.launchMode === 'default' ? pmState.globalLaunchMode : pad.launchMode;
  }

  function hasCustomLocalFeatures(pad) {
    return Boolean(pad.stemBaseId || pad.reverse || pad.trimStart > 0.01 || pad.trimEnd < 0.99 || pad.fx?.enabled || pad.pitch !== 0);
  }

  function shouldRouteToVdj(pad) {
    const b = bridge();
    const connected = b && b.isVdjConnected && b.isVdjConnected();
    if (pmState.engineMode === 'local') return false;
    if (pmState.engineMode === 'vdj') return true;
    // En Dual: si es un Stem separado (.vdjstems) o tiene recorte/FX/reversa propios, usar el motor 64-Pad para respetar el stem y sus efectos!
    if (hasCustomLocalFeatures(pad)) return false;
    return Boolean(connected && (pad.sourceType === 'vdj_only' || (pad.vdjBank && pad.vdjSlot > 0)));
  }

  function shouldRouteToLocal(pad, routedToVdj) {
    if (pad.sourceType === 'vdj_only' || pad.sourceType === 'empty') return false;
    if (pmState.engineMode === 'vdj') return false;
    if (pmState.engineMode === 'local') return true;
    return !routedToVdj || pmState.alsoMonitorLocalInDual;
  }

  function sendVdjSamplerTrigger(pad, action) {
    const b = bridge();
    if (!b) return;
    const slot = pad.vdjSlot > 0 ? pad.vdjSlot : (pad.id + 1);
    const bankName = (pad.vdjBank || '').trim();
    const parts = [];

    if (bankName && bankName !== lastSyncedVdjBank) {
      parts.push(`sampler_bank "${bankName.replace(/"/g, '')}"`);
      lastSyncedVdjBank = bankName;
    }

    const mode = getEffectiveLaunchMode(pad);
    if (action === 'stop') parts.push(`sampler_stop ${slot}`);
    else if (mode === 'stutter') parts.push(`sampler_play_stutter ${slot}`);
    else if (mode === 'loop') parts.push(`sampler_loop ${slot} on & sampler_play_stop ${slot}`);
    else parts.push(`sampler_pad ${slot}`);

    b.sendVdjExecuteThrottled(`pm_pad_${pad.id}_${Date.now()}`, parts.join(' & '), true);
  }

  // =========================================================================
  // PLAY, PAUSA EXACTA (PAUSE / RESUME), STOP Y DISPARO DE ESCENAS
  // =========================================================================
  function getCurrentVoiceOffsetSec(voice) {
    if (!pmAudioCtx || !voice) return 0;
    const elapsedWall = pmAudioCtx.currentTime - voice.startedAt;
    const advancedBuf = elapsedWall * voice.rate;
    if (voice.loop) {
      const loopSpan = Math.max(0.02, voice.trimEndSec - voice.trimStartSec);
      return voice.trimStartSec + ((voice.startOffsetSec - voice.trimStartSec + advancedBuf) % loopSpan);
    }
    return Math.min(voice.trimEndSec, voice.startOffsetSec + advancedBuf);
  }

  function pausePadVoice(padIdx) {
    const voice = activeVoices.get(padIdx);
    if (!voice) return false;
    const exactOffset = getCurrentVoiceOffsetSec(voice);
    pausedPositions.set(padIdx, {
      offsetSec: exactOffset,
      wasLoop: voice.loop
    });
    stopPadVoice(padIdx, true, true);
    const b = bridge();
    if (b) b.setInspector(`⏸ PAUSA en Pad #${padIdx + 1} (${exactOffset.toFixed(2)}s). Pulsa ▶ CONTINUAR para seguir desde ahí.`);
    renderTransportStatusUI();
    return true;
  }

  function togglePlayPausePad(padIdx, forceLoopInEditor = false) {
    ensureAudioEngine();
    if (activeVoices.has(padIdx)) {
      pausePadVoice(padIdx);
      return;
    }
    const paused = pausedPositions.get(padIdx);
    if (paused) {
      pausedPositions.delete(padIdx);
      firePadNow(padIdx, paused.offsetSec, forceLoopInEditor || paused.wasLoop);
    } else {
      firePadNow(padIdx, null, forceLoopInEditor);
    }
  }

  function togglePauseAllPads() {
    ensureAudioEngine();
    if (activeVoices.size > 0) {
      const runningIds = Array.from(activeVoices.keys());
      runningIds.forEach(idx => pausePadVoice(idx));
      renderTransportStatusUI();
      return;
    }
    if (pausedPositions.size > 0) {
      const entries = Array.from(pausedPositions.entries());
      pausedPositions.clear();
      entries.forEach(([idx, info]) => {
        firePadNow(idx, info.offsetSec, info.wasLoop);
      });
      renderTransportStatusUI();
    }
  }

  function stopPadVoice(padIdx, notifyVdj = false, keepPausedRecord = false) {
    if (!keepPausedRecord) pausedPositions.delete(padIdx);
    if (queuedTimers.has(padIdx)) {
      clearTimeout(queuedTimers.get(padIdx));
      queuedTimers.delete(padIdx);
    }
    const voice = activeVoices.get(padIdx);
    if (voice) {
      if (voice.stutterTimer) clearInterval(voice.stutterTimer);
      try {
        if (pmAudioCtx && voice.gainNode) {
          const now = pmAudioCtx.currentTime;
          voice.gainNode.gain.cancelScheduledValues(now);
          voice.gainNode.gain.setValueAtTime(voice.gainNode.gain.value, now);
          voice.gainNode.gain.linearRampToValueAtTime(0.0001, now + 0.015);
          setTimeout(() => {
            try { voice.source.stop(); } catch (_) {}
          }, 22);
        } else {
          voice.source.stop();
        }
      } catch (_) {}
      activeVoices.delete(padIdx);
    }
    if (notifyVdj) {
      const pad = pmState.pads[padIdx];
      if (pad && shouldRouteToVdj(pad)) sendVdjSamplerTrigger(pad, 'stop');
    }
    updatePadVisualState(padIdx);
    renderTransportStatusUI();
  }

  function stopAllPads() {
    pausedPositions.clear();
    for (let i = 0; i < 64; i++) {
      if (activeVoices.has(i) || queuedTimers.has(i)) stopPadVoice(i, false, false);
      else updatePadVisualState(i);
    }
    const b = bridge();
    if (b) {
      b.sendVdjExecuteThrottled('pm_stop_all', 'sampler_stop', true);
      b.setInspector('⏹ STOP ALL → Todos los samples y stems detenidos.');
    }
    renderTransportStatusUI();
  }

  async function firePadNow(padIdx, customStartSec = null, forceLoop = false) {
    const pad = pmState.pads[padIdx];
    if (!pad || !isPadAudible(pad)) return;

    const mode = getEffectiveLaunchMode(pad);
    if (customStartSec === null && !forceLoop && mode === 'loop' && activeVoices.has(padIdx)) {
      stopPadVoice(padIdx, true, false);
      return;
    }

    if (pad.chokeGroup > 0) {
      pmState.pads.forEach((other, oIdx) => {
        if (oIdx !== padIdx && other.chokeGroup === pad.chokeGroup && activeVoices.has(oIdx)) {
          stopPadVoice(oIdx, true, false);
        }
      });
    }

    stopPadVoice(padIdx, false, false);

    const routeVdj = customStartSec === null && !forceLoop && shouldRouteToVdj(pad);
    const routeLocal = forceLoop || customStartSec !== null || shouldRouteToLocal(pad, routeVdj);

    if (routeVdj) {
      sendVdjSamplerTrigger(pad, 'play');
      if (!routeLocal) {
        const fakeVoice = {
          source: { stop() {} },
          gainNode: null,
          startedAt: performance.now() / 1000,
          duration: 0.45,
          rate: 1,
          trimStartSec: 0,
          trimEndSec: 0.45,
          startOffsetSec: 0,
          bufDuration: 0.45,
          loop: mode === 'loop' || mode === 'hold',
          stutterTimer: null
        };
        activeVoices.set(padIdx, fakeVoice);
        updatePadVisualState(padIdx);
        renderTransportStatusUI();
        if (!fakeVoice.loop) {
          setTimeout(() => {
            if (activeVoices.get(padIdx) === fakeVoice) {
              activeVoices.delete(padIdx);
              updatePadVisualState(padIdx);
              renderTransportStatusUI();
            }
          }, 360);
        }
      }
    }

    if (routeLocal) {
      const b = bridge();
      if (b && pad.stemBaseId && !decodedBufferCache.has(pad.sampleId || pad.sampleUrl)) {
        b.setInspector(`⏳ Extrayendo stem "${pad.name}" con FFmpeg...`);
      }

      const buf = await resolvePadBuffer(pad);
      if (!buf || !pmAudioCtx || !pmBus) return;

      const startVoiceOnce = (isLoop, startFromSec = null) => {
        const src = pmAudioCtx.createBufferSource();
        src.buffer = buf;

        const globalSemi = (pmState.macros.globalPitch - 0.5) * 24;
        const rate = Math.pow(2, (pad.pitch + globalSemi) / 12);
        src.playbackRate.value = rate;

        const dur = buf.duration;
        const trimStartSec = Math.min(dur * 0.96, Math.max(0, pad.trimStart * dur));
        const trimEndSec = Math.max(trimStartSec + 0.03, Math.min(dur, pad.trimEnd * dur));
        const startOffsetSec = startFromSec !== null
          ? Math.min(trimEndSec - 0.02, Math.max(trimStartSec, startFromSec))
          : trimStartSec;
        const playLen = Math.max(0.02, trimEndSec - startOffsetSec);

        // Cadena de efectos individual para este Pad (Filtro + Drive + Envíos a Eco y Reverb)
        const shaper = pmAudioCtx.createWaveShaper();
        const padFilter = pmAudioCtx.createBiquadFilter();
        const vGain = pmAudioCtx.createGain();
        vGain.gain.value = pad.gain;

        const padEchoSend = pmAudioCtx.createGain();
        const padReverbSend = pmAudioCtx.createGain();

        src.connect(shaper);
        shaper.connect(padFilter);
        padFilter.connect(vGain);

        padFilter.connect(padEchoSend);
        padEchoSend.connect(pmBus.sharedEchoIn);

        padFilter.connect(padReverbSend);
        padReverbSend.connect(pmBus.sharedReverbIn);

        if (pad.xfaderBus === 'A') vGain.connect(pmBus.busASum);
        else if (pad.xfaderBus === 'B') vGain.connect(pmBus.busBSum);
        else vGain.connect(pmBus.busThruSum);

        if (isLoop) {
          src.loop = true;
          src.loopStart = trimStartSec;
          src.loopEnd = trimEndSec;
          src.start(0, startOffsetSec);
        } else {
          src.start(0, startOffsetSec, playLen);
        }

        const voiceRecord = {
          source: src,
          gainNode: vGain,
          shaper,
          padFilter,
          padEchoSend,
          padReverbSend,
          startedAt: pmAudioCtx.currentTime,
          duration: (trimEndSec - trimStartSec) / rate,
          rate,
          trimStartSec,
          trimEndSec,
          startOffsetSec,
          bufDuration: dur,
          loop: isLoop,
          stutterTimer: null
        };

        applyLivePadFxToVoice(pad, voiceRecord);
        activeVoices.set(padIdx, voiceRecord);
        updatePadVisualState(padIdx);
        renderTransportStatusUI();

        src.onended = () => {
          const cur = activeVoices.get(padIdx);
          if (cur && cur.source === src && !cur.stutterTimer) {
            activeVoices.delete(padIdx);
            updatePadVisualState(padIdx);
            renderTransportStatusUI();
          }
        };
        return voiceRecord;
      };

      if (mode === 'stutter' && !forceLoop && customStartSec === null) {
        const qOpt = QUANTIZE_OPTIONS.find(q => q.id === pmState.quantize);
        const subBeats = (qOpt && qOpt.beats > 0 && qOpt.beats <= 1) ? qOpt.beats : 0.25;
        const intervalMs = Math.max(45, (60000 / getEffectiveBpm()) * subBeats);
        const firstVoice = startVoiceOnce(false, null);
        const stTimer = setInterval(() => {
          const prev = activeVoices.get(padIdx);
          if (prev && prev.source) {
            try { prev.source.stop(); } catch (_) {}
          }
          const nextV = startVoiceOnce(false, null);
          nextV.stutterTimer = stTimer;
        }, intervalMs);
        firstVoice.stutterTimer = stTimer;
      } else {
        startVoiceOnce(forceLoop || mode === 'loop', customStartSec);
      }
    }

    const b = bridge();
    if (b && !routeVdj) {
      b.setInspector(`▶ Pad #${padIdx + 1} "${pad.name || 'Sample'}" ${pad.fx?.enabled ? '[FX ON]' : ''} · ${getEffectiveBpm().toFixed(1)} BPM`);
    }
  }

  function requestPadTrigger(padIdx) {
    const pad = pmState.pads[padIdx];
    if (!pad || (pad.sourceType === 'empty' && !pad.vdjSlot)) {
      selectPad(padIdx);
      openPadEditorModal(padIdx);
      return;
    }

    // Si estaba en pausa, reanudar desde donde quedó!
    if (pausedPositions.has(padIdx)) {
      togglePlayPausePad(padIdx, false);
      return;
    }

    const mode = getEffectiveLaunchMode(pad);
    const qOpt = QUANTIZE_OPTIONS.find(q => q.id === pmState.quantize);
    if (!qOpt || qOpt.beats === 0 || mode === 'hold' || mode === 'stutter') {
      firePadNow(padIdx);
      return;
    }

    if (queuedTimers.has(padIdx)) {
      clearTimeout(queuedTimers.get(padIdx));
      queuedTimers.delete(padIdx);
      updatePadVisualState(padIdx);
      return;
    }

    const beatMs = 60000 / Math.max(60, getEffectiveBpm());
    const gridMs = beatMs * qOpt.beats;
    const waitMs = gridMs - (performance.now() % gridMs);

    const tid = setTimeout(() => {
      queuedTimers.delete(padIdx);
      firePadNow(padIdx);
    }, Math.max(10, waitMs));
    queuedTimers.set(padIdx, tid);
    updatePadVisualState(padIdx);
  }

  function triggerSceneRow(rowIdx) {
    const start = rowIdx * 8;
    let count = 0;
    for (let c = 0; c < 8; c++) {
      const idx = start + c;
      const p = pmState.pads[idx];
      if (p && (p.sourceType !== 'empty' || p.vdjSlot > 0) && isPadAudible(p)) {
        requestPadTrigger(idx);
        count++;
      }
    }
    const b = bridge();
    if (b) b.setInspector(`▶ ESCENA FILA ${rowIdx + 1} → ${count} pads activados.`);
  }

  // =========================================================================
  // PERSISTENCIA, AUTO-SYNC Y SUBIDA DE STEMS (.vdjstems / .vdjsample / AUDIO)
  // =========================================================================
  let pmSaveTimer = null;
  function savePmState() {
    try {
      localStorage.setItem(PM_STORAGE_KEY, JSON.stringify(pmState));
    } catch (_) {}
    const b = bridge();
    if (b && b.isBridgeAvailable && b.isBridgeAvailable()) {
      clearTimeout(pmSaveTimer);
      pmSaveTimer = setTimeout(() => {
        fetch('/api/padmaster', {
          method: 'POST',
          headers: { 'Content-Type': 'application/json' },
          body: JSON.stringify({ padmaster: pmState })
        }).catch(() => {});
      }, 350);
    }
  }

  function populatePadsFromDiscoveredSamples(forceOverwrite = false) {
    if (!discoveredSamples.length && !discoveredStems.length) return 0;
    if (pmState.initializedFromVdj && !forceOverwrite) return 0;

    const bankSamples = discoveredSamples.filter(s => s.sourceType === 'bank' || s.sourceType === 'folder');
    const packSamples = discoveredSamples.filter(s => s.sourceType === 'zip' || s.sourceType === 'extra' || s.sourceType === 'file');

    let count = 0;
    // Filas 1–2 (Pads 0..15): Samples nativos de VirtualDJ (y si tienen .vdjstems asociado, lo enlazamos!)
    bankSamples.slice(0, 16).forEach((s, i) => {
      pmState.pads[i] = {
        ...createEmptyPad(i),
        name: s.name.slice(0, 18),
        color: i < 8 ? '#ff3b30' : '#ff8811',
        sourceType: 'url',
        sampleId: s.id,
        sampleUrl: s.url,
        stemBaseId: s.hasStems ? s.stemId : '',
        stemBaseUrl: s.hasStems ? `/api/sample-audio?src=${encodeURIComponent(s.stemId)}` : '',
        stemTrackName: s.hasStems ? s.name : '',
        stemPart: 'full',
        vdjBank: s.vdjBank || '',
        vdjSlot: s.vdjSlot || 0,
        gain: 0.95
      };
      count++;
    });

    // Filas 3–4 (Pads 16..31): Sample Packs .zip y stems sueltos
    packSamples.slice(0, 16).forEach((s, i) => {
      const idx = 16 + i;
      pmState.pads[idx] = {
        ...createEmptyPad(idx),
        name: s.name.slice(0, 18),
        color: i < 8 ? '#ffd60a' : '#00d4ff',
        sourceType: 'url',
        sampleId: s.id,
        sampleUrl: s.url,
        gain: 0.92
      };
      count++;
    });

    // Filas 7–8 (Pads 48..63): Pre-cargar tus primeros Stems .vdjstems listos para tocar (Voz/Bajo/Melodía)!
    if (discoveredStems.length > 0) {
      // Fila 7 (Pads 48..52): Desplegar los 5 stems de tu primer track .vdjstems como demostración inmediata!
      const firstStem = discoveredStems.find(st => !st.bank.includes('Recordings')) || discoveredStems[0];
      const fiveParts = [
        { p: 'vocal', tag: 'VOZ', col: '#ec4899' },
        { p: 'instruments', tag: 'INST', col: '#00d4ff' },
        { p: 'bass', tag: 'BAJO', col: '#ff3b30' },
        { p: 'kick', tag: 'KICK', col: '#ff8811' },
        { p: 'hihat', tag: 'HAT', col: '#32d74b' }
      ];
      fiveParts.forEach((fp, k) => {
        const idx = 48 + k;
        const shortTrack = firstStem.name.slice(0, 11).trim();
        pmState.pads[idx] = {
          ...createEmptyPad(idx),
          name: `${fp.tag} · ${shortTrack}`,
          color: fp.col,
          sourceType: 'url',
          sampleId: `${firstStem.id}::stem=${fp.p}`,
          sampleUrl: `${firstStem.baseUrl}&stem=${fp.p}`,
          stemBaseId: firstStem.id,
          stemBaseUrl: firstStem.baseUrl,
          stemTrackName: firstStem.name,
          stemPart: fp.p,
          launchMode: 'loop',
          trimStart: 0.0,
          trimEnd: 1.0,
          gain: 0.95
        };
        count++;
      });

      // Pads 53..63: Otros tracks .vdjstems de tu carpeta Música listos en un clic
      discoveredStems.slice(1, 12).forEach((st, idxOff) => {
        const idx = 53 + idxOff;
        if (idx >= 64) return;
        pmState.pads[idx] = {
          ...createEmptyPad(idx),
          name: `🎤 ${st.name.slice(0, 15)}`,
          color: idx < 56 ? '#8b5cf6' : '#ec4899',
          sourceType: 'url',
          sampleId: `${st.id}::stem=vocal`,
          sampleUrl: `${st.baseUrl}&stem=vocal`,
          stemBaseId: st.id,
          stemBaseUrl: st.baseUrl,
          stemTrackName: st.name,
          stemPart: 'vocal',
          gain: 0.95
        };
        count++;
      });
    }

    pmState.initializedFromVdj = true;
    savePmState();
    return count;
  }

  async function syncWithPythonBridge() {
    if (!location.protocol.startsWith('http')) return;
    try {
      const pmResp = await fetch('/api/padmaster', { cache: 'no-store' });
      if (pmResp.ok) {
        const pmData = await pmResp.json();
        if (pmData.ok && pmData.padmaster) {
          pmState = normalizePadmasterState(pmData.padmaster);
        }
      }

      const sResp = await fetch('/api/samples', { cache: 'no-store' });
      if (sResp.ok) {
        const sData = await sResp.json();
        if (sData.ok) {
          discoveredSamples = Array.isArray(sData.samples) ? sData.samples : [];
          discoveredStems = Array.isArray(sData.stems) ? sData.stems : [];
          discoveredBanks = Array.isArray(sData.banks) ? sData.banks : [];
          populatePadsFromDiscoveredSamples(false);
        }
      }
      renderPadmasterAll();
    } catch (_) {}
  }

  async function handleDroppedAudioFile(padIdx, file) {
    if (!file) return;
    ensureAudioEngine();
    const lowerName = file.name.toLowerCase();
    const isStemContainer = lowerName.endsWith('.vdjstems') || lowerName.endsWith('.mka') || lowerName.endsWith('.stem.mp4');
    const b = bridge();

    // Si es un contenedor multipista .vdjstems, subir al puente Python para extraer sus 5 pistas con FFmpeg
    if (isStemContainer) {
      if (!b || !b.isBridgeAvailable || !b.isBridgeAvailable()) {
        if (b) b.setInspector('Inicia con ./lanzar_panel.sh para decodificar archivos multipista .vdjstems.');
        return;
      }
      if (b) b.setInspector(`⏳ Importando archivo de Stems "${file.name}"...`);
      try {
        const b64 = await fileToDataUrl(file);
        const resp = await fetch('/api/upload-sample', {
          method: 'POST',
          headers: { 'Content-Type': 'application/json' },
          body: JSON.stringify({ filename: file.name, bank: 'PADMASTER', stem: 'vocal', dataBase64: b64 })
        });
        const res = await resp.json();
        if (res.ok && res.isStems && res.stemEntry) {
          discoveredStems.unshift(res.stemEntry);
          assignStemTrackToPad(pmState.pads[padIdx], res.stemEntry, 'vocal');
          selectPad(padIdx);
          savePmState();
          renderPadmasterAll();
          openPadEditorModal(padIdx);
          if (b) b.setInspector(`✓ Stems cargados en Pad #${padIdx + 1}: elige VOZ, MELODÍA, BAJO, KICK o despliega los 5 pads.`);
        }
      } catch (err) {
        if (b) b.setInspector(`Error al importar .vdjstems: ${err.message}`);
      }
      return;
    }

    // Archivo de audio normal o .vdjsample
    const stem = file.name.replace(/\.[^/.]+$/, '').slice(0, 18);
    try {
      const rawArr = await file.arrayBuffer();
      const cleanArr = stripVdjsampleHeaderClient(rawArr);
      if (pmAudioCtx) {
        const decoded = await pmAudioCtx.decodeAudioData(cleanArr.slice(0));
        const tempUrl = URL.createObjectURL(file);
        decodedBufferCache.set(tempUrl, decoded);
        const pad = pmState.pads[padIdx];
        pad.name = stem;
        pad.sourceType = 'url';
        pad.sampleId = tempUrl;
        pad.sampleUrl = tempUrl;
        pad.stemBaseId = '';
        pad.stemBaseUrl = '';
      }
    } catch (_) {
      if (b) b.setInspector(`Formato no reconocido en "${file.name}". Usa .vdjstems, .vdjsample, WAV, MP3, OGG u OPUS.`);
      return;
    }

    if (b && b.isBridgeAvailable && b.isBridgeAvailable()) {
      try {
        const b64 = await fileToDataUrl(file);
        const resp = await fetch('/api/upload-sample', {
          method: 'POST',
          headers: { 'Content-Type': 'application/json' },
          body: JSON.stringify({ filename: file.name, bank: 'PADMASTER', dataBase64: b64 })
        });
        const res = await resp.json();
        if (res.ok && res.sample) {
          const prevBuf = decodedBufferCache.get(pmState.pads[padIdx].sampleId);
          if (prevBuf) decodedBufferCache.set(res.sample.id, prevBuf);
          pmState.pads[padIdx].sampleId = res.sample.id;
          pmState.pads[padIdx].sampleUrl = res.sample.url;
          pmState.pads[padIdx].vdjBank = 'PADMASTER';
          discoveredSamples.push(res.sample);
        }
      } catch (_) {}
    }

    selectPad(padIdx);
    savePmState();
    renderPadmasterAll();
  }

  function fileToDataUrl(file) {
    return new Promise((resolve, reject) => {
      const reader = new FileReader();
      reader.onload = () => resolve(String(reader.result));
      reader.onerror = reject;
      reader.readAsDataURL(file);
    });
  }

  function assignStemTrackToPad(pad, stemEntry, partId) {
    const pInfo = STEM_PARTS.find(s => s.id === partId) || STEM_PARTS[0];
    pad.sourceType = 'url';
    pad.stemBaseId = stemEntry.id;
    pad.stemBaseUrl = stemEntry.baseUrl;
    pad.stemTrackName = stemEntry.name;
    pad.stemPart = pInfo.id;
    pad.sampleId = `${stemEntry.id}::stem=${pInfo.id}`;
    pad.sampleUrl = `${stemEntry.baseUrl}&stem=${encodeURIComponent(pInfo.id)}`;
    pad.name = `${pInfo.short} · ${stemEntry.name.slice(0, 12)}`;
    pad.color = pInfo.color;
    pad.vdjBank = '';
    pad.vdjSlot = 0;
  }

  // Despliega automáticamente Voz, Melodía, Bajo, Kick y HiHat en 5 pads seguidos con el mismo recorte!
  function deployFiveStemsAcrossRow(startPadIdx, stemEntry, refPad) {
    const partsOrder = ['vocal', 'instruments', 'bass', 'kick', 'hihat'];
    partsOrder.forEach((pId, offset) => {
      const targetIdx = startPadIdx + offset;
      if (targetIdx >= 64) return;
      stopPadVoice(targetIdx, false, false);
      const targetPad = pmState.pads[targetIdx];
      assignStemTrackToPad(targetPad, stemEntry, pId);
      targetPad.trimStart = refPad.trimStart;
      targetPad.trimEnd = refPad.trimEnd;
      targetPad.launchMode = refPad.launchMode;
      targetPad.gain = refPad.gain;
      targetPad.pitch = refPad.pitch;
      targetPad.fx = { ...refPad.fx };
    });
    savePmState();
    renderPadmasterAll();
    const b = bridge();
    if (b) {
      b.setInspector(`⚡ 5 Stems (VOZ, INST, BAJO, KICK, HAT) de "${stemEntry.name}" cargados en Pads #${startPadIdx + 1}–#${Math.min(64, startPadIdx + 5)}!`);
    }
  }

  // =========================================================================
  // CONSTRUCCIÓN DEL DOM DE LA CONSOLA PRINCIPAL Y DEL MODAL LADO A LADO
  // =========================================================================
  const padDomElements = new Array(64);
  const macroDomRefs = [];

  function hexToRgba(hex, alpha) {
    const clean = (hex || '#0ea5e9').replace('#', '');
    const full = clean.length === 3 ? clean.split('').map(c => c + c).join('') : clean;
    const num = parseInt(full, 16);
    if (Number.isNaN(num)) return `rgba(14, 165, 233, ${alpha})`;
    return `rgba(${(num >> 16) & 255}, ${(num >> 8) & 255}, ${num & 255}, ${alpha})`;
  }

  function buildPadmasterDOM() {
    const root = document.getElementById('padmasterSection');
    if (!root) return;

    const FILE_ACCEPT = '.vdjstems,.vdjsample,.mka,.mkv,.stem.mp4,.wav,.mp3,.ogg,.opus,.flac,.m4a,.aac,audio/*';

    root.innerHTML = `
      <div class="akai-chassis p-2.5 sm:p-3 space-y-2 text-slate-100">

        <!-- FILA SUPERIOR: CONTROLES RÁPIDOS + PANTALLA CON PLAY/PAUSA/EDITAR + CROSSFADER -->
        <div class="grid grid-cols-1 xl:grid-cols-12 gap-2.5 items-stretch">

          <!-- Izquierda: Carga de Stems/Audio + Transporte VDJ -->
          <div class="xl:col-span-3 bg-[#12151c] border border-[#283040] rounded-lg p-2 flex flex-col justify-between gap-1.5">
            <div class="flex items-center justify-between border-b border-[#232a38] pb-1">
              <div>
                <div class="text-[11px] font-black tracking-[0.16em] text-slate-200">AKAI · PADMASTER</div>
                <div class="text-[10px] text-sky-400 font-mono" id="pmLibraryCountBadge">64-PAD + .VDJSTEMS</div>
              </div>
              <button id="pmAutoFillBtn" type="button" class="akai-hw-btn px-2 py-1" title="Recargar librería de Stems (.vdjstems) y Samples de VirtualDJ">
                ↻ Recargar Stems
              </button>
            </div>

            <div class="grid grid-cols-3 gap-1.5">
              <label class="col-span-2 akai-hw-btn py-1.5 text-center cursor-pointer flex items-center justify-center gap-1 border-emerald-500/50 text-emerald-300" title="Cargar archivo .vdjstems, .vdjsample, MP3 o WAV en el Pad seleccionado">
                <span>+ CARGAR STEM / AUDIO</span>
                <input id="pmQuickUploadInput" type="file" accept="${FILE_ACCEPT}" class="hidden" />
              </label>
              <button id="pmKbdToggleBtn" type="button" class="akai-hw-btn py-1.5" title="Tocar pads con el teclado de tu PC (1-8, Q-I, A-K, Z-,)">⌨ TECLAS</button>
              <button id="pmTapTempoBtn" type="button" class="akai-hw-btn py-1.5" title="Marcar BPM con clics">TAP BPM</button>
              <button id="pmBankPrevBtn" type="button" class="akai-hw-btn py-1.5" title="Banco anterior en VirtualDJ (sampler_bank -1)">◀ BANK VDJ</button>
              <button id="pmBankNextBtn" type="button" class="akai-hw-btn py-1.5" title="Cambiar banco en VirtualDJ (sampler_bank +1)">BANK VDJ ▶</button>
            </div>

            <div class="flex items-center justify-between gap-2 pt-0.5 border-t border-[#232a38] text-[10px]">
              <span class="text-slate-400 font-mono">Teclado PC:</span>
              <div class="flex items-center gap-1">
                <button id="pmKbdBankABtn" type="button" class="akai-hw-btn px-2 py-0.5">Pads 1–32</button>
                <button id="pmKbdBankBBtn" type="button" class="akai-hw-btn px-2 py-0.5">Pads 33–64</button>
              </div>
            </div>
          </div>

          <!-- Pantalla Central: Onda + Botones Grandes PLAY/PAUSA, STOP y EDITAR + FX -->
          <div class="xl:col-span-6 akai-bezel p-2 flex flex-col justify-between gap-1.5">
            <div class="flex flex-wrap items-center justify-between gap-2 border-b border-slate-800 pb-1">
              <div class="flex items-center gap-2 min-w-0">
                <span class="px-1.5 py-0.5 rounded bg-sky-500/20 border border-sky-500/40 text-sky-300 font-mono text-[10px] font-bold" id="pmSelectedPadBadge">PAD 01</span>
                <span class="font-bold text-xs sm:text-sm truncate text-white" id="pmScreenPadTitle">Selecciona un Pad</span>
                <span class="text-[10px] font-mono text-emerald-400 truncate" id="pmScreenPadMeta"></span>
              </div>

              <!-- Botones Grandes y Directos: PLAY/PAUSA · STOP · EDITAR SAMPLE + FX -->
              <div class="flex items-center gap-1.5">
                <button id="pmPlayPausePadBtn" type="button" class="px-2.5 py-1 rounded bg-emerald-500 hover:bg-emerald-400 text-slate-950 font-extrabold text-[11px] flex items-center gap-1 shadow">
                  ▶ PLAY
                </button>
                <button id="pmStopPadBtn" type="button" class="px-2 py-1 rounded bg-slate-800 hover:bg-slate-700 border border-slate-600 text-slate-200 font-bold text-[11px]">
                  ⏹ STOP
                </button>
                <button id="pmRecMasterBtn" type="button" class="px-2.5 py-1 rounded bg-rose-600/90 hover:bg-rose-500 text-white font-extrabold text-[11px] shadow flex items-center gap-1" title="Grabar audio del Master en vivo con forma de onda y cargarlo al Pad seleccionado">
                  ● GRABAR MASTER
                </button>
                <button id="pmOpenEditorBtn" type="button" class="px-3 py-1 rounded bg-sky-500 hover:bg-sky-400 text-slate-950 font-extrabold text-[11px] shadow">
                  ✎ EDITAR + FX
                </button>
              </div>
            </div>

            <!-- Forma de onda interactiva (clic en cualquier punto salta/reproduce desde ahí) -->
            <div class="relative h-14 bg-[#0b0f18] rounded border border-slate-800/90 overflow-hidden cursor-pointer" title="Haz clic en cualquier parte de la onda para reproducir desde ese punto">
              <canvas id="pmWaveformCanvas" width="640" height="60" class="w-full h-full block"></canvas>
              <!-- Píldoras rápidas de Stems en pantalla si el pad actual es un .vdjstems -->
              <div id="pmQuickStemPills" class="hidden absolute bottom-1 left-1.5 flex items-center gap-1 bg-black/75 px-1.5 py-0.5 rounded border border-slate-700"></div>
            </div>

            <!-- Barra Inferior de Pantalla: BPM + Modo Disparo + Motor + Colores -->
            <div class="flex flex-wrap items-center justify-between gap-2 text-[11px]">
              <div class="flex items-center gap-1.5 flex-wrap">
                <div class="px-2 py-0.5 rounded bg-[#101622] border border-slate-800 font-mono flex items-center gap-1.5">
                  <span class="w-2 h-2 rounded-full bg-emerald-400 animate-pulse"></span>
                  <span id="pmLiveBpmReadout" class="font-bold text-white">128.0 BPM</span>
                  <button id="pmSyncBpmBtn" type="button" class="px-1.5 py-0.5 rounded bg-slate-800 hover:bg-sky-500 hover:text-slate-950 text-[9px] font-bold text-sky-300 transition-colors" title="Sincronizar velocidad/BPM del Sampler con VirtualDJ">SYNC BPM</button>
                  <button id="pmPunchSyncBtn" type="button" class="px-1.5 py-0.5 rounded bg-slate-800 hover:bg-amber-400 hover:text-slate-950 text-[9px] font-bold text-amber-300 transition-colors" title="Punch Sync: clava el disparo de los pads al pulso exacto (beat) de VirtualDJ">PUNCH</button>
                </div>
                <div class="flex items-center rounded bg-[#101622] border border-slate-800 p-0.5 font-mono text-[10px]">
                  <button type="button" data-pm-lmode="trigger" class="pm-lmode-btn px-1.5 py-0.5 rounded">1 VEZ</button>
                  <button type="button" data-pm-lmode="hold" class="pm-lmode-btn px-1.5 py-0.5 rounded">MANTENER</button>
                  <button type="button" data-pm-lmode="loop" class="pm-lmode-btn px-1.5 py-0.5 rounded">LOOP</button>
                  <button type="button" data-pm-lmode="stutter" class="pm-lmode-btn px-1.5 py-0.5 rounded">STUTTER</button>
                </div>
                <div class="flex items-center rounded bg-[#101622] border border-slate-800 p-0.5 font-mono text-[10px]">
                  <button type="button" data-pm-engine="dual" class="pm-engine-btn px-1.5 py-0.5 rounded">⚡ DUAL</button>
                  <button type="button" data-pm-engine="vdj" class="pm-engine-btn px-1.5 py-0.5 rounded">🎛 VDJ</button>
                  <button type="button" data-pm-engine="local" class="pm-engine-btn px-1.5 py-0.5 rounded">🔊 LOCAL</button>
                </div>
              </div>
              <div class="flex items-center gap-1" id="pmQuickColorBar" title="Color RGB rápido"></div>
            </div>
          </div>

          <!-- Derecha: Bus A/B + Crossfader -->
          <div class="xl:col-span-3 bg-[#12151c] border border-[#283040] rounded-lg p-2 flex flex-col justify-between gap-1.5">
            <div class="flex items-center justify-between border-b border-[#232a38] pb-1">
              <span class="text-[10px] font-bold tracking-wider uppercase text-slate-300">BUS & CROSSFADER</span>
              <span id="pmPadBusBadge" class="text-[10px] font-mono text-sky-400">PAD → DIRECT</span>
            </div>
            <div class="grid grid-cols-3 gap-1.5">
              <button type="button" data-pm-bus="A" class="pm-bus-btn akai-hw-btn py-1.5">LADO A</button>
              <button type="button" data-pm-bus="THRU" class="pm-bus-btn akai-hw-btn py-1.5">DIRECTO</button>
              <button type="button" data-pm-bus="B" class="pm-bus-btn akai-hw-btn py-1.5">LADO B</button>
            </div>
            <div class="space-y-1">
              <div class="flex items-center justify-between text-[10px] font-mono text-slate-400">
                <span>A</span>
                <span id="pmXfaderReadout">CENTRO (A+B)</span>
                <span>B</span>
              </div>
              <div id="pmXfaderTrack" class="akai-xfader-track" title="Crossfader A/B (doble clic centra)">
                <div class="akai-xfader-SlotLine"></div>
                <div id="pmXfaderCap" class="akai-xfader-cap" style="left: 50%;"></div>
              </div>
            </div>
          </div>
        </div>

        <!-- 8 PERILLAS MACRO SUPERIORES CON PANTALLAS OLED -->
        <div class="bg-[#0e1117] border border-[#252d3d] rounded-lg px-2 py-1.5">
          <div class="grid grid-cols-4 sm:grid-cols-8 gap-2" id="pmMacroStrip"></div>
        </div>

        <!-- MATRIZ 8×8 + MODOS SENCILLOS A LA IZQUIERDA + LAUNCH / PAUSA TODO / STOP ALL A LA DERECHA -->
        <div class="grid grid-cols-1 lg:grid-cols-12 gap-2 items-stretch">

          <!-- Columna Izquierda Simplificada en Español Claro -->
          <div class="lg:col-span-1 flex lg:flex-col flex-wrap gap-1 justify-between">
            <button type="button" data-pm-tool="launch" class="pm-tool-btn akai-hw-btn px-1.5 py-1.5 flex-1" title="Modo normal: tocar cualquier pad reproduce el sample">▶ TOCAR</button>
            <button type="button" data-pm-tool="pause" class="pm-tool-btn akai-hw-btn px-1.5 py-1.5 flex-1" title="Toca cualquier pad que esté sonando para PAUSARLO o CONTINUARLO">⏸ PAUSAR</button>
            <button type="button" data-pm-tool="edit" class="pm-tool-btn akai-hw-btn px-1.5 py-1.5 flex-1" title="Toca cualquier pad para abrir su Editor + Pad de Efectos">✎ EDITAR</button>
            <button type="button" data-pm-tool="select" class="pm-tool-btn akai-hw-btn px-1.5 py-1.5 flex-1" title="Ver la onda del pad en pantalla sin dispararlo">👁 VER</button>
            <button type="button" data-pm-tool="copy" class="pm-tool-btn akai-hw-btn px-1.5 py-1.5 flex-1" title="Toca el pad que quieres copiar y luego donde lo quieres pegar">⎘ COPIAR</button>
            <button type="button" data-pm-tool="mute" class="pm-tool-btn akai-hw-btn px-1.5 py-1.5 flex-1" title="Silenciar o activar pads">🔇 MUTE</button>
            <button type="button" data-pm-tool="clipstop" class="pm-tool-btn akai-hw-btn px-1.5 py-1.5 flex-1" title="Detener un pad individual">⏹ PARAR</button>
            <button type="button" data-pm-tool="delete" class="pm-tool-btn akai-hw-btn px-1.5 py-1.5 flex-1" title="Vaciar un pad">✕ BORRAR</button>
          </div>

          <!-- Matriz 8×8 (64 Pads) + Barra Quantize 1..8 -->
          <div class="lg:col-span-10 space-y-1.5">
            <div id="pmMatrixGrid" class="akai-matrix-grid"></div>
            <div id="pmQuantizeBar" class="grid grid-cols-4 sm:grid-cols-8 gap-1.5 pt-0.5"></div>
          </div>

          <!-- Columna Derecha: 8 Escenas LAUNCH + PAUSA TODO + STOP ALL -->
          <div class="lg:col-span-1 flex lg:flex-col flex-wrap gap-1 justify-between">
            <div id="pmSceneLaunchCol" class="contents lg:flex lg:flex-col lg:gap-1 lg:flex-1 lg:justify-between"></div>
            <div class="flex lg:flex-col gap-1">
              <button id="pmPauseAllBtn" type="button" class="akai-hw-btn is-amber-active px-1.5 py-1.5 font-black text-amber-300" title="Pausar todos los samples activos en su punto exacto (vuelve a pulsar para reanudar todos)">
                ⏸ PAUSA
              </button>
              <button id="pmStopAllBtn" type="button" class="akai-hw-btn is-danger-active px-1.5 py-1.5 font-black text-red-300" title="Detener todos los samples por completo">
                ⏹ STOP ALL
              </button>
            </div>
          </div>

        </div>
      </div>

      <!-- =======================================================================
           ESTUDIO DE EDICIÓN LADO A LADO:
           IZQUIERDA = EDITOR SENCILLO DE SAMPLE / STEMS (.vdjstems) + PAUSA + ONDA
           DERECHA   = PAD DE EFECTOS X/Y EN VIVO AL LADO DEL SAMPLE
           ======================================================================= -->
      <div id="pmEditorBackdrop" class="fixed inset-0 z-50 hidden items-center justify-center bg-black/75 p-2 sm:p-4">
        <div class="bg-[#111620] border border-[#2d3a52] rounded-xl shadow-2xl w-full max-w-6xl max-h-[95vh] flex flex-col overflow-hidden text-slate-100 text-xs">

          <!-- Encabezado del Estudio -->
          <div class="px-4 py-2.5 border-b border-[#222c3f] bg-[#0c1018] flex flex-wrap items-center justify-between gap-2">
            <div class="flex items-center gap-2.5">
              <span class="px-2 py-0.5 rounded bg-sky-500 text-slate-950 font-black font-mono" id="pmModalBadge">PAD 01</span>
              <h3 class="text-sm font-extrabold" id="pmModalTitle">Editar Sample y Efectos</h3>
            </div>
            <div class="flex items-center gap-2">
              <button id="pmModalClearPadBtn" type="button" class="px-3 py-1 rounded border border-red-500/40 text-red-300 hover:bg-red-500/15 font-semibold">Vaciar Pad</button>
              <button id="pmModalSaveBtn" type="button" class="px-4 py-1.5 rounded bg-emerald-500 hover:bg-emerald-400 text-slate-950 font-extrabold shadow">✓ Listo / Guardar</button>
              <button id="pmModalCloseBtn" type="button" class="px-2.5 py-1 rounded border border-slate-700 text-slate-300 hover:text-white">✕</button>
            </div>
          </div>

          <!-- Cuerpo Principal en 2 Columnas: Editor de Sample (Izquierda) + Pad de Efectos (Derecha) -->
          <div class="grid grid-cols-1 lg:grid-cols-12 gap-0 overflow-y-auto flex-1 divide-y lg:divide-y-0 lg:divide-x divide-[#222c3f]">

            <!-- COLUMNA IZQUIERDA (7 cols): EDITOR SENCILLO DE SAMPLE & STEMS -->
            <div class="lg:col-span-7 p-3.5 space-y-3">

              <!-- 1. Transporte Grande (Play/Pausa, Stop, Loop, Reversa) + Recorte en Onda -->
              <div class="bg-[#0b0f17] border border-[#232d42] rounded-lg p-2.5 space-y-2">
                <div class="flex flex-wrap items-center justify-between gap-2">
                  <div class="flex items-center gap-1.5">
                    <button id="pmEdPlayPauseBtn" type="button" class="px-3.5 py-1.5 rounded-md bg-emerald-500 hover:bg-emerald-400 text-slate-950 font-black text-xs flex items-center gap-1.5 shadow">
                      ▶ ESCUCHAR / PAUSA
                    </button>
                    <button id="pmEdStopBtn" type="button" class="px-2.5 py-1.5 rounded-md bg-slate-800 hover:bg-slate-700 border border-slate-600 text-white font-bold">
                      ⏹ REINICIAR
                    </button>
                    <button id="pmEdReverseBtn" type="button" class="akai-hw-btn px-2.5 py-1.5" title="Invertir el audio al revés (Reversa)">
                      ⇄ REVERSA
                    </button>
                  </div>
                  <div class="font-mono text-[11px] text-sky-300" id="pmEdTimeReadout">00:00.0 / 00:00.0</div>
                </div>

                <!-- Onda Grande con Líneas Arrastrables de INICIO (Verde) y FIN (Rojo) -->
                <div class="relative h-28 bg-[#070a10] rounded border border-slate-800 overflow-hidden select-none">
                  <canvas id="pmEditorWaveCanvas" width="760" height="112" class="w-full h-full block cursor-ew-resize"></canvas>
                </div>

                <!-- Botones Rápidos de Recorte -->
                <div class="flex flex-wrap items-center justify-between gap-1.5 text-[11px]">
                  <span class="text-slate-400">Arrastra la línea <strong class="text-emerald-400">Verde (Inicio)</strong> y <strong class="text-rose-400">Roja (Fin)</strong> o recorta rápido:</span>
                  <div class="flex items-center gap-1">
                    <button type="button" data-cut-beats="0" class="pm-cut-btn px-2 py-0.5 rounded bg-slate-800 hover:bg-slate-700 text-slate-200 font-mono text-[10px]">Todo</button>
                    <button type="button" data-cut-beats="4" class="pm-cut-btn px-2 py-0.5 rounded bg-slate-800 hover:bg-slate-700 text-slate-200 font-mono text-[10px]">1 Compás</button>
                    <button type="button" data-cut-beats="8" class="pm-cut-btn px-2 py-0.5 rounded bg-slate-800 hover:bg-slate-700 text-slate-200 font-mono text-[10px]">2 Compases</button>
                    <button type="button" data-cut-beats="16" class="pm-cut-btn px-2 py-0.5 rounded bg-slate-800 hover:bg-slate-700 text-slate-200 font-mono text-[10px]">4 Compases</button>
                  </div>
                </div>
              </div>

              <!-- 2. Selector de Pista STEM (.vdjstems) — aparece siempre que elijas un archivo de Stems -->
              <div id="pmEdStemBox" class="hidden bg-[#131b2b] border border-sky-500/40 rounded-lg p-2.5 space-y-2">
                <div class="flex flex-wrap items-center justify-between gap-2">
                  <span class="font-bold text-sky-300">🎚 Pista del Stem (<span id="pmEdStemTrackTitle" class="text-white"></span>):</span>
                  <button id="pmEdDeploy5StemsBtn" type="button" class="px-2.5 py-1 rounded bg-fuchsia-600 hover:bg-fuchsia-500 text-white font-bold text-[11px] shadow" title="Coloca automáticamente Voz, Melodía, Bajo, Kick y HiHat en 5 pads consecutivos con este mismo recorte">
                    ⚡ Poner los 5 Stems en 5 Pads seguidos
                  </button>
                </div>
                <div class="grid grid-cols-4 sm:grid-cols-7 gap-1" id="pmEdStemPartButtons"></div>
              </div>

              <!-- 3. Ajustes Básicos del Pad en una sola vista sencilla -->
              <div class="grid grid-cols-2 sm:grid-cols-4 gap-2.5 bg-[#0d121b] border border-[#20293a] rounded-lg p-2.5">
                <div>
                  <label class="block text-slate-400 mb-1">Nombre del Pad</label>
                  <input id="pmEditName" type="text" maxlength="22" class="w-full px-2 py-1 rounded bg-[#070a10] border border-slate-700 text-white select-text" />
                </div>
                <div>
                  <label class="block text-slate-400 mb-1">Cómo suena al tocar</label>
                  <select id="pmEditLaunchMode" class="w-full px-2 py-1 rounded bg-[#070a10] border border-slate-700 text-white">
                    <option value="default">Seguir consola</option>
                    <option value="trigger">1 Vez (One-Shot)</option>
                    <option value="hold">Mientras mantienes</option>
                    <option value="loop">Loop continuo</option>
                    <option value="stutter">Redoble Stutter</option>
                  </select>
                </div>
                <div>
                  <label class="block text-slate-400 mb-1">Volumen (<span id="pmEditGainLbl">92%</span>)</label>
                  <input id="pmEditGain" type="range" min="0" max="1.4" step="0.02" class="w-full accent-sky-500 mt-1" />
                </div>
                <div>
                  <label class="block text-slate-400 mb-1">Tono / Pitch (<span id="pmEditPitchLbl">0 ST</span>)</label>
                  <input id="pmEditPitch" type="range" min="-12" max="12" step="1" class="w-full accent-sky-500 mt-1" />
                </div>
              </div>

              <!-- Color RGB -->
              <div class="flex flex-wrap items-center justify-between gap-2">
                <div class="flex flex-wrap items-center gap-1.5" id="pmModalColorSwatches"></div>
                <label class="flex items-center gap-1.5 text-[11px] text-slate-300 cursor-pointer">
                  <input id="pmEditColorRowChk" type="checkbox" class="accent-sky-500" />
                  <span>Pintar toda la fila</span>
                </label>
              </div>

              <!-- 4. Buscador de Tus Stems (.vdjstems), Samples VDJ y Baterías -->
              <div class="space-y-2 pt-1 border-t border-[#222c3f]">
                <div class="flex flex-wrap items-center justify-between gap-2">
                  <div class="flex items-center gap-1 bg-[#090c12] p-0.5 rounded border border-slate-800">
                    <button type="button" data-cat-tab="stems" class="pm-cat-tab px-2.5 py-1 rounded font-bold text-[11px]">🎚 Tus Stems (.vdjstems)</button>
                    <button type="button" data-cat-tab="samples" class="pm-cat-tab px-2.5 py-1 rounded font-bold text-[11px]">🎛 Samples VDJ & Packs</button>
                    <button type="button" data-cat-tab="synth" class="pm-cat-tab px-2.5 py-1 rounded font-bold text-[11px]">🥁 Baterías Studio</button>
                  </div>
                  <label class="px-2.5 py-1 rounded bg-emerald-600 hover:bg-emerald-500 text-white font-bold cursor-pointer">
                    + Subir Archivo (.vdjstems / Audio)
                    <input id="pmModalUploadInput" type="file" accept="${FILE_ACCEPT}" class="hidden" />
                  </label>
                </div>

                <input id="pmSampleSearchInput" type="text" placeholder="Buscar canción o sample (ej. Gorillaz, Anyma, BASS DOMINO, VOZ, 808...)" class="w-full px-2.5 py-1.5 rounded bg-[#090c12] border border-slate-700 text-white select-text" />
                <div id="pmSampleCatalogGrid" class="grid grid-cols-2 sm:grid-cols-3 gap-1.5 max-h-40 overflow-y-auto pr-1"></div>
              </div>
            </div>

            <!-- COLUMNA DERECHA (5 cols): PAD DE EFECTOS EN VIVO AL LADO DEL EDITOR -->
            <div class="lg:col-span-5 p-3.5 bg-[#0d111a] flex flex-col justify-between gap-3">
              <div class="space-y-2.5">
                <div class="flex items-center justify-between border-b border-[#222c3f] pb-2">
                  <div>
                    <div class="text-xs font-extrabold tracking-wide text-sky-300 uppercase">🎛 Pad de Efectos del Sample</div>
                    <div class="text-[11px] text-slate-400">Mueve el Pad X/Y mientras escuchas el sample para procesarlo en vivo</div>
                  </div>
                  <button id="pmEdFxToggleBtn" type="button" class="px-3 py-1 rounded font-mono font-bold text-xs border transition-colors">
                    FX OFF
                  </button>
                </div>

                <!-- Modos del Pad X/Y -->
                <div class="grid grid-cols-2 gap-1.5" id="pmEdFxModeGrid"></div>

                <!-- PAD TÁCTIL 2D X/Y EN VIVO -->
                <div class="space-y-1">
                  <div id="pmEditorXyPad" class="akai-fx-xypad mx-auto">
                    <div class="absolute inset-x-0 top-1/2 h-px bg-sky-400/25 pointer-events-none"></div>
                    <div class="absolute inset-y-0 left-1/2 w-px bg-sky-400/25 pointer-events-none"></div>
                    <span id="pmXyAxisTop" class="absolute top-1.5 left-2 text-[10px] font-mono text-sky-300/80 pointer-events-none">Y: Eco 0%</span>
                    <span id="pmXyAxisBottom" class="absolute bottom-1.5 right-2 text-[10px] font-mono text-sky-300/80 pointer-events-none">X: Filtro 12h</span>
                    <div id="pmEditorXyPuck" class="akai-fx-puck" style="left: 50%; top: 100%;"></div>
                  </div>
                </div>

                <!-- 4 Controles Directos de Efectos del Sample -->
                <div class="bg-[#121826] border border-[#243049] rounded-lg p-2.5 space-y-2">
                  <div>
                    <div class="flex justify-between text-[11px] mb-0.5">
                      <span class="text-slate-300 font-semibold">Filtro (Izq: Graves LPF · Der: Agudos HPF)</span>
                      <span id="pmEdFxFilterLbl" class="font-mono text-sky-300">Neutro</span>
                    </div>
                    <input id="pmEdFxFilter" type="range" min="0" max="1" step="0.01" class="w-full accent-sky-400" />
                  </div>

                  <div>
                    <div class="flex justify-between text-[11px] mb-0.5">
                      <span class="text-slate-300 font-semibold">Eco Rítmico (Sincronizado al BPM)</span>
                      <span id="pmEdFxEchoLbl" class="font-mono text-sky-300">0%</span>
                    </div>
                    <input id="pmEdFxEcho" type="range" min="0" max="1" step="0.01" class="w-full accent-sky-400" />
                  </div>

                  <div>
                    <div class="flex justify-between text-[11px] mb-0.5">
                      <span class="text-slate-300 font-semibold">Reverb Espacial</span>
                      <span id="pmEdFxReverbLbl" class="font-mono text-sky-300">0%</span>
                    </div>
                    <input id="pmEdFxReverb" type="range" min="0" max="1" step="0.01" class="w-full accent-sky-400" />
                  </div>

                  <div>
                    <div class="flex justify-between text-[11px] mb-0.5">
                      <span class="text-slate-300 font-semibold">Drive / Saturación Punch</span>
                      <span id="pmEdFxDriveLbl" class="font-mono text-sky-300">0%</span>
                    </div>
                    <input id="pmEdFxDrive" type="range" min="0" max="1" step="0.01" class="w-full accent-sky-400" />
                  </div>
                </div>
              </div>

              <div class="flex items-center justify-between gap-2 pt-2 border-t border-[#222c3f]">
                <button id="pmEdFxResetBtn" type="button" class="px-3 py-1.5 rounded border border-slate-700 text-slate-300 hover:text-white">
                  ↺ Limpiar Efectos del Pad
                </button>
                <span class="text-[10px] text-slate-400 text-right">Los efectos quedan guardados en este Pad</span>
              </div>
            </div>

          </div>
        </div>
      </div>
    `;

    buildMacroKnobsDOM();
    buildMatrixPadsDOM();
    buildSceneLaunchDOM();
    buildQuantizeBarDOM();
    buildQuickColorBarDOM();
    buildEditorFxModeButtons();
    wirePadmasterEvents();
    wireEditorInteractiveWaveformAndFxPad();
    renderPadmasterAll();
  }

  // =========================================================================
  // 8 MACRO KNOBS + MATRIZ 8×8 + ESCENAS + QUANTIZE
  // =========================================================================
  const MACRO_DEFS = [
    {
      key: 'masterVol', label: 'VOLUMEN', defaultVal: 0.88,
      format: (v) => `${Math.round(v * 100)}%`,
      onChange: (v) => {
        pmState.macros.masterVol = v;
        applyAudioBusMacros();
        const b = bridge();
        if (b) b.sendVdjExecuteThrottled('pm_mvol', `sampler_volume_master ${v.toFixed(3)}`);
      }
    },
    {
      key: 'filter', label: 'FILTRO GLOBAL', defaultVal: 0.5,
      format: (v) => Math.abs(v - 0.5) < 0.03 ? '12:00 OFF' : (v < 0.5 ? `LPF ${Math.round((1 - v * 2) * 100)}%` : `HPF ${Math.round(((v - 0.5) * 2) * 100)}%`),
      onChange: (v) => {
        pmState.macros.filter = v;
        applyAudioBusMacros();
        const b = bridge();
        if (b) b.sendVdjExecuteThrottled('pm_sfilter', `effect_slider 'sampler' 'filter' 1 ${v.toFixed(3)}`);
      }
    },
    {
      key: 'resonance', label: 'RESONANCIA', defaultVal: 0.18,
      format: (v) => `Q ${(0.7 + v * 10.5).toFixed(1)}`,
      onChange: (v) => { pmState.macros.resonance = v; applyAudioBusMacros(); }
    },
    {
      key: 'globalPitch', label: 'TONO GLOBAL', defaultVal: 0.5,
      format: (v) => { const st = Math.round((v - 0.5) * 24); return st === 0 ? '0 ST' : (st > 0 ? `+${st} ST` : `${st} ST`); },
      onChange: (v) => { pmState.macros.globalPitch = Math.round(v * 24) / 24; }
    },
    {
      key: 'echoSend', label: 'ECO GLOBAL', defaultVal: 0.0,
      format: (v) => `${Math.round(v * 100)}%`,
      onChange: (v) => {
        pmState.macros.echoSend = v;
        applyAudioBusMacros();
        const b = bridge();
        if (b) b.sendVdjExecuteThrottled('pm_secho', `effect_slider 'sampler' 'echo' 1 ${v.toFixed(3)}`);
      }
    },
    {
      key: 'reverbSend', label: 'REVERB GLOBAL', defaultVal: 0.12,
      format: (v) => `${Math.round(v * 100)}%`,
      onChange: (v) => {
        pmState.macros.reverbSend = v;
        applyAudioBusMacros();
        const b = bridge();
        if (b) b.sendVdjExecuteThrottled('pm_srev', `effect_slider 'sampler' 'reverb' 1 ${v.toFixed(3)}`);
      }
    },
    {
      key: 'padTrimStart', label: 'INICIO PAD', isPadScoped: true, defaultVal: 0.0,
      getVal: () => pmState.pads[pmState.selectedPad]?.trimStart || 0,
      format: (v) => `${Math.round(v * 100)}%`,
      onChange: (v) => {
        const pad = pmState.pads[pmState.selectedPad];
        if (!pad) return;
        pad.trimStart = Math.min(pad.trimEnd - 0.03, Math.max(0, v));
        drawSelectedWaveform();
        drawEditorWaveform();
      }
    },
    {
      key: 'padTrimEnd', label: 'FIN PAD', isPadScoped: true, defaultVal: 1.0,
      getVal: () => pmState.pads[pmState.selectedPad]?.trimEnd ?? 1,
      format: (v) => `${Math.round(v * 100)}%`,
      onChange: (v) => {
        const pad = pmState.pads[pmState.selectedPad];
        if (!pad) return;
        pad.trimEnd = Math.max(pad.trimStart + 0.03, Math.min(1, v));
        drawSelectedWaveform();
        drawEditorWaveform();
      }
    }
  ];

  function buildMacroKnobsDOM() {
    const strip = document.getElementById('pmMacroStrip');
    strip.innerHTML = '';
    macroDomRefs.length = 0;

    MACRO_DEFS.forEach((def) => {
      const wrap = document.createElement('div');
      wrap.className = 'flex flex-col items-center gap-1';

      const oled = document.createElement('div');
      oled.className = 'akai-oled-strip w-full px-1.5 py-1 text-center';
      const titleEl = document.createElement('div');
      titleEl.className = 'text-[9px] tracking-wider text-slate-400 font-mono truncate';
      titleEl.textContent = def.label;
      const valEl = document.createElement('div');
      valEl.className = 'text-[11px] font-mono font-bold text-sky-300 truncate';
      const barBg = document.createElement('div');
      barBg.className = 'h-1 bg-slate-800 rounded-full overflow-hidden mt-0.5';
      const barFill = document.createElement('div');
      barFill.className = 'h-full bg-sky-400';
      barBg.appendChild(barFill);
      oled.append(titleEl, valEl, barBg);

      const knob = document.createElement('div');
      knob.className = 'akai-encoder';
      knob.title = `${def.label} (arrastra arriba/abajo · doble clic centra)`;
      const ind = document.createElement('div');
      ind.className = 'akai-encoder-indicator';
      knob.appendChild(ind);

      const getCurrent = () => def.isPadScoped ? def.getVal() : pmState.macros[def.key];

      let startY = 0, startVal = 0;
      knob.addEventListener('pointerdown', (e) => {
        e.preventDefault();
        ensureAudioEngine();
        startY = e.clientY;
        startVal = getCurrent();
        knob.setPointerCapture(e.pointerId);
        const onMove = (ev) => {
          def.onChange(Math.max(0, Math.min(1, startVal + (startY - ev.clientY) / 130)));
          renderMacrosUI();
        };
        const onUp = (ev) => {
          knob.removeEventListener('pointermove', onMove);
          knob.removeEventListener('pointerup', onUp);
          try { knob.releasePointerCapture(ev.pointerId); } catch (_) {}
          savePmState();
        };
        knob.addEventListener('pointermove', onMove);
        knob.addEventListener('pointerup', onUp);
      });
      knob.addEventListener('dblclick', () => {
        def.onChange(def.defaultVal);
        renderMacrosUI();
        savePmState();
      });

      wrap.append(oled, knob);
      strip.appendChild(wrap);
      macroDomRefs.push({ def, valEl, barFill, ind, getCurrent });
    });
  }

  function renderMacrosUI() {
    macroDomRefs.forEach((ref) => {
      const v = ref.getCurrent();
      ref.valEl.textContent = ref.def.format(v);
      ref.barFill.style.width = `${Math.round(v * 100)}%`;
      ref.ind.style.transform = `rotate(${-135 + v * 270}deg)`;
    });
  }

  function buildMatrixPadsDOM() {
    const grid = document.getElementById('pmMatrixGrid');
    grid.innerHTML = '';

    for (let idx = 0; idx < 64; idx++) {
      const btn = document.createElement('button');
      btn.type = 'button';
      btn.className = 'akai-pad is-empty';

      const topRow = document.createElement('div');
      topRow.className = 'flex items-center justify-between gap-1 w-full text-[9px] font-mono leading-none opacity-85 pointer-events-none';
      const numSpan = document.createElement('span');
      numSpan.textContent = String(idx + 1).padStart(2, '0');
      const badgeSpan = document.createElement('span');
      topRow.append(numSpan, badgeSpan);

      const nameDiv = document.createElement('div');
      nameDiv.className = 'text-[10px] sm:text-[11px] font-extrabold leading-tight truncate w-full pointer-events-none mt-0.5';

      const prog = document.createElement('div');
      prog.className = 'akai-pad-progress';
      prog.style.width = '0%';

      btn.append(topRow, nameDiv, prog);

      let heldActive = false;
      const releaseHold = (ev) => {
        if (!heldActive) return;
        heldActive = false;
        if (ev && btn.hasPointerCapture?.(ev.pointerId)) {
          try { btn.releasePointerCapture(ev.pointerId); } catch (_) {}
        }
        const pad = pmState.pads[idx];
        const mode = getEffectiveLaunchMode(pad);
        if (mode === 'hold' || mode === 'stutter') stopPadVoice(idx, true, false);
      };

      btn.addEventListener('pointerdown', (e) => {
        if (e.button === 2) return;
        e.preventDefault();
        ensureAudioEngine();

        if (e.shiftKey) {
          selectPad(idx);
          openPadEditorModal(idx);
          return;
        }

        const tool = pmState.leftToolMode;
        if (tool === 'pause') {
          selectPad(idx, true);
          togglePlayPausePad(idx, false);
          return;
        }
        if (tool === 'select') { selectPad(idx); return; }
        if (tool === 'edit') { selectPad(idx); openPadEditorModal(idx); return; }
        if (tool === 'delete') {
          stopPadVoice(idx, true, false);
          pmState.pads[idx] = createEmptyPad(idx);
          savePmState();
          renderPadmasterAll();
          return;
        }
        if (tool === 'mute') {
          pmState.pads[idx].muted = !pmState.pads[idx].muted;
          if (pmState.pads[idx].muted) stopPadVoice(idx, true, false);
          savePmState();
          updatePadVisualState(idx);
          return;
        }
        if (tool === 'clipstop') { stopPadVoice(idx, true, false); return; }
        if (tool === 'copy') {
          if (copySourcePadIdx === null) {
            copySourcePadIdx = idx;
            selectPad(idx);
            const b = bridge();
            if (b) b.setInspector(`⎘ COPIAR: Pad #${idx + 1} copiado. Toca ahora el pad donde lo quieres pegar.`);
          } else {
            const srcPad = pmState.pads[copySourcePadIdx];
            pmState.pads[idx] = JSON.parse(JSON.stringify({ ...srcPad, id: idx }));
            copySourcePadIdx = null;
            pmState.leftToolMode = 'launch';
            selectPad(idx);
            savePmState();
            renderPadmasterAll();
          }
          return;
        }

        selectPad(idx, true);
        const pad = pmState.pads[idx];
        const mode = getEffectiveLaunchMode(pad);
        if (mode === 'hold' || mode === 'stutter') {
          heldActive = true;
          try { btn.setPointerCapture(e.pointerId); } catch (_) {}
        }
        requestPadTrigger(idx);
      });

      btn.addEventListener('pointerup', releaseHold);
      btn.addEventListener('pointercancel', releaseHold);
      btn.addEventListener('lostpointercapture', () => releaseHold(null));

      btn.addEventListener('contextmenu', (e) => {
        e.preventDefault();
        selectPad(idx);
        openPadEditorModal(idx);
      });

      btn.addEventListener('dragover', (e) => { e.preventDefault(); btn.classList.add('is-dragover'); });
      btn.addEventListener('dragleave', () => btn.classList.remove('is-dragover'));
      btn.addEventListener('drop', (e) => {
        e.preventDefault();
        btn.classList.remove('is-dragover');
        const file = e.dataTransfer?.files?.[0];
        if (file) handleDroppedAudioFile(idx, file);
      });

      grid.appendChild(btn);
      padDomElements[idx] = { btn, numSpan, badgeSpan, nameDiv, prog };
    }
  }

  function updatePadVisualState(idx) {
    const el = padDomElements[idx];
    const pad = pmState.pads[idx];
    if (!el || !pad) return;

    const isLoaded = pad.sourceType !== 'empty' || pad.vdjSlot > 0;
    const isPlaying = activeVoices.has(idx);
    const isPaused = pausedPositions.has(idx);
    const isQueued = queuedTimers.has(idx);
    const isSelected = pmState.selectedPad === idx;
    const anySolo = pmState.pads.some(p => p.solo);
    const effectivelyMuted = pad.muted || (anySolo && !pad.solo);

    el.btn.className = 'akai-pad';
    if (!isLoaded) {
      el.btn.classList.add('is-empty');
      el.btn.style.background = '';
      el.btn.style.boxShadow = '';
      el.btn.style.borderColor = '';
      el.nameDiv.textContent = '+ Vacío';
      el.badgeSpan.textContent = '';
      el.prog.style.width = '0%';
    } else {
      el.btn.classList.add('is-loaded');
      const col = pad.color || '#00d4ff';
      el.btn.style.background = `radial-gradient(circle at 50% 42%, #ffffff 0%, ${col} 46%, ${hexToRgba(col, 0.84)} 100%)`;
      el.btn.style.borderColor = isPlaying ? '#ffffff' : col;
      el.btn.style.boxShadow = isPlaying
        ? `0 0 18px ${col}, inset 0 0 12px rgba(255,255,255,0.9)`
        : `0 0 8px ${hexToRgba(col, 0.35)}, inset 0 1px 2px rgba(255,255,255,0.55)`;

      el.nameDiv.textContent = pad.name || (pad.vdjSlot ? `VDJ Slot ${pad.vdjSlot}` : 'Sample');

      const mode = getEffectiveLaunchMode(pad);
      const modeSym = isPaused ? '⏸' : mode === 'loop' ? '↻' : mode === 'hold' ? '⚡' : mode === 'stutter' ? '≋' : '▶';
      const fxTag = pad.fx?.enabled ? 'FX' : '';
      const stemTag = pad.stemBaseId ? 'S' : '';
      el.badgeSpan.textContent = [fxTag, stemTag, pad.muted ? 'M' : modeSym].filter(Boolean).join(' ');
    }

    if (isPlaying) el.btn.classList.add('is-playing');
    if (isPaused) el.btn.classList.add('is-paused');
    if (isQueued) el.btn.classList.add('is-queued');
    if (isSelected) el.btn.classList.add('is-selected');
    if (effectivelyMuted && isLoaded) el.btn.classList.add('is-muted');
    if (!isPlaying && !isPaused) el.prog.style.width = '0%';
  }

  function buildSceneLaunchDOM() {
    const col = document.getElementById('pmSceneLaunchCol');
    col.innerHTML = '';
    for (let r = 0; r < 8; r++) {
      const btn = document.createElement('button');
      btn.type = 'button';
      btn.className = 'akai-hw-btn px-1.5 py-1.5 flex items-center justify-between gap-1';
      btn.innerHTML = `<span>FILA</span><span class="text-sky-400 font-mono">${r + 1}▸</span>`;
      btn.title = `Disparar fila ${r + 1} completa · Clic derecho detiene toda la fila`;
      btn.addEventListener('click', () => { ensureAudioEngine(); triggerSceneRow(r); });
      btn.addEventListener('contextmenu', (e) => {
        e.preventDefault();
        for (let c = 0; c < 8; c++) stopPadVoice(r * 8 + c, true, false);
      });
      col.appendChild(btn);
    }
  }

  function buildQuantizeBarDOM() {
    const bar = document.getElementById('pmQuantizeBar');
    bar.innerHTML = '';
    QUANTIZE_OPTIONS.forEach((q) => {
      const wrap = document.createElement('div');
      wrap.className = 'flex flex-col gap-1';
      const btn = document.createElement('button');
      btn.type = 'button';
      btn.className = 'akai-q-btn text-center';
      btn.style.background = `linear-gradient(180deg, ${hexToRgba(q.color, 0.85)} 0%, ${hexToRgba(q.color, 0.45)} 100%)`;
      btn.innerHTML = `<div class="text-[10px] font-black text-white drop-shadow">${q.num} · ${q.label}</div>`;
      const led = document.createElement('div');
      led.className = 'akai-led-underbar';
      led.dataset.qled = q.id;
      btn.addEventListener('click', () => {
        pmState.quantize = q.id;
        savePmState();
        renderQuantizeBarUI();
      });
      wrap.append(btn, led);
      bar.appendChild(wrap);
    });
  }

  function renderQuantizeBarUI() {
    document.querySelectorAll('[data-qled]').forEach((el) => {
      el.classList.toggle('is-lit', el.dataset.qled === pmState.quantize);
    });
  }

  function buildQuickColorBarDOM() {
    const bar = document.getElementById('pmQuickColorBar');
    bar.innerHTML = '';
    AKAI_COLORS.slice(0, 8).forEach((c) => {
      const sw = document.createElement('button');
      sw.type = 'button';
      sw.className = 'w-3.5 h-3.5 rounded-sm border border-white/30 hover:scale-110 transition-transform';
      sw.style.background = c.hex;
      sw.title = c.label;
      sw.addEventListener('click', () => {
        const pad = pmState.pads[pmState.selectedPad];
        if (!pad) return;
        pad.color = c.hex;
        savePmState();
        updatePadVisualState(pmState.selectedPad);
        drawSelectedWaveform();
      });
      bar.appendChild(sw);
    });
  }

  function selectPad(idx, skipWaveIfSame = false) {
    const prev = pmState.selectedPad;
    if (skipWaveIfSame && prev === idx) {
      renderTransportStatusUI();
      return;
    }
    pmState.selectedPad = idx;
    updatePadVisualState(prev);
    updatePadVisualState(idx);
    renderScreenHeaderUI();
    renderMacrosUI();
    renderTransportStatusUI();
    drawSelectedWaveform();
  }

  function renderTransportStatusUI() {
    const idx = pmState.selectedPad;
    const isPlaying = activeVoices.has(idx);
    const isPaused = pausedPositions.has(idx);

    const mainBtn = document.getElementById('pmPlayPausePadBtn');
    if (mainBtn) {
      if (isPlaying) {
        mainBtn.textContent = '⏸ PAUSA';
        mainBtn.className = 'px-2.5 py-1 rounded bg-amber-400 hover:bg-amber-300 text-slate-950 font-extrabold text-[11px] shadow';
      } else if (isPaused) {
        mainBtn.textContent = '▶ CONTINUAR';
        mainBtn.className = 'px-2.5 py-1 rounded bg-emerald-400 hover:bg-emerald-300 text-slate-950 font-extrabold text-[11px] shadow animate-pulse';
      } else {
        mainBtn.textContent = '▶ PLAY';
        mainBtn.className = 'px-2.5 py-1 rounded bg-emerald-500 hover:bg-emerald-400 text-slate-950 font-extrabold text-[11px] shadow';
      }
    }

    const edBtn = document.getElementById('pmEdPlayPauseBtn');
    if (edBtn) {
      if (isPlaying) edBtn.textContent = '⏸ PAUSAR SAMPLE';
      else if (isPaused) edBtn.textContent = '▶ CONTINUAR DESDE PAUSA';
      else edBtn.textContent = '▶ ESCUCHAR SAMPLE';
    }

    const pauseAllBtn = document.getElementById('pmPauseAllBtn');
    if (pauseAllBtn) {
      if (activeVoices.size === 0 && pausedPositions.size > 0) {
        pauseAllBtn.textContent = `▶ REANUDAR (${pausedPositions.size})`;
      } else {
        pauseAllBtn.textContent = '⏸ PAUSA';
      }
    }
  }

  function renderScreenHeaderUI() {
    const pad = pmState.pads[pmState.selectedPad];
    if (!pad) return;
    document.getElementById('pmSelectedPadBadge').textContent = `PAD ${String(pad.id + 1).padStart(2, '0')}`;
    document.getElementById('pmScreenPadTitle').textContent = pad.name || (pad.sourceType === 'empty' ? 'Pad Vacío — pulsa «✎ EDITAR + FX»' : 'Sample');

    const meta = [];
    if (pad.stemBaseId) meta.push(`STEM:${pad.stemPart.toUpperCase()}`);
    if (pad.fx?.enabled) meta.push('FX ON');
    if (pad.reverse) meta.push('REV');
    if (pad.pitch !== 0) meta.push(`${pad.pitch > 0 ? '+' : ''}${pad.pitch}ST`);
    document.getElementById('pmScreenPadMeta').textContent = meta.join(' · ');

    document.getElementById('pmPadBusBadge').textContent = `PAD ${pad.id + 1} → ${pad.xfaderBus === 'THRU' ? 'DIRECTO' : pad.xfaderBus}`;
    document.querySelectorAll('.pm-bus-btn').forEach((b) => {
      b.classList.toggle('is-active', b.dataset.pmBus === pad.xfaderBus);
    });

    // Píldoras rápidas para cambiar entre VOZ / MELODÍA / BAJO / KICK / HAT directo en la pantalla principal!
    const pills = document.getElementById('pmQuickStemPills');
    if (pills) {
      if (pad.stemBaseId && pad.stemBaseUrl) {
        pills.classList.remove('hidden');
        pills.innerHTML = '';
        STEM_PARTS.slice(0, 6).forEach((sp) => {
          const b = document.createElement('button');
          b.type = 'button';
          const active = pad.stemPart === sp.id;
          b.className = `px-1.5 py-0.5 rounded text-[9px] font-bold transition-colors ${active ? 'bg-sky-500 text-slate-950' : 'text-slate-300 hover:bg-slate-800'}`;
          b.textContent = sp.short;
          b.title = `Cambiar este pad a ${sp.label}`;
          b.addEventListener('click', (e) => {
            e.stopPropagation();
            const wasPlaying = activeVoices.has(pad.id);
            stopPadVoice(pad.id, false, false);
            assignStemTrackToPad(pad, { id: pad.stemBaseId, baseUrl: pad.stemBaseUrl, name: pad.stemTrackName || pad.name }, sp.id);
            savePmState();
            renderPadmasterAll();
            if (wasPlaying) firePadNow(pad.id);
          });
          pills.appendChild(b);
        });
      } else {
        pills.classList.add('hidden');
      }
    }
  }

  // Dibujo compartido de forma de onda con aguja Play/Pausa y barras Verde (Inicio) / Roja (Fin)
  async function renderWaveformToCanvas(canvas, pad, playheadRatio = null) {
    if (!canvas) return;
    const ctx2d = canvas.getContext('2d');
    const W = canvas.width;
    const H = canvas.height;
    ctx2d.clearRect(0, 0, W, H);

    ctx2d.strokeStyle = 'rgba(51, 65, 85, 0.35)';
    ctx2d.lineWidth = 1;
    for (let g = 1; g < 8; g++) {
      const x = (W / 8) * g;
      ctx2d.beginPath(); ctx2d.moveTo(x, 0); ctx2d.lineTo(x, H); ctx2d.stroke();
    }
    ctx2d.beginPath(); ctx2d.moveTo(0, H / 2); ctx2d.lineTo(W, H / 2); ctx2d.stroke();

    if (!pad || (pad.sourceType === 'empty' && !pad.vdjSlot)) {
      ctx2d.fillStyle = '#94a3b8';
      ctx2d.font = '12px monospace';
      ctx2d.fillText('Elige uno de tus Stems (.vdjstems) o arrastra un audio aquí', 16, H / 2 + 4);
      return;
    }

    const buf = await resolvePadBuffer(pad);
    if (!buf) {
      ctx2d.fillStyle = pad.color || '#38bdf8';
      ctx2d.font = '12px monospace';
      ctx2d.fillText(`Cargando audio / Slot VDJ #${pad.vdjSlot || (pad.id + 1)}...`, 16, H / 2 + 4);
      return;
    }

    const ch = buf.getChannelData(0);
    const step = Math.max(1, Math.floor(ch.length / W));
    const col = pad.color || '#38bdf8';

    ctx2d.strokeStyle = col;
    ctx2d.lineWidth = 1.35;
    ctx2d.beginPath();
    for (let x = 0; x < W; x++) {
      let min = 1.0, max = -1.0;
      const base = x * step;
      for (let j = 0; j < step && base + j < ch.length; j++) {
        const v = ch[base + j];
        if (v < min) min = v;
        if (v > max) max = v;
      }
      ctx2d.moveTo(x, ((1 - max) * 0.5) * (H - 8) + 4);
      ctx2d.lineTo(x, ((1 - min) * 0.5) * (H - 8) + 4);
    }
    ctx2d.stroke();

    const sx = pad.trimStart * W;
    const ex = pad.trimEnd * W;
    ctx2d.fillStyle = 'rgba(2, 6, 23, 0.74)';
    if (sx > 0) ctx2d.fillRect(0, 0, sx, H);
    if (ex < W) ctx2d.fillRect(ex, 0, W - ex, H);

    // Manija Verde (INICIO)
    ctx2d.strokeStyle = '#22c55e';
    ctx2d.lineWidth = 2.5;
    ctx2d.beginPath(); ctx2d.moveTo(sx, 0); ctx2d.lineTo(sx, H); ctx2d.stroke();
    ctx2d.fillStyle = '#22c55e';
    ctx2d.fillRect(sx, 0, 10, 12);

    // Manija Roja (FIN)
    ctx2d.strokeStyle = '#f43f5e';
    ctx2d.lineWidth = 2.5;
    ctx2d.beginPath(); ctx2d.moveTo(ex, 0); ctx2d.lineTo(ex, H); ctx2d.stroke();
    ctx2d.fillStyle = '#f43f5e';
    ctx2d.fillRect(Math.max(0, ex - 10), H - 12, 10, 12);

    // Aguja Amarilla de Reproducción / Pausa
    if (playheadRatio !== null && playheadRatio >= 0 && playheadRatio <= 1) {
      const px = playheadRatio * W;
      ctx2d.strokeStyle = '#facc15';
      ctx2d.lineWidth = 2;
      ctx2d.beginPath(); ctx2d.moveTo(px, 0); ctx2d.lineTo(px, H); ctx2d.stroke();
    }
  }

  function getPadPlayheadRatio(padIdx) {
    const v = activeVoices.get(padIdx);
    if (v && v.bufDuration > 0) {
      return getCurrentVoiceOffsetSec(v) / v.bufDuration;
    }
    const p = pausedPositions.get(padIdx);
    const pad = pmState.pads[padIdx];
    const cached = pad ? decodedBufferCache.get(pad.sampleId || pad.sampleUrl || `synth::${pad.synthId}`) : null;
    if (p && cached && cached.duration > 0) {
      return p.offsetSec / cached.duration;
    }
    return null;
  }

  function drawSelectedWaveform() {
    renderWaveformToCanvas(
      document.getElementById('pmWaveformCanvas'),
      pmState.pads[pmState.selectedPad],
      getPadPlayheadRatio(pmState.selectedPad)
    );
  }

  function drawEditorWaveform() {
    const bd = document.getElementById('pmEditorBackdrop');
    if (!bd || bd.classList.contains('hidden')) return;
    renderWaveformToCanvas(
      document.getElementById('pmEditorWaveCanvas'),
      pmState.pads[pmState.selectedPad],
      getPadPlayheadRatio(pmState.selectedPad)
    );
  }

  // =========================================================================
  // ESTUDIO DE EDICIÓN SENCILLA + PAD DE EFECTOS X/Y EN VIVO AL LADO
  // =========================================================================
  function buildEditorFxModeButtons() {
    const grid = document.getElementById('pmEdFxModeGrid');
    if (!grid) return;
    grid.innerHTML = '';
    PAD_FX_MODES.forEach((m) => {
      const btn = document.createElement('button');
      btn.type = 'button';
      btn.dataset.fxmode = m.id;
      btn.className = 'pm-ed-fxmode-btn px-2.5 py-1.5 rounded border text-left font-bold text-[11px] transition-colors';
      btn.textContent = m.label;
      btn.addEventListener('click', () => {
        const pad = pmState.pads[pmState.selectedPad];
        if (!pad) return;
        pad.fx.mode = m.id;
        pad.fx.enabled = true;
        applyXyToPadFx(pad, pad.fx.x, pad.fx.y);
        savePmState();
        renderEditorFxPanelUI();
      });
      grid.appendChild(btn);
    });
  }

  function applyXyToPadFx(pad, x, y) {
    pad.fx.x = x;
    pad.fx.y = y;
    pad.fx.enabled = true;
    pad.fx.filter = x;

    if (pad.fx.mode === 'filter_echo') {
      pad.fx.echo = y;
    } else if (pad.fx.mode === 'reverb_filter') {
      pad.fx.reverb = y;
    } else if (pad.fx.mode === 'crush_filter') {
      pad.fx.drive = y;
    } else if (pad.fx.mode === 'jet_echo') {
      pad.fx.echo = y * 0.85;
      pad.fx.reverb = y * 0.45;
    }

    const liveVoice = activeVoices.get(pad.id);
    if (liveVoice) applyLivePadFxToVoice(pad, liveVoice);
    updatePadVisualState(pad.id);
  }

  function renderEditorFxPanelUI() {
    const pad = pmState.pads[pmState.selectedPad];
    if (!pad) return;
    if (!pad.fx) pad.fx = createDefaultPadFx();
    const fx = pad.fx;

    const toggleBtn = document.getElementById('pmEdFxToggleBtn');
    if (toggleBtn) {
      toggleBtn.textContent = fx.enabled ? '⚡ FX ACTIVO' : 'FX APAGADO';
      toggleBtn.className = `px-3 py-1 rounded font-mono font-bold text-xs border transition-colors ${
        fx.enabled ? 'bg-sky-500 text-slate-950 border-sky-400 shadow' : 'bg-slate-900 text-slate-400 border-slate-700'
      }`;
    }

    document.querySelectorAll('.pm-ed-fxmode-btn').forEach((b) => {
      const on = b.dataset.fxmode === fx.mode;
      b.className = `pm-ed-fxmode-btn px-2.5 py-1.5 rounded border text-left font-bold text-[11px] transition-colors ${
        on ? 'bg-sky-500/20 border-sky-400 text-white' : 'bg-[#090c12] border-slate-800 text-slate-400 hover:text-white'
      }`;
    });

    const xyBox = document.getElementById('pmEditorXyPad');
    const puck = document.getElementById('pmEditorXyPuck');
    if (xyBox && puck) {
      xyBox.classList.toggle('is-fx-on', fx.enabled);
      puck.style.left = `${(fx.x * 100).toFixed(1)}%`;
      puck.style.top = `${((1 - fx.y) * 100).toFixed(1)}%`;
      puck.style.opacity = fx.enabled ? '1' : '0.45';
    }

    const modeInfo = PAD_FX_MODES.find(m => m.id === fx.mode) || PAD_FX_MODES[0];
    const fTxt = Math.abs(fx.filter - 0.5) < 0.03 ? 'Neutro' : (fx.filter < 0.5 ? `LPF ${Math.round((1 - fx.filter * 2) * 100)}%` : `HPF ${Math.round(((fx.filter - 0.5) * 2) * 100)}%`);
    document.getElementById('pmXyAxisTop').textContent = `${modeInfo.yName}: ${Math.round(fx.y * 100)}%`;
    document.getElementById('pmXyAxisBottom').textContent = `${modeInfo.xName}: ${fTxt}`;

    document.getElementById('pmEdFxFilter').value = String(fx.filter);
    document.getElementById('pmEdFxFilterLbl').textContent = fTxt;
    document.getElementById('pmEdFxEcho').value = String(fx.echo);
    document.getElementById('pmEdFxEchoLbl').textContent = `${Math.round(fx.echo * 100)}%`;
    document.getElementById('pmEdFxReverb').value = String(fx.reverb);
    document.getElementById('pmEdFxReverbLbl').textContent = `${Math.round(fx.reverb * 100)}%`;
    document.getElementById('pmEdFxDrive').value = String(fx.drive);
    document.getElementById('pmEdFxDriveLbl').textContent = `${Math.round(fx.drive * 100)}%`;
  }

  function wireEditorInteractiveWaveformAndFxPad() {
    // 1. Arrastrar Inicio (Verde), Fin (Rojo) o hacer clic para saltar en la onda del Editor
    const edWave = document.getElementById('pmEditorWaveCanvas');
    let dragMode = null; // 'start' | 'end' | 'seek'

    edWave.addEventListener('pointerdown', (e) => {
      e.preventDefault();
      ensureAudioEngine();
      const pad = pmState.pads[pmState.selectedPad];
      if (!pad || pad.sourceType === 'empty') return;

      const rect = edWave.getBoundingClientRect();
      const ratio = Math.max(0, Math.min(1, (e.clientX - rect.left) / rect.width));
      const distStart = Math.abs(ratio - pad.trimStart) * rect.width;
      const distEnd = Math.abs(ratio - pad.trimEnd) * rect.width;

      if (distStart <= 16) dragMode = 'start';
      else if (distEnd <= 16) dragMode = 'end';
      else dragMode = 'seek';

      edWave.setPointerCapture(e.pointerId);

      const applyRatio = (r) => {
        if (dragMode === 'start') {
          pad.trimStart = Math.min(pad.trimEnd - 0.02, Math.max(0, r));
        } else if (dragMode === 'end') {
          pad.trimEnd = Math.max(pad.trimStart + 0.02, Math.min(1, r));
        }
        renderMacrosUI();
        drawEditorWaveform();
        drawSelectedWaveform();
      };

      if (dragMode === 'seek') {
        resolvePadBuffer(pad).then((buf) => {
          if (!buf) return;
          const targetSec = Math.max(pad.trimStart * buf.duration, Math.min(pad.trimEnd * buf.duration, ratio * buf.duration));
          firePadNow(pad.id, targetSec, true);
        });
      } else {
        applyRatio(ratio);
      }

      const onMove = (ev) => {
        if (dragMode === 'seek') return;
        const r = Math.max(0, Math.min(1, (ev.clientX - rect.left) / rect.width));
        applyRatio(r);
      };
      const onUp = (ev) => {
        edWave.removeEventListener('pointermove', onMove);
        edWave.removeEventListener('pointerup', onUp);
        try { edWave.releasePointerCapture(ev.pointerId); } catch (_) {}
        dragMode = null;
        savePmState();
      };
      edWave.addEventListener('pointermove', onMove);
      edWave.addEventListener('pointerup', onUp);
    });

    // También clic directo en la onda de la pantalla principal para saltar a cualquier segundo!
    const mainWave = document.getElementById('pmWaveformCanvas');
    mainWave.addEventListener('pointerdown', async (e) => {
      ensureAudioEngine();
      const pad = pmState.pads[pmState.selectedPad];
      if (!pad || pad.sourceType === 'empty') return;
      const buf = await resolvePadBuffer(pad);
      if (!buf) return;
      const rect = mainWave.getBoundingClientRect();
      const ratio = Math.max(0, Math.min(1, (e.clientX - rect.left) / rect.width));
      const sec = Math.max(pad.trimStart * buf.duration, Math.min(pad.trimEnd * buf.duration - 0.02, ratio * buf.duration));
      firePadNow(pad.id, sec, false);
    });

    // 2. Pad Táctil 2D X/Y de Efectos en Vivo al lado del Editor
    const xyPad = document.getElementById('pmEditorXyPad');
    const moveXy = (clientX, clientY) => {
      const pad = pmState.pads[pmState.selectedPad];
      if (!pad) return;
      const rect = xyPad.getBoundingClientRect();
      const x = Math.max(0, Math.min(1, (clientX - rect.left) / rect.width));
      const y = Math.max(0, Math.min(1, 1 - (clientY - rect.top) / rect.height));
      applyXyToPadFx(pad, x, y);
      renderEditorFxPanelUI();
    };

    xyPad.addEventListener('pointerdown', (e) => {
      e.preventDefault();
      ensureAudioEngine();
      xyPad.setPointerCapture(e.pointerId);
      moveXy(e.clientX, e.clientY);

      // Si el sample no estaba sonando mientras mueves el Pad de Efectos, dispáralo automáticamente para que lo escuches en vivo!
      if (!activeVoices.has(pmState.selectedPad)) {
        togglePlayPausePad(pmState.selectedPad, true);
      }

      const onMove = (ev) => moveXy(ev.clientX, ev.clientY);
      const onUp = (ev) => {
        xyPad.removeEventListener('pointermove', onMove);
        xyPad.removeEventListener('pointerup', onUp);
        try { xyPad.releasePointerCapture(ev.pointerId); } catch (_) {}
        savePmState();
      };
      xyPad.addEventListener('pointermove', onMove);
      xyPad.addEventListener('pointerup', onUp);
    });

    xyPad.addEventListener('dblclick', () => {
      const pad = pmState.pads[pmState.selectedPad];
      if (!pad) return;
      applyXyToPadFx(pad, 0.5, 0.0);
      renderEditorFxPanelUI();
      savePmState();
    });
  }

  function openPadEditorModal(padIdx) {
    selectPad(padIdx, true);
    const pad = pmState.pads[padIdx];

    document.getElementById('pmModalBadge').textContent = `PAD ${String(padIdx + 1).padStart(2, '0')}`;
    document.getElementById('pmModalTitle').textContent = pad.name ? `Editando: ${pad.name}` : `Configurar Pad #${padIdx + 1}`;
    document.getElementById('pmEditName').value = pad.name;
    document.getElementById('pmEditLaunchMode').value = pad.launchMode || 'default';
    document.getElementById('pmEditColorRowChk').checked = false;
    document.getElementById('pmEditGain').value = String(pad.gain);
    document.getElementById('pmEditGainLbl').textContent = `${Math.round(pad.gain * 100)}%`;
    document.getElementById('pmEditPitch').value = String(pad.pitch);
    document.getElementById('pmEditPitchLbl').textContent = `${pad.pitch > 0 ? '+' : ''}${pad.pitch} ST`;
    document.getElementById('pmEdReverseBtn').classList.toggle('is-active', Boolean(pad.reverse));

    renderEditorStemSectionUI();
    renderModalColorSwatches();
    renderEditorFxPanelUI();
    renderCatalogTabsUI();
    renderModalSampleCatalog(document.getElementById('pmSampleSearchInput').value || '');

    const bd = document.getElementById('pmEditorBackdrop');
    bd.classList.remove('hidden');
    bd.classList.add('flex');
    drawEditorWaveform();
    renderTransportStatusUI();
  }

  function closePadEditorModal() {
    const bd = document.getElementById('pmEditorBackdrop');
    bd.classList.add('hidden');
    bd.classList.remove('flex');
    savePmState();
    renderPadmasterAll();
  }

  function renderEditorStemSectionUI() {
    const pad = pmState.pads[pmState.selectedPad];
    const box = document.getElementById('pmEdStemBox');
    const btns = document.getElementById('pmEdStemPartButtons');
    if (!pad || !box || !btns) return;

    if (!pad.stemBaseId || !pad.stemBaseUrl) {
      box.classList.add('hidden');
      return;
    }

    box.classList.remove('hidden');
    document.getElementById('pmEdStemTrackTitle').textContent = pad.stemTrackName || pad.name;
    btns.innerHTML = '';

    STEM_PARTS.forEach((sp) => {
      const b = document.createElement('button');
      b.type = 'button';
      const active = pad.stemPart === sp.id;
      b.className = `px-2 py-1.5 rounded font-bold text-[11px] border transition-colors ${
        active ? 'bg-sky-500 text-slate-950 border-sky-300 shadow' : 'bg-[#090d16] text-slate-200 border-slate-700 hover:bg-slate-800'
      }`;
      b.textContent = sp.label;
      b.addEventListener('click', async () => {
        ensureAudioEngine();
        stopPadVoice(pad.id, false, false);
        assignStemTrackToPad(pad, { id: pad.stemBaseId, baseUrl: pad.stemBaseUrl, name: pad.stemTrackName || 'Stem' }, sp.id);
        document.getElementById('pmEditName').value = pad.name;
        savePmState();
        renderEditorStemSectionUI();
        renderModalColorSwatches();
        updatePadVisualState(pad.id);
        renderScreenHeaderUI();
        await drawEditorWaveform();
        firePadNow(pad.id, null, true);
      });
      btns.appendChild(b);
    });
  }

  function renderModalColorSwatches() {
    const pad = pmState.pads[pmState.selectedPad];
    const box = document.getElementById('pmModalColorSwatches');
    if (!pad || !box) return;
    box.innerHTML = '';

    AKAI_COLORS.forEach((c) => {
      const b = document.createElement('button');
      b.type = 'button';
      const active = (pad.color || '').toLowerCase() === c.hex.toLowerCase();
      b.className = `w-6 h-6 rounded border-2 transition-transform ${active ? 'border-white scale-110' : 'border-transparent opacity-80 hover:opacity-100'}`;
      b.style.background = c.hex;
      b.title = c.label;
      b.addEventListener('click', () => {
        pad.color = c.hex;
        if (document.getElementById('pmEditColorRowChk').checked) {
          const rowStart = Math.floor(pad.id / 8) * 8;
          for (let k = 0; k < 8; k++) pmState.pads[rowStart + k].color = c.hex;
        }
        savePmState();
        renderModalColorSwatches();
        for (let k = 0; k < 64; k++) updatePadVisualState(k);
        drawEditorWaveform();
      });
      box.appendChild(b);
    });
  }

  function renderCatalogTabsUI() {
    document.querySelectorAll('.pm-cat-tab').forEach((b) => {
      const on = b.dataset.catTab === catalogTab;
      b.className = `pm-cat-tab px-2.5 py-1 rounded font-bold text-[11px] transition-colors ${
        on ? 'bg-sky-500 text-slate-950' : 'text-slate-400 hover:text-white'
      }`;
      if (b.dataset.catTab === 'stems') {
        b.textContent = `🎚 Tus Stems (${discoveredStems.length})`;
      } else if (b.dataset.catTab === 'samples') {
        b.textContent = `🎛 Samples VDJ (${discoveredSamples.length})`;
      }
    });
  }

  function renderModalSampleCatalog(query) {
    const grid = document.getElementById('pmSampleCatalogGrid');
    if (!grid) return;
    grid.innerHTML = '';
    const q = query.trim().toLowerCase();
    const pad = pmState.pads[pmState.selectedPad];

    let items = [];
    if (catalogTab === 'stems') {
      items = discoveredStems.map(st => ({ kind: 'vdjstems', title: st.name, badge: st.bank, stem: st }));
    } else if (catalogTab === 'samples') {
      items = discoveredSamples.map(s => ({ kind: 'url', title: s.name, badge: `${s.bank} · .${s.ext}`, sample: s }));
    } else {
      items = SYNTH_KIT.map(sk => ({ kind: 'synth', title: sk.name, badge: 'AKAI Studio Synth', synth: sk }));
    }

    const filtered = items.filter(it => !q || it.title.toLowerCase().includes(q) || it.badge.toLowerCase().includes(q));

    if (filtered.length === 0) {
      grid.innerHTML = `<div class="col-span-3 text-slate-400 py-3 text-center">No hay resultados para "${query}". Prueba en otra pestaña o sube un archivo.</div>`;
      return;
    }

    filtered.slice(0, 120).forEach((it) => {
      const btn = document.createElement('button');
      btn.type = 'button';
      const selected =
        (it.kind === 'vdjstems' && pad.stemBaseId === it.stem.id) ||
        (it.kind === 'url' && pad.sampleId === it.sample.id) ||
        (it.kind === 'synth' && pad.synthId === it.synth.id);

      btn.className = `p-2 rounded border text-left flex flex-col gap-0.5 transition-colors ${
        selected ? 'bg-sky-600 text-white border-sky-300' : 'bg-[#090c12] text-slate-200 border-slate-800 hover:bg-slate-800'
      }`;
      btn.innerHTML = `
        <div class="font-bold truncate text-[11px]">${it.title}</div>
        <div class="text-[10px] font-mono opacity-75 truncate">${it.badge}</div>
      `;
      btn.addEventListener('click', async () => {
        ensureAudioEngine();
        stopPadVoice(pad.id, false, false);
        pad.trimStart = 0;
        pad.trimEnd = 1;

        if (it.kind === 'vdjstems') {
          assignStemTrackToPad(pad, it.stem, pad.stemPart || 'vocal');
        } else if (it.kind === 'url') {
          pad.sourceType = 'url';
          pad.sampleId = it.sample.id;
          pad.sampleUrl = it.sample.url;
          pad.stemBaseId = it.sample.hasStems ? it.sample.stemId : '';
          pad.stemBaseUrl = it.sample.hasStems ? `/api/sample-audio?src=${encodeURIComponent(it.sample.stemId)}` : '';
          pad.stemTrackName = it.sample.hasStems ? it.sample.name : '';
          pad.stemPart = 'full';
          pad.synthId = '';
          pad.name = it.sample.name.slice(0, 18);
          pad.vdjBank = it.sample.vdjBank || '';
          pad.vdjSlot = it.sample.vdjSlot || 0;
        } else {
          pad.sourceType = 'synth';
          pad.synthId = it.synth.id;
          pad.sampleId = '';
          pad.sampleUrl = '';
          pad.stemBaseId = '';
          pad.stemBaseUrl = '';
          pad.name = it.synth.name;
          pad.color = it.synth.color;
          pad.vdjBank = '';
          pad.vdjSlot = 0;
        }

        document.getElementById('pmEditName').value = pad.name;
        document.getElementById('pmModalTitle').textContent = `Editando: ${pad.name}`;
        savePmState();
        renderEditorStemSectionUI();
        renderModalSampleCatalog(document.getElementById('pmSampleSearchInput').value || '');
        updatePadVisualState(pad.id);
        renderScreenHeaderUI();
        await drawEditorWaveform();
        firePadNow(pad.id, null, true);
      });
      grid.appendChild(btn);
    });
  }

  // =========================================================================
  // EVENTOS GENERALES DE CONSOLA Y ATAJOS
  // =========================================================================
  function wirePadmasterEvents() {
    document.querySelectorAll('.pm-engine-btn').forEach((btn) => {
      btn.addEventListener('click', () => {
        pmState.engineMode = btn.dataset.pmEngine;
        savePmState();
        renderTopControlsUI();
      });
    });

    document.querySelectorAll('.pm-lmode-btn').forEach((btn) => {
      btn.addEventListener('click', () => {
        pmState.globalLaunchMode = btn.dataset.pmLmode;
        savePmState();
        renderTopControlsUI();
        for (let i = 0; i < 64; i++) updatePadVisualState(i);
      });
    });

    document.querySelectorAll('.pm-tool-btn').forEach((btn) => {
      btn.addEventListener('click', () => {
        copySourcePadIdx = null;
        pmState.leftToolMode = btn.dataset.pmTool;
        renderTopControlsUI();
      });
    });

    document.querySelectorAll('.pm-bus-btn').forEach((btn) => {
      btn.addEventListener('click', () => {
        const pad = pmState.pads[pmState.selectedPad];
        if (!pad) return;
        pad.xfaderBus = btn.dataset.pmBus;
        savePmState();
        updatePadVisualState(pmState.selectedPad);
        renderScreenHeaderUI();
      });
    });

    // Crossfader A/B
    const xfTrack = document.getElementById('pmXfaderTrack');
    const updateXf = (clientX) => {
      const rect = xfTrack.getBoundingClientRect();
      pmState.xfader = Math.max(0, Math.min(1, (clientX - rect.left) / rect.width));
      ensureAudioEngine();
      applyAudioBusMacros();
      renderXfaderUI();
    };
    xfTrack.addEventListener('pointerdown', (e) => {
      e.preventDefault();
      xfTrack.setPointerCapture(e.pointerId);
      updateXf(e.clientX);
      const onMove = (ev) => updateXf(ev.clientX);
      const onUp = (ev) => {
        xfTrack.removeEventListener('pointermove', onMove);
        xfTrack.removeEventListener('pointerup', onUp);
        try { xfTrack.releasePointerCapture(ev.pointerId); } catch (_) {}
        savePmState();
      };
      xfTrack.addEventListener('pointermove', onMove);
      xfTrack.addEventListener('pointerup', onUp);
    });
    xfTrack.addEventListener('dblclick', () => {
      pmState.xfader = 0.5;
      applyAudioBusMacros();
      renderXfaderUI();
      savePmState();
    });

    // Botones principales de PLAY/PAUSA, STOP y EDITAR + FX
    document.getElementById('pmPlayPausePadBtn').addEventListener('click', () => {
      togglePlayPausePad(pmState.selectedPad, false);
    });
    document.getElementById('pmStopPadBtn').addEventListener('click', () => {
      stopPadVoice(pmState.selectedPad, true, false);
      drawSelectedWaveform();
    });
    document.getElementById('pmOpenEditorBtn').addEventListener('click', () => {
      openPadEditorModal(pmState.selectedPad);
    });

    document.getElementById('pmPauseAllBtn').addEventListener('click', togglePauseAllPads);
    document.getElementById('pmStopAllBtn').addEventListener('click', stopAllPads);

    document.getElementById('pmAutoFillBtn').addEventListener('click', async () => {
      try {
        const resp = await fetch('/api/samples', { cache: 'no-store' });
        if (resp.ok) {
          const data = await resp.json();
          discoveredSamples = data.samples || [];
          discoveredStems = data.stems || [];
          discoveredBanks = data.banks || [];
        }
      } catch (_) {}
      const n = populatePadsFromDiscoveredSamples(true);
      renderPadmasterAll();
      const b = bridge();
      if (b) b.setInspector(`✓ Sincronizado: ${discoveredStems.length} archivos .vdjstems y ${discoveredSamples.length} samples listos (${n} pads rellenados).`);
    });

    let masterRecActive = false;
    let masterRecPollTimer = null;

    function drawLiveMasterRecWaveform(peaks, elapsed) {
      const canvas = document.getElementById('pmWaveformCanvas');
      if (!canvas) return;
      const ctx2d = canvas.getContext('2d');
      const W = canvas.width;
      const H = canvas.height;
      ctx2d.clearRect(0, 0, W, H);
      ctx2d.fillStyle = '#12070b';
      ctx2d.fillRect(0, 0, W, H);

      ctx2d.strokeStyle = 'rgba(244, 63, 94, 0.28)';
      ctx2d.beginPath(); ctx2d.moveTo(0, H / 2); ctx2d.lineTo(W, H / 2); ctx2d.stroke();

      const bars = peaks.length || 1;
      const barW = W / bars;
      ctx2d.fillStyle = '#fb7185';
      for (let i = 0; i < bars; i++) {
        const amp = Math.max(0.04, peaks[i] || 0);
        const h = amp * (H - 8);
        ctx2d.fillRect(i * barW, (H - h) / 2, Math.max(2, barW - 1.5), h);
      }

      ctx2d.fillStyle = '#fecdd3';
      ctx2d.font = 'bold 11px monospace';
      ctx2d.fillText(`● GRABANDO MASTER  ${elapsed.toFixed(1)}s`, 10, 15);
    }

    document.getElementById('pmRecMasterBtn').addEventListener('click', async (e) => {
      const btn = e.currentTarget;
      const b = bridge();
      if (!masterRecActive) {
        try {
          const resp = await fetch('/api/master-rec/start', {
            method: 'POST', headers: { 'Content-Type': 'application/json' }, body: '{}'
          });
          const res = await resp.json();
          if (!res.ok) throw new Error(res.error || 'No se pudo iniciar grabación');
          masterRecActive = true;
          btn.textContent = '⏹ DETENER REC';
          btn.className = 'px-2.5 py-1 rounded bg-red-500 animate-pulse text-white font-black text-[11px] shadow flex items-center gap-1';
          if (b) b.setInspector(`● Grabando audio del Master (${res.monitor || 'PipeWire'})... vuelve a pulsar para guardar en Pad #${pmState.selectedPad + 1}.`);

          if (masterRecPollTimer) clearInterval(masterRecPollTimer);
          masterRecPollTimer = setInterval(async () => {
            if (!masterRecActive) return;
            try {
              const st = await (await fetch('/api/master-rec/status', { cache: 'no-store' })).json();
              if (st.ok && st.recording) {
                btn.textContent = `⏹ REC ${st.elapsed.toFixed(1)}s`;
                drawLiveMasterRecWaveform(st.peaks || [], st.elapsed || 0);
              }
            } catch (_) {}
          }, 120);
        } catch (err) {
          if (b) b.setInspector(`Error al grabar Master: ${err.message}`);
        }
      } else {
        masterRecActive = false;
        if (masterRecPollTimer) { clearInterval(masterRecPollTimer); masterRecPollTimer = null; }
        btn.textContent = '● GRABAR MASTER';
        btn.className = 'px-2.5 py-1 rounded bg-rose-600/90 hover:bg-rose-500 text-white font-extrabold text-[11px] shadow flex items-center gap-1';
        try {
          const resp = await fetch('/api/master-rec/stop', {
            method: 'POST', headers: { 'Content-Type': 'application/json' }, body: '{}'
          });
          const res = await resp.json();
          if (res.ok && res.sample) {
            const idx = pmState.selectedPad;
            const pad = pmState.pads[idx];
            pad.name = res.sample.name.slice(0, 18);
            pad.sourceType = 'url';
            pad.sampleId = res.sample.id;
            pad.sampleUrl = res.sample.url;
            pad.stemBaseId = '';
            pad.stemBaseUrl = '';
            pad.vdjBank = 'PADMASTER';
            pad.vdjSlot = 0;
            pad.trimStart = 0;
            pad.trimEnd = 1;
            pad.color = '#fb7185';
            discoveredSamples.unshift(res.sample);
            savePmState();
            renderPadmasterAll();
            if (b) b.setInspector(`✓ Grabación del Master "${res.sample.name}" cargada en Pad #${idx + 1} con su forma de onda lista.`);
          } else if (b) {
            b.setInspector(`Aviso grabación Master: ${res.error || 'sin audio'}`);
          }
        } catch (err) {
          if (b) b.setInspector(`Error al guardar Master: ${err.message}`);
        }
      }
    });

    document.getElementById('pmBankPrevBtn')?.addEventListener('click', () => {
      const b = bridge();
      if (b) b.sendVdjExecuteThrottled('pm_bprev', 'sampler_bank -1', true);
    });
    document.getElementById('pmBankNextBtn').addEventListener('click', () => {
      const b = bridge();
      if (b) b.sendVdjExecuteThrottled('pm_bnext', 'sampler_bank +1', true);
    });

    document.getElementById('pmSyncBpmBtn')?.addEventListener('click', () => {
      pmState.bpmSyncEnabled = !pmState.bpmSyncEnabled;
      savePmState();
      renderTopControlsUI();
      const b = bridge();
      if (b) {
        if (pmState.bpmSyncEnabled) b.sendVdjExecuteThrottled('pm_sync_bpm', 'sampler_sync', true);
        b.setInspector(`🔄 SYNC BPM ${pmState.bpmSyncEnabled ? 'ACTIVADO' : 'DESACTIVADO'} (${getEffectiveBpm().toFixed(1)} BPM)`);
      }
    });

    document.getElementById('pmPunchSyncBtn')?.addEventListener('click', () => {
      pmState.punchSyncEnabled = !pmState.punchSyncEnabled;
      if (pmState.punchSyncEnabled && pmState.quantize === 'none') {
        pmState.quantize = '1_4';
      } else if (!pmState.punchSyncEnabled && pmState.quantize === '1_4') {
        pmState.quantize = 'none';
      }
      savePmState();
      renderTopControlsUI();
      renderQuantizeBarUI();
      const b = bridge();
      if (b) b.setInspector(`⚡ PUNCH SYNC ${pmState.punchSyncEnabled ? 'ACTIVADO (clava al pulso 1/4)' : 'DESACTIVADO (disparo libre)'}`);
    });

    document.getElementById('pmTapTempoBtn').addEventListener('click', () => {
      const now = performance.now();
      if (tapTimes.length && now - tapTimes[tapTimes.length - 1] > 2200) tapTimes.length = 0;
      tapTimes.push(now);
      if (tapTimes.length >= 2) {
        let sum = 0;
        for (let i = 1; i < tapTimes.length; i++) sum += tapTimes[i] - tapTimes[i - 1];
        pmState.manualBpm = Math.max(60, Math.min(200, Math.round((60000 / (sum / (tapTimes.length - 1))) * 10) / 10));
        if (tapTimes.length > 5) tapTimes.shift();
        applyAudioBusMacros();
        savePmState();
      }
    });

    document.getElementById('pmKbdToggleBtn').addEventListener('click', () => {
      pmState.keyboardEnabled = !pmState.keyboardEnabled;
      savePmState();
      renderTopControlsUI();
    });
    document.getElementById('pmKbdBankABtn').addEventListener('click', () => {
      pmState.keyboardBankOffset = 0;
      savePmState();
      renderTopControlsUI();
    });
    document.getElementById('pmKbdBankBBtn').addEventListener('click', () => {
      pmState.keyboardBankOffset = 32;
      savePmState();
      renderTopControlsUI();
    });

    document.getElementById('pmQuickUploadInput').addEventListener('change', (e) => {
      const f = e.target.files?.[0];
      if (f) handleDroppedAudioFile(pmState.selectedPad, f);
      e.target.value = '';
    });

    // Eventos dentro del Estudio de Edición + Pad de Efectos
    document.getElementById('pmEdPlayPauseBtn').addEventListener('click', () => {
      togglePlayPausePad(pmState.selectedPad, true);
    });
    document.getElementById('pmEdStopBtn').addEventListener('click', () => {
      stopPadVoice(pmState.selectedPad, true, false);
      drawEditorWaveform();
    });
    document.getElementById('pmEdReverseBtn').addEventListener('click', async () => {
      const pad = pmState.pads[pmState.selectedPad];
      if (!pad) return;
      const wasPlaying = activeVoices.has(pad.id);
      stopPadVoice(pad.id, false, false);
      pad.reverse = !pad.reverse;
      document.getElementById('pmEdReverseBtn').classList.toggle('is-active', pad.reverse);
      savePmState();
      await drawEditorWaveform();
      if (wasPlaying) firePadNow(pad.id, null, true);
    });

    document.querySelectorAll('.pm-cut-btn').forEach((btn) => {
      btn.addEventListener('click', async () => {
        const pad = pmState.pads[pmState.selectedPad];
        if (!pad) return;
        const beats = parseFloat(btn.dataset.cutBeats) || 0;
        if (beats === 0) {
          pad.trimStart = 0;
          pad.trimEnd = 1;
        } else {
          const buf = await resolvePadBuffer(pad);
          if (buf && buf.duration > 0) {
            const cutSec = (60 / getEffectiveBpm()) * beats;
            const curRatio = getPadPlayheadRatio(pad.id);
            if (curRatio !== null) pad.trimStart = Math.min(0.95, Math.max(0, curRatio));
            pad.trimEnd = Math.min(1, pad.trimStart + cutSec / buf.duration);
          }
        }
        savePmState();
        renderMacrosUI();
        drawEditorWaveform();
        drawSelectedWaveform();
      });
    });

    document.getElementById('pmEdDeploy5StemsBtn').addEventListener('click', () => {
      const pad = pmState.pads[pmState.selectedPad];
      if (!pad || !pad.stemBaseId) return;
      deployFiveStemsAcrossRow(
        pad.id,
        { id: pad.stemBaseId, baseUrl: pad.stemBaseUrl, name: pad.stemTrackName || pad.name },
        pad
      );
      closePadEditorModal();
    });

    document.getElementById('pmEditName').addEventListener('input', (e) => {
      const pad = pmState.pads[pmState.selectedPad];
      if (!pad) return;
      pad.name = e.target.value;
      updatePadVisualState(pad.id);
      renderScreenHeaderUI();
    });
    document.getElementById('pmEditLaunchMode').addEventListener('change', (e) => {
      const pad = pmState.pads[pmState.selectedPad];
      if (!pad) return;
      pad.launchMode = e.target.value;
      updatePadVisualState(pad.id);
    });
    document.getElementById('pmEditGain').addEventListener('input', (e) => {
      const pad = pmState.pads[pmState.selectedPad];
      if (!pad) return;
      pad.gain = parseFloat(e.target.value) || 0.92;
      document.getElementById('pmEditGainLbl').textContent = `${Math.round(pad.gain * 100)}%`;
      const v = activeVoices.get(pad.id);
      if (v && v.gainNode && pmAudioCtx) v.gainNode.gain.setTargetAtTime(pad.gain, pmAudioCtx.currentTime, 0.02);
    });
    document.getElementById('pmEditPitch').addEventListener('input', (e) => {
      const pad = pmState.pads[pmState.selectedPad];
      if (!pad) return;
      pad.pitch = parseInt(e.target.value, 10) || 0;
      document.getElementById('pmEditPitchLbl').textContent = `${pad.pitch > 0 ? '+' : ''}${pad.pitch} ST`;
      const v = activeVoices.get(pad.id);
      if (v && v.source) {
        const globalSemi = (pmState.macros.globalPitch - 0.5) * 24;
        v.source.playbackRate.value = Math.pow(2, (pad.pitch + globalSemi) / 12);
      }
    });

    // Pestañas del buscador
    document.querySelectorAll('.pm-cat-tab').forEach((b) => {
      b.addEventListener('click', () => {
        catalogTab = b.dataset.catTab;
        renderCatalogTabsUI();
        renderModalSampleCatalog(document.getElementById('pmSampleSearchInput').value || '');
      });
    });
    document.getElementById('pmSampleSearchInput').addEventListener('input', (e) => {
      renderModalSampleCatalog(e.target.value);
    });
    document.getElementById('pmModalUploadInput').addEventListener('change', async (e) => {
      const f = e.target.files?.[0];
      if (f) {
        await handleDroppedAudioFile(pmState.selectedPad, f);
        openPadEditorModal(pmState.selectedPad);
      }
      e.target.value = '';
    });

    // Controles del Pad de Efectos en el Editor
    document.getElementById('pmEdFxToggleBtn').addEventListener('click', () => {
      const pad = pmState.pads[pmState.selectedPad];
      if (!pad) return;
      pad.fx.enabled = !pad.fx.enabled;
      const v = activeVoices.get(pad.id);
      if (v) applyLivePadFxToVoice(pad, v);
      savePmState();
      renderEditorFxPanelUI();
      updatePadVisualState(pad.id);
    });

    const bindFxSlider = (elId, prop) => {
      document.getElementById(elId).addEventListener('input', (e) => {
        const pad = pmState.pads[pmState.selectedPad];
        if (!pad) return;
        pad.fx[prop] = parseFloat(e.target.value) || 0;
        pad.fx.enabled = true;
        if (prop === 'filter') pad.fx.x = pad.fx.filter;
        const v = activeVoices.get(pad.id);
        if (v) applyLivePadFxToVoice(pad, v);
        renderEditorFxPanelUI();
        updatePadVisualState(pad.id);
      });
      document.getElementById(elId).addEventListener('change', savePmState);
    };
    bindFxSlider('pmEdFxFilter', 'filter');
    bindFxSlider('pmEdFxEcho', 'echo');
    bindFxSlider('pmEdFxReverb', 'reverb');
    bindFxSlider('pmEdFxDrive', 'drive');

    document.getElementById('pmEdFxResetBtn').addEventListener('click', () => {
      const pad = pmState.pads[pmState.selectedPad];
      if (!pad) return;
      pad.fx = createDefaultPadFx();
      const v = activeVoices.get(pad.id);
      if (v) applyLivePadFxToVoice(pad, v);
      savePmState();
      renderEditorFxPanelUI();
      updatePadVisualState(pad.id);
    });

    // Cerrar / Guardar / Vaciar Modal
    document.getElementById('pmModalCloseBtn').addEventListener('click', closePadEditorModal);
    document.getElementById('pmModalSaveBtn').addEventListener('click', closePadEditorModal);
    document.getElementById('pmModalClearPadBtn').addEventListener('click', () => {
      const idx = pmState.selectedPad;
      stopPadVoice(idx, true, false);
      pmState.pads[idx] = createEmptyPad(idx);
      closePadEditorModal();
    });
    document.getElementById('pmEditorBackdrop').addEventListener('click', (e) => {
      if (e.target.id === 'pmEditorBackdrop') closePadEditorModal();
    });

    // Teclado PC
    const heldKeys = new Set();
    window.addEventListener('keydown', (e) => {
      if (e.key === 'Escape') closePadEditorModal();
      const tag = document.activeElement?.tagName;
      if (tag === 'INPUT' || tag === 'TEXTAREA' || tag === 'SELECT') return;
      if (e.metaKey || e.ctrlKey || e.altKey) return;

      if (e.code === 'Space' && pmState.keyboardEnabled) {
        e.preventDefault();
        togglePauseAllPads();
        return;
      }
      if (!pmState.keyboardEnabled) return;

      const kPos = KEY_BINDINGS.indexOf(e.code);
      if (kPos !== -1 && !heldKeys.has(e.code)) {
        e.preventDefault();
        heldKeys.add(e.code);
        ensureAudioEngine();
        const padIdx = pmState.keyboardBankOffset + kPos;
        selectPad(padIdx, true);
        requestPadTrigger(padIdx);
      }
    });

    window.addEventListener('keyup', (e) => {
      if (!heldKeys.has(e.code)) return;
      heldKeys.delete(e.code);
      const kPos = KEY_BINDINGS.indexOf(e.code);
      if (kPos !== -1) {
        const padIdx = pmState.keyboardBankOffset + kPos;
        const mode = getEffectiveLaunchMode(pmState.pads[padIdx]);
        if (mode === 'hold' || mode === 'stutter') stopPadVoice(padIdx, true, false);
      }
    });

    // Loop de telemetría visual (aguja de reproducción, barra de progreso y reloj mm:ss)
    setInterval(() => {
      const bpmEl = document.getElementById('pmLiveBpmReadout');
      if (bpmEl) bpmEl.textContent = `${getEffectiveBpm().toFixed(1)} BPM`;

      if (pmAudioCtx && activeVoices.size > 0) {
        activeVoices.forEach((v, pIdx) => {
          const dom = padDomElements[pIdx];
          if (!dom || !v.bufDuration) return;
          const curSec = getCurrentVoiceOffsetSec(v);
          const span = Math.max(0.02, v.trimEndSec - v.trimStartSec);
          const pct = Math.min(100, Math.max(0, ((curSec - v.trimStartSec) / span) * 100));
          dom.prog.style.width = `${pct.toFixed(1)}%`;
        });
      }

      // Actualizar aguja en vivo solo si la sección es visible y está sonando
      const sel = pmState.selectedPad;
      const pmSec = document.getElementById('padmasterSection');
      const isVisible = pmSec && !pmSec.classList.contains('hidden');
      if (isVisible && activeVoices.has(sel)) {
        drawSelectedWaveform();
        drawEditorWaveform();
        const timeEl = document.getElementById('pmEdTimeReadout');
        const v = activeVoices.get(sel);
        const pad = pmState.pads[sel];
        const cached = pad ? decodedBufferCache.get(pad.sampleId || pad.sampleUrl || `synth::${pad.synthId}`) : null;
        if (timeEl && cached && v) {
          const cur = getCurrentVoiceOffsetSec(v);
          timeEl.textContent = `${formatTimeSec(cur)} / ${formatTimeSec(cached.duration)}`;
        }
      }
    }, 100);
  }

  function formatTimeSec(sec) {
    const s = Math.max(0, sec || 0);
    const mins = Math.floor(s / 60);
    const rem = (s % 60).toFixed(1).padStart(4, '0');
    return `${String(mins).padStart(2, '0')}:${rem}`;
  }

  function renderXfaderUI() {
    const cap = document.getElementById('pmXfaderCap');
    const lbl = document.getElementById('pmXfaderReadout');
    if (!cap || !lbl) return;
    cap.style.left = `${(pmState.xfader * 100).toFixed(1)}%`;
    if (Math.abs(pmState.xfader - 0.5) < 0.05) lbl.textContent = 'CENTRO (A+B)';
    else if (pmState.xfader < 0.5) lbl.textContent = `LADO A ${Math.round((1 - pmState.xfader) * 100)}%`;
    else lbl.textContent = `LADO B ${Math.round(pmState.xfader * 100)}%`;
  }

  function renderTopControlsUI() {
    const libBadge = document.getElementById('pmLibraryCountBadge');
    if (libBadge && (discoveredStems.length || discoveredSamples.length)) {
      libBadge.textContent = `${discoveredStems.length} STEMS · ${discoveredSamples.length} SAMPLES`;
    }

    document.querySelectorAll('.pm-engine-btn').forEach((b) => {
      const on = b.dataset.pmEngine === pmState.engineMode;
      b.className = `pm-engine-btn px-1.5 py-0.5 rounded transition-colors ${on ? 'bg-sky-500 text-slate-950 font-bold' : 'text-slate-400 hover:text-white'}`;
    });
    document.querySelectorAll('.pm-lmode-btn').forEach((b) => {
      const on = b.dataset.pmLmode === pmState.globalLaunchMode;
      b.className = `pm-lmode-btn px-1.5 py-0.5 rounded transition-colors ${on ? 'bg-amber-400 text-slate-950 font-bold' : 'text-slate-400 hover:text-white'}`;
    });
    document.querySelectorAll('.pm-tool-btn').forEach((b) => {
      const on = b.dataset.pmTool === pmState.leftToolMode;
      b.classList.toggle('is-active', on && b.dataset.pmTool !== 'delete' && b.dataset.pmTool !== 'pause');
      b.classList.toggle('is-amber-active', on && b.dataset.pmTool === 'pause');
      b.classList.toggle('is-danger-active', on && b.dataset.pmTool === 'delete');
    });

    const kbdBtn = document.getElementById('pmKbdToggleBtn');
    if (kbdBtn) kbdBtn.classList.toggle('is-amber-active', pmState.keyboardEnabled);
    const syncBtn = document.getElementById('pmSyncBpmBtn');
    if (syncBtn) syncBtn.className = `px-1.5 py-0.5 rounded text-[9px] font-bold transition-colors ${pmState.bpmSyncEnabled ? 'bg-sky-500 text-slate-950' : 'bg-slate-800 text-sky-300 hover:bg-slate-700'}`;
    const punchBtn = document.getElementById('pmPunchSyncBtn');
    if (punchBtn) punchBtn.className = `px-1.5 py-0.5 rounded text-[9px] font-bold transition-colors ${pmState.punchSyncEnabled ? 'bg-amber-400 text-slate-950' : 'bg-slate-800 text-amber-300 hover:bg-slate-700'}`;
    const kA = document.getElementById('pmKbdBankABtn');
    const kB = document.getElementById('pmKbdBankBBtn');
    if (kA) kA.classList.toggle('is-active', pmState.keyboardBankOffset === 0);
    if (kB) kB.classList.toggle('is-active', pmState.keyboardBankOffset === 32);
  }

  function renderPadmasterAll() {
    renderTopControlsUI();
    renderXfaderUI();
    renderMacrosUI();
    renderQuantizeBarUI();
    for (let i = 0; i < 64; i++) updatePadVisualState(i);
    renderScreenHeaderUI();
    renderTransportStatusUI();
    drawSelectedWaveform();
  }

  window.initPadmasterSampler = () => {
    buildPadmasterDOM();
    syncWithPythonBridge();
  };
})();
