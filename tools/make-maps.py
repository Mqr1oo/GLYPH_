#!/usr/bin/env python3
"""Makes GLYPH's offline maps: PMTiles archives of OpenStreetMap vector tiles
(the Protomaps basemap, ODbL, "(c) OpenStreetMap contributors").

    python tools/make-maps.py world
        The whole world to zoom 6 (countries, cities, main roads, water,
        forests), about 45 MB, into mobile/maps/world.pmtiles. It ships inside
        the Android app (plugins/withGlyphWeb.js), so the map works with no
        internet anywhere.

    python tools/make-maps.py country RO [RO MD HU ...] [--maxzoom 14]
        Countries in detail, cut along their borders (Natural Earth), into
        maps-out/<id>.pmtiles, for the app's "download a country" list.
        Buildings are left out: a quarter of the size at street level, and
        no use on a hiking map.

    python tools/make-maps.py publish https://maps.example.com
        Splits every map in maps-out/ into parts of at most 256 MB (what
        Cloudflare R2 takes in one upload) under maps-out/upload/, and writes
        the catalog maps/index.json that the site publishes. Upload the parts
        so that https://maps.example.com/<key> serves maps-out/upload/<key>.

The tiles are cut from the newest Protomaps daily build of the planet with
the pmtiles tool (github.com/protomaps/go-pmtiles), which reads only the part
of the planet it needs. The tool is downloaded into tools/.cache on first use.
"""

import argparse
import datetime as dt
import gzip
import hashlib
import io
import json
import os
import platform
import subprocess
import sys
import tempfile
import urllib.request
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CACHE = os.path.join(ROOT, 'tools', '.cache')
OUT = os.path.join(ROOT, 'maps-out')
CATALOG = os.path.join(ROOT, 'maps', 'index.json')
PMTILES_VERSION = '1.31.2'
BUILDS = 'https://build.protomaps.com/'
BORDERS = ('https://raw.githubusercontent.com/nvkelso/natural-earth-vector/master/geojson/'
           'ne_10m_admin_0_countries.geojson')
WORLD_MAXZOOM = 6
PART = 256 * 1024 * 1024
UA = {'User-Agent': 'glyph-make-maps'}   # Python's default one is turned away (403)


def download(url, path):
    if not os.path.exists(path):
        os.makedirs(os.path.dirname(path), exist_ok=True)
        print('Downloading', url)
        data = urllib.request.urlopen(urllib.request.Request(url, headers=UA), timeout=600).read()
        with open(path, 'wb') as f:
            f.write(data)
    return path


def pmtiles_tool():
    exe = os.path.join(CACHE, 'pmtiles.exe' if os.name == 'nt' else 'pmtiles')
    if os.path.exists(exe):
        return exe
    system = {'Windows': 'Windows', 'Linux': 'Linux', 'Darwin': 'Darwin'}[platform.system()]
    arch = 'arm64' if platform.machine().lower() in ('arm64', 'aarch64') else 'x86_64'
    ext = 'zip' if system != 'Linux' else 'tar.gz'
    url = ('https://github.com/protomaps/go-pmtiles/releases/download/v%s/go-pmtiles_%s_%s_%s.%s'
           % (PMTILES_VERSION, PMTILES_VERSION, system, arch, ext))
    archive = download(url, os.path.join(CACHE, os.path.basename(url)))
    if ext == 'zip':
        with zipfile.ZipFile(archive) as z, z.open(os.path.basename(exe)) as src, open(exe, 'wb') as dst:
            dst.write(src.read())
    else:
        import tarfile
        with tarfile.open(archive) as t, t.extractfile('pmtiles') as src, open(exe, 'wb') as dst:
            dst.write(src.read())
        os.chmod(exe, 0o755)
    return exe


_build = None


def latest_build():
    """The newest daily planet build (they appear a day or so late)."""
    global _build
    if _build:
        return _build
    day = dt.date.today()
    for _ in range(14):
        url = BUILDS + day.strftime('%Y%m%d') + '.pmtiles'
        try:
            if urllib.request.urlopen(urllib.request.Request(url, method='HEAD', headers=UA), timeout=30).status == 200:
                _build = url
                return url
        except Exception:
            pass
        day -= dt.timedelta(days=1)
    sys.exit('No Protomaps build found in the last two weeks at ' + BUILDS)


def extract(out, maxzoom, region=None):
    cmd = [pmtiles_tool(), 'extract', latest_build(), out, '--maxzoom=%d' % maxzoom]
    if region:
        cmd.append('--region=' + region)
    print(' '.join(cmd))
    subprocess.run(cmd, check=True)


def sha256(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for block in iter(lambda: f.read(1 << 20), b''):
            h.update(block)
    return h.hexdigest()


def describe(path, extra=None):
    info = {'source': latest_build(), 'bytes': os.path.getsize(path), 'sha256': sha256(path)}
    info.update(extra or {})
    with open(path[:-len('.pmtiles')] + '.json', 'w', encoding='utf-8', newline='\n') as f:
        json.dump(info, f, indent=2, ensure_ascii=False)
        f.write('\n')
    print('%s: %.1f MB' % (os.path.relpath(path, ROOT), info['bytes'] / 1048576))
    return info


# --- vector tiles: dropping a layer without decoding the features ---

def varint(b, i):
    r = s = 0
    while True:
        c = b[i]
        i += 1
        r |= (c & 0x7F) << s
        s += 7
        if c < 0x80:
            return r, i


def without_layers(tile, drop):
    """The tile with the named layers taken out (an MVT is a list of layers)."""
    out = bytearray()
    i = 0
    while i < len(tile):
        start = i
        key, i = varint(tile, i)
        n, i = varint(tile, i)
        body = tile[i:i + n]
        i += n
        if key >> 3 == 3:
            j = 0
            name = None
            while j < len(body):
                k, j = varint(body, j)
                if k & 7 == 2:
                    m, j = varint(body, j)
                    if k >> 3 == 1:
                        name = body[j:j + m].decode()
                        break
                    j += m
                elif k & 7 == 0:
                    _, j = varint(body, j)
                else:
                    break
            if name in drop:
                continue
        out += tile[start:i]
    return bytes(out)


def drop_layers(src, dst, drop):
    from pmtiles.reader import Reader, MmapSource, all_tiles
    from pmtiles.writer import Writer
    with open(src, 'rb') as f, open(dst, 'wb') as o:
        r = Reader(MmapSource(f))
        header, metadata = r.header(), r.metadata()
        w = Writer(o)
        from pmtiles.tile import zxy_to_tileid
        for (z, x, y), data in all_tiles(r.get_bytes):
            raw = gzip.decompress(data) if data[:2] == b'\x1f\x8b' else data
            w.write_tile(zxy_to_tileid(z, x, y), gzip.compress(without_layers(raw, drop), 6, mtime=0))
        w.finalize(header, metadata)


# --- countries ---

def borders():
    path = download(BORDERS, os.path.join(CACHE, 'ne_10m_admin_0_countries.geojson'))
    with open(path, encoding='utf-8') as f:
        return json.load(f)['features']


def country_feature(features, code):
    for ft in features:
        p = ft['properties']
        # France and Norway have -99 as ISO_A2 in Natural Earth; _EH is set.
        if code in (p.get('ISO_A2'), p.get('ISO_A2_EH')):
            return ft
    sys.exit('No country with the code %s in Natural Earth' % code)


def bbox_of(geom):
    xs, ys = [], []
    def walk(c):
        if isinstance(c[0], (int, float)):
            xs.append(c[0])
            ys.append(c[1])
        else:
            for k in c:
                walk(k)
    walk(geom['coordinates'])
    return [round(min(xs), 4), round(min(ys), 4), round(max(xs), 4), round(max(ys), 4)]


def make_country(code, maxzoom, features):
    ft = country_feature(features, code)
    cid = code.lower()
    name = ft['properties'].get('NAME_EN') or ft['properties']['NAME']
    os.makedirs(OUT, exist_ok=True)
    out = os.path.join(OUT, cid + '.pmtiles')
    with tempfile.TemporaryDirectory() as tmp:
        region = os.path.join(tmp, cid + '.geojson')
        with open(region, 'w', encoding='utf-8') as f:
            json.dump({'type': 'FeatureCollection', 'features': [{'type': 'Feature', 'properties': {},
                                                                  'geometry': ft['geometry']}]}, f)
        full = os.path.join(tmp, cid + '.full.pmtiles')
        extract(full, maxzoom, region)
        print('Leaving out buildings...')
        drop_layers(full, out, {'buildings'})
    describe(out, {'id': cid, 'name': name, 'maxzoom': maxzoom, 'bbox': bbox_of(ft['geometry'])})


# --- publishing ---

def publish(base):
    base = base.rstrip('/')
    up = os.path.join(OUT, 'upload')
    maps = []
    for fn in sorted(os.listdir(OUT)):
        if not fn.endswith('.pmtiles'):
            continue
        meta_path = os.path.join(OUT, fn[:-len('.pmtiles')] + '.json')
        with open(meta_path, encoding='utf-8') as f:
            meta = json.load(f)
        build = os.path.basename(meta['source']).split('.')[0]
        key_dir = '%s/%s' % (meta['id'], build)
        os.makedirs(os.path.join(up, key_dir), exist_ok=True)
        parts = []
        with open(os.path.join(OUT, fn), 'rb') as f:
            n = 0
            while True:
                chunk = f.read(PART)
                if not chunk:
                    break
                key = '%s/%s.pmtiles.%03d' % (key_dir, meta['id'], n)
                with open(os.path.join(up, key), 'wb') as o:
                    o.write(chunk)
                parts.append({'url': base + '/' + key, 'bytes': len(chunk)})
                n += 1
        maps.append({'id': meta['id'], 'name': meta['name'], 'bytes': meta['bytes'], 'sha256': meta['sha256'],
                     'maxzoom': meta['maxzoom'], 'bbox': meta['bbox'], 'built': build, 'parts': parts})
        print('%-4s %-28s %7.1f MB, %d part(s)' % (meta['id'], meta['name'], meta['bytes'] / 1048576, len(parts)))
    os.makedirs(os.path.dirname(CATALOG), exist_ok=True)
    with open(CATALOG, 'w', encoding='utf-8', newline='\n') as f:
        json.dump({'version': 1, 'maps': sorted(maps, key=lambda m: m['name'])}, f, indent=1, ensure_ascii=False)
        f.write('\n')
    print('Wrote %s; upload %s' % (os.path.relpath(CATALOG, ROOT), os.path.relpath(up, ROOT)))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest='what', required=True)
    sub.add_parser('world')
    c = sub.add_parser('country')
    c.add_argument('codes', nargs='+', help='ISO 3166 two-letter codes, e.g. RO MD')
    c.add_argument('--maxzoom', type=int, default=14)
    p = sub.add_parser('publish')
    p.add_argument('base', help='the public address the parts will be served from')
    a = ap.parse_args()

    if a.what == 'world':
        out = os.path.join(ROOT, 'mobile', 'maps', 'world.pmtiles')
        os.makedirs(os.path.dirname(out), exist_ok=True)
        extract(out, WORLD_MAXZOOM)
        describe(out, {'maxzoom': WORLD_MAXZOOM})
    elif a.what == 'country':
        features = borders()
        for code in a.codes:
            make_country(code.upper(), a.maxzoom, features)
    else:
        publish(a.base)


if __name__ == '__main__':
    main()
