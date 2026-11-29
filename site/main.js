(() => {
  const doc = document.documentElement;
  doc.classList.add('js');
  const reduce = matchMedia('(prefers-reduced-motion: reduce)').matches;
  const fine = matchMedia('(pointer: fine)').matches;
  const $ = (s, r = document) => r.querySelector(s);
  const $$ = (s, r = document) => [...r.querySelectorAll(s)];

  // Reveal on scroll
  $$('[data-delay]').forEach(el => el.style.setProperty('--d', el.dataset.delay + 'ms'));
  const io = new IntersectionObserver(entries => entries.forEach(e => {
    if (e.isIntersecting) { e.target.classList.add('in'); io.unobserve(e.target); }
  }), { threshold: 0.15, rootMargin: '0px 0px -40px 0px' });
  $$('.reveal,.reveal-left,.reveal-right,.reveal-zoom').forEach(el => io.observe(el));

  // Scroll progress, nav state, active link
  const bar = $('.progress span'), nav = $('.nav');
  const links = $$('.nav-links a');
  const sections = links.map(a => $(a.getAttribute('href')));
  const onScroll = () => {
    const max = doc.scrollHeight - innerHeight;
    bar.style.transform = `scaleX(${max > 0 ? scrollY / max : 0})`;
    nav.classList.toggle('scrolled', scrollY > 10);
    let cur = -1;
    sections.forEach((s, i) => { if (s && s.getBoundingClientRect().top < innerHeight * 0.4) cur = i; });
    links.forEach((a, i) => a.classList.toggle('active', i === cur));
  };
  addEventListener('scroll', onScroll, { passive: true });
  onScroll();

  // Mobile menu
  const tog = $('.nav-toggle');
  const setMenu = o => {
    nav.classList.toggle('open', o);
    tog.setAttribute('aria-expanded', o);
    tog.setAttribute('aria-label', o ? 'Đóng menu' : 'Mở menu');
  };
  tog.addEventListener('click', () => setMenu(!nav.classList.contains('open')));
  links.forEach(a => a.addEventListener('click', () => setMenu(false)));
  document.addEventListener('click', e => { if (!nav.contains(e.target)) setMenu(false); });
  addEventListener('keydown', e => { if (e.key === 'Escape' && nav.classList.contains('open')) { setMenu(false); tog.focus(); } });

  // Typewriter headline
  const tt = $('.type-target');
  if (tt && !reduce) {
    const words = tt.dataset.words.split('|');
    let wi = 0, ci = words[0].length, del = true;
    const tick = () => {
      tt.textContent = words[wi].slice(0, ci);
      if (del) { ci--; if (ci < 0) { del = false; wi = (wi + 1) % words.length; ci = 0; } }
      else { ci++; if (ci > words[wi].length) { del = true; ci = words[wi].length; return setTimeout(tick, 2200); } }
      setTimeout(tick, del ? 40 : 85);
    };
    setTimeout(tick, 2600);
  }

  // Counters
  const cio = new IntersectionObserver(es => es.forEach(e => {
    if (!e.isIntersecting) return;
    const el = e.target, to = +el.dataset.count, t0 = performance.now();
    const step = t => { const p = Math.min(1, (t - t0) / 1200); el.textContent = Math.round(to * (1 - Math.pow(1 - p, 3))); if (p < 1) requestAnimationFrame(step); };
    reduce ? (el.textContent = to) : requestAnimationFrame(step);
    cio.unobserve(el);
  }));
  $$('[data-count]').forEach(el => cio.observe(el));

  // Hero 3D tilt + parallax layers
  const tilt = $('[data-tilt]');
  if (tilt && fine && !reduce) {
    const hero = $('.hero');
    const layers = $$('[data-depth]', tilt);
    hero.addEventListener('pointermove', e => {
      const r = hero.getBoundingClientRect();
      const x = (e.clientX - r.left) / r.width - 0.5, y = (e.clientY - r.top) / r.height - 0.5;
      tilt.style.transform = `rotateY(${x * 10}deg) rotateX(${-y * 8}deg)`;
      layers.forEach(l => { const d = +l.dataset.depth; l.style.transform = `translate3d(${x * d * 0.4}px,${y * d * 0.4}px,${d}px)`; });
    });
    hero.addEventListener('pointerleave', () => { tilt.style.transform = ''; layers.forEach(l => (l.style.transform = '')); });
  }

  // Rolling device ID chip
  const roll = $('.id-roll');
  if (roll && !reduce) {
    const ids = ['123 456 789', '204 118 563', '381 907 245', '512 640 078'];
    let i = 0;
    setInterval(() => {
      const target = ids[++i % ids.length];
      let n = 0;
      const scr = setInterval(() => {
        let k = 0;
        roll.textContent = target.replace(/\d/g, d => (n > (k++) * 1.2 ? d : Math.floor(Math.random() * 10)));
        if (++n > 14) { clearInterval(scr); roll.textContent = target; }
      }, 45);
    }, 3600);
  }

  // Cursor glow + card spotlight + magnetic buttons
  if (fine && !reduce) {
    const glow = $('.cursor-glow');
    addEventListener('pointermove', e => {
      document.body.classList.add('has-pointer');
      glow.style.transform = `translate(${e.clientX}px,${e.clientY}px)`;
    }, { passive: true });
    $$('.card').forEach(c => c.addEventListener('pointermove', e => {
      const r = c.getBoundingClientRect();
      c.style.setProperty('--mx', e.clientX - r.left + 'px');
      c.style.setProperty('--my', e.clientY - r.top + 'px');
    }));
    $$('.magnetic').forEach(b => {
      b.addEventListener('pointermove', e => {
        const r = b.getBoundingClientRect();
        b.style.setProperty('--x', (e.clientX - r.left - r.width / 2) * 0.18 + 'px');
        b.style.setProperty('--y', (e.clientY - r.top - r.height / 2) * 0.25 + 'px');
      });
      b.addEventListener('pointerleave', () => { b.style.setProperty('--x', '0px'); b.style.setProperty('--y', '0px'); });
    });
  }

  // Screenshot showcase tabs with autoplay
  const show = $('.showcase');
  if (show) {
    const tabs = $$('[role=tab]', show), imgs = $$('.stage-imgs img', show);
    const DUR = 5000;
    let cur = 0, timer = null, paused = false, chosen = false;
    show.style.setProperty('--dur', DUR + 'ms');
    const select = i => {
      cur = i;
      tabs.forEach((t, k) => t.setAttribute('aria-selected', k === i));
      imgs.forEach((im, k) => { im.classList.toggle('is-active', k === i); k === i ? im.removeAttribute('aria-hidden') : im.setAttribute('aria-hidden', 'true'); im.tabIndex = k === i ? 0 : -1; });
      const b = $('[aria-selected=true] .bar', show); b.style.display = 'none'; void b.offsetWidth; b.style.display = '';
    };
    const play = () => {
      clearInterval(timer);
      if (reduce || paused || chosen) return show.classList.remove('playing');
      show.classList.add('playing');
      timer = setInterval(() => select((cur + 1) % tabs.length), DUR);
    };
    tabs.forEach((t, i) => { t.setAttribute('aria-controls', 'shots'); t.addEventListener('click', () => { chosen = true; select(i); play(); }); });
    show.addEventListener('focusin', () => { paused = true; play(); });
    select(0);
    show.addEventListener('pointerenter', () => { paused = true; play(); });
    show.addEventListener('pointerleave', () => { paused = false; select(cur); play(); });
    new IntersectionObserver(([e]) => (e.isIntersecting ? play() : clearInterval(timer))).observe(show);
  }

  // Terminal typing
  const term = $('.typed');
  if (term) {
    const lines = term.dataset.lines.split('|');
    const out = [
      '<span class="ok">added 1 package · crossdesk-cli ready</span>',
      '<span class="ok">{ "renderer": "kitty", "ok": true }</span>',
      '<span class="ok">your-server.example:9099 · Connecting to 123 456 789 … password: ••••••</span>'
    ];
    const render = (done, partial) => {
      term.innerHTML = done.map((l, k) => `<span class="p">$</span> ${l}\n${out[k]}\n`).join('') +
        (partial !== undefined ? `<span class="p">$</span> ${partial}<span class="caret"></span>` : '');
    };
    if (reduce) render(lines);
    else new IntersectionObserver(([e], o) => {
      if (!e.isIntersecting) return; o.disconnect();
      let li = 0, ci = 0;
      const type = () => {
        if (li >= lines.length) return render(lines, '');
        ci++;
        render(lines.slice(0, li), lines[li].slice(0, ci));
        if (ci >= lines[li].length) { li++; ci = 0; return setTimeout(type, 700); }
        setTimeout(type, 28 + Math.random() * 40);
      };
      type();
    }, { threshold: 0.5 }).observe(term);
  }

  // Before/after compare slider
  $$('.compare').forEach(c => {
    const r = $('input', c);
    const set = v => c.style.setProperty('--pos', v + '%');
    r.addEventListener('input', () => set(r.value));
    if (!reduce) new IntersectionObserver(([e], o) => {
      if (!e.isIntersecting) return; o.disconnect();
      const t0 = performance.now();
      const anim = t => {
        const p = Math.min(1, (t - t0) / 1800), v = 50 + Math.sin(p * Math.PI * 2) * 30 * (1 - p);
        set(v); r.value = v; if (p < 1) requestAnimationFrame(anim);
      };
      requestAnimationFrame(anim);
    }, { threshold: 0.6 }).observe(c);
  });

  // Lightbox
  const lb = $('.lightbox'), lbImg = $('img', lb), lbCap = $('.lightbox-cap', lb);
  const close = () => { lb.classList.remove('open'); setTimeout(() => (lb.hidden = true), 300); opener && opener.focus(); };
  let opener = null;
  const open = img => {
    opener = img; lbImg.src = img.currentSrc || img.src; lbImg.alt = img.alt;
    const cap = img.closest('figure')?.querySelector('figcaption');
    lbCap.textContent = cap ? cap.textContent : img.alt;
    lb.hidden = false; requestAnimationFrame(() => lb.classList.add('open'));
    $('.lightbox-close').focus();
  };
  $$('[data-zoom]').forEach(img => {
    img.setAttribute('role', 'button');
    if (!img.closest('.stage-imgs')) img.tabIndex = 0;
    img.addEventListener('click', () => open(img));
    img.addEventListener('keydown', e => { if (e.key === 'Enter' || e.key === ' ') { e.preventDefault(); open(img); } });
  });
  lb.addEventListener('click', e => { if (e.target !== lbImg) close(); });
  addEventListener('keydown', e => {
    if (lb.hidden) return;
    if (e.key === 'Escape') close();
    else if (e.key === 'Tab') { e.preventDefault(); $('.lightbox-close').focus(); }
  });
})();
