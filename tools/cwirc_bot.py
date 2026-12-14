#!/usr/bin/env python3
"""CWirc practice bot.

Sits in an IRC channel and listens to CWirc traffic. Each configured CW
channel has its own speed and message. When somebody transmits on one of
those CW channels, the bot waits until they've been quiet for a few
seconds, then sends its message there as morse, the way a CWirc user
would. Everybody tuned to that CW channel hears it.

Usage
  cwirc_bot.py cwirc_bot.ini           run the bot
  cwirc_bot.py --print cwirc_bot.ini   show what each channel would send

See cwirc_bot.ini.example for the settings. Needs cwirc_frame.py next to it.
"""
import argparse
import asyncio
import configparser
import glob
import os
import random
import re
import signal
import ssl
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cwirc_frame as cf  # noqa: E402

KOCH_ORDER = 'KMURESNAPTLWI.JZ=FOY,VG5/Q92H38B?47C1D60X'


def log(*args):
    print(time.strftime('%H:%M:%S'), *args, flush=True)


# ---------------------------------------------------------------------------
# Messages
# ---------------------------------------------------------------------------
class CwChannel:
    """One CW channel the bot serves."""

    def __init__(self, number, sec, defaults):
        self.number = number

        def get(key, fallback=None):
            return sec.get(key, defaults.get(key, fallback))

        self.wpm = float(get('wpm', '20'))
        f = get('farnsworth', '')
        self.farnsworth = float(f) if f else None
        if self.farnsworth and self.farnsworth >= self.wpm:
            log('channel %d: farnsworth must be lower than wpm; ignored'
                % number)
            self.farnsworth = None
        self.mode = get('mode', 'text')
        self.message = get('message', '')
        self.file = os.path.expanduser(get('file', ''))
        self.pick = get('pick', 'random')        # random | newest
        self.block_words = int(get('block_words', '50'))
        self.groups = int(get('groups', '25'))
        self.group_length = int(get('group_length', '5'))
        self.koch = int(get('koch', '0'))
        self.charset = get('charset', 'ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789')
        self.preamble = get('preamble', '')
        self.postamble = get('postamble', '')
        self.vars = {'wpm': '%g' % self.wpm, 'channel': str(number),
                     'callsign': defaults.get('callsign', ''),
                     'farnsworth': '%g' % (self.farnsworth or self.wpm)}

    def describe(self):
        speed = '%g wpm' % self.wpm
        if self.farnsworth:
            speed += ' (%g overall)' % self.farnsworth
        return 'ch %d: %s, %s' % (self.number, speed, self.mode)

    def _fill(self, s):
        return re.sub(r'\{(\w+)\}', lambda m: self.vars.get(m.group(1),
                                                            m.group(0)), s)

    def body(self):
        if self.mode == 'groups':
            chars = (KOCH_ORDER[:max(2, self.koch)] if self.koch
                     else ''.join(c for c in self.charset.upper()
                                  if c in cf.MORSE))
            return ' '.join(''.join(random.choice(chars)
                                    for _ in range(self.group_length))
                            for _ in range(self.groups))
        if self.mode == 'file':
            return self._text_block()
        return self._fill(self.message)

    def _pick_file(self):
        """file = a file, a folder, or a pattern like ~/W1AW/*_05.txt"""
        path = self.file
        if os.path.isdir(path):
            files = [os.path.join(path, f) for f in os.listdir(path)
                     if not f.startswith('.')]
        else:
            files = glob.glob(path)
        files = [f for f in files if os.path.isfile(f)]
        if not files:
            raise ValueError('no text files match %s' % path)
        if self.pick == 'newest':
            # W1AW names start with the date (YYMMDD), so sort by name
            # first, then modification time
            return max(files, key=lambda f: (os.path.basename(f),
                                             os.path.getmtime(f)))
        return random.choice(files)

    def _text_block(self):
        path = self._pick_file()
        raw = cf.read_text_file(path)
        paras = [p for p in re.split(r'\n\s*\n', raw) if p.strip()]
        if not paras:
            raise ValueError('%s is empty' % path)
        if self.block_words <= 0:
            words = raw.split()
        else:
            # A random paragraph, continuing into the next ones if needed
            start = random.randrange(len(paras))
            words = ' '.join(paras[start:]).split()[:self.block_words]
        # Keep only what can be sent (and <XX> prosigns)
        keep = []
        for w in words:
            if not re.fullmatch(r'<[A-Z]{2,3}>', w):
                w = ''.join(c for c in w if c in cf.MORSE)
            if w:
                keep.append(w)
        return ' '.join(keep)

    def compose(self):
        parts = [self._fill(self.preamble), self.body(),
                 self._fill(self.postamble)]
        return ' '.join(p for p in parts if p.strip())


# ---------------------------------------------------------------------------
# The bot
# ---------------------------------------------------------------------------
class Bot:
    def __init__(self, cfg):
        irc = cfg['irc']
        self.server = irc.get('server', 'localhost')
        self.port = irc.getint('port', 6667)
        self.tls = irc.getboolean('tls', False)
        self.tls_verify = irc.getboolean('tls_verify', True)
        self.nick = self.want_nick = irc.get('nick', 'CWbot')
        self.realname = irc.get('realname', 'CWirc practice bot')
        self.server_password = irc.get('server_password', '')
        self.nickserv_password = irc.get('nickserv_password', '')
        self.channel = irc.get('channel', '#morse')
        self.channel_key = irc.get('channel_key', '')

        b = cfg['bot'] if cfg.has_section('bot') else {}
        self.callsign = b.get('callsign', '')
        self.grid = b.get('grid', '')
        self.quiet = float(b.get('quiet_seconds', '3'))
        self.cooldown = float(b.get('cooldown_seconds', '10'))
        self.max_wait = float(b.get('max_wait_seconds', '60'))
        self.commands = b.get('chat_commands', 'yes').lower() in (
            'yes', 'true', '1', 'on')
        defaults = dict(b)

        self.cw = {}
        for name in cfg.sections():
            m = re.match(r'channel\s+(\d+)$', name)
            if m:
                n = int(m.group(1))
                if not 0 <= n <= 3999:
                    sys.exit('CW channel %d out of range 0-3999' % n)
                self.cw[n] = CwChannel(n, cfg[name], defaults)
        if not self.cw:
            sys.exit('no [channel N] sections in the config')

        self.writer = None
        self.joined = False
        self.heard = {}        # cw channel -> (time last heard, first heard)
        self.pending = []      # cw channels waiting their turn, FIFO
        self.busy = None       # cw channel being transmitted on
        self.done_at = {}      # cw channel -> end of our last transmission
        self.wake = asyncio.Event()
        self.stopping = False

    # -- IRC plumbing -------------------------------------------------------
    async def send(self, line):
        if self.writer is None:
            raise ConnectionError('not connected')
        self.writer.write((line + '\r\n').encode('utf-8', 'replace'))
        await self.writer.drain()

    async def run(self):
        delay = 5
        while True:
            try:
                await self.session()
                delay = 5
            except (OSError, ConnectionError, asyncio.IncompleteReadError,
                    ssl.SSLError, asyncio.TimeoutError) as e:
                if self.stopping:
                    return
                log('connection lost: %s' % (e or type(e).__name__))
            self.writer, self.joined = None, False
            log('reconnecting in %d s' % delay)
            await asyncio.sleep(delay)
            delay = min(delay * 2, 300)

    async def session(self):
        ctx = None
        if self.tls:
            ctx = ssl.create_default_context()
            if not self.tls_verify:
                ctx.check_hostname = False
                ctx.verify_mode = ssl.CERT_NONE
        log('connecting to %s:%d%s' % (self.server, self.port,
                                       ' (TLS)' if self.tls else ''))
        reader, self.writer = await asyncio.wait_for(
            asyncio.open_connection(self.server, self.port, ssl=ctx), 30)
        self.nick = self.want_nick
        if self.server_password:
            await self.send('PASS ' + self.server_password)
        await self.send('NICK ' + self.nick)
        await self.send('USER %s 0 * :%s' % (self.want_nick.lower(),
                                             self.realname))
        while True:
            # Servers PING every few minutes; give up if silent for long
            raw = await asyncio.wait_for(reader.readline(), 600)
            if not raw:
                raise ConnectionError('server closed the connection')
            await self.handle(raw.decode('utf-8', 'replace').rstrip('\r\n'))

    async def handle(self, line):
        m = re.match(r'^(?::(\S+) )?(\S+)(?: (.*))?$', line)
        if not m:
            return
        prefix, cmd, rest = m.group(1) or '', m.group(2).upper(), m.group(3) or ''
        params = []
        while rest:
            if rest.startswith(':'):
                params.append(rest[1:])
                break
            p, _, rest = rest.partition(' ')
            params.append(p)
        sender = prefix.split('!', 1)[0]

        if cmd == 'PING':
            await self.send('PONG :' + (params[0] if params else ''))
        elif cmd == '001':
            self.nick = params[0] if params else self.nick
            log('registered as %s' % self.nick)
            if self.nickserv_password:
                await self.send('PRIVMSG NickServ :IDENTIFY %s'
                                % self.nickserv_password)
            await self.send('JOIN %s %s' % (self.channel, self.channel_key))
        elif cmd in ('433', '432', '436'):      # nick in use / bad
            self.nick += '_'
            await self.send('NICK ' + self.nick)
        elif cmd == 'JOIN' and sender == self.nick:
            self.joined = True
            log('joined %s; serving %s' % (
                self.channel, '; '.join(c.describe() for c in
                                        self.cw.values())))
        elif cmd == 'KICK' and len(params) > 1 and params[1] == self.nick:
            self.joined = False
            log('kicked from %s; rejoining in 30 s' % params[0])
            await asyncio.sleep(30)
            await self.send('JOIN %s %s' % (self.channel, self.channel_key))
        elif cmd in ('PRIVMSG', 'NOTICE') and len(params) == 2:
            target, text = params
            if target.lower() == self.channel.lower() and sender != self.nick:
                await self.on_message(sender, text, cmd)
        elif cmd == 'ERROR':
            raise ConnectionError(' '.join(params))

    async def on_message(self, sender, text, cmd):
        try:
            fr = cf.parse_frame(text)
        except ValueError:
            fr = None
        if fr is not None:
            self.on_frame(fr['callsign'] or sender, fr['channel'])
        elif self.commands and cmd == 'PRIVMSG' and \
                text.strip().lower() in ('!cwbot', '!practice'):
            lines = ['CWirc practice bot: tune CWirc to one of these CW '
                     'channels and send anything; I reply when you stop.']
            lines += [c.describe() for c in self.cw.values()]
            for line in lines:
                await self.send('NOTICE %s :%s' % (sender, line))
                await asyncio.sleep(1)      # stay under flood limits

    # -- Scheduling ---------------------------------------------------------
    def on_frame(self, who, ch):
        if ch not in self.cw:
            return
        now = time.monotonic()
        if ch == self.busy:
            return      # someone keying over us; we just carry on
        last, first = self.heard.get(ch, (0, 0))
        self.heard[ch] = (now, first if ch in self.pending else now)
        if ch in self.pending:
            return
        if now - self.done_at.get(ch, -1e9) < self.cooldown:
            return      # likely a reply to what we just sent ("R TU")
        self.pending.append(ch)
        log('heard %s on CW channel %d; will reply when quiet' % (who, ch))
        self.wake.set()

    def ready(self, ch, now):
        last, first = self.heard[ch]
        return now - last >= self.quiet or now - first >= self.max_wait

    async def scheduler(self):
        while True:
            now = time.monotonic()
            ch = next((c for c in self.pending if self.ready(c, now)), None)
            if ch is None or not self.joined:
                self.wake.clear()
                try:
                    await asyncio.wait_for(self.wake.wait(), 0.25)
                except asyncio.TimeoutError:
                    pass
                continue
            self.pending.remove(ch)
            self.busy = ch
            try:
                await self.transmit(self.cw[ch])
            except (OSError, ConnectionError) as e:
                log('transmission on %d aborted: %s' % (ch, e))
            except ValueError as e:
                log('channel %d: %s' % (ch, e))
            finally:
                self.busy = None
                self.done_at[ch] = time.monotonic()

    async def transmit(self, c):
        text = c.compose()
        frames = cf.to_frames(cf.keying(text, c.wpm, c.farnsworth),
                              c.number, self.callsign or None,
                              self.grid or None)
        if not frames:
            return
        secs = (frames[-1][0] + cf.FRAME_MS) / 1000.0
        log('sending on CW channel %d at %s, %d frames, %.0f s: %s'
            % (c.number, c.describe().split(': ', 1)[1], len(frames), secs,
               text))
        t0 = time.monotonic()
        for start, frame in frames:
            # Like CWirc : a frame goes out when its 2 s window closes
            delay = t0 + (start + cf.FRAME_MS) / 1000.0 - time.monotonic()
            if delay > 0:
                await asyncio.sleep(delay)
            await self.send('PRIVMSG %s :%s' % (self.channel, frame))
        log('done on CW channel %d' % c.number)


# ---------------------------------------------------------------------------
async def main_async(bot):
    loop = asyncio.get_running_loop()
    stop = asyncio.Event()
    for s in (signal.SIGINT, signal.SIGTERM):
        loop.add_signal_handler(s, stop.set)
    tasks = [asyncio.create_task(bot.run()),
             asyncio.create_task(bot.scheduler())]
    await stop.wait()
    log('shutting down')
    bot.stopping = True
    if bot.writer:
        try:
            await bot.send('QUIT :73')
            await asyncio.sleep(0.5)
        except (OSError, ConnectionError):
            pass
    for t in tasks:
        t.cancel()


def main():
    p = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('config', help='bot settings (see cwirc_bot.ini.example)')
    p.add_argument('--print', action='store_true',
                   help='show a sample message for each channel and exit')
    a = p.parse_args()
    cfg = configparser.ConfigParser(interpolation=None)
    if not cfg.read(a.config):
        sys.exit('cannot read %s' % a.config)
    if not cfg.has_section('irc'):
        sys.exit('%s has no [irc] section' % a.config)
    bot = Bot(cfg)
    if a.print:
        for c in bot.cw.values():
            try:
                text = c.compose()
            except (ValueError, OSError) as e:
                print('%s\n  ** %s\n' % (c.describe(), e))
                continue
            frames = cf.to_frames(cf.keying(text, c.wpm, c.farnsworth),
                                  c.number)
            secs = (frames[-1][0] + cf.FRAME_MS) / 1000.0 if frames else 0
            print('%s, %.0f s\n  %s\n' % (c.describe(), secs, text))
        return
    asyncio.run(main_async(bot))


if __name__ == '__main__':
    main()
