(function () {
  var $ = function (s, r) { return (r || document).querySelector(s); }, $$ = function (s, r) { return [].slice.call((r || document).querySelectorAll(s)); };
  var root = document.documentElement, still = matchMedia('(prefers-reduced-motion:reduce)').matches;
  var clamp = function (v) { return v < 0 ? 0 : v > 1 ? 1 : v; }, ease = function (t) { return t * t * (3 - 2 * t); };
  var UPRIGHT = '(max-width:560px),(max-width:860px) and (min-height:501px)';      /* the phone's composition, as in page.css */
  var M = window.OrvixMachine, small = matchMedia(UPRIGHT).matches, low = matchMedia('(max-height:500px)').matches;
  /* The last act is longer than a phone, so there it scrolls like any page. */
  if (small || low) { $('#install').dataset.scAct = 'flow'; $('#install').removeAttribute('data-sc-span'); }
  var sc = ScrollCraft.mount(document.body);
  var P = function (el) { return parseFloat(el.style.getPropertyValue('--sc-p')) || 0; };
  var near = function (el, by) { var r = el.getBoundingClientRect(), h = innerHeight; return r.top < h * (1 + by) && r.bottom > -h * by; };

  /* ---------------------------------------------------------------- colour */
  var C = [ /* name, on dark, as a fill behind white, swatch, wallpaper */
    ['Vermilion', '#ef5b30', '#c64c28', '#e4572e'], ['Indigo', '#8f9df5', '#4a5dd8', '#4a5dd8'], ['Teal', '#3fb3b1', '#1a7676', '#1f8c8c'],
    ['Moss', '#62b87b', '#367a49', '#3f8f55'], ['Amber', '#e8a72c', '#96620a', '#d9930f'], ['Plum', '#bb87e2', '#8b4bb8', '#8b4bb8']];
  var rgb = function (h) { return [1, 3, 5].map(function (i) { return parseInt(h.substr(i, 2), 16) / 255; }); };
  var accent = rgb('#ef5b30'), accentTo = accent.slice(), colour = 0;
  function setColour(i) {
    if (i === colour) return; colour = i;
    root.style.setProperty('--sc-accent', C[i][1]); root.style.setProperty('--fill', C[i][2]); accentTo = rgb(i ? C[i][3] : C[i][1]);
    $('#cname').textContent = C[i][0];
    $$('#swatches button').forEach(function (b, n) { b.setAttribute('aria-pressed', n === i); });
  }

  /* ----------------------------------------------------------- the folds */
  var F = window.OrvixFolds, far = F($('#far'), 0, 2, true), mid = far && F($('#mid'), 3, 3), nearF = far && F($('#near'), 4, 6), end = far && F($('#end'), 0, 6, true);
  if (!far) root.classList.add('no-gl');
  var hero = $('#top'), last = $('#install'), px = .74, py = 0, pxTo = .74, pyTo = 0, glow = 0, glowTo = 0, t0 = performance.now(), on = still ? 1 : 0;
  addEventListener('pointermove', function (e) { if (e.pointerType !== 'mouse') return; pxTo = e.clientX / innerWidth; pyTo = e.clientY / innerHeight - .5; glowTo = 1; }, { passive: true });
  var cal = $('.win--cal'), clk = $('.win--clock'), term = $('.win--term');
  function folds(now) {
    var a = still ? 1 : .07, i, t = still ? 4 : (now - t0) / 1000;
    px += (pxTo - px) * a; py += (pyTo - py) * a; glow += (glowTo - glow) * a * .6;
    for (i = 0; i < 3; i++) accent[i] += (accentTo[i] - accent[i]) * .12;
    on = still ? 1 : clamp((now - t0 - 120) / 1700);
    var light = 1 - Math.pow(1 - on, 3), up = (1 - light) * .22;
    if (near(hero, 0)) {
      var p = P(hero), q = p * p * (still ? 1 : 1), par = still ? 0 : (px - .5);
      var off = [-.05 * p + up * .1, -.1 * p + up * .3, -.2 * p + up * .5, -.3 * q - .12 * p + up * .9, -.68 * q + up * 1.3 + py * .012, -.92 * q + up * 1.7 + py * .02, -1.24 * q + up * 2.1 + py * .03];
      if (phone) { var d = cal.offsetTop / innerHeight - .5; off[2] += .08 + d; off[3] += .16 + d; off[4] += .16 + d; off[5] += .14 + d; off[6] += .1 + d; }
      var o = { t: t, light: light, px: px, glow: glow, accent: accent, off: off };
      if (far) { far.draw(o); mid.draw(o); o.light = light * (1 + 1.7 * p); nearF.draw(o); }
      var rise = (1 - light) * 26, h = innerHeight / 100;
      cal.style.transform = 'translate3d(' + (-par * 14).toFixed(1) + 'px,' + ((rise - 14 * p) * h - py * 8).toFixed(1) + 'px,0)';
      clk.style.transform = 'translate3d(' + (-par * 22).toFixed(1) + 'px,' + ((rise * 1.4 - 22 * p) * h - py * 12).toFixed(1) + 'px,0)';
      term.style.transform = 'translate3d(' + (-par * 38).toFixed(1) + 'px,' + ((rise * 1.9 - 34 * p) * h - py * 22).toFixed(1) + 'px,0)';
    }
    if (end && near(last, .1)) {
      var e = ease(clamp(1 - last.getBoundingClientRect().top / innerHeight));
      var s = (1 - e) * .6; if (still) s = 0;
      end.draw({ t: t, light: .35 + .5 * e, px: px, glow: glow * .8, accent: accent, off: [.02 + s * .2, .04 + s * .4, .06 + s * .6, .08 + s * .8, .1 + s, .12 + s * 1.2, .14 + s * 1.4] });
    }
  }

  /* ---------------------------------------- 512 bytes, 32 across, 16 down */
  var HEX = 'fafc31c08ed88ec08ed0bc0070fb8816b77cbeba7ce88c00b441bbaa558a16b77ccd13721581fb55aa750fbe9c7db4428a16b77ccd137263eb58b4088a16b77c31ff8ec7cd13725380e13f88c8a2b87c88f0fec0a2b97c31c08ec066a1a47d6631d2660fb61eb87c66f7f34288d16631d2660fb61eb97c66f7f388d688c5c0e40608e1bb0080b402b0048a16b77ccd1372098a16b77cea00800000bece7ce80300f4ebfd5053ac84c07409b40ebb0700cd10ebf25b58c38012024f727669783a206c6f6164696e672e2e2e0d0a004f727669783a206469736b206572726f720d0a00'
    + '0'.repeat(356) + '534c5431000000001000040000800000010000000000000000004f525649582d564f4c554d452d31';
  HEX += '0'.repeat(1020 - HEX.length) + '55aa';
  var bytes = []; for (var b = 0; b < 1024; b += 2) bytes.push(parseInt(HEX.substr(b, 2), 16));
  var cv = $('#bytes'), g = cv.getContext('2d'), box = $('#machine'), key = '', live = false;
  var order = bytes.map(function (v, i) { var x = i % 32, y = i >> 4 >> 1, n = Math.sin(i * 91.7) * 43758.5; return clamp((Math.hypot((31 - x) * .62, 15 - y) / 24.5) * .9 + (n - Math.floor(n)) * .1); });
  function draw() {
    var p = P(box), w = cv.clientWidth, h = cv.clientHeight, d = Math.min(devicePixelRatio || 1, 2);
    if (!w) return;
    var ready = M.state === 'live', turn = clamp((p - .46) / .19), k = [p.toFixed(4), w, h, ready, colour, document.fonts.status].join();
    if (turn >= 1) { cv.style.visibility = 'hidden'; key = ''; return; }
    cv.style.visibility = '';
    if (k === key && !(turn > 0 && ready)) return; key = k;
    if (cv.width !== Math.round(w * d) || cv.height !== Math.round(h * d)) { cv.width = Math.round(w * d); cv.height = Math.round(h * d); }
    g.setTransform(d, 0, 0, d, 0, 0); g.clearRect(0, 0, w, h);
    var cw = w / 32, ch = h / 16, head = clamp((p - .2) / .2) * 512, acc = C[colour][1], src = M.canvas;
    var mono = Math.min(cw * .62, ch * .5); g.textAlign = 'center'; g.textBaseline = 'middle';
    g.font = mono.toFixed(1) + 'px "JetBrains Mono",monospace';
    for (var i = 0; i < 512; i++) {
      var x = i % 32, y = i >> 5, v = bytes[i], f = clamp((turn * 1.28 - order[i]) / .28);
      if (f >= 1 && ready) continue;                     /* open: the machine is right behind */
      var X = x * cw, Y = y * ch, hot = i === 0 || (i >= 186 && i < 203) || i > 509;
      var stage = i === 0 ? .23 : i > 509 ? .35 : .29, lit = hot && p > stage - .005;
      if (f < .5) {
        var s = Math.cos(f * Math.PI), read = i < head;
        g.fillStyle = '#0c0c0f'; g.fillRect(X, Y, cw + .6, ch + .6);
        if (f > 0) { g.fillStyle = acc; g.globalAlpha = f * 1.3; g.fillRect(X + cw * (1 - s) / 2, Y, cw * s, ch); g.globalAlpha = 1; }
        if (read && i > head - 9) { g.fillStyle = acc; g.globalAlpha = (1 - (head - i) / 9) * .8; g.fillRect(X, Y, cw + .5, ch + .5); g.globalAlpha = 1; }
        if (lit) { g.fillStyle = C[colour][2]; g.fillRect(X, Y, cw + .5, ch + .5); }
        var text = lit && i >= 186 && i < 203;
        g.fillStyle = lit ? '#fff' : i > 509 && p < .2 ? acc : 'rgba(247,245,240,' + (v ? (read ? .92 : p < .2 ? .62 : .34) : (read ? .26 : .13)) + ')';
        g.save(); g.translate(X + cw / 2, Y + ch / 2 + mono * .04); g.scale(s, 1);
        g.fillText(text ? String.fromCharCode(v) : (v < 16 ? '0' : '') + v.toString(16).toUpperCase(), 0, 0); g.restore();
      } else {
        var o = -Math.cos(f * Math.PI);
        g.fillStyle = '#0c0c0f'; g.fillRect(X, Y, cw + .6, ch + .6);
        if (ready) g.drawImage(src, x * src.width / 32, y * src.height / 16, src.width / 32, src.height / 16, X + cw * (1 - o) / 2, Y, cw * o + .5, ch + .5);
        else { g.fillStyle = '#19181d'; g.fillRect(X + cw * (1 - o) / 2, Y + 1, Math.max(0, cw * o - 1), ch - 1); }
      }
    }
  }

  var save = navigator.connection && navigator.connection.saveData, phone = matchMedia(UPRIGHT).matches;
  M.onstate = function (s) { key = ''; root.dataset.machine = s; };
  var note = $('#note'), noteWas = note.innerHTML;
  M.onkept = function (app) { note.innerHTML = '<b></b> is locked in the demo. <a href="#install">Put Orvix on a computer</a> and it opens. It is free.'; $('b', note).textContent = app; };
  M.onfull = function () { note.textContent = 'Everything is unlocked, until it restarts.'; };
  $('#again').addEventListener('click', function () { note.innerHTML = noteWas; });
  $$('[data-type]').forEach(function (b) { b.addEventListener('click', function () { M.type(b.dataset.type); }); });

  /* --------------------------------------------------------- six colours */
  var pal = $('#colours'), seq = [0, 1, 2, 3, 4, 5, 0], slides = $('#slides'), sw = $('#swatches');
  seq.forEach(function (c, n) {
    var im = new Image(); im.alt = ''; im.decoding = 'async'; im.dataset.src = 'assets/theme/' + C[c][0].toLowerCase() + (phone ? '-m' : '') + '.webp?22'; slides.appendChild(im);
    if (n) im.style.clipPath = 'polygon(0 0,0 0,0 0,0 0)';
  });
  C.forEach(function (c, i) {
    var b = document.createElement('button'); b.type = 'button'; b.style.setProperty('--c', c[3]); b.setAttribute('aria-label', c[0]); b.setAttribute('aria-pressed', !i);
    b.addEventListener('click', function () { var top = pal.getBoundingClientRect().top + scrollY, run = pal.offsetHeight - innerHeight; scrollTo({ top: top + run * at(i || (P(pal) > .5 ? 6 : 0)), behavior: still ? 'auto' : 'smooth' }); });
    sw.appendChild(b);
  });
  function at(n) { return n / 6 * .92 + (n ? .012 : 0); }
  function colours() {
    if (near(pal, 1) && !slides.dataset.on) { slides.dataset.on = 1; $$('img', slides).forEach(function (i) { i.src = i.dataset.src; }); }
    if (!near(pal, 0)) { setColour(0); return; }
    var p = P(pal), r = pal.getBoundingClientRect(), now = 0;
    for (var n = 1; n < 7; n++) {
      var k = ease(clamp((p - (at(n) - .1)) / .1)), a = k * 136 - 36, im = slides.children[n];
      if (k > .5) now = n;
      im.style.clipPath = still ? (k > .5 ? 'none' : 'polygon(0 0,0 0,0 0)') : 'polygon(0 0,' + (a + 36) + '% 0,' + a + '% 100%,0 100%)';
    }
    setColour(r.bottom < innerHeight * .5 ? 0 : seq[now]);
  }

  /* ------------------------------------------------------------- the rail */
  var links = $$('.rail>a[href]:not(.rail__mark)'), here = $('.rail__here'), secs = links.map(function (a) { return $(a.getAttribute('href')); }), cur = -2;
  function rail() {
    var c = -1; secs.forEach(function (s, i) { if (s.getBoundingClientRect().top < innerHeight * .5) c = i; });
    if (c === cur) return; cur = c;
    links.forEach(function (a, i) { if (i === c) a.setAttribute('aria-current', 'true'); else a.removeAttribute('aria-current'); });
    here.style.opacity = c < 0 ? 0 : 1;
    if (c >= 0) here.style.transform = 'translate(' + (phone ? links[c].offsetLeft : 0) + 'px,' + (phone ? 0 : links[c].offsetTop) + 'px)';
  }
  addEventListener('resize', function () { cur = -2; phone = matchMedia(UPRIGHT).matches; key = ''; });
  /* Arriving at the machine by link means wanting to use it. */
  $$('a[href="#machine"]').forEach(function (a) {
    a.addEventListener('click', function (e) { e.preventDefault(); M.start(); var r = box.getBoundingClientRect(); scrollTo({ top: r.top + scrollY + (box.offsetHeight - innerHeight) * .82, behavior: still ? 'auto' : 'smooth' }); history.replaceState(null, '', '#machine'); });
  });
  /* A link from somewhere else, or a short one like /demo, to a part of the page. */
  /* At once, and again when everything has arrived and the browser has made its own jump, which lands where
     the part begins. Not if somebody has started reading by then. */
  var linked = /^#[a-z]+$/.test(location.hash) && $(location.hash), moved = false;
  function land() {
    if (!linked || moved) return;
    if (linked === box) M.start();
    scrollTo({ top: linked.getBoundingClientRect().top + scrollY + (linked === box ? (box.offsetHeight - innerHeight) * .82 : 0), behavior: 'instant' });
  }
  ['wheel', 'touchstart', 'keydown', 'pointerdown'].forEach(function (e) { addEventListener(e, function () { moved = true; }, { passive: true, once: true }); });
  setTimeout(land, 0);
  addEventListener('load', function () { setTimeout(land, 80); });
  function clock() {
    var d = new Date(); $('.rail__clock b').textContent = ('0' + d.getHours()).slice(-2) + ':' + ('0' + d.getMinutes()).slice(-2);
    $('.rail__clock span').textContent = d.getDate() + ' ' + ['Jan', 'Feb', 'Mar', 'Apr', 'May', 'Jun', 'Jul', 'Aug', 'Sep', 'Oct', 'Nov', 'Dec'][d.getMonth()];
    $('.rail__clock').dateTime = d.toISOString();
  }
  clock(); setInterval(clock, 5000);

  /* ------------------------------------------ two places on the disk */
  var sl = $('#slots'), A = $('[data-slot=a]'), B = $('[data-slot=b]'), said = $('#slotsay'), busy = 0, turnN = 0;
  function put(s, cls, em, f, d) { s.className = 'slot ' + (cls || ''); $('em', s).textContent = em; s.style.setProperty('--d', (d || .4) + 's'); s.style.setProperty('--f', f); }
  $$('[data-up]').forEach(function (b) {
    b.addEventListener('click', function () {
      var bad = b.dataset.up === 'bad', run = ++busy, from = turnN % 2 ? B : A, to = turnN % 2 ? A : B;
      var step = function (ms, f) { setTimeout(function () { if (run === busy) f(); }, ms); };
      put(from, '', 'Running', 1); put(to, '', 'Arriving', 0, 0); said.textContent = 'The new version is written where nothing is running.';
      step(60, function () { put(to, '', 'Arriving', 1, 1.6); });
      step(1900, function () { put(from, 'idle', 'Kept', 1); put(to, 'trial', 'On trial', 1); said.textContent = 'It starts, on trial. The old one is still there.'; });
      if (bad) {
        step(3900, function () { put(to, 'dead', 'Stopped', 1); said.textContent = 'It hangs. Somebody turns the machine off and on.'; });
        step(6100, function () { put(from, '', 'Running', 1); put(to, '', 'Free', 0); said.textContent = 'The old one is back, with every file where it was.'; });
      } else step(4300, function () { put(to, '', 'Running', 1); put(from, 'idle', 'Kept', 1); turnN++; said.textContent = 'Ten seconds have passed. It stays, and the old one is kept.'; });
    });
  });

  /* ---------------------------------------------------------- one loop */
  function frame(now) {
    requestAnimationFrame(frame);
    if (document.hidden) return;
    folds(now); rail(); colours();
    if (near(box, 1.1) && M.state === 'off' && !M.asked) { M.asked = true; if (phone || low || save || typeof DecompressionStream === 'undefined') { $('#power').hidden = false; $('#log').textContent = 'Off'; } else M.start(); }
    if (near(box, .1)) draw();
    var see = near(box, 0); if (see !== live) { live = see; M.visible(see); if (!see) M.release(); }
    /* Before the tiles have turned, the machine is not for touching. */
    box.classList.toggle('usable', P(box) > .64);
  }
  requestAnimationFrame(frame);
  window.__orvix = { sc: sc, M: M };
})();
