"""Run with python web/tests/pwa.py URL after serving the PWA under a subpath.
Requires playwright, numpy, Pillow and tifffile. Only generated photos are used.
"""

import argparse
import io
import re
import tempfile
import time
from pathlib import Path
from urllib.parse import urlsplit

import numpy as np
import tifffile
from PIL import Image, ImageCms, ImageOps
from playwright.sync_api import sync_playwright


def fixtures(folder):
    # Odd dimensions, larger than the interactive preview to detect downscaled exports.
    png = folder / '梯度.png'
    y, x = np.ogrid[:1231, :2017]
    pixels = np.empty((1231, 2017, 3), np.uint8)
    pixels[:, :, 0] = 34 + x // 11
    pixels[:, :, 1] = 8 + y // 6
    pixels[:, :, 2] = 24 + (x + y) // 16
    Image.fromarray(pixels).save(png)

    # A no-thumbnail Bayer DNG. Orientation 6 rotates bright lower rows to the left.
    dng = folder / 'rotation.dng'
    bayer = np.full((128, 192), 500, np.uint16)
    bayer[64:] = 2050
    bayer[::2, ::2] //= 2
    bayer[1::2, 1::2] = bayer[1::2, 1::2] * 3 // 4
    write_bayer(dng, bayer)
    return png, dng


def write_bayer(dng, bayer, forward=None):
    matrix = [324045, -153710, -49853, -96927, 187600, 4156, 5564, -20403, 105720]
    tags = [(274, 'H', 1, 6, False), (271, 's', 0, 'Darkroom', False),
            (272, 's', 0, 'Test', False), (50708, 's', 0, 'Darkroom Test', False),
            (50706, 'B', 4, (1, 4, 0, 0), False), (33421, 'H', 2, (2, 2), False),
            (33422, 'B', 4, (0, 1, 1, 2), False), (50717, 'I', 1, 4096, False),
            (50721, '2i', 9, [v for m in matrix for v in (m, 100000)], False),
            (50728, '2I', 3, (1, 2, 1, 1, 3, 4), False), (50778, 'H', 1, 21, False)]
    if forward:
        tags.append((50964, '2i', 9, [v for m in forward for v in (m, 10_000_000)], False))
    tifffile.imwrite(dng, bayer, photometric=32803, extratags=tags, metadata=None)


# Read the actual displayed pixels rather than internal state or a fixture snapshot.
PROBE = """() => {
  const image = document.querySelector('#image')
  if (!image?.clientWidth || !image.width || !image.height) return null
  const tile = document.createElement('canvas')
  tile.width = 19; tile.height = 13
  const c = tile.getContext('2d')
  c.drawImage(image, 0, 0, tile.width, tile.height)
  const a = c.getImageData(0, 0, tile.width, tile.height).data
  return a[3] ? Array.from(a).join(',') : null
}"""


def wait_until(page, expression, accept=bool):
    # wait_for_function uses eval, which production CSP disallows.
    deadline = time.monotonic() + 20
    while time.monotonic() < deadline:
        value = page.evaluate(expression)
        if accept(value):
            return value
        page.wait_for_timeout(75)
    raise AssertionError(f'Timed out waiting for {expression[:60]}')


def wait_image(page, old=None, want=None):
    return wait_until(page, PROBE, lambda value: value and value != old and (not want or value == want))


def launch(page, url):
    page.goto(url)
    wait_until(page, '!!navigator.serviceWorker?.controller')
    info = page.evaluate("""async () => {
      const link = document.querySelector('link[rel=manifest]').href
      const m = await (await fetch(link)).json()
      return [m.display, new URL(m.start_url, link).href, navigator.serviceWorker.controller.scriptURL]
    }""")
    assert info[0] == 'standalone' and info[1].startswith(url) and info[2].startswith(url), info


def check_update(ctx, url, original):
    # Updating another tab must not discard the open editor or its work.
    cmake = (Path(__file__).resolve().parents[2] / 'CMakeLists.txt').read_text()
    version = re.search(r'project\(DigitalDarkroom VERSION (\d+\.\d+\.\d+)', cmake)[1]
    tab = ctx.new_page()
    tab.goto(url + 'update-' + version + '.html')
    tab.wait_for_url(url)
    notice = tab.locator('#updateNotice')
    notice.wait_for(state='visible')
    assert version in notice.inner_text() and '其他暗房分頁' in notice.inner_text()
    notice.locator('button').tap()
    assert notice.is_hidden()
    wait_image(tab, want=original)
    tab.close()


def export(page, folder, fmt, space, *, quality=None, timeout=30_000):
    page.tap('#export')
    page.select_option('#format', fmt)
    if space is not None:
        page.select_option('#space', str(space))
    if quality is not None:
        page.select_option('#quality', str(quality))
    page.tap('#saveExport')
    page.wait_for_selector('#download[href^="blob:"]', timeout=timeout)
    with page.expect_download() as download:
        page.tap('#download')
    path = folder / ('out-' + download.value.suggested_filename)
    download.value.save_as(path)
    if page.locator('#exportDialog').is_visible():
        page.tap('#exportDialog .dismiss')
    return path


def check_jpeg(path, size, color):
    with Image.open(path) as img:
        assert img.format == 'JPEG' and img.size == size, (img.format, img.size)
        icc = ImageCms.getProfileName(ImageCms.getOpenProfile(io.BytesIO(img.info['icc_profile'])))
        assert color.lower() in icc.lower(), icc
        return np.asarray(img).astype(float)


def fit(page, width, height):
    page.set_viewport_size({'width': width, 'height': height})
    page.evaluate('new Promise(resolve => requestAnimationFrame(() => requestAnimationFrame(() => resolve(true))))')
    assert page.evaluate('document.documentElement.scrollWidth <= innerWidth + 1')
    for selector in ('#image', '#controls', '#export'):
        box = page.locator(selector).bounding_box()
        assert box and box['width'] > 1 and box['height'] > 1, (selector, box)
        assert -.5 <= box['x'] <= width - box['width'] + .5, (selector, box)
        assert -.5 <= box['y'] <= height - box['height'] + .5, (selector, box)


def choose_files(page, files, trigger='#import'):
    # A single tap must open the unfiltered OS picker, even after an error.
    with page.expect_file_chooser() as chooser:
        page.tap(trigger)
    assert chooser.value.element.get_attribute('id') == 'files'
    assert chooser.value.is_multiple() and not chooser.value.element.get_attribute('accept')
    assert not page.locator('#sheet').is_visible()
    chooser.value.set_files(files)
    page.wait_for_selector('#import:enabled')


def check_raw_import(page, folder, dng):
    # File providers can lose the extension or supply the wrong MIME type.
    source = dng.read_bytes()
    for name, mime in [('檔案', 'application/octet-stream'), ('照片.jpg', 'image/jpeg')]:
        choose_files(page, {'name': name, 'mimeType': mime, 'buffer': source})
        assert page.locator('#filename').text_content() == name
        assert page.locator('#sourceType').text_content() == 'RAW'
        assert page.locator('#image').evaluate('c => [c.width, c.height]') == [128, 192]

    # Preserve the actual bytes but remove File metadata on IndexedDB readback.
    page.evaluate('''async () => {
        const db = await import('./library.js')
        const id = await db.read('settings', 'recent'), file = await db.read('originals', id)
        await db.save('originals', id, file.slice(0, file.size, 'application/octet-stream'))
    }''')
    page.reload()
    page.wait_for_selector('#import:enabled')
    assert 'RAW' in page.locator('#dimensions').text_content()
    assert export(page, folder, 'original', None).read_bytes() == source
    raw = check_jpeg(export(page, folder, 'jpeg', 0), (128, 192), 'sRGB')
    assert raw[96, 32].mean() > raw[96, 96].mean() + 30

    # A JPEG delivered with a RAW label must not appear as a RAW negative.
    jpeg = io.BytesIO()
    Image.new('RGB', (321, 199), (112, 80, 70)).save(jpeg, 'JPEG')
    choose_files(page, {'name': 'preview.DNG', 'mimeType': 'image/x-adobe-dng', 'buffer': jpeg.getvalue()})
    assert page.locator('#sourceType').text_content() == 'JPEG'
    assert not page.locator('#sheet').is_visible()
    assert export(page, folder, 'original', None).read_bytes() == jpeg.getvalue()

    # A failed import must leave the selected image and library untouched.
    before = wait_image(page)
    count = """async () => (await (await import('./library.js')).read('photos')).length"""
    previous = page.evaluate(count)
    choose_files(page, {'name': 'truncated.dng', 'mimeType': 'image/x-adobe-dng', 'buffer': source[:32]})
    assert page.evaluate(count) == previous and page.evaluate(PROBE) == before
    page.wait_for_selector('#sheet.importSheet[open]')
    assert 'truncated.dng' in page.locator('#sheet').inner_text()
    assert not page.locator('#status').is_visible()
    choose_files(page, [{'name': 'shared.jpg', 'mimeType': 'image/jpeg', 'buffer': jpeg.getvalue()},
                        {'name': 'real.DnG', 'mimeType': 'application/octet-stream', 'buffer': source}],
                 trigger='#sheet button:has-text("重新選取")')
    assert not page.locator('#sheet').is_visible()
    assert page.locator('#sourceType').text_content() == 'RAW'
    assert page.evaluate(count) == previous + 2
    page.tap('#library')
    page.locator('.tile', has_text='shared.jpg').tap()
    page.wait_for_selector('#import:enabled')
    assert page.locator('#sourceType').text_content() == 'JPEG'


def check_large_jpeg(page, folder):
    # Above the former 54 MP limit. One-pixel stripes distinguish a true
    # full-resolution render from a resized 1440 px preview.
    size = (9504, 6336)
    patches = [(32, 32), (4752, 3168), (9440, 6304)]
    source = folder / 'large.jpg'
    img = Image.new('L', size, 128)
    for left, top in patches:
        for x in range(left, left + 32):
            img.paste(224 if x % 2 else 32, (x, top, x + 1, top + 16))
    img.save(source, quality=100)
    img.close()
    choose_files(page, source)
    assert page.locator('#filename').text_content() == source.name
    path = export(page, folder, 'jpeg', 1, quality=100, timeout=120_000)
    with Image.open(path) as out:
        assert out.format == 'JPEG' and out.size == size, (out.format, out.size)
        profile = ImageCms.getOpenProfile(io.BytesIO(out.info['icc_profile']))
        assert 'Display P3' in ImageCms.getProfileName(profile)
        out.draft('L', size)  # Decode only luminance, retaining every pixel.
        for x, y in patches:
            assert out.getpixel((x + 9, y + 8)) - out.getpixel((x + 8, y + 8)) > 130, (x, y)
        return out.info['icc_profile']


def check_wide_jpeg(page, folder, space, profile):
    # Embed the output profile in a fresh, saturated source. A browser sRGB
    # detour turns the Display P3 green patch into roughly (117, 251, 76).
    name = 'Display P3' if space == 1 else 'Adobe RGB'
    source = folder / f'wide-{space}.jpg'
    chart = Image.new('RGB', (384, 256))
    for i, rgb in enumerate([(255, 0, 0), (0, 255, 0), (0, 0, 255),
                             (212, 248, 0), (35, 204, 170), (120, 120, 120)]):
        x, y = i % 3 * 128, i // 3 * 128
        chart.paste(rgb, (x, y, x + 128, y + 128))
    exif = Image.Exif()
    exif[274] = 6 if space == 1 else 7
    exif[270] = 'x' * 9200  # ICC starts after the 8 KiB format probe.
    chart.save(source, quality=100, subsampling=0, progressive=True, exif=exif, icc_profile=profile)
    with Image.open(source) as im:
        expected = np.array(ImageOps.exif_transpose(im), dtype=int)[64::128, 64::128]
    choose_files(page, source)
    assert name in page.locator('#dimensions').text_content()
    actual = check_jpeg(export(page, folder, 'jpeg', space, quality=100), (256, 384), name)
    np.testing.assert_allclose(actual[64::128, 64::128], expected, atol=2)

    # Sample 3 faces of the RGB cube. A few ULPs outside the gamut after a
    # matrix round trip once turned some zero-blue samples into 6.6/255.
    values = np.arange(0, 256, 4, dtype=np.uint8)
    values[-1] = 255
    a, b = np.meshgrid(values, values)
    zero = np.zeros_like(a)
    grid = np.vstack([np.dstack(channels) for channels in
                      [(a, b, zero), (a, b, 255 - zero), (zero, b, a)]])
    source = folder / f'boundary-{space}.jpg'
    Image.fromarray(grid.repeat(8, axis=0).repeat(8, axis=1)).save(
        source, quality=100, subsampling=0, icc_profile=profile, progressive=space == 2)
    with Image.open(source) as im:
        expected = np.asarray(im)[4::8, 4::8]
    choose_files(page, source)
    assert name in page.locator('#dimensions').text_content()
    output = tifffile.imread(export(page, folder, 'tiff16', space))
    np.testing.assert_allclose(output[4::8, 4::8] / 257, expected, atol=.5)


def check_zoom(page):
    box = page.locator('#image').bounding_box()
    x, y = box['x'] + .63 * box['width'], box['y'] + .4 * box['height']
    for _ in range(2):
        page.touchscreen.tap(x, y)
    wait_until(page, "document.querySelector('#actualSize').getAttribute('aria-pressed') === 'true'")
    actual = page.locator('#image').bounding_box()
    assert abs(actual['width'] * page.evaluate('devicePixelRatio') - 2017) < 1
    assert abs(actual['x'] + .63 * actual['width'] - x) < 3
    assert abs(actual['y'] + .4 * actual['height'] - y) < 3
    page.wait_for_selector('#detailImage:not([hidden])')
    # The detail canvas only covers the visible region of the preview.
    wait_until(page, """() => {
      const detail = document.querySelector('#detailImage')
      const preview = document.querySelector('#image')
      const density = c => c.width / c.getBoundingClientRect().width
      return !detail.hidden && detail.clientWidth > 0 && density(detail) > density(preview)
    }""")
    # Never expose the low-resolution base while a new tonal edit renders.
    page.evaluate('''() => {
      window.detailLost = false
      const c = document.querySelector('#detailImage')
      new MutationObserver(list => {
        if (c.hidden || list.some(m => m.oldValue !== null)) window.detailLost = true
      }).observe(c, {attributeFilter:['hidden'], attributeOldValue:true})
    }''')
    pixels = PROBE.replace('#image', '#detailImage')
    before = page.evaluate(pixels)
    page.get_by_role('button', name='增加曝光度', exact=True).tap()
    wait_until(page, pixels, lambda v: v and v != before)
    page.tap('#undo')
    wait_until(page, pixels, lambda v: v == before)
    assert not page.evaluate('window.detailLost')
    page.tap('#fit')
    page.wait_for_selector('#detailImage[hidden]', state='attached')


def check_raw_calibration(page, folder):
    # FM(D50) = Bradford-adapted sRGB primaries times a known non-diagonal
    # transform. The image rotates clockwise. Read the exported linear pixels.
    path = folder / 'forward.dng'
    bayer = np.empty((1024, 1792), np.uint16)
    bayer[:, :] = 768
    bayer[::2, ::2] = 512
    bayer[1::2, 1::2] = 384
    bayer[:512, ::2] = np.tile([[384], [768]], (256, 1))
    bayer[1:512:2, 1::2] = 576
    write_bayer(path, bayer, [4746155, 3661522, 1234323, 2061120, 7711642, 227238,
                              -120583, 215300, 8154283])
    choose_files(page, path)
    assert page.locator('.dc-pane').get_attribute('data-page') == 'light'
    page.get_by_role('button', name='進階', exact=True).tap()
    assert 'DNG 單光源矩陣' in page.locator('.dc-pane').inner_text()
    assert '中性校正' in page.locator('.dc-pane').inner_text()
    assert not page.get_by_role('button', name='機內顯色').count()
    before = wait_image(page)
    data = tifffile.imread(export(page, folder, 'tiff32', 0))
    np.testing.assert_allclose(data[896, 768], [.1875]*3, atol=.0002)
    np.testing.assert_allclose(data[896, 256], [.263125, .18625, .11375], atol=.0002)
    page.tap('.dc-tab[data-page=color]')
    page.get_by_role('button', name='基本', exact=True).tap()
    page.get_by_role('button', name='白平衡選擇器').tap()
    box = page.locator('#image').bounding_box()
    page.touchscreen.tap(box['x'] + box['width'] * .25, box['y'] + box['height'] * .5)
    wait_image(page, old=before)
    assert abs(float(page.locator('input[data-key=temperature]').input_value()) + 50) < .2
    corrected = tifffile.imread(export(page, folder, 'tiff32', 0))
    assert np.ptp(corrected[896, 256]) < .0002
    page.tap('#undo')
    wait_image(page, want=before)


def check_raw_highlights(page, folder):
    # Dark room, broad bright window and a small lamp. Orientation 6 puts
    # the window on the right. Probe the preview after actual touch input.
    path = folder / 'window.dng'
    bayer = np.full((600, 400), 112, np.uint16)
    bayer[:90] = np.linspace(2000, 900, 90, dtype=np.uint16)[:, None]
    bayer[:6] = 4060
    bayer[::2, ::2] //= 2
    bayer[1::2, 1::2] = bayer[1::2, 1::2] * 3 // 4
    write_bayer(path, bayer)
    choose_files(page, path)
    page.tap('.dc-tab[data-page=profile]')
    before = wait_image(page)
    page.get_by_role('button', name='濃彩風景 50', exact=True).tap()
    film = wait_image(page, old=before)
    page.get_by_role('switch', name='Film Print · 底片沖印', exact=True).tap()
    paper = wait_image(page, old=film)
    page.tap('.dc-tab[data-page=light]')
    page.get_by_role('button', name='自動', exact=True).tap()
    adjusted = wait_image(page, old=paper)
    assert 0 < float(page.locator('input[data-key=exposure]').input_value()) < .65
    slider = page.locator('input[data-key=highlights]')
    slider.scroll_into_view_if_needed()
    box = slider.bounding_box()
    def measure():
        return page.locator('#image').evaluate('''c => {
            const ctx = c.getContext('2d')
            return [100, 555].map(x => ctx.getImageData(x, 200, 1, 1).data[1])
        }''')
    page.touchscreen.tap(box['x']+1, box['y']+box['height']/2)
    left = wait_image(page, old=adjusted)
    dark, low = measure()
    page.touchscreen.tap(box['x']+box['width']-1, box['y']+box['height']/2)
    wait_image(page, old=left)
    shadow, high = measure()
    assert dark == shadow and high-low > 35, (dark, shadow, low, high)
    page.tap('#undo')
    wait_image(page, want=left)
    page.tap('#undo')
    wait_image(page, want=adjusted)


def check_raw_detail(page, folder):
    # A rotating Bayer chart with fine bars and a small, bright window.
    path = folder / 'detail.dng'
    y, x = np.ogrid[:1536, :2304]
    bayer = (150 + 10 * (y // 32) + 170 * ((x // 4) % 2)).astype(np.uint16)
    bayer[:100, :640] = 3800
    bayer[::2, ::2] //= 2
    bayer[1::2, 1::2] = bayer[1::2, 1::2] * 3 // 4
    write_bayer(path, bayer)
    choose_files(page, path)
    assert page.locator('#sourceType').text_content() == 'RAW'
    start = wait_image(page)
    advanced = page.get_by_role('button', name='進階', exact=True)
    assert advanced.get_attribute('aria-expanded') == 'false'
    assert page.locator('.dc-pane .dc-btn').all_text_contents() == ['自動']
    assert not page.locator('.dc-pane [role=switch]').count()
    assert page.locator('.dc-pane input[type=range]').count() == 6
    advanced.tap()
    recover = page.get_by_role('switch', name='RAW 亮部復原')
    assert recover.get_attribute('aria-checked') == 'true'
    recover.tap()
    assert recover.get_attribute('aria-checked') == 'false'
    advanced.tap()
    hint = page.get_by_text('亮部復原已關閉', exact=False)
    assert hint.is_visible()
    page.get_by_role('button', name='自動', exact=True).tap()
    wait_image(page, old=start)
    advanced.tap()
    assert recover.get_attribute('aria-checked') == 'true'
    assert hint.is_hidden()
    page.tap('#undo')
    assert recover.get_attribute('aria-checked') == 'false'
    assert hint.is_visible()
    page.tap('#undo')
    assert recover.get_attribute('aria-checked') == 'true'
    wait_image(page, want=start)
    standard = page.get_by_role('button', name='標準顯色', exact=True)
    assert standard.get_attribute('aria-pressed') == 'true'
    page.get_by_role('button', name='中性校正', exact=True).tap()
    wait_image(page, old=start)
    page.tap('#undo')
    wait_image(page, want=start)
    assert standard.get_attribute('aria-pressed') == 'true'
    # Natural remains an optional style with its own adjustable amount.
    page.select_option('.dc-heading select', 'styles')
    amount = page.locator('input[data-key=amount]')
    amount.scroll_into_view_if_needed()
    box = amount.bounding_box()
    page.touchscreen.tap(box['x']+1, box['y']+box['height']/2)
    assert amount.input_value() == '0'
    natural = page.get_by_role('button', name='自然增強', exact=True)
    page.get_by_role('button', name='套用總量 0，點一下重設').tap()
    assert amount.input_value() == '100'
    natural.tap()
    enhanced = wait_image(page, old=start)
    natural.tap()
    wait_until(page, "document.querySelector('#status').textContent.includes('沒有額外調整')")
    assert wait_image(page) == enhanced
    page.tap('#undo')
    wait_image(page, want=start)
    page.tap('.dc-tab[data-page=light]')
    assert advanced.get_attribute('aria-expanded') == 'false'
    advanced.tap()
    base = page.get_by_role('switch', name='RAW 自然顯色')
    assert base.get_attribute('aria-checked') == 'true'
    base.tap()
    wait_image(page, old=start)
    page.tap('#undo')
    wait_image(page, want=start)
    page.tap('.dc-tab[data-page=profile]')
    page.get_by_role('button', name='清透人像 400H', exact=True).tap()
    film = wait_image(page, old=start)
    page.tap('.dc-tab[data-page=light]')
    page.get_by_role('button', name='自動', exact=True).tap()
    adjusted = wait_image(page, old=film)
    page.tap('#undo')
    wait_image(page, want=film)
    page.tap('#redo')
    wait_image(page, want=adjusted)
    page.tap('#undo')
    wait_image(page, want=film)
    page.tap('#undo')
    wait_image(page, want=start)
    page.get_by_role('button', name='自動', exact=True).tap()
    corrected = wait_image(page, old=start)
    page.tap('.dc-tab[data-page=profile]')
    page.get_by_role('button', name='清透人像 400H', exact=True).tap()
    wait_image(page, want=adjusted)
    page.get_by_role('button', name='中性', exact=True).tap()
    wait_image(page, want=corrected)
    page.tap('#undo')
    wait_image(page, want=adjusted)
    page.tap('#actualSize')
    settled = '#viewport:not([aria-busy=true]) #detailImage:not([hidden])'
    page.wait_for_selector(settled)
    page.tap('.dc-tab[data-page=light]')
    advanced.tap()
    recover.tap()
    page.wait_for_selector(settled)
    page.tap('#undo')
    page.wait_for_selector(settled)
    page.mouse.move(385, 345)
    page.mouse.down()
    page.mouse.move(275, 290, steps=5)
    assert page.is_visible('#detailImage'), 'pan fell back to a blurry preview'
    page.mouse.up()
    page.wait_for_selector(settled)
    # Check the settled 1:1 canvas against native-resolution sRGB output.
    region = page.locator('#detailImage').evaluate('''c => {
      const x = Math.floor(c.width / 2), y = Math.floor(c.height / 2)
      const data = c.getContext('2d').getImageData(x, y, 64, 64).data
      const f = c.parentElement.getBoundingClientRect(), d = c.getBoundingClientRect()
      return [Math.round((d.x-f.x) * 1536 / f.width) + x,
              Math.round((d.y-f.y) * 2304 / f.height) + y, Array.from(data)]
    }''')
    x, y, pixels = region
    preview = np.array(pixels).reshape(64, 64, 4)[:, :, :3]
    assert np.ptp(preview[:, :, 1]) > 16
    result = tifffile.imread(export(page, folder, 'tiff16', 0))
    assert result.shape == (2304, 1536, 3)
    np.testing.assert_allclose(result[y:y+64, x:x+64] / 257, preview, atol=1)
    page.tap('#fit')


def check_target(page, folder):
    path = folder / 'cyan-gray.png'
    chart = Image.new('RGB', (960, 640), (20, 140, 215))
    chart.paste((110, 110, 110), (480, 0, 960, 640))
    chart.save(path)
    choose_files(page, path)
    page.tap('.dc-tab[data-page=color]')
    page.get_by_role('button', name='混合', exact=True).tap()
    page.get_by_role('button', name='飽和度', exact=True).tap()
    start = wait_image(page)
    box = page.locator('#image').bounding_box()
    for fraction in (.65, .25):
        x = box['x'] + fraction * box['width']
        y = box['y'] + box['height'] / 2
        page.mouse.move(x, y)
        page.mouse.down()
        page.mouse.move(x + 60, y, steps=4)
        page.mouse.up()
        if fraction > .5:
            wait_until(page, "document.querySelector('#status').textContent.includes('接近灰色')")
            assert page.is_disabled('#undo')
    wait_image(page, old=start)
    for name, band in [('青色', 4), ('藍色', 5)]:
        page.get_by_role('button', name=name, exact=True).tap()
        value = page.locator(f'input[data-key="hsl.{band}.saturation"]').input_value()
        assert 0 < float(value) <= 41, (band, value)
    page.tap('#undo')
    wait_image(page, want=start)
    assert page.is_disabled('#undo')



def exercise(ctx, url, folder):
    png, dng = fixtures(folder)
    page = ctx.new_page()
    launch(page, url)
    page.wait_for_selector('#import:enabled')
    page.tap('#install')
    wait_until(page, "document.querySelector('#offlineStatus')?.textContent === '離線就緒'")
    assert '加入主畫面' in page.locator('#sheet').inner_text()
    page.tap('#sheet .dismiss')
    page.set_input_files('#files', png)
    wait_until(page, "document.getElementById('filename').textContent.includes('梯度') && document.getElementById('image').width===1440")
    start = wait_image(page)
    check_update(ctx, url, start)
    assert wait_image(page) == start
    check_zoom(page)
    fit(page, 390, 844)
    fit(page, 740, 415)
    fit(page, 820, 1180)
    fit(page, 1180, 820)
    before = page.locator('#image').bounding_box()
    slider = page.locator('#controls input[data-key=contrast]')
    box = slider.bounding_box()
    page.touchscreen.tap(box['x'] + box['width'] * .65, box['y'] + box['height'] / 2)
    manual = wait_image(page, old=start)
    # Basic edits remain independently adjustable after entering Film.
    for key in ('color', 'effects', 'profile'):
        tab = page.locator(f'.dc-tab[data-page={key}]')
        tab.tap()
        assert tab.get_attribute('aria-pressed') == 'true'
        assert tab.bounding_box()['height'] >= 44
        assert page.locator('.dc-pane').get_attribute('data-page') == key
        if key != 'profile':
            field = 'temperature' if key == 'color' else 'clarity'
            page.locator(f'input[data-key={field}]').evaluate('''el=>{
              el.value=15
              el.dispatchEvent(new Event('change'))
            }''')
            manual = wait_image(page, old=manual)
    assert page.locator('.dc-stock').first.bounding_box()['y'] < page.viewport_size['height']
    assert page.locator('.dc-stock').count() == 20
    page.get_by_role('button', name='暖調人像 400', exact=True).tap()
    toned = wait_image(page, old=manual)
    page.get_by_role('switch', name='Film Print · 底片沖印').tap()
    printed = wait_image(page, old=toned)
    page.tap('#undo')
    wait_image(page, want=toned)
    page.tap('#redo')
    wait_image(page, want=printed)
    assert before == page.locator('#image').bounding_box(), 'image shifted while editing'

    # Original and base-only previews must have different, stable meanings.
    page.tap('#compare')
    wait_image(page, want=start)
    page.tap('#compare')
    wait_image(page, want=printed)
    page.get_by_role('button', name='比較基礎調色').tap()
    wait_image(page, want=manual)
    page.get_by_role('button', name='恢復底片效果').tap()
    wait_image(page, want=printed)
    page.get_by_role('button', name='移除底片與沖印').tap()
    wait_image(page, want=manual)
    page.tap('#undo')
    wait_image(page, want=printed)
    page.get_by_role('button', name='比較基礎調色').tap()
    wait_image(page, want=manual)
    page.select_option('.dc-heading select', 'mask')
    wait_image(page, want=printed)
    page.tap('#compare')
    wait_image(page, want=start)
    page.tap('#compare')
    wait_image(page, want=printed)
    page.get_by_role('button', name='筆刷', exact=True).tap()
    x = before['x'] + before['width'] / 2
    y = before['y'] + before['height'] / 2
    page.mouse.move(x - 28, y)
    page.mouse.down()
    page.mouse.move(x + 28, y, steps=8)
    page.mouse.up()
    # More strokes can arrive while a Film Print render is still in flight.
    for n in range(1, 10):
        u = before['x'] + n * before['width'] / 10
        v = before['y'] + before['height'] * .75
        page.mouse.move(u, v - 12)
        page.mouse.down()
        page.mouse.move(u, v + 12, steps=3)
        page.mouse.up()
    wait_until(page, '''document.querySelectorAll('select[aria-label="遮色片元件"] option').length === 10''')
    slider = page.locator('#controls input[data-key=exposure]')
    slider.scroll_into_view_if_needed()
    box = slider.bounding_box()
    page.touchscreen.tap(box['x'] + box['width'] * .72, box['y'] + box['height'] / 2)
    result = wait_image(page, old=printed)
    a, b = (np.fromstring(v, dtype=int, sep=',').reshape(13, 19, 4) for v in (printed, result))
    assert np.all(a[0] == b[0]) and b[6, 9, 1] > a[6, 9, 1], 'brush must change only the painted region'
    page.close()

    ctx.set_offline(True)
    page = ctx.new_page()
    launch(page, url)
    wait_image(page, want=result)
    jpg = export(page, folder, 'jpeg', 2)
    rgb = check_jpeg(jpg, (2017, 1231), 'Adobe')
    with Image.open(jpg) as im:
        adobe_profile = im.info['icc_profile']
    assert rgb[615, 1008, 1] > rgb[615, 700, 1] + 5, 'brush disappeared from full-res export'
    # Filling the JPEG destination repeatedly must not drop bytes at 64 KiB boundaries.
    # A truncated entropy segment can still decode with plausible size and ICC.
    assert jpg.stat().st_size > 2 * 65536
    tiff = tifffile.imread(export(page, folder, 'tiff16', 2))
    delta = np.abs(rgb[::4, ::4] - tiff[::4, ::4] / 257)
    assert delta.mean() < 2 and np.quantile(delta, .99) < 8, (delta.mean(), delta.max())
    page.set_input_files('#files', dng)
    wait_until(page, "document.querySelector('#image').width===128 && document.querySelector('#image').height===192")
    wait_image(page, old=result)
    jpg = export(page, folder, 'jpeg', 0)
    raw = check_jpeg(jpg, (128, 192), 'sRGB')
    assert raw[96, 32].mean() > raw[96, 96].mean() + 30, 'wrong DNG orientation or tonal separation'
    for fmt, dtype in [('tiff16', np.uint16), ('tiff32', np.float32)]:
        path = export(page, folder, fmt, 1)
        with tifffile.TiffFile(path) as tiff:
            data = tiff.asarray()
            assert data.shape == (192, 128, 3) and data.dtype == dtype, (data.shape, data.dtype)
            assert data[96, 32].mean() > data[96, 96].mean() and np.isfinite(data).all()
            icc = ImageCms.getProfileName(ImageCms.getOpenProfile(io.BytesIO(tiff.pages[0].tags[34675].value)))
            assert 'Display P3' in icc and ('Linear' in icc) == (dtype == np.float32), icc
            if dtype == np.float32:
                # Match known, normalized Bayer values in linear green, away from the seam.
                np.testing.assert_allclose(data[96, [32, 96], 1], np.array([2050, 500]) / 4096, atol=.002)
    original = dng.read_bytes()
    assert export(page, folder, 'original', None).read_bytes() == original

    # Simulate a missing original only inside the disposable browser profile.
    page.evaluate('''async () => {
        const db = await import('./library.js')
        await db.save('originals', await db.read('settings', 'recent'), null)
    }''')
    page.reload()
    wait_until(page, "document.querySelector('#filename').textContent.includes('示範照')")
    assert '已保留圖庫記錄' in page.locator('#status').text_content()
    page.tap('#library')
    assert page.locator('.tile', has_text=dng.name).count() == 1
    page.locator('.tile', has_text=png.name).tap()
    wait_image(page, want=result)
    check_raw_import(page, folder, dng)
    check_target(page, folder)
    check_raw_calibration(page, folder)
    check_raw_highlights(page, folder)
    check_raw_detail(page, folder)
    p3_profile = check_large_jpeg(page, folder)
    check_wide_jpeg(page, folder, 1, p3_profile)
    check_wide_jpeg(page, folder, 2, adobe_profile)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('url', nargs='?', default='http://127.0.0.1:8765/web/')
    parser.add_argument('--browsers', nargs='+', choices=('chromium', 'webkit'), default=['chromium', 'webkit'])
    parser.add_argument('--chrome', action='store_true', help='Use system Chrome in place of bundled Chromium')
    args = parser.parse_args()
    url = args.url.rstrip('/') + '/'
    with sync_playwright() as pw:
        for name in args.browsers:
            options = {'args': ['--disable-gpu']} if name == 'chromium' else {}
            if args.chrome and name == 'chromium':
                options['channel'] = 'chrome'
            with tempfile.TemporaryDirectory() as folder:
                # Origin-private file storage in WebKit needs a regular profile.
                ctx = getattr(pw, name).launch_persistent_context(
                    str(Path(folder) / 'profile'), is_mobile=True, has_touch=True,
                    viewport={'width': 1180, 'height': 820}, accept_downloads=True, **options)
                errors = []
                ctx.on('weberror', lambda e: errors.append(str(e.error)))
                ctx.on('request', lambda r: errors.append(r.url) if urlsplit(r.url).scheme in ('http', 'https') and
                       (not r.url.startswith(url) or r.method != 'GET') else None)
                try:
                    exercise(ctx, url, Path(folder))
                    assert not errors, errors
                    print(name, ctx.browser.version, 'PASS')
                except Exception:
                    print(name, ctx.browser.version, 'errors:', errors)
                    for page in ctx.pages:
                        print('status:', page.locator('#status').all_text_contents())
                    raise
                finally:
                    ctx.close()


if __name__ == '__main__':
    main()
