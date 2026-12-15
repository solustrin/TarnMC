/* ==========================================================================
   Tarn Frontend — Native C++20 WebView Bridge
   ========================================================================== */

const __tarnListeners = {};
window.__tarnDispatchEvent = function (name, payload) {
  const list = __tarnListeners[name] || [];
  for (const fn of list) {
    try { fn({ payload }); } catch (err) { console.error(err); }
  }
};

async function invoke(cmd, args = {}) {
  return window.tarn_invoke(cmd, args || {});
}

async function listen(name, cb) {
  if (!__tarnListeners[name]) __tarnListeners[name] = [];
  __tarnListeners[name].push(cb);
}

const BUILTIN_FONTS = [
  'Inter',
  'Outfit',
  'DM Sans',
  'Instrument Sans',
  'Plus Jakarta Sans',
  'Space Grotesk',
  'JetBrains Mono',
  'System UI',
];

const THEME_ACCENTS = {
  graphite: '#3fb950',
  oled: '#e5a93c',
  catppuccin: '#cba6f7',
  rosepine: '#ebbcba',
  nord: '#88c0d0',
  paper: '#16a34a',
};

const EMBLEM_SVGS = {
  // 1. Minecraft Grass Block (isometric full-color)
  block: `<svg viewBox="0 0 32 32" xmlns="http://www.w3.org/2000/svg"><polygon points="16,3 29,9.5 16,16 3,9.5" fill="#6cc349"/><polygon points="16,3 29,9.5 22.5,12.75 9.5,6.25" fill="#7dd657" opacity=".7"/><polygon points="3,9.5 16,16 16,29 3,22.5" fill="#8b5a2b"/><polygon points="29,9.5 16,16 16,29 29,22.5" fill="#6b4220"/><polygon points="3,9.5 16,16 16,20 12.5,18.2 12.5,19.8 8.5,17.8 8.5,16.2 3,13.5" fill="#52a435"/><polygon points="29,9.5 16,16 16,20 20,18 20,19.5 24.5,17.2 24.5,15.5 29,13.2" fill="#3f8728"/><rect x="6" y="18.5" width="3" height="2.4" fill="#6e4421" opacity=".6"/><rect x="19" y="21" width="3.2" height="2.4" fill="#543217" opacity=".6"/><rect x="10.5" y="22.5" width="2.8" height="2.2" fill="#a26d3a" opacity=".5"/></svg>`,
  // 2. Diamond Sword (pixel-art style)
  sword: `<svg viewBox="0 0 32 32" xmlns="http://www.w3.org/2000/svg"><polygon points="27,5 21,5 12,14 14,16 16,18 18,20 27,11" fill="#38e8df"/><polygon points="27,5 23,5 14,14 16,16 27,7" fill="#9afcf6"/><polygon points="27,5 27,11 18,20 16,18" fill="#1cb4be"/><polygon points="9,12 11,10 22,21 20,23" fill="#1e4e5f"/><polygon points="10,13 12,11 21,20 19,22" fill="#2c7b8c"/><polygon points="13,19 8,24 6,22 11,17" fill="#7c4d25"/><polygon points="5,23 9,27 7,29 3,25" fill="#38e8df"/><rect x="4.5" y="24.5" width="2.5" height="2.5" fill="#9afcf6"/></svg>`,
  // 3. Creeper Face
  creeper: `<svg viewBox="0 0 32 32" xmlns="http://www.w3.org/2000/svg"><rect x="3" y="3" width="26" height="26" rx="4" fill="#4eb33d"/><rect x="3" y="3" width="13" height="13" rx="3" fill="#62cc4f" opacity=".55"/><rect x="16" y="16" width="13" height="13" rx="3" fill="#378a29" opacity=".55"/><rect x="16" y="5" width="5" height="5" fill="#7ae064" opacity=".45"/><rect x="5" y="20" width="5" height="5" fill="#3a922c" opacity=".5"/><rect x="7" y="8" width="6" height="6" rx="1" fill="#111914"/><rect x="19" y="8" width="6" height="6" rx="1" fill="#111914"/><rect x="13" y="14" width="6" height="6" fill="#111914"/><rect x="10" y="17" width="12" height="6" fill="#111914"/><rect x="10" y="21" width="4" height="5" fill="#111914"/><rect x="18" y="21" width="4" height="5" fill="#111914"/></svg>`,
  // 4. TNT Block
  tnt: `<svg viewBox="0 0 32 32" xmlns="http://www.w3.org/2000/svg"><rect x="3" y="3" width="26" height="26" rx="4" fill="#d93829"/><rect x="7" y="3" width="4" height="26" fill="#c02b1e"/><rect x="14" y="3" width="4" height="26" fill="#e8493a"/><rect x="21" y="3" width="4" height="26" fill="#b8261a"/><rect x="3" y="11" width="26" height="10" fill="#f3f4f6"/><rect x="3" y="11" width="26" height="1.5" fill="#d1d5db"/><rect x="3" y="19.5" width="26" height="1.5" fill="#d1d5db"/><text x="16" y="18.6" text-anchor="middle" font-family="monospace" font-weight="900" font-size="8.2" fill="#111827">TNT</text></svg>`,
  // 5. Eye of Ender
  ender: `<svg viewBox="0 0 32 32" xmlns="http://www.w3.org/2000/svg"><circle cx="16" cy="16" r="13" fill="#0d4a46"/><circle cx="16" cy="16" r="10.5" fill="#168378"/><circle cx="16" cy="16" r="7.5" fill="#34d399"/><ellipse cx="16" cy="16" rx="2.7" ry="6.4" fill="#081f1d"/><circle cx="12" cy="11.5" r="2.2" fill="#a7f3d0" opacity=".85"/><circle cx="20.5" cy="20" r="1.4" fill="#6ee7b7" opacity=".7"/></svg>`,
  // 6. Enchanted Potion
  potion: `<svg viewBox="0 0 32 32" xmlns="http://www.w3.org/2000/svg"><rect x="12" y="3" width="8" height="3.5" rx="1" fill="#b4783c"/><rect x="11" y="6.5" width="10" height="2.8" rx="1.2" fill="#94a3b8"/><path d="M13 9.3h6v3.2l6.2 6.8a5.5 5.5 0 0 1-4.1 9.2H10.9a5.5 5.5 0 0 1-4.1-9.2L13 12.5z" fill="#334155" stroke="#cbd5e1" stroke-width="1.4"/><path d="M8.8 20.5h14.4l.8 1a4 4 0 0 1-3.1 6.5H11.1A4 4 0 0 1 8 21.5z" fill="#d946ef"/><ellipse cx="16" cy="20.5" rx="7.2" ry="1.6" fill="#f0abfc"/><circle cx="12.5" cy="24" r="1.4" fill="#fae8ff" opacity=".8"/><circle cx="18.5" cy="23.2" r="1" fill="#fae8ff" opacity=".7"/></svg>`,
  // 7. Blaze Flame
  flame: `<svg viewBox="0 0 32 32" xmlns="http://www.w3.org/2000/svg"><path d="M16.5 3C16.5 3 26 10.5 26 19a10 10 0 1 1-20 0c0-4.2 2.4-7.8 4.6-9.8 0 0-.3 3.2 2.2 4.3C12 9 14.5 5 16.5 3z" fill="#f97316"/><path d="M16.5 9.5C16.5 9.5 22.5 14.4 22.5 20a6.5 6.5 0 1 1-13 0c0-2.6 1.5-5 3-6.4 0 0 .2 2.2 1.8 2.8-.4-2.5.8-5.1 2.2-6.9z" fill="#facc15"/><ellipse cx="16" cy="22.5" rx="3.2" ry="4" fill="#fef08a"/></svg>`,
  // 8. Minecraft Emerald
  leaf: `<svg viewBox="0 0 32 32" xmlns="http://www.w3.org/2000/svg"><polygon points="16,3 25,9.5 25,22.5 16,29 7,22.5 7,9.5" fill="#16a34a"/><polygon points="16,3 25,9.5 20.5,13 11.5,13 7,9.5" fill="#4ade80"/><polygon points="11.5,13 20.5,13 20.5,19 11.5,19" fill="#22c55e"/><polygon points="7,9.5 11.5,13 11.5,19 7,22.5" fill="#86efac" opacity=".75"/><polygon points="25,9.5 20.5,13 20.5,19 25,22.5" fill="#15803d"/><polygon points="11.5,19 20.5,19 16,29" fill="#14532d" opacity=".65"/><polygon points="12.5,11 16,6 18.5,11" fill="#dcfce7" opacity=".75"/></svg>`,
  // 9. Golden Apple
  compass: `<svg viewBox="0 0 32 32" xmlns="http://www.w3.org/2000/svg"><path d="M16 9V5.5" stroke="#78350f" stroke-width="2.4" stroke-linecap="round"/><path d="M16.5 7c3-2.8 6.5-2.2 7-.5-.6 2.5-3.8 3.2-7 .5z" fill="#4ade80"/><path d="M16 10c-2-1.8-6-1.8-8.2.8-2.6 3-2.5 9 .5 13.5 1.8 2.7 4 4.2 5.8 4.2 1 0 1.4-.5 1.9-.5s.9.5 1.9.5c1.8 0 4-1.5 5.8-4.2 3-4.5 3.1-10.5.5-13.5-2.2-2.6-6.2-2.6-8.2-.8z" fill="#f59e0b"/><path d="M15.6 10.6c-1.8-1.4-5-1.3-6.8.8-2 2.4-2 7.2.4 10.8 1.2 1.8 2.6 3 3.9 3.2-1.8-2.8-2.2-7.8-.2-10.8 1.3-2 2.4-2.8 2.7-4z" fill="#fde047" opacity=".8"/><ellipse cx="12.3" cy="14.5" rx="1.8" ry="3.2" transform="rotate(-18 12.3 14.5)" fill="#fef9c3" opacity=".9"/></svg>`,
  // 10. Minecraft Chest (also used for servers)
  pack: `<svg viewBox="0 0 32 32" xmlns="http://www.w3.org/2000/svg"><rect x="3" y="6" width="26" height="21" rx="3" fill="#b46b2a" stroke="#5c3310" stroke-width="1.6"/><rect x="3.8" y="6.8" width="24.4" height="6.5" rx="2" fill="#cf823b"/><line x1="3.5" y1="13.5" x2="28.5" y2="13.5" stroke="#3f2209" stroke-width="2"/><rect x="3.8" y="14.5" width="24.4" height="11.5" rx="1.5" fill="#9a561e"/><rect x="13" y="11" width="6" height="6.5" rx="1.2" fill="#e5e7eb" stroke="#4b5563" stroke-width="1"/><rect x="14.5" y="13.2" width="3" height="2.4" rx=".5" fill="#fbbf24"/></svg>`,
};

const EMBLEM_LABELS = {
  block: 'Grass Block',
  sword: 'Diamond Sword',
  creeper: 'Creeper',
  tnt: 'TNT',
  ender: 'Eye of Ender',
  potion: 'Potion',
  flame: 'Blaze Flame',
  leaf: 'Emerald',
  compass: 'Golden Apple',
  pack: 'Chest',
};

const state = {
  data: {
    instances: [],
    shared_mods: [],
    servers: [],
    accounts: [],
    active_account_id: null,
    settings: {},
  },
  customFontAssets: [],
  customIconUris: {},
  accountSkinUris: {},
  backgroundDataUri: null,
  sidebarMediaDataUri: null,
  runningIds: new Set(),
  runningServerIds: new Set(),
  selectedInstanceId: null,
  selectedServerId: null,
  loaderFilter: 'all',
  searchQuery: '',
  sharedModQuery: '',
  sharedModLoaderFilter: 'all',
  // Modrinth pagination
  mrType: 'mod',
  mrSort: 'relevance',
  mrHits: [],
  mrTotal: 0,
  mrOffset: 0,
  mrLoading: false,
  mrInitialized: false,
  // Server & Public Address Tunnel state
  tunnel: { running: false, local_port: 25565, provider: 'playit', public_address: null, claim_url: null },
  lanIp: '127.0.0.1',
  serverLogs: {},
  serverOnlinePlayers: {},
  serverKnownPlayers: {},
  srvCmdHistory: [],
  srvCmdHistoryIdx: -1,
  srvAcItems: [],
  srvAcIndex: 0,
  srvModTab: 'installed',
  srvMrHits: [],
  srvMrTotal: 0,
  srvMrOffset: 0,
  srvMrLoadedForKey: null,
  srvMrLoading: false,
  // Modals & Console
  editingInstanceId: null,
  skinModal: { accountId: null, model: 'classic', pendingToken: null, previewUri: null },
  msaPollTimer: null,
  logs: [],
  launchStatusText: null,
  libraryAppliedSet: new Set(),
};

function renderEmblemHtml(iconKey) {
  if (iconKey && String(iconKey).startsWith('custom:') && state.customIconUris[iconKey]) {
    return `<img class="custom-emblem-img" src="${state.customIconUris[iconKey]}" alt="" />`;
  }
  return EMBLEM_SVGS[iconKey] || EMBLEM_SVGS.block;
}

function renderIconPicker(containerId, activeKey, onPick) {
  const picker = document.getElementById(containerId);
  if (!picker) return;
  let html = Object.entries(EMBLEM_SVGS)
    .map(
      ([k, svg]) =>
        `<button type="button" class="icon-choice ${k === activeKey ? 'active' : ''}" data-icon="${k}" title="${EMBLEM_LABELS[k] || k}">${svg}</button>`
    )
    .join('');
  if (activeKey && String(activeKey).startsWith('custom:') && state.customIconUris[activeKey]) {
    html += `<button type="button" class="icon-choice active" data-icon="${escapeHtml(activeKey)}" title="Custom Image">${renderEmblemHtml(activeKey)}</button>`;
  }
  picker.innerHTML = html;
  picker.querySelectorAll('.icon-choice').forEach((b) => {
    b.addEventListener('click', () => {
      const picked = b.dataset.icon;
      onPick(picked);
      picker.querySelectorAll('.icon-choice').forEach((x) => x.classList.toggle('active', x === b));
    });
  });
}

function loaderLabel(l) {
  const low = String(l || '').toLowerCase();
  if (low === 'neoforge') return 'NeoForge';
  if (low === 'fabric') return 'Fabric';
  if (low === 'forge') return 'Forge';
  if (low === 'quilt') return 'Quilt';
  if (low === 'paper') return 'Paper';
  if (low === 'purpur') return 'Purpur';
  if (low === 'spigot' || low === 'bukkit') return 'Plugin';
  if (low === 'vanilla') return 'Vanilla';
  return l ? (l.charAt(0).toUpperCase() + l.slice(1)) : '';
}

function loaderBadgeHtml(l) {
  const low = String(l || '').toLowerCase();
  const cls = ['neoforge', 'fabric', 'forge', 'quilt', 'paper', 'purpur', 'vanilla'].includes(low)
    ? `loader-${low}`
    : (low === 'spigot' || low === 'bukkit' ? 'loader-paper' : '');
  return `<span class="tag ${cls}">${escapeHtml(loaderLabel(low))}</span>`;
}

function extractLoadersFromCategories(categories) {
  const known = ['neoforge', 'fabric', 'forge', 'quilt', 'paper', 'purpur'];
  const out = [];
  for (const c of categories || []) {
    const low = String(c).toLowerCase();
    if (known.includes(low) && !out.includes(low)) out.push(low);
  }
  return out;
}

function isLoaderMismatch(detectedLoaders, expectedLoader) {
  const exp = String(expectedLoader || '').toLowerCase();
  if (!detectedLoaders || !detectedLoaders.length || !exp || exp === 'vanilla') return false;
  const low = detectedLoaders.map((x) => String(x).toLowerCase());
  if (exp === 'paper' || exp === 'purpur') {
    return !low.some((x) => x === 'paper' || x === 'purpur' || x === 'spigot' || x === 'bukkit');
  }
  if (exp === 'quilt') return !low.some((x) => x === 'quilt' || x === 'fabric');
  return !low.includes(exp);
}

/* ---------- Utilities ---------- */
function toast(message, type = 'info') {
  const stack = document.getElementById('toast-stack');
  const el = document.createElement('div');
  el.className = `toast ${type}`;
  el.textContent = message;
  stack.appendChild(el);
  setTimeout(() => {
    el.style.opacity = '0';
    el.style.transform = 'translateY(6px)';
    el.style.transition = 'all 180ms ease';
    setTimeout(() => el.remove(), 190);
  }, 3800);
}

function formatPlaytime(secs) {
  if (!secs || secs < 60) return 'Never played';
  const mins = Math.floor(secs / 60);
  if (mins < 60) return `${mins}m`;
  return `${(mins / 60).toFixed(1)}h`;
}

function formatNumber(n) {
  if (n >= 1_000_000) return `${(n / 1_000_000).toFixed(1)}M`;
  if (n >= 1_000) return `${(n / 1_000).toFixed(1)}K`;
  return String(n);
}

function formatBytes(b) {
  if (b >= 1024 * 1024) return `${(b / (1024 * 1024)).toFixed(1)} MB`;
  return `${Math.max(1, Math.round(b / 1024))} KB`;
}

function escapeHtml(str) {
  return String(str)
    .replace(/&/g, '&amp;')
    .replace(/</g, '&lt;')
    .replace(/>/g, '&gt;')
    .replace(/"/g, '&quot;');
}

function debounce(fn, ms) {
  let t;
  return (...args) => {
    clearTimeout(t);
    t = setTimeout(() => fn(...args), ms);
  };
}

/* ---------- Appearance, 5 UI Styles, Fonts & FX Canvas ---------- */
function injectCustomFonts() {
  document.getElementById('custom-fonts-style').textContent = state.customFontAssets
    .map(
      (f) => `
      @font-face {
        font-family: '${f.entry.name.replace(/'/g, "\\'")}';
        src: url('${f.data_uri}') format('${f.entry.format}');
        font-weight: 100 900;
        font-display: swap;
      }`
    )
    .join('\n');
}

function applyAppearance() {
  const s = state.data.settings;
  const root = document.documentElement;
  const style = s.ui_style || 'native';
  root.setAttribute('data-style', style);
  root.setAttribute('data-theme', s.theme_preset || 'graphite');
  root.setAttribute('data-anim', s.animation_speed || 'normal');
  root.style.setProperty('--accent', s.accent_color || '#3fb950');
  root.style.setProperty('--font-scale', String(s.font_scale || 1.0));
  root.style.setProperty('--blur', `${s.surface_blur ?? 14}px`);
  root.style.setProperty('--radius', `${s.card_radius ?? 10}px`);

  const family = s.font_family === 'System UI'
    ? 'system-ui, -apple-system, BlinkMacSystemFont, sans-serif'
    : `'${s.font_family || 'Inter'}', 'Inter', system-ui, sans-serif`;
  root.style.setProperty('--font-ui', family);

  const bgLayer = document.getElementById('custom-bg-layer');
  if (state.backgroundDataUri) {
    bgLayer.style.backgroundImage = `url('${state.backgroundDataUri}')`;
    bgLayer.style.opacity = String(s.background_opacity ?? 0.22);
    bgLayer.style.filter = `blur(${s.background_blur ?? 6}px)`;
  } else {
    bgLayer.style.backgroundImage = 'none';
    bgLayer.style.opacity = '0';
  }

  const sbBox = document.getElementById('sidebar-media-box');
  if (state.sidebarMediaDataUri) {
    document.getElementById('sidebar-media-img').src = state.sidebarMediaDataUri;
    sbBox.classList.remove('hidden');
  } else {
    sbBox.classList.add('hidden');
  }

  // Ambience (if style is 'glass' and ambience wasn't explicitly set, show subtle aurora!)
  const amb = s.ambience || 'none';
  document.getElementById('dot-grid-layer').classList.toggle('hidden', amb !== 'dots');
  fxEngine.setMode(amb === 'snow' || amb === 'aurora' ? amb : 'none');

  syncControls();
}

function syncControls() {
  const s = state.data.settings;
  document.querySelectorAll('#ui-style-cards .style-card').forEach((b) => {
    b.classList.toggle('active', b.dataset.styleOpt === (s.ui_style || 'native'));
  });
  document.querySelectorAll('#theme-presets .theme-swatch').forEach((b) => {
    b.classList.toggle('active', b.dataset.preset === s.theme_preset);
  });
  document.querySelectorAll('#accent-dots .accent-dot').forEach((b) => {
    b.classList.toggle('active', b.dataset.color.toLowerCase() === (s.accent_color || '').toLowerCase());
  });
  document.getElementById('accent-color-input').value = s.accent_color || '#3fb950';

  const fontSel = document.getElementById('font-select');
  const allFonts = [...BUILTIN_FONTS, ...(s.custom_fonts || []).map((f) => f.name)];
  fontSel.innerHTML = allFonts
    .map((n) => `<option value="${escapeHtml(n)}">${escapeHtml(n)}</option>`)
    .join('');
  fontSel.value = s.font_family || 'Inter';

  const impList = document.getElementById('imported-fonts-list');
  impList.innerHTML = (s.custom_fonts || [])
    .map(
      (f) => `<span class="font-pill" style="font-family:'${escapeHtml(f.name)}', sans-serif">
        ${escapeHtml(f.name)}
        <button data-remove-font="${f.id}" title="Remove">&times;</button>
      </span>`
    )
    .join('');
  impList.querySelectorAll('[data-remove-font]').forEach((btn) => {
    btn.addEventListener('click', async () => {
      await invoke('remove_custom_font', { fontId: btn.dataset.removeFont });
      await bootstrap();
      toast('Font removed');
    });
  });

  document.getElementById('font-scale-range').value = s.font_scale ?? 1.0;
  document.getElementById('font-scale-val').textContent = `${Math.round((s.font_scale ?? 1.0) * 100)}%`;
  document.getElementById('card-radius-range').value = s.card_radius ?? 10;
  document.getElementById('radius-val').textContent = `${s.card_radius ?? 10}px`;
  document.getElementById('surface-blur-range').value = s.surface_blur ?? 14;
  document.getElementById('blur-val').textContent = `${s.surface_blur ?? 14}px`;
  document.getElementById('bg-opacity-range').value = s.background_opacity ?? 0.22;
  document.getElementById('bg-opacity-val').textContent = `${Math.round((s.background_opacity ?? 0.22) * 100)}%`;
  document.getElementById('bg-blur-range').value = s.background_blur ?? 6;
  document.getElementById('bg-blur-val').textContent = `${s.background_blur ?? 6}px`;

  setSegmented('#anim-speed-seg', s.animation_speed || 'normal');
  setSegmented('#ambience-seg', s.ambience || 'none');

  document.getElementById('toggle-auto-java').checked = s.auto_download_java !== false;
  document.getElementById('default-ram-range').value = s.default_memory_mb ?? 4096;
  document.getElementById('default-ram-val').textContent = `${s.default_memory_mb ?? 4096} MB`;
  document.getElementById('default-java-input').value = s.default_java_path || '';
  document.getElementById('default-jvm-args').value = s.default_jvm_args || '';
  document.getElementById('toggle-screenshots').checked = !!s.auto_copy_screenshots;
  document.getElementById('toggle-hide-authlib').checked = !!s.hide_authlib_server_name;
  document.getElementById('toggle-close-launch').checked = !!s.close_on_launch;
  document.getElementById('msa-client-id-input').value = s.msa_client_id || '';
  document.getElementById('acc-msa-cid').value = s.msa_client_id || '';
}

function setSegmented(sel, val) {
  document.querySelectorAll(`${sel} button`).forEach((b) => {
    b.classList.toggle('active', b.dataset.val === val);
  });
}

const persistSettings = debounce(async () => {
  try {
    await invoke('save_settings', { settings: state.data.settings });
  } catch (e) {
    toast(`Failed saving settings: ${e}`, 'error');
  }
}, 200);

/* ---------- Background FX Canvas (Snow / Aurora) ---------- */
const fxEngine = (() => {
  const canvas = document.getElementById('fx-canvas');
  const ctx = canvas.getContext('2d');
  let mode = 'none';
  let raf = null;
  let items = [];
  let w = 0;
  let h = 0;

  function resize() {
    w = canvas.width = window.innerWidth;
    h = canvas.height = window.innerHeight;
    seed();
  }

  function seed() {
    if (mode === 'snow') {
      items = Array.from({ length: 50 }, () => ({
        x: Math.random() * w,
        y: Math.random() * h,
        r: 1 + Math.random() * 2,
        vy: 0.35 + Math.random() * 0.85,
        phase: Math.random() * Math.PI * 2,
        alpha: 0.16 + Math.random() * 0.36,
      }));
    } else if (mode === 'aurora') {
      items = Array.from({ length: 5 }, (_, i) => ({
        x: Math.random() * w,
        y: Math.random() * h,
        r: 180 + Math.random() * 190,
        vx: (Math.random() - 0.5) * 0.4,
        vy: (Math.random() - 0.5) * 0.3,
        alt: i % 2 === 0,
      }));
    } else {
      items = [];
    }
  }

  function tick() {
    if (mode === 'none') return;
    ctx.clearRect(0, 0, w, h);
    const css = getComputedStyle(document.documentElement);
    const accent = css.getPropertyValue('--accent').trim() || '#3fb950';
    const accent2 = css.getPropertyValue('--accent-2').trim() || '#38bdf8';

    if (mode === 'snow') {
      const isLight = document.documentElement.getAttribute('data-theme') === 'paper';
      ctx.fillStyle = isLight ? '#64748b' : '#ffffff';
      for (const f of items) {
        f.phase += 0.012;
        f.y += f.vy;
        f.x += Math.sin(f.phase) * 0.3;
        if (f.y > h + 6) { f.y = -6; f.x = Math.random() * w; }
        ctx.globalAlpha = f.alpha;
        ctx.beginPath();
        ctx.arc(f.x, f.y, f.r, 0, Math.PI * 2);
        ctx.fill();
      }
      ctx.globalAlpha = 1;
    } else if (mode === 'aurora') {
      for (const orb of items) {
        orb.x += orb.vx;
        orb.y += orb.vy;
        if (orb.x < -orb.r) orb.x = w + orb.r;
        if (orb.x > w + orb.r) orb.x = -orb.r;
        if (orb.y < -orb.r) orb.y = h + orb.r;
        if (orb.y > h + orb.r) orb.y = -orb.r;
        const grad = ctx.createRadialGradient(orb.x, orb.y, 0, orb.x, orb.y, orb.r);
        grad.addColorStop(0, orb.alt ? `${accent}24` : `${accent2}1c`);
        grad.addColorStop(1, 'transparent');
        ctx.fillStyle = grad;
        ctx.beginPath();
        ctx.arc(orb.x, orb.y, orb.r, 0, Math.PI * 2);
        ctx.fill();
      }
    }
    raf = requestAnimationFrame(tick);
  }

  window.addEventListener('resize', () => { if (mode !== 'none') resize(); });

  return {
    setMode(newMode) {
      if (mode === newMode) return;
      mode = newMode;
      canvas.classList.toggle('hidden', mode === 'none');
      if (raf) cancelAnimationFrame(raf);
      if (mode !== 'none') {
        resize();
        raf = requestAnimationFrame(tick);
      }
    },
  };
})();

/* ---------- Navigation ---------- */
function switchView(viewName) {
  const items = Array.from(document.querySelectorAll('.nav-item'));
  const idx = items.findIndex((el) => el.dataset.view === viewName);
  if (idx < 0) return;

  items.forEach((el, i) => el.classList.toggle('active', i === idx));
  document.getElementById('nav-indicator').style.transform = `translateY(${idx * 38}px)`;

  document.querySelectorAll('.view').forEach((v) => {
    v.classList.toggle('active', v.id === `view-${viewName}`);
  });

  if (viewName === 'mods') {
    refreshSharedModsView();
  }
  if (viewName === 'discover' && !state.mrInitialized) {
    state.mrInitialized = true;
    searchModrinth(true);
  }
  if (viewName === 'servers') {
    renderServersView();
  }
  if (viewName === 'settings') {
    refreshJavaList();
  }
}

/* ---------- Reliable Native Clipboard ---------- */
async function copyTextToClipboard(text, successMsg = null) {
  if (text === undefined || text === null || String(text).length === 0) return false;
  const str = String(text);
  try {
    await invoke('copy_to_clipboard', { text: str });
    if (successMsg) toast(successMsg, 'success');
    return true;
  } catch (_) {
    // Fallback for non-native preview environments
    try {
      const ta = document.createElement('textarea');
      ta.value = str;
      ta.style.position = 'fixed';
      ta.style.opacity = '0';
      document.body.appendChild(ta);
      ta.select();
      const ok = document.execCommand('copy');
      document.body.removeChild(ta);
      if (ok) {
        if (successMsg) toast(successMsg, 'success');
        return true;
      }
    } catch (__) {}
    try {
      if (navigator.clipboard && navigator.clipboard.writeText) {
        await navigator.clipboard.writeText(str);
        if (successMsg) toast(successMsg, 'success');
        return true;
      }
    } catch (__) {}
    toast('Could not copy to clipboard', 'error');
    return false;
  }
}

/* ---------- Accounts & Skin Changer ---------- */
function getActiveAccount() {
  const list = state.data.accounts || [];
  return list.find((a) => a.id === state.data.active_account_id) || list[0] || null;
}

function drawSkinFaceOnCanvas(canvas, dataUri) {
  if (!canvas || !dataUri) return;
  const img = new Image();
  img.onload = () => {
    const ctx = canvas.getContext('2d');
    if (!ctx) return;
    const scale = Math.max(1, img.width / 64);
    ctx.clearRect(0, 0, canvas.width, canvas.height);
    ctx.imageSmoothingEnabled = false;
    // Base head front face: (8, 8, 8, 8)
    ctx.drawImage(img, 8 * scale, 8 * scale, 8 * scale, 8 * scale, 0, 0, canvas.width, canvas.height);
    // Hat overlay front face: (40, 8, 8, 8)
    ctx.drawImage(img, 40 * scale, 8 * scale, 8 * scale, 8 * scale, 0, 0, canvas.width, canvas.height);
  };
  img.src = dataUri;
}

function renderAccountChip() {
  const acc = getActiveAccount();
  const dot = document.getElementById('tb-acc-avatar');
  const name = document.getElementById('tb-acc-name');
  const kind = document.getElementById('tb-acc-type');
  dot.innerHTML = '';
  dot.classList.remove('has-skin');
  if (!acc) {
    dot.style.opacity = '0.35';
    name.textContent = 'Add Account';
    kind.textContent = '';
  } else {
    dot.style.opacity = '1';
    name.textContent = acc.username;
    const labels = { offline: 'Offline', elyby: 'Ely.by', authlib: 'Authlib', microsoft: 'MSA' };
    kind.textContent = labels[acc.kind] || acc.kind;
    const skinUri = state.accountSkinUris[acc.id];
    if (skinUri) {
      dot.classList.add('has-skin');
      const c = document.createElement('canvas');
      c.width = 18;
      c.height = 18;
      dot.appendChild(c);
      drawSkinFaceOnCanvas(c, skinUri);
    }
  }
}

function renderAccountsView() {
  const grid = document.getElementById('accounts-grid');
  const active = getActiveAccount();
  const topSkinBtn = document.getElementById('open-active-skin-btn');
  if (topSkinBtn) topSkinBtn.classList.toggle('hidden', !state.data.accounts.length);

  if (!state.data.accounts.length) {
    grid.innerHTML = `<div class="empty-state">
      <strong>No accounts added</strong>
      <p class="sub">Add an Offline name, Ely.by account, custom Authlib server, or Microsoft account.</p>
      <button class="btn btn-primary btn-sm" onclick="openModal('modal-add-account')">Add Account</button>
    </div>`;
    return;
  }

  grid.innerHTML = state.data.accounts
    .map((acc) => {
      const isActive = active && active.id === acc.id;
      const skinUri = state.accountSkinUris[acc.id];
      const hasCustomSkin = !!skinUri;
      const modelLabel = acc.skin_model === 'slim' ? 'Slim' : 'Classic';
      return `<div class="account-card ${isActive ? 'active-account' : ''}">
        <div class="acc-head">
          <div class="acc-avatar" data-acc-avatar="${acc.id}">${
            hasCustomSkin
              ? `<canvas width="38" height="38" data-face-canvas="${acc.id}"></canvas>`
              : escapeHtml(acc.username.slice(0, 1).toUpperCase())
          }</div>
          <div>
            <div class="inst-name">${escapeHtml(acc.username)}</div>
            <div class="inst-tags">
              <span class="tag">${escapeHtml(acc.kind)}</span>
              ${isActive ? '<span class="tag live">Active</span>' : ''}
              ${hasCustomSkin ? `<span class="tag">${modelLabel} Skin</span>` : ''}
            </div>
          </div>
        </div>
        <div class="acc-uuid">${escapeHtml(acc.uuid)}</div>
        <div class="btn-row">
          ${!isActive ? `<button class="btn btn-secondary btn-xs" data-use-acc="${acc.id}">Select</button>` : ''}
          <button class="btn btn-secondary btn-xs" data-skin-acc="${acc.id}">Skin</button>
          <button class="btn btn-danger btn-xs" data-del-acc="${acc.id}">Remove</button>
        </div>
      </div>`;
    })
    .join('');

  grid.querySelectorAll('[data-face-canvas]').forEach((c) => {
    const uri = state.accountSkinUris[c.dataset.faceCanvas];
    if (uri) drawSkinFaceOnCanvas(c, uri);
  });

  grid.querySelectorAll('[data-use-acc]').forEach((b) => {
    b.addEventListener('click', async () => {
      await invoke('set_active_account', { accountId: b.dataset.useAcc });
      state.data.active_account_id = b.dataset.useAcc;
      renderAccountChip();
      renderAccountsView();
    });
  });
  grid.querySelectorAll('[data-skin-acc]').forEach((b) => {
    b.addEventListener('click', () => openSkinModal(b.dataset.skinAcc));
  });
  grid.querySelectorAll('[data-del-acc]').forEach((b) => {
    b.addEventListener('click', async () => {
      await invoke('delete_account', { accountId: b.dataset.delAcc });
      await bootstrap();
      toast('Account removed');
    });
  });
}

/* ---------- Interactive 3D Minecraft Skin Viewer (Pure Canvas) ---------- */
const skinViewer = {
  yaw: 0.42,
  pitch: 0.16,
  autoSpin: true,
  dragging: false,
  lastX: 0,
  lastY: 0,
  rafId: null,
  lastTime: 0,
  walkPhase: 0,
  model: 'classic',
  skinImg: null,
  defaultSkinCanvas: null,

  getDefaultSkin() {
    if (this.defaultSkinCanvas) return this.defaultSkinCanvas;
    const c = document.createElement('canvas');
    c.width = 64;
    c.height = 64;
    const ctx = c.getContext('2d');
    const fill = (x, y, w, h, col) => { ctx.fillStyle = col; ctx.fillRect(x, y, w, h); };
    // Classic Steve-inspired clean procedural texture
    fill(0, 0, 32, 16, '#c69774'); // head skin
    fill(0, 0, 32, 8, '#3b2718');  // top hair
    fill(8, 8, 8, 2, '#3b2718');   // forehead hair
    fill(0, 8, 8, 3, '#3b2718');   // side hair
    fill(16, 8, 8, 3, '#3b2718');
    fill(24, 8, 8, 6, '#3b2718');  // back hair
    fill(9, 11, 1, 1, '#ffffff'); fill(10, 11, 1, 1, '#4b3bb8'); // left eye
    fill(13, 11, 1, 1, '#4b3bb8'); fill(14, 11, 1, 1, '#ffffff'); // right eye
    fill(11, 12, 2, 1, '#a97455'); // nose
    fill(10, 14, 4, 1, '#6f422b'); // mouth
    fill(16, 16, 24, 16, '#00a8a8'); // torso cyan shirt
    fill(22, 20, 4, 2, '#c69774');   // collar V
    fill(40, 16, 16, 16, '#c69774'); // right arm skin
    fill(40, 16, 16, 7, '#00a8a8');  // right sleeve
    fill(32, 48, 16, 16, '#c69774'); // left arm skin
    fill(32, 48, 16, 7, '#00a8a8');  // left sleeve
    fill(0, 16, 16, 16, '#3c44aa');  // right leg jeans
    fill(0, 29, 16, 3, '#575757');   // right shoe
    fill(16, 48, 16, 16, '#3c44aa'); // left leg jeans
    fill(16, 61, 16, 3, '#575757');  // left shoe
    this.defaultSkinCanvas = c;
    return c;
  },

  setSkin(dataUri, model) {
    this.model = model === 'slim' ? 'slim' : 'classic';
    if (!dataUri) {
      this.skinImg = this.getDefaultSkin();
      this.draw();
      return;
    }
    const img = new Image();
    img.onload = () => {
      this.skinImg = img;
      this.draw();
    };
    img.onerror = () => {
      this.skinImg = this.getDefaultSkin();
      this.draw();
    };
    img.src = dataUri;
  },

  startLoop() {
    if (this.rafId) return;
    this.lastTime = performance.now();
    const tick = (now) => {
      const dt = Math.min(0.05, (now - this.lastTime) / 1000);
      this.lastTime = now;
      if (this.autoSpin && !this.dragging) {
        this.yaw += dt * 0.72;
      }
      this.walkPhase += dt * 2.2;
      this.draw();
      this.rafId = requestAnimationFrame(tick);
    };
    this.rafId = requestAnimationFrame(tick);
  },

  stopLoop() {
    if (this.rafId) {
      cancelAnimationFrame(this.rafId);
      this.rafId = null;
    }
  },

  draw() {
    const canvas = document.getElementById('skin-preview-canvas');
    if (!canvas) return;
    const ctx = canvas.getContext('2d');
    if (!ctx) return;

    const src = this.skinImg || this.getDefaultSkin();
    const imgW = src.width || 64;
    const imgH = src.height || 64;
    const sc = imgW / 64;
    const isModern = imgH >= imgW; // 64x64 (or HD square) vs legacy 64x32

    ctx.setTransform(1, 0, 0, 1, 0, 0);
    ctx.clearRect(0, 0, canvas.width, canvas.height);

    // Subtle ground shadow
    ctx.save();
    ctx.fillStyle = 'rgba(0, 0, 0, 0.24)';
    ctx.beginPath();
    ctx.ellipse(canvas.width / 2, canvas.height - 24, 52, 12, 0, 0, Math.PI * 2);
    ctx.fill();
    ctx.restore();

    const cy = Math.cos(this.yaw), sy = Math.sin(this.yaw);
    const cp = Math.cos(this.pitch), sp = Math.sin(this.pitch);
    const scalePx = 6.9;
    const cx = canvas.width / 2;
    const cyOff = canvas.height / 2 + 4;

    const project = (x, y, z) => {
      // Rotate around Y (yaw), then X (pitch)
      const x1 = x * cy + z * sy;
      const z1 = -x * sy + z * cy;
      const y2 = y * cp - z1 * sp;
      const z2 = y * sp + z1 * cp;
      return { x: cx + x1 * scalePx, y: cyOff - y2 * scalePx, z: z2 };
    };

    const faces = [];
    const addBox = (bx, by, bz, w, h, d, uvX, uvY, uvW, uvH, uvD, rotX = 0, pivotY = 0, mirrorX = false, isOverlay = false) => {
      const hw = w / 2, hh = h / 2, hd = d / 2;
      const cr = Math.cos(rotX), sr = Math.sin(rotX);
      const vtx = (lx, ly, lz) => {
        // Rotate locally around X at pivotY (relative to box center)
        const ry = ly - pivotY;
        const ny = ry * cr - lz * sr + pivotY;
        const nz = ry * sr + lz * cr;
        return project(bx + lx, by + ny, bz + nz);
      };

      const defs = [
        // Front (+Z)
        { p: [vtx(-hw, hh, hd), vtx(hw, hh, hd), vtx(-hw, -hh, hd), vtx(hw, -hh, hd)],
          uv: [uvX + uvD, uvY + uvD, uvW, uvH], flip: mirrorX, shade: 1.0 },
        // Back (-Z)
        { p: [vtx(hw, hh, -hd), vtx(-hw, hh, -hd), vtx(hw, -hh, -hd), vtx(-hw, -hh, -hd)],
          uv: [uvX + uvD + uvW + uvD, uvY + uvD, uvW, uvH], flip: mirrorX, shade: 0.86 },
        // Right side of character (-X in screen when facing +Z)
        { p: [vtx(-hw, hh, -hd), vtx(-hw, hh, hd), vtx(-hw, -hh, -hd), vtx(-hw, -hh, hd)],
          uv: [uvX, uvY + uvD, uvD, uvH], flip: mirrorX, shade: 0.90 },
        // Left side of character (+X)
        { p: [vtx(hw, hh, hd), vtx(hw, hh, -hd), vtx(hw, -hh, hd), vtx(hw, -hh, -hd)],
          uv: [uvX + uvD + uvW, uvY + uvD, uvD, uvH], flip: mirrorX, shade: 0.82 },
        // Top (+Y)
        { p: [vtx(-hw, hh, -hd), vtx(hw, hh, -hd), vtx(-hw, hh, hd), vtx(hw, hh, hd)],
          uv: [uvX + uvD, uvY, uvW, uvD], flip: mirrorX, shade: 1.04 },
        // Bottom (-Y)
        { p: [vtx(-hw, -hh, hd), vtx(hw, -hh, hd), vtx(-hw, -hh, -hd), vtx(hw, -hh, -hd)],
          uv: [uvX + uvD + uvW, uvY, uvW, uvD], flip: mirrorX, shade: 0.72 },
      ];

      for (const f of defs) {
        const [p0, p1, p2, p3] = f.p;
        // Backface cull in 2D screen space (cross product of (p1-p0) x (p2-p0))
        const cross = (p1.x - p0.x) * (p2.y - p0.y) - (p1.y - p0.y) * (p2.x - p0.x);
        if (cross <= 0.01) continue;
        const depth = (p0.z + p1.z + p2.z + p3.z) * 0.25;
        faces.push({ p0, p1, p2, uv: f.uv, flip: f.flip, shade: f.shade, isOverlay, depth });
      }
    };

    const slim = this.model === 'slim';
    const armW = slim ? 3 : 4;
    const armX = 4 + armW / 2;
    const swing = Math.sin(this.walkPhase) * 0.14;

    // Base body parts (center Y: feet at -16, head top at +16)
    addBox(0, 12, 0, 8, 8, 8, 0, 0, 8, 8, 8);                                    // Head
    addBox(0, 2, 0, 8, 12, 4, 16, 16, 8, 12, 4);                                 // Torso
    addBox(-armX, 2, 0, armW, 12, 4, 40, 16, armW, 12, 4, swing, 4);             // Right Arm
    if (isModern) {
      addBox(armX, 2, 0, armW, 12, 4, 32, 48, armW, 12, 4, -swing, 4);           // Left Arm
    } else {
      addBox(armX, 2, 0, armW, 12, 4, 40, 16, armW, 12, 4, -swing, 4, true);     // Legacy mirrored
    }
    addBox(-2, -10, 0, 4, 12, 4, 0, 16, 4, 12, 4, -swing * 0.65, 6);             // Right Leg
    if (isModern) {
      addBox(2, -10, 0, 4, 12, 4, 16, 48, 4, 12, 4, swing * 0.65, 6);            // Left Leg
    } else {
      addBox(2, -10, 0, 4, 12, 4, 0, 16, 4, 12, 4, swing * 0.65, 6, true);       // Legacy mirrored
    }

    // Outer overlay layers (slightly inflated)
    addBox(0, 12, 0, 8.75, 8.75, 8.75, 32, 0, 8, 8, 8, 0, 0, false, true);                          // Hat
    if (isModern) {
      addBox(0, 2, 0, 8.5, 12.5, 4.5, 16, 32, 8, 12, 4, 0, 0, false, true);                         // Jacket
      addBox(-armX, 2, 0, armW + 0.5, 12.5, 4.5, 40, 32, armW, 12, 4, swing, 4, false, true);       // Right Sleeve
      addBox(armX, 2, 0, armW + 0.5, 12.5, 4.5, 48, 48, armW, 12, 4, -swing, 4, false, true);       // Left Sleeve
      addBox(-2, -10, 0, 4.5, 12.5, 4.5, 0, 32, 4, 12, 4, -swing * 0.65, 6, false, true);           // Right Pants
      addBox(2, -10, 0, 4.5, 12.5, 4.5, 0, 48, 4, 12, 4, swing * 0.65, 6, false, true);             // Left Pants
    }

    // Painter's algorithm: back to front
    faces.sort((a, b) => a.depth - b.depth);

    for (const f of faces) {
      const [u, v, uw, uh] = f.uv;
      const sx = u * sc, sy = v * sc, sw = uw * sc, sh = uh * sc;
      const p0 = f.flip ? f.p1 : f.p0;
      const p1 = f.flip ? f.p0 : f.p1;
      const p2 = f.flip ? { x: f.p1.x + (f.p2.x - f.p0.x), y: f.p1.y + (f.p2.y - f.p0.y) } : f.p2;

      const ux = (p1.x - p0.x) / uw;
      const uy = (p1.y - p0.y) / uw;
      const vx = (p2.x - p0.x) / uh;
      const vy = (p2.y - p0.y) / uh;

      ctx.save();
      ctx.setTransform(ux, uy, vx, vy, p0.x, p0.y);
      ctx.imageSmoothingEnabled = false;
      ctx.drawImage(src, sx, sy, sw, sh, 0, 0, uw, uh);
      if (!f.isOverlay && f.shade < 0.99) {
        ctx.fillStyle = `rgba(0,0,0,${(1 - f.shade).toFixed(2)})`;
        ctx.fillRect(0, 0, uw, uh);
      }
      ctx.restore();
    }
  }
};

function openSkinModal(accountId) {
  const acc = (state.data.accounts || []).find((a) => a.id === accountId) || getActiveAccount();
  if (!acc) {
    toast('Add an account first.', 'error');
    return;
  }
  state.skinModal = {
    accountId: acc.id,
    model: acc.skin_model === 'slim' ? 'slim' : 'classic',
    pendingToken: null,
    previewUri: state.accountSkinUris[acc.id] || null,
  };

  document.getElementById('skin-acc-name').textContent = acc.username;
  const kindLabels = {
    offline: 'Local / Offline Account',
    microsoft: 'Microsoft Account (Mojang)',
    authlib: 'Custom Authlib-Injector Account',
    elyby: 'Ely.by Account',
  };
  document.getElementById('skin-acc-sub').textContent = kindLabels[acc.kind] || acc.kind;
  document.getElementById('skin-acc-kind-tag').textContent = acc.kind;
  document.getElementById('skin-file-status').textContent = state.skinModal.previewUri ? 'Using current skin' : 'Default Steve';
  document.getElementById('skin-mc-username').value = '';

  const noteEl = document.getElementById('skin-info-note');
  const editWrap = document.getElementById('skin-edit-controls');
  const elyBox = document.getElementById('skin-elyby-box');
  const refreshBtn = document.getElementById('skin-refresh-btn');
  const applyBtn = document.getElementById('skin-apply-btn');
  const resetBtn = document.getElementById('skin-reset-btn');
  applyBtn.disabled = false;
  applyBtn.textContent = 'Apply Skin';

  if (acc.kind === 'offline') {
    noteEl.textContent = "Offline skins are injected automatically in-game via Tarn's built-in local skin server (works in singleplayer & offline-mode servers).";
    editWrap.classList.remove('hidden');
    elyBox.classList.add('hidden');
    refreshBtn.classList.add('hidden');
    applyBtn.classList.remove('hidden');
    resetBtn.classList.remove('hidden');
  } else if (acc.kind === 'microsoft') {
    noteEl.textContent = 'Uploads directly to your official Minecraft Java profile via Microsoft Services (visible on all multiplayer servers).';
    editWrap.classList.remove('hidden');
    elyBox.classList.add('hidden');
    refreshBtn.classList.remove('hidden');
    applyBtn.classList.remove('hidden');
    resetBtn.classList.remove('hidden');
  } else if (acc.kind === 'authlib') {
    noteEl.textContent = 'Uploads directly to your configured Authlib-Injector / Yggdrasil skin server.';
    editWrap.classList.remove('hidden');
    elyBox.classList.add('hidden');
    refreshBtn.classList.remove('hidden');
    applyBtn.classList.remove('hidden');
    resetBtn.classList.remove('hidden');
  } else {
    noteEl.textContent = 'Ely.by skins are hosted on ely.by/skins. Update your skin on Ely.by, then click Refresh to sync your preview here.';
    editWrap.classList.add('hidden');
    elyBox.classList.remove('hidden');
    refreshBtn.classList.add('hidden');
    applyBtn.classList.add('hidden');
    resetBtn.classList.add('hidden');
  }

  setSegmented('#skin-model-seg', state.skinModal.model);
  openModal('modal-skin-changer');
  skinViewer.yaw = 0.42;
  skinViewer.pitch = 0.16;
  skinViewer.autoSpin = true;
  document.getElementById('skin-spin-toggle-btn').classList.add('active');
  skinViewer.setSkin(state.skinModal.previewUri, state.skinModal.model);
  skinViewer.startLoop();

  // If online account has no cached skin yet, fetch silently in background
  if (acc.kind !== 'offline' && !state.skinModal.previewUri) {
    invoke('refresh_account_skin', { accountId: acc.id })
      .then((res) => {
        if (res && res.data_uri && state.skinModal.accountId === acc.id && !state.skinModal.pendingToken) {
          state.accountSkinUris[acc.id] = res.data_uri;
          state.skinModal.previewUri = res.data_uri;
          state.skinModal.model = res.account?.skin_model === 'slim' ? 'slim' : 'classic';
          setSegmented('#skin-model-seg', state.skinModal.model);
          skinViewer.setSkin(res.data_uri, state.skinModal.model);
          document.getElementById('skin-file-status').textContent = 'Synced live skin';
          renderAccountChip();
          renderAccountsView();
        }
      })
      .catch(() => {});
  }
}

/* ---------- Instances & Bottom Play Dock ---------- */
function syncInstanceDropdowns() {
  const moddedInstances = (state.data.instances || []).filter((i) => i.loader !== 'vanilla');
  for (const selId of ['discover-instance-select', 'library-instance-select']) {
    const sel = document.getElementById(selId);
    if (!sel) continue;
    const prev = sel.value;
    sel.innerHTML = moddedInstances.length
      ? moddedInstances
          .map((i) => `<option value="${i.id}">${escapeHtml(i.name)} (${escapeHtml(i.mc_version)} · ${escapeHtml(i.loader)})</option>`)
          .join('')
      : '<option value="">No modded instances</option>';
    if (prev && moddedInstances.some((i) => i.id === prev)) sel.value = prev;
  }
}

function renderPlayDock() {
  const instances = state.data.instances || [];
  const selected = instances.find((i) => i.id === state.selectedInstanceId) || instances[0] || null;

  const emblem = document.getElementById('dock-emblem');
  const title = document.getElementById('dock-title');
  const sub = document.getElementById('dock-sub');
  const folderBtn = document.getElementById('dock-folder-btn');
  const settingsBtn = document.getElementById('dock-settings-btn');
  const playBtn = document.getElementById('dock-play-btn');
  const playLabel = document.getElementById('dock-play-label');
  const playIcon = document.getElementById('dock-play-icon');

  if (!selected) {
    emblem.innerHTML = EMBLEM_SVGS.block;
    title.textContent = 'No instance selected';
    sub.textContent = 'Create a modded instance (Fabric, NeoForge, Forge, Quilt)';
    folderBtn.classList.add('hidden');
    settingsBtn.classList.add('hidden');
    playBtn.className = 'btn btn-primary dock-play-btn';
    playLabel.textContent = 'New Instance';
    playIcon.innerHTML = '<line x1="12" y1="5" x2="12" y2="19" stroke="currentColor" stroke-width="2.4"/><line x1="5" y1="12" x2="19" y2="12" stroke="currentColor" stroke-width="2.4"/>';
    playBtn.onclick = () => openCreateInstanceModal();
    return;
  }

  state.selectedInstanceId = selected.id;
  const isRunning = state.runningIds.has(selected.id);
  emblem.innerHTML = renderEmblemHtml(selected.icon);
  title.textContent = selected.name;
  sub.textContent = state.launchStatusText
    ? state.launchStatusText
    : `${selected.mc_version} · ${selected.loader}${selected.loader_version ? ` ${selected.loader_version}` : ''} · ${formatPlaytime(selected.playtime_secs)}`;

  folderBtn.classList.remove('hidden');
  settingsBtn.classList.remove('hidden');
  folderBtn.onclick = () => invoke('open_instance_folder', { instanceId: selected.id, subfolder: null });
  settingsBtn.onclick = () => openInstanceDetailModal(selected.id);

  if (isRunning) {
    playBtn.className = 'btn btn-danger dock-play-btn';
    playLabel.textContent = 'Stop';
    playIcon.innerHTML = '<rect x="5" y="5" width="14" height="14" rx="2"/>';
    playBtn.onclick = () => stopInstance(selected.id);
  } else {
    playBtn.className = 'btn btn-primary dock-play-btn';
    playLabel.textContent = 'Launch';
    playIcon.innerHTML = '<polygon points="6 4 20 12 6 20 6 4"/>';
    playBtn.onclick = () => launchInstance(selected.id);
  }
}

function renderInstances() {
  const grid = document.getElementById('instances-grid');
  const instances = state.data.instances || [];
  syncInstanceDropdowns();

  const filtered = instances.filter((inst) => {
    const matchLoader = state.loaderFilter === 'all' || inst.loader === state.loaderFilter;
    const q = state.searchQuery.toLowerCase();
    const matchSearch =
      !q ||
      inst.name.toLowerCase().includes(q) ||
      inst.mc_version.toLowerCase().includes(q) ||
      (inst.group || '').toLowerCase().includes(q);
    return matchLoader && matchSearch;
  });

  if (!filtered.length) {
    grid.innerHTML = `<div class="empty-state">
      <strong>${instances.length ? 'No matching instances' : 'No instances yet'}</strong>
      <p class="sub">${instances.length ? 'Adjust your search or loader filter.' : 'Create a Vanilla, Fabric, NeoForge, Forge, or Quilt instance — or install a Modrinth modpack.'}</p>
      <button class="btn btn-primary btn-sm" onclick="openCreateInstanceModal()">New Instance</button>
    </div>`;
  } else {
    grid.innerHTML = filtered
      .map((inst, idx) => {
        const isSelected = inst.id === (state.selectedInstanceId || instances[0]?.id);
        const running = state.runningIds.has(inst.id);
        const svg = renderEmblemHtml(inst.icon);
        return `<div class="instance-card ${isSelected ? 'selected' : ''} ${running ? 'running' : ''}" data-inst-card="${inst.id}" style="animation-delay:${Math.min(idx * 25, 200)}ms">
          <div class="inst-head">
            <div class="inst-emblem">${svg}</div>
            <div class="inst-meta">
              <div class="inst-name">${escapeHtml(inst.name)}</div>
              <div class="inst-tags">
                <span class="tag">${escapeHtml(inst.mc_version)}</span>
                ${loaderBadgeHtml(inst.loader)}
                ${running ? '<span class="tag live">Running</span>' : ''}
              </div>
            </div>
          </div>
          <div class="inst-foot">
            <span>${formatPlaytime(inst.playtime_secs)}</span>
            <div class="inst-card-btns">
              ${
                inst.loader === 'vanilla'
                  ? `<button class="btn btn-ghost btn-xs" data-edit-inst="${inst.id}">Edit</button>
                     <button class="btn btn-secondary btn-xs" data-upgrade-fabric="${inst.id}" title="Upgrade to Fabric to add mods">To Fabric</button>`
                  : `<button class="btn btn-ghost btn-xs" data-edit-inst="${inst.id}">Mods &amp; Edit</button>`
              }
              <button class="btn ${running ? 'btn-danger' : 'btn-secondary'} btn-xs" data-play-inst="${inst.id}">
                ${running ? 'Stop' : 'Play'}
              </button>
            </div>
          </div>
        </div>`;
      })
      .join('');

    grid.querySelectorAll('[data-inst-card]').forEach((card) => {
      card.addEventListener('mousemove', (e) => {
        const r = card.getBoundingClientRect();
        card.style.setProperty('--mx', `${e.clientX - r.left}px`);
        card.style.setProperty('--my', `${e.clientY - r.top}px`);
      });
      card.addEventListener('click', (e) => {
        if (e.target.closest('button')) return;
        state.selectedInstanceId = card.dataset.instCard;
        renderInstances();
      });
      card.addEventListener('dblclick', (e) => {
        if (e.target.closest('button')) return;
        const id = card.dataset.instCard;
        state.selectedInstanceId = id;
        if (!state.runningIds.has(id)) launchInstance(id);
      });
    });

    grid.querySelectorAll('[data-play-inst]').forEach((b) => {
      b.addEventListener('click', () => {
        const id = b.dataset.playInst;
        state.selectedInstanceId = id;
        if (state.runningIds.has(id)) stopInstance(id);
        else launchInstance(id);
      });
    });

    grid.querySelectorAll('[data-edit-inst]').forEach((b) => {
      b.addEventListener('click', () => openInstanceDetailModal(b.dataset.editInst));
    });

    grid.querySelectorAll('[data-upgrade-fabric]').forEach((b) => {
      b.addEventListener('click', async () => {
        try {
          b.disabled = true;
          b.textContent = 'Upgrading...';
          const updated = await invoke('convert_instance_to_fabric', { instanceId: b.dataset.upgradeFabric });
          await bootstrap();
          toast(`Upgraded "${updated.name}" to Fabric ${updated.loader_version || ''}`, 'success');
        } catch (e) {
          toast(String(e), 'error');
          b.disabled = false;
        }
      });
    });
  }

  const badge = document.getElementById('running-badge');
  badge.textContent = String(state.runningIds.size);
  badge.classList.toggle('hidden', state.runningIds.size === 0);

  renderPlayDock();
}

/* ---------- Shared Mod Library View ---------- */
async function refreshSharedModsView() {
  const targetId = document.getElementById('library-instance-select').value;
  state.libraryAppliedSet = new Set();
  if (targetId) {
    const instMods = await invoke('list_instance_mods', { instanceId: targetId });
    for (const m of instMods) {
      if (m.enabled) state.libraryAppliedSet.add(m.filename);
    }
  }
  renderSharedModsGrid();
}

function renderSharedModsGrid() {
  const grid = document.getElementById('shared-mods-grid');
  const targetId = document.getElementById('library-instance-select').value;
  const targetInst = (state.data.instances || []).find((i) => i.id === targetId);
  const q = state.sharedModQuery.toLowerCase();
  const lf = state.sharedModLoaderFilter || 'all';
  const mods = (state.data.shared_mods || []).filter((m) => {
    const matchQ =
      !q ||
      m.title.toLowerCase().includes(q) ||
      m.filename.toLowerCase().includes(q) ||
      (m.loaders || []).some((l) => l.toLowerCase().includes(q));
    const matchLoader =
      lf === 'all' ||
      (m.loaders || []).some((l) => l.toLowerCase() === lf);
    return matchQ && matchLoader;
  });

  if (!mods.length) {
    const hasAny = (state.data.shared_mods || []).length > 0;
    grid.innerHTML = `<div class="empty-state">
      <strong>${hasAny ? 'No matching mods' : 'Your shared mod library is empty'}</strong>
      <p class="sub">${hasAny ? 'Try a different search or loader filter above.' : 'Download mods from Discover or click "Load Local .jar" to import mods from your PC. Once here, you can toggle them onto any instance without re-downloading.'}</p>
      ${hasAny ? '' : `<button class="btn btn-primary btn-sm" onclick="document.getElementById('import-local-mods-btn').click()">Load Local .jar</button>`}
    </div>`;
    return;
  }

  grid.innerHTML = mods
    .map((m) => {
      const applied = targetId && state.libraryAppliedSet.has(m.filename);
      const loaderTags = (m.loaders || []).length
        ? (m.loaders || []).slice(0, 3).map((l) => loaderBadgeHtml(l)).join('')
        : '<span class="tag">Unknown Loader</span>';
      const mcTag = (m.mc_versions || []).length
        ? `<span class="tag">${escapeHtml(m.mc_versions[m.mc_versions.length - 1])}</span>`
        : '';
      const mismatch = targetInst && isLoaderMismatch(m.loaders, targetInst.loader)
        ? `<span class="tag loader-mismatch" title="This mod is for ${(m.loaders || []).map(loaderLabel).join('/')} — selected instance uses ${loaderLabel(targetInst.loader)}">Wrong Loader</span>`
        : '';
      return `<div class="mod-card ${applied ? 'applied' : ''}">
        <div>
          <div class="inst-name">${escapeHtml(m.title)}</div>
          <div class="mod-filename">${escapeHtml(m.filename)}</div>
        </div>
        <div class="inst-tags">
          ${loaderTags}
          ${mcTag}
          ${mismatch}
          <span class="tag">${formatBytes(m.size_bytes)}</span>
          ${applied ? '<span class="tag live">Applied</span>' : ''}
        </div>
        <div class="mr-foot">
          ${
            targetId
              ? `<button class="btn ${applied ? 'btn-secondary' : 'btn-primary'} btn-xs" data-lib-toggle="${escapeHtml(m.filename)}" data-lib-applied="${applied ? '1' : '0'}">
                  ${applied ? 'Remove from Instance' : 'Apply to Instance'}
                </button>`
              : '<span class="sub">Create an instance to apply</span>'
          }
          <button class="btn btn-ghost btn-xs" data-lib-delete="${m.id}" title="Delete from shared library">Delete</button>
        </div>
      </div>`;
    })
    .join('');

  grid.querySelectorAll('[data-lib-toggle]').forEach((b) => {
    b.addEventListener('click', async () => {
      const filename = b.dataset.libToggle;
      const isApplied = b.dataset.libApplied === '1';
      try {
        if (isApplied) {
          await invoke('remove_shared_mod_from_instance', { instanceId: targetId, filename });
          toast(`Removed ${filename} from instance`);
        } else {
          await invoke('apply_shared_mod_to_instance', { instanceId: targetId, filename });
          toast(`Applied ${filename} to instance`, 'success');
        }
        await refreshSharedModsView();
      } catch (e) {
        toast(String(e), 'error');
      }
    });
  });

  grid.querySelectorAll('[data-lib-delete]').forEach((b) => {
    b.addEventListener('click', async () => {
      await invoke('delete_shared_mod', { modId: b.dataset.libDelete });
      await bootstrap();
      await refreshSharedModsView();
      toast('Deleted from shared library');
    });
  });
}

/* ---------- Launch & Stop ---------- */
async function launchInstance(instanceId) {
  if (!getActiveAccount()) {
    toast('Add an account first.', 'error');
    openModal('modal-add-account');
    return;
  }
  const prog = document.getElementById('dock-progress');
  prog.classList.remove('hidden');
  document.getElementById('launch-progress-fill').style.width = '3%';
  state.launchStatusText = 'Starting launch...';
  renderPlayDock();

  try {
    await invoke('launch_instance', { instanceId });
    state.runningIds.add(instanceId);
    state.launchStatusText = null;
    renderInstances();
    setTimeout(() => prog.classList.add('hidden'), 1200);
  } catch (e) {
    prog.classList.add('hidden');
    state.launchStatusText = null;
    renderPlayDock();
    toast(String(e), 'error');
    appendLog('stderr', `[Tarn Error] ${e}`);
  }
}

async function stopInstance(instanceId) {
  try {
    await invoke('stop_instance', { instanceId });
    toast('Stopping instance...');
  } catch (e) {
    toast(String(e), 'error');
  }
}

/* ---------- Create Instance Modal (Modded Only, Default Name = Version) ---------- */
let selectedCreateIcon = 'block';
let selectedCreateLoader = 'fabric';

async function openCreateInstanceModal() {
  openModal('modal-create-instance');
  document.getElementById('ci-name').value = '';
  document.getElementById('ci-group').value = '';
  selectedCreateLoader = 'fabric';
  selectedCreateIcon = 'block';
  setSegmented('#ci-loader-seg', 'fabric');
  renderIconPicker('ci-icon-picker', selectedCreateIcon, (k) => { selectedCreateIcon = k; });
  await loadMcVersionsSelect();
}

async function loadMcVersionsSelect() {
  const sel = document.getElementById('ci-mc-version');
  const includeSnapshots = document.getElementById('ci-snapshots').checked;
  sel.innerHTML = '<option>Loading...</option>';
  try {
    const list = await invoke('fetch_mc_versions', { includeSnapshots });
    sel.innerHTML = list
      .slice(0, 150)
      .map((v) => `<option value="${v.id}">${v.id}${v.type !== 'release' ? ` (${v.type})` : ''}</option>`)
      .join('');
    syncDefaultNamePlaceholder();
    await loadLoaderVersionsSelect();
  } catch (e) {
    sel.innerHTML = '<option value="1.21.4">1.21.4</option>';
    syncDefaultNamePlaceholder();
    toast(String(e), 'error');
  }
}

function syncDefaultNamePlaceholder() {
  const ver = document.getElementById('ci-mc-version').value || '1.21.4';
  document.getElementById('ci-name').placeholder = ver;
}

async function loadLoaderVersionsSelect() {
  const row = document.getElementById('ci-loader-ver-row');
  const sel = document.getElementById('ci-loader-version');
  if (selectedCreateLoader === 'vanilla') {
    if (row) row.classList.add('hidden');
    sel.innerHTML = '';
    return;
  }
  if (row) row.classList.remove('hidden');
  sel.innerHTML = '<option>Loading...</option>';
  const mcVersion = document.getElementById('ci-mc-version').value;
  try {
    const list = await invoke('fetch_loader_versions', {
      loader: selectedCreateLoader,
      mcVersion,
    });
    sel.innerHTML = list.length
      ? list.map((v) => `<option value="${v.version}">${v.version}${v.stable ? ' (stable)' : ''}</option>`).join('')
      : '<option value="">No loader builds for this version</option>';
  } catch {
    sel.innerHTML = '<option value="">Error loading versions</option>';
  }
}

/* ---------- Instance Details, Instance Mods & Shared Library Picker ---------- */
let selectedEditLoader = 'fabric';
let selectedEditIcon = 'block';

async function loadEditMcVersionsSelect(currentVer) {
  const sel = document.getElementById('id-mc-version');
  const includeSnapshots = document.getElementById('id-snapshots').checked;
  sel.innerHTML = `<option value="${escapeHtml(currentVer || '1.21.4')}">${escapeHtml(currentVer || '1.21.4')}</option>`;
  try {
    const list = await invoke('fetch_mc_versions', { includeSnapshots });
    const slice = list.slice(0, 150);
    const hasCurrent = currentVer && slice.some((v) => v.id === currentVer);
    let opts = '';
    if (currentVer && !hasCurrent) {
      opts += `<option value="${escapeHtml(currentVer)}">${escapeHtml(currentVer)} (current)</option>`;
    }
    opts += slice
      .map((v) => `<option value="${escapeHtml(v.id)}">${escapeHtml(v.id)}${v.type !== 'release' ? ` (${v.type})` : ''}</option>`)
      .join('');
    sel.innerHTML = opts;
    if (currentVer) sel.value = currentVer;
  } catch {}
}

async function loadEditLoaderVersionsSelect(preferredLoaderVer = null) {
  const row = document.getElementById('id-loader-ver-row');
  const sel = document.getElementById('id-loader-version');
  const isVanilla = selectedEditLoader === 'vanilla';
  if (row) row.classList.toggle('hidden', isVanilla);
  document.querySelectorAll('#id-tabs button[data-tab="mods"], #id-tabs button[data-tab="shared"]').forEach((b) => {
    b.classList.toggle('hidden', isVanilla);
  });
  if (isVanilla) {
    sel.innerHTML = '';
    return;
  }
  sel.innerHTML = '<option value="">Loading...</option>';
  const mcVersion = document.getElementById('id-mc-version').value;
  try {
    const list = await invoke('fetch_loader_versions', {
      loader: selectedEditLoader,
      mcVersion,
    });
    if (!list.length) {
      sel.innerHTML = '<option value="">No loader builds for this version</option>';
      return;
    }
    sel.innerHTML = list
      .map((v) => `<option value="${escapeHtml(v.version)}">${escapeHtml(v.version)}${v.stable ? ' (stable)' : ''}</option>`)
      .join('');
    if (preferredLoaderVer && list.some((v) => v.version === preferredLoaderVer)) {
      sel.value = preferredLoaderVer;
    }
  } catch {
    sel.innerHTML = '<option value="">Error loading versions</option>';
  }
}

async function openInstanceDetailModal(instanceId) {
  const inst = state.data.instances.find((i) => i.id === instanceId);
  if (!inst) return;
  state.editingInstanceId = instanceId;
  selectedEditLoader = inst.loader || 'fabric';
  selectedEditIcon = inst.icon || 'block';

  document.getElementById('id-title').textContent = `${inst.name} · ${inst.mc_version} (${loaderLabel(inst.loader)})`;
  document.getElementById('id-name').value = inst.name;
  document.getElementById('id-group').value = inst.group || '';
  document.getElementById('id-snapshots').checked = false;
  setSegmented('#id-loader-seg', selectedEditLoader);
  renderIconPicker('id-icon-picker', selectedEditIcon, (k) => { selectedEditIcon = k; });

  const ram = inst.memory_mb || 0;
  document.getElementById('id-ram-range').value = ram;
  document.getElementById('id-ram-val').textContent = ram ? `${ram} MB` : 'Default';
  document.getElementById('id-jvm-args').value = inst.jvm_args || '';
  document.getElementById('id-notes').value = inst.notes || '';

  const isVanilla = selectedEditLoader === 'vanilla';
  document.querySelectorAll('#id-tabs button[data-tab="mods"], #id-tabs button[data-tab="shared"]').forEach((b) => {
    b.classList.toggle('hidden', isVanilla);
  });

  switchModalTab('#id-tabs', '#modal-instance-detail', 'general');
  openModal('modal-instance-detail');
  await loadEditMcVersionsSelect(inst.mc_version);
  await loadEditLoaderVersionsSelect(inst.loader_version || null);
  if (!isVanilla) await refreshInstanceMods(instanceId);
}

async function refreshInstanceMods(instanceId) {
  const listEl = document.getElementById('id-mods-list');
  const inst = (state.data.instances || []).find((i) => i.id === instanceId);
  const mods = await invoke('list_instance_mods', { instanceId });
  const installedSet = new Set(mods.filter((m) => m.enabled).map((m) => m.filename));

  if (!mods.length) {
    listEl.innerHTML = '<p class="sub">No mods installed yet. Load a local .jar above or switch to "Add from Library".</p>';
  } else {
    listEl.innerHTML = mods
      .map((m) => {
        const lbadges = (m.loaders || []).length
          ? m.loaders.map((l) => loaderBadgeHtml(l)).join('')
          : '<span class="tag">Unknown</span>';
        const mismatch = inst && isLoaderMismatch(m.loaders, inst.loader)
          ? `<span class="tag loader-mismatch" title="Expected ${loaderLabel(inst.loader)}">Wrong Loader</span>`
          : '';
        const displayName = m.mod_name && m.mod_name !== m.filename ? m.mod_name : m.filename;
        return `<div class="list-item">
          <div style="min-width:0">
            <div class="mod-item-title-row">
              <strong style="opacity:${m.enabled ? 1 : 0.45}">${escapeHtml(displayName)}</strong>
              ${lbadges}
              ${mismatch}
            </div>
            <div class="mono">${escapeHtml(m.filename)} · ${formatBytes(m.size_bytes)}${m.is_shared ? ' · shared' : ''}</div>
          </div>
          <div class="btn-row">
            <button class="btn btn-secondary btn-xs" data-toggle-mod="${escapeHtml(m.filename)}">${m.enabled ? 'Disable' : 'Enable'}</button>
            <button class="btn btn-danger btn-xs" data-del-mod="${escapeHtml(m.filename)}">Remove</button>
          </div>
        </div>`;
      })
      .join('');

    listEl.querySelectorAll('[data-toggle-mod]').forEach((b) => {
      b.addEventListener('click', async () => {
        await invoke('toggle_instance_mod', { instanceId, filename: b.dataset.toggleMod });
        await refreshInstanceMods(instanceId);
      });
    });
    listEl.querySelectorAll('[data-del-mod]').forEach((b) => {
      b.addEventListener('click', async () => {
        await invoke('delete_instance_mod', { instanceId, filename: b.dataset.delMod });
        await refreshInstanceMods(instanceId);
        toast('Mod removed from instance');
      });
    });
  }

  // Render "Add from Library" tab inside Instance Detail
  const pickerEl = document.getElementById('id-shared-picker-list');
  const shared = state.data.shared_mods || [];
  if (!shared.length) {
    pickerEl.innerHTML = '<p class="sub">Your shared mod library is empty.</p>';
  } else {
    pickerEl.innerHTML = shared
      .map((s) => {
        const has = installedSet.has(s.filename);
        return `<div class="list-item">
          <div>
            <strong>${escapeHtml(s.title)}</strong>
            <div class="mono">${escapeHtml(s.filename)}</div>
          </div>
          <button class="btn ${has ? 'btn-secondary' : 'btn-primary'} btn-xs" data-inst-shared="${escapeHtml(s.filename)}" data-has="${has ? '1' : '0'}">
            ${has ? 'Remove' : 'Apply'}
          </button>
        </div>`;
      })
      .join('');

    pickerEl.querySelectorAll('[data-inst-shared]').forEach((b) => {
      b.addEventListener('click', async () => {
        const filename = b.dataset.instShared;
        if (b.dataset.has === '1') {
          await invoke('remove_shared_mod_from_instance', { instanceId, filename });
        } else {
          await invoke('apply_shared_mod_to_instance', { instanceId, filename });
        }
        await refreshInstanceMods(instanceId);
      });
    });
  }
}

/* ---------- Modrinth Discover (Infinite Scroll + Auto-Deps + Direct Apply) ---------- */
const PAGE_SIZE = 24;

async function searchModrinth(reset = true) {
  if (state.mrLoading) return;
  if (!reset && state.mrHits.length >= state.mrTotal) return;

  state.mrLoading = true;
  const grid = document.getElementById('modrinth-results');
  const loadMoreBtn = document.getElementById('modrinth-load-more-btn');
  const loadingLbl = document.getElementById('modrinth-loading-more');

  if (reset) {
    state.mrHits = [];
    state.mrOffset = 0;
    state.mrTotal = 0;
    grid.innerHTML = Array.from({ length: 6 }, () => '<div class="skeleton"></div>').join('');
    loadMoreBtn.classList.add('hidden');
  } else {
    loadMoreBtn.classList.add('hidden');
    loadingLbl.classList.remove('hidden');
  }

  const query = document.getElementById('modrinth-query').value.trim();
  const targetId = document.getElementById('discover-instance-select').value;
  const targetInst = state.data.instances.find((i) => i.id === targetId);

  const mcVersion = state.mrType === 'modpack' ? null : targetInst?.mc_version || null;
  const loader = state.mrType === 'mod' ? targetInst?.loader || null : null;

  try {
    const page = await invoke('search_modrinth', {
      query,
      projectType: state.mrType,
      mcVersion,
      loader,
      index: state.mrSort,
      offset: state.mrOffset,
      limit: PAGE_SIZE,
    });

    if (reset) grid.innerHTML = '';
    state.mrTotal = page.total_hits;
    state.mrOffset += page.hits.length;
    state.mrHits.push(...page.hits);

    document.getElementById('modrinth-count-label').textContent =
      `Showing ${state.mrHits.length.toLocaleString()} of ${state.mrTotal.toLocaleString()} results · auto-installs required dependencies`;

    if (!state.mrHits.length) {
      grid.innerHTML = '<div class="empty-state"><strong>No results</strong><p class="sub">Try a broader keyword or clear filters.</p></div>';
    } else {
      const directApply = document.getElementById('discover-direct-apply').checked;
      const frag = document.createDocumentFragment();
      for (const h of page.hits) {
        const card = document.createElement('div');
        card.className = 'mr-card';
        const btnLabel =
          h.project_type === 'modpack'
            ? 'Install Pack'
            : h.project_type === 'mod'
            ? directApply
              ? 'Install & Apply'
              : 'Save to Library'
            : 'Install';
        const hitLoaders = extractLoadersFromCategories(h.categories);
        const loaderTagsHtml = hitLoaders.length
          ? hitLoaders.slice(0, 3).map((l) => loaderBadgeHtml(l)).join('')
          : `<span class="tag">${escapeHtml(h.project_type)}</span>`;
        card.innerHTML = `
          <div class="mr-head">
            <img class="mr-icon" src="${escapeHtml(h.icon_url || '')}" alt="" onerror="this.style.visibility='hidden'" />
            <div>
              <div class="mr-title">${escapeHtml(h.title)}</div>
              <div class="mr-meta">by ${escapeHtml(h.author)} · ${formatNumber(h.downloads)} downloads</div>
            </div>
          </div>
          <p class="mr-desc">${escapeHtml(h.description)}</p>
          <div class="mr-foot">
            <div class="inst-tags">${loaderTagsHtml}</div>
            <button class="btn btn-secondary btn-xs" data-mr-install="${h.project_id}" data-mr-title="${escapeHtml(h.title)}" data-mr-type="${h.project_type}">
              ${btnLabel}
            </button>
          </div>
        `;
        card.querySelector('[data-mr-install]').addEventListener('click', (e) =>
          handleModrinthInstall(e.currentTarget)
        );
        frag.appendChild(card);
      }
      grid.appendChild(frag);
    }

    const hasMore = state.mrHits.length < state.mrTotal && page.hits.length > 0;
    loadMoreBtn.classList.toggle('hidden', !hasMore);
  } catch (e) {
    if (reset) {
      grid.innerHTML = `<div class="empty-state"><p class="sub">${escapeHtml(String(e))}</p></div>`;
    } else {
      toast(String(e), 'error');
    }
  } finally {
    loadingLbl.classList.add('hidden');
    state.mrLoading = false;
  }
}

async function handleModrinthInstall(btn) {
  const projectId = btn.dataset.mrInstall;
  const title = btn.dataset.mrTitle;
  const ptype = btn.dataset.mrType;
  const targetId = document.getElementById('discover-instance-select').value;
  const targetInst = state.data.instances.find((i) => i.id === targetId);
  const directApply = document.getElementById('discover-direct-apply').checked;

  if (ptype !== 'modpack' && ptype !== 'mod' && !targetInst) {
    toast('Create an instance first.', 'error');
    return;
  }

  btn.disabled = true;
  const prevText = btn.textContent;
  btn.textContent = 'Resolving...';

  try {
    if (ptype === 'mod') {
      const applyId = directApply && targetInst ? targetInst.id : null;
      const res = await invoke('install_modrinth_mod_smart', {
        projectId,
        projectTitle: title,
        mcVersion: targetInst?.mc_version || null,
        loader: targetInst?.loader || null,
        applyInstanceId: applyId,
      });
      await bootstrap();
      const depNote =
        res.dependencies.length > 0
          ? ` + ${res.dependencies.length} dep${res.dependencies.length > 1 ? 's' : ''} (${res.dependencies.slice(0, 3).join(', ')})`
          : '';
      const targetNote = applyId && targetInst ? ` → applied to ${targetInst.name}` : ' → saved to Shared Library';
      toast(`Installed ${res.main_mod}${depNote}${targetNote}`, 'success');
      btn.textContent = applyId ? 'Applied' : 'In Library';
    } else {
      const versions = await invoke('get_modrinth_versions', {
        projectId,
        mcVersion: ptype === 'modpack' ? null : targetInst.mc_version,
        loader: null,
      });
      if (!versions.length) {
        throw new Error(`No compatible build for ${targetInst?.mc_version || 'this setup'}`);
      }
      const best = versions[0];
      if (ptype === 'modpack') {
        toast(`Installing modpack "${title}"...`);
        const inst = await invoke('install_modpack', {
          packTitle: title,
          mrpackUrl: best.download_url,
        });
        state.data.instances.unshift(inst);
        state.selectedInstanceId = inst.id;
        renderInstances();
        toast(`Modpack "${inst.name}" installed`, 'success');
      } else {
        const saved = await invoke('install_modrinth_item', {
          instanceId: targetInst.id,
          projectType: ptype,
          downloadUrl: best.download_url,
          filename: best.filename,
        });
        toast(`Installed ${saved} into ${targetInst.name}`, 'success');
      }
      btn.textContent = 'Installed';
    }
  } catch (e) {
    toast(String(e), 'error');
    btn.textContent = prevText;
    btn.disabled = false;
  }
}

/* ---------- Server Hosting & Built-in Public Address Tunnel ---------- */
let selectedServerSoftware = 'paper';
let selectedServerAccess = 'local';

function getSavedPlayitIp() {
  return (state.data?.settings?.playit_static_ip || '').trim();
}

function savePlayitIp(ip) {
  const clean = (ip || '').trim();
  if (!state.data?.settings) return;
  if ((state.data.settings.playit_static_ip || '') === clean) return;
  state.data.settings.playit_static_ip = clean || null;
  persistSettings();
}

function syncTunnelProviderInput() {
  const sel = document.getElementById('tunnel-provider-select');
  const inp = document.getElementById('tunnel-relay-input');
  const dashBtn = document.getElementById('tunnel-dashboard-btn');
  if (!sel || !inp) return;
  const savedIp = getSavedPlayitIp();
  if (sel.value === 'playit') {
    inp.placeholder = 'Saved static IP (optional)';
    inp.title = 'Optional saved Playit static IP (e.g. myserver.gl.joinmc.link)';
    if (inp.value.trim() === 'bore.pub') inp.value = '';
    if (!inp.value.trim() && savedIp) inp.value = savedIp;
    if (dashBtn) dashBtn.classList.remove('hidden');
  } else if (sel.value === 'bore') {
    inp.placeholder = 'Relay host (e.g. myvps.com)';
    inp.title = 'Self-hosted Bore relay host (host or host:port, default port 7835)';
    if (!inp.value.trim() || (savedIp && inp.value.trim() === savedIp)) {
      inp.value = 'bore.pub';
    }
    if (dashBtn) dashBtn.classList.add('hidden');
  } else {
    inp.placeholder = 'Optional Pinggy token';
    inp.title = 'Optional Pinggy token (leave blank for free zero-account TCP, 60m sessions)';
    if (inp.value.trim() === 'bore.pub' || (savedIp && inp.value.trim() === savedIp)) {
      inp.value = '';
    }
    if (dashBtn) dashBtn.classList.add('hidden');
  }
}

function renderTunnelUI() {
  const t = state.tunnel;
  const tag = document.getElementById('tunnel-status-tag');
  const btn = document.getElementById('tunnel-toggle-btn');
  const addrBox = document.getElementById('tunnel-addr-box');
  const addrBtn = document.getElementById('tunnel-copy-addr-btn');
  const claimBox = document.getElementById('tunnel-claim-box');
  const sel = document.getElementById('tunnel-provider-select');
  const inp = document.getElementById('tunnel-relay-input');

  if (t.running) {
    tag.textContent = t.public_address ? 'Live' : (t.claim_url ? 'Claim Needed' : 'Connecting...');
  } else {
    tag.textContent = 'Offline';
  }
  tag.classList.toggle('live', !!t.running);
  btn.textContent = t.running ? 'Stop Public Address' : 'Get Public Address';
  btn.className = t.running ? 'btn btn-danger btn-sm' : 'btn btn-primary btn-sm';
  if (sel) {
    if (t.running && t.provider && sel.value !== t.provider) {
      sel.value = t.provider;
      syncTunnelProviderInput();
    }
    sel.disabled = !!t.running;
  }
  if (inp) inp.disabled = !!t.running;

  if (claimBox) {
    claimBox.classList.toggle('hidden', !t.claim_url);
  }

  if (t.public_address) {
    addrBox.classList.remove('hidden');
    addrBtn.classList.remove('hidden');
    document.getElementById('tunnel-addr-text').textContent = t.public_address;
    if (t.provider === 'playit') {
      savePlayitIp(t.public_address);
    }
  } else {
    addrBox.classList.add('hidden');
    addrBtn.classList.add('hidden');
  }
  renderSelectedServerIps();
}

async function startPublicTunnelForPort(port, overrideProvider = null) {
  const sel = document.getElementById('tunnel-provider-select');
  if (overrideProvider && sel && sel.value !== overrideProvider) {
    sel.value = overrideProvider;
    syncTunnelProviderInput();
  }
  const provider = (sel && sel.value) || 'playit';
  const relayHost = (document.getElementById('tunnel-relay-input')?.value || '').trim();
  if (provider === 'playit' && relayHost) {
    savePlayitIp(relayHost);
  }
  const label = provider === 'playit' ? 'Playit.gg (Static IP)' : (provider === 'bore' ? (relayHost || 'bore.pub') : 'Pinggy');
  toast(`Opening public address via ${label} for port ${port}...`);
  await invoke('start_tunnel', { localPort: port, provider, relayHost });
  state.tunnel.running = true;
  state.tunnel.provider = provider;
  renderTunnelUI();
}

async function startServerWithMode(sid, mode = 'local') {
  const srv = (state.data.servers || []).find((s) => s.id === sid);
  if (!srv) return;
  state.selectedServerId = sid;
  try {
    toast(`Starting "${srv.name}"${mode === 'local' ? ' (Local / LAN)' : ' + Public Address'}...`);
    await invoke('start_server', { serverId: sid });
    state.runningServerIds.add(sid);
    renderServersView();
    renderServerConsole();
    toast(`Server "${srv.name}" started!`, 'success');

    if (mode !== 'local') {
      const targetProvider = (mode === 'playit' || mode === 'pinggy' || mode === 'bore') ? mode : null;
      if (!state.tunnel.running || (targetProvider && state.tunnel.provider !== targetProvider)) {
        await startPublicTunnelForPort(srv.port, targetProvider);
      }
    }
  } catch (e) {
    toast(String(e), 'error');
  }
}

function appendTunnelLog(line) {
  const box = document.getElementById('tunnel-log-box');
  if (box.firstElementChild?.classList.contains('sub')) box.innerHTML = '';
  const div = document.createElement('div');
  div.className = 'log-line';
  div.textContent = line;
  box.appendChild(div);
  box.scrollTop = box.scrollHeight;
}

function renderServersView() {
  renderTunnelUI();
  const grid = document.getElementById('servers-grid');
  const servers = state.data.servers || [];

  const sBadge = document.getElementById('server-running-badge');
  sBadge.textContent = String(state.runningServerIds.size);
  sBadge.classList.toggle('hidden', state.runningServerIds.size === 0);

  if (!servers.length) {
    grid.innerHTML = `<div class="empty-state">
      <strong>No servers configured</strong>
      <p class="sub">Click "New Server" to spin up a portable Vanilla, Paper, Fabric, NeoForge, or Purpur server — start locally on LAN or go Public in 1 click.</p>
      <button class="btn btn-primary btn-sm" onclick="openCreateServerModal()">New Server</button>
    </div>`;
    return;
  }

  if (!state.selectedServerId || !servers.some((s) => s.id === state.selectedServerId)) {
    state.selectedServerId = servers[0].id;
  }

  grid.innerHTML = servers
    .map((s) => {
      const running = state.runningServerIds.has(s.id);
      const selected = s.id === state.selectedServerId;
      const addrLabel = state.tunnel.public_address || `${state.lanIp}:${s.port}`;
      const ramGb = s.memory_mb >= 1024 ? `${(s.memory_mb / 1024).toFixed(s.memory_mb % 1024 === 0 ? 0 : 1)} GB` : `${s.memory_mb} MB`;
      return `<div class="server-card ${selected ? 'selected' : ''}" data-srv-card="${s.id}">
        <div class="inst-head">
          <div class="inst-emblem">${EMBLEM_SVGS.pack}</div>
          <div class="inst-meta">
            <div class="inst-name">${escapeHtml(s.name)}</div>
            <div class="inst-tags">
              ${loaderBadgeHtml(s.software)}
              <span class="tag">${escapeHtml(s.mc_version)}</span>
              <span class="tag">${ramGb}</span>
              ${running ? '<span class="tag live">Online</span>' : ''}
            </div>
          </div>
        </div>
        <div class="srv-card-ip" title="Click to copy address: ${escapeHtml(addrLabel)}" data-copy-card-ip="${escapeHtml(addrLabel)}">
          <span>${escapeHtml(addrLabel)}</span>
          <small style="color:var(--text-muted);flex-shrink:0">Copy</small>
        </div>
        <div class="srv-card-foot">
          <div class="btn-row">
            <button class="btn btn-ghost btn-xs" data-srv-dir="${s.id}">Folder</button>
            <button class="btn btn-ghost btn-xs" data-srv-del="${s.id}">Delete</button>
          </div>
          <div class="btn-row">
            ${
              running
                ? `<button class="btn btn-danger btn-xs" data-srv-stop="${s.id}">Stop</button>`
                : `<button class="btn btn-secondary btn-xs" data-srv-start-local="${s.id}" title="Start on localhost & LAN Wi-Fi only">Start Local</button>
                   <button class="btn btn-primary btn-xs" data-srv-start-public="${s.id}" title="Start server and open Public Address automatically">Start Public</button>`
            }
          </div>
        </div>
      </div>`;
    })
    .join('');

  grid.querySelectorAll('[data-copy-card-ip]').forEach((el) => {
    el.addEventListener('click', (e) => {
      e.stopPropagation();
      const ip = el.dataset.copyCardIp;
      copyTextToClipboard(ip, `Copied ${ip}`);
    });
  });

  grid.querySelectorAll('[data-srv-card]').forEach((card) => {
    card.addEventListener('click', (e) => {
      if (e.target.closest('button') || e.target.closest('[data-copy-card-ip]')) return;
      state.selectedServerId = card.dataset.srvCard;
      renderServersView();
      renderServerConsole();
      loadServerKnownPlayers(state.selectedServerId);
    });
  });

  grid.querySelectorAll('[data-srv-stop]').forEach((b) => {
    b.addEventListener('click', async () => {
      const sid = b.dataset.srvStop;
      state.selectedServerId = sid;
      await invoke('stop_server', { serverId: sid, force: false });
      toast('Sent graceful stop command to server');
    });
  });

  grid.querySelectorAll('[data-srv-start-local]').forEach((b) => {
    b.addEventListener('click', () => startServerWithMode(b.dataset.srvStartLocal, 'local'));
  });

  grid.querySelectorAll('[data-srv-start-public]').forEach((b) => {
    b.addEventListener('click', () => startServerWithMode(b.dataset.srvStartPublic, 'public'));
  });

  grid.querySelectorAll('[data-srv-dir]').forEach((b) => {
    b.addEventListener('click', () => invoke('open_server_folder', { serverId: b.dataset.srvDir }));
  });

  grid.querySelectorAll('[data-srv-del]').forEach((b) => {
    b.addEventListener('click', async () => {
      const sid = b.dataset.srvDel;
      if (state.runningServerIds.has(sid)) {
        toast('Stop the server before deleting it.', 'error');
        return;
      }
      await invoke('delete_server', { serverId: sid });
      await bootstrap();
      renderServersView();
      toast('Server deleted');
    });
  });

  renderServerConsole();
  refreshServerAddonsPanel();
  if (state.selectedServerId) loadServerKnownPlayers(state.selectedServerId);
}

function renderSelectedServerIps() {
  const strip = document.getElementById('srv-ip-strip');
  const srv = (state.data.servers || []).find((s) => s.id === state.selectedServerId);
  if (!srv) {
    strip.classList.add('hidden');
    return;
  }
  strip.classList.remove('hidden');
  const localAddr = `localhost:${srv.port}`;
  const lanAddr = `${state.lanIp}:${srv.port}`;
  const pubAddr = state.tunnel.public_address;

  strip.innerHTML = `
    <button class="ip-chip" data-copy-ip="${escapeHtml(localAddr)}" title="Click to copy local IP">
      <span>Local</span> ${escapeHtml(localAddr)}
    </button>
    <button class="ip-chip" data-copy-ip="${escapeHtml(lanAddr)}" title="Click to copy LAN IP">
      <span>LAN</span> ${escapeHtml(lanAddr)}
    </button>
    ${
      pubAddr
        ? `<button class="ip-chip public" data-copy-ip="${escapeHtml(pubAddr)}" title="Click to copy public address">
            <span>Public</span> ${escapeHtml(pubAddr)}
          </button>`
        : `<span class="ip-chip"><span>Public</span> Click "Get Public Address" above</span>`
    }
  `;
  strip.querySelectorAll('[data-copy-ip]').forEach((b) => {
    b.addEventListener('click', () => {
      copyTextToClipboard(b.dataset.copyIp, `Copied ${b.dataset.copyIp}`);
    });
  });
}

async function refreshServerAddonsPanel() {
  const panel = document.getElementById('fabric-server-mods-panel');
  const srv = (state.data.servers || []).find((s) => s.id === state.selectedServerId);
  if (!srv || srv.software === 'vanilla') {
    panel.classList.add('hidden');
    return;
  }
  panel.classList.remove('hidden');

  const isModServer = srv.software === 'fabric' || srv.software === 'neoforge';
  const kindLabel = isModServer ? 'Mods' : 'Plugins';
  const swCap = srv.software === 'neoforge' ? 'NeoForge' : (srv.software.charAt(0).toUpperCase() + srv.software.slice(1));
  const titleEl = document.getElementById('srv-addons-title');
  const subEl = document.getElementById('srv-addons-sub');
  if (titleEl) titleEl.textContent = `${swCap} Server ${kindLabel} (${srv.mc_version})`;
  if (subEl) {
    subEl.textContent = isModServer
      ? `Separate from client mods — installs into servers/${srv.name}/mods/ (server-compatible ${swCap} mods only).`
      : `Separate from client mods — installs into servers/${srv.name}/plugins/ (${swCap}/Paper plugins from Modrinth).`;
  }

  const installed = await invoke('list_server_mods', { serverId: srv.id });
  const listEl = document.getElementById('srv-mods-list');
  if (!installed.length) {
    listEl.innerHTML = `<p class="sub">No server ${kindLabel.toLowerCase()} installed yet. Switch to "Discover on Modrinth" to browse server-compatible ${kindLabel.toLowerCase()}, or click "+ Load Local .jar".</p>`;
  } else {
    listEl.innerHTML = installed
      .map((m) => {
        const lbadges = (m.loaders || []).length
          ? m.loaders.map((l) => loaderBadgeHtml(l)).join('')
          : '<span class="tag">Unknown</span>';
        const mismatch = isLoaderMismatch(m.loaders, srv.software)
          ? `<span class="tag loader-mismatch" title="This file does not match ${swCap}">Wrong Loader</span>`
          : '';
        const displayName = m.mod_name && m.mod_name !== m.filename ? m.mod_name : m.filename;
        return `<div class="list-item">
          <div style="min-width:0">
            <div class="mod-item-title-row">
              <strong style="opacity:${m.enabled ? 1 : 0.45}">${escapeHtml(displayName)}</strong>
              ${lbadges}
              ${mismatch}
            </div>
            <div class="mono">${escapeHtml(m.filename)} · ${formatBytes(m.size_bytes)} · server/${isModServer ? 'mods' : 'plugins'}</div>
          </div>
          <div class="btn-row">
            <button class="btn btn-secondary btn-xs" data-srv-toggle-mod="${escapeHtml(m.filename)}">${m.enabled ? 'Disable' : 'Enable'}</button>
            <button class="btn btn-danger btn-xs" data-srv-del-mod="${escapeHtml(m.filename)}">Remove</button>
          </div>
        </div>`;
      })
      .join('');

    listEl.querySelectorAll('[data-srv-toggle-mod]').forEach((b) => {
      b.addEventListener('click', async () => {
        await invoke('toggle_server_mod', { serverId: srv.id, filename: b.dataset.srvToggleMod });
        await refreshServerAddonsPanel();
      });
    });
    listEl.querySelectorAll('[data-srv-del-mod]').forEach((b) => {
      b.addEventListener('click', async () => {
        await invoke('delete_server_mod', { serverId: srv.id, filename: b.dataset.srvDelMod });
        await refreshServerAddonsPanel();
        toast(`Removed server ${isModServer ? 'mod' : 'plugin'}`);
      });
    });
  }

  const srvKey = `${srv.id}:${srv.software}:${srv.mc_version}`;
  if (state.srvModTab === 'discover' && state.srvMrLoadedForKey !== srvKey && !state.srvMrLoading) {
    await searchServerModrinth(true);
  }
}

async function searchServerModrinth(reset = true) {
  const srv = (state.data.servers || []).find((s) => s.id === state.selectedServerId);
  const box = document.getElementById('srv-modrinth-results');
  const scrollWrap = document.getElementById('srv-modrinth-scroll');
  const countEl = document.getElementById('srv-modrinth-count');
  const loadingMore = document.getElementById('srv-modrinth-loading-more');
  if (!srv || srv.software === 'vanilla' || !box) return;
  if (state.srvMrLoading) return;
  if (!reset && state.srvMrHits.length >= state.srvMrTotal) return;

  state.srvMrLoading = true;
  const SRV_PAGE_SIZE = 18;
  const query = (document.getElementById('srv-modrinth-query')?.value || '').trim();
  const index = document.getElementById('srv-modrinth-sort')?.value || 'downloads';
  const kindLabel = (srv.software === 'fabric' || srv.software === 'neoforge') ? 'mods' : 'plugins';

  if (reset) {
    state.srvMrHits = [];
    state.srvMrOffset = 0;
    state.srvMrTotal = 0;
    if (scrollWrap) scrollWrap.scrollTop = 0;
    box.innerHTML = `<p class="sub">Searching Modrinth for ${escapeHtml(srv.software)} ${escapeHtml(srv.mc_version)} server ${kindLabel}...</p>`;
    if (loadingMore) loadingMore.classList.add('hidden');
  } else {
    if (loadingMore) loadingMore.classList.remove('hidden');
  }

  try {
    const res = await invoke('search_server_modrinth', {
      serverId: srv.id,
      query,
      index,
      offset: state.srvMrOffset,
      limit: SRV_PAGE_SIZE,
    });
    state.srvMrLoadedForKey = `${srv.id}:${srv.software}:${srv.mc_version}`;
    const hits = res.hits || [];
    if (reset) box.innerHTML = '';
    state.srvMrTotal = res.total_hits || 0;
    state.srvMrOffset += hits.length;
    state.srvMrHits.push(...hits);

    if (countEl) {
      countEl.textContent = `Showing ${state.srvMrHits.length.toLocaleString()} of ${state.srvMrTotal.toLocaleString()} ${srv.software} ${srv.mc_version} server ${kindLabel} · scroll down for more`;
    }

    if (!state.srvMrHits.length) {
      box.innerHTML = `<p class="sub">No matching server ${kindLabel} found for ${escapeHtml(srv.software)} ${escapeHtml(srv.mc_version)}.</p>`;
      return;
    }

    const frag = document.createDocumentFragment();
    for (const h of hits) {
      const row = document.createElement('div');
      row.className = 'list-item';
      const hitLoaders = extractLoadersFromCategories(h.categories);
      const badgeHtml = hitLoaders.length
        ? hitLoaders.slice(0, 2).map((l) => loaderBadgeHtml(l)).join('')
        : loaderBadgeHtml(srv.software);
      row.innerHTML = `
        <div style="display:flex;align-items:center;gap:10px;min-width:0;flex:1">
          ${
            h.icon_url
              ? `<img src="${escapeHtml(h.icon_url)}" alt="" style="width:34px;height:34px;border-radius:7px;object-fit:cover;flex-shrink:0" loading="lazy" />`
              : `<div class="mr-icon" style="width:34px;height:34px;flex-shrink:0">${EMBLEM_SVGS.pack}</div>`
          }
          <div style="min-width:0;flex:1">
            <div class="mod-item-title-row">
              <strong>${escapeHtml(h.title)}</strong>
              ${badgeHtml}
              <span class="sub">${formatNumber(h.downloads)} DLs · ${escapeHtml(h.author)}</span>
            </div>
            <div class="sub" style="white-space:nowrap;overflow:hidden;text-overflow:ellipsis">${escapeHtml(h.description || '')}</div>
          </div>
        </div>
        <button class="btn btn-primary btn-xs" data-srv-mr-install="${escapeHtml(h.project_id)}" data-srv-mr-title="${escapeHtml(h.title)}">Install</button>
      `;
      const btn = row.querySelector('[data-srv-mr-install]');
      btn.addEventListener('click', async () => {
        const pid = btn.dataset.srvMrInstall;
        const ptitle = btn.dataset.srvMrTitle;
        btn.disabled = true;
        btn.textContent = 'Installing...';
        try {
          const r = await invoke('install_server_modrinth_mod', {
            serverId: srv.id,
            projectId: pid,
            projectTitle: ptitle,
          });
          btn.textContent = 'Installed';
          const deps = r.dependencies || [];
          toast(
            `Installed "${ptitle}" into server/${r.folder}${deps.length ? ` (+${deps.length} dep${deps.length > 1 ? 's' : ''})` : ''}`,
            'success'
          );
          await refreshServerAddonsPanel();
        } catch (e) {
          toast(String(e), 'error');
          btn.disabled = false;
          btn.textContent = 'Install';
        }
      });
      frag.appendChild(row);
    }
    box.appendChild(frag);
  } catch (e) {
    if (reset) {
      box.innerHTML = `<p class="sub">Failed searching Modrinth: ${escapeHtml(String(e))}</p>`;
    } else {
      toast(String(e), 'error');
    }
  } finally {
    if (loadingMore) loadingMore.classList.add('hidden');
    state.srvMrLoading = false;
  }
}

/* ---------- Server Players Tracking & Terminal Autocomplete ---------- */
const MC_SERVER_COMMANDS = [
  { cmd: 'op', desc: 'Grant operator', arg: 'player' },
  { cmd: 'deop', desc: 'Revoke operator', arg: 'player' },
  { cmd: 'gamemode', desc: 'Set game mode', subs: ['survival', 'creative', 'adventure', 'spectator'], arg2: 'player' },
  { cmd: 'tp', desc: 'Teleport player', arg: 'player', arg2: 'player' },
  { cmd: 'give', desc: 'Give item to player', arg: 'player' },
  { cmd: 'kick', desc: 'Kick player', arg: 'player' },
  { cmd: 'ban', desc: 'Ban player', arg: 'player' },
  { cmd: 'pardon', desc: 'Unban player', arg: 'player' },
  { cmd: 'whitelist', desc: 'Manage whitelist', subs: ['add', 'remove', 'on', 'off', 'list', 'reload'], arg2: 'player' },
  { cmd: 'say', desc: 'Broadcast message' },
  { cmd: 'tell', desc: 'Whisper player', arg: 'player' },
  { cmd: 'kill', desc: 'Kill player/entity', arg: 'player' },
  { cmd: 'clear', desc: 'Clear inventory', arg: 'player' },
  { cmd: 'effect', desc: 'Manage status effects', subs: ['give', 'clear'], arg2: 'player' },
  { cmd: 'xp', desc: 'Give/set experience', subs: ['add', 'set', 'query'], arg2: 'player' },
  { cmd: 'time', desc: 'Change world time', subs: ['set', 'add', 'query'], subs2: ['day', 'noon', 'night', 'midnight'] },
  { cmd: 'weather', desc: 'Change weather', subs: ['clear', 'rain', 'thunder'] },
  { cmd: 'difficulty', desc: 'Set difficulty', subs: ['peaceful', 'easy', 'normal', 'hard'] },
  { cmd: 'gamerule', desc: 'Change game rule', subs: ['keepInventory', 'doDaylightCycle', 'doMobSpawning', 'doWeatherCycle', 'pvp', 'fallDamage'] },
  { cmd: 'spawnpoint', desc: 'Set player spawn', arg: 'player' },
  { cmd: 'setworldspawn', desc: 'Set world spawn' },
  { cmd: 'seed', desc: 'Show world seed' },
  { cmd: 'list', desc: 'List online players' },
  { cmd: 'save-all', desc: 'Save world now' },
  { cmd: 'stop', desc: 'Stop server safely' },
];

function trackServerPlayersFromLog(serverId, line) {
  if (!state.serverOnlinePlayers[serverId]) state.serverOnlinePlayers[serverId] = new Set();
  if (!state.serverKnownPlayers[serverId]) state.serverKnownPlayers[serverId] = new Set();

  let changed = false;
  // Standard Minecraft / Paper / Fabric / NeoForge join/leave & UUID log lines
  const joinMatch = line.match(/:\s*([A-Za-z0-9_]{2,20})\s+joined the game\b/);
  if (joinMatch) {
    state.serverOnlinePlayers[serverId].add(joinMatch[1]);
    state.serverKnownPlayers[serverId].add(joinMatch[1]);
    changed = true;
  }
  const leftMatch = line.match(/:\s*([A-Za-z0-9_]{2,20})\s+left the game\b/);
  if (leftMatch) {
    state.serverOnlinePlayers[serverId].delete(leftMatch[1]);
    state.serverKnownPlayers[serverId].add(leftMatch[1]);
    changed = true;
  }
  const uuidMatch = line.match(/UUID of player\s+([A-Za-z0-9_]{2,20})\s+is\b/);
  if (uuidMatch) {
    state.serverKnownPlayers[serverId].add(uuidMatch[1]);
  }
  if (changed && state.selectedServerId === serverId) {
    renderOnlinePlayersStrip();
  }
}

async function loadServerKnownPlayers(serverId) {
  if (!serverId) return;
  try {
    const names = await invoke('list_server_players', { serverId });
    if (!state.serverKnownPlayers[serverId]) state.serverKnownPlayers[serverId] = new Set();
    for (const n of names || []) {
      if (n) state.serverKnownPlayers[serverId].add(n);
    }
  } catch {}
}

function getAutocompletePlayerCandidates(serverId) {
  const online = state.serverOnlinePlayers[serverId] || new Set();
  const known = state.serverKnownPlayers[serverId] || new Set();
  const seen = new Set();
  const out = [];
  for (const name of online) {
    const low = name.toLowerCase();
    if (!seen.has(low)) { seen.add(low); out.push({ value: name, online: true }); }
  }
  for (const name of known) {
    const low = name.toLowerCase();
    if (!seen.has(low)) { seen.add(low); out.push({ value: name, online: false }); }
  }
  for (const acc of state.data.accounts || []) {
    if (acc.username && !seen.has(acc.username.toLowerCase())) {
      seen.add(acc.username.toLowerCase());
      out.push({ value: acc.username, online: false });
    }
  }
  return out;
}

function renderOnlinePlayersStrip() {
  const strip = document.getElementById('srv-online-players');
  if (!strip) return;
  const sid = state.selectedServerId;
  const online = sid ? Array.from(state.serverOnlinePlayers[sid] || []) : [];
  if (!online.length) {
    strip.classList.add('hidden');
    strip.innerHTML = '';
    return;
  }
  strip.classList.remove('hidden');
  strip.innerHTML = `<span class="sub">Online (${online.length}):</span>` + online
    .map((p) => `<button class="player-chip" data-insert-player="${escapeHtml(p)}" title="Click to insert ${escapeHtml(p)} into command"><span class="player-dot"></span>${escapeHtml(p)}</button>`)
    .join('');
  strip.querySelectorAll('[data-insert-player]').forEach((b) => {
    b.addEventListener('click', () => {
      const inp = document.getElementById('srv-cmd-input');
      const name = b.dataset.insertPlayer;
      const cur = inp.value;
      inp.value = cur.trim().length ? (cur.endsWith(' ') ? cur + name + ' ' : cur + ' ' + name + ' ') : `op ${name}`;
      inp.focus();
      updateSrvCmdAutocomplete();
    });
  });
}

function computeServerCmdSuggestions(rawValue) {
  const sid = state.selectedServerId;
  if (!sid) return [];
  const leadingSlash = rawValue.startsWith('/') ? '/' : '';
  const body = leadingSlash ? rawValue.slice(1) : rawValue;
  const endsWithSpace = /\s$/.test(body);
  const parts = body.trim().length ? body.trim().split(/\s+/) : [];

  if (parts.length === 0) return [];

  // Completing command name (1st token, no trailing space)
  if (parts.length === 1 && !endsWithSpace) {
    const q = parts[0].toLowerCase();
    return MC_SERVER_COMMANDS
      .filter((c) => c.cmd.startsWith(q))
      .slice(0, 8)
      .map((c) => ({
        label: leadingSlash + c.cmd,
        meta: c.desc,
        online: false,
        replaceText: leadingSlash + c.cmd + ' ',
      }));
  }

  const cmdName = parts[0].toLowerCase();
  const spec = MC_SERVER_COMMANDS.find((c) => c.cmd === cmdName);
  const argIdx = endsWithSpace ? parts.length : parts.length - 1; // 1 = first arg, 2 = second arg...
  const prefixTokens = endsWithSpace ? parts : parts.slice(0, -1);
  const currentFrag = endsWithSpace ? '' : parts[parts.length - 1].toLowerCase();
  const baseStr = leadingSlash + prefixTokens.join(' ') + ' ';

  const makePlayerMatches = () => {
    const players = getAutocompletePlayerCandidates(sid);
    return players
      .filter((p) => !currentFrag || p.value.toLowerCase().startsWith(currentFrag))
      .slice(0, 8)
      .map((p) => ({
        label: p.value,
        meta: p.online ? 'Online' : 'Player',
        online: p.online,
        replaceText: baseStr + p.value + ' ',
      }));
  };

  if (argIdx === 1) {
    if (spec?.subs) {
      const subMatches = spec.subs
        .filter((s) => !currentFrag || s.toLowerCase().startsWith(currentFrag))
        .slice(0, 8)
        .map((s) => ({
          label: s,
          meta: cmdName,
          online: false,
          replaceText: baseStr + s + ' ',
        }));
      if (subMatches.length) return subMatches;
    }
    // Always offer players for player-target commands OR any unknown command's argument
    if (!spec || spec.arg === 'player') {
      return makePlayerMatches();
    }
  } else if (argIdx === 2) {
    if (spec?.subs2) {
      const sub2 = spec.subs2
        .filter((s) => !currentFrag || s.toLowerCase().startsWith(currentFrag))
        .map((s) => ({
          label: s,
          meta: cmdName,
          online: false,
          replaceText: baseStr + s,
        }));
      if (sub2.length) return sub2;
    }
    if (!spec || spec.arg2 === 'player' || spec.arg === 'player') {
      return makePlayerMatches();
    }
  } else {
    // 3rd+ arg: still allow player name autocomplete (e.g. /tp A B, /give A ..., etc.)
    return makePlayerMatches();
  }
  return [];
}

function hideSrvCmdAutocomplete() {
  const box = document.getElementById('srv-cmd-autocomplete');
  if (box) box.classList.add('hidden');
  state.srvAcItems = [];
  state.srvAcIndex = 0;
}

function applySrvCmdSuggestion(idx) {
  const item = state.srvAcItems[idx];
  const inp = document.getElementById('srv-cmd-input');
  if (!item || !inp) return;
  inp.value = item.replaceText;
  inp.focus();
  updateSrvCmdAutocomplete();
}

function renderSrvCmdAutocomplete() {
  const box = document.getElementById('srv-cmd-autocomplete');
  if (!box) return;
  if (!state.srvAcItems.length) {
    box.classList.add('hidden');
    return;
  }
  box.classList.remove('hidden');
  box.innerHTML =
    state.srvAcItems
      .map(
        (it, i) => `<button type="button" class="cmd-ac-item ${i === state.srvAcIndex ? 'active' : ''}" data-ac-idx="${i}">
          <span>${escapeHtml(it.label)}</span>
          <span class="cmd-ac-meta">${it.online ? '<span class="player-dot"></span>' : ''}${escapeHtml(it.meta || '')}</span>
        </button>`
      )
      .join('') +
    `<div class="cmd-ac-hint">Tab to complete · ↑↓ navigate · Esc close</div>`;

  box.querySelectorAll('[data-ac-idx]').forEach((b) => {
    b.addEventListener('mousedown', (e) => {
      e.preventDefault();
      applySrvCmdSuggestion(parseInt(b.dataset.acIdx, 10));
    });
  });
}

function updateSrvCmdAutocomplete() {
  const inp = document.getElementById('srv-cmd-input');
  if (!inp) return;
  state.srvAcItems = computeServerCmdSuggestions(inp.value);
  state.srvAcIndex = 0;
  renderSrvCmdAutocomplete();
}

function renderServerConsole() {
  const srv = (state.data.servers || []).find((s) => s.id === state.selectedServerId);
  document.getElementById('srv-console-title').textContent = srv
    ? `Console · ${srv.name}`
    : 'Server Console';
  renderSelectedServerIps();
  renderOnlinePlayersStrip();
  const box = document.getElementById('srv-console-output');
  const lines = (srv && state.serverLogs[srv.id]) || [];
  if (!lines.length) {
    box.innerHTML = '<div class="console-empty">Start the server to view logs and send commands.</div>';
    return;
  }
  box.innerHTML = lines
    .map((l) => `<div class="log-line ${l.stream}">${escapeHtml(l.line)}</div>`)
    .join('');
  box.scrollTop = box.scrollHeight;
}

async function openCreateServerModal() {
  openModal('modal-create-server');
  selectedServerSoftware = 'paper';
  selectedServerAccess = 'local';
  setSegmented('#cs-software-seg', 'paper');
  setSegmented('#cs-access-seg', 'local');
  document.getElementById('cs-name').value = '';
  await loadServerVersions();
}

async function loadServerVersions() {
  const sel = document.getElementById('cs-mc-version');
  sel.innerHTML = '<option>Loading...</option>';
  try {
    const list = await invoke('fetch_server_versions', { software: selectedServerSoftware });
    sel.innerHTML = list.slice(0, 60).map((v) => `<option value="${v}">${v}</option>`).join('');
    syncServerNamePlaceholder();
  } catch (e) {
    sel.innerHTML = '<option value="1.21.4">1.21.4</option>';
    syncServerNamePlaceholder();
    toast(String(e), 'error');
  }
}

function syncServerNamePlaceholder() {
  const v = document.getElementById('cs-mc-version').value || '1.21.4';
  const label = selectedServerSoftware === 'neoforge'
    ? 'NeoForge'
    : (selectedServerSoftware.charAt(0).toUpperCase() + selectedServerSoftware.slice(1));
  document.getElementById('cs-name').placeholder = `${label} ${v}`;
}

/* ---------- Java & Console ---------- */
async function refreshJavaList() {
  const el = document.getElementById('java-list');
  el.innerHTML = '<p class="sub">Scanning runtimes...</p>';
  const javas = await invoke('detect_java');
  if (!javas.length) {
    el.innerHTML = '<p class="sub">No local Java found. Tarn will auto-download portable Temurin JRE when needed.</p>';
    return;
  }
  el.innerHTML = javas
    .map(
      (j) => `<div class="list-item">
        <div>
          <strong>Java ${j.major} · ${escapeHtml(j.vendor)} (${escapeHtml(j.version)}) ${j.portable ? '<span class="tag live">Portable</span>' : ''}</strong>
          <div class="mono">${escapeHtml(j.path)}</div>
        </div>
        <button class="btn btn-secondary btn-xs" data-pick-java="${escapeHtml(j.path)}">Use</button>
      </div>`
    )
    .join('');

  el.querySelectorAll('[data-pick-java]').forEach((b) => {
    b.addEventListener('click', () => {
      state.data.settings.default_java_path = b.dataset.pickJava;
      document.getElementById('default-java-input').value = b.dataset.pickJava;
      persistSettings();
      toast('Selected custom Java runtime', 'success');
    });
  });
}

function appendLog(stream, line) {
  const box = document.getElementById('console-output');
  const empty = box.querySelector('.console-empty');
  if (empty) empty.remove();
  state.logs.push(line);
  if (state.logs.length > 900) {
    state.logs.shift();
    if (box.firstChild) box.firstChild.remove();
  }
  const div = document.createElement('div');
  div.className = `log-line ${stream}`;
  div.textContent = line;
  box.appendChild(div);
  box.scrollTop = box.scrollHeight;
}

/* ---------- Modals ---------- */
function openModal(id) { document.getElementById(id).classList.remove('hidden'); }
function closeModal(id) {
  document.getElementById(id).classList.add('hidden');
  if (id === 'modal-add-account' && state.msaPollTimer) {
    clearInterval(state.msaPollTimer);
    state.msaPollTimer = null;
  }
  if (id === 'modal-skin-changer') {
    skinViewer.stopLoop();
  }
}
function switchModalTab(tabsSel, modalSel, tabKey) {
  document.querySelectorAll(`${tabsSel} button`).forEach((b) => b.classList.toggle('active', b.dataset.tab === tabKey));
  document.querySelectorAll(`${modalSel} [id*="-tab-"]`).forEach((pane) => {
    pane.classList.toggle('hidden', !pane.id.endsWith(`-tab-${tabKey}`));
  });
}

/* ---------- Events ---------- */
function wireEvents() {
  document.querySelectorAll('.nav-item').forEach((b) => b.addEventListener('click', () => switchView(b.dataset.view)));
  document.getElementById('titlebar-account-btn').addEventListener('click', () => switchView('accounts'));

  document.querySelectorAll('[data-close-modal]').forEach((b) => b.addEventListener('click', () => closeModal(b.dataset.closeModal)));
  document.querySelectorAll('.modal-backdrop').forEach((bd) => {
    bd.addEventListener('click', (e) => { if (e.target === bd) closeModal(bd.id); });
  });

  // Instances
  document.getElementById('new-instance-btn').addEventListener('click', openCreateInstanceModal);
  document.getElementById('instance-search').addEventListener('input', (e) => { state.searchQuery = e.target.value; renderInstances(); });
  document.querySelectorAll('#loader-filter-chips .tab-pill').forEach((c) => {
    c.addEventListener('click', () => {
      state.loaderFilter = c.dataset.loader;
      document.querySelectorAll('#loader-filter-chips .tab-pill').forEach((x) => x.classList.toggle('active', x === c));
      renderInstances();
    });
  });

  // Create Instance
  document.getElementById('ci-snapshots').addEventListener('change', loadMcVersionsSelect);
  document.getElementById('ci-mc-version').addEventListener('change', () => {
    syncDefaultNamePlaceholder();
    loadLoaderVersionsSelect();
  });
  document.querySelectorAll('#ci-loader-seg button').forEach((b) => {
    b.addEventListener('click', () => {
      selectedCreateLoader = b.dataset.val;
      setSegmented('#ci-loader-seg', selectedCreateLoader);
      loadLoaderVersionsSelect();
    });
  });
  document.getElementById('ci-submit-btn').addEventListener('click', async () => {
    const mcVersion = document.getElementById('ci-mc-version').value;
    const name = document.getElementById('ci-name').value.trim() || mcVersion;
    const loaderVersion = selectedCreateLoader === 'vanilla' ? null : (document.getElementById('ci-loader-version').value || null);
    const group = document.getElementById('ci-group').value.trim();

    try {
      const inst = await invoke('create_instance', {
        name,
        mcVersion,
        loader: selectedCreateLoader,
        loaderVersion,
        icon: selectedCreateIcon,
        group,
        memoryMb: null,
      });
      state.data.instances.unshift(inst);
      state.selectedInstanceId = inst.id;
      renderInstances();
      closeModal('modal-create-instance');
      toast(`Created "${inst.name}" (${inst.loader})`, 'success');
    } catch (e) {
      toast(String(e), 'error');
    }
  });

  // Shared Mod Library & Local .jar Importer
  document.getElementById('open-mod-lib-dir-btn').addEventListener('click', () => invoke('open_mod_library_dir'));
  document.getElementById('shared-mod-search').addEventListener('input', (e) => {
    state.sharedModQuery = e.target.value;
    renderSharedModsGrid();
  });
  document.querySelectorAll('#shared-mod-loader-chips .tab-pill').forEach((b) => {
    b.addEventListener('click', () => {
      state.sharedModLoaderFilter = b.dataset.mloader;
      document.querySelectorAll('#shared-mod-loader-chips .tab-pill').forEach((x) => x.classList.toggle('active', x === b));
      renderSharedModsGrid();
    });
  });
  document.getElementById('library-instance-select').addEventListener('change', refreshSharedModsView);
  document.getElementById('import-local-mods-btn').addEventListener('click', async () => {
    const targetId = document.getElementById('library-instance-select').value || null;
    try {
      const added = await invoke('import_local_mods', { applyInstanceId: targetId });
      if (added.length) {
        await bootstrap();
        await refreshSharedModsView();
        toast(`Imported ${added.length} local mod${added.length > 1 ? 's' : ''}${targetId ? ' & applied to instance' : ''}`, 'success');
      }
    } catch (e) {
      toast(String(e), 'error');
    }
  });

  document.getElementById('ci-upload-icon-btn').addEventListener('click', async () => {
    try {
      const res = await invoke('import_instance_icon');
      if (res && res.icon_key && res.data_uri) {
        state.customIconUris[res.icon_key] = res.data_uri;
        selectedCreateIcon = res.icon_key;
        renderIconPicker('ci-icon-picker', selectedCreateIcon, (k) => { selectedCreateIcon = k; });
        toast('Custom icon selected', 'success');
      }
    } catch (e) { toast(String(e), 'error'); }
  });

  // Instance Detail modal
  document.querySelectorAll('#id-tabs button').forEach((b) => {
    b.addEventListener('click', () => switchModalTab('#id-tabs', '#modal-instance-detail', b.dataset.tab));
  });
  document.getElementById('id-snapshots').addEventListener('change', async () => {
    const cur = document.getElementById('id-mc-version').value;
    await loadEditMcVersionsSelect(cur);
    await loadEditLoaderVersionsSelect();
  });
  document.getElementById('id-mc-version').addEventListener('change', () => {
    loadEditLoaderVersionsSelect();
  });
  document.querySelectorAll('#id-loader-seg button').forEach((b) => {
    b.addEventListener('click', () => {
      selectedEditLoader = b.dataset.val;
      setSegmented('#id-loader-seg', selectedEditLoader);
      loadEditLoaderVersionsSelect();
    });
  });
  document.getElementById('id-upload-icon-btn').addEventListener('click', async () => {
    try {
      const res = await invoke('import_instance_icon');
      if (res && res.icon_key && res.data_uri) {
        state.customIconUris[res.icon_key] = res.data_uri;
        selectedEditIcon = res.icon_key;
        renderIconPicker('id-icon-picker', selectedEditIcon, (k) => { selectedEditIcon = k; });
        toast('Custom icon selected', 'success');
      }
    } catch (e) { toast(String(e), 'error'); }
  });
  document.getElementById('id-import-local-btn').addEventListener('click', async () => {
    if (!state.editingInstanceId) return;
    try {
      const added = await invoke('import_local_mods', { applyInstanceId: state.editingInstanceId });
      if (added.length) {
        await bootstrap();
        await refreshInstanceMods(state.editingInstanceId);
        toast(`Loaded ${added.length} local mod${added.length > 1 ? 's' : ''}`, 'success');
      }
    } catch (e) {
      toast(String(e), 'error');
    }
  });
  document.getElementById('id-ram-range').addEventListener('input', (e) => {
    const v = Number(e.target.value);
    document.getElementById('id-ram-val').textContent = v ? `${v} MB` : 'Default';
  });
  document.getElementById('id-save-btn').addEventListener('click', async () => {
    const inst = state.data.instances.find((i) => i.id === state.editingInstanceId);
    if (!inst) return;
    const ram = Number(document.getElementById('id-ram-range').value);
    const mcVersion = document.getElementById('id-mc-version').value || inst.mc_version;
    const loader = selectedEditLoader || inst.loader;
    const loaderVersion = loader === 'vanilla' ? null : (document.getElementById('id-loader-version').value || null);
    const updated = {
      ...inst,
      name: document.getElementById('id-name').value.trim() || mcVersion,
      group: document.getElementById('id-group').value.trim(),
      mc_version: mcVersion,
      loader,
      loader_version: loaderVersion,
      icon: selectedEditIcon || inst.icon || 'block',
      memory_mb: ram > 0 ? ram : null,
      jvm_args: document.getElementById('id-jvm-args').value.trim() || null,
      notes: document.getElementById('id-notes').value,
    };
    const saved = await invoke('update_instance', { instance: updated });
    const idx = state.data.instances.findIndex((i) => i.id === saved.id);
    if (idx >= 0) state.data.instances[idx] = saved;
    renderInstances();
    closeModal('modal-instance-detail');
    toast(`Saved "${saved.name}" (${saved.mc_version} · ${loaderLabel(saved.loader)})`, 'success');
  });
  document.getElementById('id-delete-btn').addEventListener('click', async () => {
    if (!state.editingInstanceId) return;
    await invoke('delete_instance', { instanceId: state.editingInstanceId });
    state.data.instances = state.data.instances.filter((i) => i.id !== state.editingInstanceId);
    if (state.selectedInstanceId === state.editingInstanceId) {
      state.selectedInstanceId = state.data.instances[0]?.id || null;
    }
    renderInstances();
    closeModal('modal-instance-detail');
    toast('Instance deleted');
  });
  document.getElementById('id-open-dir-btn').addEventListener('click', () => invoke('open_instance_folder', { instanceId: state.editingInstanceId, subfolder: null }));
  document.getElementById('id-open-mods-btn').addEventListener('click', () => invoke('open_instance_folder', { instanceId: state.editingInstanceId, subfolder: 'mods' }));
  document.getElementById('id-open-shots-btn').addEventListener('click', () => invoke('open_instance_folder', { instanceId: state.editingInstanceId, subfolder: 'screenshots' }));

  // Modrinth Discover
  document.getElementById('modrinth-search-btn').addEventListener('click', () => searchModrinth(true));
  document.getElementById('modrinth-query').addEventListener('keydown', (e) => { if (e.key === 'Enter') searchModrinth(true); });
  document.getElementById('modrinth-sort').addEventListener('change', (e) => { state.mrSort = e.target.value; searchModrinth(true); });
  document.getElementById('discover-instance-select').addEventListener('change', () => { if (state.mrInitialized) searchModrinth(true); });
  document.getElementById('discover-direct-apply').addEventListener('change', () => {
    const direct = document.getElementById('discover-direct-apply').checked;
    document.querySelectorAll('#modrinth-results [data-mr-type="mod"]').forEach((b) => {
      if (!b.disabled) b.textContent = direct ? 'Install & Apply' : 'Save to Library';
    });
  });
  document.querySelectorAll('#modrinth-type-chips .tab-pill').forEach((c) => {
    c.addEventListener('click', () => {
      state.mrType = c.dataset.type;
      document.querySelectorAll('#modrinth-type-chips .tab-pill').forEach((x) => x.classList.toggle('active', x === c));
      searchModrinth(true);
    });
  });
  document.getElementById('modrinth-load-more-btn').addEventListener('click', () => searchModrinth(false));

  const mainStage = document.getElementById('main-stage');
  const checkDiscoverInfiniteScroll = () => {
    if (
      document.getElementById('view-discover').classList.contains('active') &&
      !state.mrLoading &&
      state.mrHits.length > 0 &&
      state.mrHits.length < state.mrTotal &&
      mainStage.clientHeight > 0 &&
      mainStage.scrollTop > 0 &&
      mainStage.scrollTop + mainStage.clientHeight >= mainStage.scrollHeight - 320
    ) {
      searchModrinth(false);
    }
  };
  mainStage.addEventListener('scroll', checkDiscoverInfiniteScroll, { passive: true });

  const observer = new IntersectionObserver(
    (entries) => {
      if (
        entries[0].isIntersecting &&
        document.getElementById('view-discover').classList.contains('active') &&
        !state.mrLoading &&
        state.mrHits.length > 0 &&
        state.mrHits.length < state.mrTotal
      ) {
        searchModrinth(false);
      }
    },
    { root: mainStage, rootMargin: '280px' }
  );
  observer.observe(document.getElementById('discover-sentinel'));

  // Servers & Public Address Tunnel
  document.getElementById('new-server-btn').addEventListener('click', openCreateServerModal);
  document.querySelectorAll('#cs-software-seg button').forEach((b) => {
    b.addEventListener('click', () => {
      selectedServerSoftware = b.dataset.val;
      setSegmented('#cs-software-seg', selectedServerSoftware);
      loadServerVersions();
    });
  });
  document.querySelectorAll('#cs-access-seg button').forEach((b) => {
    b.addEventListener('click', () => {
      selectedServerAccess = b.dataset.val;
      setSegmented('#cs-access-seg', selectedServerAccess);
    });
  });
  document.getElementById('cs-mc-version').addEventListener('change', syncServerNamePlaceholder);
  document.getElementById('cs-ram-range').addEventListener('input', (e) => {
    document.getElementById('cs-ram-val').textContent = `${e.target.value} MB`;
  });

  async function submitCreateServer(autoStart) {
    const mcVersion = document.getElementById('cs-mc-version').value;
    const name = document.getElementById('cs-name').value.trim();
    const memoryMb = parseInt(document.getElementById('cs-ram-range').value, 10) || 2048;
    const port = parseInt(document.getElementById('cs-port').value, 10) || 25565;
    const maxPlayers = parseInt(document.getElementById('cs-max-players').value, 10) || 20;
    const motd = document.getElementById('cs-motd').value.trim();
    const onlineMode = !document.getElementById('cs-offline-mode').checked;
    const eulaAccepted = document.getElementById('cs-eula').checked;

    try {
      const srv = await invoke('create_server', {
        name,
        software: selectedServerSoftware,
        mcVersion,
        memoryMb,
        port,
        maxPlayers,
        motd,
        onlineMode,
        eulaAccepted,
      });
      state.data.servers.unshift(srv);
      state.selectedServerId = srv.id;
      closeModal('modal-create-server');
      renderServersView();
      toast(`Created server "${srv.name}"`, 'success');
      if (autoStart) {
        await startServerWithMode(srv.id, selectedServerAccess);
      }
    } catch (e) {
      toast(String(e), 'error');
    }
  }
  document.getElementById('cs-submit-btn').addEventListener('click', () => submitCreateServer(false));
  document.getElementById('cs-submit-start-btn').addEventListener('click', () => submitCreateServer(true));

  document.getElementById('tunnel-provider-select').addEventListener('change', () => {
    syncTunnelProviderInput();
  });
  syncTunnelProviderInput();

  document.getElementById('tunnel-claim-btn').addEventListener('click', () => {
    if (state.tunnel.claim_url) {
      invoke('open_url', { url: state.tunnel.claim_url });
    }
  });
  document.getElementById('tunnel-dashboard-btn').addEventListener('click', () => {
    invoke('open_url', { url: 'https://playit.gg/account/tunnels' });
  });

  document.getElementById('tunnel-toggle-btn').addEventListener('click', async () => {
    try {
      if (state.tunnel.running) {
        await invoke('stop_tunnel');
      } else {
        const srv = (state.data.servers || []).find((s) => s.id === state.selectedServerId);
        const port = srv ? srv.port : 25565;
        await startPublicTunnelForPort(port);
      }
    } catch (e) {
      toast(String(e), 'error');
    }
  });
  document.getElementById('tunnel-copy-addr-btn').addEventListener('click', () => {
    if (state.tunnel.public_address) {
      copyTextToClipboard(state.tunnel.public_address, `Copied ${state.tunnel.public_address}`);
    }
  });

  // Server Mods / Plugins panel controls (isolated from client mods + Modrinth Discover)
  document.querySelectorAll('#srv-mods-tabs .tab-pill').forEach((b) => {
    b.addEventListener('click', () => {
      state.srvModTab = b.dataset.srvtab;
      document.querySelectorAll('#srv-mods-tabs .tab-pill').forEach((x) => x.classList.toggle('active', x === b));
      document.getElementById('srv-mods-installed-pane').classList.toggle('hidden', state.srvModTab !== 'installed');
      document.getElementById('srv-mods-discover-pane').classList.toggle('hidden', state.srvModTab !== 'discover');
      if (state.srvModTab === 'discover') searchServerModrinth(true);
    });
  });
  document.getElementById('srv-modrinth-search-btn').addEventListener('click', () => searchServerModrinth(true));
  document.getElementById('srv-modrinth-query').addEventListener('keydown', (e) => {
    if (e.key === 'Enter') searchServerModrinth(true);
  });
  document.getElementById('srv-modrinth-sort').addEventListener('change', () => searchServerModrinth(true));

  const srvScrollWrap = document.getElementById('srv-modrinth-scroll');
  const checkSrvDiscoverInfiniteScroll = () => {
    if (
      state.srvModTab === 'discover' &&
      !state.srvMrLoading &&
      state.srvMrHits.length > 0 &&
      state.srvMrHits.length < state.srvMrTotal &&
      srvScrollWrap.clientHeight > 0 &&
      srvScrollWrap.scrollTop > 0 &&
      srvScrollWrap.scrollTop + srvScrollWrap.clientHeight >= srvScrollWrap.scrollHeight - 160
    ) {
      searchServerModrinth(false);
    }
  };
  srvScrollWrap.addEventListener('scroll', checkSrvDiscoverInfiniteScroll, { passive: true });
  const srvObserver = new IntersectionObserver(
    (entries) => {
      if (
        entries[0].isIntersecting &&
        state.srvModTab === 'discover' &&
        !state.srvMrLoading &&
        state.srvMrHits.length > 0 &&
        state.srvMrHits.length < state.srvMrTotal &&
        srvScrollWrap.scrollTop > 0
      ) {
        searchServerModrinth(false);
      }
    },
    { root: srvScrollWrap, rootMargin: '160px' }
  );
  srvObserver.observe(document.getElementById('srv-discover-sentinel'));
  document.getElementById('srv-import-local-btn').addEventListener('click', async () => {
    if (!state.selectedServerId) return;
    try {
      const added = await invoke('import_local_mods_to_server', { serverId: state.selectedServerId });
      if (added.length) {
        await refreshServerAddonsPanel();
        toast(`Added ${added.length} local file${added.length > 1 ? 's' : ''} directly to server`, 'success');
      }
    } catch (e) {
      toast(String(e), 'error');
    }
  });

  const sendSrvCmd = async () => {
    const input = document.getElementById('srv-cmd-input');
    const cmd = input.value.trim();
    if (!cmd || !state.selectedServerId) return;
    hideSrvCmdAutocomplete();
    try {
      await invoke('send_server_command', { serverId: state.selectedServerId, command: cmd });
      if (state.srvCmdHistory[state.srvCmdHistory.length - 1] !== cmd) {
        state.srvCmdHistory.push(cmd);
        if (state.srvCmdHistory.length > 50) state.srvCmdHistory.shift();
      }
      state.srvCmdHistoryIdx = state.srvCmdHistory.length;
      input.value = '';
    } catch (e) {
      toast(String(e), 'error');
    }
  };
  const srvCmdInput = document.getElementById('srv-cmd-input');
  document.getElementById('srv-cmd-send-btn').addEventListener('click', sendSrvCmd);
  srvCmdInput.addEventListener('input', () => updateSrvCmdAutocomplete());
  srvCmdInput.addEventListener('blur', () => setTimeout(hideSrvCmdAutocomplete, 120));
  srvCmdInput.addEventListener('keydown', (e) => {
    if (e.key === 'Tab') {
      e.preventDefault();
      if (!state.srvAcItems.length) updateSrvCmdAutocomplete();
      if (state.srvAcItems.length) {
        applySrvCmdSuggestion(state.srvAcIndex);
      }
      return;
    }
    if (e.key === 'Escape') {
      hideSrvCmdAutocomplete();
      return;
    }
    if (e.key === 'ArrowDown') {
      if (state.srvAcItems.length) {
        e.preventDefault();
        state.srvAcIndex = (state.srvAcIndex + 1) % state.srvAcItems.length;
        renderSrvCmdAutocomplete();
      } else if (state.srvCmdHistory.length) {
        e.preventDefault();
        state.srvCmdHistoryIdx = Math.min(state.srvCmdHistory.length, state.srvCmdHistoryIdx + 1);
        srvCmdInput.value = state.srvCmdHistory[state.srvCmdHistoryIdx] || '';
      }
      return;
    }
    if (e.key === 'ArrowUp') {
      if (state.srvAcItems.length) {
        e.preventDefault();
        state.srvAcIndex = (state.srvAcIndex - 1 + state.srvAcItems.length) % state.srvAcItems.length;
        renderSrvCmdAutocomplete();
      } else if (state.srvCmdHistory.length) {
        e.preventDefault();
        state.srvCmdHistoryIdx = Math.max(0, state.srvCmdHistoryIdx - 1);
        srvCmdInput.value = state.srvCmdHistory[state.srvCmdHistoryIdx] || '';
      }
      return;
    }
    if (e.key === 'Enter') {
      e.preventDefault();
      sendSrvCmd();
    }
  });
  document.getElementById('srv-console-clear-btn').addEventListener('click', () => {
    if (state.selectedServerId) state.serverLogs[state.selectedServerId] = [];
    renderServerConsole();
  });

  // Accounts & Skin Changer
  document.getElementById('open-add-account-btn').addEventListener('click', () => openModal('modal-add-account'));
  document.getElementById('open-active-skin-btn').addEventListener('click', () => {
    const active = getActiveAccount();
    if (active) openSkinModal(active.id);
    else toast('Add an account first.', 'error');
  });

  // Skin Changer Preview Drag & Controls
  const skinStage = document.getElementById('skin-stage');
  skinStage.addEventListener('pointerdown', (e) => {
    skinViewer.dragging = true;
    skinViewer.lastX = e.clientX;
    skinViewer.lastY = e.clientY;
    skinStage.setPointerCapture(e.pointerId);
  });
  skinStage.addEventListener('pointermove', (e) => {
    if (!skinViewer.dragging) return;
    const dx = e.clientX - skinViewer.lastX;
    const dy = e.clientY - skinViewer.lastY;
    skinViewer.lastX = e.clientX;
    skinViewer.lastY = e.clientY;
    skinViewer.yaw += dx * 0.015;
    skinViewer.pitch = Math.max(-0.55, Math.min(0.65, skinViewer.pitch + dy * 0.012));
    skinViewer.draw();
  });
  const endSkinDrag = () => { skinViewer.dragging = false; };
  skinStage.addEventListener('pointerup', endSkinDrag);
  skinStage.addEventListener('pointercancel', endSkinDrag);

  document.getElementById('skin-view-front-btn').addEventListener('click', () => {
    skinViewer.autoSpin = false;
    document.getElementById('skin-spin-toggle-btn').classList.remove('active');
    skinViewer.yaw = 0.25;
    skinViewer.pitch = 0.14;
    skinViewer.draw();
  });
  document.getElementById('skin-view-back-btn').addEventListener('click', () => {
    skinViewer.autoSpin = false;
    document.getElementById('skin-spin-toggle-btn').classList.remove('active');
    skinViewer.yaw = Math.PI + 0.25;
    skinViewer.pitch = 0.14;
    skinViewer.draw();
  });
  document.getElementById('skin-spin-toggle-btn').addEventListener('click', (e) => {
    skinViewer.autoSpin = !skinViewer.autoSpin;
    e.currentTarget.classList.toggle('active', skinViewer.autoSpin);
  });

  document.querySelectorAll('#skin-model-seg button').forEach((b) => {
    b.addEventListener('click', () => {
      state.skinModal.model = b.dataset.val;
      setSegmented('#skin-model-seg', b.dataset.val);
      skinViewer.setSkin(state.skinModal.previewUri, state.skinModal.model);
    });
  });

  document.getElementById('skin-pick-file-btn').addEventListener('click', async () => {
    try {
      const res = await invoke('pick_skin_file');
      if (!res) return;
      state.skinModal.pendingToken = res.token;
      state.skinModal.previewUri = res.data_uri;
      document.getElementById('skin-file-status').textContent = `${res.filename} (${res.width}×${res.height})`;
      skinViewer.setSkin(res.data_uri, state.skinModal.model);
    } catch (e) {
      toast(String(e), 'error');
    }
  });

  const doFetchUsernameSkin = async () => {
    const uname = document.getElementById('skin-mc-username').value.trim();
    if (!uname) { toast('Enter a Minecraft username to fetch.', 'error'); return; }
    const btn = document.getElementById('skin-fetch-user-btn');
    btn.disabled = true;
    btn.textContent = 'Fetching...';
    try {
      const res = await invoke('fetch_username_skin', { username: uname });
      state.skinModal.pendingToken = res.token;
      state.skinModal.previewUri = res.data_uri;
      state.skinModal.model = res.model === 'slim' ? 'slim' : 'classic';
      setSegmented('#skin-model-seg', state.skinModal.model);
      document.getElementById('skin-file-status').textContent = `Imported from ${res.username} (${state.skinModal.model})`;
      skinViewer.setSkin(res.data_uri, state.skinModal.model);
      toast(`Loaded ${res.username}'s skin — click Apply Skin to save`, 'success');
    } catch (e) {
      toast(String(e), 'error');
    } finally {
      btn.disabled = false;
      btn.textContent = 'Fetch';
    }
  };
  document.getElementById('skin-fetch-user-btn').addEventListener('click', doFetchUsernameSkin);
  document.getElementById('skin-mc-username').addEventListener('keydown', (e) => {
    if (e.key === 'Enter') doFetchUsernameSkin();
  });

  const updateAccountInState = (updatedAcc) => {
    if (!updatedAcc || !updatedAcc.id) return;
    const idx = (state.data.accounts || []).findIndex((a) => a.id === updatedAcc.id);
    if (idx >= 0) state.data.accounts[idx] = updatedAcc;
  };

  document.getElementById('skin-apply-btn').addEventListener('click', async () => {
    const aid = state.skinModal.accountId;
    if (!aid) return;
    const acc = (state.data.accounts || []).find((a) => a.id === aid);
    const btn = document.getElementById('skin-apply-btn');
    btn.disabled = true;
    btn.textContent = 'Applying...';
    let timer = null;
    try {
      const timeoutMs = acc && acc.kind === 'offline' ? 12000 : 30000;
      const res = await Promise.race([
        invoke('apply_account_skin', {
          accountId: aid,
          model: state.skinModal.model,
          pendingToken: state.skinModal.pendingToken || '',
        }),
        new Promise((_, reject) => {
          timer = setTimeout(() => reject(new Error('Applying skin timed out. Please try again.')), timeoutMs);
        }),
      ]);
      if (timer) clearTimeout(timer);
      state.skinModal.pendingToken = null;
      if (res?.account) updateAccountInState(res.account);
      if (state.skinModal.previewUri) {
        state.accountSkinUris[aid] = state.skinModal.previewUri;
      }
      renderAccountChip();
      renderAccountsView();
      skinViewer.setSkin(state.skinModal.previewUri, state.skinModal.model);
      document.getElementById('skin-file-status').textContent = 'Skin applied!';
      toast('Skin updated!', 'success');
    } catch (e) {
      if (timer) clearTimeout(timer);
      toast(String(e), 'error');
    } finally {
      btn.disabled = false;
      btn.textContent = 'Apply Skin';
    }
  });

  const doRefreshAccountSkin = async () => {
    const aid = state.skinModal.accountId;
    if (!aid) return;
    try {
      const res = await invoke('refresh_account_skin', { accountId: aid });
      state.skinModal.pendingToken = null;
      state.skinModal.previewUri = res?.data_uri || null;
      if (res?.account) updateAccountInState(res.account);
      if (res?.data_uri) state.accountSkinUris[aid] = res.data_uri;
      else delete state.accountSkinUris[aid];
      state.skinModal.model = res?.account?.skin_model === 'slim' ? 'slim' : 'classic';
      setSegmented('#skin-model-seg', state.skinModal.model);
      skinViewer.setSkin(state.skinModal.previewUri, state.skinModal.model);
      document.getElementById('skin-file-status').textContent = state.skinModal.previewUri ? 'Synced live skin' : 'Default skin';
      renderAccountChip();
      renderAccountsView();
      toast('Skin refreshed', 'success');
    } catch (e) {
      toast(String(e), 'error');
    }
  };
  document.getElementById('skin-refresh-btn').addEventListener('click', doRefreshAccountSkin);
  document.getElementById('skin-elyby-refresh-btn').addEventListener('click', doRefreshAccountSkin);
  document.getElementById('skin-open-elyby-btn').addEventListener('click', () => {
    invoke('open_url', { url: 'https://ely.by/skins' });
  });

  document.getElementById('skin-reset-btn').addEventListener('click', async () => {
    const aid = state.skinModal.accountId;
    if (!aid) return;
    try {
      const res = await invoke('reset_account_skin', { accountId: aid });
      state.skinModal.pendingToken = null;
      state.skinModal.previewUri = null;
      state.skinModal.model = 'classic';
      if (res?.account) updateAccountInState(res.account);
      delete state.accountSkinUris[aid];
      setSegmented('#skin-model-seg', 'classic');
      skinViewer.setSkin(null, 'classic');
      document.getElementById('skin-file-status').textContent = 'Default Steve';
      renderAccountChip();
      renderAccountsView();
      toast('Skin reset to default', 'success');
    } catch (e) {
      toast(String(e), 'error');
    }
  });
  document.querySelectorAll('#acc-tabs button').forEach((b) => {
    b.addEventListener('click', () => switchModalTab('#acc-tabs', '#modal-add-account', b.dataset.tab));
  });
  document.getElementById('acc-random-name-btn').addEventListener('click', async () => {
    document.getElementById('acc-offline-name').value = await invoke('random_username');
  });
  document.getElementById('acc-offline-submit').addEventListener('click', async () => {
    const username = document.getElementById('acc-offline-name').value.trim();
    try {
      await invoke('add_offline_account', { username });
      await bootstrap();
      closeModal('modal-add-account');
      toast(`Added "${username}"`, 'success');
    } catch (e) { toast(String(e), 'error'); }
  });
  document.getElementById('acc-ely-submit').addEventListener('click', async () => {
    try {
      const acc = await invoke('login_elyby_account', {
        login: document.getElementById('acc-ely-login').value.trim(),
        password: document.getElementById('acc-ely-pass').value,
      });
      await bootstrap();
      closeModal('modal-add-account');
      toast(`Signed in as ${acc.username}`, 'success');
    } catch (e) { toast(String(e), 'error'); }
  });
  document.getElementById('acc-authlib-submit').addEventListener('click', async () => {
    try {
      const acc = await invoke('login_authlib_account', {
        serverUrl: document.getElementById('acc-authlib-url').value.trim(),
        login: document.getElementById('acc-authlib-login').value.trim(),
        password: document.getElementById('acc-authlib-pass').value,
      });
      await bootstrap();
      closeModal('modal-add-account');
      toast(`Signed in as ${acc.username}`, 'success');
    } catch (e) { toast(String(e), 'error'); }
  });
  document.getElementById('acc-msa-start-btn').addEventListener('click', async () => {
    const clientId = document.getElementById('acc-msa-cid').value.trim();
    try {
      if (clientId) { state.data.settings.msa_client_id = clientId; persistSettings(); }
      const res = await invoke('start_msa_login', { clientId: clientId || null });
      document.getElementById('acc-msa-code-box').classList.remove('hidden');
      document.getElementById('acc-msa-uri').textContent = res.verification_uri;
      document.getElementById('acc-msa-code').textContent = res.user_code;
      document.getElementById('acc-msa-status').textContent = 'Waiting for browser confirmation...';
      copyTextToClipboard(res.user_code, `Code ${res.user_code} copied`);
      if (state.msaPollTimer) clearInterval(state.msaPollTimer);
      state.msaPollTimer = setInterval(async () => {
        try {
          const acc = await invoke('poll_msa_login', { clientId: clientId || null, deviceCode: res.device_code });
          if (acc) {
            clearInterval(state.msaPollTimer);
            state.msaPollTimer = null;
            await bootstrap();
            closeModal('modal-add-account');
            toast(`Signed in as ${acc.username}`, 'success');
          }
        } catch (err) {
          clearInterval(state.msaPollTimer);
          state.msaPollTimer = null;
          document.getElementById('acc-msa-status').textContent = String(err);
          toast(String(err), 'error');
        }
      }, Math.max(4000, (res.interval || 5) * 1000));
    } catch (e) { toast(String(e), 'error'); }
  });

  // Appearance (UI Styles + Themes + Fonts + Media)
  document.querySelectorAll('#ui-style-cards .style-card').forEach((b) => {
    b.addEventListener('click', () => {
      const st = b.dataset.styleOpt;
      state.data.settings.ui_style = st;
      if (st === 'glass') {
        state.data.settings.ambience = 'aurora';
        state.data.settings.surface_blur = 18;
        state.data.settings.card_radius = 16;
      } else if (st === 'retro') {
        state.data.settings.ambience = 'none';
        state.data.settings.card_radius = 2;
      } else if (st === 'minimal') {
        state.data.settings.ambience = 'none';
        state.data.settings.surface_blur = 0;
        state.data.settings.card_radius = 6;
      } else if (st === 'cozy') {
        state.data.settings.card_radius = 16;
        state.data.settings.surface_blur = 14;
      } else {
        state.data.settings.ambience = 'none';
        state.data.settings.card_radius = 10;
        state.data.settings.surface_blur = 14;
      }
      applyAppearance();
      persistSettings();
    });
  });

  document.querySelectorAll('#theme-presets .theme-swatch').forEach((b) => {
    b.addEventListener('click', () => {
      const p = b.dataset.preset;
      state.data.settings.theme_preset = p;
      state.data.settings.accent_color = THEME_ACCENTS[p] || '#3fb950';
      applyAppearance();
      persistSettings();
    });
  });
  document.querySelectorAll('#accent-dots .accent-dot').forEach((d) => {
    d.addEventListener('click', () => { state.data.settings.accent_color = d.dataset.color; applyAppearance(); persistSettings(); });
  });
  document.getElementById('accent-color-input').addEventListener('input', (e) => { state.data.settings.accent_color = e.target.value; applyAppearance(); persistSettings(); });
  document.getElementById('font-select').addEventListener('change', (e) => { state.data.settings.font_family = e.target.value; applyAppearance(); persistSettings(); });
  document.getElementById('import-font-btn').addEventListener('click', async () => {
    try {
      const loaded = await invoke('import_custom_font');
      if (loaded) { await bootstrap(); toast(`Applied font "${loaded.entry.name}"`, 'success'); }
    } catch (e) { toast(String(e), 'error'); }
  });
  document.getElementById('font-scale-range').addEventListener('input', (e) => { state.data.settings.font_scale = parseFloat(e.target.value); applyAppearance(); persistSettings(); });
  document.getElementById('card-radius-range').addEventListener('input', (e) => { state.data.settings.card_radius = parseInt(e.target.value, 10); applyAppearance(); persistSettings(); });
  document.getElementById('surface-blur-range').addEventListener('input', (e) => { state.data.settings.surface_blur = parseInt(e.target.value, 10); applyAppearance(); persistSettings(); });
  document.querySelectorAll('#anim-speed-seg button').forEach((b) => {
    b.addEventListener('click', () => { state.data.settings.animation_speed = b.dataset.val; applyAppearance(); persistSettings(); });
  });
  document.querySelectorAll('#ambience-seg button').forEach((b) => {
    b.addEventListener('click', () => { state.data.settings.ambience = b.dataset.val; applyAppearance(); persistSettings(); });
  });
  document.getElementById('import-bg-btn').addEventListener('click', async () => {
    const res = await invoke('import_background_image');
    if (res) { state.data.settings.background_image = res[0]; state.backgroundDataUri = res[1]; applyAppearance(); toast('Wallpaper updated', 'success'); }
  });
  document.getElementById('clear-bg-btn').addEventListener('click', async () => {
    await invoke('clear_background_image'); state.data.settings.background_image = null; state.backgroundDataUri = null; applyAppearance();
  });
  document.getElementById('bg-opacity-range').addEventListener('input', (e) => { state.data.settings.background_opacity = parseFloat(e.target.value); applyAppearance(); persistSettings(); });
  document.getElementById('bg-blur-range').addEventListener('input', (e) => { state.data.settings.background_blur = parseInt(e.target.value, 10); applyAppearance(); persistSettings(); });
  document.getElementById('import-sidebar-btn').addEventListener('click', async () => {
    const res = await invoke('import_sidebar_media');
    if (res) { state.data.settings.sidebar_media = res[0]; state.sidebarMediaDataUri = res[1]; applyAppearance(); toast('Sidebar graphic updated', 'success'); }
  });
  document.getElementById('clear-sidebar-btn').addEventListener('click', async () => {
    await invoke('clear_sidebar_media'); state.data.settings.sidebar_media = null; state.sidebarMediaDataUri = null; applyAppearance();
  });
  document.getElementById('reset-theme-btn').addEventListener('click', () => {
    Object.assign(state.data.settings, {
      ui_style: 'native',
      theme_preset: 'graphite',
      accent_color: '#3fb950',
      font_family: 'Inter',
      font_scale: 1.0,
      surface_blur: 14,
      card_radius: 10,
      animation_speed: 'normal',
      ambience: 'none',
      background_opacity: 0.22,
      background_blur: 6,
    });
    applyAppearance();
    persistSettings();
    toast('Appearance reset');
  });

  // Console & Settings
  document.getElementById('console-clear-btn').addEventListener('click', () => {
    state.logs = [];
    document.getElementById('console-output').innerHTML = '<div class="console-empty">Console cleared.</div>';
  });
  document.getElementById('console-copy-btn').addEventListener('click', () => {
    copyTextToClipboard(state.logs.join('\n'), 'Copied logs');
  });
  document.getElementById('open-data-dir-btn').addEventListener('click', () => invoke('open_data_dir'));
  document.getElementById('rescan-java-btn').addEventListener('click', refreshJavaList);
  document.getElementById('toggle-auto-java').addEventListener('change', (e) => { state.data.settings.auto_download_java = e.target.checked; persistSettings(); });
  document.getElementById('browse-java-btn').addEventListener('click', async () => {
    const p = await invoke('browse_java');
    if (p) { state.data.settings.default_java_path = p; document.getElementById('default-java-input').value = p; persistSettings(); }
  });
  document.getElementById('default-java-input').addEventListener('input', (e) => { state.data.settings.default_java_path = e.target.value.trim() || null; persistSettings(); });
  document.getElementById('default-ram-range').addEventListener('input', (e) => {
    const v = parseInt(e.target.value, 10);
    state.data.settings.default_memory_mb = v;
    document.getElementById('default-ram-val').textContent = `${v} MB`;
    persistSettings();
  });
  document.getElementById('default-jvm-args').addEventListener('input', (e) => { state.data.settings.default_jvm_args = e.target.value; persistSettings(); });
  document.getElementById('toggle-screenshots').addEventListener('change', (e) => { state.data.settings.auto_copy_screenshots = e.target.checked; persistSettings(); });
  document.getElementById('toggle-hide-authlib').addEventListener('change', (e) => { state.data.settings.hide_authlib_server_name = e.target.checked; persistSettings(); });
  document.getElementById('toggle-close-launch').addEventListener('change', (e) => { state.data.settings.close_on_launch = e.target.checked; persistSettings(); });
  document.getElementById('msa-client-id-input').addEventListener('input', (e) => { state.data.settings.msa_client_id = e.target.value.trim() || null; persistSettings(); });
}

/* ---------- Backend Events ---------- */
async function wireBackendEvents() {
  await listen('launch-progress', (ev) => {
    const p = ev.payload;
    document.getElementById('dock-progress').classList.remove('hidden');
    document.getElementById('launch-progress-fill').style.width = `${p.percent}%`;
    state.launchStatusText = `${p.message} (${Math.round(p.percent)}%)`;
    renderPlayDock();
    appendLog('info', `[Tarn/${p.stage}] ${p.message}`);
  });

  await listen('game-log', (ev) => appendLog(ev.payload.stream, ev.payload.line));

  await listen('game-exit', async (ev) => {
    const { instance_id, exit_code, playtime_added_secs } = ev.payload;
    state.runningIds.delete(instance_id);
    state.launchStatusText = null;
    document.getElementById('dock-progress').classList.add('hidden');
    appendLog('info', `[Tarn] Process exited (code ${exit_code ?? 'unknown'}, +${playtime_added_secs}s)`);
    await bootstrap();
    if (exit_code && exit_code !== 0) toast(`Minecraft exited with code ${exit_code} — check Console`, 'error');
  });

  await listen('screenshot-copied', (ev) => toast(`Screenshot copied to clipboard (${ev.payload.filename})`, 'success'));

  await listen('server-log', (ev) => {
    const { server_id, stream, line } = ev.payload;
    if (!state.serverLogs[server_id]) state.serverLogs[server_id] = [];
    state.serverLogs[server_id].push({ stream, line });
    if (state.serverLogs[server_id].length > 500) state.serverLogs[server_id].shift();
    trackServerPlayersFromLog(server_id, line);
    if (state.selectedServerId === server_id) renderServerConsole();
  });

  await listen('server-exit', (ev) => {
    const { server_id, exit_code } = ev.payload;
    state.runningServerIds.delete(server_id);
    if (state.serverOnlinePlayers[server_id]) state.serverOnlinePlayers[server_id].clear();
    if (!state.serverLogs[server_id]) state.serverLogs[server_id] = [];
    state.serverLogs[server_id].push({ stream: 'info', line: `[Tarn] Server exited (code ${exit_code ?? '0'})` });
    renderServersView();
  });

  await listen('tunnel-event', (ev) => {
    const t = ev.payload;
    state.tunnel.running = t.running;
    state.tunnel.local_port = t.local_port || 25565;
    if (t.provider) state.tunnel.provider = t.provider;
    state.tunnel.public_address = t.public_address || null;
    state.tunnel.claim_url = t.claim_url || null;
    if (t.line) appendTunnelLog(t.line);
    renderTunnelUI();
    renderServersView();
  });
}

/* ---------- Bootstrap ---------- */
async function bootstrap() {
  const payload = await invoke('get_bootstrap');
  state.data = payload.state;
  state.customFontAssets = payload.custom_font_assets || [];
  state.backgroundDataUri = payload.background_data_uri || null;
  state.sidebarMediaDataUri = payload.sidebar_media_data_uri || null;
  state.customIconUris = payload.custom_icon_uris || {};
  state.accountSkinUris = payload.account_skin_uris || {};
  state.runningIds = new Set(payload.running_instance_ids || []);
  state.runningServerIds = new Set(payload.running_server_ids || []);
  state.tunnel = payload.tunnel_status || { running: false, local_port: 25565, provider: 'playit', public_address: null, claim_url: null };
  state.lanIp = payload.lan_ip || '127.0.0.1';

  document.getElementById('portable-badge').textContent = payload.is_portable ? 'Portable' : 'Standard';
  document.getElementById('data-dir-display').textContent = `Data: ${payload.data_dir}`;

  injectCustomFonts();
  applyAppearance();
  syncTunnelProviderInput();
  renderAccountChip();
  renderAccountsView();
  renderInstances();
  renderTunnelUI();
}

window.openModal = openModal;
window.openCreateInstanceModal = openCreateInstanceModal;
window.openCreateServerModal = openCreateServerModal;

document.addEventListener('DOMContentLoaded', async () => {
  wireEvents();
  await wireBackendEvents();
  await bootstrap();
});
