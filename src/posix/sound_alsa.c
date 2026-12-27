/* CWirc - sound output through ALSA (works with PipeWire and PulseAudio)
   (c) Steve Thielemann KX4XD - 2026

   This program is distributed under the terms of the GNU General Public License
   See the COPYING file for details
*/
#include <stdio.h>
#include <string.h>
#include <alsa/asoundlib.h>

#include "iodev.h"



static snd_pcm_t *pcm=NULL;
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
  if((err=snd_pcm_open(&pcm,device,SND_PCM_STREAM_PLAYBACK,0))<0)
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



/* ALSA blocks until there's room in the buffer, which paces the I/O loop */
int cwirc_snd_write(const T_S16 *frames,int nframes)
{
  int i;

  if(pcm==NULL)
    return(-1);

  i=snd_pcm_writei(pcm,frames,nframes);
  if(i<0)	/* Underrun or suspend : try to recover once */
  {
    if(snd_pcm_recover(pcm,i,1)==0)
      i=snd_pcm_writei(pcm,frames,nframes);
  }

  return(i<0?-1:i);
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
