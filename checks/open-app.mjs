// Opens the installed app on a real Windows or Mac computer and uses it the way a person would.
// node open-app.mjs <path to the app's program file> <a video file>
import { chromium } from 'playwright-core';
import { spawn } from 'node:child_process';
import http from 'node:http'; import fs from 'node:fs'; import os from 'node:os'; import path from 'node:path';

const [exe, clip] = process.argv.slice(2).map(f => path.resolve(f)), WIN = process.platform === 'win32', where = process.env.CHECK_NAME || process.platform;
const DATA = process.env.CHANCEL_DATA || (WIN ? path.join(process.env.APPDATA, 'Chancel') : path.join(os.homedir(), 'Library/Application Support/Chancel'));
const SAVES = fs.mkdtempSync(path.join(os.tmpdir(), 'chancel-saves-')); /* recordings made by this check go here */
const wait = (ms) => new Promise(r => setTimeout(r, ms)), lines = []; let bad = 0;
const ok = (name, pass, seen) => { if (!pass) bad++; const l = `${pass ? 'PASS' : 'FAIL'} ${name}${!pass && seen !== undefined ? ' (saw ' + JSON.stringify(seen) + ')' : ''}`; lines.push(l); console.log(l); };
const say = (text) => { lines.push('INFO ' + text); console.log('INFO ' + text); };
let current = null; /* never leave the app running behind this check */
const finish = () => { if (current && current.exitCode === null) current.kill(); console.log(`::${bad ? 'error' : 'notice'} title=${where}::${lines.join('%0A')}`); canva.close(); process.exit(bad ? 1 : 0); };

/* A pretend Canva with a design of three pages: red, green and blue. The real one asks visitors to prove they are people, and that is not this check's job. */
const canva = http.createServer((q, s) => { if (q.url.startsWith('/tried')) { canva.tried = decodeURIComponent(q.url.split('?')[1] || ''); s.end('ok'); return; } s.setHeader('content-type', 'text/html'); s.end(`<!doctype html><title>Design</title><body style="margin:0;font:700 200px sans-serif;color:#fff"><div id=n style="position:absolute;left:0;bottom:0;font-size:9px"></div><div id=t style="padding:300px"></div><script>let p=1;const d=()=>{document.body.style.background=['#c22','#2a2','#22c'][p-1];t.textContent='Page '+p;n.textContent=p+' / 3'};d();addEventListener('keydown',e=>{if(e.key==='ArrowRight'&&p<3)p++;if(e.key==='ArrowLeft'&&p>1)p--;d()});fetch('/tried?'+typeof window.chancelDesk+typeof window.require)</script>`); });
await new Promise(r => canva.listen(0, '127.0.0.1', r)); const CANVA = 'http://127.0.0.1:' + canva.address().port;

let port = 9377;
const isApp = (p) => p.url().startsWith('app://chancel');
/* The controls are the page that can reach the library; the other windows only show things. */
async function controls(b) { for (let i = 0; i < 80; i++) { for (const p of b.contexts()[0].pages().filter(isApp)) if (await Promise.race([p.evaluate(() => typeof desk !== 'undefined' && !!desk && desk.role === 'operator').catch(() => false), wait(1500).then(() => false)])) return p; await wait(250); } return null; }
async function open() {
  const app = spawn(exe, ['--remote-debugging-port=' + ++port], { env: { ...process.env, CHANCEL_TEST: '1', CHANCEL_TEST_SAVE: SAVES, CHANCEL_TEST_CANVA: CANVA }, stdio: ['ignore', 'pipe', 'pipe'] }); current = app; let out = ''; for (const s of [app.stdout, app.stderr]) s.on('data', d => { out += d; });
  const t0 = Date.now(); let b; while (!b && Date.now() - t0 < 60000 && app.exitCode === null) { b = await chromium.connectOverCDP('http://127.0.0.1:' + port).catch(() => null); if (!b) await wait(400); }
  if (!b) { ok('the app starts', false, { exit: app.exitCode, signal: app.signalCode, said: out.slice(-700) }); finish(); }
  const w = await controls(b); if (!w) { ok('the window opens', false, b.contexts()[0].pages().map(p => p.url())); finish(); }
  w.setDefaultTimeout(20000); w.errs = []; w.on('pageerror', e => w.errs.push(e.message)); await w.waitForSelector('#storeStatus.ok'); return { app, b, w, secs: (Date.now() - t0) / 1000 };
}
async function close({ app, w }) { const gone = new Promise(r => app.once('exit', r)); w.evaluate(() => window.close()).catch(() => {}); return Promise.race([gone.then(() => true), wait(15000).then(() => false)]); }

try {
  let s = await open(), { w } = s; ok(`starts and opens its window (${os.version()}, ${os.release()}, ${process.arch})`, true); console.log('ready after', s.secs, 's');
  await w.click('text=Add a sample service'); await w.waitForFunction(() => lib.pres.size === 4); await w.locator('#playlist li', { hasText: 'Amazing Grace' }).locator('.main').click(); await w.click('#slides .slide[data-i="0"]'); await wait(700);
  ok('a song goes live', /Amazing Grace/.test(await w.textContent('#liveLabel')), await w.textContent('#liveLabel'));
  await w.keyboard.press('Space'); await wait(400); ok('Space moves to the next slide', /2\/8/.test(await w.textContent('#liveLabel')), await w.textContent('#liveLabel'));
  ok('its own fonts load', await w.evaluate(async () => (await document.fonts.load('700 20px Montserrat')).length > 0));
  const pop = s.b.contexts()[0].waitForEvent('page', { timeout: 20000 }); await w.click('#btnScreens'); await w.click('text=Open Audience'); const aud = await pop; await aud.waitForFunction(() => /once was lost/.test(document.querySelector('#rxHost').textContent)); ok('the audience window shows the same slide', true); await w.keyboard.press('Escape');

  /* A video of the person's own */
  const cdp = await s.b.contexts()[0].newCDPSession(w), { root } = await cdp.send('DOM.getDocument'), { nodeId } = await cdp.send('DOM.querySelector', { nodeId: root.nodeId, selector: '#fileInput' }); await cdp.send('DOM.setFileInputFiles', { nodeId, files: [clip] });
  await w.waitForFunction(() => [...lib.media.values()].some(m => m.storage === 'disk' && !m.pending), null, { timeout: 40000 }); ok('a video is added from the computer', true);
  await w.locator('.mtile', { hasText: 'clip' }).locator('.mt-btn').click(); await w.waitForFunction(() => screen.video && screen.video.currentTime > .5, null, { timeout: 30000 }); ok('the video plays', true);
  const audPlays = await aud.waitForFunction(() => { const v = document.querySelector('#rxHost video'); return v && v.currentTime > .3; }, null, { timeout: 30000 }).then(() => true, () => false); ok('the video plays for the audience too', audPlays);

  /* Bibles: two versions side by side, and the real online services, asked with a made-up key */
  await w.click('#modeBible'); await w.fill('#bibleQ', 'john 3:16'); await w.waitForSelector('#bibleSlides .slide'); ok('a Bible reference becomes a slide', /only begotten Son/.test(await w.textContent('#bibleSlides')));
  await w.evaluate(() => { Bibles.st.v = ['kjv', 'web']; Bibles.st.side = true; Bibles.render(); }); await w.fill('#bibleQ', 'john 11:35'); await wait(900); ok('two versions show side by side', /KJV \/ WEB/.test(await w.textContent('#bibleSlides')), (await w.textContent('#bibleSlides')).slice(0, 160)); await w.click('#modeShow');
  const keys = await w.evaluate(async () => { const f = async (k) => { for (let i = 0; i < 3; i++) { const r = await desk.bibleConnect(k, 'not-a-real-key'); if (r.error !== 'offline' || i === 2) return r.error || 'accepted'; await new Promise(q => setTimeout(q, 3000)); } }; return [await f('ab'), await f('yv')]; }); ok('both online Bible services answer, and a wrong key is recognised', keys.every(k => k === 'bad-key'), keys);

  /* Recording what the audience sees */
  await w.evaluate(() => { stepFrom(1); return Recorder.start(); }); const started = await w.waitForFunction(() => !!live.rec, null, { timeout: 20000 }).then(() => true, () => false); await wait(3500); await w.evaluate(() => stepFrom(1)); await wait(1500); await w.evaluate(() => Recorder.stop()); await wait(2500); const files = fs.readdirSync(SAVES).map(n => [n, fs.statSync(path.join(SAVES, n)).size]); ok('a recording is made', started && files.length === 1 && files[0][1] > 60000, files); if (files[0]) say(`recorded as ${path.extname(files[0][0]).slice(1)}, ${Math.round(files[0][1] / 1024)} KB`);
  const plays = files[0] && await w.evaluate(async (b64) => { const bin = Uint8Array.from(atob(b64), c => c.charCodeAt(0)), v = document.createElement('video'); v.muted = true; v.src = URL.createObjectURL(new Blob([bin])); return new Promise(r => { v.onloadeddata = () => r([v.videoWidth, v.videoHeight]); v.onerror = () => r('cannot be read'); setTimeout(() => r('no answer'), 10000); }); }, fs.readFileSync(path.join(SAVES, files[0][0])).toString('base64')); ok('and the recording can be opened, full HD', Array.isArray(plays) && plays[0] === 1920 && plays[1] === 1080, plays);

  /* With one screen, nothing may cover the controls: this once left someone stuck. */
  const forced = await w.evaluate(async () => { const o = await desk.outputs(), mine = o.displays.find(d => d.operator); await desk.setOutput(mine.id, 'stage:stage'); return (await desk.outputs()).displays.find(d => d.operator).role; }); ok('the stage display cannot cover the controls', forced === '', forced);
  await w.evaluate(() => openStageOverlay()); await w.waitForSelector('.overlay'); await wait(800); const button = await w.isVisible('.overlay .present-exit'); await w.click('.overlay .present-exit'); await wait(600); ok('the full-screen stage display has a button that closes it', button && !(await w.$('.overlay')));
  const online = await w.evaluate(async () => { try { await fetch('https://github.com/'); return true; } catch (e) { return false; } }); ok("the app's pages cannot reach the internet", !online);
  await wait(1500); const lib1 = JSON.parse(fs.readFileSync(path.join(DATA, 'library.json'), 'utf8')); ok('the library is saved in the right folder', Object.keys(lib1.pres).length === 4 && Object.keys(lib1.media).length === 1 && fs.readdirSync(path.join(DATA, 'media')).length === 1);
  ok('no errors inside the app', w.errs.length === 0, w.errs.slice(0, 3));

  /* A ProRes MOV, which the built-in player can't play: Chancel makes a copy that does (from version 1.3) */
  if (await w.evaluate(() => typeof playable === 'function')) {
    const T = Date.now(); await cdp.send('DOM.setFileInputFiles', { nodeId, files: [path.join(path.dirname(clip), 'prores.mov')] }); const made = await w.waitForFunction(() => { const m = [...lib.media.values()].find(x => x.name === 'prores'); return m && !m.pending && m.made > 0 && m.storage === 'disk'; }, null, { timeout: 60000 }).then(() => true, () => false); ok('a ProRes MOV is made ready to play', made); if (made) say(`the MOV of 2 seconds was ready after ${((Date.now() - T) / 1000).toFixed(1)} s`);
    const r = made && await w.evaluate(async () => { const m = [...lib.media.values()].find(x => x.name === 'prores'), v = document.createElement('video'); v.muted = true; v.src = mediaUrl(m); await v.play().catch(() => {}); await new Promise(q => setTimeout(q, 1200)); const o = [v.videoWidth, v.videoHeight, v.currentTime > .3, v.webkitAudioDecodedByteCount > 0]; v.removeAttribute('src'); v.load(); return o; }); ok('it plays with picture and sound', JSON.stringify(r) === '[640,360,true,true]', r);
    await w.evaluate(() => { const m = [...lib.media.values()].find(x => x.name === 'prores'); if (m) deleteMedia(m); }); await wait(800);
  }

  /* A Canva design: every page a slide, the page itself live on the audience screen, and no way from Canva's page into the app */
  const before = await w.evaluate(() => [live.presId, live.idx, live.bgKey]); await w.click('#btnNew'); await w.click('.menu >> text=Canva design…'); await w.fill('#cvLink', 'https://www.canva.com/design/DAcheck12345/tok_12345/view?embed'); await w.fill('#cvName', 'Check design'); await w.click('#cvAdd');
  const three = await w.waitForFunction(() => { const p = curPres(); return p && p.title === 'Check design' && p.slides.length === 3 && !Canva.scans.size; }, null, { timeout: 60000 }).then(() => true, () => false); ok('a Canva design gets a slide for every page', three, await w.evaluate(() => [curPres() && curPres().slides.length, document.querySelector('#canvaNote').textContent]));
  await w.click('#slides .slide[data-i="2"]').catch(() => {}); const see = () => aud.evaluate(() => { const b = [...document.querySelectorAll('.cx-canva')].pop(), v = b && b.querySelector('video'); if (!v || v.readyState < 2 || v.style.opacity !== '1') return null; const c = document.createElement('canvas'); c.width = 16; c.height = 9; const x = c.getContext('2d'); x.drawImage(v, 0, 0, 16, 9); return [v.videoWidth, v.videoHeight, ...x.getImageData(14, 1, 1, 1).data].slice(0, 5); }).catch(() => null); let sight = null; for (let i = 0; i < 100 && !(sight && sight[4] > 150 && sight[2] < 90); i++) { await wait(300); sight = await see(); } ok('its third page is live for the audience, in full HD', !!sight && sight[0] === 1920 && sight[1] === 1080 && sight[4] > 150 && sight[2] < 90, sight);
  ok("Canva's page has no way into the app", canva.tried === 'undefinedundefined', canva.tried); await w.evaluate(async ([id, i, bg]) => { const m = [...lib.media.values()].find(x => x.type === 'canva'); if (m) deleteMedia(m); for (const p of [...lib.pres.values()]) if (p.kind === 'canva') deletePres(p.id); if (id) trigger(id, i); setLiveBg(bg); }, before); await wait(800);

  /* The controls stop working in the middle of a service: they must come back by themselves, with the same slide. */
  const was = await w.evaluate(() => [livePres().title, live.idx, live.bgKey]); cdp.send('Page.crash').catch(() => {}); await wait(4000); const b2 = await chromium.connectOverCDP('http://127.0.0.1:' + port), w2 = await controls(b2); const now = w2 && await w2.waitForFunction(() => Store.loaded && live.presId && [livePres().title, live.idx, live.bgKey], null, { timeout: 20000 }).then(h => h.jsonValue(), () => null); ok('after a crash the controls come back with the same slide', JSON.stringify(now) === JSON.stringify(was), [was, now]);
  ok('it closes properly', await close({ app: s.app, w: w2 || w }));

  await wait(1500); s = await open(); await wait(800); ok('everything is back after opening it again', await s.w.evaluate(() => lib.pres.size === 4 && lib.media.size === 1)); ok('and nothing is on the screens until it is chosen', await s.w.evaluate(() => !live.slideOn && !live.bgKey)); ok('and it closes again', await close(s));
} catch (e) { ok('finished every step', false, e.message.split('\n')[0]); }
finish();
