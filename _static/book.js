// The Khymera manual's page script (tools/docs_site/book.py): the side bar tree, search, copy buttons, filters, the theme
// and "on this page". Every page reads fine without it; it only adds the conveniences.
(function () {
  'use strict';
  const doc = document.documentElement;
  const tree = document.querySelector('nav.tree');
  const up = tree ? tree.dataset.up : '.';
  const here = tree ? tree.dataset.here : '';
  const ICON_CHEVRON = '<svg class="icon" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="M9 6l6 6l-6 6"/></svg>';
  const esc = s => String(s).replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' }[c]));
  const store = {
    get(k) { try { return localStorage.getItem(k); } catch (e) { return null; } },
    set(k, v) { try { localStorage.setItem(k, v); } catch (e) { /* private window: no memory, still works */ } }
  };

  // ---- the theme: auto (the system's), light or dark; remembered
  const themeBtn = document.querySelector('button.theme');
  if (themeBtn) themeBtn.addEventListener('click', () => {
    const dark = doc.dataset.theme ? doc.dataset.theme === 'dark' : matchMedia('(prefers-color-scheme: dark)').matches;
    doc.dataset.theme = dark ? 'light' : 'dark';
    store.set('khy-manual-theme', doc.dataset.theme);
    store.set('theme', doc.dataset.theme); // the website's own pages on the same address
  });

  // ---- the side bar: parts, chapters and sections from nav.js, the current page's path open
  if (tree && typeof NAV !== 'undefined') {
    const path = [];
    const find = (nodes, trail) => {
      for (const n of nodes) {
        if (n.u === here) { path.push(...trail, n); return true; }
        if (n.c && find(n.c, [...trail, n])) return true;
      }
      return false;
    };
    find(NAV, []);
    const onPath = new Set(path.map(n => n.u));
    const remembered = new Set((store.get('khy-manual-open') || '').split('|').filter(Boolean));
    const item = (n, depth) => {
      const kids = n.c && n.c.length;
      const open = onPath.has(n.u) || remembered.has(n.u) || depth === 0;
      const cls = (depth === 0 ? 'part ' : '') + (open && kids ? 'open' : '');
      const ic = n.i ? `<svg class="icon" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">${(window.ICONS || {})[n.i] || ''}</svg>` : '';
      const a = `<a href="${up}/${n.u}"${n.u === here ? ' class="here" aria-current="page"' : onPath.has(n.u) ? ' class="on-path"' : ''}>${depth === 0 ? ic : ''}${esc(n.t)}</a>`;
      const tw = kids && depth > 0 ? `<button type="button" class="tw" aria-label="Show or hide its pages" aria-expanded="${open}">${ICON_CHEVRON}</button>` : '';
      // Big folders (the lessons, the C++ headers) draw their children only when opened.
      const inner = kids && (open || n.c.length < 40) ? '<ul>' + n.c.map(c => item(c, depth + 1)).join('') + '</ul>' : '';
      return `<li class="${cls}" data-u="${esc(n.u)}"><div class="row">${a}${tw}</div>${inner}</li>`;
    };
    tree.innerHTML = '<ul>' + NAV.map(n => item(n, 0)).join('') + '</ul>';
    const byU = {};
    const index = (nodes) => { for (const n of nodes) { byU[n.u] = n; if (n.c) index(n.c); } };
    index(NAV);
    tree.addEventListener('click', e => {
      const b = e.target.closest('button.tw');
      if (!b) return;
      const li = b.closest('li');
      const open = !li.classList.contains('open');
      li.classList.toggle('open', open);
      b.setAttribute('aria-expanded', open);
      if (open && !li.querySelector('ul')) {
        const n = byU[li.dataset.u];
        const depth = li.closest('ul ul ul') ? 3 : 2;
        li.insertAdjacentHTML('beforeend', '<ul>' + n.c.map(c => item(c, depth)).join('') + '</ul>');
      }
      if (open) remembered.add(li.dataset.u); else remembered.delete(li.dataset.u);
      store.set('khy-manual-open', [...remembered].slice(-40).join('|'));
    });
    const me = tree.querySelector('a.here');
    if (me) me.scrollIntoView({ block: 'center' });
  }

  // ---- phones: the side bar slides in
  const menu = document.querySelector('button.menu');
  if (menu) menu.addEventListener('click', () => document.body.classList.toggle('nav-open'));
  document.addEventListener('click', e => {
    if (document.body.classList.contains('nav-open') && !e.target.closest('.sidebar') && !e.target.closest('button.menu'))
      document.body.classList.remove('nav-open');
  });

  // ---- search: search.js (every page's words) loads the first time the box is used
  let loading = null;
  const loadIndex = () => loading || (loading = new Promise(ok => {
    if (typeof PAGES !== 'undefined') return ok();
    const s = document.createElement('script');
    s.src = up + '/search.js';
    s.onload = () => ok();
    s.onerror = () => ok();
    document.head.appendChild(s);
  }));
  const words = q => q.toLowerCase().split(/\s+/).filter(w => w.length > 0);
  function find(q, max) {
    const ws = words(q);
    if (!ws.length || typeof PAGES === 'undefined') return [];
    const hits = [];
    for (const p of PAGES) {
      const t = p.t.toLowerCase(), x = (p.x || '').toLowerCase();
      const hs = (p.h || []).map(h => h[1].toLowerCase());
      let score = 0, ok = true;
      for (const w of ws) {
        let s = 0;
        if (t === w) s += 60; else if (t.startsWith(w)) s += 30; else if (t.includes(w)) s += 20;
        for (const h of hs) if (h.includes(w)) { s += 6; break; }
        let k = 0, at = x.indexOf(w);
        while (at >= 0 && k < 20) { k++; at = x.indexOf(w, at + w.length); }
        s += Math.min(k, 20) * 0.6;
        if (!s) { ok = false; break; }
        score += s;
      }
      if (!ok) continue;
      if (/^reference\/cpp\//.test(p.u)) score *= 0.6;
      if (/^lessons\//.test(p.u)) score *= 0.85;
      let head = null;
      for (const h of p.h || []) if (ws.every(w => h[1].toLowerCase().includes(w))) { head = h; break; }
      const at = x.indexOf(ws[0]);
      hits.push({ p, score, head, snip: at >= 0 ? (p.x || '').substr(Math.max(0, at - 70), 190) : (p.x || '').substr(0, 160) });
    }
    hits.sort((a, b) => b.score - a.score);
    return hits.slice(0, max);
  }
  const mark = (text, ws) => {
    let h = esc(text);
    for (const w of ws) if (w.length > 1) h = h.replace(new RegExp('(' + w.replace(/[.*+?^${}()|[\]\\]/g, '\\$&') + ')', 'ig'), '<mark>$1</mark>');
    return h;
  };
  const href = (hit) => up + '/' + hit.p.u + (hit.head ? '#' + hit.head[0] : '');

  const box = document.querySelector('.search input');
  const results = document.querySelector('.search .results');
  if (box && results) {
    let sel = -1;
    const show = async () => {
      await loadIndex();
      const q = box.value.trim();
      if (!q) { results.hidden = true; return; }
      const hits = find(q, 12), ws = words(q);
      sel = -1;
      results.innerHTML = hits.length ? hits.map(h =>
        `<a href="${href(h)}"><small class="where">${esc(h.p.p || '')}</small><b>${mark(h.p.t, ws)}${h.head ? ' › ' + mark(h.head[1], ws) : ''}</b>` +
        `<small>…${mark(h.snip, ws)}…</small></a>`).join('') +
        `<a href="${up}/search.html?q=${encodeURIComponent(q)}"><small>Every result for “${esc(q)}” →</small></a>`
        : `<div class="none">Nothing found for “${esc(q)}”. Try fewer or other words.</div>`;
      results.hidden = false;
    };
    box.addEventListener('focus', loadIndex);
    box.addEventListener('input', show);
    box.addEventListener('keydown', e => {
      const links = [...results.querySelectorAll('a')];
      if (e.key === 'ArrowDown' || e.key === 'ArrowUp') {
        e.preventDefault();
        sel = Math.max(0, Math.min(links.length - 1, sel + (e.key === 'ArrowDown' ? 1 : -1)));
        links.forEach((a, i) => a.classList.toggle('on', i === sel));
      } else if (e.key === 'Enter' && sel >= 0 && links[sel]) {
        e.preventDefault(); location.href = links[sel].href;
      } else if (e.key === 'Escape') { results.hidden = true; box.blur(); }
    });
    document.addEventListener('click', e => { if (!e.target.closest('.search')) results.hidden = true; });
  }
  document.addEventListener('keydown', e => {
    if (e.key === '/' && !/input|textarea/i.test(document.activeElement.tagName)) {
      e.preventDefault();
      if (document.body.clientWidth < 900) document.body.classList.add('nav-open');
      if (box) box.focus();
    }
  });

  // ---- the search page (search.html?q=...)
  const hitsEl = document.getElementById('hits');
  if (hitsEl) {
    const q = new URLSearchParams(location.search).get('q') || '';
    if (box) box.value = q;
    loadIndex().then(() => {
      const ws = words(q), hits = find(q, 200);
      const count = document.getElementById('search-count');
      if (count) count.textContent = q ? `${hits.length} pages for “${q}”` : 'Type words in the box.';
      hitsEl.innerHTML = hits.map(h => {
        const heads = (h.p.h || []).filter(x => ws.some(w => x[1].toLowerCase().includes(w))).slice(0, 4);
        return `<div class="hit"><a class="t" href="${up}/${h.p.u}">${mark(h.p.t, ws)}</a><span class="where">${esc(h.p.p || '')}</span>` +
          (heads.length ? `<div class="heads">${heads.map(x => `<a href="${up}/${h.p.u}#${x[0]}">§ ${mark(x[1], ws)}</a>`).join('')}</div>` : '') +
          `<p>…${mark(h.snip, ws)}…</p></div>`;
      }).join('');
    });
  }

  // ---- copy buttons on code
  document.addEventListener('click', e => {
    const b = e.target.closest('button.copy');
    if (!b) return;
    const code = b.closest('.code').querySelector('pre code').innerText;
    const done = () => { b.classList.add('done'); b.querySelector('span').textContent = 'Copied'; setTimeout(() => { b.classList.remove('done'); b.querySelector('span').textContent = 'Copy'; }, 1500); };
    if (navigator.clipboard && window.isSecureContext) navigator.clipboard.writeText(code).then(done, () => fallback(code, done));
    else fallback(code, done);
  });
  function fallback(text, done) {
    const t = document.createElement('textarea');
    t.value = text; t.style.position = 'fixed'; t.style.opacity = '0';
    document.body.appendChild(t); t.select();
    try { document.execCommand('copy'); done(); } catch (e) { /* the text stays selectable */ }
    t.remove();
  }

  // ---- filter boxes (API tables, the function index, the C++ headers)
  for (const input of document.querySelectorAll('input[data-filter]')) {
    const items = [...document.querySelectorAll(input.dataset.filter)];
    input.addEventListener('input', () => {
      const ws = words(input.value);
      for (const it of items) {
        const t = it.textContent.toLowerCase();
        it.style.display = ws.every(w => t.includes(w)) ? '' : 'none';
      }
      for (const h of document.querySelectorAll('.index-list')) {
        const any = [...h.children].some(li => li.style.display !== 'none');
        h.style.display = any ? '' : 'none';
        const prev = h.previousElementSibling;
        if (prev && prev.tagName === 'H2') prev.style.display = any ? '' : 'none';
      }
    });
  }

  // ---- on this page: the heading in view is lit
  const tocLinks = [...document.querySelectorAll('.toc a')];
  if (tocLinks.length && 'IntersectionObserver' in window) {
    const byId = new Map(tocLinks.map(a => [decodeURIComponent(a.hash.slice(1)), a]));
    const seen = new Map();
    const io = new IntersectionObserver(entries => {
      for (const en of entries) seen.set(en.target.id, en.isIntersecting);
      const first = [...byId.keys()].find(id => seen.get(id));
      if (first) tocLinks.forEach(a => a.classList.toggle('on', a === byId.get(first)));
    }, { rootMargin: '-60px 0px -60% 0px' });
    for (const id of byId.keys()) { const h = document.getElementById(id); if (h) io.observe(h); }
  }
})();
