// node tools/export.js <web game folder> <output .dat> [psp]
// psp: the PSP's choice of tracks, with pit lanes, from the web game as it is now. CHROME: the browser's program
// Opens the web game in a hidden Chrome and packs what the C version needs.
const http = require("http"), fs = require("fs"), path = require("path"), os = require("os"), zlib = require("zlib"), { spawn } = require("child_process");
const [dir, outFile, mode] = process.argv.slice(2), psp = mode === "psp";
// seed and pace of the rivals. The first six keep the pace they had. Every race is six laps, as on the web game's pitstops branch
const TRACKS = psp ? [[1976], [8311], [4242], [7007], [5150], [9099], [2201, 13.4], [7707, 13.8], [3303, 14], [22013, 14.6], [77074, 15.2], [33033, 15.6]] : [0, 1, 2, 3, 4, 5];
const chrome = process.env.CHROME || (process.platform === "win32" ? "C:/Program Files/Google/Chrome/Application/chrome.exe" : "google-chrome-stable");
const mime = { ".html": "text/html", ".js": "text/javascript", ".css": "text/css", ".woff2": "font/woff2" }, blobs = [];
let raw = 0, tmpAt = 0;
fs.mkdirSync(path.dirname(outFile), { recursive: true });
const tmp = fs.openSync(outFile + ".tmp", "w+");
function filtered(b, f) {
    if (!f) return b;
    let s = b;
    if (f > 100) { const n = f - 100, c = Math.floor(b.length / n); s = Buffer.alloc(b.length); for (let p = 0, o = 0; p < n; p++) for (let i = 0; i < c; i++) s[o++] = b[i * n + p]; b.copy(s, c * n, c * n); }
    const d = f > 100 ? 1 : f, o = Buffer.alloc(s.length);
    for (let i = 0; i < s.length; i++) o[i] = i < d ? s[i] : s[i] - s[i - d];
    return o;
}
const srv = http.createServer((q, r) => {
    const u = new URL(q.url, "http://x");
    if (u.pathname === "/__blob") {
        const c = [];
        q.on("data", (d) => c.push(d)).on("end", () => {
            const b = Buffer.concat(c), f = +u.searchParams.get("f");
            raw += b.length;
            const z = zlib.deflateRawSync(filtered(b, f), { level: 7 });
            blobs[+u.searchParams.get("id")] = { z: z.length, at: tmpAt, n: b.length, f };
            fs.writeSync(tmp, z);
            tmpAt += z.length;
            r.writeHead(204); r.end();
        });
        return;
    }
    const f = path.join(dir, decodeURIComponent(u.pathname).replace(/\/$/, "/index.html"));
    fs.readFile(f, (e, b) => { if (e) { r.writeHead(404); return r.end(); } r.writeHead(200, { "content-type": mime[path.extname(f)] || "text/plain", "cache-control": "no-store" }); r.end(b); });
});
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
(async () => {
    await new Promise((r) => srv.listen(0, "127.0.0.1", r));
    const port = srv.address().port, prof = fs.mkdtempSync(path.join(os.tmpdir(), "skidprof-"));
    const ch = spawn(chrome, [...(process.platform === "win32" ? [] : ["--use-angle=vulkan", "--enable-features=Vulkan", "--ozone-platform=headless"]), "--headless=new", "--remote-debugging-port=0", "--user-data-dir=" + prof, "--window-size=480,270", "--no-first-run", "--mute-audio", "--disable-extensions", "--ignore-gpu-blocklist", "--disable-gpu-vsync", "--disable-frame-rate-limit", "about:blank"], { stdio: "ignore" });
    let ws, code = 0;
    const t0 = Date.now(), log = (...a) => console.log(((Date.now() - t0) / 1000).toFixed(1) + "s", ...a);
    try {
        const pf = path.join(prof, "DevToolsActivePort");
        for (let i = 0; i < 100 && !fs.existsSync(pf); i++) await sleep(100);
        await sleep(200);
        const t = (await (await fetch(`http://127.0.0.1:${fs.readFileSync(pf, "utf8").split("\n")[0]}/json`)).json()).find((x) => x.type === "page");
        ws = new WebSocket(t.webSocketDebuggerUrl);
        await new Promise((r) => (ws.onopen = r));
        let id = 0;
        const p = {};
        ws.onmessage = (m) => { const d = JSON.parse(m.data); if (d.id) p[d.id]?.(d); else if (d.method === "Runtime.exceptionThrown") log("EXC", d.params.exceptionDetails.exception?.description); };
        const cmd = (method, params = {}) => new Promise((r) => { p[++id] = r; ws.send(JSON.stringify({ id, method, params })); });
        const ev = async (e) => { const r = await cmd("Runtime.evaluate", { expression: e, awaitPromise: true, returnByValue: true }); if (r.result.exceptionDetails) throw Error(r.result.exceptionDetails.exception?.description); return r.result.result.value; };
        const until = async (e) => { const s = Date.now(); while (!(await ev(e).catch(() => false))) { if (Date.now() - s > 60000) throw Error("wait " + e); await sleep(50); } };
        await cmd("Runtime.enable"); await cmd("Page.enable");
        await cmd("Page.addScriptToEvaluateOnNewDocument", { source: `localStorage.skidders_gfx="3";(()=>{const P=WebGL2RenderingContext.prototype,s=P.shaderSource;P.shaderSource=function(h,t){h.__src=t;return s.call(this,h,t)};const d=P.deleteShader;P.deleteShader=function(){}})()` });
        await cmd("Page.navigate", { url: `http://127.0.0.1:${port}/` });
        await until('typeof gameState!=="undefined"&&gameState===STATE.TITLE');
        log("game is up");
        // stop the game's own loop: from here on every frame is ours
        await ev("window.gameLoopOff=gameLoop;gameLoop=()=>{};0");
        await ev(fs.readFileSync(path.join(__dirname, "export-page.js"), "utf8") + ";0");
        if (psp) await ev(`(()=>{const T=${JSON.stringify(TRACKS)},l=T.map(([s,v],i)=>Object.assign(LEVELS.find(q=>q.seed===s),{laps:6,aiSpeed:v||[14,14.5,15,15.5,16,17][i]}));LEVELS.splice(0,LEVELS.length,...l);
            pitsOn=true;dressPits=()=>PIT_IDLE.forEach((c,b)=>{const q=new THREE.Color(c);terrU.uPitC.value[b].set(q.r,q.g,q.b)})})()`);
        await ev("EXPORT.models()");
        log("models built");
        for (let l = 0; l < TRACKS.length; l++) {
            await ev(`(async()=>{const L=${l};window.FAR=[];
              weaponsOn=true;caravansOn=false;currentLevel=LEVELS[L];gameState=STATE.LOADING;loadQueue.length=0;setQuality(3);
              generateWorld(currentLevel.seed);applySky(currentLevel.look);buildTerrain();${psp?"buildCity();":""}buildTrackside();${psp?"buildPits();EXPORT.pits();":""}buildBridges();
              for(const q of [0,1,2,3]){setQuality(q);plantNature();FAR.push(EXPORT.farCounts())}FAR.push(FAR[3]);
              buildGrass();markGrid();initCar();initAICars(false);cutCamera();gameState=STATE.RACING;updateCamera(.016);
              for(const s of [2,3,0,1]){ // full first, so its uniforms win
                setQuality(s<2?0:3);weaponsOn=!!(s&1);buildWeapons();buildRaceCars();updateTreeLOD();updateCamera(.016);updateFx(0);
                await EXPORT.level(L,s);
                if(L===0||L===5)await EXPORT.shootModels(s+(L===5?4:0));
              }
              // grass seeds for the highest setting
              setQuality(4);EXPORT.exportLevel(L,FAR);${psp?"EXPORT.exportExtras(L);":""}await EXPORT.flush();})()`);
            log("track", l + 1);
        }
        await ev(`(async()=>{ui.carSelIdx=0;for(const q of [0,3]){setQuality(q);applyDetail();renderShowroom(.01);EXPORT.shootShowroom(q?9:8);await EXPORT.shootModels(q?9:8,show.scene,show.cam)}EXPORT.exportShowroom();await EXPORT.flush();await EXPORT.exportModels();EXPORT.post();EXPORT.fonts();EXPORT.data()})()`);
        log("showroom, cars, fonts");
        const r = JSON.parse(await ev("EXPORT.finish()"));
        log(JSON.stringify(r));
        const head = Buffer.alloc(16 + blobs.length * 16);
        head.write("SSKD", 0); head.writeUInt32LE(blobs.length, 4); head.writeUInt32LE(r.meta, 8);
        const o = head.length + tmpAt;
        blobs.forEach((b, i) => { head.writeUInt32LE(head.length + b.at, 16 + i * 16); head.writeUInt32LE(b.z, 20 + i * 16); head.writeUInt32LE(b.n, 24 + i * 16); head.writeUInt32LE(b.f, 28 + i * 16); });
        const f = fs.openSync(outFile, "w"), part = Buffer.alloc(1 << 22);
        fs.writeSync(f, head);
        for (let q = 0; q < tmpAt;) { const n = fs.readSync(tmp, part, 0, part.length, q); fs.writeSync(f, part, 0, n); q += n; }
        fs.closeSync(f); fs.closeSync(tmp); fs.unlinkSync(outFile + ".tmp");
        log(`${(o / 1e6).toFixed(1)} MB written, ${(raw / 1e6).toFixed(0)} MB unpacked`);
    } catch (e) { console.log("FAIL", e.stack); code = 1; }
    if (ws) { ws.send(JSON.stringify({ id: 99999, method: "Browser.close" })); await sleep(700); }
    ch.kill(); srv.close();
    try { fs.rmSync(prof, { recursive: true, force: true, maxRetries: 5 }); } catch {}
    process.exit(code);
})();
