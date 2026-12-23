// Chancel records a screen by drawing it in a hidden window. Windows trims a new window to the size of the display,
// so this measures what a recording really looks like: once with the window as it is created, and once after its size is set again.
// electron checks/recording-window [--force-device-scale-factor=1.25]
'use strict';
const { app, BrowserWindow, screen, session } = require('electron'), fs = require('fs'), os = require('os'), path = require('path');
app.setPath('userData', fs.mkdtempSync(path.join(os.tmpdir(), 'recording-window-')));
const page = path.join(__dirname, 'page.html'), wait = (ms) => new Promise(r => setTimeout(r, ms)), lines = []; let target = null, bad = 0;
const say = (s) => { lines.push(s); console.log(s); };
const base = { useContentSize: true, show: false, frame: false, skipTaskbar: true, focusable: false, enableLargerThanScreen: true, backgroundColor: '#000000', webPreferences: { backgroundThrottling: false } };
async function measure(name, w, must) {
  await w.loadFile(page); await wait(700); target = w; const inside = await w.webContents.executeJavaScript('[innerWidth, innerHeight, devicePixelRatio]');
  const video = await op.webContents.executeJavaScript(`(async () => {
    const v = await navigator.mediaDevices.getDisplayMedia({ video: { width: { ideal: 1920, max: 1920 }, height: { ideal: 1080, max: 1080 }, frameRate: { ideal: 30, max: 30 } }, audio: false }), type = ['video/mp4;codecs=avc1.640028', 'video/webm;codecs=vp9', 'video/webm'].find(t => MediaRecorder.isTypeSupported(t)), r = new MediaRecorder(v, { mimeType: type }), parts = [];
    r.ondataavailable = (e) => parts.push(e.data); const over = new Promise(q => { r.onstop = q; }); r.start(); await new Promise(q => setTimeout(q, 2500)); r.stop(); await over; v.getTracks().forEach(t => t.stop());
    const e = document.createElement('video'); e.muted = true; e.src = URL.createObjectURL(new Blob(parts, { type })); return new Promise(q => { e.onloadeddata = () => q([e.videoWidth, e.videoHeight, type.slice(6, 10)]); e.onerror = () => q('cannot be read'); setTimeout(() => q('no answer'), 9000); }); })()`, true).catch(e => String(e.message || e));
  const ok = video[0] === 1920 && video[1] === 1080; if (must && !ok) bad++; say(`${must ? (ok ? 'PASS' : 'FAIL') : 'INFO'} ${name}: window ${w.getContentSize().join(' x ')}, page ${inside.slice(0, 2).join(' x ')} at ${inside[2]}, video ${Array.isArray(video) ? video.join(' ') : video}`); w.destroy();
}
let op = null;
app.whenReady().then(async () => {
  session.defaultSession.setDisplayMediaRequestHandler((q, cb) => cb({ video: target.webContents.mainFrame })); const d = screen.getPrimaryDisplay(), k = d.scaleFactor || 1, W = Math.round(1920 / k), H = Math.round(1080 / k); say(`display ${d.size.width} x ${d.size.height}, free ${d.workArea.width} x ${d.workArea.height}, scaling ${k}, ${os.version()} ${process.arch}`);
  op = new BrowserWindow({ width: 800, height: 500, webPreferences: { backgroundThrottling: false } }); await op.loadFile(page);
  await measure('as it is created', new BrowserWindow({ width: 1920, height: 1080, ...base }), false);
  const w = new BrowserWindow({ width: W, height: H, ...base }); w.setContentSize(W, H); await measure('size set again', w, true);
}).catch(e => { bad++; say('FAIL ' + (e.message || e)); }).finally(() => { if (process.env.CHECK_OUT) fs.appendFileSync(process.env.CHECK_OUT, lines.join('\n') + '\n'); console.log(`::${bad ? 'error' : 'notice'} title=${process.env.CHECK_NAME || process.platform}::${lines.join('%0A')}`); app.exit(bad ? 1 : 0); });
