/* CWirc - sound output, Windows version (waveOut)
   (c) Steve Thielemann KX4XD - 2026

   The I/O loop produces sound in ticks of 64 frames (1.45ms), paced by the
   timer (see cwirc_snd_paces()) : waveOut doesn't pace it well (in a VM, small
   blocks starve the audio engine and slow the whole loop down). The ticks are
   gathered into 10ms blocks, and cwirc_snd_write() never blocks : it keeps
   about "latency" worth of blocks queued. When the queue runs dry (the device
   is faster than the timer, or we were late), it's topped up with silence ;
   when it grows too long (the device is slower), a block is dropped.

   Sound device names (the "Sound device" setting) :
     default      the Windows default output (follows the system setting)
     <number>     waveOut device number, 0 being the first device
     <text>       the first device whose name contains <text> (any case)
     null         no sound : it's thrown away (the timer still paces the
                  loop, so the timing is the same). For tests, and machines
                  with no sound device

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



#define BLOCK_MS	10	/* Block length : the audio engine's period */
#define MAX_BLOCKS	32



static HWAVEOUT wo=NULL;
static WAVEHDR hdr[MAX_BLOCKS];
static T_S16 *bufs=NULL;
static int block_frames;
static int nb_channels;
static int target;		/* Blocks we try to keep queued */
static int head;		/* Oldest queued block */
static int inflight;		/* Blocks queued in the device */
static int fill;		/* Frames in the block being filled */
static long underruns,drops;
static int null_device;		/* "null" : no sound device */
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



/* The timer paces the I/O loop, not the sound device */
int cwirc_snd_paces(void)
{
  return(0);
}



char *cwirc_snd_open(const char *device,int rate,int channels,int latency_us)
{
  WAVEFORMATEX fmt;
  MMRESULT r;
  UINT dev;
  int i;

  null_device=!_stricmp(device,"null");
  if(null_device)
    return(NULL);

  if(find_device(device,&dev))
  {
    snprintf(errmsg,sizeof(errmsg),"no sound device matches \"%s\" (use "
	"\"default\", a device number or part of a device name)",device);
    return(errmsg);
  }

  block_frames=rate*BLOCK_MS/1000;
  nb_channels=channels;

  /* Enough blocks to cover the requested latency */
  target=(latency_us/1000+BLOCK_MS-1)/BLOCK_MS;
  if(target<3)
    target=3;
  if(target>MAX_BLOCKS-4)
    target=MAX_BLOCKS-4;

  memset(&fmt,0,sizeof(fmt));
  fmt.wFormatTag=WAVE_FORMAT_PCM;
  fmt.nChannels=(WORD)channels;
  fmt.nSamplesPerSec=rate;
  fmt.wBitsPerSample=16;
  fmt.nBlockAlign=(WORD)(channels*2);
  fmt.nAvgBytesPerSec=rate*fmt.nBlockAlign;

  if((r=waveOutOpen(&wo,dev,&fmt,0,0,CALLBACK_NULL))!=MMSYSERR_NOERROR)
  {
    wchar_t wtext[MAXERRORLENGTH];
    char text[MAXERRORLENGTH*3];

    waveOutGetErrorTextW(r,wtext,MAXERRORLENGTH);
    WideCharToMultiByte(CP_UTF8,0,wtext,-1,text,sizeof(text),NULL,NULL);
    snprintf(errmsg,sizeof(errmsg),"cannot open sound device %s : %s",device,
	text);
    wo=NULL;
    return(errmsg);
  }

  if((bufs=calloc((size_t)MAX_BLOCKS*block_frames*channels,sizeof(T_S16)))==
	NULL)
  {
    cwirc_snd_close();
    snprintf(errmsg,sizeof(errmsg),"out of memory");
    return(errmsg);
  }

  memset(hdr,0,sizeof(hdr));
  for(i=0;i<MAX_BLOCKS;i++)
  {
    hdr[i].lpData=(LPSTR)(bufs+(size_t)i*block_frames*channels);
    hdr[i].dwBufferLength=block_frames*fmt.nBlockAlign;
    if(waveOutPrepareHeader(wo,&hdr[i],sizeof(WAVEHDR))!=MMSYSERR_NOERROR)
    {
      cwirc_snd_close();
      snprintf(errmsg,sizeof(errmsg),"cannot prepare sound buffers");
      return(errmsg);
    }
  }
  head=0;
  inflight=0;
  fill=0;
  underruns=-1;		/* The start isn't one */
  drops=0;

  return(NULL);
}



/* Queue block number b. Return 0 or -1 */
static int queue_block(int b)
{
  if(waveOutWrite(wo,&hdr[b],sizeof(WAVEHDR))!=MMSYSERR_NOERROR)
    return(-1);
  inflight++;
  return(0);
}



/* Queue the block that's just been filled, keeping the queue near target.
   The block being filled is always the one after the queued ones : playing
   blocks moves head up as much as it takes inflight down. */
static int submit(void)
{
  int cur=(head+inflight)%MAX_BLOCKS;
  int b;

  /* Forget the blocks that have played */
  while(inflight && (hdr[head].dwFlags & WHDR_DONE))
  {
    head=(head+1)%MAX_BLOCKS;
    inflight--;
  }

  /* The device is slower than us : drop this block (it gets refilled) */
  if(inflight>=target+4)
  {
    drops++;
    return(0);
  }

  if(queue_block(cur))
    return(-1);

  /* Ran dry (or just starting) : add silence up to the target */
  if(inflight==1)
  {
    underruns++;
    while(inflight<target)
    {
      b=(head+inflight)%MAX_BLOCKS;
      memset(hdr[b].lpData,0,hdr[b].dwBufferLength);
      if(queue_block(b))
        return(-1);
    }
  }

  return(0);
}



int cwirc_snd_write(const T_S16 *frames,int nframes)
{
  int done=0,n,cur;

  if(null_device)
    return(nframes);
  if(wo==NULL)
    return(-1);

  while(done<nframes)
  {
    cur=(head+inflight)%MAX_BLOCKS;
    n=nframes-done;
    if(n>block_frames-fill)
      n=block_frames-fill;
    memcpy(hdr[cur].lpData+(size_t)fill*nb_channels*sizeof(T_S16),
	frames+(size_t)done*nb_channels,(size_t)n*nb_channels*sizeof(T_S16));
    fill+=n;
    done+=n;

    /* Block full : queue it */
    if(fill==block_frames)
    {
      fill=0;
      if(submit())
        return(-1);
    }
  }

  return(nframes);
}



void cwirc_snd_close(void)
{
  int i;

  if(null_device)
  {
    null_device=0;
    return;
  }
  if(getenv("CWIRC_SND_DEBUG"))
    fprintf(stderr,"sound : %ld underruns, %ld blocks dropped\n",underruns,
	drops);
  if(wo!=NULL)
  {
    waveOutReset(wo);			/* Returns all the queued blocks */
    for(i=0;i<MAX_BLOCKS;i++)
      if(hdr[i].dwFlags & WHDR_PREPARED)
        waveOutUnprepareHeader(wo,&hdr[i],sizeof(WAVEHDR));
    waveOutClose(wo);
    wo=NULL;
  }
  free(bufs);
  bufs=NULL;
}
