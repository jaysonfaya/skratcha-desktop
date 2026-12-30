"""The phone web app in a real browser (Chrome, touch screen of a phone) against the real engine and server.
   phone_page_test.py <skr_phone_demo> <samples dir> <screenshot dir>
Real touches (CDP Input.dispatchTouchEvent) scratch the record; the engine's record angle must follow the finger."""
import asyncio, csv, math, os, shutil, subprocess, sys, time
from playwright.async_api import async_playwright
demo, samples, shots = sys.argv[1:4]
work = "/tmp/skr_page"; shutil.rmtree(work, ignore_errors=True); os.makedirs(work + "/Content"); shutil.copytree(samples, work + "/Content/Samples"); os.makedirs(shots, exist_ok=True)
fails = 0
def check(ok, what, info=""):
    global fails; fails += not ok; print(("ok   " if ok else "FAIL ") + what, info, flush=True)

async def main():
    exe = os.environ.get("CHROME") or shutil.which("google-chrome") or shutil.which("chromium")
    p = subprocess.Popen([demo, work, "90", work + "/log.csv"], stdout=subprocess.PIPE, text=True); url = p.stdout.readline().strip(); print(url)
    async with async_playwright() as pw:
        b = await pw.chromium.launch(executable_path=exe, args=["--no-sandbox"])
        errs = []
        async def phone(w, h, u):
            c = await b.new_context(viewport={"width": w, "height": h}, device_scale_factor=float(os.environ.get("DPR", "2")), has_touch=True, is_mobile=True, locale="de-DE")
            pg = await c.new_page(); pg.on("pageerror", lambda e: errs.append(str(e))); await pg.goto(u); return c, pg
        # the code screen
        c, pg = await phone(390, 844, url.split("?")[0]); await pg.wait_for_timeout(300)
        check(await pg.is_visible("#login"), "without the code: the code screen"); await pg.fill("#cd", "111111"); await pg.wait_for_timeout(1500)
        check("stimmt nicht" in await pg.text_content("#le"), "a wrong code says so"); await pg.screenshot(path=shots + "/phone_code.png")
        await pg.fill("#cd", "424242"); await pg.wait_for_timeout(700); check(not await pg.is_visible("#login"), "the right code opens the deck"); await c.close()
        c, pg = await phone(844, 390, url); await pg.wait_for_timeout(900)
        names = await pg.eval_on_selector_all(".pad span", "e=>e.map(x=>x.textContent)"); check(all(names) and len(names) == 8, "8 record names", str(names))
        cdp = await c.new_cdp_session(pg); pts = {}
        async def touch(kind, i, x=None, y=None):
            if kind == "touchEnd": pts.pop(i)
            else: pts[i] = {"x": x, "y": y, "id": i, "radiusX": 8, "radiusY": 8, "force": 1}
            await cdp.send("Input.dispatchTouchEvent", {"type": kind, "touchPoints": list(pts.values())})
        bx = await pg.eval_on_selector("#deck", "e=>{const r=e.getBoundingClientRect();return [r.x+r.width/2,r.y+r.height/2,Math.min(r.width,r.height)/2]}")
        def at(turn, r=.75): return bx[0] + bx[2] * r * math.sin(turn * 2 * math.pi), bx[1] - bx[2] * r * math.cos(turn * 2 * math.pi)
        play = "document.getElementById('play').classList.contains('on')"
        async def tap(sel):
            r = await pg.eval_on_selector(sel, "e=>{const r=e.getBoundingClientRect();return [r.x+r.width/2,r.y+r.height/2]}"); await touch("touchStart", 9, *r); await touch("touchEnd", 9); await pg.wait_for_timeout(180)
        on0 = await pg.evaluate(play); await tap("#play"); check(await pg.evaluate(play) != on0, "START / STOP")
        if not await pg.evaluate(play): await tap("#play")
        await tap(".pad:nth-child(3)"); check(await pg.evaluate("document.querySelectorAll('.pad')[2].classList.contains('on')"), "sample key 3")
        await tap("#db"); check(await pg.evaluate("document.getElementById('db').classList.contains('on')"), "deck B"); await tap("#da")
        await pg.wait_for_timeout(600); await pg.screenshot(path=shots + "/phone_landscape.png")
        # the looks: the plug-in's look shows here, choosing one here changes the plug-in
        check(await pg.evaluate("lk") == 5, "look of the plug-in at the start", str(await pg.evaluate("lk")))
        for i in range(10):
            await tap("#look"); await pg.wait_for_timeout(250)
            if i == 0: await pg.wait_for_timeout(500); await pg.screenshot(path=shots + "/phone_looks.png")
            await tap("#lg .k:nth-child(%d)" % (i + 1)); await tap("#kc"); await pg.wait_for_timeout(1100)
            check(await pg.evaluate("lk") == i and await pg.evaluate("S.st") == i, "look %d: phone and plug-in" % i)
            if i in (3, 7, 9): await pg.screenshot(path=shots + "/phone_look%d.png" % i)
        await tap("#look"); await tap("#lg .k:nth-child(6)"); await tap("#kc"); await pg.wait_for_timeout(1000)
        # hold still
        await touch("touchStart", 1, *at(.1)); await pg.wait_for_timeout(300); t0 = time.monotonic() * 1000; await pg.wait_for_timeout(1500); t1 = time.monotonic() * 1000
        # scratch: a sine, touches as fast as the browser takes them; the true angle comes from our own clock
        path = []; s0 = time.monotonic()
        while (s := time.monotonic() - s0) < 3.0:
            a = .22 * math.sin(2 * math.pi * 1.5 * s) * min(1, s * 3); await touch("touchMove", 1, *at(.1 + a)); path.append((time.monotonic() * 1000, a)); await asyncio.sleep(.012)
        await pg.screenshot(path=shots + "/phone_hold.png")
        await touch("touchEnd", 1); await pg.wait_for_timeout(500); t2 = time.monotonic() * 1000; await pg.wait_for_timeout(700); t3 = time.monotonic() * 1000
        # hand on the record and CUT at once
        await touch("touchStart", 1, *at(.3)); r = await pg.eval_on_selector("#cut", "e=>{const r=e.getBoundingClientRect();return [r.x+r.width/2,r.y+r.height/2]}")
        for k in range(20): await touch("touchMove", 1, *at(.3 + k * .02)); await asyncio.sleep(.014)
        await touch("touchStart", 2, *r); c0 = time.monotonic() * 1000
        for k in range(20, 50): await touch("touchMove", 1, *at(.3 + k * .02)); await asyncio.sleep(.014)
        c1 = time.monotonic() * 1000; await touch("touchEnd", 2); await touch("touchEnd", 1)
        # crossfader
        x = await pg.eval_on_selector("#xf", "e=>{const r=e.getBoundingClientRect();return [r.x,r.y+r.height/2,r.width]}")
        await touch("touchStart", 3, x[0] + 34, x[1])
        for k in range(21): await touch("touchMove", 3, x[0] + 34 + (x[2] - 68) * k / 20, x[1]); await asyncio.sleep(.014)
        await touch("touchEnd", 3); await pg.wait_for_timeout(400); xv = await pg.evaluate("S.x"); check(abs(xv - 1) < .02, "crossfader to B", str(xv)); await pg.wait_for_timeout(200)
        await tap("#set"); await pg.wait_for_timeout(200); await pg.screenshot(path=shots + "/phone_settings.png"); await tap("[data-o=side][data-v='1']"); await tap("#cl"); await pg.wait_for_timeout(200); await pg.screenshot(path=shots + "/phone_right.png")
        await c.close()
        for n, w, h in (("portrait", 390, 844), ("small", 375, 667), ("tablet", 1180, 820), ("small_land", 667, 375)):
            c, pg = await phone(w, h, url); await pg.wait_for_timeout(700); await pg.screenshot(path=f"{shots}/phone_{n}.png")
            o = await pg.evaluate("[...document.querySelectorAll('#app .k,#xf,#deck')].filter(e=>{const r=e.getBoundingClientRect();return r.right>innerWidth+1||r.bottom>innerHeight+1||r.width<30||r.height<30}).map(e=>e.id||e.className)"); check(not o, f"{n}: everything fits", str(o)); await c.close()
        await b.close(); check(not errs, "no script errors", str(errs))
    p.wait()
    L = [tuple(map(float, r)) for r in csv.reader(open(work + "/log.csv"))]
    U, off, last = [], 0.0, None                         # the record is a loop: take its jumps out
    for r in L:
        if last is not None and abs(r[1] - last) > .04: off -= r[1] - last
        last = r[1]; U.append((r[0], r[1] + off) + r[2:])
    L = U
    seg = [r for r in L if t0 < r[0] < t1]; check(max(r[1] for r in seg) - min(r[1] for r in seg) < .0005 and max(r[3] for r in seg) < .003, "finger rests 1.5 s: the record stands")
    best = (9e9, 0)
    for d in [x * .5 for x in range(0, 240)]:
        e = []; i = 0
        for r in L:
            t = r[0] - d
            if not path[0][0] + 500 < t < path[-1][0] - 50: continue
            while path[i + 1][0] < t: i += 1
            (ta, a), (tb, bb) = path[i], path[i + 1]; e.append(r[1] - (a + (bb - a) * (t - ta) / (tb - ta)))
        m = sum(e) / len(e); v = math.sqrt(sum((x - m) ** 2 for x in e) / len(e)) * 360
        best = min(best, (v, d))
    check(best[0] < 5 * float(os.environ.get("SKR_RELAX", "1")) and best[1] < 140, "the record follows the finger on the page", "error %.2f deg, delay %.1f ms (browser + plug-in), %d touches" % (best[0], best[1], len(path)))
    q = [r for r in L if t2 < r[0] < t3]; check(abs((q[-1][1] - q[0][1]) / (q[-1][0] - q[0][0]) * 60000 - 100 / 3) < .6, "finger off: 33 1/3 again")
    q = [r for r in L if c0 + 160 < r[0] < c1 - 10]; check(max(r[3] for r in q) < .003, "CUT while scratching: silent")
    print("failed:", fails); sys.exit(1 if fails else 0)
asyncio.run(main())
