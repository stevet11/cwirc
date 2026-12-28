/* CWirc - I/O devices used by the I/O task (io.c)
   (c) Steve Thielemann KX4XD - 2026

   POSIX   : posix/sound_alsa.c, posix/serial_posix.c, posix/timer_posix.c,
             posix/usbkey_evdev.c
   Windows : win32/sound_winmm.c, win32/serial_win32.c, win32/timer_win32.c,
             win32/usbkey_rawinput.c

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
/* Return the frames written, -1 on error, -2 if the device stalled (took
   nothing for a while) */
int cwirc_snd_write(const T_S16 *frames,int nframes);
void cwirc_snd_close(void);

/* Serial port : the key is read on DSR/CTS, the sounder is driven by RTS,
   DTR powers the key contacts. */
char *cwirc_serial_open(const char *device);
int cwirc_serial_get_lines(T_BOOL *dsr,T_BOOL *cts);	/* 0 or -1 */
int cwirc_serial_set_dtr(T_BOOL on);			/* 0 or -1 */
int cwirc_serial_set_rts(T_BOOL on);			/* 0 or -1 */
void cwirc_serial_close(void);

/* USB keyer : a key adapter that shows up as a mouse or keyboard (HID).
   Left button or Left Ctrl is button 0 (dit / straight key), right or middle
   button or Right Ctrl is button 1 (dah). The device is given as
   "vvvv:pppp" (USB vendor:product ids, in hex, optionally followed by a space
   and anything, which is how cwirc_usbkey_list() gives them), part of the
   device name, or on Linux an event device path. Must be used from a single thread.
   cwirc_usbkey_read() doesn't block ; it returns -1 if the device went away
   (the buttons then read up, and the caller may try opening it again). */
#define USBKEY_DEFAULT_DEVICE	"34bf:ff0b"	/* "HAM CWUSB" straight key */
char *cwirc_usbkey_open(const char *device);
int cwirc_usbkey_read(T_BOOL *button0,T_BOOL *button1);	/* 0 or -1 */
void cwirc_usbkey_close(void);
/* List the USB mice and keyboards : the ids and the name */
void cwirc_usbkey_list(void (*cb)(const char *spec,const char *name,void *ud),
	void *ud);

/* Periodic timer that paces the I/O loop when the sound device doesn't */
char *cwirc_timer_start(double rate_hz);
int cwirc_timer_wait(void);				/* 0 or -1 */
void cwirc_timer_stop(void);

#endif
