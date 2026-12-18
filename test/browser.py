"""Integration test for tools/album.html. Uses Edge and simulated device endpoints."""
from pathlib import Path
import json
import hashlib
from playwright.sync_api import sync_playwright

root = Path(__file__).resolve().parents[1]
page_file = root / "tools/album.html"
art = root / ".pio/poster.png"
actions = []
frames = []
errors = []
options = {"minutes": 5}

def device(route):
    request = route.request
    if request.method == "GET" and request.url == "http://album.test/":
        route.fulfill(path=page_file, content_type="text/html; charset=utf-8")
    elif request.url.endswith("/slots") and request.headers.get("x-album-key") == "testkey":
        assert request.method == "GET"
        route.fulfill(body="[1,7,50]",content_type="application/json")
    elif request.url.endswith("/settings") and request.headers.get("x-album-key") == "testkey":
        if request.method == "POST":
            options.update(minutes=int(request.headers["x-minutes"]))
        route.fulfill(body=json.dumps(options),content_type="application/json")
    elif request.method == "POST" and request.headers.get("x-album-key") == "testkey":
        actions.append(request.headers["x-action"])
        if actions[-1] == "show":
            assert request.headers["x-slot"] == "50" and not request.post_data_buffer
        if actions[-1] in ("calendar", "sync"):
            assert 1704067200 <= int(request.headers["x-time"]) <= 2147483647
        if request.url.endswith("/photo"):
            assert request.headers["x-slot"] == "01"
            frames.append(request.post_data_buffer)
        route.fulfill(body="OK")
    else:
        route.abort()

with sync_playwright() as pw:
    browser = pw.chromium.launch(channel="msedge", headless=True)
    page = browser.new_page(viewport={"width":390, "height":844}, has_touch=True)
    page.set_default_timeout(7000)
    page.on("pageerror", lambda e: errors.append(str(e)))
    page.route("http://album.test/**", device)
    page.goto("http://album.test/#testkey")
    page.select_option("#savedSlot","07")
    page.select_option("#savedSlot","50")
    assert not actions
    with page.expect_response("http://album.test/control"):
        page.click("#showSlot")
    assert actions == ["show"]
    assert page.evaluate("document.body.scrollWidth <= innerWidth")
    page.click("summary")
    page.wait_for_function("!document.getElementById('apply').disabled")
    assert page.input_value("#minutes") == "5"
    page.select_option("#minutes","0")
    with page.expect_response("http://album.test/settings"):
        page.click("#apply")
    assert options == {"minutes":0}
    page.reload()
    page.click("summary")
    page.wait_for_function("!document.getElementById('apply').disabled")
    assert page.input_value("#minutes") == "0"
    page.click("summary")
    assert page.evaluate("""() => {
        const p = new Uint8ClampedArray(480*720*4);
        inks.forEach((rgb,i)=>p.set([...rgb,255],4*i));
        const b=convert(p,true);
        return b.length===172800 && b[0]===1 && b[1]===35 && b[2]===86;
    }""")
    page.set_input_files("#file", art)
    page.wait_for_function("!document.getElementById('send').disabled")
    def matches(name):
        return page.evaluate("""name => {
          const data = ctx.getImageData(0,0,W,H).data;
          const expected = {original, pixels, simulation}[name].data;
          return expected.every((v,i)=>v===data[i]);
        }""",name)
    assert matches("original")
    # Draw the decoded photo into an independent, unquantized reference canvas.
    assert page.evaluate("""() => {
        const ref=document.createElement('canvas');
        ref.width=W; ref.height=H;
        const c=ref.getContext('2d',{willReadFrequently:true});
        c.fillStyle='white'; c.fillRect(0,0,W,H);
        const s=Math.max(W/picture.width,H/picture.height);
        const w=picture.width*s, h=picture.height*s;
        c.drawImage(picture,(W-w)/2,(H-h)/2,w,h);
        const data=ctx.getImageData(0,0,W,H).data;
        return c.getImageData(0,0,W,H).data.every((v,i)=>data[i]===v);
    }""")
    page.evaluate("window.savedBytes=packed.slice()")
    page.screenshot(path=str(root / ".pio/remote.png"), full_page=True)
    for mode, expected in [("paper","simulation"),("pixels","pixels"),("original","original")]:
        page.click('[data-view="'+mode+'"]')
        assert matches(expected)
        if expected != "original":
            assert not matches("original")
        assert page.evaluate("packed.every((b,i)=>b===savedBytes[i])")
    assert page.evaluate("document.body.scrollWidth <= innerWidth")
    page.on("dialog", lambda d: d.accept())
    with page.expect_response("http://album.test/photo"):
        page.click("#send")
    assert len(frames[0]) == 172800
    assert all(b >> 4 in (0,1,2,3,5,6) and b & 15 in (0,1,2,3,5,6) for b in frames[0])
    page.locator("#paper").scroll_into_view_if_needed()
    cdp = page.context.new_cdp_session(page)
    b = page.locator("#paper").bounding_box()
    x, y = b["x"] + b["width"]/2, b["y"] + b["height"]/2
    for dx, dy in [(-50, 0),(50, 0),(0,-60),(0,60)]:
        with page.expect_response("http://album.test/control"):
            for kind, points in [("touchStart", [{"x":x,"y":y}]),
                                 ("touchMove", [{"x":x+dx,"y":y+dy}]),
                                 ("touchEnd", [])]:
                cdp.send("Input.dispatchTouchEvent", {"type":kind,"touchPoints":points})
    with page.expect_response("http://album.test/control"):
        page.click('[data-cmd="sync"]')
    assert actions == ["show","upload","next","prev","calendar","photo","sync"], actions
    page.goto(page_file.as_uri())
    assert not page.is_visible("#remote")
    page.set_input_files("#file", art)
    with page.expect_download() as download:
        page.click("#save")
    assert download.value.suggested_filename == "01.e6"
    assert download.value.path().read_bytes() == frames[0]
    for fit in ("contain", "cover"):
        page.select_option("#fit",fit)
        for mode in ("flat", "dither"):
            page.select_option("#mode",mode)
            page.click('[data-view="paper"]')
            assert matches("simulation")
            page.click('[data-view="original"]')
            assert matches("original")
    baseline = root / ".pio/board-check/original-album.html"
    if baseline.exists():
        page.goto(baseline.as_uri())
        page.set_input_files("#file", art)
        with page.expect_download() as download:
            page.click("#save")
        assert download.value.path().read_bytes() == frames[0]
        print("Identical to previous firmware:",hashlib.sha256(frames[0]).hexdigest())
    assert not errors, errors
    browser.close()
    print("PASS: settings, original/paper/pixel previews, upload, swipes, sync, offline download")
