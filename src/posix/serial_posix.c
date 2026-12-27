/* CWirc - serial port key input / sounder output, POSIX version
   (c) Steve Thielemann KX4XD - 2026

   This program is distributed under the terms of the GNU General Public License
   See the COPYING file for details
*/
#include <stdio.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/ioctl.h>

#include "iodev.h"



static int fdser=-1;
static char errmsg[1100];



char *cwirc_serial_open(const char *device)
{
  int serstatus;

  if((fdser=open(device,O_WRONLY))==-1)
  {
    snprintf(errmsg,sizeof(errmsg),"cannot open serial device %s",device);
    return(errmsg);
  }

  if(ioctl(fdser,TIOCMGET,&serstatus)==-1)
  {
    close(fdser);
    fdser=-1;
    snprintf(errmsg,sizeof(errmsg),"cannot get serial device status");
    return(errmsg);
  }

  return(NULL);
}



int cwirc_serial_get_lines(T_BOOL *dsr,T_BOOL *cts)
{
  int serstatus;

  if(fdser==-1 || ioctl(fdser,TIOCMGET,&serstatus)==-1)
    return(-1);

  *dsr=(serstatus & TIOCM_DSR)?1:0;
  *cts=(serstatus & TIOCM_CTS)?1:0;
  return(0);
}



static int set_line(int line,T_BOOL on)
{
  int serstatus;

  if(fdser==-1 || ioctl(fdser,TIOCMGET,&serstatus)==-1)
    return(-1);

  serstatus=on?serstatus | line:serstatus & ~line;

  if(ioctl(fdser,TIOCMSET,&serstatus)==-1)
    return(-1);

  return(0);
}



int cwirc_serial_set_dtr(T_BOOL on)
{
  return(set_line(TIOCM_DTR,on));
}



int cwirc_serial_set_rts(T_BOOL on)
{
  return(set_line(TIOCM_RTS,on));
}



void cwirc_serial_close(void)
{
  if(fdser!=-1)
  {
    close(fdser);
    fdser=-1;
  }
}
