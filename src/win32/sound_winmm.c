/* CWirc - sound output, Windows version (waveOut)

   The I/O loop produces sound in ticks of 64 frames (1.45ms). Those are
   gathered into a ring of small waveOut blocks ; cwirc_snd_write() blocks
   when every block is queued, until the oldest one has played. That paces
   the I/O loop the way ALSA's blocking write does on Linux, with about
   BLOCK_FRAMES*NB_BLOCKS frames (~35ms) of latency.

   Sound device names (the "Sound device" setting) :
     default      the Windows default output (follows the system setting)
     <number>     waveOut device number, 0 being the first device
     <text>       the first device whose name contains <text> (any case)

   This program is distributed under the terms of the GNU General Public License
   See the COPYING file for details
*/
#include <windows.h>
#include <mmsystem.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#include "iodev.h"



#define BLOCK_FRAMES	128
#define MAX_BLOCKS	64



static HWAVEOUT wo=NULL;
static HANDLE done_event=NULL;
static WAVEHDR hdr[MAX_BLOCKS];
static T_S16 *bufs=NULL;
static int nb_blocks;
static int nb_channels;
static int cur;			/* Block being filled */
static int fill;		/* Frames in the current block */
static char errmsg[512];



/* Case-insensitive substring search */
static int contains(const char *hay,const char *needle)
{
  size_t i,j;

  for(i=0;hay[i];i++)
  {
    for(j=0;needle[j] && hay[i+j] &&
	tolower((unsigned char)hay[i+j])==tolower((unsigned char)needle[j]);
	j++);
    if(!needle[j])
      return(1);
  }
  return(0);
}



/* Find the waveOut device for a name : WAVE_MAPPER or a device number.
   Return 0, or -1 if there's no such device */
static int find_device(const char *device,UINT *dev)
{
  WAVEOUTCAPSW caps;
  char name[MAXPNAMELEN*3];
  char *end;
  UINT i,n;
  long l;

  if(!device[0] || !_stricmp(device,"default"))
  {
    *dev=WAVE_MAPPER;
    return(0);
  }

  n=waveOutGetNumDevs();

  l=strtol(device,&end,10);
  if(!*end)
  {
    *dev=(UINT)l;
    return(l>=0 && (UINT)l<n?0:-1);
  }

  for(i=0;i<n;i++)
    if(waveOutGetDevCapsW(i,&caps,sizeof(caps))==MMSYSERR_NOERROR)
    {
      WideCharToMultiByte(CP_UTF8,0,caps.szPname,-1,name,sizeof(name),NULL,
	NULL);
      if(contains(name,device))
      {
        *dev=i;
        return(0);
      }
    }

  return(-1);
}



char *cwirc_snd_open(const char *device,int rate,int channels,int latency_us)
{
  WAVEFORMATEX fmt;
  MMRESULT r;
  UINT dev;
  int i;

  if(find_device(device,&dev))
  {
    snprintf(errmsg,sizeof(errmsg),"no sound device matches \"%s\" (use "
	"\"default\", a device number or part of a device name)",device);
    return(errmsg);
  }

  /* Enough blocks to cover the requested latency */
  nb_blocks=(int)(((double)latency_us*rate/1000000.0)/BLOCK_FRAMES+.5);
  if(nb_blocks<4)
    nb_blocks=4;
  if(nb_blocks>MAX_BLOCKS)
    nb_blocks=MAX_BLOCKS;
  nb_channels=channels;

  memset(&fmt,0,sizeof(fmt));
  fmt.wFormatTag=WAVE_FORMAT_PCM;
  fmt.nChannels=(WORD)channels;
  fmt.nSamplesPerSec=rate;
  fmt.wBitsPerSample=16;
  fmt.nBlockAlign=(WORD)(channels*2);
  fmt.nAvgBytesPerSec=rate*fmt.nBlockAlign;

  if((done_event=CreateEventW(NULL,FALSE,FALSE,NULL))==NULL)
  {
    snprintf(errmsg,sizeof(errmsg),"cannot create sound event");
    return(errmsg);
  }

  if((r=waveOutOpen(&wo,dev,&fmt,(DWORD_PTR)done_event,0,
	CALLBACK_EVENT))!=MMSYSERR_NOERROR)
  {
    wchar_t wtext[MAXERRORLENGTH];
    char text[MAXERRORLENGTH*3];

    waveOutGetErrorTextW(r,wtext,MAXERRORLENGTH);
    WideCharToMultiByte(CP_UTF8,0,wtext,-1,text,sizeof(text),NULL,NULL);
    snprintf(errmsg,sizeof(errmsg),"cannot open sound device %s : %s",device,
	text);
    CloseHandle(done_event);
    done_event=NULL;
    wo=NULL;
    return(errmsg);
  }

  if((bufs=calloc((size_t)nb_blocks*BLOCK_FRAMES*channels,sizeof(T_S16)))==NULL)
  {
    cwirc_snd_close();
    snprintf(errmsg,sizeof(errmsg),"out of memory");
    return(errmsg);
  }

  memset(hdr,0,sizeof(hdr));
  for(i=0;i<nb_blocks;i++)
  {
    hdr[i].lpData=(LPSTR)(bufs+(size_t)i*BLOCK_FRAMES*channels);
    hdr[i].dwBufferLength=BLOCK_FRAMES*fmt.nBlockAlign;
    if(waveOutPrepareHeader(wo,&hdr[i],sizeof(WAVEHDR))!=MMSYSERR_NOERROR)
    {
      cwirc_snd_close();
      snprintf(errmsg,sizeof(errmsg),"cannot prepare sound buffers");
      return(errmsg);
    }
    hdr[i].dwFlags|=WHDR_DONE;		/* Free to fill */
  }
  cur=0;
  fill=0;

  return(NULL);
}



int cwirc_snd_write(const T_S16 *frames,int nframes)
{
  int done=0,n;

  if(wo==NULL)
    return(-1);

  while(done<nframes)
  {
    /* Starting a block : wait until it has finished playing */
    if(fill==0)
      while(!(hdr[cur].dwFlags & WHDR_DONE))
        if(WaitForSingleObject(done_event,1000)==WAIT_TIMEOUT &&
		!(hdr[cur].dwFlags & WHDR_DONE))
          return(-1);			/* The device is stuck */

    n=nframes-done;
    if(n>BLOCK_FRAMES-fill)
      n=BLOCK_FRAMES-fill;
    memcpy(hdr[cur].lpData+(size_t)fill*nb_channels*sizeof(T_S16),
	frames+(size_t)done*nb_channels,(size_t)n*nb_channels*sizeof(T_S16));
    fill+=n;
    done+=n;

    /* Block full : queue it */
    if(fill==BLOCK_FRAMES)
    {
      hdr[cur].dwFlags&=~WHDR_DONE;
      if(waveOutWrite(wo,&hdr[cur],sizeof(WAVEHDR))!=MMSYSERR_NOERROR)
      {
        hdr[cur].dwFlags|=WHDR_DONE;
        return(-1);
      }
      cur=(cur+1)%nb_blocks;
      fill=0;
    }
  }

  return(nframes);
}



void cwirc_snd_close(void)
{
  int i;

  if(wo!=NULL)
  {
    waveOutReset(wo);			/* Returns all the queued blocks */
    for(i=0;i<nb_blocks;i++)
      if(hdr[i].dwFlags & WHDR_PREPARED)
        waveOutUnprepareHeader(wo,&hdr[i],sizeof(WAVEHDR));
    waveOutClose(wo);
    wo=NULL;
  }
  if(done_event!=NULL)
  {
    CloseHandle(done_event);
    done_event=NULL;
  }
  free(bufs);
  bufs=NULL;
}
