/* CWirc - serial port key input / sounder output, Windows version
   (c) Steve Thielemann KX4XD - 2026

   The "Serial device" setting is a port name : COM1, COM12 ... (\\.\COM12
   works too). USB serial adapters show up as COM ports in the Device
   Manager.

   This program is distributed under the terms of the GNU General Public License
   See the COPYING file for details
*/
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "iodev.h"



static HANDLE hser=INVALID_HANDLE_VALUE;
static char errmsg[1100];



char *cwirc_serial_open(const char *device)
{
  char name[1024];
  wchar_t wname[1024];
  DCB dcb;

  /* COM10 and above need the \\.\ prefix ; it works for all ports */
  if(device[0]=='\\')
    snprintf(name,sizeof(name),"%s",device);
  else
    snprintf(name,sizeof(name),"\\\\.\\%s",device);
  if(!MultiByteToWideChar(CP_UTF8,0,name,-1,wname,1024))
    wname[0]=0;

  hser=CreateFileW(wname,GENERIC_READ|GENERIC_WRITE,0,NULL,OPEN_EXISTING,0,
	NULL);
  if(hser==INVALID_HANDLE_VALUE)
  {
    snprintf(errmsg,sizeof(errmsg),"cannot open serial device %s",device);
    return(errmsg);
  }

  /* We drive DTR and RTS ourselves : no hardware flow control */
  memset(&dcb,0,sizeof(dcb));
  dcb.DCBlength=sizeof(dcb);
  if(!GetCommState(hser,&dcb))
  {
    CloseHandle(hser);
    hser=INVALID_HANDLE_VALUE;
    snprintf(errmsg,sizeof(errmsg),"cannot get serial device status");
    return(errmsg);
  }
  dcb.fOutxCtsFlow=FALSE;
  dcb.fOutxDsrFlow=FALSE;
  dcb.fDsrSensitivity=FALSE;
  dcb.fDtrControl=DTR_CONTROL_DISABLE;
  dcb.fRtsControl=RTS_CONTROL_DISABLE;
  dcb.fOutX=FALSE;
  dcb.fInX=FALSE;
  if(!SetCommState(hser,&dcb))
  {
    CloseHandle(hser);
    hser=INVALID_HANDLE_VALUE;
    snprintf(errmsg,sizeof(errmsg),"cannot set serial device status");
    return(errmsg);
  }

  return(NULL);
}



int cwirc_serial_get_lines(T_BOOL *dsr,T_BOOL *cts)
{
  DWORD status;

  if(hser==INVALID_HANDLE_VALUE || !GetCommModemStatus(hser,&status))
    return(-1);

  *dsr=(status & MS_DSR_ON)?1:0;
  *cts=(status & MS_CTS_ON)?1:0;
  return(0);
}



int cwirc_serial_set_dtr(T_BOOL on)
{
  if(hser==INVALID_HANDLE_VALUE)
    return(-1);
  return(EscapeCommFunction(hser,on?SETDTR:CLRDTR)?0:-1);
}



int cwirc_serial_set_rts(T_BOOL on)
{
  if(hser==INVALID_HANDLE_VALUE)
    return(-1);
  return(EscapeCommFunction(hser,on?SETRTS:CLRRTS)?0:-1);
}



void cwirc_serial_close(void)
{
  if(hser!=INVALID_HANDLE_VALUE)
  {
    CloseHandle(hser);
    hser=INVALID_HANDLE_VALUE;
  }
}
