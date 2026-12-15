/* CWirc - I/O devices used by the I/O task (io.c)

   POSIX   : posix/sound_alsa.c, posix/serial_posix.c, posix/timer_posix.c
   Windows : win32/sound_winmm.c, win32/serial_win32.c, win32/timer_win32.c

   Each returns NULL on success or an error message (static buffer) from its
   open/start function.

   This program is distributed under the terms of the GNU General Public License
   See the COPYING file for details
*/
#ifndef CWIRC_IODEV_H
#define CWIRC_IODEV_H

#include "types.h"

/* Sound output : interleaved signed 16-bit frames. If cwirc_snd_paces()
   says so, cwirc_snd_write() blocks until there's room, which paces the I/O
   loop (ALSA). Otherwise it doesn't block, and the I/O loop is paced by the
   timer (waveOut). */
int cwirc_snd_paces(void);
char *cwirc_snd_open(const char *device,int rate,int channels,int latency_us);
int cwirc_snd_write(const T_S16 *frames,int nframes);	/* <0 on error */
void cwirc_snd_close(void);

/* Serial port : the key is read on DSR/CTS, the sounder is driven by RTS,
   DTR powers the key contacts. */
char *cwirc_serial_open(const char *device);
int cwirc_serial_get_lines(T_BOOL *dsr,T_BOOL *cts);	/* 0 or -1 */
int cwirc_serial_set_dtr(T_BOOL on);			/* 0 or -1 */
int cwirc_serial_set_rts(T_BOOL on);			/* 0 or -1 */
void cwirc_serial_close(void);

/* Periodic timer that paces the I/O loop when the sound device doesn't */
char *cwirc_timer_start(double rate_hz);
int cwirc_timer_wait(void);				/* 0 or -1 */
void cwirc_timer_stop(void);

#endif
