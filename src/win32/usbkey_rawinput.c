/* CWirc - USB keyer input, Windows version (Raw Input)
   (c) Steve Thielemann KX4XD - 2026

   Raw Input tells which device each click or key comes from, so the keyer is
   read wherever the mouse pointer is and whichever window has the focus, and
   apart from the real mouse and keyboard. A message-only window in the
   calling thread (the I/O thread) receives the input ; cwirc_usbkey_read()
   empties its queue. Devices coming and going are followed, so the keyer can
   be unplugged and plugged back in.

   Windows still delivers the keyer's clicks and keys to the desktop too (it
   has no way to keep them from one device only) : a keyer that clicks should
   be used with the mouse pointer somewhere harmless, and one that sends the
   Ctrl keys is harmless anywhere.

   The device "injected" matches input made by SendInput(), for testing.

   This program is distributed under the terms of the GNU General Public License
   See the COPYING file for details
*/
#include <windows.h>
#include <hidsdi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <wchar.h>

#include "iodev.h"



#define MAX_DEVICES	16



static HWND wnd=NULL;
static char spec[256];
static T_BOOL injected;			/* Match SendInput() input */
static HANDLE devices[MAX_DEVICES];	/* Matching devices */
static int nb_devices;
static T_BOOL left,right,middle,lctrl,rctrl;
static char errmsg[512];



/* "vvvv:pppp", alone or followed by a space and the name (as listed) */
static int parse_ids(const char *spec,unsigned *v,unsigned *p)
{
  int i;

  for(i=0;i<9;i++)
    if(i==4?spec[i]!=':':!isxdigit((unsigned char)spec[i]))
      return(0);
  if(spec[9] && spec[9]!=' ')
    return(0);
  return(sscanf(spec,"%4x:%4x",v,p)==2);
}



/* Case-insensitive substring search */
static int contains(const char *hay,const char *needle)
{
  size_t n=strlen(needle);

  for(;*hay;hay++)
    if(!_strnicmp(hay,needle,n))
      return(1);
  return(0);
}



/* A device's interface path, UTF-8 */
static int device_path(HANDLE dev,char *dst,int size)
{
  wchar_t wname[512];
  UINT n=512;

  if(GetRawInputDeviceInfoW(dev,RIDI_DEVICENAME,wname,&n)==(UINT)-1)
    return(-1);
  WideCharToMultiByte(CP_UTF8,0,wname,-1,dst,size,NULL,NULL);
  return(0);
}



/* A HID device's product name, UTF-8 (empty if it can't be had) */
static void product_name(HANDLE dev,char *dst,int size)
{
  wchar_t wname[512],wprod[128];
  UINT n=512;
  HANDLE h;

  dst[0]=0;
  if(GetRawInputDeviceInfoW(dev,RIDI_DEVICENAME,wname,&n)==(UINT)-1)
    return;

  /* No access rights are needed to read the strings, even of a mouse or a
     keyboard that Windows has opened for itself */
  if((h=CreateFileW(wname,0,FILE_SHARE_READ|FILE_SHARE_WRITE,NULL,
	OPEN_EXISTING,0,NULL))==INVALID_HANDLE_VALUE)
    return;
  if(HidD_GetProductString(h,wprod,sizeof(wprod)))
    WideCharToMultiByte(CP_UTF8,0,wprod,-1,dst,size,NULL,NULL);
  CloseHandle(h);
}



/* Does a device match the spec ? */
static int matches(HANDLE dev)
{
  char path[1024],name[256],ids[32];
  unsigned v,p;

  if(device_path(dev,path,sizeof(path)))
    return(0);

  /* vvvv:pppp */
  if(parse_ids(spec,&v,&p))
  {
    snprintf(ids,sizeof(ids),"VID_%04X&PID_%04X",v,p);
    return(contains(path,ids));
  }

  product_name(dev,name,sizeof(name));
  return(spec[0] && (contains(name,spec) || contains(path,spec)));
}



/* Find the HID mice and keyboards that match the spec */
static void find_devices(void)
{
  RAWINPUTDEVICELIST *list;
  UINT n=0,i;

  nb_devices=0;
  if(GetRawInputDeviceList(NULL,&n,sizeof(RAWINPUTDEVICELIST))==(UINT)-1 ||
	!n || (list=malloc(n*sizeof(RAWINPUTDEVICELIST)))==NULL)
    return;
  if((n=GetRawInputDeviceList(list,&n,sizeof(RAWINPUTDEVICELIST)))!=(UINT)-1)
    for(i=0;i<n && nb_devices<MAX_DEVICES;i++)
      if((list[i].dwType==RIM_TYPEMOUSE || list[i].dwType==RIM_TYPEKEYBOARD) &&
	matches(list[i].hDevice))
        devices[nb_devices++]=list[i].hDevice;
  free(list);
}



static T_BOOL ours(HANDLE dev)
{
  int i;

  if(dev==NULL)
    return(injected);
  for(i=0;i<nb_devices;i++)
    if(devices[i]==dev)
      return(1);
  return(0);
}



static void handle_input(HRAWINPUT h)
{
  RAWINPUT ri;
  UINT size=sizeof(ri);
  USHORT f;

  if(GetRawInputData(h,RID_INPUT,&ri,&size,sizeof(RAWINPUTHEADER))==(UINT)-1 ||
	!ours(ri.header.hDevice))
    return;

  if(ri.header.dwType==RIM_TYPEMOUSE)
  {
    f=ri.data.mouse.usButtonFlags;
    if(f & RI_MOUSE_LEFT_BUTTON_DOWN) left=1;
    if(f & RI_MOUSE_LEFT_BUTTON_UP) left=0;
    if(f & RI_MOUSE_RIGHT_BUTTON_DOWN) right=1;
    if(f & RI_MOUSE_RIGHT_BUTTON_UP) right=0;
    if(f & RI_MOUSE_MIDDLE_BUTTON_DOWN) middle=1;
    if(f & RI_MOUSE_MIDDLE_BUTTON_UP) middle=0;
  }
  else if(ri.header.dwType==RIM_TYPEKEYBOARD &&
	ri.data.keyboard.VKey==VK_CONTROL)
  {
    T_BOOL down=!(ri.data.keyboard.Flags & RI_KEY_BREAK);

    if(ri.data.keyboard.Flags & RI_KEY_E0)
      rctrl=down;
    else
      lctrl=down;
  }
}



static LRESULT CALLBACK wndproc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp)
{
  switch(msg)
  {
  case WM_INPUT:
    handle_input((HRAWINPUT)lp);
    break;			/* DefWindowProc cleans up after WM_INPUT */

  case WM_INPUT_DEVICE_CHANGE:
    /* A device came or went : look again for the keyer */
    find_devices();
    if(!nb_devices)
      left=right=middle=lctrl=rctrl=0;
    return(0);
  }
  return(DefWindowProcW(hwnd,msg,wp,lp));
}



char *cwirc_usbkey_open(const char *device)
{
  static ATOM cls=0;
  RAWINPUTDEVICE rid[2];
  WNDCLASSW wc;

  cwirc_usbkey_close();
  snprintf(spec,sizeof(spec),"%s",device);
  injected=!_stricmp(spec,"injected");

  if(!injected)
  {
    find_devices();
    if(!nb_devices)
    {
      snprintf(errmsg,sizeof(errmsg),"no USB keyer matches \"%s\" (is it "
	"plugged in ?)",device);
      return(errmsg);
    }
  }

  if(!cls)
  {
    memset(&wc,0,sizeof(wc));
    wc.lpfnWndProc=wndproc;
    wc.hInstance=GetModuleHandleW(NULL);
    wc.lpszClassName=L"CWircUsbKey";
    cls=RegisterClassW(&wc);
  }
  if((wnd=CreateWindowW(L"CWircUsbKey",L"",0,0,0,0,0,HWND_MESSAGE,NULL,
	GetModuleHandleW(NULL),NULL))==NULL)
  {
    snprintf(errmsg,sizeof(errmsg),"cannot create the USB keyer window");
    return(errmsg);
  }

  /* All the mice and keyboards, in the background too ; the device changes */
  rid[0].usUsagePage=0x01;		/* Generic desktop */
  rid[0].usUsage=0x02;			/* Mouse */
  rid[0].dwFlags=RIDEV_INPUTSINK|RIDEV_DEVNOTIFY;
  rid[0].hwndTarget=wnd;
  rid[1]=rid[0];
  rid[1].usUsage=0x06;			/* Keyboard */
  if(!RegisterRawInputDevices(rid,2,sizeof(RAWINPUTDEVICE)))
  {
    cwirc_usbkey_close();
    snprintf(errmsg,sizeof(errmsg),"cannot register for raw input (error "
	"%lu)",GetLastError());
    return(errmsg);
  }

  return(NULL);
}



int cwirc_usbkey_read(T_BOOL *button0,T_BOOL *button1)
{
  MSG msg;

  if(wnd==NULL)
  {
    *button0=*button1=0;
    return(-1);
  }

  while(PeekMessageW(&msg,wnd,0,0,PM_REMOVE))
    DispatchMessageW(&msg);

  *button0=left || lctrl;
  *button1=right || middle || rctrl;
  return(0);
}



void cwirc_usbkey_close(void)
{
  RAWINPUTDEVICE rid[2];

  if(wnd!=NULL)
  {
    memset(rid,0,sizeof(rid));
    rid[0].usUsagePage=rid[1].usUsagePage=0x01;
    rid[0].usUsage=0x02;
    rid[1].usUsage=0x06;
    rid[0].dwFlags=rid[1].dwFlags=RIDEV_REMOVE;
    RegisterRawInputDevices(rid,2,sizeof(RAWINPUTDEVICE));
    DestroyWindow(wnd);
    wnd=NULL;
  }
  nb_devices=0;
  left=right=middle=lctrl=rctrl=0;
}



void cwirc_usbkey_list(void (*cb)(const char *spec,const char *name,void *ud),
	void *ud)
{
  RAWINPUTDEVICELIST *list;
  char path[1024],name[256],id[16],seen[MAX_DEVICES*4][10];
  const char *v,*p;
  int nb_seen=0,j;
  UINT n=0,i;

  if(GetRawInputDeviceList(NULL,&n,sizeof(RAWINPUTDEVICELIST))==(UINT)-1 ||
	!n || (list=malloc(n*sizeof(RAWINPUTDEVICELIST)))==NULL)
    return;
  if((n=GetRawInputDeviceList(list,&n,sizeof(RAWINPUTDEVICELIST)))!=(UINT)-1)
    for(i=0;i<n;i++)
    {
      if((list[i].dwType!=RIM_TYPEMOUSE && list[i].dwType!=RIM_TYPEKEYBOARD) ||
	device_path(list[i].hDevice,path,sizeof(path)))
        continue;
      if((v=strstr(path,"VID_"))==NULL && (v=strstr(path,"vid_"))==NULL)
        continue;
      if((p=strstr(path,"PID_"))==NULL && (p=strstr(path,"pid_"))==NULL)
        continue;
      snprintf(id,sizeof(id),"%.4s:%.4s",v+4,p+4);
      _strlwr(id);
      for(j=0;j<nb_seen && strcmp(seen[j],id);j++);
      if(j<nb_seen || nb_seen>=MAX_DEVICES*4)
        continue;			/* One entry per USB device */
      strcpy(seen[nb_seen++],id);
      product_name(list[i].hDevice,name,sizeof(name));
      cb(id,name[0]?name:"(unnamed)",ud);
    }
  free(list);
}
