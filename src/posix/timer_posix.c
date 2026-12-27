/* CWirc - periodic timer, POSIX version. Replaces the old /dev/rtc periodic
   interrupts, which need root on modern systems.
   (c) Steve Thielemann KX4XD - 2026

   This program is distributed under the terms of the GNU General Public License
   See the COPYING file for details
*/
#include <stdio.h>
#include <time.h>
#include <errno.h>

#include "iodev.h"



static T_BOOL timer_running=0;
static struct timespec timer_next;
static long period_ns;
static char errmsg[64];



char *cwirc_timer_start(double rate_hz)
{
  if(clock_gettime(CLOCK_MONOTONIC,&timer_next)==-1)
  {
    snprintf(errmsg,sizeof(errmsg),"cannot read the monotonic clock.");
    return(errmsg);
  }
  period_ns=(long)(1e9/rate_hz+.5);
  timer_running=1;

  return(NULL);
}



/* Sleep until the next timer tick */
int cwirc_timer_wait(void)
{
  struct timespec now;
  int err;

  if(!timer_running)
    return(-1);

  timer_next.tv_nsec+=period_ns;
  while(timer_next.tv_nsec>=1000000000L)
  {
    timer_next.tv_nsec-=1000000000L;
    timer_next.tv_sec++;
  }

  /* If we've fallen more than 100ms behind (machine suspended, heavy load),
     resynchronize instead of trying to catch up in a burst */
  clock_gettime(CLOCK_MONOTONIC,&now);
  if((now.tv_sec-timer_next.tv_sec)*1000000000LL+
	(now.tv_nsec-timer_next.tv_nsec)>100000000LL)
    timer_next=now;

  while((err=clock_nanosleep(CLOCK_MONOTONIC,TIMER_ABSTIME,&timer_next,NULL))
	==EINTR);

  return(err?-1:0);
}



void cwirc_timer_stop(void)
{
  timer_running=0;
}
