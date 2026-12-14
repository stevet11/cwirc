#!/usr/bin/env python3
"""Download W1AW code practice files from the ARRL web site.

By default, fetches the newest text file for every speed into
~/Documents/ARRL-CW, skipping files already there. Run it now and then
(W1AW publishes new files about every two weeks) to keep the practice
bot's texts fresh.

Examples
  w1aw_fetch.py                         newest .txt for every speed
  w1aw_fetch.py --speeds 5,10,15        only these speeds
  w1aw_fetch.py --mp3                   audio too (several MB each)
  w1aw_fetch.py --latest 5              the 5 newest of each speed
  w1aw_fetch.py --since 250101          everything since 1 Jan 2025
  w1aw_fetch.py --list                  show what's available, download nothing

The files are ARRL's: the site reserves all rights. Downloading them for
your own practice is one thing; check with the ARRL before re-sending them
to the public (e.g. with the practice bot on a public IRC network).
"""
import argparse
import os
import re
import sys
import time
import urllib.error
import urllib.parse
import urllib.request

SITE = 'https://www.arrl.org'
MAIN_PAGE = SITE + '/code-practice-files'
SPEEDS = ['5', '7.5', '10', '13', '15', '18', '20', '25', '30', '35', '40']
USER_AGENT = 'cwirc-w1aw-fetch/1.0 (code practice downloader)'

# W1AW file names : YYMMDD_05.txt, YYMMDD_07_5.txt, YYMMDD_05WPM.mp3,
# YYMMDD_075WPM.mp3, YYMMDD_15WPM.mp3 ...
LINK_RE = re.compile(r'href="([^"]*?/((\d{6})_(\d{2,3}(?:_5)?)(WPM)?\.(txt|mp3)))"',
                     re.IGNORECASE)


def speed_of(code):
    """'05' -> '5', '07_5' / '075' -> '7.5', '13' -> '13'"""
    if code in ('07_5', '075'):
        return '7.5'
    return str(int(code))


def archive_page(speed):
    return '%s/%s-wpm-code-archive' % (SITE, speed.replace('.', '-'))


def fetch(url, timeout=60):
    req = urllib.request.Request(url, headers={'User-Agent': USER_AGENT})
    with urllib.request.urlopen(req, timeout=timeout) as r:
        return r.read()


def links(page_url):
    """All W1AW practice files linked from a page :
    list of (date, speed, kind, url, filename)."""
    html = fetch(page_url).decode('utf-8', 'replace')
    out = []
    for href, name, date, code, _, ext in LINK_RE.findall(html):
        url = urllib.parse.urljoin(SITE + '/', href)
        u = urllib.parse.urlsplit(url)
        if u.hostname not in ('www.arrl.org', 'arrl.org'):
            continue                   # only ever download from the ARRL
        url = urllib.parse.urlunsplit(('https',) + tuple(u[1:]))
        out.append((date, speed_of(code), ext.lower(), url, name))
    return out


def main():
    p = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('--dest', default='~/Documents/ARRL-CW',
                   help='where to save files (default ~/Documents/ARRL-CW)')
    p.add_argument('--speeds', default=','.join(SPEEDS),
                   help='comma-separated speeds (default: all, %s)'
                   % ','.join(SPEEDS))
    p.add_argument('--mp3', action='store_true', help='download the audio too')
    p.add_argument('--mp3-only', action='store_true', help='only the audio')
    g = p.add_mutually_exclusive_group()
    g.add_argument('--latest', type=int, default=1, metavar='N',
                   help='newest N files per speed (default 1)')
    g.add_argument('--since', metavar='YYMMDD',
                   help='every file from this date on')
    g.add_argument('--all', action='store_true',
                   help='the whole archive (back to 2013 : ~300 per speed)')
    p.add_argument('--list', action='store_true',
                   help='list what would be downloaded, download nothing')
    p.add_argument('--delay', type=float, default=1.0,
                   help='seconds between downloads (default 1)')
    a = p.parse_args()

    speeds = [s.strip() for s in a.speeds.split(',') if s.strip()]
    bad = [s for s in speeds if s not in SPEEDS]
    if bad:
        p.error('unknown speed(s) %s; choose from %s'
                % (','.join(bad), ','.join(SPEEDS)))
    if a.since and not re.fullmatch(r'\d{6}', a.since):
        p.error('--since takes a date as YYMMDD, e.g. 250101')
    kinds = {'mp3'} if a.mp3_only else ({'txt', 'mp3'} if a.mp3 else {'txt'})
    dest = os.path.expanduser(a.dest)

    # The main page has the current files; the archive pages have the rest.
    # Only read the archive pages when more than the newest file is wanted.
    found = {}
    pages = [MAIN_PAGE]
    if a.all or a.since or a.latest > 1:
        pages += [archive_page(s) for s in speeds]
    for i, page in enumerate(pages):
        if i:
            time.sleep(a.delay)
        try:
            for date, speed, kind, url, name in links(page):
                if speed in speeds and kind in kinds:
                    found[name] = (date, speed, kind, url)
        except (urllib.error.URLError, OSError) as e:
            print('warning: cannot read %s : %s' % (page, e), file=sys.stderr)
    if not found:
        sys.exit('no files found (has the ARRL site changed?)')

    # Choose which files to get, per speed and kind
    wanted = []
    for speed in speeds:
        for kind in sorted(kinds):
            files = sorted(((d, n, u) for n, (d, s, k, u) in found.items()
                            if s == speed and k == kind), reverse=True)
            if a.since:
                files = [f for f in files if f[0] >= a.since]
            elif not a.all:
                files = files[:a.latest]
            wanted += [(speed, n, u) for d, n, u in files]

    if a.list:
        for speed, name, url in wanted:
            here = os.path.exists(os.path.join(dest, name))
            print('%-5s %-22s %s%s' % (speed, name, url,
                                       '  (have it)' if here else ''))
        return

    os.makedirs(dest, exist_ok=True)
    got = have = failed = 0
    for speed, name, url in wanted:
        path = os.path.join(dest, name)
        if os.path.exists(path) and os.path.getsize(path) > 0:
            have += 1
            continue
        if got or failed:
            time.sleep(a.delay)
        try:
            data = fetch(url, timeout=300)
        except (urllib.error.URLError, OSError) as e:
            print('failed  %s : %s' % (name, e), file=sys.stderr)
            failed += 1
            continue
        if not data or data.lstrip()[:15].lower().startswith((b'<!doctype',
                                                               b'<html')):
            print('failed  %s : got a web page, not the file' % name,
                  file=sys.stderr)
            failed += 1
            continue
        tmp = path + '.part'
        with open(tmp, 'wb') as f:
            f.write(data)
        os.replace(tmp, path)
        got += 1
        print('got     %-22s %7d bytes  (%s WPM)' % (name, len(data), speed))
    print('%d downloaded, %d already here, %d failed -> %s'
          % (got, have, failed, dest))
    sys.exit(1 if failed else 0)


if __name__ == '__main__':
    main()
