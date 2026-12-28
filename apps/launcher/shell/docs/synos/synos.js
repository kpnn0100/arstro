'use strict';
/* synos design page: the working mock, the layer map and the tables. No dependencies. */
const $ = (s, r = document) => r.querySelector(s), $$ = (s, r = document) => [...r.querySelectorAll(s)];
const clamp = (v, a = 0, b = 1) => Math.min(b, Math.max(a, v));
const dotc = (x, y, r = 1.6) => `<circle cx="${x}" cy="${y}" r="${r}" fill="currentColor" stroke="none"/>`;
const I = {
  solaris: ['M4 14a8 8 0 0 1 16 0M3 14h18M6 17.5h12M9 21h6'], pulsar: ['M3 12h4l2-6 4 12 2-6h6'],
  drum: ['M4 4h7v7H4zM13 4h7v7h-7zM4 13h7v7H4zM13 13h7v7h-7z'], aether: ['M12 3a3 3 0 0 1 3 3v5a3 3 0 0 1-6 0V6a3 3 0 0 1 3-3zM6 11a6 6 0 0 0 12 0M12 17v4'],
  cosmo: ['M12 5.5a6.5 6.5 0 1 0 0 13 6.5 6.5 0 0 0 0-13z', dotc(18.5, 5.5, 2)], inter: ['M10 7l8 5-8 5zM3 9h4M2 12h5M3 15h4'],
  visuals: ['M3 5h18v12H3zM8 21h8M7 13l3-4 3 3 2-2 2 3'], capture: ['M3 7h12v10H3zM15 10l6-3v10l-6-3'],
  patchbay: ['M4 6h4c5 0 3 12 8 12h4M4 18h4c5 0 3-12 8-12h4'], monitor: ['M5 20V10M10 20V4M15 20v-8M20 20V7'],
  files: ['M3 6h6l2 2h10v11H3z'], settings: ['M4 7h9M19 7h1M4 12h2M12 12h8M4 17h11', dotc(16, 7, 2) + dotc(9, 12, 2) + dotc(18, 17, 2)],
  clock: ['M12 4a8 8 0 1 0 0 16 8 8 0 0 0 0-16zM12 8v4l3 2'], terminal: ['M3 5h18v14H3zM7 10l3 2-3 2M12 15h5'],
  back: ['M15 5l-7 7 7 7'], wifi: ['M3 9a13 13 0 0 1 18 0M6.5 12.5a8 8 0 0 1 11 0M10 16a3 3 0 0 1 4 0', dotc(12, 19, 1.2)],
  bt: ['M7 8l10 8-5 4V4l5 4-10 8'], moon: ['M19 14A8 8 0 0 1 10 5a8 8 0 1 0 9 9z'], motion: ['M4 12h10M4 7h6M4 17h6M17 8l4 4-4 4'],
  live: ['M13 3L5 13h6l-1 8 8-10h-6z'], lock: ['M6 11h12v9H6zM9 11V8a3 3 0 0 1 6 0v3'], sun: ['M12 8a4 4 0 1 0 0 8 4 4 0 0 0 0-8zM12 2v2M12 20v2M2 12h2M20 12h2M5 5l1.5 1.5M17.5 17.5L19 19M19 5l-1.5 1.5M6.5 17.5L5 19'],
  speaker: ['M4 9h4l5-4v14l-5-4H4zM16 9a4 4 0 0 1 0 6M18.5 6.5a8 8 0 0 1 0 11'], usb: ['M12 3v14M12 3l-2.5 3M12 3l2.5 3M7 9v3l5 3M17 8v4l-5 3', dotc(12, 19.5, 2)],
  hdmi: ['M3 8h18v5l-3 4H6l-3-4zM8 11h8'], cam: ['M3 7h12v10H3zM15 10l6-3v10l-6-3'], keys: ['M3 6h18v12H3zM8 6v7M12 6v7M16 6v7'],
  midi: ['M12 4a8 8 0 1 0 0 16 8 8 0 0 0 0-16z', dotc(8, 12, 1.2) + dotc(16, 12, 1.2) + dotc(9.5, 15.5, 1.2) + dotc(14.5, 15.5, 1.2) + dotc(12, 8, 1.2)],
  net: ['M12 4a8 8 0 1 0 0 16 8 8 0 0 0 0-16zM4 12h16M12 4c-3 3-3 13 0 16M12 4c3 3 3 13 0 16'], disk: ['M4 6h16v12H4zM4 14h16', dotc(17, 16.5, .9)],
  apps: ['M5 5h5v5H5zM14 5h5v5h-5zM5 14h5v5H5zM14 14h5v5h-5z'], info: ['M12 4a8 8 0 1 0 0 16 8 8 0 0 0 0-16zM12 11v5', dotc(12, 8, 1.1)],
  display: ['M3 5h18v12H3zM9 21h6M12 17v4'], play: ['M8 5l11 7-11 7z'], stop: ['M6 6h12v12H6z'], rec: ['', dotc(12, 12, 6)], x: ['M6 6l12 12M18 6L6 18'],
  agent: ['M12 3l1.9 5.1L19 10l-5.1 1.9L12 17l-1.9-5.1L5 10l5.1-1.9zM18.5 15.5l.9 2.1 2.1.9-2.1.9-.9 2.1-.9-2.1-2.1-.9 2.1-.9z'],
  minus: ['M6 12h12'], plus: ['M6 12h12M12 6v12'], dot: ['', dotc(12, 12, 3)]
};
const ic = (n, s = 22) => { const d = I[n] || I.dot; return `<svg class="ic" width="${s}" height="${s}" viewBox="0 0 24 24"><path d="${d[0]}"/>${d[1] || ''}</svg>`; };

const AUD = '#E9944A', VID = '#2FAFC2', CTL = '#8E7CF8', SYS = '#9AA0A6';
const APPS = [
  { id: 'solaris', n: 'solaris', c: '#DD5A0C', bg: 1, uses: ['arstro::audio', 'arstro::clock', 'synos-control', 'DSP library'], d: 'The studio. Its engine is one node in the audio graph. Its performance mode is being chosen on its own page.' },
  { id: 'pulsar', n: 'pulsar', c: AUD, bg: 1, uses: ['arstro::audio', 'synos-control', 'DSP library'], d: 'The synth, played from the touch screen or a MIDI keyboard.' },
  { id: 'drum', n: 'drum factory', c: AUD, bg: 1, uses: ['arstro::audio', 'arstro::clock', 'DSP library'], d: 'Drums, played on pads and locked to the system clock.' },
  { id: 'aether', n: 'aether', c: AUD, bg: 1, uses: ['arstro::audio', 'DSP library'], d: 'The vocal chain in its Realtime mode: microphone in, voice out.' },
  { id: 'cosmo', n: 'cosmo', c: '#4F7EF7', uses: ['Artboard', 'ImageProcessing'], d: 'The photo editor with its touch layout.' },
  { id: 'inter', n: 'interstellar', c: '#159387', uses: ['arstro::video', 'arstro::audio', 'ImageProcessing'], d: 'Video colour and cutting. Decoding and export use the video chip.' },
  { id: 'visuals', n: 'Visuals', c: CTL, bg: 1 }, { id: 'capture', n: 'Camera', c: VID }, { id: 'patchbay', n: 'Patchbay', c: SYS }, { id: 'monitor', n: 'Monitor', c: SYS },
  { id: 'files', n: 'Files', c: SYS, uses: ['Touch kit', 'synos-pm'], d: 'Projects, recordings and packages. Also the file picker every app opens.' },
  { id: 'settings', n: 'Settings', c: SYS },
  { id: 'clock', n: 'Clock', c: SYS, uses: ['Touch kit'], d: 'The example app that already exists in the shell.' },
  { id: 'terminal', n: 'Terminal', c: SYS, uses: ['Touch kit', 'synos-cc'], d: 'A shell on the device, for the people who want Linux itself.' }
];
const appOf = id => APPS.find(a => a.id === id);
const tile = a => `<span class="tile" style="--c:${a.c}">${ic(a.id, 28)}</span>`;

/* ───────── state ───────── */
const S = {
  k: 1, w: 1280, h: 800, app: null, tasks: [], p: 0, page: 'audio', pbtab: 'audio', scene: 0,
  live: false, rec: false, recT: 0, play: true, bpm: 120, t0: performance.now(), xr: 0, host: 'synos-stage',
  rate: '48', buf: '64', out: 'scar', inp: 'scar', vol: .72, bright: 1, accent: '#4F7EF7',
  wifi: true, bt: false, dnd: false, rm: false, sysoff: true, codec: 'H.265', enc: 'hw', bitrate: .35, lowdelay: true, hdmi1: 'stage',
  holdleave: true, holdntf: true, freeze: true, awake: true, gov: 'perf', iso: true, osc: true, btmidi: false, clksrc: 'synos', clkout: true,
  scale: 'm', rot: '0°', sleep: '30 min', ssh: true, recto: 'nvme', devmode: false,
  cam: 'hdmi', cmode: 'video', ctab: 'live', lossless: 'magicyuv', lwhen: 'during', delraw: true, guide: 'off', falsec: false, scope: false, tally: true, grid: false, pfmt: 'jpeg', cpanel: 'set', lut: 'none', lookto: 'view', c_exp: .5, c_wb: .5, c_con: .5, c_sat: .5, mcp: true, mcpnet: false, mcpask: true, mcplive: 'read', mcpshow: true, agentT: -1e9,
  d_seg: 'b', d_tab: 0, d_s: .6, d_f: .7, d_k1: .4, d_k2: .75, d_t1: true, d_t2: false, d_play: false, d_rec: false, d_pr: .35, load: 28
};
const OUTS = { scar: ['usb', 'Scarlett 2i2', 'USB · 2 in, 2 out · 24 bit'], codec: ['speaker', 'Built-in codec', 'I2S · speaker and headphones'], hdmi: ['hdmi', 'HDMI 1', '8 channels out'] };
const SRC = { hdmi: ['HDMI in', 3840, 2160, 60, 'NV12', 1.5], csi: ['Camera', 3840, 2160, 30, 'NV12', 1.5], usb: ['USB camera', 1920, 1080, 30, 'YUY2', 2], test: ['Test pattern', 1920, 1080, 30, 'NV12', 1.5] };
const rawRate = () => { const c = SRC[S.cam]; return c[1] * c[2] * c[5] * c[3] / 1e6; };
const lat = () => { const r = +S.rate * 1000, b = +S.buf; return { blk: b / r * 1000, out: b * 2 / r * 1000, rt: b * 3 / r * 1000 + 1.6 }; };
const beatPos = () => S.play ? (performance.now() - S.t0) / 60000 * S.bpm : 0;
const two = n => String(n).padStart(2, '0');
const B = {
  time: () => { const d = new Date(); return two(d.getHours()) + ':' + two(d.getMinutes()); },
  date: () => new Date().toLocaleDateString('en-GB', { weekday: 'long', day: 'numeric', month: 'long' }),
  eng: () => `${S.rate}k · ${S.buf} · ${lat().rt.toFixed(1)} ms`, engl: () => `${S.rate} kHz · ${S.buf} frames · ${lat().rt.toFixed(1)} ms`,
  outname: () => OUTS[S.out][1], latout: () => lat().out.toFixed(1) + ' ms', latrt: () => lat().rt.toFixed(1) + ' ms', blk: () => lat().blk.toFixed(2) + ' ms',
  dsp: () => Math.round(S.load) + ' %', dspS: () => 'DSP ' + Math.round(S.load) + '%', temp: () => Math.round(46 + S.load * .28) + ' °C',
  xruns: () => String(S.xr), xr: () => S.xr + (S.xr === 1 ? ' drop-out' : ' drop-outs'), bpm: () => S.bpm.toFixed(1), bpm1: () => S.bpm.toFixed(1) + ' BPM',
  bar: () => { const p = beatPos(); return S.play ? `Bar ${Math.floor(p / 4) % 64 + 1} · beat ${Math.floor(p) % 4 + 1}` : 'Stopped'; },
  playlbl: () => S.play ? 'Stop' : 'Play', tc: () => { const s = S.rec ? Math.floor((performance.now() - S.recT) / 1000) : 0; return two(Math.floor(s / 60)) + ':' + two(s % 60); },
  vid: () => S.rec ? 'Recording' : `${SRC[S.cam][0]} · ${SRC[S.cam][2]}p${SRC[S.cam][3]}`, vids: () => S.rec ? `${S.recMode === 'raw' ? 'Raw' : S.codec} · ${B.crate()} · ${B.tc()}` : `${S.cmode === 'raw' ? 'Raw .arh' : S.codec + ' · ' + (S.enc === 'hw' ? 'hardware' : 'software')} · ready`,
  camsig: () => { const c = SRC[S.cam]; return `${c[0]} · ${c[1]} × ${c[2]} · ${c[3]} · ${c[4]}`; }, rawfmt: () => SRC[S.cam][4] + ' · .arh',
  v_exp: () => ((S.c_exp - .5) * 4 >= 0 ? '+' : '−') + Math.abs((S.c_exp - .5) * 4).toFixed(1) + ' EV', v_wb: () => Math.round((2800 + S.c_wb * 5600) / 50) * 50 + ' K',
  v_con: () => (S.c_con >= .5 ? '+' : '−') + Math.abs(Math.round((S.c_con - .5) * 200)), v_sat: () => (S.c_sat >= .5 ? '+' : '−') + Math.abs(Math.round((S.c_sat - .5) * 200)),
  lookname: () => lookOn() ? 'Look: ' + (S.lut === 'none' ? 'corrected' : LUTS.find(l => l[0] === S.lut)[1]) + (S.lookto === 'view' ? ' · viewfinder only' : S.cmode === 'raw' ? ' · saved beside the raw' : ' · recorded in') : '',
  crate: () => S.cmode === 'raw' ? Math.round(rawRate()) + ' MB/s' : S.cmode === 'photo' ? '—' : B.mbps(),
  cleft: () => S.cmode === 'raw' ? Math.floor(148000 / rawRate() / 60) + ' min' : S.cmode === 'photo' ? '36 000' : B.rectime(),
  mbps: () => Math.round(2 + S.bitrate * 48) + ' Mbit/s', reclbl: () => S.cmode === 'photo' ? 'Take photo' : S.rec ? 'Stop recording' : S.cmode === 'raw' ? 'Record raw' : 'Record',
  panel: () => `${S.w} × ${S.h} · 60 Hz · the shell`, host: () => S.host, kern: () => 'RT on', wr: () => '410 MB/s',
  rectime: () => { const h = 148000 / ((2 + S.bitrate * 48) / 8) / 3600; return h.toFixed(1) + ' h'; },
  enct: () => (S.enc === 'hw' ? 5.5 : 13.5 + S.bitrate * 6).toFixed(1) + ' ms', drop: () => S.enc === 'sw' && S.bitrate > .7 ? '14' : '0', fps: () => '60.0',
  cbt: () => (lat().blk * S.load / 100).toFixed(2) + ' ms', ft: () => '5.8 ms', scn: () => SCENES[S.scene], held: () => String($$('#nlist .ntf:not(.bye)').length)
};

/* ───────── small builders ───────── */
const seg = (k, o) => `<div class="seg" data-k="${k}" style="--n:${o.length};--i:0"><i class="hl"></i>${o.map(x => { const [v, l] = Array.isArray(x) ? x : [x, x]; return `<button data-v="${v}">${l}</button>`; }).join('')}</div>`;
const tg = (k, l = '') => `<button class="tog" data-k="${k}" aria-label="${l || k}"></button>`;
const sld = k => `<div class="sld" data-k="${k}" style="--v:0"><i class="fill"></i><i class="th"></i></div>`;
const tx = (l, s) => `<div class="tx"><b>${l}</b>${s ? `<small>${s}</small>` : ''}</div>`;
const row = (l, s, r = '', lead = '') => `<div class="row">${lead ? `<span class="lead-ic">${ic(lead)}</span>` : ''}${tx(l, s)}${r}</div>`;
const rowc = (l, s, c) => `<div class="row col">${tx(l, s)}${c}</div>`;
const grp = (h, ...r) => `${h ? `<div class="gh">${h}</div>` : ''}<div class="group">${r.join('')}</div>`;
const stat = (b, l) => `<div class="stat"><b data-b="${b}"></b><span>${l}</span></div>`;
const stats = (...a) => `<div class="stats">${a.map(x => stat(...x)).join('')}</div>`;
const pick = (k, o) => `<div class="pick" data-k="${k}">${Object.entries(o).map(([v, d]) => `<button class="row" data-v="${v}"><span class="lead-ic">${ic(d[0])}</span>${tx(d[1], d[2])}<i class="radio"></i></button>`).join('')}</div>`;
const val = t => `<span class="val">${t}</span>`;
const mtr = (id, h) => `<span class="mtr${h ? ' h' : ''}" data-m="${id}"><i></i></span>`;

/* ───────── settings pages ───────── */
const ACC = [['Blue', '#4F7EF7'], ['Violet', '#8E7CF8'], ['Rose', '#E5679B'], ['Amber', '#E9944A'], ['Green', '#3DB57F'], ['Teal', '#2FAFC2']];
const PAGES = {
  audio: ['Audio', 'speaker', () => `<p>One engine for the whole machine. Every app's sound passes through it.</p>` +
    grp('Engine', rowc('Sample rate', '', seg('rate', [['44.1', '44.1 kHz'], ['48', '48 kHz'], ['96', '96 kHz']])),
      rowc('Buffer', 'Smaller answers faster and needs more processor.', seg('buf', ['32', '64', '128', '256', '512'])),
      stats(['latout', 'output delay'], ['latrt', 'in to out'], ['dsp', 'engine load'], ['xruns', 'drop-outs'])) +
    grp('Main output', pick('out', OUTS)) +
    grp('Main input', pick('inp', { scar: OUTS.scar, codec: ['speaker', 'Built-in codec', 'I2S · microphone and line in'], hdmi: ['hdmi', 'HDMI in', 'The sound that comes with the picture'] })) +
    grp('System', rowc('System volume', '', sld('vol')), row('Keep system sounds off the main output', 'Alerts play on the built-in speaker only.', tg('sysoff')),
      row('Bluetooth audio', 'Adds 100 ms or more. For listening, not for playing.', tg('bt'))) +
    `<div style="padding:0 16px"><button class="btn out" data-open="patchbay">Open Patchbay</button></div>`],
  video: ['Video', 'cam', () => `<p>Capture, encode, decode and screens.</p>` +
    grp('Inputs', row('HDMI in', '1920 × 1080 · 60 fps · signal locked', val('In use'), 'hdmi'), row('Camera (CSI)', '3840 × 2160 · 30 fps', val('Ready'), 'cam'), row('USB camera', 'Not connected', '', 'usb')) +
    grp('Encoder', rowc('Format', '', seg('codec', ['H.264', 'H.265'])), rowc('Encode with', 'Hardware uses the video chip and leaves the processor for sound.', seg('enc', [['hw', 'Hardware'], ['sw', 'Software']])),
      rowc('Bitrate', '', `<div style="display:flex;gap:16px;align-items:center">${sld('bitrate')}<span class="val num" data-b="mbps"></span></div>`),
      row('Low delay', 'No B-frames. For streaming and stage screens.', tg('lowdelay'))) +
    grp('Decoder', row('Played by the video chip', 'H.264 · H.265 · VP9 · AV1, up to 4K 60', '', 'play')) +
    grp('Screens', `<div class="row"><span class="lead-ic">${ic('display')}</span><div class="tx"><b>Built-in panel</b><small data-b="panel"></small></div></div>`,
      rowc('HDMI 1', '1920 × 1080 · 60 Hz. Stage output: an app draws the whole screen and no system UI appears on it.', seg('hdmi1', [['stage', 'Stage output'], ['mirror', 'Mirror'], ['off', 'Off']])))],
  live: ['Live and real time', 'live', () => `<p>What protects a show, and how the processor is shared.</p>` +
    grp('', row('Live mode', 'For a show. Also in the quick panel.', tg('live'))) +
    grp('While Live mode is on', row('Hold to leave an app', 'The bottom bar needs a 0.6 s hold.', tg('holdleave')), row('Hold notifications', 'They arrive when Live mode ends.', tg('holdntf')),
      row('Freeze background work', 'Updates, file indexing and network scans stop.', tg('freeze')), row('Keep the screen on', '', tg('awake'))) +
    grp('Processor', rowc('Speed', 'Balanced saves power. At a 32 frame buffer it can drop out.', seg('gov', [['bal', 'Balanced'], ['perf', 'Full speed']])),
      row('Keep 2 fast cores for audio', 'Nothing else may run on them.', tg('iso')), stats(['kern', 'kernel'], ['temp', 'processor'], ['blk', 'one audio block'], ['xruns', 'drop-outs'])) +
    `<div style="padding:0 16px"><button class="btn out" data-open="monitor">Open Monitor</button></div>`],
  midi: ['MIDI and control', 'midi', () => `<p>Keyboards, controllers and the clock they follow.</p>` +
    grp('Devices', row('Launchkey 49', 'USB · keys, 16 pads, 9 faders', val('Connected'), 'keys'), row('Touch keyboard', 'Keys and pads on this screen', val('Ready'), 'apps'),
      row('OSC', 'UDP port 9000', tg('osc'), 'net'), row('Bluetooth MIDI', '', tg('btmidi'), 'bt')) +
    grp('Clock', rowc('Tempo comes from', '', seg('clksrc', [['synos', 'This device'], ['midi', 'MIDI in'], ['link', 'Link']])), row('Send MIDI clock', 'To every MIDI output.', tg('clkout')),
      row('Tempo', '', `<button class="btn out" data-act="clock"><span class="num" data-b="bpm"></span>&nbsp;BPM</button>`))],
  display: ['Display', 'display', () => grp('', rowc('Brightness', '', sld('bright')),
    rowc('Accent colour', '', `<div class="pick" data-k="accent" style="display:flex;gap:4px">${ACC.map(a => `<button class="swt" data-v="${a[1]}" style="--c:${a[1]}" aria-label="${a[0]}"><i></i></button>`).join('')}</div>`),
    rowc('Size of everything', '', seg('scale', [['s', 'Small'], ['m', 'Default'], ['l', 'Large']])), row('Reduce motion', 'Things fade. Nothing travels.', tg('rm')),
    rowc('Rotation', '', seg('rot', ['0°', '90°', '180°', '270°'])), rowc('Sleep after', 'Never, while Live mode is on.', seg('sleep', ['1 min', '5 min', '30 min', 'Never'])))],
  network: ['Network', 'net', () => grp('', row('Device name', '', `<button class="field" data-act="kb"><span data-b="host"></span><i class="car"></i></button>`), row('Wi-Fi', 'studio-5G · strong', tg('wifi'), 'wifi'),
    row('Ethernet', '192.168.1.42 · 1 Gbit/s', val('Connected'), 'net'), row('Bluetooth', '', tg('bt'), 'bt')) +
    grp('Remote', row('Remote shell (SSH)', 'For synos-cc and for copying files.', tg('ssh'), 'terminal'))],
  storage: ['Storage', 'disk', () => grp('', rowc('Internal · 256 GB NVMe', '148 GB free', `<div class="sbars"><i style="--c:#9AA0A6;width:6%"></i><i style="--c:${CTL};width:5%"></i><i style="--c:${AUD};width:11%"></i><i style="--c:${VID};width:20%"></i></div>
      <div style="display:flex;flex-wrap:wrap;gap:6px 18px;font-size:12.5px;color:var(--fg2)"><span><span class="dot" style="--c:#9AA0A6"></span>System 15 GB</span><span><span class="dot" style="--c:${CTL}"></span>Apps 13 GB</span><span><span class="dot" style="--c:${AUD}"></span>Projects 28 GB</span><span><span class="dot" style="--c:${VID}"></span>Recordings 52 GB</span></div>`),
    rowc('Record to', '', seg('recto', [['nvme', 'Internal'], ['usb', 'USB drive'], ['sd', 'SD card']])), stats(['wr', 'write speed'], ['rectime', 'recording time left'], ['mbps', 'at this bitrate']))],
  apps: ['Apps', 'apps', () => grp('Installed', ...APPS.map((a, i) => `<div class="row">${tile(a).replace('class="tile"', 'class="tile" style="width:40px;height:40px;--c:' + a.c + '"').replace(/width="28" height="28"/, 'width="22" height="22"')}${tx(a.n, (i < 6 ? 'arstro' : 'system') + ' · 1.0')}${val((12 + i * 7 % 40) + ' MB')}</div>`)) +
    `<div style="padding:0 16px"><button class="btn out" data-toast="Files opens here, to pick a package.">Install from a file…</button></div>`],
  agent: ['Agent', 'agent', () => `<p>An agent can run this device through its built-in MCP server. It can do what the screen can do, and nothing more.</p>` +
    grp('', row('Let an agent use this device', 'Every action it takes is a command you could type yourself.', tg('mcp'))) +
    grp('Where it may connect from', row('On this device', 'The agent panel, and synos-cc mcp in a shell.', val('Always'), 'terminal'), row('Over the network', 'Only from a paired computer.', tg('mcpnet'), 'net'),
      row('studio-laptop', 'Paired · last used today', `<button class="btn out" data-toast="studio-laptop is no longer paired.">Unpair</button>`, 'display')) +
    grp('Limits', row('Ask on screen first', 'Before deleting, installing or shutting down.', tg('mcpask')), rowc('In Live mode', 'Read only: it can look and measure, and change nothing.', seg('mcplive', [['off', 'Blocked'], ['read', 'Read only'], ['full', 'Allowed']])),
      row('Show when an agent acts', 'An AGENT mark in the status bar.', tg('mcpshow')))],
  system: ['System', 'info', () => grp('About', row('synos', 'Design 0.1 · by arstro'), row('Board', 'Orange Pi 5 · RK3588 · 8 GB'), row('Kernel', 'Linux 6.12 · PREEMPT_RT'),
    row('Update', 'Up to date. Never installs while Live mode is on.', `<button class="btn out" data-toast="synos is up to date.">Check</button>`)) +
    grp('Developer', row('Developer mode', 'Install unsigned packages. Show frame times.', tg('devmode'))) +
    grp('Power', `<div class="row" style="gap:8px"><div class="tx"></div><button class="btn" data-act="lock">Lock</button><button class="btn" data-act="restart">Restart</button><button class="btn dan out" data-act="off">Shut down</button></div>`)]
};

/* ───────── the full apps ───────── */
const PB = {
  audio: { c: AUD, src: [['in1', 'Scarlett in 1', 'USB'], ['in2', 'Scarlett in 2', 'USB'], ['sol', 'solaris', 'app'], ['pul', 'pulsar', 'app'], ['sys', 'System sounds', ''], ['hdmi', 'HDMI in', 'sound']],
    dst: ['Scarlett<br>out 1+2', 'Built-in<br>speaker', 'HDMI 1', 'Camera', 'solaris<br>input'], on: ['0:4', '1:4', '2:0', '3:0', '4:1', '5:3', '2:3'], no: ['2:4'] },
  video: { c: VID, src: [['', 'HDMI in', '1080p60'], ['', 'Camera', '2160p30'], ['', 'Visuals', 'app'], ['', 'interstellar', 'app']],
    dst: ['Built-in<br>panel', 'HDMI 1<br>stage', 'Encoder', 'Visuals<br>input'], on: ['0:2', '2:1', '1:3'], no: ['2:3'] },
  midi: { c: CTL, src: [['', 'Launchkey 49', 'USB'], ['', 'Touch keyboard', ''], ['', 'synos clock', '']],
    dst: ['solaris', 'pulsar', 'drum<br>factory', 'Visuals', 'MIDI out'], on: ['0:0', '0:1', '1:2', '2:0', '2:3', '2:4'], no: [] }
};
const matrix = t => { const d = PB[t]; return `<div class="mx" id="mx" style="--dc:${d.c};grid-template-columns:minmax(170px,max-content) repeat(${d.dst.length},minmax(92px,1fr))"><span></span>${d.dst.map(x => `<span class="ch">${x}</span>`).join('')}${d.src.map((s, r) => `<span class="rh">${s[0] ? mtr(s[0]) : ''}<span>${s[1]}<small>${s[2]}</small></span></span>` + d.dst.map((_, c) => `<button class="cell${d.on.includes(r + ':' + c) ? ' on' : ''}${d.no.includes(r + ':' + c) ? ' no' : ''}" data-rc="${r}:${c}" aria-label="${s[1]} to ${d.dst[c].replace('<br>', ' ')}"></button>`).join('')).join('')}</div>`; };
const LUTS = [['none', 'None', ''], ['slog3', 'S-Log3', 'contrast(1.4) saturate(1.35)'], ['vlog', 'V-Log', 'contrast(1.32) saturate(1.3)'], ['hlg', 'HLG', 'contrast(1.18) saturate(1.15)'], ['cinema', 'Natural Cinema', 'contrast(1.14) saturate(.88)'], ['teal', 'Natural Teal', 'hue-rotate(-20deg) saturate(1.12) contrast(1.06)']];
const lookOn = () => S.lut !== 'none' || [S.c_exp, S.c_wb, S.c_con, S.c_sat].some(v => Math.abs(v - .5) > .01);
const lookset = () => rowc('LUT', '', `<div class="pick" data-k="lut" style="display:flex;flex-wrap:wrap;gap:6px">${LUTS.map(l => `<button class="chip" data-v="${l[0]}">${l[1]}</button>`).join('')}<button class="chip" data-toast="Files opens here, to pick a .cube file.">From a file…</button></div>`) +
  [['c_exp', 'Exposure', 'v_exp'], ['c_wb', 'White balance', 'v_wb'], ['c_con', 'Contrast', 'v_con'], ['c_sat', 'Saturation', 'v_sat']].map(a => `<div class="row col" style="gap:0;padding-bottom:4px"><div style="display:flex;justify-content:space-between"><span>${a[1]}</span><span class="val num" data-b="${a[2]}"></span></div>${sld(a[0])}</div>`).join('') +
  rowc('Applies to', 'A raw take is never changed: its look is saved beside it.', seg('lookto', [['view', 'Viewfinder'], ['rec', 'Recording too']])) + `<div class="row"><div class="tx"></div><button class="btn out" data-act="lookreset">Reset</button></div>`;
const monset = () => rowc('Frame guide', '', seg('guide', [['off', 'Off'], ['2.39', '2.39'], ['1.78', '16:9'], ['1', '1:1']])) + row('False colour', 'Exposure shown as colours.', tg('falsec')) + row('Histogram', 'Measured on the full frame.', tg('scope')) + row('Tally', 'A red frame while recording.', tg('tally')) + row('Focus loupe', 'Tap the picture: a magnifying glass at 3×.', val('3×'));
const camset = () => S.cpanel === 'look' ? lookset() : S.cpanel === 'mon' ? monset() : rowc('Source', '', seg('cam', [['hdmi', 'HDMI'], ['csi', 'Camera'], ['usb', 'USB'], ['test', 'Test']])) + (
  S.cmode === 'video' ? rowc('Format', '', seg('codec', ['H.264', 'H.265'])) + rowc('Bitrate', '', sld('bitrate')) + `<div class="row">${tx('Sound', 'From Patchbay › Camera')}<span class="mtr h" data-m="hdmi" style="width:80px"><i></i></span></div>`
  : S.cmode === 'raw' ? row('Stored as', 'Each frame exactly as the source delivers it.', `<span class="val num" data-b="rawfmt"></span>`) + rowc('Lossless copy', 'MagicYUV is 3 to 4 times faster to make and to play than FFV1, and about 20 % bigger.', seg('lossless', [['off', 'Off'], ['magicyuv', 'MagicYUV'], ['ffv1', 'FFV1']])) + rowc('Make it', '', seg('lwhen', [['during', 'While recording'], ['after', 'Afterwards']])) + row('Delete raw when checked', 'After every frame and sample of the copy is compared.', tg('delraw')) + `<div class="row">${tx('Write buffer', 'Holds 2 s when the disk stalls.')}<span class="mtr h" data-m="wb" style="width:80px"><i></i></span></div>`
  : rowc('Format', '', seg('pfmt', [['jpeg', 'JPEG'], ['raw', 'Raw frame'], ['both', 'Both']])) + row('Grid', '', tg('grid')));
const VN = { raw: 'RAW', magicyuv: 'MagicYUV', ffv1: 'FFV1', h265: 'H.265', h264: 'H.264', jpeg: 'JPEG' };
let TAKES = [{ id: 14, n: 'take-014', info: 'HDMI in · 3840 × 2160 · 60 · 0:42', v: { raw: '31 GB' } }, { id: 10, n: 'take-010', info: 'HDMI in · 3840 × 2160 · 60 · 2:20', v: { magicyuv: '39 GB', h264: '210 MB' }, ok: 1 }, { id: 13, n: 'take-013', info: 'Camera · 3840 × 2160 · 30 · 3:10', v: { h265: '450 MB' } },
  { id: 12, n: 'take-012', info: 'HDMI in · 3840 × 2160 · 60 · 1:05', v: { ffv1: '9.8 GB', h264: '96 MB' }, ok: 1 }, { id: 11, n: 'photo-011', info: 'Camera · 3840 × 2160', v: { jpeg: '4.1 MB' } }], takeId = 14;
const jobText = t => t.job.ph === 'copy' ? `${VN[t.job.on]} copy · ${Math.round(t.job.p * 100)} %` : `Comparing every frame, byte for byte · ${Math.round(t.job.p * 100)} %`;
const takeHTML = t => `<div class="take" id="tk-${t.id}"><span class="thumb" style="--h:${t.id * 47 % 360}"></span><div class="tx"><b>${t.n}</b><small>${t.info}</small><div class="vars">${Object.entries(t.v).map(([k, z]) => `<span class="var${(k === 'ffv1' || k === 'magicyuv') && t.ok ? ' ok' : ''}${t.fresh === k ? ' bye' : ''}" data-var="${k}">${VN[k]} · ${z}${(k === 'ffv1' || k === 'magicyuv') && t.ok ? ' · checked' : ''}</span>`).join('')}</div>${t.job ? `<div class="job"><div class="prog" style="--v:${t.job.p}"><i></i></div><span class="jt">${jobText(t)}</span></div>` : ''}</div>${t.v.raw && !t.v.ffv1 && !t.v.magicyuv && !t.job ? `<button class="btn out" data-conv="${t.id}">Lossless copy</button>` : ''}</div>`;
const gallery = () => `<div style="max-width:880px;padding:0 20px 20px"><div class="gh">Today · ${TAKES.length} takes</div><div class="group">${TAKES.map(takeHTML).join('')}</div><p style="margin:0 16px;font-size:13px;color:var(--mut)">A take keeps every version of itself together. A raw is deleted only after its lossless copy was decoded and found identical.</p></div>`;
function redraw(t) { const e = $('#tk-' + t.id); if (!e) return; e.outerHTML = takeHTML(t); if (t.fresh) { $('#tk-' + t.id).getBoundingClientRect(); $$(`#tk-${t.id} .var.bye`).forEach(x => x.classList.remove('bye')); t.fresh = null; } }
function startJob(t, p = 0) { t.job = { p, ph: 'copy', on: S.lossless === 'ffv1' ? 'ffv1' : 'magicyuv' }; emit(`camera.job.started ${t.n} ${t.job.on}`); redraw(t); }
function addTake(photo) {
  const c = SRC[S.cam], sec = Math.max(1, Math.round((performance.now() - S.recT) / 1000)), id = ++takeId, raw = S.recMode === 'raw';
  const t = photo ? { id, n: 'photo-0' + id, info: `${c[0]} · ${c[1]} × ${c[2]}`, v: { jpeg: '4.0 MB' } } : { id, n: 'take-0' + id, info: `${c[0]} · ${c[1]} × ${c[2]} · ${c[3]} · 0:${two(sec)}`, v: raw ? { raw: (rawRate() * sec / 1000).toFixed(1) + ' GB' } : { [S.codec === 'H.264' ? 'h264' : 'h265']: Math.max(1, Math.round((2 + S.bitrate * 48) / 8 * sec)) + ' MB' } };
  if (lookOn() && (photo || S.lookto === 'rec' || raw)) t.info += ' · look ' + (S.lut === 'none' ? 'corrected' : LUTS.find(l => l[0] === S.lut)[1]) + (raw ? ' (beside the raw)' : '');
  TAKES.unshift(t); emit(`camera.take.saved ${t.n} ${Object.keys(t.v)[0]}`); toast((photo ? 'Photo saved: ' : 'Take saved: ') + t.n); if (S.ctab === 'gallery' && $('#camgal')) $('#camgal').innerHTML = gallery();
  if (raw && !photo && S.lossless !== 'off') startJob(t, S.lwhen === 'during' ? .8 : 0);
}
function camPanel(p, first) {
  S.cpanel = p; const tb = $('#cptabs'); if (!tb) return; const b = $(`[data-cp="${p}"]`, tb), ul = $('.ul', tb); $$('button', tb).forEach(x => x.classList.toggle('on', x === b)); ul.style.width = (b.offsetWidth - 24) + 'px'; ul.style.transform = `translateX(${b.offsetLeft + 12}px)`;
  const c = $('#camset'); if (first) { c.innerHTML = camset(); return sync(); } const sd = tb.parentNode; sd.scrollTo({ top: tb.offsetTop - sd.offsetTop, behavior: 'smooth' }); c.classList.add('out'); setTimeout(() => { c.innerHTML = camset(); c.classList.remove('out'); sync(); }, 140);
}
function camTab(t, first) {
  S.ctab = t; const tb = $('#camtabs'); if (!tb) return; const b = $(`[data-ctab="${t}"]`, tb), ul = $('.ul', tb); $$('button', tb).forEach(x => x.classList.toggle('on', x === b)); ul.style.width = (b.offsetWidth - 32) + 'px'; ul.style.transform = `translateX(${b.offsetLeft + 16}px)`;
  const lv = $('#camlive'), g = $('#camgal'), put = () => { lv.style.display = t === 'live' ? '' : 'none'; g.style.display = t === 'live' ? 'none' : ''; if (t === 'gallery') g.innerHTML = gallery(); const n = t === 'live' ? lv : g; n.style.opacity = 0; n.getBoundingClientRect(); n.style.opacity = 1; if (t === 'live') { $$('#appbody canvas').forEach(c => { c.width = c.clientWidth; c.height = c.clientHeight; }); camPanel(S.cpanel, true); } sync(); };
  if (first) put(); else { (t === 'live' ? g : lv).style.opacity = 0; setTimeout(put, 140); }
}
const SCENES = ['Rings', 'Lines', 'Grid', 'Bloom', 'Tunnel', 'Dust', 'Wave', 'Black'], HUES = [258, 190, 28, 330, 210, 150, 45, 0];
const FULL = {
  settings: () => `<div class="setg"><div class="rail">${Object.entries(PAGES).map(([k, p]) => `<button data-page="${k}">${ic(p[1])}<span>${p[0]}</span></button>`).join('')}</div><div class="detail" id="detail"></div></div>`,
  patchbay: () => `<div class="scroll"><div class="tabs" id="pbtabs">${[['audio', 'Audio'], ['video', 'Video'], ['midi', 'MIDI']].map(t => `<button data-tab="${t[0]}">${t[1]}</button>`).join('')}<i class="ul"></i></div><div id="mxw" style="overflow-x:auto">${matrix(S.pbtab)}</div>
    <p style="margin:0 24px;font-size:13px;color:var(--mut)">Rows are sources, columns are destinations. A crossed-out square would make a loop, so it cannot be connected.</p></div>`,
  capture: () => `<div id="camlive" class="two"><div class="pv"><canvas id="cv-cap"></canvas><i class="gridov" id="gridov"></i><i class="flash" id="flash"></i><span class="ov num" data-b="camsig"></span><span class="ov r num" data-b="tc"></span><span class="ov b" id="lookov" data-b="lookname"></span><i class="guide" id="guide"></i><i class="tally" id="tally"></i><canvas class="scope" id="cv-scope" width="132" height="60"></canvas><span class="loupe" id="loupe"><canvas id="cv-loupe" width="156" height="156"></canvas></span></div>
    <div class="side">${seg('cmode', [['photo', 'Photo'], ['video', 'Video'], ['raw', 'Raw']])}<button class="recbtn" data-act="rec"><i></i><span data-b="reclbl"></span></button>
    <div class="group" style="margin:0">${stats(['fps', 'frames / s'], ['drop', 'dropped'], ['crate', 'data rate'], ['cleft', 'room left'])}</div>
    <div class="tabs" id="cptabs" style="padding:0"><button data-cp="set">Settings</button><button data-cp="look">Look</button><button data-cp="mon">Monitor</button><i class="ul"></i></div>
    <div class="group" style="margin:0" id="camset">${camset()}</div></div></div><div id="camgal" class="scroll" style="display:none"></div>`,
  visuals: () => `<div class="two"><div class="pv"><canvas id="cv-vis"></canvas><span class="ov">To HDMI 1 · stage output</span><span class="ov r num" data-b="bpm1"></span></div>
    <div class="side"><div class="gh" style="margin:4px 4px 0">Scenes · change on the next bar</div><div class="pads" id="scenes">${SCENES.map((s, i) => `<button class="pad" data-scene="${i}" style="--c:hsl(${HUES[i]} 70% ${i === 7 ? 30 : 62}%)">${s}</button>`).join('')}</div>
    <div class="group" style="margin:0">${rowc('Follows', '', seg('visf', [['beat', 'Beat'], ['level', 'Sound level']]))}${rowc('Strength', '', sld('viss'))}</div></div></div>`,
  monitor: () => `<div class="scroll"><div class="mon">
    <div class="mcard"><div class="k">Audio block · time used <b><span data-b="cbt"></span> of <span data-b="blk"></span></b></div><canvas id="cv-cb"></canvas></div>
    <div class="mcard"><div class="k">Screen frame · time used <b><span data-b="ft"></span> of 16.7 ms</b></div><canvas id="cv-ft"></canvas></div>
    <div class="mcard"><div class="k">Processor cores <b data-b="temp"></b></div><div class="cores">${[0, 1, 2, 3, 4, 5, 6, 7].map(i => `<div${i > 5 ? ' class="a"' : ''}>${mtr('c' + i)}${i > 5 ? 'audio' : i < 4 ? 'small' : 'fast'}</div>`).join('')}</div></div>
    <div class="mcard"><div class="k">Real-time threads <b><span data-b="xruns"></span> drop-outs</b></div><table><tbody>
      <tr><td>audio graph</td><td class="num">FIFO 80</td><td>cores 6, 7</td></tr><tr><td>solaris · audio</td><td class="num">FIFO 80</td><td>cores 6, 7</td></tr>
      <tr><td>synos-clock</td><td class="num">FIFO 75</td><td>core 6</td></tr><tr><td>shell · compositor</td><td class="num">FIFO 20</td><td>cores 4, 5</td></tr></tbody></table></div></div></div>`
};
const placeholder = a => `<div class="ph">${tile(a)}<h6>${a.n}</h6><p>${a.d}</p><div class="uses">${a.uses.map(u => `<span class="chip">${u}</span>`).join('')}</div><p class="note">Not drawn in this mock. It runs as a synos app: one process, drawn through the app protocol.</p></div>`;

/* ───────── the screen ───────── */
const scr = $('#scr'), dev = $('#dev');
const NTF = [['files', 'Recording saved', 'take-014.mkv · 1.2 GB'], ['usb', 'Scarlett 2i2 connected', 'Now the main output'], ['info', 'Update ready', 'Installs when you leave Live mode']];
const KEYS = ['qwertyuiop', 'asdfghjkl', '^zxcvbnm<', '- _.#'];
scr.innerHTML = `
<div class="home" id="home"><div class="hhead">
  <div class="clock"><div class="time" data-b="time"></div><div class="date" data-b="date"></div></div>
  <div class="now">
    <button class="ncard" data-open="patchbay"><span class="k"><span class="dot" style="--c:${AUD}"></span>Audio</span><span class="v" data-b="outname"></span><span class="s num" data-b="engl"></span><span class="ms">${mtr('L')}${mtr('R')}</span></button>
    <button class="ncard" data-open="capture"><span class="k"><span class="dot" style="--c:${VID}"></span>Video</span><span class="v" data-b="vid"></span><span class="s" data-b="vids"></span></button>
    <button class="ncard" data-act="clock"><span class="k"><span class="dot" style="--c:${CTL}"></span>Clock</span><span class="v"><span class="num" data-b="bpm"></span> BPM</span><span class="s" data-b="bar"></span><span class="ms" style="align-items:flex-start"><span class="beats"><i></i><i></i><i></i><i></i></span></span></button>
  </div></div>
  <div class="grid">${[['Sound', 'solaris pulsar drum aether'], ['Picture', 'cosmo inter visuals capture'], ['System', 'patchbay monitor files settings clock terminal']].map(g => `<div class="gsec"><div class="gh">${g[0]}</div><div class="gg">${g[1].split(' ').map(appOf).map(a => `<button class="icon" data-open="${a.id}">${tile(a)}<span>${a.n}</span></button>`).join('')}</div></div>`).join('')}</div></div>
<div class="recents" id="recents"></div>
<div class="app" id="app"><div class="appbar"><button class="ibtn" data-act="back" aria-label="Back">${ic('back')}</button><h4 id="apptitle"></h4><div id="appacts"></div></div><div class="appbody" id="appbody"></div></div>
<div class="kbd" id="kbd">${KEYS.map((r, i) => `<div class="krow">${[...r].map(c => c === '^' ? `<button class="key w" data-key="shift">Shift</button>` : c === '<' ? `<button class="key w" data-key="del">Delete</button>` : c === ' ' ? `<button class="key sp" data-key=" ">space</button>` : c === '#' ? `<button class="key w go" data-key="done">Done</button>` : `<button class="key" data-key="${c}">${c}</button>`).join('')}</div>`).join('')}</div>
<div class="sbar" id="sbar"><span class="t" data-b="time"></span><span class="ind" id="i-live"><span class="lv">LIVE</span></span><span class="ind" id="i-agent"><span class="lv" style="background:var(--ctl)">AGENT</span></span><span class="ind" id="i-rec"><span class="rd"></span><span class="num" data-b="tc"></span></span>
  <span class="sp"></span><span class="ind" id="i-x"><span class="num" style="color:var(--warn)" data-b="xr"></span></span><span class="ind" id="i-bpm"><span class="num" data-b="bpm1"></span></span>
  <span class="ind on"><span class="num" data-b="eng"></span></span><span class="ind on"><span class="num" data-b="dspS"></span></span><span class="ind on"><span class="num" data-b="temp"></span></span>
  <span class="ind" id="i-bt">${ic('bt', 15)}</span><span class="ind" id="i-wifi">${ic('wifi', 15)}</span></div>
<div class="scrim" data-act="shadeclose"></div>
<div class="shade" id="shade"><div class="in">
  <div class="qs">${[['wifi', 'wifi', 'Wi-Fi'], ['bt', 'bt', 'Bluetooth'], ['dnd', 'moon', 'Do not disturb'], ['live', 'live', 'Live mode'], ['rm', 'motion', 'Reduce motion']].map(q => `<button class="qt" data-k="${q[0]}">${ic(q[1])}<span>${q[2]}</span></button>`).join('')}<button class="qt" data-act="lock">${ic('lock')}<span>Lock</span></button></div>
  <div class="srow" style="margin-top:8px">${ic('sun')}${sld('bright')}</div>
  <div class="srow">${ic('speaker')}${sld('vol')}<button class="chip" data-open="patchbay"><span data-b="outname"></span></button></div>
  <div class="gh" style="margin:10px 8px 8px">Notifications</div>
  <div class="held">Live mode is holding <span data-b="held"></span> notifications. They arrive when it ends.</div>
  <div class="nlist" id="nlist">${NTF.map(n => `<div class="ntf"><span class="lead-ic" style="width:40px;height:40px;border-radius:12px;display:grid;place-items:center;background:var(--w6)">${ic(n[0])}</span><div class="tx"><b>${n[1]}</b><small>${n[2]}</small></div><button class="ibtn" data-act="ntfx" aria-label="Dismiss">${ic('x', 18)}</button></div>`).join('')}<div class="empty" id="nonotif" style="display:none;padding:8px">No notifications</div></div>
  </div><div class="grabz" id="grabz"><div class="grab"></div></div></div>
<div class="navz" id="navz"><div class="pill" id="pill"><i></i></div></div>
<div class="dscrim" id="dscrim"><div class="dlg" id="dlg"></div></div>
<div class="toast" id="toast"></div>
<div class="lock" id="lock" data-act="unlock"><div class="time" data-b="time"></div><div class="date" data-b="date" style="color:var(--fg2)"></div><small>Swipe up or tap to open</small></div>
<div class="dim"></div>`;

function sync() {
  $$('[data-b]').forEach(e => { const f = B[e.dataset.b]; if (f) { const t = f(); if (e.textContent !== t) e.textContent = t; } });
  $$('[data-k]').forEach(e => {
    const v = S[e.dataset.k];
    if (e.matches('.tog,.qt,.ibtn')) { e.setAttribute('aria-pressed', !!v); e.classList.toggle('on', !!v); }
    else if (e.matches('.seg')) { const bs = $$('button', e); let i = bs.findIndex(b => b.dataset.v === String(v)); if (i < 0) i = 0; e.style.setProperty('--i', i); bs.forEach((b, j) => b.classList.toggle('on', j === i)); }
    else if (e.matches('.pick')) $$('[data-v]', e).forEach(b => b.classList.toggle('on', b.dataset.v === String(v)));
    else if (e.matches('.sld,.fader,.knob,.prog') && !e.classList.contains('drag')) e.style.setProperty('--v', v ?? 0);
  });
  scr.classList.toggle('live', S.live); dev.classList.toggle('rm', S.rm); dev.style.setProperty('--acc', S.accent); scr.style.setProperty('--b', .15 + .85 * S.bright);
  const on = (id, v) => $(id).classList.toggle('on', !!v);
  on('#i-live', S.live); on('#i-agent', S.mcpshow && performance.now() - S.agentT < 2600); const go = $('#gridov'); if (go) go.classList.toggle('on', S.grid && S.cmode === 'photo');
  const cv = $('#cv-cap'); if (cv) { cv.style.filter = `${LUTS.find(l => l[0] === S.lut)[2]} brightness(${Math.pow(2, (S.c_exp - .5) * 2).toFixed(3)}) contrast(${(.5 + S.c_con).toFixed(3)}) saturate(${(S.c_sat * 2).toFixed(3)}) hue-rotate(${((.5 - S.c_wb) * 40).toFixed(1)}deg)`; $('#lookov').classList.toggle('on', lookOn()); if (S.falsec) cv.style.filter += ' saturate(5) hue-rotate(140deg) contrast(1.5)'; $('#cv-loupe').style.filter = cv.style.filter;
    const g = $('#guide'); g.classList.toggle('on', S.guide !== 'off'); if (S.guide !== 'off') g.style.setProperty('--r', S.guide); $('#tally').classList.toggle('on', S.rec && S.tally); $('#cv-scope').classList.toggle('on', S.scope); } on('#i-rec', S.rec); on('#i-x', S.xr > 0); on('#i-bpm', S.play); on('#i-bt', S.bt); on('#i-wifi', S.wifi);
  $$('.recbtn').forEach(b => b.classList.toggle('on', S.rec)); $$('[data-scene]').forEach(b => b.classList.toggle('on', +b.dataset.scene === S.scene));
  $$('[data-tool]').forEach(b => b.classList.toggle('on', b.dataset.tool === 'live' ? S.live : b.dataset.tool === S.w + 'x' + S.h));
}

let toastT; function toast(m, kind = '') { const t = $('#toast'); clearTimeout(toastT); const show = () => { t.textContent = m; t.className = 'toast on ' + kind; toastT = setTimeout(() => t.classList.remove('on'), 3200); }; if (t.classList.contains('on')) { t.classList.remove('on'); toastT = setTimeout(show, 240); } else show(); }
function dialog(h) { $('#dlg').innerHTML = h; $('#dscrim').classList.add('on'); sync(); }
const closeDlg = () => $('#dscrim').classList.remove('on');

/* apps, home, recents */
let swT;
function mount(a) {
  $('#apptitle').textContent = a.n; $('#appbody').innerHTML = FULL[a.id] ? FULL[a.id]() : placeholder(a);
  $('#appacts').innerHTML = a.id === 'capture' ? `<div class="tabs" id="camtabs" style="padding:0"><button data-ctab="live">Live</button><button data-ctab="gallery">Gallery</button><i class="ul"></i></div>` : '';
  if (a.id === 'capture') camTab(S.ctab, true);
  if (a.id === 'settings') showPage(S.page, true); if (a.id === 'patchbay') setTab(S.pbtab, true);
  $$('#appbody canvas').forEach(c => { c.width = c.clientWidth; c.height = c.clientHeight; }); sync();
}
function origin(el) { const ap = $('#app'), sr = scr.getBoundingClientRect(); if (!el) { ap.style.transformOrigin = '50% 60%'; return; } const r = el.getBoundingClientRect(); ap.style.transformOrigin = `${(r.left + r.width / 2 - sr.left) / S.k}px ${(r.top + r.height / 2 - sr.top) / S.k - 28}px`; }
function openApp(id, el) {
  const a = appOf(id), ap = $('#app'); animP(0); closeDlg();
  if (S.app === id && scr.classList.contains('inapp')) return; emit('task.opened ' + (id === 'capture' ? 'camera' : id));
  const go = () => { origin(el && !el.closest('#app') ? el : $(`.icon[data-open="${id}"]`)); mount(a); ap.getBoundingClientRect(); ap.classList.add('open'); scr.classList.add('inapp'); scr.classList.remove('recs', 'kb'); };
  clearTimeout(swT); if (scr.classList.contains('inapp')) { ap.classList.remove('open'); scr.classList.remove('kb'); swT = setTimeout(go, 310); } else go();
  S.app = id; S.tasks = [id, ...S.tasks.filter(x => x !== id)];
}
function goHome() { if (scr.classList.contains('inapp') || scr.classList.contains('recs')) emit('nav.home'); clearTimeout(swT); origin($(`.icon[data-open="${S.app}"]`)); $('#app').classList.remove('open'); scr.classList.remove('inapp', 'recs', 'kb'); animP(0); }
function showRecents() {
  emit('nav.recents'); clearTimeout(swT); $('#app').classList.remove('open'); scr.classList.remove('inapp', 'kb'); animP(0);
  $('#recents').innerHTML = S.tasks.length ? S.tasks.map(id => { const a = appOf(id); return `<button class="rcard" data-open="${id}"><span class="rt">${tile(a)}${a.n}</span><p>${id === 'capture' && S.rec ? 'Recording goes on in synos-video.' : a.bg ? 'Paused on screen. Its sound keeps running.' : 'Paused. It draws nothing and uses no processor.'}</p><span class="chip x" data-act="taskx" data-id="${id}">Close</span></button>`; }).join('') : `<div class="empty">No recent apps</div>`;
  scr.classList.add('recs');
}
function showPage(k, first) {
  S.page = k; $$('.rail button').forEach(b => b.classList.toggle('on', b.dataset.page === k)); const d = $('#detail'); if (!d) return;
  const put = () => { d.innerHTML = `<div class="page pre"><h5>${PAGES[k][0]}</h5>${PAGES[k][2]()}</div>`; d.scrollTop = 0; d.classList.remove('out'); sync(); d.getBoundingClientRect(); $('.page', d).classList.remove('pre'); };
  scr.classList.remove('kb'); if (first) put(); else { d.classList.add('out'); setTimeout(put, 130); }
}
function setTab(t, first) {
  S.pbtab = t; const tb = $('#pbtabs'), b = $(`[data-tab="${t}"]`, tb), ul = $('.ul', tb); $$('button', tb).forEach(x => x.classList.toggle('on', x === b));
  ul.style.width = (b.offsetWidth - 32) + 'px'; ul.style.transform = `translateX(${b.offsetLeft + 16}px)`;
  if (!first) { const m = $('#mx'); m.classList.add('out'); setTimeout(() => { $('#mxw').innerHTML = matrix(t); const n = $('#mx'); n.classList.add('out'); n.getBoundingClientRect(); n.classList.remove('out'); }, 130); }
}

/* the quick panel: follows the finger, then finishes on its own */
let shT;
function setP(p) { S.p = p; scr.classList.remove('shanim', 'shclose'); scr.classList.add('shvis'); scr.style.setProperty('--p', p); }
function animP(to) { if (S.p === to && !scr.classList.contains('shvis')) return; if ((S.p > .5) !== (to > .5) || (S.p > 0 && S.p < 1)) emit(to ? 'shade.opened' : 'shade.closed'); scr.classList.add('shanim', 'shvis'); scr.classList.toggle('shclose', to === 0); S.p = to; scr.style.setProperty('--p', to); scr.classList.toggle('shopen', to === 1); clearTimeout(shT); shT = setTimeout(() => { scr.classList.remove('shanim', 'shclose'); if (to === 0) scr.classList.remove('shvis'); }, 450); }
function dragShade(el, fromOpen) {
  el.addEventListener('pointerdown', e => {
    if (fromOpen && S.p < 1) return; e.preventDefault(); el.setPointerCapture(e.pointerId); const y0 = e.clientY, H = $('#shade').offsetHeight * S.k, t0 = performance.now(); let moved = 0, last = S.p;
    const mv = ev => { const dy = ev.clientY - y0; moved = Math.max(moved, Math.abs(dy)); if (moved > 6) { last = clamp((fromOpen ? 1 : 0) + dy / H); setP(last); } };
    const up = ev => { el.removeEventListener('pointermove', mv); const fast = performance.now() - t0 < 260 && moved > 30; if (moved <= 6) animP(S.p > .5 ? 0 : 1); else if (fromOpen) animP(last < .75 || fast ? 0 : 1); else animP(last > .3 || fast ? 1 : 0); };
    el.addEventListener('pointermove', mv); el.addEventListener('pointerup', up, { once: true }); el.addEventListener('pointercancel', up, { once: true });
  });
}
dragShade($('#sbar'), false); dragShade($('#grabz'), true);

/* the bottom edge: home, recents, and the hold that Live mode asks for */
(() => {
  const nz = $('#navz'), pill = $('#pill'); let holdT;
  nz.addEventListener('pointerdown', e => {
    e.preventDefault(); nz.setPointerCapture(e.pointerId); const y0 = e.clientY, t0 = performance.now(); let done = false;
    const guard = S.live && S.holdleave && scr.classList.contains('inapp') && S.p === 0;
    if (guard) { pill.classList.add('hold'); holdT = setTimeout(() => { done = true; pill.classList.remove('hold'); goHome(); }, 600); }
    nz.addEventListener('pointerup', ev => {
      clearTimeout(holdT); pill.classList.remove('hold'); if (done) return; const dy = (ev.clientY - y0) / S.k, dt = performance.now() - t0;
      if (S.p > 0) return animP(0); if (scr.classList.contains('locked')) return scr.classList.remove('locked');
      if (guard) return toast('Live mode is on. Hold the bottom bar to leave.', 'warn');
      if (dy < -40 && dt > 300) return showRecents();
      if (scr.classList.contains('inapp') || scr.classList.contains('recs')) goHome(); else showRecents();
    }, { once: true });
  });
})();

/* drags: slider, fader, knob, XY. All move by how far the finger travelled. */
document.addEventListener('pointerdown', e => {
  const el = e.target.closest('.sld,.fader,.knob,.xy'); if (!el) return; e.preventDefault();
  const k = el.closest('.dev') ? S.k : 1, cs = getComputedStyle(el), x0 = e.clientX, y0 = e.clientY; el.setPointerCapture(e.pointerId); el.classList.add('drag');
  const xy = el.matches('.xy'), hor = el.matches('.sld'), v0 = +cs.getPropertyValue('--v') || 0, a0 = +cs.getPropertyValue('--x') || 0, b0 = +cs.getPropertyValue('--y') || 0;
  const len = hor ? el.clientWidth - 24 : el.matches('.fader') ? el.clientHeight - 22 : 170;
  const mv = ev => {
    if (xy) { el.style.setProperty('--x', clamp(a0 + (ev.clientX - x0) / el.clientWidth)); el.style.setProperty('--y', clamp(b0 + (y0 - ev.clientY) / el.clientHeight)); return; }
    const v = clamp(v0 + (hor ? ev.clientX - x0 : y0 - ev.clientY) / k / len); el.style.setProperty('--v', v); if (el.dataset.k) { S[el.dataset.k] = v; sync(); }
  };
  const up = () => { el.classList.remove('drag'); el.removeEventListener('pointermove', mv); if (el.dataset.k) onSet(el.dataset.k); sync(); };
  el.addEventListener('pointermove', mv); el.addEventListener('pointerup', up, { once: true }); el.addEventListener('pointercancel', up, { once: true });
});

/* every tap */
let taps = [], shift = false;
const setBpm = b => { const p = beatPos(); S.bpm = clamp(b, 40, 240); S.t0 = performance.now() - p * 60000 / S.bpm; emit('clock.tempo ' + S.bpm.toFixed(1)); };
const ACT = {
  lookreset: () => { S.lut = 'none'; S.c_exp = S.c_wb = S.c_con = S.c_sat = .5; emit('camera.look.reset'); },
  back: goHome, home: goHome, recents: showRecents, shade: () => animP(S.p > .5 ? 0 : 1), shadeclose: () => animP(0), dlgclose: closeDlg,
  lock: () => { animP(0); closeDlg(); scr.classList.add('locked'); emit('lock.locked'); }, unlock: () => { scr.classList.remove('locked'); emit('lock.opened'); },
  live: () => { S.live = !S.live; onSet('live'); },
  rec: () => {
    if (S.cmode === 'photo' && !S.rec) { const f = $('#flash'); if (f) { f.classList.remove('go'); f.getBoundingClientRect(); f.classList.add('go'); } return addTake(true); }
    if (!S.rec && S.cmode === 'raw' && S.recto !== 'nvme') { emit('camera.rejected raw needs the internal drive'); return toast('Raw at ' + B.crate() + ' needs the internal drive.', 'warn'); }
    S.rec = !S.rec; if (S.rec) { S.recT = performance.now(); S.recMode = S.cmode; emit('camera.recording.started mode=' + S.cmode + ' source=' + S.cam); toast(S.cmode === 'raw' ? 'Recording raw at ' + B.crate() + '.' : 'Recording.'); } else addTake(false);
  },
  play: () => { S.play = !S.play; S.t0 = performance.now(); emit(S.play ? 'clock.started' : 'clock.stopped'); },  'bpm-': () => setBpm(S.bpm - 1), 'bpm+': () => setBpm(S.bpm + 1),
  tap: () => { const n = performance.now(); taps = taps.filter(t => n - t < 2500).concat(n); if (taps.length > 2) setBpm(Math.round(60000 / ((n - taps[0]) / (taps.length - 1)))); },
  clock: () => dialog(`<h6>Clock</h6><p style="margin-bottom:4px">One tempo for every app, for MIDI and for the stage screen.</p><div class="bpm"><button class="ibtn" data-act="bpm-" aria-label="Slower" style="background:var(--w6)">${ic('minus')}</button><b data-b="bpm"></b><button class="ibtn" data-act="bpm+" aria-label="Faster" style="background:var(--w6)">${ic('plus')}</button></div><div class="acts"><button class="btn out" data-act="tap">Tap tempo</button><button class="btn" data-act="play" style="min-width:92px"><span data-b="playlbl"></span></button><button class="btn pri" data-act="dlgclose">Done</button></div>`),
  off: () => dialog(`<h6>Shut down?</h6><p>${S.rec ? 'A recording is running. It will be finished and saved first.' : 'Open projects are saved first.'}</p><div class="acts"><button class="btn" data-act="dlgclose">Cancel</button><button class="btn dan" data-act="dlgclose">Shut down</button></div>`),
  restart: () => dialog(`<h6>Restart?</h6><p>Open projects are saved first.</p><div class="acts"><button class="btn" data-act="dlgclose">Cancel</button><button class="btn pri" data-act="dlgclose">Restart</button></div>`),
  kb: (el) => { scr.classList.add('kb'); el.classList.add('on'); const d = $('#detail'); d.style.paddingBottom = '250px'; el.scrollIntoView({ block: 'center', behavior: 'smooth' }); },
  ntfx: (el) => { el.closest('.ntf').classList.add('bye'); setTimeout(() => { if (!$$('#nlist .ntf:not(.bye)').length) $('#nonotif').style.display = ''; }, 420); },
  taskx: (el) => { const c = el.closest('.rcard'); c.classList.add('bye'); S.tasks = S.tasks.filter(x => x !== el.dataset.id); if (el.dataset.id === S.app) S.app = null; setTimeout(() => { if (scr.classList.contains('recs')) showRecents(); }, 440); }
};
document.addEventListener('click', e => {
  const t = e.target; let el;
  if ((el = t.closest('[data-key]'))) { const k = el.dataset.key; if (k === 'done') { scr.classList.remove('kb'); $$('.field').forEach(f => f.classList.remove('on')); const d = $('#detail'); if (d) d.style.paddingBottom = ''; } else if (k === 'shift') shift = !shift; else if (k === 'del') S.host = S.host.slice(0, -1); else if (S.host.length < 24) { S.host += shift ? k.toUpperCase() : k; shift = false; } return sync(); }
  if ((el = t.closest('[data-act]'))) { ACT[el.dataset.act](el); e.stopPropagation(); return sync(); }
  if ((el = t.closest('[data-open]'))) return openApp(el.dataset.open, el);
  if ((el = t.closest('[data-toast]'))) return toast(el.dataset.toast);
  if ((el = t.closest('[data-page]'))) return showPage(el.dataset.page);
  if ((el = t.closest('[data-tab]'))) return setTab(el.dataset.tab);
  if ((el = t.closest('[data-ctab]'))) return camTab(el.dataset.ctab);
  if ((el = t.closest('[data-cp]'))) return camPanel(el.dataset.cp);
  if ((el = t.closest('#camlive .pv'))) { const l = $('#loupe'), r = el.getBoundingClientRect(); if (l.classList.contains('on')) { l.classList.remove('on'); emit('camera.loupe.closed'); } else { S.lx = (e.clientX - r.left) / r.width; S.ly = (e.clientY - r.top) / r.height; l.style.left = S.lx * 100 + '%'; l.style.top = S.ly * 100 + '%'; l.classList.add('on'); emit(`camera.loupe.opened x=${S.lx.toFixed(2)} y=${S.ly.toFixed(2)}`); } return; }
  if ((el = t.closest('[data-conv]'))) return startJob(TAKES.find(x => x.id === +el.dataset.conv));
  if ((el = t.closest('[data-run]'))) return run(el.dataset.run);
  if ((el = t.closest('.cell'))) { el.classList.toggle('on'); const d = PB[S.pbtab], rc = el.dataset.rc; d.on = el.classList.contains('on') ? [...d.on, rc] : d.on.filter(x => x !== rc); return; }
  if ((el = t.closest('[data-scene]'))) { vis.from = S.scene; vis.t = performance.now(); S.scene = +el.dataset.scene; return sync(); }
  if ((el = t.closest('[data-size]'))) return setSize(...el.dataset.size.split('x').map(Number));
  if ((el = t.closest('.seg button'))) { S[el.parentNode.dataset.k] = el.dataset.v; onSet(el.parentNode.dataset.k); return sync(); }
  if ((el = t.closest('.pick [data-v]'))) { S[el.parentNode.dataset.k] = el.dataset.v; onSet(el.parentNode.dataset.k); return sync(); }
  if ((el = t.closest('button[data-k]'))) { const k = el.dataset.k; S[k] = !S[k]; onSet(k); return sync(); }
  if ((el = t.closest('[data-path]'))) return setPath(el.dataset.path);
  if ((el = t.closest('.box'))) return selBox(el.dataset.id);
});
/* one grammar for the screen, a shell and an agent: public names, legal values, events */
const KEY = { 'audio.rate': 'rate', 'audio.buffer': 'buf', 'audio.output': 'out', 'audio.volume': 'vol', live: 'live', 'clock.bpm': 'bpm', 'display.accent': 'accent', 'display.brightness': 'bright', 'display.reduce_motion': 'rm', 'camera.source': 'cam', 'camera.mode': 'cmode', 'camera.lossless': 'lossless', 'camera.lossless_when': 'lwhen', 'camera.guide': 'guide', 'camera.false_colour': 'falsec', 'camera.lut': 'lut', 'camera.exposure': 'c_exp', 'camera.white_balance': 'c_wb', 'camera.contrast': 'c_con', 'camera.saturation': 'c_sat', 'camera.look_applies_to': 'lookto', 'camera.delete_raw_when_checked': 'delraw', 'video.codec': 'codec', 'video.encoder': 'enc', 'cpu.speed': 'gov', 'net.wifi': 'wifi', 'net.bluetooth': 'bt', 'storage.record_to': 'recto', 'agent.enabled': 'mcp', 'agent.live_mode': 'mcplive' };
const PUB = Object.fromEntries(Object.entries(KEY).map(([a, b]) => [b, a]));
const LEGAL = { rate: ['44.1', '48', '96'], buf: ['32', '64', '128', '256', '512'], out: ['scar', 'codec', 'hdmi'], cam: ['hdmi', 'csi', 'usb', 'test'], cmode: ['photo', 'video', 'raw'], lossless: ['off', 'magicyuv', 'ffv1'], lwhen: ['during', 'after'], guide: ['off', '2.39', '1.78', '1'], lut: ['none', 'slog3', 'vlog', 'hlg', 'cinema', 'teal'], lookto: ['view', 'rec'], codec: ['H.264', 'H.265'], enc: ['hw', 'sw'], gov: ['bal', 'perf'], recto: ['nvme', 'usb', 'sd'], mcplive: ['off', 'read', 'full'] };
const LOG = [];
function emit(t) { say('[evt] ' + t, 'v'); }
function say(t, c = '') { const l = $('#log'); if (!l) return; const d = document.createElement('div'); d.className = c; d.textContent = t; l.appendChild(d); while (l.children.length > 80) l.firstChild.remove(); l.scrollTop = l.scrollHeight; }
function run(line) {
  line = line.trim(); if (!line) return; say('> ' + line, 'c'); const w = line.split(/\s+/), bad = m => { say('error: ' + m, 'e'); emit('command.rejected ' + m); };
  if (!S.mcp && line !== 'set agent.enabled=true') return bad('the agent is switched off in Settings › Agent');
  const reads = ['state', 'api', 'camera frame', 'screen'].includes(line);
  if (S.live && !reads && S.mcplive !== 'full') return bad(S.mcplive === 'off' ? 'Live mode is on: the agent is blocked' : 'Live mode is on: the agent may read, not change');
  S.agentT = performance.now(); setTimeout(sync, 2700);
  if (line === 'state') { ['live=' + S.live, 'task=' + (scr.classList.contains('inapp') ? S.app === 'capture' ? 'camera' : S.app : 'home'), 'audio ' + B.engl() + ' load=' + B.dsp() + ' xruns=' + S.xr, 'camera source=' + S.cam + ' mode=' + S.cmode + ' recording=' + S.rec + ' takes=' + TAKES.length, 'clock bpm=' + S.bpm.toFixed(1) + ' playing=' + S.play].forEach(x => say('  ' + x)); }
  else if (line === 'api') say('  ' + Object.keys(KEY).length + ' settings · commands: app open, home, recents, shade, lock, set, camera record|photo|convert, clock play|stop, state, screen, camera frame');
  else if (line === 'screen' || line === 'camera frame') say('  (an image: ' + (line === 'screen' ? S.w + ' × ' + S.h + ', the frame on the panel now' : SRC[S.cam][1] + ' × ' + SRC[S.cam][2] + ' ' + SRC[S.cam][4] + ', scaled to 1280 wide') + ')');
  else if (w[0] === 'app' && w[1] === 'open') { const id = w[2] === 'camera' ? 'capture' : w[2]; if (!appOf(id)) return bad(`unknown app '${w[2]}'`); openApp(id); }
  else if (line === 'home') goHome(); else if (line === 'recents') showRecents(); else if (line === 'lock') ACT.lock();
  else if (w[0] === 'shade' && (w[1] === 'open' || w[1] === 'close')) animP(w[1] === 'open' ? 1 : 0);
  else if (line === 'camera record start') { if (S.rec) return bad('already recording'); if (S.cmode === 'photo') { S.cmode = 'video'; onSet('cmode'); } ACT.rec(); }
  else if (line === 'camera record stop') { if (!S.rec) return bad('not recording'); ACT.rec(); }
  else if (line === 'camera photo') { if (S.rec) return bad('recording: stop first'); S.cmode = 'photo'; onSet('cmode'); ACT.rec(); }
  else if (w[0] === 'camera' && w[1] === 'convert') { const t = TAKES.find(x => x.n === w[2]); if (!t) return bad(`unknown take '${w[2]}'`); if (!t.v.raw || t.v.ffv1 || t.v.magicyuv || t.job) return bad(w[2] + ' has no raw to copy'); startJob(t); }
  else if (line === 'clock play' || line === 'clock stop') { if (S.play !== (w[1] === 'play')) ACT.play(); }
  else if (w[0] === 'set') {
    const m = /^([\w.]+)=(.+)$/.exec(w.slice(1).join(' ')); if (!m) return bad('set needs key=value'); const k = KEY[m[1]]; let v = m[2];
    if (!k) return bad(`unknown key '${m[1]}'`);
    if (LEGAL[k]) { if (!LEGAL[k].includes(v)) return bad(`${m[1]}: '${v}' is not one of ${LEGAL[k].join(', ')}`); }
    else if (typeof S[k] === 'boolean') { if (v !== 'true' && v !== 'false') return bad(`${m[1]}: true or false`); v = v === 'true'; }
    else if (k === 'accent') { if (!/^#[0-9a-fA-F]{6}$/.test(v)) return bad('display.accent: a colour like #4F7EF7'); }
    else { const lo = k === 'bpm' ? 40 : 0, hi = k === 'bpm' ? 240 : 1; if (isNaN(v) || +v < lo || +v > hi) return bad(`${m[1]}: a number from ${lo} to ${hi}`); v = +v; }
    if (k === 'bpm') setBpm(v); else { S[k] = v; onSet(k); }
  } else return bad(`unknown command '${w[0]}'`);
  sync();
}
function onSet(k) {
  if (PUB[k] && k !== 'bpm') emit('settings.changed ' + PUB[k] + '=' + (typeof S[k] === 'number' ? S[k].toFixed(2) : S[k]));
  if (k === 'guide') { const g = $('#guide'); if (g && S.guide !== 'off' && g.classList.contains('on')) { g.classList.remove('on'); setTimeout(sync, 200); return; } }
  if (k === 'cmode') { const c = $('#camset'); if (c) { c.classList.add('out'); setTimeout(() => { c.innerHTML = camset(); c.classList.remove('out'); sync(); }, 140); } }
  if (k === 'live' && S.p === 0) toast(S.live ? 'Live mode is on. Notifications are held.' : 'Live mode is off.');
  if (k === 'bt' && S.bt) toast('Bluetooth sound is late by 100 ms or more.', 'warn');
  if (k === 'buf' || k === 'gov' || k === 'rate') S.xr = 0;
  if (k === 'enc' && S.enc === 'sw') toast('Software encoding takes processor time from sound.', 'warn');
}

/* sizes */
function fit() { const W = $('#devwrap').parentNode.clientWidth - 20; S.k = Math.min(1, W / S.w); dev.style.width = S.w + 'px'; dev.style.height = S.h + 'px'; dev.style.transform = `scale(${S.k})`; const w = $('#devwrap'); w.style.width = S.w * S.k + 'px'; w.style.height = S.h * S.k + 'px'; w.style.marginLeft = w.style.marginRight = 'auto'; }
function setSize(w, h) { if (w === S.w) return; dev.classList.add('sw'); setTimeout(() => { S.w = w; S.h = h; fit(); $$('#appbody canvas').forEach(c => { c.width = c.clientWidth; c.height = c.clientHeight; }); if (S.app === 'patchbay' && scr.classList.contains('inapp')) setTab(S.pbtab, true); sync(); dev.classList.remove('sw'); }, 180); }
addEventListener('resize', fit);
$('#tools').innerHTML = [['home', 'Home'], ['back', 'Back'], ['recents', 'Recents'], ['shade', 'Quick panel'], ['lock', 'Lock']].map(b => `<button class="tbtn" data-act="${b[0]}">${b[1]}</button>`).join('') +
  `<button class="tbtn" data-act="live" data-tool="live">Live mode</button><span class="sp"></span><span class="note">Screen</span>` + [['1280x800', '10 inch · 1280 × 800'], ['1024x600', '7 inch · 1024 × 600'], ['800x480', '5 inch · 800 × 480']].map(s => `<button class="tbtn" data-size="${s[0]}" data-tool="${s[0]}">${s[1]}</button>`).join('');

$('#runs').innerHTML = ['app open camera', 'set camera.mode=raw', 'camera record start', 'set camera.lut=slog3', 'camera record stop', 'camera convert take-014', 'set audio.buffer=128', 'set audio.bufer=128', 'set clock.bpm=128', 'set live=true', 'set live=false', 'screen', 'state'].map(c => `<button class="run" data-run="${c}">${c}</button>`).join('');
$('#cin').addEventListener('submit', e => { e.preventDefault(); const i = $('#cinp'); run(i.value); i.value = ''; });

/* ───────── what moves by itself: meters, beat, canvases ───────── */
const lv = {}, vis = { from: 0, t: -1e9 }, hist = { cb: [], ft: [] };
const noise = (t, s) => .5 + .5 * Math.sin(t * s) * Math.sin(t * s * .37 + 1.3);
function graph(c, a, max, color) {
  const g = c.getContext('2d'), w = c.width, h = c.height; g.clearRect(0, 0, w, h); g.strokeStyle = 'rgba(255,255,255,.22)'; g.setLineDash([4, 4]); g.beginPath(); g.moveTo(0, 6.5); g.lineTo(w, 6.5); g.stroke(); g.setLineDash([]);
  g.strokeStyle = color; g.lineWidth = 2; g.lineJoin = 'round'; g.beginPath(); a.forEach((v, i) => { const x = w - (a.length - 1 - i) * (w / 119), y = h - 2 - clamp(v / max) * (h - 8); i ? g.lineTo(x, y) : g.moveTo(x, y); }); g.stroke();
}
function blobs(g, w, h, t, hue, kick) {
  g.fillStyle = '#07080a'; g.fillRect(0, 0, w, h);
  for (let i = 0; i < 4; i++) { const x = w * (.5 + .36 * Math.sin(t * .23 + i * 1.7)), y = h * (.5 + .34 * Math.cos(t * .19 + i * 2.3)), r = Math.min(w, h) * (.34 + .08 * i) * (1 + kick * .06); const gr = g.createRadialGradient(x, y, 0, x, y, r); gr.addColorStop(0, `hsla(${hue + i * 26},70%,58%,.55)`); gr.addColorStop(1, 'hsla(0,0%,0%,0)'); g.fillStyle = gr; g.fillRect(0, 0, w, h); }
}
function scene(g, w, h, t, i, kick, a) {
  if (i === 7 || a <= 0) return; const hue = HUES[i], cx = w / 2, cy = h / 2, m = Math.min(w, h); g.save(); g.globalAlpha = a; g.lineWidth = 2; g.strokeStyle = `hsl(${hue} 75% 64%)`; g.fillStyle = `hsl(${hue} 75% 64%)`;
  const kind = i % 4;
  if (kind === 0) for (let k = 1; k <= 6; k++) { g.globalAlpha = a * (1 - k / 8); g.beginPath(); g.arc(cx, cy, m * (.07 * k + .03 * kick) * (1 + .12 * Math.sin(t + k)), 0, 7); g.stroke(); }
  if (kind === 1) for (let k = 0; k < 14; k++) { const an = t * .35 + k * Math.PI / 7; g.globalAlpha = a * (.35 + .65 * ((k % 4 === 0) ? kick : .5)); g.beginPath(); g.moveTo(cx + Math.cos(an) * m * .1, cy + Math.sin(an) * m * .1); g.lineTo(cx + Math.cos(an) * m * .46, cy + Math.sin(an) * m * .46); g.stroke(); }
  if (kind === 2) for (let x = 0; x < 9; x++) for (let y = 0; y < 5; y++) { const on = noise(t * .8 + x * 1.9 + y * 2.7, 1.3); g.globalAlpha = a * (.12 + .7 * on * (.5 + .5 * kick)); g.beginPath(); g.arc(w * (x + .5) / 9, h * (y + .5) / 5, m * .028, 0, 7); g.fill(); }
  if (kind === 3) { g.globalAlpha = a; blobs(g, w, h, t * 2, hue, kick); }
  g.restore();
}
let lastSync = 0, lastX = 0, lastT = performance.now();
function tick(now) {
  const t = now / 1000, pos = beatPos(), fr = pos % 1, kick = S.play ? Math.exp(-fr * 5) : 0, inapp = scr.classList.contains('inapp');
  S.load += ((8 + 640 / +S.buf * (+S.rate / 48) * .9 + (S.play ? 9 : 0) + (S.rec && S.enc === 'sw' ? 14 : S.rec ? 2 : 0) + 3 * noise(t, 2.1)) - S.load) * .05;
  const tg = { L: S.vol * (S.play ? .35 + .5 * kick + .1 * noise(t, 9) : .04), in1: .25 + .45 * noise(t, 5.3) * noise(t, 1.1), in2: .06 + .1 * noise(t, 3.1), sol: S.play ? .3 + .55 * kick : 0, pul: S.play ? .25 + .4 * Math.exp(-((pos * 2) % 1) * 4) : 0, sys: 0, hdmi: .4 + .25 * noise(t, 6.7) };
  tg.wb = S.rec && S.recMode === 'raw' ? .12 + .3 * noise(t, 2.3) : 0; tg.R = tg.L * (.9 + .1 * noise(t, 7)); for (let i = 0; i < 8; i++) tg['c' + i] = i > 5 ? clamp(S.load / 100 * (i === 6 ? 1.5 : 1.2)) : i > 3 ? .18 + .3 * noise(t + i, 1.7) : (S.live && S.freeze ? .04 : .1 + .25 * noise(t + i * 3, .9));
  $$('[data-m]').forEach(e => { const id = e.dataset.m, to = tg[id] ?? 0; lv[id] = (lv[id] ?? 0) + (to - (lv[id] ?? 0)) * (to > (lv[id] ?? 0) ? .5 : .1); e.style.setProperty('--l', lv[id].toFixed(3)); });
  const bi = S.play ? Math.floor(pos) % 4 : -1; $$('.beats i').forEach((d, i) => d.classList.toggle('on', i === bi && fr < .35));
  if (S.buf === '32' && S.gov === 'bal' && now - lastX > 4200) { lastX = now; S.xr++; emit('audio.xrun node=solaris late=0.4ms'); }
  TAKES.forEach(t => { if (!t.job) return; t.job.p += (now - lastT) / (t.job.ph === 'copy' ? (t.job.on === 'ffv1' ? 7000 : 2200) : (t.job.on === 'ffv1' ? 4000 : 1300)); if (t.job.p >= 1) { if (t.job.ph === 'copy') { t.job.ph = 'check'; t.job.p = 0; } else { t.v[t.job.on] = (parseFloat(t.v.raw) * (t.job.on === 'ffv1' ? .31 : .37)).toFixed(1) + ' GB'; t.ok = 1; t.fresh = t.job.on; emit(`camera.job.verified ${t.n} identical`); const del = S.delraw; delete t.job; if (del) { delete t.v.raw; emit(`camera.variant.removed ${t.n} raw`); } redraw(t); return; } } const e = $('#tk-' + t.id); if (e) { $('.prog', e).style.setProperty('--v', t.job.p); $('.jt', e).textContent = jobText(t); } }); lastT = now;
  if (inapp && S.app === 'capture' && S.ctab === 'live') { const c = $('#cv-cap'); if (c && c.width) { blobs(c.getContext('2d'), c.width, c.height, t, { hdmi: 195, csi: 120, usb: 30, test: 280 }[S.cam], 0);
    if ($('#loupe').classList.contains('on')) { const z = 52; $('#cv-loupe').getContext('2d').drawImage(c, clamp(S.lx * c.width - z / 2, 0, c.width - z), clamp(S.ly * c.height - z / 2, 0, c.height - z), z, z, 0, 0, 156, 156); }
    if (S.scope) { const h = $('#cv-scope'), g = h.getContext('2d'); g.clearRect(0, 0, 132, 60); g.fillStyle = 'rgba(255,255,255,.75)'; const m = .28 + (S.c_exp - .5) * .7; for (let i = 0; i < 44; i++) { const x = i / 43, v = Math.exp(-Math.pow((x - m) / .16, 2)) * .8 + Math.exp(-Math.pow((x - m - .4) / .1, 2)) * .35 * (.8 + .2 * noise(t + i, 3)); g.fillRect(i * 3, 60 - v * 56, 2, v * 56); } } } }
  if (inapp && S.app === 'visuals') { const c = $('#cv-vis'); if (c) { const g = c.getContext('2d'), u = clamp((now - vis.t) / 420), e = u * u * (3 - 2 * u), k = (S.visf === 'level' ? lv.L || 0 : kick) * (.3 + (S.viss ?? .7)); g.fillStyle = '#050507'; g.fillRect(0, 0, c.width, c.height); scene(g, c.width, c.height, t, vis.from, k, 1 - e); scene(g, c.width, c.height, t, S.scene, k, e); } }
  if (now - lastSync > 125) {
    lastSync = now; const blk = lat().blk; hist.cb.push(blk * S.load / 100 * (.8 + .4 * noise(t, 11)) + (S.buf === '32' && S.gov === 'bal' && now - lastX < 200 ? blk : 0)); hist.ft.push(4.5 + 3 * noise(t, 4.1) + (S.p > 0 && S.p < 1 ? 3 : 0));
    if (hist.cb.length > 120) { hist.cb.shift(); hist.ft.shift(); }
    if (inapp && S.app === 'monitor') { const a = $('#cv-cb'), b = $('#cv-ft'); if (a) { graph(a, hist.cb, blk, AUD); graph(b, hist.ft, 16.7, '#4F7EF7'); } }
    sync();
  }
  requestAnimationFrame(tick);
}

/* ───────── layers ───────── */
const H = 'have', N = 'new', L = 'linux';
const LAYERS = [
  ['Apps', 'what the user opens', '#DBDBDB', [
    ['a_sol', 'solaris', H, 'The studio (DAW). One process; its engine is one node in the audio graph.', 'arstro::audio, arstro::clock, DSP library', 'App protocol to the shell', 'Audio thread FIFO 80'],
    ['a_pul', 'pulsar · drum factory · aether', H, 'The instruments and the vocal chain as stand-alone touch apps. Today they live inside Solaris or as plugins; each needs a touch app.', 'arstro::audio, DSP library', 'App protocol', 'Audio thread FIFO 80'],
    ['a_cos', 'cosmo', H, 'The photo editor. It already has a touch layout.', 'Artboard, ImageProcessing', 'App protocol', 'Normal'],
    ['a_int', 'interstellar', H, 'Video colour and cutting. Decode and export go through the video chip.', 'arstro::video, ImageProcessing', 'App protocol', 'Normal'],
    ['a_vis', 'Visuals', N, 'Live graphics for a stage screen, in time with the system clock and the sound level.', 'arstro::video, arstro::clock, GPU', 'App protocol; draws on the stage output', 'Render thread, above normal'],
    ['a_cap', 'Camera', N, 'Photo, video and raw from a camera, HDMI in or USB, with a gallery that converts and checks takes. Built on what the Orange Pi controller already proved (see the Camera section).', 'arstro::video', 'Commands to synos-video', 'Normal (the work is in synos-video)'],
    ['a_pb', 'Patchbay', N, 'The device manager: every audio, video and MIDI source and destination, and what is connected to what.', 'synos-audio, synos-video, synos-control', 'Commands and events', 'Normal'],
    ['a_mon', 'Monitor', N, 'Shows block time, frame time, cores, heat and drop-outs. It is how the real-time targets get measured.', 'synos-guard', 'Events', 'Normal'],
    ['a_set', 'Settings', H, 'An ordinary app with the system permission. Exists today with display, sound and network pages; grows the media pages.', 'Settings store', 'Commands and events', 'Normal'],
    ['a_fil', 'Files', N, 'Projects, recordings, packages. Also the file picker every app opens.', 'Touch kit', 'App protocol', 'Normal'],
    ['a_term', 'Terminal', N, 'A shell on the device.', 'Touch kit, keyboard', 'A pty', 'Normal']]],
  ['System UI', 'the shell\'s own surfaces', '#4F7EF7', [
    ['u_home', 'Home', H, 'The launcher. Exists today as clock, date and apps. This design adds three live cards (audio, video, clock), which amends R-HOME-1.', 'synos-shell scene', 'Reads the service model', 'Compositor thread'],
    ['u_bar', 'Status bar', H, 'Exists. Gains the engine readout, drop-out count, recording and Live indicators.', 'synos-shell scene', 'Reads events', 'Compositor thread'],
    ['u_shade', 'Quick panel', H, 'Exists (the shade). Gains Live mode and the output device.', 'synos-shell scene', 'Sends commands', 'Compositor thread'],
    ['u_rec', 'Recents', H, 'Exists. Cards say whether an app still makes sound while paused.', 'synos-shell scene', 'Reads the task list', 'Compositor thread'],
    ['u_kbd', 'Keyboard', N, 'On-screen keyboard and text input. Needs its requirements written first (shell task T2.2).', 'Touch kit', 'Text events in the app protocol', 'Compositor thread'],
    ['u_lock', 'Lock screen', N, 'Clock and a swipe. A PIN is optional. Needs its requirements first (T2.7).', 'synos-shell scene', 'Commands', 'Compositor thread'],
    ['u_dlg', 'Dialogs and toasts', N, 'System dialogs (power, permission) and one toast, shared with every app through the kit.', 'Touch kit', 'Commands', 'Compositor thread'],
    ['u_agent', 'Agent panel', N, 'The user\'s own agent on the device, as in cosmo, interstellar and solaris: one shared panel. Its hands are synos-mcp, so it changes what the user is looking at.', 'The family\'s Agent panel module', 'synos-cc mcp --attach', 'Normal'],
    ['u_stage', 'Stage output', N, 'A second screen that one app owns completely. No status bar, no notification, no gesture on it.', 'DRM / KMS second output', 'A second surface in the app protocol', 'Compositor thread']]],
  ['App runtime', 'linked into every app', '#4F7EF7', [
    ['r_proto', 'App protocol', H, 'How an app reaches the screen: a local socket plus a shared picture buffer. Exists. Next: hand over GPU buffers instead of copying.', 'Unix socket, shared memory, later dma-buf', 'This is the IPC', 'App UI thread'],
    ['r_art', 'Artboard', H, 'The drawing and widget library every arstro app uses. Needs a GPU (GLES) target for small boards (T3.1).', 'Cairo today, GLES next', 'In process', 'App UI thread'],
    ['r_kit', 'Touch kit', H, 'Tokens, fonts, icons and the touch controls shown in the Components section.', 'Artboard', 'In process', 'App UI thread'],
    ['r_audio', 'arstro::audio', N, 'What an app uses to make sound: "give me N inputs and M outputs and call me every block". It hides PipeWire.', 'PipeWire filter node', 'Shared memory; woken by the graph', 'FIFO 80 on the audio cores'],
    ['r_video', 'arstro::video', N, 'What an app uses for pictures: a camera frame as a GPU texture, a decoder, an encoder, a recording.', 'synos-video, dma-buf', 'Commands plus buffer handles', 'Above normal'],
    ['r_clock', 'arstro::clock', N, 'Reads the shared musical clock: tempo, bar, beat, playing or stopped. One read, no call into another process.', 'A shared memory page', 'Lock-free read', 'Safe in the audio thread'],
    ['r_dsp', 'DSP library', H, 'Every sound building block of the family. Exists (core/DigitalSignalProcessing).', 'Plain C++', 'In process', 'Runs in the audio thread'],
    ['r_img', 'ImageProcessing', H, 'Colour and image maths for cosmo and interstellar, and the Camera\'s LUT and basic correction: one set of maths, so a look means the same in all three. Exists.', 'Plain C++, later GPU', 'In process', 'Worker threads']]],
  ['synos services', 'one process each · each has commands, events and a model', '#4F7EF7', [
    ['s_shell', 'synos-shell', H, 'The service that owns tasks, gestures and settings, and the compositor that owns the screen. Exists as arstro-shell.', 'SDL3, GLES', 'Control socket, app protocol', 'FIFO 20'],
    ['s_audio', 'synos-audio', N, 'The audio policy: which device is main, sample rate and buffer, who is connected to whom, what happens when a device is unplugged. It sets routes; samples never pass through it.', 'PipeWire session API, udev', 'Commands and events', 'Normal (not on the sound path)'],
    ['s_video', 'synos-video', N, 'Owns cameras, HDMI in, the encoder and the decoder. One capture feeds preview, recording and raw at once. A recording runs here in a helper process, so it survives the app that started it, and a crash keeps the file.', 'V4L2, GStreamer, FFmpeg, dma-buf', 'Commands, events, buffer handles', 'Above normal, fast cores'],
    ['s_clock', 'synos-clock', N, 'One tempo and transport for the whole machine. Follows MIDI clock or Link, or leads them.', 'A monotonic timer, shared memory', 'Shared page out; commands in', 'FIFO 75'],
    ['s_ctl', 'synos-control', N, 'MIDI and OSC in and out, and controller mapping. One place that knows which knob moves what.', 'ALSA sequencer, UDP', 'Events into the audio graph (MIDI ports)', 'FIFO 70'],
    ['s_rt', 'synos-guard', N, 'Gives every thread its priority and cores, sets the processor speed, watches heat and drop-outs, and runs Live mode (freeze the background).', 'cgroups, cpusets, sched_setattr, thermal', 'Commands and events', 'Normal'],
    ['s_pm', 'synos-pm', H, 'Packages: pack, install, update, remove. Exists as arstro-pm. Signing is still open.', 'tar + gzip, one rename', 'Shell tool', 'Idle class'],
    ['s_set', 'Settings store', H, 'Typed settings with ranges, saved safely. Exists inside the shell service.', 'A file, written whole', 'Commands and events', 'Normal'],
    ['s_cc', 'synos-cc', H, 'Everything above from a shell or over SSH: run a command, watch events, print the model.', 'The same text grammar as the UI', 'Control socket', 'Normal'],
    ['s_mcp', 'synos-mcp', N, 'The built-in MCP server: one door for an agent to the whole device. It holds no behaviour of its own; every tool call becomes the same command line the screen sends. It returns pictures (the screen, a camera frame) and measurements (sound level, frame time) so an agent can check its own work.', 'core/Mcp, the services\' grammars', 'stdio (synos-cc mcp) and HTTP on the network after pairing', 'Normal · read only or blocked in Live mode']]],
  ['Linux base', 'standard pieces, used as they are', '#8A8A8A', [
    ['x_sysd', 'systemd', L, 'Starts each service, restarts one that falls, and holds the cgroups the guard uses.', '', 'Units', ''],
    ['x_udev', 'udev', L, 'Says when a sound card, camera, controller or drive arrives or leaves.', '', 'Events', ''],
    ['x_pw', 'PipeWire', L, 'The audio graph. Mixes every app and device with a fixed block size; JACK, ALSA and Pulse programs can join it.', 'ALSA', 'Shared memory between real-time threads', 'FIFO 80'],
    ['x_ff', 'GStreamer · FFmpeg', L, 'GStreamer with the Rockchip elements runs capture and the hardware coder (proven in the Orange Pi controller). FFmpeg writes the lossless copy: MagicYUV by default, or FFV1 on the processor or the GPU.', 'V4L2, Rockchip MPP, Vulkan', 'In a helper process of synos-video', ''],
    ['x_mesa', 'Mesa', L, 'The GPU driver for GLES and Vulkan (Panthor for the RK3588).', 'DRM', 'In process', ''],
    ['x_sdl', 'SDL3', L, 'The only thing that knows the screen, GPU and touch input of the platform. It runs directly on KMS, with no display server.', 'KMS, evdev', 'In process (synos-shell)', ''],
    ['x_net', 'NetworkManager · BlueZ', L, 'Wi-Fi, Ethernet and Bluetooth.', '', 'D-Bus', ''],
    ['x_ssh', 'OpenSSH', L, 'Remote shell and file copy.', '', '', '']]],
  ['Linux kernel', 'mainline with PREEMPT_RT', '#6E6E6E', [
    ['k_rt', 'Real-time scheduler', L, 'PREEMPT_RT with FIFO priorities. A waiting audio thread runs within tens of microseconds.', '', '', ''],
    ['k_alsa', 'ALSA', L, 'Sound card drivers.', '', '', ''], ['k_v4l', 'V4L2', L, 'Cameras, HDMI in, and the hardware coder.', '', '', ''],
    ['k_drm', 'DRM / KMS', L, 'Screens and page flips.', '', '', ''], ['k_ev', 'evdev', L, 'Touch, keys and controllers as events.', '', '', ''],
    ['k_usb', 'USB audio · MIDI · UVC', L, 'Class drivers: most interfaces, controllers and cameras work with no vendor driver.', '', '', ''],
    ['k_dma', 'dma-buf', L, 'One picture buffer shared by camera, GPU, coder and screen with no copy.', '', '', ''],
    ['k_cg', 'cgroups · cpusets', L, 'Fence the audio cores and freeze the background.', '', '', '']]],
  ['Hardware', 'Orange Pi class board', '#4A4A4A', [
    ['h_soc', 'Processor (4 fast + 4 small cores)', 'hw', 'RK3588 on an Orange Pi 5. Two fast cores are kept for audio.', '', '', ''], ['h_gpu', 'GPU', 'hw', 'Mali-G610. Composites the screen and draws apps.', '', '', ''],
    ['h_vpu', 'Video chip', 'hw', 'Hardware encode (H.264, H.265) and decode (plus VP9, AV1).', '', '', ''], ['h_panel', 'Touch panel', 'hw', '5 to 10 inch, DSI or HDMI, multi-touch.', '', '', ''],
    ['h_hdmi', 'HDMI out · HDMI in', 'hw', 'A second screen for the stage, and a picture input.', '', '', ''], ['h_cam', 'Camera', 'hw', 'CSI or USB.', '', '', ''],
    ['h_aud', 'Audio interface · codec', 'hw', 'A USB class interface, or the board\'s own I2S codec.', '', '', ''], ['h_midi', 'MIDI controller', 'hw', 'USB or Bluetooth.', '', '', ''], ['h_disk', 'NVMe · SD', 'hw', 'Fast storage for recording.', '', '', '']]]
];
const PATHS = {
  audio: ['Sound path', AUD, 'h_aud k_usb k_alsa k_rt x_pw r_audio r_dsp a_sol a_pul', 'Sound in, through an app, sound out. The graph wakes each app\'s audio thread through shared memory. synos-audio chose the route and is not on it.'],
  video: ['Picture path', VID, 'h_cam h_hdmi k_v4l k_dma s_video x_ff h_vpu s_shell x_mesa h_gpu k_drm h_panel', 'Camera to screen and to a file. One buffer is handed from the camera to the GPU and to the video chip. Nobody copies a frame.'],
  agent: ['Agent path', CTL, 's_mcp s_cc s_shell s_audio s_video s_clock s_ctl s_rt s_set u_agent a_set a_pb a_cap a_mon', 'An agent enters through synos-mcp and reaches the same services the screen reaches, with the same commands. It never touches a sample, a frame or the hardware.'],
  touch: ['Touch path', '#4F7EF7', 'h_panel k_ev x_sdl s_shell r_proto r_kit r_art a_sol a_cos x_mesa h_gpu k_drm', 'Finger to pixel. The shell decides whether a touch is a system gesture, hands it to the app, and composites the picture the app draws.']
};
const STN = { have: 'In the repository today', new: 'New', linux: 'Standard Linux', hw: 'Hardware' };
let curPath = null;
$('#lrows').innerHTML = LAYERS.map(l => `<div class="lrow" style="--c:${l[2]}"><div class="ln"><b>${l[0]}</b><span>${l[1]}</span></div><div class="boxes">${l[3].map(b => `<button class="box${b[2] === N ? ' new' : ''}" data-id="${b[0]}">${b[1]}</button>`).join('')}</div></div>`).join('');
$('#paths').innerHTML = Object.entries(PATHS).map(([k, p]) => `<button class="pbtn" data-path="${k}" style="--c:${p[1]}"><span class="dot" style="--c:${p[1]}"></span>${p[0]}</button>`).join('') + `<span class="note" id="pnote" style="align-self:center;margin-left:8px;transition:opacity .15s ease-in-out"></span>`;
function setPath(k) { curPath = curPath === k ? null : k; const p = PATHS[curPath], lay = $('#lay'), ids = p ? p[2].split(' ') : []; lay.classList.toggle('path', !!p); lay.style.setProperty('--pc', p ? p[1] : ''); $$('.box').forEach(b => b.classList.toggle('hit', ids.includes(b.dataset.id))); $$('.pbtn').forEach(b => b.classList.toggle('on', b.dataset.path === curPath)); const n = $('#pnote'); n.style.opacity = 0; setTimeout(() => { n.textContent = p ? p[3] : ''; n.style.opacity = 1; }, 150); }
function selBox(id, first) {
  let b, l; LAYERS.forEach(x => x[3].forEach(y => { if (y[0] === id) { b = y; l = x; } })); $$('.box').forEach(x => x.classList.toggle('sel', x.dataset.id === id)); const d = $('#ldet');
  const put = () => { $('.in', d).innerHTML = `<span class="tag">${l[0]} · ${STN[b[2]]}</span><h3>${b[1]}</h3><p style="font-size:14.5px">${b[3]}</p><dl>${b[4] ? `<dt>Built on</dt><dd>${b[4]}</dd>` : ''}${b[5] ? `<dt>Reached by</dt><dd>${b[5]}</dd>` : ''}${b[6] ? `<dt>Runs as</dt><dd>${b[6]}</dd>` : ''}</dl>`; d.classList.remove('sw'); };
  if (first) put(); else { d.classList.add('sw'); setTimeout(put, 150); }
}

/* ───────── tables ───────── */
const BUD = [
  ['Touch a pad → hear it', 'about 14 ms · target 20 ms or less', AUD, [['Panel scan', 8], ['Shell → app', 1], ['Next audio block', 1.3], ['Output buffer', 2.7], ['USB + converter', 1.5]]],
  ['Sound in → effects → sound out', 'about 5.6 ms · target 10 ms or less', AUD, [['Converter + USB in', .8], ['Input block', 1.3], ['Output buffer, 2 blocks', 2.7], ['USB + converter out', .8]]],
  ['Touch → pixel, inside an app', 'about 2 frames · target 35 ms or less', '#4F7EF7', [['Panel scan', 8], ['Shell', 1], ['App draws', 6], ['Composite, wait for refresh', 12], ['Panel', 6]]],
  ['Camera → screen', 'about 3 frames · target 50 ms or less', VID, [['Sensor or HDMI receiver', 17], ['Hand over', 1], ['Composite, wait for refresh', 17], ['Panel', 6]]],
  ['Camera → file, 1080p60 in the video chip', '13 ms of a 16.7 ms frame · target: no dropped frame', VID, [['Capture', 2], ['Encode', 7], ['Pack', 1], ['Write', 3]]]
];
$('#buds').innerHTML = BUD.map(b => `<div class="bud"><div class="bh"><b>${b[0]}</b><span>${b[1]}</span></div><div class="bar" style="--c:${b[2]}">${b[3].map((s, i) => `<div style="flex:${s[1]} 1 0;--a:${78 - i * 12}" title="${s[0]}: ${s[1]} ms"><b>${s[1]} ms</b><span>${s[0]}</span></div>`).join('')}</div></div>`).join('');
$('#thr').innerHTML = [['Sound card interrupt (USB, I2S)', 'FIFO 90', 'the 2 audio cores'], ['Audio graph and every app\'s audio thread', 'FIFO 80', 'the 2 audio cores'], ['synos-clock', 'FIFO 75', 'an audio core'], ['MIDI and control input', 'FIFO 70', 'fast cores'], ['Shell: touch input and compositor', 'FIFO 20', 'fast cores'], ['Video capture and encode', 'normal, raised', 'fast cores'], ['App screens', 'normal', 'fast, then small'], ['Background: packages, files, network', 'idle', 'small cores · frozen in Live mode']].map(r => `<tr><td>${r[0]}</td><td class="num">${r[1]}</td><td>${r[2]}</td></tr>`).join('');
$('#rules').innerHTML = ['<b>The audio thread never waits.</b> No lock, no memory allocation, no file, no socket. Values reach it through lock-free queues.', '<b>A manager is never on the path.</b> synos-audio connects two ends and steps away; samples move through shared memory.', '<b>A picture is never copied.</b> The same buffer goes from camera to GPU to the video chip.', '<b>Real-time memory stays in RAM.</b> Locked, never swapped.', '<b>An idle screen costs nothing.</b> A surface is redrawn only when it changes; a hidden app draws nothing.', '<b>Every stage is measured.</b> Block time, frame time and each drop-out are events anyone can read.', '<b>Live mode removes surprises.</b> Background work is frozen; nothing installs, scans or pops up.'].map(x => `<li>${x}</li>`).join('');
$('#dec').innerHTML = [
  ['1 · The audio graph', '<b>PipeWire</b>, with synos-audio as its manager. It is the Linux standard, handles USB hot-plug and Bluetooth, and other Linux audio programs can connect.', 'Our own engine directly on ALSA. A little less delay and less to depend on, but only our apps can make sound and we write device handling ourselves.'],
  ['2 · Video', '<b>Start from what already works on the board</b>: GStreamer with the Rockchip elements for capture and hardware coding, FFmpeg for the lossless copy, as in the Orange Pi controller. (Changed from my first answer after reading that project.)', 'FFmpeg libraries only. Smaller, but the capture and coder work would be done again.'],
  ['3 · Which apps run', '<b>Only synos apps</b>, as the shell requires today (R-SCOPE-2). This is what keeps it small and fast.', 'Also run ordinary Linux apps by making the shell a Wayland compositor. Much more work and weight; it can be added later as one guest window.'],
  ['4 · The base system', '<b>Start on Armbian (Debian)</b> for the Orange Pi: working drivers now. Move to our own small image when the stack is stable.', 'Build our own image now (Buildroot or Yocto). Smaller and faster to boot, but weeks before anything runs.'],
  ['5 · The first board', '<b>Orange Pi 5 (RK3588)</b>: hardware encode and decode, HDMI in on the Plus model, 8 cores to split.', 'A Raspberry Pi 5: better mainline support, but no hardware encoder.'],
  ['6 · Home', '<b>Add the three live cards</b> (audio, video, clock). This amends R-HOME-1 ("a clock, the date and the apps. Nothing else").', 'Keep Home as it is and put the cards in the quick panel only.'],
  ['7 · Names', '<b>Rename to synos</b>: synos-shell, synos-pm, synos-cc, package <code>.synos</code>. The code moves out of <code>apps/launcher/shell</code> to its own folder.', 'Keep the arstro- names inside and use "synos" only as the product name.'],
  ['8 · Colour', '<b>One accent (blue by default, the user may change it)</b> plus three signal colours used only where signals are shown: amber for sound, teal for picture, violet for control.', 'One accent only, everywhere.'],
  ['10 · Agent', '<b>One MCP server for the whole device</b> (synos-mcp), on by default on the device, off over the network until a computer is paired, read only in Live mode.', 'Only each app\'s own MCP server, as today. An agent could then not open an app, route a device or see the screen.'],
  ['11 · Camera', '<b>Camera replaces the "Capture" app</b> of the first version and adopts the controller\'s <code>.arh</code> raw file, its checked lossless copy (MagicYUV by default, as you set it there) and its on-set monitoring.', 'Keep a separate recorder for HDMI in and a simple camera for photos.'],
  ['9 · Logo', '<b>None yet.</b> This page uses the name only. The brand rule asks for logo options on the brand page for you to choose by eye.', '—']
].map(r => `<tr><td>${r[0]}</td><td>${r[1]}</td><td>${r[2]}</td></tr>`).join('');

/* ───────── component catalogue ───────── */
S.visf = 'beat'; S.viss = .7;
const cc = (t, demo, spec, wide) => `<div class="cc"${wide ? ' style="grid-column:1/-1"' : ''}><h3>${t}</h3><div class="demo">${demo}</div><div class="spec">${spec}</div></div>`;
$('#cat').innerHTML = [
  cc('Buttons', `<button class="btn pri">Save</button><button class="btn">Cancel</button><button class="btn out">More</button><button class="btn dan out">Delete</button><button class="btn" disabled>Off</button>`, '48 dp high, radius 12. A press shrinks it evenly to 97 % in 100 ms. One filled button per screen.'),
  cc('Switch', `${tg('d_t1', 'Example switch')}${tg('d_t2', 'Example switch')}`, '52 × 32 dp inside a 48 dp target. The thumb travels in 220 ms; the colour follows.'),
  cc('Segmented control', seg('d_seg', [['a', 'Off'], ['b', 'Auto'], ['c', 'On']]), 'Picks one mode. The highlight travels; it never jumps. Options are equal in width.'),
  cc('Slider', sld('d_s'), 'Moves by how far the finger travels, not by where it landed. It follows the finger with no easing.'),
  cc('List rows', `<div class="group" style="width:100%;margin:0">${row('Wi-Fi', 'studio-5G', tg('d_t1', 'Wi-Fi'), 'wifi')}${row('Device name', '', val('synos-stage'))}</div>`, 'Rows are 64 dp. Groups have radius 20. A row has one control, on the right.'),
  cc('Chips and text field', `<span class="chip on">48 kHz</span><span class="chip">Stereo</span><span class="field" style="max-width:190px">take-015<i class="car" style="opacity:1"></i></span>`, 'Chips show a state. A text field opens the on-screen keyboard (try Settings › Network › Device name).'),
  cc('Fader and meter', `<div class="fader" data-k="d_f" style="--v:.7"><i class="th"></i></div><span class="mtr" data-m="sol" style="height:150px;width:8px"><i></i></span><span class="mtr" data-m="pul" style="height:150px;width:8px"><i></i></span>`, 'The fader cap is 36 × 22 dp in a 48 dp lane. A meter is green, then amber from −12 dB, then red from −3 dB.'),
  cc('Knob', `<div class="kwrap"><div class="knob" data-k="d_k1" style="--v:.4"></div>Cutoff</div><div class="kwrap"><div class="knob" data-k="d_k2" style="--v:.75"></div>Drive</div>`, '64 dp. Drag up and down; the whole knob turns, nothing is stretched. Two fingers for fine steps.'),
  cc('Pads', `<div class="pads" style="width:100%">${[AUD, AUD, CTL, VID].map((c, i) => `<button class="pad" style="--c:${c}">${['Kick', 'Snare', 'Scene', 'Clip'][i]}</button>`).join('')}</div>`, 'At least 56 dp. A pad lights in the frame the finger lands and fades over 350 ms.'),
  cc('XY pad', `<div class="xy" style="--x:.35;--y:.6"><i></i></div>`, 'Two values under one finger. The dot follows by travel, so a first touch never makes a jump in sound.'),
  cc('Transport', `<div class="tp"><button class="ibtn" data-k="d_play" aria-label="Play">${ic('play')}</button><button class="ibtn" aria-label="Stop" data-toast="Stopped.">${ic('stop')}</button><button class="ibtn r" data-k="d_rec" aria-label="Record">${ic('rec')}</button><span class="num" style="margin-left:8px;font-size:20px" data-b="bpm"></span><span class="note">BPM</span></div>`, 'Play, stop, record: 48 dp each. Tempo is the system clock; numbers are always in the mono face.'),
  cc('Progress', `<div class="prog" data-k="d_pr" style="--v:.35"><i></i></div><button class="btn out" id="prstep">Step</button>`, 'The fill eases to each new value in 220 ms, even when the real progress arrives in uneven steps.'),
  cc('Colour, type, shape', `<div class="tokens">${[['Background', '#141414'], ['Card', '#1C1C1C'], ['Text', '#DBDBDB'], ['Accent', '#4F7EF7'], ['Sound', AUD], ['Picture', VID], ['Control', CTL], ['OK', '#3FB950'], ['Warning', '#E3B341'], ['Record, danger', '#E5534B']].map(t => `<span class="tk"><i style="--c:${t[1]}"></i>${t[0]} <span class="num">${t[1]}</span></span>`).join('')}</div>
    <div style="display:flex;flex-wrap:wrap;gap:20px 36px;align-items:baseline;width:100%;margin-top:8px"><span style="font-size:28px;font-weight:600">Headline 28</span><span style="font-size:20px;font-weight:600">Title 20</span><span style="font-size:15px">Body 15</span><span style="font-size:13px;color:var(--fg2)">Label 13</span><span style="font-size:11px;font-weight:600;letter-spacing:.13em;text-transform:uppercase;color:var(--mut)">Section 11</span><span class="num" style="font-size:15px">48.0 kHz 5.6 ms</span></div>`,
    'Roboto for words, JetBrains Mono for every number that changes, DM Sans for the name. Spacing on an 8 dp grid: 8, 16, 24. Radii: 12 chip and button, 20 tile and group, 28 sheet and dialog. Fonts are compiled into every program.', 1)
].join('');
$('#prstep').addEventListener('click', () => { S.d_pr = S.d_pr >= 1 ? 0 : clamp(S.d_pr + [.07, .3, .12, .22][Math.floor(Math.random() * 4)]); sync(); });

fit(); selBox('s_audio', true); sync(); requestAnimationFrame(tick);

/* ?do=open:settings,page:video,size:800x480,shade,live,lock,recents,path:audio  — open the page in a given state (for review links and checks) */
(new URLSearchParams(location.search).get('do') || '').split(',').filter(Boolean).forEach((s, i) => setTimeout(() => {
  const [c, a] = s.split(':');
  if (c === 'open') openApp(a); else if (c === 'page') showPage(a); else if (c === 'tab') setTab(a); else if (c === 'ctab') camTab(a); else if (c === 'run') run(a.replace(/_/g, ' ')); else if (c === 'size') setSize(...a.split('x').map(Number));
  else if (c === 'path') setPath(a); else if (c === 'set') { const [k, v] = a.split('='); S[k] = v === 'true' ? true : v === 'false' ? false : isNaN(v) ? v : (typeof S[k] === 'string' ? v : +v); onSet(k); }
  else if (ACT[c]) ACT[c]($('[data-act="' + c + '"]'));
  sync(); if (i === 0) $('#shell').scrollIntoView();
}, 60 + i * 700));
