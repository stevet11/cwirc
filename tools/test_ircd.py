#!/usr/bin/env python3
"""A tiny IRC server for testing CWirc and the practice bot locally.

Just enough IRC for HexChat and cwirc_bot.py : registration, JOIN/PART,
channel and private messages, NOTICE, PING. No modes, no security, no
flood limits. Listens on 127.0.0.1 only.

  test_ircd.py [--port 6667]

Then in HexChat : /server -insecure 127.0.0.1 6667  and /join #morse.
"""
import argparse
import asyncio
import time

clients = {}            # nick(lower) -> Client
channels = {}           # name(lower) -> set of Client
SERVER = 'test.ircd'


class Client:
    def __init__(self, writer):
        self.writer, self.nick, self.user, self.ok = writer, None, None, False
        self.chans = set()

    @property
    def mask(self):
        return '%s!%s@localhost' % (self.nick, self.user or 'user')

    def send(self, line):
        try:
            self.writer.write((line + '\r\n').encode('utf-8', 'replace'))
        except Exception:
            pass

    def num(self, code, *args):
        self.send(':%s %s %s %s' % (SERVER, code, self.nick or '*',
                                    ' '.join(args)))


def parse(line):
    prefix, trailing = None, None
    if line.startswith(':'):
        prefix, _, line = line[1:].partition(' ')
    if ' :' in line:
        line, _, trailing = line.partition(' :')
    parts = line.split()
    if trailing is not None:
        parts.append(trailing)
    return (parts[0].upper(), parts[1:]) if parts else (None, [])


def part_all(c, why):
    seen = set()
    for ch in list(c.chans):
        for o in channels.get(ch, ()):
            if o is not c and o not in seen:
                o.send(':%s QUIT :%s' % (c.mask, why))
                seen.add(o)
        channels.get(ch, set()).discard(c)
    c.chans.clear()


async def handle(reader, writer):
    c = Client(writer)
    peer = writer.get_extra_info('peername')
    try:
        # A TLS handshake starts with byte 0x16. This server is plain text
        # only : say so and hang up instead of waiting for a line forever.
        first = await reader.read(1)
        if first == b'\x16':
            print('%s:%d tried TLS/SSL : this test server is plain text. In '
                  'HexChat, use /server -insecure 127.0.0.1 <port>' % peer[:2],
                  flush=True)
            return
        print('%s:%d connected' % peer[:2], flush=True)
        pending = first
        while True:
            raw = pending + await reader.readline()
            pending = b''
            if not raw:
                break
            cmd, a = parse(raw.decode('utf-8', 'replace').rstrip('\r\n'))
            if cmd == 'CAP':
                if a and a[0].upper() == 'LS':
                    c.send(':%s CAP * LS :' % SERVER)
            elif cmd == 'NICK' and a:
                if a[0].lower() in clients and clients[a[0].lower()] is not c:
                    c.num('433', a[0], ':Nickname is already in use')
                    continue
                if c.nick:
                    clients.pop(c.nick.lower(), None)
                    for ch in c.chans:
                        for o in channels[ch]:
                            o.send(':%s NICK :%s' % (c.mask, a[0]))
                c.nick = a[0]
                clients[c.nick.lower()] = c
            elif cmd == 'USER' and a:
                c.user = a[0]
            elif cmd == 'PING':
                c.send(':%s PONG %s :%s' % (SERVER, SERVER, a[0] if a else ''))
            elif cmd == 'JOIN' and a and c.ok:
                for ch in a[0].split(','):
                    members = channels.setdefault(ch.lower(), set())
                    members.add(c)
                    c.chans.add(ch.lower())
                    for o in members:
                        o.send(':%s JOIN %s' % (c.mask, ch))
                    c.num('353', '=', ch, ':' + ' '.join(o.nick for o in members))
                    c.num('366', ch, ':End of /NAMES list.')
            elif cmd == 'PART' and a:
                ch = a[0].lower()
                for o in channels.get(ch, ()):
                    o.send(':%s PART %s' % (c.mask, a[0]))
                channels.get(ch, set()).discard(c)
                c.chans.discard(ch)
            elif cmd in ('PRIVMSG', 'NOTICE') and len(a) >= 2:
                tgt = a[0]
                line = ':%s %s %s :%s' % (c.mask, cmd, tgt, a[1])
                if tgt.startswith('#'):
                    for o in channels.get(tgt.lower(), ()):
                        if o is not c:
                            o.send(line)
                elif tgt.lower() in clients:
                    clients[tgt.lower()].send(line)
            elif cmd == 'WHO' and a:
                c.num('315', a[0], ':End of /WHO list.')
            elif cmd == 'MODE' and a:
                if a[0].startswith('#'):
                    c.num('324', a[0], '+')
            elif cmd == 'QUIT':
                break
            if not c.ok and c.nick and c.user:
                c.ok = True
                print('%s registered' % c.nick, flush=True)
                c.num('001', ':Welcome to the CWirc test server')
                c.num('002', ':Your host is %s' % SERVER)
                c.num('003', ':Created %s' % time.ctime())
                c.num('004', SERVER, 'test', 'o', 'o')
                c.num('005', 'CHANTYPES=# NICKLEN=30 :are supported')
                c.num('422', ':No MOTD')
            await writer.drain()
    except (ConnectionError, OSError):
        pass
    finally:
        part_all(c, 'Quit')
        if c.nick and clients.get(c.nick.lower()) is c:
            del clients[c.nick.lower()]
        writer.close()


async def main():
    p = argparse.ArgumentParser(description=__doc__,
                                formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('--port', type=int, default=6667)
    a = p.parse_args()
    srv = await asyncio.start_server(handle, '127.0.0.1', a.port)
    print('test IRC server on 127.0.0.1:%d' % a.port, flush=True)
    async with srv:
        await srv.serve_forever()


if __name__ == '__main__':
    try:
        asyncio.run(main())
    except KeyboardInterrupt:
        pass
