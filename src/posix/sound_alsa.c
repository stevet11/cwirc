/* CWirc - sound output through ALSA (works with PipeWire and PulseAudio)
   (c) Steve Thielemann KX4XD - 2026

   This program is distributed under the terms of the GNU General Public License
   See the COPYING file for details
*/
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <errno.h>
#include <alsa/asoundlib.h>

#include "iodev.h"

/* If the device takes no sound for this long, it's stalled : e.g. the sound
   server lost the card. Better to say so than to block the I/O loop (keying,
   and stopping CWirc) forever. */
#define STALL_MS	1500
#define WAIT_MS		100



static snd_pcm_t *pcm=NULL;
static int pcm_channels=1;
static char errmsg[1100];
static int paces=1;



/* Open the ALSA PCM device (e.g. "default", "pipewire", "pulse", "hw:0") */
/* ALSA's blocking write paces the I/O loop, except on the "null" device,
   which takes everything at once */
int cwirc_snd_paces(void)
{
  return(paces);
}



char *cwirc_snd_open(const char *device,int rate,int channels,int latency_us)
{
  int err;

  paces=strcmp(device,"null")!=0;
  pcm_channels=channels;
  /* Non-blocking : cwirc_snd_write() waits itself, with a time limit */
  if((err=snd_pcm_open(&pcm,device,SND_PCM_STREAM_PLAYBACK,
	SND_PCM_NONBLOCK))<0)
  {
    pcm=NULL;
    snprintf(errmsg,sizeof(errmsg),"cannot open sound device %s : %s",device,
	snd_strerror(err));
    return(errmsg);
  }

  /* Signed 16 bits native endian, interleaved, with a short buffer so that
     local keying doesn't lag the sidetone too much */
  if((err=snd_pcm_set_params(pcm,SND_PCM_FORMAT_S16,
	SND_PCM_ACCESS_RW_INTERLEAVED,channels,rate,1,latency_us))<0)
  {
    snd_pcm_close(pcm);
    pcm=NULL;
    snprintf(errmsg,sizeof(errmsg),"cannot configure sound device %s : %s",
	device,snd_strerror(err));
    return(errmsg);
  }

  return(NULL);
}



static double now_ms(void)
{
  struct timespec ts;

  clock_gettime(CLOCK_MONOTONIC,&ts);
  return(ts.tv_sec*1000.0+ts.tv_nsec/1000000.0);
}



/* Write all the frames, waiting for room in the buffer, which paces the I/O
   loop. Return the number of frames written, -1 on error, or -2 if the device
   took nothing for STALL_MS. */
int cwirc_snd_write(const T_S16 *frames,int nframes)
{
  snd_pcm_sframes_t n;
  double since=0;		/* When the device last took something */
  int done=0;
  int recovered=0;
  int err;

  if(pcm==NULL)
    return(-1);

  while(done<nframes)
  {
    n=snd_pcm_writei(pcm,frames+done*pcm_channels,nframes-done);
    if(n>0)
    {
      done+=n;
      since=0;
      continue;
    }

    if(n==-EAGAIN || n==0)
    {
      /* No room : wait for some, but not forever */
      if(since==0)
        since=now_ms();
      else if(now_ms()-since>=STALL_MS)
        return(-2);
      if((err=snd_pcm_wait(pcm,WAIT_MS))>=0)
        continue;
      n=err;
    }

    /* Underrun or suspend : try to recover, once per call */
    if(recovered || snd_pcm_recover(pcm,(int)n,1)<0)
      return(-1);
    recovered=1;
  }

  return(done);
}



void cwirc_snd_close(void)
{
  if(pcm!=NULL)
  {
    snd_pcm_drop(pcm);
    snd_pcm_close(pcm);
    pcm=NULL;
  }
}
