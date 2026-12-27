/* CWirc - periodic timer, Windows version
   (c) Steve Thielemann KX4XD - 2026

   Uses a high resolution waitable timer (Windows 10 1803 and later) against
   absolute deadlines from the performance counter, so the tick rate doesn't
   drift. Falls back on a normal waitable timer (1ms with timeBeginPeriod).

   This program is distributed under the terms of the GNU General Public License
   See the COPYING file for details
*/
#include <windows.h>
#include <stdio.h>

#include "iodev.h"

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION	0x00000002
#endif



static HANDLE timer=NULL;
static LARGE_INTEGER freq;
static double next;		/* Next deadline, in performance counter ticks */
static double period;
static char errmsg[64];



char *cwirc_timer_start(double rate_hz)
{
  LARGE_INTEGER now;

  timer=CreateWaitableTimerExW(NULL,NULL,
	CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,TIMER_ALL_ACCESS);
  if(timer==NULL)
    timer=CreateWaitableTimerExW(NULL,NULL,0,TIMER_ALL_ACCESS);
  if(timer==NULL)
  {
    snprintf(errmsg,sizeof(errmsg),"cannot create a timer.");
    return(errmsg);
  }

  QueryPerformanceFrequency(&freq);
  QueryPerformanceCounter(&now);
  period=(double)freq.QuadPart/rate_hz;
  next=(double)now.QuadPart;

  return(NULL);
}



int cwirc_timer_wait(void)
{
  LARGE_INTEGER now,due;
  LONGLONG remain;

  if(timer==NULL)
    return(-1);

  next+=period;
  QueryPerformanceCounter(&now);

  /* If we've fallen more than 100ms behind, resynchronize instead of trying
     to catch up in a burst */
  if(now.QuadPart-next>freq.QuadPart/10)
    next=(double)now.QuadPart;

  remain=(LONGLONG)(next-now.QuadPart);
  if(remain<=0)
    return(0);

  /* Relative due time in 100ns units (negative) */
  due.QuadPart=-(remain*10000000LL/freq.QuadPart);
  if(due.QuadPart==0)
    return(0);
  if(!SetWaitableTimer(timer,&due,0,NULL,NULL,FALSE))
    return(-1);
  return(WaitForSingleObject(timer,1000)==WAIT_OBJECT_0?0:-1);
}



void cwirc_timer_stop(void)
{
  if(timer!=NULL)
  {
    CloseHandle(timer);
    timer=NULL;
  }
}
