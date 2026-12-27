// Plays the web version in Chromium: web.mjs FOLDER OUT FRAMES EVERY FROM KEYS. Pictures from frame FROM on, and the loudest sound.
// KEYS as for lr.py: "300:a,312:-", a frame being 1/60 of a second from the click that starts it.
import { spawn } from "node:child_process"
import { createServer } from "node:http"
import { readFileSync, writeFileSync, mkdtempSync, rmSync } from "node:fs"
import { tmpdir } from "node:os"
import { join } from "node:path"
const [folder, out, frames, every, from, keys] = process.argv.slice(2)
const NAMES = { a: ["KeyX", "x", 88], b: ["KeyZ", "z", 90], up: ["ArrowUp", "ArrowUp", 38], down: ["ArrowDown", "ArrowDown", 40], left: ["ArrowLeft", "ArrowLeft", 37], right: ["ArrowRight", "ArrowRight", 39] }
const sleep = ms => new Promise(r => setTimeout(r, ms))
const server = createServer((q, r) => {
    const name = q.url === "/index.js" ? "index.js" : q.url === "/" ? "index.html" : ""
    if (!name) { r.writeHead(404); r.end(); return }
    r.writeHead(200, { "content-type": name.endsWith("js") ? "text/javascript" : "text/html" }); r.end(readFileSync(join(folder, name)))
}).listen(0, "127.0.0.1")
await new Promise(r => server.on("listening", r))
const home = mkdtempSync(join(tmpdir(), "btf-web-"))
const browser = spawn("chromium", ["--headless=new", "--remote-debugging-port=0", `--user-data-dir=${home}`, "--window-size=700,760", "--no-first-run", "--mute-audio", "about:blank"], { stdio: ["ignore", "ignore", "pipe"] })
const address = await new Promise(r => { let s = ""; browser.stderr.on("data", d => { s += d; const m = s.match(/ws:\/\/[^\s]+/); if (m) r(m[0]) }) })
const page = (await (await fetch(`http://${new URL(address).host}/json/list`)).json()).find(t => t.type === "page")
const ws = new WebSocket(page.webSocketDebuggerUrl); await new Promise(r => ws.onopen = r)
let id = 0; const waiting = new Map()
ws.onmessage = m => { const d = JSON.parse(m.data); waiting.get(d.id)?.(d.result); waiting.delete(d.id) }
const call = (method, params = {}) => new Promise(r => { waiting.set(++id, r); ws.send(JSON.stringify({ id, method, params })) })
const value = async e => (await call("Runtime.evaluate", { expression: e, returnByValue: true })).result?.value
await call("Page.enable")
await call("Page.addScriptToEvaluateOnNewDocument", { source: `window.loudest = 0; { const was = AudioNode.prototype.connect
AudioNode.prototype.connect = function (to, ...rest) { if (to === this.context.destination && !this.heard) { this.heard = this.context.createAnalyser(); was.call(this, this.heard)
  const b = new Float32Array(2048); setInterval(() => { this.heard.getFloatTimeDomainData(b); for (const v of b) window.loudest = Math.max(window.loudest, Math.abs(v)) }, 40) } return was.call(this, to, ...rest) } }` })
await call("Page.navigate", { url: `http://127.0.0.1:${server.address().port}/` }); await sleep(1500)
const place = async name => JSON.parse(await value(`JSON.stringify((b => ({ x: b.x, y: b.y, width: b.width, height: b.height }))(document.getElementById("${name}").getBoundingClientRect()))`))
let box = await place("p8_container")
for (const type of ["mousePressed", "mouseReleased"]) await call("Input.dispatchMouseEvent", { type, x: box.x + box.width / 2, y: box.y + box.height / 2, button: "left", clickCount: 1 })
for (let i = 0; i < 100; ++i) { box = await place("canvas"); if (box.width > 100) break; await sleep(50) }
const start = performance.now(), now = () => (performance.now() - start) * 60 / 1000
const todo = keys.split(",").filter(Boolean).map(k => { const [at, what] = k.split(":"); return [+at, what] }).sort((a, b) => a[0] - b[0])
const end = code => { ws.close(); browser.kill(); server.close(); setTimeout(() => { rmSync(home, { recursive: true, force: true }); process.exit(code) }, 300) }
process.on("uncaughtException", e => { console.error(e); end(1) })
let held = null, next = +from, last = ""
while (now() < +frames) {
    while (todo.length && todo[0][0] <= now()) {
        const what = todo.shift()[1]
        if (held) await call("Input.dispatchKeyEvent", { type: "keyUp", code: NAMES[held][0], key: NAMES[held][1], windowsVirtualKeyCode: NAMES[held][2] })
        held = what === "-" ? null : what
        if (held) await call("Input.dispatchKeyEvent", { type: "rawKeyDown", code: NAMES[held][0], key: NAMES[held][1], windowsVirtualKeyCode: NAMES[held][2] })
    }
    if (now() >= next) {
        const at = Math.floor(now() / +every) * +every
        const shot = (await call("Page.captureScreenshot", { format: "png", clip: { ...box, scale: 1 } })).data
        while (next <= at) { writeFileSync(join(out, String(next).padStart(6, "0") + ".png"), Buffer.from(shot, "base64")); next += +every }
    }
    await sleep(4)
}
writeFileSync(join(out, "info.json"), JSON.stringify({ fps: 60, loudest: await value("window.loudest") }))
end(0)
