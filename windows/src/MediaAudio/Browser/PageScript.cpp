#include "PageScript.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QUuid>
#include <cmath>

namespace amvon::pagescript {

namespace {
const QString &key() { static const QString k = QUuid::createUuid().toString(QUuid::Id128); return k; }
const char *const text = R"js(
(() => {
  const KEY = '__KEY__', NAME = 'amvon' + KEY, MARK = 'data-amvon';
  if (window[NAME]) return;
  const id = Math.random().toString(36).slice(2), isTop = parent === window;
  const door = window.chrome && window.chrome.webview ? window.chrome.webview : window.webkit && webkit.messageHandlers ? webkit.messageHandlers.amvon : null;
  // Only the page itself can speak with the program. Frames hand their words up to it.
  const send = m => { try { if (isTop) door.postMessage(m); else parent.postMessage({ amvon: KEY, up: m }, '*') } catch (e) {} };
  let video = null, alone = null, sheet = null, last = '', resting = [];
  const area = v => { const r = v.getBoundingClientRect(); return Math.max(0, r.width) * Math.max(0, r.height) };
  // The largest one counts, and one that runs before one that waits.
  const best = () => {
    let b = null, a = 19999;
    for (const v of document.querySelectorAll('video')) { if (!v.currentSrc && !v.srcObject) continue; const s = area(v) * (v.paused ? 1 : 4); if (s > a) { a = s; b = v } }
    return b;
  };
  const css = `
    html[${MARK}] *, html[${MARK}] *::before, html[${MARK}] *::after { visibility: hidden !important }
    html[${MARK}] [${MARK}="way"] { overflow: visible !important; transform: none !important; translate: none !important; scale: none !important; rotate: none !important; filter: none !important; backdrop-filter: none !important; -webkit-backdrop-filter: none !important; perspective: none !important; contain: none !important; will-change: auto !important;
      container-type: normal !important; content-visibility: visible !important; clip-path: none !important; clip: auto !important; mask: none !important; -webkit-mask-box-image: none !important; border-radius: 0 !important; opacity: 1 !important; animation: none !important; transition: none !important }
    html[${MARK}] .html5-video-player[${MARK}="way"] { position: fixed !important; inset: 0 !important; width: 100vw !important; height: 100vh !important }
    html[${MARK}], html[${MARK}] body[${MARK}] { background: #000 !important; overflow: hidden !important }
    html[${MARK}] [${MARK}="on"] { visibility: visible !important; position: fixed !important; inset: 0 !important; width: 100vw !important; height: 100vh !important; min-width: 0 !important; min-height: 0 !important;
      max-width: none !important; max-height: none !important; margin: 0 !important; padding: 0 !important; border: 0 !important; border-radius: 0 !important; transform: none !important; translate: none !important; scale: none !important; rotate: none !important; opacity: 1 !important;
      object-fit: contain !important; background: #000 !important; z-index: 2147483647 !important; clip-path: none !important; mask: none !important; filter: none !important; transition: none !important; animation: none !important }`;
  const clear = () => { for (const e of document.querySelectorAll(`[${MARK}]`)) e.removeAttribute(MARK) };
  // YouTube sends a sharper picture when its player says it is large.
  const sized = () => dispatchEvent(new Event('resize'));
  // Sites change their own pages all the time, so this is repeated while the video is alone.
  const mark = e => {
    if (!sheet) { sheet = new CSSStyleSheet(); sheet.replaceSync(css) }
    if (!document.adoptedStyleSheets.includes(sheet)) document.adoptedStyleSheets = [...document.adoptedStyleSheets, sheet];
    if (alone !== e) { clear(); alone = e }
    if (e.getAttribute(MARK) !== 'on') e.setAttribute(MARK, 'on');
    for (let p = e.parentElement; p; p = p.parentElement) if (!p.hasAttribute(MARK)) p.setAttribute(MARK, 'way');
  };
  const unmark = () => { alone = null; clear(); if (sheet) document.adoptedStyleSheets = document.adoptedStyleSheets.filter(s => s !== sheet) };
  // A video inside a frame fills the page only when the frame does too.
  const up = on => { if (!isTop) parent.postMessage({ amvon: KEY, on }, '*') };
  const look = () => {
    if (alone && alone.isConnected) mark(alone); else if (alone) { const v = best(); if (v) mark(v) }
    video = alone && alone.tagName === 'VIDEO' && alone.isConnected ? alone : best();
    const v = video, m = v ? { id, has: true, area: area(v), t: v.currentTime, d: isFinite(v.duration) ? v.duration : 0, paused: v.paused, ended: v.ended, volume: v.volume,
      ad: !!document.querySelector('.ad-showing, .ad-interrupting'), locked: !!v.mediaKeys } : { id, has: false };
    const s = JSON.stringify(m); if (s !== last) { last = s; send(m) }
  };
  const all = () => [...document.querySelectorAll('video, audio')];
  const can = {
    fill(on) { if (on) { video = best(); if (!video) return false; mark(video) } else unmark(); up(on); sized(); look(); return true },
    // Somebody pressed Show: it runs and can be heard, whatever the site had set.
    start() { if (!video) return; video.muted = false; if (video.volume === 0) video.volume = 1; if (video.paused) video.play().catch(() => {}) },
    play() { if (video) video.play().catch(() => {}) },
    pause() { if (video) video.pause() },
    seek(t) { if (video) video.currentTime = t },
    volume(x) { if (video) { video.volume = x; video.muted = false } },
    // Nobody looks at the page or hears it: what runs waits until somebody does.
    rest(on) { if (on) { for (const e of all()) if (!e.paused) { e.pause(); resting.push(e) } } else { for (const e of resting) if (e.isConnected) e.play().catch(() => {}); resting = [] } },
    async hush(seconds) {
      const run = all().filter(e => !e.paused).map(e => [e, e.volume]), steps = Math.max(1, Math.round(seconds * 25));
      for (let i = 1; i <= steps; i++) { for (const [e, v] of run) e.volume = v * (1 - i / steps); await new Promise(r => setTimeout(r, seconds * 1000 / steps)) }
      for (const [e, v] of run) { e.pause(); e.volume = v }
    }
  };
  const call = async c => {
    if (!c.to || c.to === id) { let r = null; try { r = await can[c.name](c.value) } catch (e) {} if (c.to) send({ id, answer: c.ticket, value: r === undefined ? null : r }) }
    if (c.to !== id) for (const f of document.querySelectorAll('iframe')) try { f.contentWindow.postMessage({ amvon: KEY, call: c }, '*') } catch (e) {}
  };
  addEventListener('message', e => {
    const m = e.data;
    if (!m || m.amvon !== KEY) return;
    e.stopImmediatePropagation();
    if (m.up) return send(m.up);
    if (m.call) { if (e.source === parent) call(m.call); return }
    for (const f of document.querySelectorAll('iframe')) if (f.contentWindow === e.source) { if (m.on) mark(f); else unmark(); up(m.on) }
  }, true);
  setInterval(look, 250);
  addEventListener('pagehide', () => send({ id, has: false }));
  Object.defineProperty(window, NAME, { value: { call, id } });
  look();
})();
)js";
}

const QString &source() { static const QString s = QString::fromUtf8(text).replace(QStringLiteral("__KEY__"), key()); return s; }
QString call(const QString &frame, const QString &name, const QJsonValue &value, int ticket)
{
    const QJsonObject c{{QStringLiteral("to"), frame}, {QStringLiteral("name"), name}, {QStringLiteral("value"), value}, {QStringLiteral("ticket"), ticket}};
    return QStringLiteral("window.amvon%1 && window.amvon%1.call(%2); 0").arg(key(), QString::fromUtf8(QJsonDocument(c).toJson(QJsonDocument::Compact)));
}
std::optional<Report> Report::read(const QJsonObject &o)
{
    const QString id = o.value(QStringLiteral("id")).toString();
    if (id.isEmpty() || !o.value(QStringLiteral("has")).toBool()) return std::nullopt;
    const auto n = [&](const char *k) { const double v = o.value(QLatin1String(k)).toDouble(); return std::isfinite(v) ? v : 0.0; };
    Report r;
    r.id = id; r.area = n("area"); r.position = n("t"); r.duration = n("d"); r.volume = n("volume");
    r.isPaused = o.value(QStringLiteral("paused")).toBool(true); r.hasEnded = o.value(QStringLiteral("ended")).toBool(); r.isAd = o.value(QStringLiteral("ad")).toBool(); r.isLocked = o.value(QStringLiteral("locked")).toBool();
    return r;
}

} // namespace amvon::pagescript
