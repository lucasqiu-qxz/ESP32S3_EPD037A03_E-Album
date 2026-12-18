"""Integration test for tools/album.html. Uses Edge and simulated device endpoints."""
from pathlib import Path
from playwright.sync_api import sync_playwright

root = Path(__file__).resolve().parents[1]
page_file = root / "tools/album.html"
art = root / ".pio/poster.png"
actions = []
frames = []
errors = []

def device(route):
    request = route.request
    if request.method == "GET" and request.url == "http://album.test/":
        route.fulfill(path=page_file, content_type="text/html; charset=utf-8")
    elif request.method == "POST" and request.headers.get("x-album-key") == "testkey":
        actions.append(request.headers["x-action"])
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
    assert page.evaluate("document.body.scrollWidth <= innerWidth")
    assert page.evaluate("""() => {
        const p = new Uint8ClampedArray(480*720*4);
        inks.forEach((rgb,i)=>p.set([...rgb,255],4*i));
        const b=convert(p,true);
        return b.length===172800 && b[0]===1 && b[1]===35 && b[2]===86;
    }""")
    page.set_input_files("#file", art)
    page.wait_for_function("!document.getElementById('send').disabled")
    page.screenshot(path=str(root / ".pio/remote.png"), full_page=True)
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
    assert actions == ["upload","next","prev","calendar","photo","sync"], actions
    page.goto(page_file.as_uri())
    assert not page.is_visible("#remote")
    page.set_input_files("#file", art)
    with page.expect_download() as download:
        page.click("#save")
    assert download.value.suggested_filename == "01.e6"
    assert download.value.path().read_bytes() == frames[0]
    assert not errors, errors
    browser.close()
    print("PASS: conversion, upload, four directions, time sync, offline download")
