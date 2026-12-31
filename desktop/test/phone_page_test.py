"""The phone web app in a real browser (Chrome, touch screen of a phone) against the real engines and servers.
   phone_page_test.py <skr_phone_demo> <phone_mpc> <plugin/Content> <screenshot dir>
The page shows the plug-in's own screen. Two SKRATCHAs run: the desktop engine ("PC") and the MPC plug-in ("MPC").
Real touches (CDP Input.dispatchTouchEvent) scratch the record; the engine's record angle must follow the finger."""
import asyncio, csv, math, os, shutil, subprocess, sys, time
from playwright.async_api import async_playwright
demo, mpc, content, shots = sys.argv[1:5]
os.makedirs(shots, exist_ok=True); fails = 0; RELAX = float(os.environ.get("SKR_RELAX", "1"))
def folder(w): shutil.rmtree(w, ignore_errors=True); shutil.copytree(content, w + "/Content"); return w
W1, W2 = folder("/tmp/skr_page_pc"), folder("/tmp/skr_page_mpc")
def check(ok, what, info=""):
    global fails; fails += not ok; print(("ok   " if ok else "FAIL ") + what, info, flush=True)

def follows(log, path, col, what):
    """the best constant delay between the finger and the record, and what is left"""
    L = [tuple(map(float, r)) for r in csv.reader(open(log)) if len(r) == 5]; U, off, last = [], 0.0, None
    for r in L:                                          # the record is a loop: take its jumps out
        if last is not None and abs(r[col] - last) > .04: off -= r[col] - last
        last = r[col]; U.append((r[0], r[col] + off, r[3]))
    best = (9e9, 0)
    for d in [x * .5 for x in range(0, 320)]:
        e = []; i = 0
        for r in U:
            t = r[0] - d
            if not path[0][0] + 500 < t < path[-1][0] - 50: continue
            while path[i + 1][0] < t: i += 1
            (ta, a), (tb, bb) = path[i], path[i + 1]; e.append(r[1] - (a + (bb - a) * (t - ta) / (tb - ta)))
        m = sum(e) / len(e); best = min(best, (math.sqrt(sum((x - m) ** 2 for x in e) / len(e)) * 360, d))
    check(best[0] < 5 * RELAX and best[1] < 160, what, "error %.2f deg, delay %.1f ms (browser + plug-in), %d touches" % (best[0], best[1], len(path)))
    return U

async def main():
    exe = os.environ.get("CHROME") or shutil.which("google-chrome") or shutil.which("chromium")
    p = subprocess.Popen([demo, W1, "110", W1 + "/log.csv", "0000000a", "PC"], stdout=subprocess.PIPE, text=True); url = p.stdout.readline().strip()
    q = subprocess.Popen([mpc, "105", W2 + "/log.csv"], stdout=subprocess.PIPE, text=True, env={**os.environ, "MPC_PLUGIN_FOLDER": W2, "SKR_PHONE_IP": "127.0.0.1"}); info = q.stdout.readline().strip().split("|"); print(url, info)
    check("WARTET" in info[2] and int(info[3]) > 60, "MPC: server on by itself, address, code and QR code", str(info)); mcode = info[1].split()[-1]
    async with async_playwright() as pw:
        b = await pw.chromium.launch(executable_path=exe, args=["--no-sandbox"]); errs = []
        async def phone(w, h, u):
            c = await b.new_context(viewport={"width": w, "height": h}, device_scale_factor=float(os.environ.get("DPR", "2")), has_touch=True, is_mobile=True, locale="de-DE")
            pg = await c.new_page(); pg.on("pageerror", lambda e: errs.append(str(e))); await pg.goto(u); return c, pg
        async def ready(pg): await pg.wait_for_function("open&&nodes.some(o=>o.on&&o.s.some(q=>q.s.k==='rec'))", timeout=40000); await pg.wait_for_timeout(700)
        c, pg = await phone(844, 390, url.split("?")[0]); await pg.wait_for_selector("#login.show", timeout=40000)
        check(True, "without the code: the code screen"); await pg.fill("#cd", "111111"); await pg.wait_for_timeout(1800)
        check("stimmt nicht" in await pg.text_content("#le"), "a wrong code says so"); await pg.fill("#cd", "424242"); await ready(pg); check(not await pg.is_visible("#login"), "the right code opens the deck"); await c.close()

        c, pg = await phone(844, 390, url); await ready(pg); cdp = await c.new_cdp_session(pg); pts = {}
        async def touch(kind, i, x=None, y=None):
            if kind == "touchEnd": pts.pop(i)
            else: pts[i] = {"x": x, "y": y, "id": i, "radiusX": 8, "radiusY": 8, "force": 1}
            await cdp.send("Input.dispatchTouchEvent", {"type": kind, "touchPoints": list(pts.values())})
        # the middle of a control of the plug-in's screen, by parameter name (and button number)
        find = """([n,id,k])=>{for(const o of nodes)if(o.on&&!o.n.m)for(const q of o.s){const s=q.s;if((k?s.k===k:s.k==='b'||s.k==='k'||s.k==='xy')&&(k==='rec'||NM[s.p]===n)&&(id===null||s.id===id)){const x=s.r[0]+s.r[2]/2,y=s.r[1]+s.r[3]/2,W=innerWidth;const X=ox+x*sc,Y=oy+y*sc;return rot?[W-Y,X,s.r[3]*sc,s.r[2]*sc]:[X,Y,s.r[2]*sc,s.r[3]*sc]}}return null}"""
        names = {n: i for i, n in enumerate(open(W1 + "/names.txt").read().split("\n"))}
        await pg.evaluate("n=>{window.NM=n}", list(names))
        async def at(n, i=None, k=None):
            r = await pg.evaluate(find, [n, i, k])
            if r is None: check(False, "control " + n + " is on the screen")
            return r
        async def tap(n, i=None, wait=300): r = await at(n, i); await touch("touchStart", 9, r[0], r[1]); await asyncio.sleep(.03); await touch("touchEnd", 9); await pg.wait_for_timeout(wait)
        v = lambda n: pg.evaluate("i=>val[i]", names[n])
        await pg.screenshot(path=shots + "/phone_deck.png")
        a = await v("Start/Stop"); await tap("Start/Stop"); check(await v("Start/Stop") != a, "START / STOP")
        if await v("Start/Stop") < .5: await tap("Start/Stop")
        await tap("Slot", 2); check(round(await v("Slot") * 7) == 2, "sample pad 3"); await tap("Deck", 1); check(await v("Deck") == 1, "deck B"); await tap("Deck", 0)
        for k in range(3): await tap("Layout Tap", wait=700); await pg.screenshot(path=shots + "/phone_layout%d.png" % k)
        await pg.evaluate("n=>set(n,.2)", names["Style"] if "Style" in names else names["A Style"]); await pg.wait_for_timeout(1200); await pg.screenshot(path=shots + "/phone_look.png")
        check(await pg.evaluate("[...looks].includes(2)") , "another look: its label is loaded"); await pg.evaluate("n=>set(n,5/9)", names["A Style"]); await pg.wait_for_timeout(500)

        async def scratch(secs):
            R = await at("", None, "rec"); land = not await pg.evaluate("rot")
            def on(t, r=.75):
                x, y = R[2] / 2 * r * math.sin(t * 2 * math.pi), -R[3] / 2 * r * math.cos(t * 2 * math.pi)
                if not land: x, y = R[2] / 2 * r * math.cos(t * 2 * math.pi), R[3] / 2 * r * math.sin(t * 2 * math.pi)
                return R[0] + x, R[1] + y
            await touch("touchStart", 1, *on(.1)); await pg.wait_for_timeout(300); t0 = time.monotonic() * 1000; await pg.wait_for_timeout(1500); t1 = time.monotonic() * 1000
            path = []; s0 = time.monotonic()
            while (s := time.monotonic() - s0) < secs:
                a = .22 * math.sin(2 * math.pi * 1.5 * s) * min(1, s * 3); await touch("touchMove", 1, *on(.1 + a)); path.append((time.monotonic() * 1000, a)); await asyncio.sleep(.012)
            return on, path, t0, t1
        on, path, t0, t1 = await scratch(3.0); await touch("touchEnd", 1); await pg.wait_for_timeout(500); t2 = time.monotonic() * 1000; await pg.wait_for_timeout(700); t3 = time.monotonic() * 1000
        # hand on the record and CUT at once
        await touch("touchStart", 1, *on(.3)); r = await at("Cut Latch")
        for k in range(20): await touch("touchMove", 1, *on(.3 + k * .02)); await asyncio.sleep(.014)
        await touch("touchStart", 2, r[0], r[1]); c0 = time.monotonic() * 1000
        for k in range(20, 60): await touch("touchMove", 1, *on(.3 + k * .02)); await asyncio.sleep(.014)
        c1 = time.monotonic() * 1000; await touch("touchEnd", 2); await touch("touchEnd", 1)
        x = await at("Crossfader"); await touch("touchStart", 3, x[0] - x[2] * .43, x[1])
        for k in range(21): await touch("touchMove", 3, x[0] - x[2] * .43 + x[2] * .86 * k / 20, x[1]); await asyncio.sleep(.014)
        await touch("touchEnd", 3); await pg.wait_for_timeout(400); xv = await v("Crossfader"); check(abs(xv - 1) < .02, "crossfader to B", str(xv))
        # the browser: open the built-in samples, carry the first sound onto pad 6
        await pg.evaluate("setTab(1)"); await pg.wait_for_timeout(900); f = await at("Browser X", None, "xy"); s = await pg.evaluate("sc"); X = f[0] - f[2] / 2; Y = f[1] - f[3] / 2
        await touch("touchStart", 5, X + 200 * s, Y + 93 * s); await asyncio.sleep(.02); await touch("touchEnd", 5); await pg.wait_for_timeout(1200)
        nm = await pg.evaluate("i=>txt[i]", names["List 1"]); await touch("touchStart", 5, X + 200 * s, Y + 30 * s); await asyncio.sleep(.05)
        for k in range(1, 26): await touch("touchMove", 5, X + (200 + k * 27.6) * s, Y + (30 + k * 3.2) * s); await asyncio.sleep(.02)
        await asyncio.sleep(.15); await pg.screenshot(path=shots + "/phone_browser.png"); await touch("touchEnd", 5); await pg.wait_for_timeout(1800)
        got = await pg.evaluate("i=>txt[i]", names["A Slot 6 Name"]); check(bool(nm) and got[:6] == nm[:6], "browser: a sound dragged onto pad 6", "%s -> %s" % (nm, got)); await pg.screenshot(path=shots + "/phone_browser2.png")
        # the same page, now with the MPC
        await pg.evaluate("setTab(0)"); await pg.evaluate("n=>set(n,0)", names["Crossfader"]); await pg.wait_for_function("[...D.values()].some(d=>d.kind==='MPC')", timeout=8000)
        await pg.locator("#dv").dispatch_event("pointerdown"); await pg.wait_for_timeout(300); await pg.screenshot(path=shots + "/phone_devices.png")
        await pg.locator("#dl .k", has_text="MPC").dispatch_event("pointerdown"); await pg.wait_for_selector("#login.show"); await pg.fill("#cd", mcode); await ready(pg)
        check(await pg.evaluate("here().kind") == "MPC", "switched to the MPC, same page"); await pg.wait_for_timeout(500)
        on, path2, *_ = await scratch(3.0); await touch("touchEnd", 1); await pg.wait_for_timeout(600); await pg.screenshot(path=shots + "/phone_mpc.png")
        await pg.evaluate("goTo([...D.values()].find(d=>d.kind==='PC'))"); await ready(pg); await pg.evaluate("goTo([...D.values()].find(d=>d.kind==='MPC'))"); await ready(pg); check(not await pg.is_visible("#login"), "back and forth without typing the code again")
        await pg.reload(); await pg.wait_for_function("open&&here()&&here().kind==='MPC'", timeout=15000); check(True, "opened again: the MPC is chosen by itself"); await c.close()
        # held upright: the picture lies on its side, the finger still fits
        c, pg = await phone(390, 844, url); await ready(pg); cdp = await c.new_cdp_session(pg); pts.clear(); await pg.evaluate("n=>{window.NM=n}", list(names)); on, path3, *_ = await scratch(2.5); await touch("touchEnd", 1); await pg.screenshot(path=shots + "/phone_upright.png"); await c.close()
        for n, (w, h) in {"small": (667, 375), "tablet": (1180, 820), "wide": (932, 430)}.items():
            c, pg = await phone(w, h, url); await ready(pg); await pg.screenshot(path=shots + "/phone_%s.png" % n)
            o = await pg.evaluate("[...document.querySelectorAll('#ui,#bar>div')].filter(e=>{const r=e.getBoundingClientRect();return r.right>innerWidth+1||r.bottom>innerHeight+1||r.left<-1||r.top<-1||r.height<30}).length"); check(o == 0, n + ": everything fits"); await c.close()
        await b.close(); check(not errs, "no script errors", str(errs))
    p.wait(); q.wait()
    U = follows(W1 + "/log.csv", path, 1, "the record follows the finger"); seg = [r for r in U if t0 < r[0] < t1]
    check(max(r[1] for r in seg) - min(r[1] for r in seg) < .0005 and max(r[2] for r in seg) < .003, "finger rests 1.5 s: the record stands")
    z = [r for r in U if t2 < r[0] < t3]; check(abs((z[-1][1] - z[0][1]) / (z[-1][0] - z[0][0]) * 60000 - 100 / 3) < .6, "finger off: 33 1/3 again")
    z = [r for r in U if c0 + 160 < r[0] < c1 - 10]; check(max(r[2] for r in z) < .003, "CUT while scratching: silent")
    follows(W2 + "/log.csv", path2, 1, "MPC plug-in: the record follows the finger"); follows(W1 + "/log.csv", path3, 1, "held upright: the record follows the finger")
asyncio.run(main()); print("failed:", fails); sys.exit(1 if fails else 0)
