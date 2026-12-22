// Opens the installed app on a real Windows or Mac computer and uses it the way a person would.
// node open-app.mjs <path to the app's program file> <a video file>
import { chromium } from 'playwright-core';
import { spawn } from 'node:child_process';
import fs from 'node:fs'; import os from 'node:os'; import path from 'node:path';

const [exe, clip] = process.argv.slice(2).map(f => path.resolve(f)), WIN = process.platform === 'win32', where = process.env.CHECK_NAME || process.platform;
const DATA = process.env.CHANCEL_DATA || (WIN ? path.join(process.env.APPDATA, 'Chancel') : path.join(os.homedir(), 'Library/Application Support/Chancel'));
const wait = (ms) => new Promise(r => setTimeout(r, ms)), lines = []; let bad = 0;
const ok = (name, pass, seen) => { if (!pass) bad++; const l = `${pass ? 'PASS' : 'FAIL'} ${name}${!pass && seen !== undefined ? ' (saw ' + JSON.stringify(seen) + ')' : ''}`; lines.push(l); console.log(l); };
const finish = () => { console.log(`::${bad ? 'error' : 'notice'} title=${where}::${lines.join('%0A')}`); process.exit(bad ? 1 : 0); };

let port = 9377;
async function open() {
  const app = spawn(exe, ['--remote-debugging-port=' + ++port], { env: { ...process.env, CHANCEL_TEST: '1' }, stdio: ['ignore', 'pipe', 'pipe'] }); let out = ''; for (const s of [app.stdout, app.stderr]) s.on('data', d => { out += d; });
  const t0 = Date.now(); let b; while (!b && Date.now() - t0 < 60000 && app.exitCode === null) { b = await chromium.connectOverCDP('http://127.0.0.1:' + port).catch(() => null); if (!b) await wait(400); }
  if (!b) { ok('the app starts', false, { exit: app.exitCode, signal: app.signalCode, said: out.slice(-700) }); finish(); }
  let w; for (let i = 0; i < 80 && !w; i++) { w = b.contexts()[0].pages().find(p => p.url().startsWith('app://chancel')); if (!w) await wait(250); }
  if (!w) { ok('the window opens', false, b.contexts()[0].pages().map(p => p.url())); finish(); }
  w.setDefaultTimeout(20000); w.errs = []; w.on('pageerror', e => w.errs.push(e.message)); await w.waitForSelector('#storeStatus.ok'); return { app, b, w, secs: (Date.now() - t0) / 1000 };
}
async function close({ app, w }) { const gone = new Promise(r => app.once('exit', r)); w.evaluate(() => window.close()).catch(() => {}); return Promise.race([gone.then(() => true), wait(15000).then(() => false)]); }

try {
  let s = await open(), { w } = s; ok(`starts and opens its window (${os.version()}, ${os.release()}, ${process.arch})`, true); console.log('ready after', s.secs, 's');
  await w.click('text=Add a sample service'); await w.waitForFunction(() => lib.pres.size === 4); await w.click('#playlist li:nth-child(4) button.main'); await w.click('#slides .slide[data-i="0"]'); await wait(700);
  ok('a song goes live', /Amazing Grace/.test(await w.textContent('#liveLabel')), await w.textContent('#liveLabel'));
  await w.keyboard.press('Space'); await wait(400); ok('Space moves to the next slide', /2\/8/.test(await w.textContent('#liveLabel')), await w.textContent('#liveLabel'));
  ok('its own fonts load', await w.evaluate(async () => (await document.fonts.load('700 20px Montserrat')).length > 0));
  const pop = s.b.contexts()[0].waitForEvent('page', { timeout: 20000 }); await w.click('#btnScreens'); await w.click('text=Open audience'); const aud = await pop; await aud.waitForFunction(() => /once was lost/.test(document.querySelector('#rxHost').textContent)); ok('the audience window shows the same slide', true); await w.keyboard.press('Escape');
  const cdp = await s.b.contexts()[0].newCDPSession(w), { root } = await cdp.send('DOM.getDocument'), { nodeId } = await cdp.send('DOM.querySelector', { nodeId: root.nodeId, selector: '#fileInput' }); await cdp.send('DOM.setFileInputFiles', { nodeId, files: [clip] });
  await w.waitForFunction(() => [...lib.media.values()].some(m => m.storage === 'disk' && !m.pending), null, { timeout: 40000 }); ok('a video is added from the computer', true);
  await w.click('.mtile:has-text("clip") .main'); await w.waitForFunction(() => screen.video && screen.video.currentTime > .5, null, { timeout: 30000 }); ok('the video plays', true);
  const audPlays = await aud.waitForFunction(() => { const v = document.querySelector('#rxHost video'); return v && v.currentTime > .3; }, null, { timeout: 30000 }).then(() => true, () => false); ok('the video plays for the audience too', audPlays);
  await w.click('#btnBible'); await w.fill('#bibleQ', 'john 3:16'); await w.waitForSelector('.verse'); ok('Bible search works', (await w.$$('.verse')).length === 1); await w.keyboard.press('Escape');
  /* With one screen, nothing may cover the controls: this once left someone stuck. */
  const forced = await w.evaluate(async () => { const o = await desk.outputs(), mine = o.displays.find(d => d.operator); await desk.setOutput(mine.id, 'stage'); return (await desk.outputs()).displays.find(d => d.operator).role; }); ok('the stage display cannot cover the controls', forced === '', forced);
  await w.click('#btnStage'); await w.waitForSelector('.overlay'); await wait(800); const button = await w.isVisible('.overlay .present-exit'); await w.click('.overlay .present-exit'); await wait(600); ok('the full-screen stage display has a button that closes it', button && !(await w.$('.overlay')));
  const online = await w.evaluate(async () => { try { await fetch('https://github.com/'); return true; } catch (e) { return false; } }); ok('the app cannot reach the internet', !online);
  await wait(1500); const lib1 = JSON.parse(fs.readFileSync(path.join(DATA, 'library.json'), 'utf8')); ok('the library is saved in the right folder', Object.keys(lib1.pres).length === 4 && Object.keys(lib1.media).length === 1 && fs.readdirSync(path.join(DATA, 'media')).length === 1);
  ok('no errors inside the app', w.errs.length === 0, w.errs.slice(0, 3)); ok('it closes properly', await close(s));
  await wait(1500); s = await open(); await wait(800); ok('everything is back after opening it again', await s.w.evaluate(() => lib.pres.size === 4 && lib.media.size === 1)); ok('and it closes again', await close(s));
} catch (e) { ok('finished every step', false, e.message.split('\n')[0]); }
finish();
