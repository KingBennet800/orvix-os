/* The live machine: Orvix's own disk image, started in v86.
 *
 * v86 brings a PC with a PS/2 mouse, which only knows how far it moved. So the
 * page keeps count: once it has pushed the pointer into the corner it knows
 * where it is, and every step after that is exact. */
(function () {
  var $ = function (id) { return document.getElementById(id); };
  var screen = $('screen'), glass = $('glass'), log = $('log'), soft = $('soft'), power = $('power');
  var canvas = document.querySelector('#vga canvas');
  var small = matchMedia('(max-width:860px),(max-height:500px)').matches;
  var W = small ? 800 : 1280, H = small ? 600 : 800;    /* Orvix's own units; it says when they change */
  var M = window.OrvixMachine = { state: 'off', canvas: canvas, onstate: function () {}, onkept: function () {}, onfull: function () {}, onplay: function () {} };
  var emu, disk, code, go = 0, want = false, line = '', term = [44, 90], gx = 0, gy = 0, homed = false, buttons = [false, false, false], pumping = 0;
  document.getElementById('machine').style.setProperty('--ar', W / H);

  function say(t) { log.textContent = t; }
  function state(s) { M.state = s; screen.classList.toggle('live', s === 'live'); M.onstate(s); }

  /* Both big files are packed. Some servers unpack them on the way, so look. */
  function get(url) {
    return fetch(url).then(function (r) {
      if (!r.ok) throw new Error(r.status + ' for ' + url);
      return r.arrayBuffer();
    }).then(function (b) {
      var u = new Uint8Array(b);
      if (u[0] !== 0x1f || u[1] !== 0x8b) return b;
      return new Response(new Blob([b]).stream().pipeThrough(new DecompressionStream('gzip'))).arrayBuffer();
    });
  }
  function script(src) {
    return new Promise(function (ok, no) { var s = document.createElement('script'); s.src = src; s.onload = ok; s.onerror = function () { no(new Error(src)); }; document.head.appendChild(s); });
  }

  M.start = function () {
    if (M.state !== 'off') return;
    var my = ++go; power.hidden = true; state('loading'); say('Fetching a computer, 1.8 MB');
    Promise.all([get('machine/orvix.bin'), get('machine/v86.bin'), window.V86 ? 0 : script('machine/libv86.js')]).then(function (r) {
      if (my !== go) return;                    /* turned off before it came */
      disk = r[0]; code = r[1]; if (want) boot(); else say('Ready');
    }).catch(function (e) {
      if (my !== go) return;
      console.error(e); state('off'); power.hidden = false; say('It did not arrive. Try again?');
    });
  };

  /* ---- its internet. The PC has a network card, and v86 takes what Orvix sends
   * to a site apart and asks for it here. A page may read what GitHub has, which
   * is what the App Store wants. The rest goes through relay.php, which knows a
   * few sites. Anything else gets a page that says so. */
  var STORE = 'https://raw.githubusercontent.com/KingBennet800/orvix-os/updates/apps/';
  function own(status, title, text) {
    return { status: status, statusText: 'No', url: '', headers: { 'content-type': 'text/html; charset=utf-8' },
      body: new Response('<title>' + title + '</title><h2>' + title + '</h2><p>' + text + '<h3>What does open</h3><ul>' +
        '<li><a href="https://en.wikipedia.org/wiki/Main_Page">Wikipedia</a><li><a href="https://bennettholland.com/">bennettholland.com</a>' +
        '<li><a href="https://example.com/">example.com</a></ul>').body };
  }
  var NO = {
    site: ['Not in this demo', 'The demo only opens a few sites. <b>Install Orvix</b> and its browser opens any of them.'],
    much: ['That is enough for now', 'The demo can only fetch so much, for everybody together. Try again in a minute, or <b>install Orvix</b>, which has no such limit.'],
    long: ['Too big for this demo', 'Installed, Orvix takes files of any size it has room for.'],
    slow: ['That took too long', 'The site did not answer in time. Try again?'],
    down: ['The site did not answer', 'It may be down. Try again later?'],
    send: ['Not in this demo', 'It can only read. Forms that send something, and signing in, need Orvix on a computer.']
  };
  function no(why) { var w = NO[why] || NO.down; return own(why === 'much' ? 429 : 403, w[0], w[1]); }
  function online(url, how) {
    var u = String(url).replace(/^http:/, 'https:'), ask = {};
    if (how && how.method && !/^get$/i.test(how.method)) return Promise.resolve(no('send'));
    if (u.indexOf(STORE) === 0) {
      if (/doom/.test(u)) say('Fetching Doom, 1.9 MB');
      /* This site has a copy of each, for where GitHub is kept out. Orvix checks what comes. */
      var here = function () { return fetch('machine/' + u.slice(STORE.length)); };
      return fetch(u, { credentials: 'omit' }).then(function (r) { return r.ok ? r : here(); }, here);
    }
    ask = { credentials: 'omit', headers: { 'X-Orvix': '1' } };
    if (how && how.headers && how.headers.get('accept')) ask.headers.Accept = how.headers.get('accept');
    return fetch('relay.php?u=' + encodeURIComponent(u), ask).then(function (r) {
      var h = r.headers, is = h.get('x-relay-status'), out = {};
      if (!is) return no(h.get('x-relay-why'));
      [['content-type', 'type'], ['location', 'location'], ['content-disposition', 'file']].forEach(function (k) { var v = h.get('x-relay-' + k[1]); if (v) out[k[0]] = v; });
      return { status: +is, statusText: 'OK', url: u, headers: out, body: r.body, arrayBuffer: function () { return r.arrayBuffer(); } };
    }, function () { return no('down'); });
  }

  function boot() {
    var me, wasm = code, hd = disk; code = disk = null;      /* the only copy: it is 64 MB */
    playing(false); state('booting'); homed = 0; line = ''; line_ = []; buttons = [false, false, false];
    emu = me = new window.V86({
      wasm_fn: function (env) { return WebAssembly.instantiate(wasm, env).then(function (m) { return m.instance.exports; }); }, memory_size: 64 << 20, vga_memory_size: (small ? 2 : 16) << 20,
      screen_container: $('vga'), bios: { url: 'machine/seabios.bin' }, vga_bios: { url: 'machine/vgabios.bin' },
      hda: { buffer: hd }, disable_speaker: false, autostart: false,
      net_device: { type: 'ne2k', relay_url: 'fetch' }
    });
    emu.add_listener('emulator-loaded', function () {
      me.loaded = true; if (me !== emu) return end(me);
      if (emu.network_adapter) emu.network_adapter.fetch = online; emu.keyboard_set_enabled(false); emu.mouse_set_enabled(false); listen();
      if (want) emu.run();
    });
    emu.add_listener('serial0-output-byte', function (b) {
      if (b === 13 || me !== emu) return;
      if (b !== 10) { line += String.fromCharCode(b); return; }
      var t = line.replace(/\x1b\[[0-9;]*m/g, '').trim(); line = '';
      if (!t) return;
      var kept = /^\[orvix\] kept back: (.+)/.exec(t);
      if (kept) return M.onkept(kept[1]);
      if (/^\[orvix\] full version/.test(t)) return M.onfull();
      if (t === 'Doom: playing') return playing(true);
      if (t === 'Doom: over') return playing(false);
      var size = /^\[orvix\] layout (\d+) (\d+)(?: (\d+) (\d+))?/.exec(t);
      if (size) { if (W !== +size[1] || H !== +size[2]) homed = 0; W = +size[1]; H = +size[2]; term = size[3] ? [+size[3], +size[4]] : null; return; }
      if (M.state !== 'live' && /^\[|^cpu|^memory|^display/.test(t)) say(t.replace(/\s+/g, ' '));
      if (/desktop ready/.test(t)) setTimeout(function () { if (me !== emu) return; state('live'); say('Running, with 64 MB of memory. The internet it has is a small one.'); M.visible(want); if (later) { later = false; enter(); } if (wanted) M.play(); }, 500);
    });
  }

  /* ---- sound. Orvix finds a Sound Blaster. A page may make no noise until
   * somebody has clicked in it, and until then the card stands still, so the
   * notes that Orvix starts with are heard at the first click. */
  var tap_ = null, quiet = false, mute = $('mute');
  try { quiet = localStorage.getItem('orvix-quiet') === '1'; } catch (e) {}
  function sound() { return emu && emu.speaker_adapter && emu.speaker_adapter.audio_context; }
  function volume() {
    if (tap_) tap_.gain.value = quiet ? 0 : 1;
    mute.textContent = quiet ? 'Sound off' : 'Sound on';
    mute.setAttribute('aria-pressed', String(!quiet));
  }
  function listen() {
    var a = sound(), out = a && emu.speaker_adapter.mixer && emu.speaker_adapter.mixer.node_merger;
    mute.hidden = !out; if (!out) return;
    tap_ = a.createGain(); out.disconnect(); out.connect(tap_); tap_.connect(a.destination); volume();
  }
  function wake() { var a = sound(); if (a && a.state !== 'running' && a.state !== 'closed' && emu.is_running()) a.resume().catch(function () {}); }
  ['pointerdown', 'pointerup', 'click', 'keydown'].forEach(function (n) { document.addEventListener(n, wake, true); });
  mute.addEventListener('click', function () {
    quiet = !quiet; volume();
    try { localStorage.setItem('orvix-quiet', quiet ? '1' : '0'); } catch (e) {}
  });

  /* Only run while it can be seen, and that goes for starting, too. */
  M.visible = function (on) {
    want = on;
    if (on && disk && !emu) return boot();
    if (!emu || !emu.loaded) return;
    if (on) emu.run(); else { emu.stop(); if (held) release(); }
  };
  /* v86 leaves the line from its sound card open, and at the other end of that hangs the whole PC, 170 MB. */
  function end(e) {
    var card = e.speaker_adapter && e.speaker_adapter.dac, node = card && card.node_processor;
    Promise.resolve(e.destroy()).catch(function () {}).then(function () {
      if (node) { node.port.onmessage = null; node.disconnect(); }
      if (e.bus) e.bus.listeners = {};
    });
  }
  /* The plug. All it held is given back: the memory, the disk, the sound. */
  M.off = function () {
    if (M.state === 'off') return;
    var old = emu; go++; playing(false); wanted = later = typing = false; if (held) release();
    canvas.width = canvas.width;                      /* and no last picture, which would look stuck */
    emu = disk = code = null; line_ = []; tap_ = null; mute.hidden = true;
    if (old && old.loaded) end(old);             /* one still loading goes as soon as it has */
    state('off'); say('Off');
  };
  M.restart = function () { M.off(); M.start(); };

  /* ---- pointer. Its steps, clicks and pauses wait in one line, a few to a
   * frame: the mouse can only hold about ten at a time, and drops the rest. */
  var line_ = [], until = 0;
  function delta(dx, dy) { emu.bus.send('mouse-delta', [dx, -dy]); }
  function pump(now) {
    pumping = 0;
    if (M.state !== 'live' || !emu) { line_ = []; return; }
    for (var n = 0; n < 6 && line_.length && performance.now() >= until;) {
      var q = line_[0];
      if (q.x !== undefined) {
        if (!homed) { homed = Math.ceil(W / 100) + 2; gx = gy = 0; }
        if (homed > 1) { delta(-100, -100); homed--; n++; continue; }
        var dx = Math.max(-100, Math.min(100, q.x - gx)), dy = Math.max(-100, Math.min(100, q.y - gy));
        if (dx || dy) { delta(dx, dy); gx += dx; gy += dy; n++; }
        if (gx === q.x && gy === q.y) line_.shift();
      } else {
        line_.shift();
        if (q.f) q.f();
        else { buttons[q.b] = q.on; emu.bus.send('mouse-click', buttons.slice()); n++; }
        if (q.w) until = performance.now() + q.w;
      }
    }
    if (line_.length) pumping = requestAnimationFrame(pump);
  }
  function add(q) { line_.push(q); if (!pumping) pumping = requestAnimationFrame(pump); }
  function point(x, y) {
    x = Math.max(0, Math.min(W - 1, Math.round(x))); y = Math.max(0, Math.min(H - 1, Math.round(y)));
    var l = line_[line_.length - 1];
    if (l && l.x !== undefined) { l.x = x; l.y = y; } else add({ x: x, y: y });
  }
  function at(e) { point(e.offsetX / glass.clientWidth * W, e.offsetY / glass.clientHeight * H); }
  /* Held long enough that Orvix, which looks once a frame, sees it. */
  function press(i, on) { add({ b: i, on: on, w: 45 }); }
  var which = { 0: 0, 1: 1, 2: 2 }, tap = null;

  glass.addEventListener('pointermove', function (e) { if (e.pointerType === 'mouse' || full || tap === 'drag') at(e); });
  glass.addEventListener('pointerdown', function (e) {
    at(e); grab(e.pointerType === 'mouse');
    if (e.pointerType === 'mouse') { e.preventDefault(); glass.setPointerCapture(e.pointerId); press(which[e.button] || 0, true); }
    else if (full) { tap = 'drag'; glass.setPointerCapture(e.pointerId); press(0, true); }
  });
  glass.addEventListener('pointerup', function (e) {
    if (e.pointerType === 'mouse') { at(e); press(which[e.button] || 0, false); }
    else if (tap === 'drag') { tap = null; press(0, false); }
  });
  glass.addEventListener('pointercancel', function () { tap = null; press(0, false); });
  /* In the page a finger still scrolls it, and a tap is a click. */
  glass.addEventListener('click', function (e) {
    if (full || e.pointerType === 'mouse' || !e.pointerType) return;
    at(e); press(0, true); press(0, false);
  });
  glass.addEventListener('contextmenu', function (e) { e.preventDefault(); });
  var turned = 0;
  glass.addEventListener('wheel', function (e) {
    if (!held) return;                    /* not in use: the page scrolls */
    e.preventDefault(); turned += e.deltaMode ? e.deltaY * 30 : e.deltaY;
    var n = Math.trunc(turned / 60); if (!n) return;
    turned -= n * 60; n = Math.max(-7, Math.min(7, n));
    add({ f: function () { emu.bus.send('mouse-wheel', [-n, 0]); } });
  }, { passive: false });

  /* ---- keyboard: only while the machine is being used */
  var held = false, toldAt = 0;
  function grab(mouse) {
    if (held || M.state !== 'live') return;
    held = true; emu.keyboard_set_enabled(true); screen.classList.add('on');
    if (mouse && !full) { screen.classList.add('told'); clearTimeout(toldAt); toldAt = setTimeout(function () { screen.classList.remove('told'); }, 2600); }
  }
  function release() {
    held = false; screen.classList.remove('on', 'told');
    if (emu) { emu.keyboard_set_enabled(false); if (buttons[0]) press(0, false); }
  }
  M.release = release;
  glass.addEventListener('keydown', function (e) { if (!held && e.key === 'Enter') { e.preventDefault(); e.stopPropagation(); grab(true); } });
  window.addEventListener('keydown', function (e) {
    if (held && e.key === 'Escape' && e.shiftKey) { e.stopImmediatePropagation(); e.preventDefault(); release(); if (full) leave(); }
  }, true);
  document.addEventListener('pointerdown', function (e) { if (held && !e.target.closest('.machine__body')) release(); });
  window.addEventListener('blur', function () { if (held) release(); });

  $('kbd').addEventListener('click', function () { soft.focus(); });
  soft.addEventListener('focus', function () { if (emu) { held = true; emu.keyboard_set_enabled(true); } soft.value = '\u200b\u200b'; });
  soft.addEventListener('input', function () {
    var v = soft.value; if (!emu) return;
    if (v.length < 2) emu.keyboard_send_scancodes([0x0e, 0x8e]);
    else emu.keyboard_send_text(v.replace(/\u200b/g, ''));
    soft.value = '\u200b\u200b';
  });

  /* Type a command into the Terminal, whatever is in front of it. */
  var typing = false;
  M.type = function (text) {
    if (M.state !== 'live' || typing) return;
    typing = true; release();
    if (term) { point(term[0], term[1]); press(0, true); press(0, false); }
    else add({ w: 1200, f: function () { emu.keyboard_set_enabled(true); emu.keyboard_send_scancodes([0x38, 0x21, 0xa1, 0xb8]); setTimeout(function () { emu && emu.keyboard_send_text('terminal\n'); }, 400); } });
    add({ w: 250, f: function () { emu.keyboard_set_enabled(true); } });
    add({ f: function () {
      var i = 0, me = emu; (function next() {
        if (!emu || me !== emu) return;
        emu.keyboard_send_text(i === text.length ? '\n' : text[i]);
        if (i++ < text.length) setTimeout(next, 45);
        else { typing = false; if (!held) emu.keyboard_set_enabled(false); }
      })();
    } });
  };

  /* ---- Doom. It is in Orvix's App Store like any other app: the command fetches
   * and opens it, and the serial port says when it is there. With a finger it is
   * played from a pad drawn here, whose buttons are keys to Orvix. */
  var wanted = false, doom = false, filled = false, pad = null, finger = matchMedia('(pointer:coarse)').matches;
  M.play = function () {
    if (doom) { grab(true); glass.focus({ preventScroll: true }); if (finger) { enter(); fill(true); } return; }
    wanted = true;
    if (M.state === 'off') return M.start();
    if (M.state !== 'live') return;
    if (finger && !full) enter();
    say('Opening Doom'); M.type('doom');
  };
  /* Alt and Enter: only Doom, on all of Orvix's screen, and back. */
  function fill(on) { if (on === filled) return; filled = on; keys([0x38, 0x1c]); setTimeout(function () { keys([0x9c, 0xb8]); }, 60); }
  function playing(on) {
    if (on === doom) return;
    filled = false;
    doom = on; document.documentElement.classList.toggle('is-doom', on && finger);
    if (on) say('Doom. The first episode, nine levels'); else if (M.state === 'live') say('Running, with 64 MB of memory. The internet it has is a small one.');
    if (on && finger && !pad) makePad();
    if (!on && pad) pad.up();
    if (on && wanted) { grab(!finger); if (!finger) glass.focus({ preventScroll: true }); }
    if (on && finger && full) setTimeout(function () { if (doom && full) fill(true); }, 300);
    wanted = false; M.onplay(on);
  }
  /* Ctrl and W, shooting while walking, is how a browser closes a page. It may ask first. */
  window.addEventListener('beforeunload', function (e) { if (doom && held && !finger) { e.preventDefault(); e.returnValue = ''; } });

  function keys(list) { if (emu && M.state === 'live') { held = true; emu.keyboard_set_enabled(true); emu.keyboard_send_scancodes(list); } }
  function makePad() {
    var down = {}, set = function (k, on) {      /* k: a code, or two in one for the arrows */
      if (!!down[k] === on) return; down[k] = on;
      var c = (k & 255) | (on ? 0 : 128); keys(k > 255 ? [0xe0, c] : [c]);
    };
    pad = document.createElement('div'); pad.className = 'pad'; pad.setAttribute('aria-label', 'Controls for Doom');
    pad.innerHTML = '<div class="pad__stick"><i></i></div><div class="pad__do"><button type="button" class="pad__use" data-k="57">Open</button><button type="button" class="pad__fire" data-k="29">Fire</button></div>' +
      '<div class="pad__top"><button type="button" data-k="1">Menu</button><button type="button" data-gun="-1" aria-label="Last weapon">&lsaquo; Gun</button><button type="button" data-gun="1" aria-label="Next weapon">Gun &rsaquo;</button><button type="button" data-k="15">Map</button><button type="button" class="pad__leave" aria-label="Leave full screen">Leave</button></div>';
    pad.querySelector('.pad__leave').addEventListener('click', leave);
    glass.closest('.machine__body').appendChild(pad);
    var stick = pad.firstChild, nub = stick.firstChild, who = null, gun = 2;
    var UP = 0x148, DOWN = 0x150, LEFT = 0x14b, RIGHT = 0x14d, RUN = 0x2a;
    function steer(x, y) {
      var far = Math.hypot(x, y), k = far > 1 ? 1 / far : 1;
      nub.style.transform = 'translate(' + x * k * 38 + '%,' + y * k * 38 + '%)';
      set(LEFT, x < -.34); set(RIGHT, x > .34); set(UP, y < -.3); set(DOWN, y > .3); set(RUN, far > .82);
    }
    function move(e) {
      if (e.pointerId !== who) return; e.preventDefault();
      var r = stick.getBoundingClientRect(); steer((e.clientX - r.left - r.width / 2) / (r.width / 2), (e.clientY - r.top - r.height / 2) / (r.height / 2));
    }
    stick.addEventListener('pointerdown', function (e) { if (who !== null) return; who = e.pointerId; stick.setPointerCapture(who); move(e); });
    stick.addEventListener('pointermove', move);
    ['pointerup', 'pointercancel', 'lostpointercapture'].forEach(function (n) { stick.addEventListener(n, function (e) { if (e.pointerId === who) { who = null; steer(0, 0); } }); });
    [].forEach.call(pad.querySelectorAll('[data-k]'), function (b) {
      b.addEventListener('pointerdown', function (e) { e.preventDefault(); b.setPointerCapture(e.pointerId); b.classList.add('is-on'); set(+b.dataset.k, true); });
      ['pointerup', 'pointercancel', 'lostpointercapture'].forEach(function (n) { b.addEventListener(n, function () { b.classList.remove('is-on'); setTimeout(function () { set(+b.dataset.k, false); }, 40); }); });
    });
    /* There is a key for each gun and none for the next, so the one that comes is counted here; those one has not got do nothing. */
    [].forEach.call(pad.querySelectorAll('[data-gun]'), function (b) {
      b.addEventListener('click', function () { gun = (gun - 1 + +b.dataset.gun + 5) % 5 + 1; var c = gun + 1; keys([c]); setTimeout(function () { keys([c | 128]); }, 60); });
    });
    pad.addEventListener('contextmenu', function (e) { e.preventDefault(); });
    pad.up = function () { steer(0, 0); [].forEach.call(pad.querySelectorAll('[data-k]'), function (b) { set(+b.dataset.k, false); }); };
  }

  /* ---- full screen, turned on its side on a phone held upright */
  var full = false, later = false;
  function enter() {
    full = true; document.documentElement.classList.add('is-full');
    var el = document.documentElement; if (el.requestFullscreen) el.requestFullscreen().then(function () { if (navigator.keyboard && navigator.keyboard.lock) return navigator.keyboard.lock(['Escape', 'KeyW']); }).catch(function () {});
    grab(false); glass.focus({ preventScroll: true });
  }
  function leave() {
    if (!full) return; full = false; if (pad) pad.up(); if (doom && filled) fill(false); document.documentElement.classList.remove('is-full');
    if (document.fullscreenElement) document.exitFullscreen(); release();
  }
  $('full').addEventListener('click', function () { if (M.state === 'live') enter(); else { later = true; M.start(); } });
  $('leave').addEventListener('click', leave);
  document.addEventListener('fullscreenchange', function () { if (!document.fullscreenElement) leave(); });
  $('again').addEventListener('click', M.restart);
  power.addEventListener('click', M.start);
})();
