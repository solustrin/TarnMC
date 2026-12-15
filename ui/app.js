/* ==========================================================================
   Tarn Frontend — 5 UI Styles, Shared Mod Library, Auto-Deps & Playit Servers
   ========================================================================== */

const { invoke } = window.__TAURI__.core;
const { listen } = window.__TAURI__.event;
const { getCurrentWindow } = window.__TAURI__.window;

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
  block: `<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><path d="M21 16V8a2 2 0 0 0-1-1.73l-7-4a2 2 0 0 0-2 0l-7 4A2 2 0 0 0 3 8v8a2 2 0 0 0 1 1.73l7 4a2 2 0 0 0 2 0l7-4A2 2 0 0 0 21 16z"/><polyline points="3.27 6.96 12 12.01 20.73 6.96"/><line x1="12" y1="22.08" x2="12" y2="12"/></svg>`,
  pack: `<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><path d="M12 2L2 7l10 5 10-5-10-5z"/><path d="m2 17 10 5 10-5"/><path d="m2 12 10 5 10-5"/></svg>`,
  sword: `<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><polyline points="14.5 17.5 3 6 3 3 6 3 17.5 14.5"/><line x1="13" y1="19" x2="19" y2="13"/><line x1="16" y1="16" x2="20" y2="20"/><line x1="19" y1="21" x2="21" y2="19"/></svg>`,
  compass: `<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><circle cx="12" cy="12" r="10"/><polygon points="16.24 7.76 14.12 14.12 7.76 16.24 9.88 9.88 16.24 7.76"/></svg>`,
  leaf: `<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><path d="M11 20A7 7 0 0 1 9.8 6.1C15.5 5 17 4.48 19 2c1 2 2 4.18 2 8 0 5.5-4.78 10-10 10Z"/><path d="M2 21c0-3 1.85-5.36 5.08-6C9.5 14.52 12 13 13 12"/></svg>`,
  flame: `<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><path d="M8.5 14.5A2.5 2.5 0 0 0 11 12c0-1.38-.5-2-1-3-1.072-2.143-.224-4.054 2-6 .5 2.5 2 4.9 4 6.5 2 1.6 3 3.5 3 5.5a7 7 0 1 1-14 0c0-1.153.433-2.294 1-3a2.5 2.5 0 0 0 2.5 2.5z"/></svg>`,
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
  backgroundDataUri: null,
  sidebarMediaDataUri: null,
  runningIds: new Set(),
  runningServerIds: new Set(),
  selectedInstanceId: null,
  selectedServerId: null,
  loaderFilter: 'all',
  searchQuery: '',
  sharedModQuery: '',
  // Modrinth pagination
  mrType: 'mod',
  mrSort: 'relevance',
  mrHits: [],
  mrTotal: 0,
  mrOffset: 0,
  mrLoading: false,
  mrInitialized: false,
  // Server & Playit state
  playit: { running: false, claim_url: null, public_address: null },
  lanIp: '127.0.0.1',
  serverLogs: {},
  srvModTab: 'installed',
  // Modals & Console
  editingInstanceId: null,
  msaPollTimer: null,
  logs: [],
  launchStatusText: null,
  libraryAppliedSet: new Set(),
};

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

/* ---------- Accounts ---------- */
function getActiveAccount() {
  const list = state.data.accounts || [];
  return list.find((a) => a.id === state.data.active_account_id) || list[0] || null;
}

function renderAccountChip() {
  const acc = getActiveAccount();
  const dot = document.getElementById('tb-acc-avatar');
  const name = document.getElementById('tb-acc-name');
  const kind = document.getElementById('tb-acc-type');
  if (!acc) {
    dot.style.opacity = '0.35';
    name.textContent = 'Add Account';
    kind.textContent = '';
  } else {
    dot.style.opacity = '1';
    name.textContent = acc.username;
    const labels = { offline: 'Offline', elyby: 'Ely.by', authlib: 'Authlib', microsoft: 'MSA' };
    kind.textContent = labels[acc.kind] || acc.kind;
  }
}

function renderAccountsView() {
  const grid = document.getElementById('accounts-grid');
  const active = getActiveAccount();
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
      return `<div class="account-card ${isActive ? 'active-account' : ''}">
        <div class="acc-head">
          <div class="acc-avatar">${escapeHtml(acc.username.slice(0, 1).toUpperCase())}</div>
          <div>
            <div class="inst-name">${escapeHtml(acc.username)}</div>
            <div class="inst-tags">
              <span class="tag">${escapeHtml(acc.kind)}</span>
              ${isActive ? '<span class="tag live">Active</span>' : ''}
            </div>
          </div>
        </div>
        <div class="acc-uuid">${escapeHtml(acc.uuid)}</div>
        <div class="btn-row">
          ${!isActive ? `<button class="btn btn-secondary btn-xs" data-use-acc="${acc.id}">Select</button>` : ''}
          <button class="btn btn-danger btn-xs" data-del-acc="${acc.id}">Remove</button>
        </div>
      </div>`;
    })
    .join('');

  grid.querySelectorAll('[data-use-acc]').forEach((b) => {
    b.addEventListener('click', async () => {
      await invoke('set_active_account', { accountId: b.dataset.useAcc });
      state.data.active_account_id = b.dataset.useAcc;
      renderAccountChip();
      renderAccountsView();
    });
  });
  grid.querySelectorAll('[data-del-acc]').forEach((b) => {
    b.addEventListener('click', async () => {
      await invoke('delete_account', { accountId: b.dataset.delAcc });
      await bootstrap();
      toast('Account removed');
    });
  });
}

/* ---------- Instances & Bottom Play Dock ---------- */
function syncInstanceDropdowns() {
  const moddedInstances = (state.data.instances || []).filter((i) => i.loader !== 'vanilla');
  for (const selId of ['discover-instance-select', 'library-instance-select', 'srv-sync-instance-select']) {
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
  emblem.innerHTML = EMBLEM_SVGS[selected.icon] || EMBLEM_SVGS.block;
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
      <p class="sub">${instances.length ? 'Adjust your search or loader filter.' : 'Create a Fabric, NeoForge, Forge, or Quilt instance — or install a Modrinth modpack.'}</p>
      <button class="btn btn-primary btn-sm" onclick="openCreateInstanceModal()">New Instance</button>
    </div>`;
  } else {
    grid.innerHTML = filtered
      .map((inst, idx) => {
        const isSelected = inst.id === (state.selectedInstanceId || instances[0]?.id);
        const running = state.runningIds.has(inst.id);
        const svg = EMBLEM_SVGS[inst.icon] || EMBLEM_SVGS.block;
        return `<div class="instance-card ${isSelected ? 'selected' : ''} ${running ? 'running' : ''}" data-inst-card="${inst.id}" style="animation-delay:${Math.min(idx * 25, 200)}ms">
          <div class="inst-head">
            <div class="inst-emblem">${svg}</div>
            <div class="inst-meta">
              <div class="inst-name">${escapeHtml(inst.name)}</div>
              <div class="inst-tags">
                <span class="tag">${escapeHtml(inst.mc_version)}</span>
                <span class="tag">${escapeHtml(inst.loader)}</span>
                ${running ? '<span class="tag live">Running</span>' : ''}
              </div>
            </div>
          </div>
          <div class="inst-foot">
            <span>${formatPlaytime(inst.playtime_secs)}</span>
            <div class="inst-card-btns">
              ${
                inst.loader === 'vanilla'
                  ? `<button class="btn btn-secondary btn-xs" data-upgrade-fabric="${inst.id}" title="Vanilla cannot load mods — upgrade to Fabric">Upgrade to Fabric</button>`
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
  const q = state.sharedModQuery.toLowerCase();
  const mods = (state.data.shared_mods || []).filter(
    (m) =>
      !q ||
      m.title.toLowerCase().includes(q) ||
      m.filename.toLowerCase().includes(q) ||
      (m.loaders || []).some((l) => l.toLowerCase().includes(q))
  );

  if (!mods.length) {
    grid.innerHTML = `<div class="empty-state">
      <strong>Your shared mod library is empty</strong>
      <p class="sub">Download mods from Discover or click "Load Local .jar" to import mods from your PC. Once here, you can toggle them onto any instance without re-downloading.</p>
      <button class="btn btn-primary btn-sm" onclick="document.getElementById('import-local-mods-btn').click()">Load Local .jar</button>
    </div>`;
    return;
  }

  grid.innerHTML = mods
    .map((m) => {
      const applied = targetId && state.libraryAppliedSet.has(m.filename);
      const loaderTags = (m.loaders || []).slice(0, 2).map((l) => `<span class="tag">${escapeHtml(l)}</span>`).join('');
      return `<div class="mod-card ${applied ? 'applied' : ''}">
        <div>
          <div class="inst-name">${escapeHtml(m.title)}</div>
          <div class="mod-filename">${escapeHtml(m.filename)}</div>
        </div>
        <div class="inst-tags">
          <span class="tag">${escapeHtml(m.source)}</span>
          ${loaderTags}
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
  setSegmented('#ci-loader-seg', 'fabric');

  const picker = document.getElementById('ci-icon-picker');
  picker.innerHTML = Object.entries(EMBLEM_SVGS)
    .map(
      ([k, svg]) =>
        `<button class="icon-choice ${k === selectedCreateIcon ? 'active' : ''}" data-icon="${k}" title="${k}">${svg}</button>`
    )
    .join('');
  picker.querySelectorAll('.icon-choice').forEach((b) => {
    b.addEventListener('click', () => {
      selectedCreateIcon = b.dataset.icon;
      picker.querySelectorAll('.icon-choice').forEach((x) => x.classList.toggle('active', x === b));
    });
  });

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
  const sel = document.getElementById('ci-loader-version');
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
async function openInstanceDetailModal(instanceId) {
  const inst = state.data.instances.find((i) => i.id === instanceId);
  if (!inst) return;
  state.editingInstanceId = instanceId;
  document.getElementById('id-title').textContent = `${inst.name} · ${inst.mc_version} (${inst.loader})`;
  document.getElementById('id-name').value = inst.name;
  document.getElementById('id-group').value = inst.group || '';
  const ram = inst.memory_mb || 0;
  document.getElementById('id-ram-range').value = ram;
  document.getElementById('id-ram-val').textContent = ram ? `${ram} MB` : 'Default';
  document.getElementById('id-jvm-args').value = inst.jvm_args || '';
  document.getElementById('id-notes').value = inst.notes || '';

  const isVanilla = inst.loader === 'vanilla';
  document.querySelectorAll('#id-tabs button[data-tab="mods"], #id-tabs button[data-tab="shared"]').forEach((b) => {
    b.classList.toggle('hidden', isVanilla);
  });

  switchModalTab('#id-tabs', '#modal-instance-detail', 'general');
  openModal('modal-instance-detail');
  if (!isVanilla) await refreshInstanceMods(instanceId);
}

async function refreshInstanceMods(instanceId) {
  const listEl = document.getElementById('id-mods-list');
  const mods = await invoke('list_instance_mods', { instanceId });
  const installedSet = new Set(mods.filter((m) => m.enabled).map((m) => m.filename));

  if (!mods.length) {
    listEl.innerHTML = '<p class="sub">No mods installed yet. Load a local .jar above or switch to "Add from Library".</p>';
  } else {
    listEl.innerHTML = mods
      .map(
        (m) => `<div class="list-item">
          <div>
            <strong style="opacity:${m.enabled ? 1 : 0.45}">${escapeHtml(m.filename)}</strong>
            <div class="mono">${formatBytes(m.size_bytes)} ${m.is_shared ? '· shared' : ''}</div>
          </div>
          <div class="btn-row">
            <button class="btn btn-secondary btn-xs" data-toggle-mod="${escapeHtml(m.filename)}">${m.enabled ? 'Disable' : 'Enable'}</button>
            <button class="btn btn-danger btn-xs" data-del-mod="${escapeHtml(m.filename)}">Remove</button>
          </div>
        </div>`
      )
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
            <span class="tag">${escapeHtml(h.project_type)}</span>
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

/* ---------- Server Hosting & playit.gg ---------- */
let selectedServerSoftware = 'paper';

function renderPlayitUI() {
  const p = state.playit;
  const tag = document.getElementById('playit-status-tag');
  const btn = document.getElementById('playit-toggle-btn');
  const claimBox = document.getElementById('playit-claim-box');
  const openClaimBtn = document.getElementById('playit-open-claim-btn');
  const claimBtn = document.getElementById('playit-copy-claim-btn');
  const addrBox = document.getElementById('playit-addr-box');
  const addrBtn = document.getElementById('playit-copy-addr-btn');

  tag.textContent = p.running ? 'Online' : 'Offline';
  tag.classList.toggle('live', p.running);
  btn.textContent = p.running ? 'Stop Tunnel' : 'Start Tunnel';
  btn.className = p.running ? 'btn btn-danger btn-sm' : 'btn btn-primary btn-sm';

  if (p.claim_url) {
    claimBox.classList.remove('hidden');
    openClaimBtn.classList.remove('hidden');
    claimBtn.classList.remove('hidden');
    document.getElementById('playit-claim-text').textContent = p.claim_url;
  } else {
    claimBox.classList.add('hidden');
    openClaimBtn.classList.add('hidden');
    claimBtn.classList.add('hidden');
  }

  if (p.public_address) {
    addrBox.classList.remove('hidden');
    addrBtn.classList.remove('hidden');
    document.getElementById('playit-addr-text').textContent = p.public_address;
  } else {
    addrBox.classList.add('hidden');
    addrBtn.classList.add('hidden');
  }
  renderSelectedServerIps();
}

function appendPlayitLog(line) {
  const box = document.getElementById('playit-log-box');
  if (box.firstElementChild?.classList.contains('sub')) box.innerHTML = '';
  const div = document.createElement('div');
  div.className = 'log-line';
  div.textContent = line;
  box.appendChild(div);
  box.scrollTop = box.scrollHeight;
}

function renderServersView() {
  renderPlayitUI();
  const grid = document.getElementById('servers-grid');
  const servers = state.data.servers || [];

  const sBadge = document.getElementById('server-running-badge');
  sBadge.textContent = String(state.runningServerIds.size);
  sBadge.classList.toggle('hidden', state.runningServerIds.size === 0);

  if (!servers.length) {
    grid.innerHTML = `<div class="empty-state">
      <strong>No servers configured</strong>
      <p class="sub">Click "New Server" to spin up a portable Paper, Fabric, or Purpur server, then start playit.gg to invite friends anywhere.</p>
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
      return `<div class="server-card ${selected ? 'selected' : ''}" data-srv-card="${s.id}">
        <div class="inst-head">
          <div class="inst-emblem">${EMBLEM_SVGS.pack}</div>
          <div class="inst-meta">
            <div class="inst-name">${escapeHtml(s.name)}</div>
            <div class="inst-tags">
              <span class="tag">${escapeHtml(s.software)}</span>
              <span class="tag">${escapeHtml(s.mc_version)}</span>
              <span class="tag">${s.online_mode ? 'MSA' : 'Offline OK'}</span>
              ${running ? '<span class="tag live">Online</span>' : ''}
            </div>
          </div>
        </div>
        <div class="mod-filename">IP: ${escapeHtml(state.playit.public_address || `${state.lanIp}:${s.port}`)} (local: localhost:${s.port})</div>
        <div class="mr-foot">
          <span class="sub">${s.memory_mb} MB RAM</span>
          <div class="btn-row">
            <button class="btn btn-ghost btn-xs" data-srv-dir="${s.id}">Folder</button>
            <button class="btn btn-ghost btn-xs" data-srv-del="${s.id}">Delete</button>
            <button class="btn ${running ? 'btn-danger' : 'btn-primary'} btn-xs" data-srv-toggle="${s.id}">
              ${running ? 'Stop' : 'Start'}
            </button>
          </div>
        </div>
      </div>`;
    })
    .join('');

  grid.querySelectorAll('[data-srv-card]').forEach((card) => {
    card.addEventListener('click', (e) => {
      if (e.target.closest('button')) return;
      state.selectedServerId = card.dataset.srvCard;
      renderServersView();
      renderServerConsole();
    });
  });

  grid.querySelectorAll('[data-srv-toggle]').forEach((b) => {
    b.addEventListener('click', async () => {
      const sid = b.dataset.srvToggle;
      state.selectedServerId = sid;
      if (state.runningServerIds.has(sid)) {
        await invoke('stop_server', { serverId: sid, force: false });
        toast('Sent graceful stop command to server');
      } else {
        try {
          toast('Starting server (downloading JAR/Java if needed)...');
          await invoke('start_server', { serverId: sid });
          state.runningServerIds.add(sid);
          renderServersView();
          renderServerConsole();
          toast('Server started!', 'success');
        } catch (e) {
          toast(String(e), 'error');
        }
      }
    });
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
  const pubAddr = state.playit.public_address;

  strip.innerHTML = `
    <button class="ip-chip" data-copy-ip="${escapeHtml(localAddr)}" title="Click to copy local IP">
      <span>Local</span> ${escapeHtml(localAddr)}
    </button>
    <button class="ip-chip" data-copy-ip="${escapeHtml(lanAddr)}" title="Click to copy LAN IP">
      <span>LAN</span> ${escapeHtml(lanAddr)}
    </button>
    ${
      pubAddr
        ? `<button class="ip-chip public" data-copy-ip="${escapeHtml(pubAddr)}" title="Click to copy public playit.gg address">
            <span>Public</span> ${escapeHtml(pubAddr)}
          </button>`
        : `<span class="ip-chip"><span>Public</span> Start playit.gg tunnel above</span>`
    }
  `;
  strip.querySelectorAll('[data-copy-ip]').forEach((b) => {
    b.addEventListener('click', () => {
      navigator.clipboard?.writeText(b.dataset.copyIp);
      toast(`Copied ${b.dataset.copyIp}`, 'success');
    });
  });
}

async function refreshFabricServerModsPanel() {
  const panel = document.getElementById('fabric-server-mods-panel');
  const srv = (state.data.servers || []).find((s) => s.id === state.selectedServerId);
  if (!srv || srv.software !== 'fabric') {
    panel.classList.add('hidden');
    return;
  }
  panel.classList.remove('hidden');
  syncInstanceDropdowns();

  const installed = await invoke('list_server_mods', { serverId: srv.id });
  const installedSet = new Set(installed.filter((m) => m.enabled).map((m) => m.filename));

  const listEl = document.getElementById('srv-mods-list');
  if (!installed.length) {
    listEl.innerHTML = '<p class="sub">No mods installed on this Fabric server yet. Load local .jar files, add from your Shared Library, or sync from a client instance.</p>';
  } else {
    listEl.innerHTML = installed
      .map(
        (m) => `<div class="list-item">
          <div>
            <strong style="opacity:${m.enabled ? 1 : 0.45}">${escapeHtml(m.filename)}</strong>
            <div class="mono">${formatBytes(m.size_bytes)} ${m.is_shared ? '· shared' : ''}</div>
          </div>
          <div class="btn-row">
            <button class="btn btn-secondary btn-xs" data-srv-toggle-mod="${escapeHtml(m.filename)}">${m.enabled ? 'Disable' : 'Enable'}</button>
            <button class="btn btn-danger btn-xs" data-srv-del-mod="${escapeHtml(m.filename)}">Remove</button>
          </div>
        </div>`
      )
      .join('');

    listEl.querySelectorAll('[data-srv-toggle-mod]').forEach((b) => {
      b.addEventListener('click', async () => {
        await invoke('toggle_server_mod', { serverId: srv.id, filename: b.dataset.srvToggleMod });
        await refreshFabricServerModsPanel();
      });
    });
    listEl.querySelectorAll('[data-srv-del-mod]').forEach((b) => {
      b.addEventListener('click', async () => {
        await invoke('delete_server_mod', { serverId: srv.id, filename: b.dataset.srvDelMod });
        await refreshFabricServerModsPanel();
        toast('Removed mod from server');
      });
    });
  }

  const libEl = document.getElementById('srv-mods-library-list');
  const shared = state.data.shared_mods || [];
  if (!shared.length) {
    libEl.innerHTML = '<p class="sub">Your shared mod library is empty. Download mods in Discover or click "+ Load Local .jar".</p>';
  } else {
    libEl.innerHTML = shared
      .map((s) => {
        const has = installedSet.has(s.filename);
        return `<div class="list-item">
          <div>
            <strong>${escapeHtml(s.title)}</strong>
            <div class="mono">${escapeHtml(s.filename)}</div>
          </div>
          <button class="btn ${has ? 'btn-secondary' : 'btn-primary'} btn-xs" data-srv-shared="${escapeHtml(s.filename)}" data-has="${has ? '1' : '0'}">
            ${has ? 'Remove' : 'Add to Server'}
          </button>
        </div>`;
      })
      .join('');

    libEl.querySelectorAll('[data-srv-shared]').forEach((b) => {
      b.addEventListener('click', async () => {
        const filename = b.dataset.srvShared;
        if (b.dataset.has === '1') {
          await invoke('remove_shared_mod_from_server', { serverId: srv.id, filename });
        } else {
          await invoke('apply_shared_mod_to_server', { serverId: srv.id, filename });
        }
        await refreshFabricServerModsPanel();
      });
    });
  }
}

function renderServerConsole() {
  const srv = (state.data.servers || []).find((s) => s.id === state.selectedServerId);
  document.getElementById('srv-console-title').textContent = srv
    ? `Console · ${srv.name}`
    : 'Server Console';
  renderSelectedServerIps();
  refreshFabricServerModsPanel();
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
  setSegmented('#cs-software-seg', 'paper');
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
  const label = selectedServerSoftware.charAt(0).toUpperCase() + selectedServerSoftware.slice(1);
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
}
function switchModalTab(tabsSel, modalSel, tabKey) {
  document.querySelectorAll(`${tabsSel} button`).forEach((b) => b.classList.toggle('active', b.dataset.tab === tabKey));
  document.querySelectorAll(`${modalSel} [id*="-tab-"]`).forEach((pane) => {
    pane.classList.toggle('hidden', !pane.id.endsWith(`-tab-${tabKey}`));
  });
}

/* ---------- Events ---------- */
function wireEvents() {
  const win = getCurrentWindow();
  document.getElementById('win-min').addEventListener('click', () => win.minimize());
  document.getElementById('win-max').addEventListener('click', () => win.toggleMaximize());
  document.getElementById('win-close').addEventListener('click', () => win.close());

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
    const loaderVersion = document.getElementById('ci-loader-version').value || null;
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

  // Instance Detail modal
  document.querySelectorAll('#id-tabs button').forEach((b) => {
    b.addEventListener('click', () => switchModalTab('#id-tabs', '#modal-instance-detail', b.dataset.tab));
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
    const updated = {
      ...inst,
      name: document.getElementById('id-name').value.trim() || inst.mc_version,
      group: document.getElementById('id-group').value.trim(),
      memory_mb: ram > 0 ? ram : null,
      jvm_args: document.getElementById('id-jvm-args').value.trim() || null,
      notes: document.getElementById('id-notes').value,
    };
    const saved = await invoke('update_instance', { instance: updated });
    const idx = state.data.instances.findIndex((i) => i.id === saved.id);
    if (idx >= 0) state.data.instances[idx] = saved;
    renderInstances();
    closeModal('modal-instance-detail');
    toast('Saved', 'success');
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
    { root: document.getElementById('main-stage'), rootMargin: '220px' }
  );
  observer.observe(document.getElementById('discover-sentinel'));

  // Servers & playit.gg
  document.getElementById('new-server-btn').addEventListener('click', openCreateServerModal);
  document.querySelectorAll('#cs-software-seg button').forEach((b) => {
    b.addEventListener('click', () => {
      selectedServerSoftware = b.dataset.val;
      setSegmented('#cs-software-seg', selectedServerSoftware);
      loadServerVersions();
    });
  });
  document.getElementById('cs-mc-version').addEventListener('change', syncServerNamePlaceholder);
  document.getElementById('cs-ram-range').addEventListener('input', (e) => {
    document.getElementById('cs-ram-val').textContent = `${e.target.value} MB`;
  });
  document.getElementById('cs-submit-btn').addEventListener('click', async () => {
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
    } catch (e) {
      toast(String(e), 'error');
    }
  });

  document.getElementById('playit-toggle-btn').addEventListener('click', async () => {
    try {
      if (state.playit.running) {
        await invoke('stop_playit');
      } else {
        toast('Starting playit.gg tunnel...');
        await invoke('start_playit');
        state.playit.running = true;
        renderPlayitUI();
      }
    } catch (e) {
      toast(String(e), 'error');
    }
  });
  document.getElementById('playit-open-claim-btn').addEventListener('click', async () => {
    if (state.playit.claim_url) {
      await invoke('open_url', { url: state.playit.claim_url });
    }
  });
  document.getElementById('playit-copy-claim-btn').addEventListener('click', () => {
    if (state.playit.claim_url) {
      navigator.clipboard?.writeText(state.playit.claim_url);
      toast('Copied playit.gg claim URL — paste in your browser!', 'success');
    }
  });
  document.getElementById('playit-copy-addr-btn').addEventListener('click', () => {
    if (state.playit.public_address) {
      navigator.clipboard?.writeText(state.playit.public_address);
      toast(`Copied ${state.playit.public_address}`, 'success');
    }
  });

  // Fabric Server Mods panel controls
  document.querySelectorAll('#srv-mods-tabs .tab-pill').forEach((b) => {
    b.addEventListener('click', () => {
      state.srvModTab = b.dataset.srvtab;
      document.querySelectorAll('#srv-mods-tabs .tab-pill').forEach((x) => x.classList.toggle('active', x === b));
      document.getElementById('srv-mods-installed-pane').classList.toggle('hidden', state.srvModTab !== 'installed');
      document.getElementById('srv-mods-library-pane').classList.toggle('hidden', state.srvModTab !== 'library');
    });
  });
  document.getElementById('srv-import-local-btn').addEventListener('click', async () => {
    if (!state.selectedServerId) return;
    try {
      const added = await invoke('import_local_mods_to_server', { serverId: state.selectedServerId });
      if (added.length) {
        await bootstrap();
        await refreshFabricServerModsPanel();
        toast(`Added ${added.length} local mod${added.length > 1 ? 's' : ''} to Fabric server`, 'success');
      }
    } catch (e) {
      toast(String(e), 'error');
    }
  });
  document.getElementById('srv-sync-btn').addEventListener('click', async () => {
    const instId = document.getElementById('srv-sync-instance-select').value;
    if (!instId || !state.selectedServerId) {
      toast('Select a modded client instance to sync from.', 'error');
      return;
    }
    try {
      const count = await invoke('sync_instance_mods_to_server', {
        instanceId: instId,
        serverId: state.selectedServerId,
      });
      await refreshFabricServerModsPanel();
      toast(`Synced ${count} mod${count === 1 ? '' : 's'} into server/mods/`, 'success');
    } catch (e) {
      toast(String(e), 'error');
    }
  });

  const sendSrvCmd = async () => {
    const input = document.getElementById('srv-cmd-input');
    const cmd = input.value.trim();
    if (!cmd || !state.selectedServerId) return;
    try {
      await invoke('send_server_command', { serverId: state.selectedServerId, command: cmd });
      input.value = '';
    } catch (e) {
      toast(String(e), 'error');
    }
  };
  document.getElementById('srv-cmd-send-btn').addEventListener('click', sendSrvCmd);
  document.getElementById('srv-cmd-input').addEventListener('keydown', (e) => { if (e.key === 'Enter') sendSrvCmd(); });
  document.getElementById('srv-console-clear-btn').addEventListener('click', () => {
    if (state.selectedServerId) state.serverLogs[state.selectedServerId] = [];
    renderServerConsole();
  });

  // Accounts
  document.getElementById('open-add-account-btn').addEventListener('click', () => openModal('modal-add-account'));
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
      navigator.clipboard?.writeText(res.user_code).catch(() => {});
      toast(`Code ${res.user_code} copied`, 'info');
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
    navigator.clipboard?.writeText(state.logs.join('\n')).then(() => toast('Copied logs', 'success'));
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
    if (state.selectedServerId === server_id) renderServerConsole();
  });

  await listen('server-exit', (ev) => {
    const { server_id, exit_code } = ev.payload;
    state.runningServerIds.delete(server_id);
    if (!state.serverLogs[server_id]) state.serverLogs[server_id] = [];
    state.serverLogs[server_id].push({ stream: 'info', line: `[Tarn] Server exited (code ${exit_code ?? '0'})` });
    renderServersView();
  });

  await listen('playit-event', (ev) => {
    const p = ev.payload;
    state.playit.running = p.running;
    if (p.claim_url) state.playit.claim_url = p.claim_url;
    if (p.public_address) state.playit.public_address = p.public_address;
    if (!p.running) {
      state.playit.claim_url = null;
      state.playit.public_address = null;
    }
    if (p.line) appendPlayitLog(p.line);
    renderPlayitUI();
  });
}

/* ---------- Bootstrap ---------- */
async function bootstrap() {
  const payload = await invoke('get_bootstrap');
  state.data = payload.state;
  state.customFontAssets = payload.custom_font_assets || [];
  state.backgroundDataUri = payload.background_data_uri || null;
  state.sidebarMediaDataUri = payload.sidebar_media_data_uri || null;
  state.runningIds = new Set(payload.running_instance_ids || []);
  state.runningServerIds = new Set(payload.running_server_ids || []);
  state.playit = payload.playit_status || { running: false, claim_url: null, public_address: null };
  state.lanIp = payload.lan_ip || '127.0.0.1';

  document.getElementById('portable-badge').textContent = payload.is_portable ? 'Portable' : 'Standard';
  document.getElementById('data-dir-display').textContent = `Data: ${payload.data_dir}`;

  injectCustomFonts();
  applyAppearance();
  renderAccountChip();
  renderAccountsView();
  renderInstances();
  renderPlayitUI();
}

window.openModal = openModal;
window.openCreateInstanceModal = openCreateInstanceModal;
window.openCreateServerModal = openCreateServerModal;

document.addEventListener('DOMContentLoaded', async () => {
  wireEvents();
  await wireBackendEvents();
  await bootstrap();
});
