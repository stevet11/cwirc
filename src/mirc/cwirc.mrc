; CWirc for mIRC (and AdiIRC) - send and receive raw morse code over IRC
; (c) Steve Thielemann KX4XD - 2026
;
; This script goes with cwirc.dll, cwirc_frontend.exe and extensions\ in
; the same folder. Load it with /load -rs <folder>\cwirc.mrc (the installer
; does that). Then, in a channel or a query : /cw opens the CWirc control
; panel and starts keying ; /cw again closes it. /cwlock keeps CWirc on the
; current window even when you switch to another one, /cwunlock undoes it.
;
; How it works : cwirc.dll is the HexChat plugin, with the few HexChat
; functions it uses provided by the DLL itself (see mirc_host.c). This
; script calls it on /cw, on incoming messages and every 10ms, and does what
; it asks for : send a message or a notice, or show a line.
;
; This program is distributed under the terms of the GNU General Public License

alias cw { cwirc.cmd CW $1- }
alias cwlock { cwirc.cmd CWLOCK $1- }
alias cwunlock { cwirc.cmd CWUNLOCK $1- }

menu channel,query,status {
  CWirc (morse code):cw
}

on *:LOAD:{ cwirc.start }
on *:START:{ cwirc.start }
on *:UNLOAD:{ cwirc.stop }
on *:EXIT:{ cwirc.stop }

; Incoming messages : the DLL says to hide CW frames
on ^*:TEXT:*:#:{ if ($cwirc.event(Channel Message, $chan, $nick, $1-)) haltdef }
on ^*:TEXT:*:?:{ if ($cwirc.event(Private Message, $nick, $nick, $1-)) haltdef }
on ^*:NOTICE:*:*:{ if ($cwirc.event(Notice, $iif($chan, $chan, $nick), $nick, $1-)) haltdef }
ctcp *:CWIRC:*:{ noop $cwirc.event(CTCP Generic, $iif($chan, $chan, $nick), $nick, $1) }


alias -l cwirc.dll { return $scriptdir $+ cwirc.dll }

; The context header : the connection and window the call is about, then the
; active window, my nick, and the two windows' types ($1 = connection id,
; $2 = window)
alias -l cwirc.hdr {
  var %t = $chr(9)
  return $1 $+ %t $+ $2 $+ %t $+ $scid($1).server $+ %t $+ $activecid $+ %t $+ $active $+ %t $+ $scid($activecid).server $+ %t $+ $scid($activecid).me $+ %t $+ $cwirc.wtype($2) $+ %t $+ $cwirc.wtype($active)
}

; A window's type, as HexChat numbers them : 1 server (status) and other
; windows CW can't go to, 2 channel, 3 query or DCC chat, 0 unknown. CW is
; only sent to 2 and 3 : the status window's name isn't a target
alias -l cwirc.wtype {
  var %t = $window($1).type
  if (%t == channel) return 2
  if ((%t == query) || (%t == chat)) return 3
  if (%t != $null) return 1
  return 0
}

alias -l cwirc.start {
  ; $version is AdiIRC's own there ($adiircexe is $null in mIRC)
  if (!$adiircexe) && ($version < 7) { echo -s CWirc needs mIRC 7 or later | return }
  .timercwirc -mho 0 10 cwirc.tick
  cwirc.tick
}

alias -l cwirc.stop {
  .timercwirc off
  dll -u $qt($cwirc.dll)
}

; Every 10ms : the plugin's timer (sends the keyed CW, shows the panel's
; messages). Not local : timers call it
alias cwirc.tick {
  noop $dll($cwirc.dll, tick, $cwirc.hdr($activecid, $active))
  cwirc.run
}

alias -l cwirc.cmd {
  noop $dll($cwirc.dll, command, $cwirc.hdr($cid, $active) $+ $chr(9) $+ $1 $+ $chr(9) $+ $2-)
  cwirc.run
}

; $1 = HexChat event name, $2 = window, $3 = nick, $4 = text
alias -l cwirc.event {
  var %r = $dll($cwirc.dll, event, $cwirc.hdr($cid, $2) $+ $chr(9) $+ $1 $+ $chr(9) $+ $3 $+ $chr(9) $+ $4)
  cwirc.run
  return %r
}

; Do what the DLL has queued. The text is only ever in variables, which
; mIRC doesn't evaluate again : frames can have $ % | in them. "scid N"
; without a command switches this script's connection (with a command, it
; would evaluate it a second time)
alias -l cwirc.run {
  var %l = $dll($cwirc.dll, next, $null)
  while (%l != $null) {
    var %what = $gettok(%l, 1, 9), %cid = $gettok(%l, 2, 9), %target = $gettok(%l, 3, 9), %text = $gettok(%l, 4-, 9)
    if (%what == ECHO) {
      if ((%target != -) && ($scid(%cid)) && ($window(%target))) { scid %cid | echo $color(info) -t %target %text | scid -r }
      else echo $color(info) -a %text
    }
    elseif ($scid(%cid)) {
      scid %cid
      if (%what == MSG) .msg %target %text
      elseif (%what == NOTICE) .notice %target %text
      scid -r
    }
    %l = $dll($cwirc.dll, next, $null)
  }
}
