/* CWirc - X-Chat plugin for sending and receiving raw morse code over IRC
   (c) Pierre-Philippe Coupard - 18/06/2003
   Changed by Steve Thielemann KX4XD - 2026 : HexChat, Windows, mIRC/AdiIRC, USB keyers
   (the changes since CWirc 2.0.0 are in the git history)

   Graphical user interface, native Windows version. Same panel as the GTK
   one (posix/gui_gtk.c) : keep the two in step.

   This program is distributed under the terms of the GNU General Public License
   See the COPYING file for details
*/
#ifndef _USE_MATH_DEFINES
#define _USE_MATH_DEFINES
#endif
#include <windows.h>
#include <commctrl.h>
#include <mmsystem.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include <math.h>

#include "types.h"
#include "gui.h"
#include "common.h"
#include "cwirc.h"
#include "rcfile.h"
#include "grid.h"
#include "cwio.h"
#include "cwdecoder.h"
#include "extension.h"
#include "keyer.h"
#include "ipc.h"
#include "platform.h"
#include "iodev.h"
#include "xpm.h"
#include "smeter.xpm"
#include "sidetone.xpm"
#include "straightkey.xpm"
#include "iambickey.xpm"



/* Definitions */
#define SMETER_NEEDLE_RANGE	83	/* degrees */
#define SMETER_ARC_DOWN_OFFSET	14	/* Pixels */

/* Control ids */
enum
{
  ID_TAB=100,
  ID_PRESET,ID_CHANNEL,ID_RXPITCH,ID_TXPITCH,ID_SQUELCH,ID_VOLUME,
  ID_STRAIGHT,ID_IAMBIC,ID_WPM,ID_DECODER_TEXT,ID_DECODER_RESET,ID_LANGUAGE,
  ID_MODEA,ID_MODEB,ID_DITMEMORY,ID_DAHMEMORY,ID_MIDELEMENTMODEB,
  ID_AUTOCHARSPACING,ID_AUTOWORDSPACING,ID_INVERTPADDLES,ID_DITWEIGHT,
  ID_SIMULATE_QRN,ID_QRNLEVEL,ID_SIMULATE_SIGNAL_STRENGTH,
  ID_SIMULATE_SPORADICE,ID_DEFAULT_SIGNAL_STRENGTH,
  ID_REPLY_TO_CTCP,ID_GIVE_CALLSIGN,ID_GIVE_GRIDSQUARE,ID_GIVE_CWCHANNEL,
  ID_SEND_CALLSIGN,ID_SEND_GRIDSQUARE,ID_CALLSIGN,ID_GRIDSQUARE,
  ID_PERSONAL_INFO_SAVE,
  ID_MOUSEINPUT,ID_KEYINPUT,ID_BOTHINPUT,ID_SNDDEVOUTPUT,ID_SOUNDEROUTPUT,
  ID_BOTHOUTPUT,ID_CWSOUND_BEEPS,ID_CWSOUND_CLICKS,ID_DEBOUNCE,
  ID_RECV_BUFFERING,ID_SNDDEV,ID_SERIALDEV,ID_IO_CONFIG_SAVE,
  ID_USBKEY,ID_USBKEYDEV,
  ID_EXTENSION0=300
};

/* Zones : groups of controls that are enabled or disabled together. A
   control is enabled only if all the zones it belongs to are (like GTK's
   sensitivity, which is inherited from the containers) */
enum
{
  Z_IAMBIC_KEYER=1<<0,		/* "Keyer" frame on the main page */
  Z_KEYER_SETTINGS=1<<1,	/* The whole "Keyer settings" page */
  Z_KEYER_OPTIONS=1<<2,		/* Its "Options" frame */
  Z_MIDELEMENTMODEB=1<<3,
  Z_AUTOWORDSPACING=1<<4,
  Z_CWSOUND=1<<5,
  Z_DEBOUNCE=1<<6,
  Z_SOUND_DEVICE=1<<7,
  Z_SERIAL_DEVICE=1<<8,
  Z_CTCP_PARAMS=1<<9,
  Z_CALLSIGN=1<<10,
  Z_PROPAG_SIM=1<<11,
  Z_SPORADICE=1<<12,
  Z_DEFAULT_SIGNAL=1<<13,
  Z_USBKEY_DEVICE=1<<14
};

#define MAX_CONTROLS	160
#define MAX_PAGES	8

#define PAGE_W		848	/* Page size, in 96 dpi pixels */
#define PAGE_H		136



/* Global variables */
static HINSTANCE hinst;
static HWND wd;
static HWND tab;
static HWND pages[MAX_PAGES];
static int nb_pages;
static HWND building_page;
static unsigned building_zones;
static HFONT font,title_font,subtitle_font;
static int dpi=96;
static struct
{
  HWND hwnd;
  unsigned zones;
} controls[MAX_CONTROLS];
static int nb_controls;
static unsigned zones_enabled=~0u;
static T_BOOL building=1;
static int popup_open=0;

static HWND smeter_wdg;
static HWND morsekey_wdg;
static HWND channel_spinner;
static HWND decoder_text_entry;
static HWND decoder_wpm_button;
static HWND snddev_entry;
static HWND serialdev_entry;
static HWND usbkeydev_entry;
static HWND callsign_entry;
static HWND gridsquare_entry;
static HWND propag_sim_frame;
static HBITMAP smeter_bg,sidetone_bg,straightkey_bg,iambickey_bg;
static int smeter_width,smeter_height;
static int morsekey_width,morsekey_height;
static T_U8 needle_x1[101],needle_y1[101],needle_x2[101],needle_y2[101];
static int signal_strength_prev=0;
static int signal_strength=0;

static T_BOOL local_do_mouse_input;
static T_BOOL local_do_key_input;
static T_BOOL local_do_usbkey_input;
static T_BOOL local_do_snddev_output;
static T_BOOL local_do_sounder_output;
static int local_cwsound;
static int local_debounce;
static int local_recv_buffering;
static T_BOOL local_send_callsign_with_cw;
static T_BOOL local_send_gridsquare_with_cw;
static T_BOOL local_reply_to_ctcp;
static T_BOOL local_give_callsign_in_ctcp_reply;
static T_BOOL local_give_gridsquare_in_ctcp_reply;
static T_BOOL local_give_cwchannel_in_ctcp_reply;
static int extension_shmid;



/* Prototypes */
static LRESULT CALLBACK main_proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp);
static LRESULT CALLBACK page_proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp);
static LRESULT CALLBACK smeter_proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp);
static LRESULT CALLBACK morsekey_proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp);
static void build_pages(void);
static void layout(void);
static void command(int id,int code,HWND ctl);
static void scrolled(HWND ctl);
static void timeout(void);
static void error_popup(const char *message);
static void calculate_smeter_needle_coordinates(int value,T_U8 *x1,T_U8 *y1,
	T_U8 *x2,T_U8 *y2);
static HBITMAP cwirc_xpm_to_bitmap(char **xpm,COLORREF transparent,
	int *width,int *height);



/* ---- Helpers ---- */

static int S(int v)
{
  return(MulDiv(v,dpi,96));
}



static wchar_t *widen(const char *s,wchar_t *buf,int size)
{
  if(!MultiByteToWideChar(CP_UTF8,0,s,-1,buf,size))
    buf[0]=0;
  return(buf);
}



static void set_text(HWND hwnd,const char *s)
{
  wchar_t buf[1024];

  SetWindowTextW(hwnd,widen(s,buf,1024));
}



static void get_text(HWND hwnd,char *dst,int size)
{
  wchar_t buf[1024];

  GetWindowTextW(hwnd,buf,1024);
  if(!WideCharToMultiByte(CP_UTF8,0,buf,-1,dst,size,NULL,NULL))
    dst[size-1]=0;
}



/* Create a control on the page being built. Coordinates in 96 dpi pixels */
static HWND mk(const wchar_t *cls,const char *text,DWORD style,DWORD exstyle,
	int x,int y,int w,int h,int id)
{
  wchar_t wtext[512];
  HWND hwnd;

  hwnd=CreateWindowExW(exstyle,cls,widen(text?text:"",wtext,512),
	WS_CHILD|WS_VISIBLE|style,S(x),S(y),S(w),S(h),building_page,
	(HMENU)(INT_PTR)id,hinst,NULL);
  SendMessageW(hwnd,WM_SETFONT,(WPARAM)font,FALSE);
  if(nb_controls<MAX_CONTROLS)
  {
    controls[nb_controls].hwnd=hwnd;
    controls[nb_controls].zones=building_zones;
    nb_controls++;
  }
  return(hwnd);
}



static HWND group(const char *text,int x,int y,int w,int h)
{
  return(mk(WC_BUTTONW,text,BS_GROUPBOX,0,x,y,w,h,0));
}



static HWND label(const char *text,int x,int y,int w,int h)
{
  return(mk(WC_STATICW,text,SS_LEFT|SS_NOPREFIX,0,x,y+3,w,h,0));
}



static HWND check(int id,const char *text,T_BOOL on,int x,int y,int w)
{
  HWND hwnd=mk(WC_BUTTONW,text,BS_AUTOCHECKBOX|WS_TABSTOP|WS_GROUP,0,x,y,w,
	20,id);

  SendMessageW(hwnd,BM_SETCHECK,on?BST_CHECKED:BST_UNCHECKED,0);
  return(hwnd);
}



static HWND radio(int id,const char *text,T_BOOL on,T_BOOL first,int x,int y,
	int w)
{
  HWND hwnd=mk(WC_BUTTONW,text,BS_AUTORADIOBUTTON|(first?WS_GROUP|WS_TABSTOP:0),
	0,x,y,w,20,id);

  SendMessageW(hwnd,BM_SETCHECK,on?BST_CHECKED:BST_UNCHECKED,0);
  return(hwnd);
}



static HWND button(int id,const char *text,int x,int y,int w,int h)
{
  return(mk(WC_BUTTONW,text,BS_PUSHBUTTON|WS_TABSTOP|WS_GROUP,0,x,y,w,h,id));
}



static HWND trackbar(int id,int min,int max,int val,int x,int y,int w)
{
  HWND hwnd=mk(TRACKBAR_CLASSW,NULL,TBS_HORZ|TBS_NOTICKS|WS_TABSTOP|WS_GROUP,0,
	x,y,w,24,id);

  SendMessageW(hwnd,TBM_SETRANGEMIN,FALSE,min);
  SendMessageW(hwnd,TBM_SETRANGEMAX,FALSE,max);
  SendMessageW(hwnd,TBM_SETLINESIZE,0,1);
  SendMessageW(hwnd,TBM_SETPAGESIZE,0,5);
  SendMessageW(hwnd,TBM_SETPOS,TRUE,val);
  return(hwnd);
}



/* A number entry with up/down arrows. Return the edit control */
static HWND spinner(int id,int min,int max,int val,int step,T_BOOL wrap,int x,
	int y,int w)
{
  HWND edit,ud;
  UDACCEL accel={0,1};

  edit=mk(WC_EDITW,NULL,ES_NUMBER|ES_LEFT|ES_AUTOHSCROLL|WS_TABSTOP|WS_GROUP,
	WS_EX_CLIENTEDGE,x,y,w,22,id);
  ud=mk(UPDOWN_CLASSW,NULL,UDS_SETBUDDYINT|UDS_ALIGNRIGHT|UDS_ARROWKEYS|
	UDS_NOTHOUSANDS|UDS_AUTOBUDDY|(wrap?UDS_WRAP:0),0,0,0,0,0,0);
  SendMessageW(ud,UDM_SETRANGE32,min,max);
  SendMessageW(ud,UDM_SETPOS32,0,val);
  accel.nInc=step;
  SendMessageW(ud,UDM_SETACCEL,1,(LPARAM)&accel);
  SetPropW(edit,L"cwirc_ud",ud);
  return(edit);
}



/* Current value of a spinner. Return 0 if the text isn't a valid value */
static int spinner_value(HWND edit,int *val)
{
  HWND ud=(HWND)GetPropW(edit,L"cwirc_ud");
  BOOL err=TRUE;
  int v;

  if(ud==NULL)
    return(0);
  v=(int)SendMessageW(ud,UDM_GETPOS32,0,(LPARAM)&err);
  if(err)
    return(0);
  *val=v;
  return(1);
}



static void set_spinner(HWND edit,int val)
{
  HWND ud=(HWND)GetPropW(edit,L"cwirc_ud");

  if(ud!=NULL)
    SendMessageW(ud,UDM_SETPOS32,0,val);
}



static HWND combo(int id,T_BOOL editable,int x,int y,int w)
{
  return(mk(WC_COMBOBOXW,NULL,(editable?CBS_DROPDOWN|CBS_AUTOHSCROLL:
	CBS_DROPDOWNLIST)|WS_VSCROLL|WS_TABSTOP|WS_GROUP,0,x,y,w,200,id));
}



static void combo_add(HWND hwnd,const char *text)
{
  wchar_t buf[512];

  SendMessageW(hwnd,CB_ADDSTRING,0,(LPARAM)widen(text,buf,512));
}



static T_BOOL is_checked(HWND hwnd)
{
  return(SendMessageW(hwnd,BM_GETCHECK,0,0)==BST_CHECKED);
}



/* Enable or disable a zone, and update the controls accordingly */
static void set_zone(unsigned zone,T_BOOL on)
{
  int i;

  if(on)
    zones_enabled|=zone;
  else
    zones_enabled&=~zone;

  for(i=0;i<nb_controls;i++)
    if(controls[i].zones)
      EnableWindow(controls[i].hwnd,
	(controls[i].zones & zones_enabled)==controls[i].zones);
}



/* Start a new notebook page */
static void new_page(const char *title)
{
  wchar_t wtitle[128];
  TCITEMW item;

  if(nb_pages>=MAX_PAGES)
    return;

  item.mask=TCIF_TEXT;
  item.pszText=widen(title,wtitle,128);
  SendMessageW(tab,TCM_INSERTITEMW,nb_pages,(LPARAM)&item);

  /* Positioned by layout() */
  pages[nb_pages]=CreateWindowExW(WS_EX_CONTROLPARENT,L"CWircPage",L"",
	WS_CHILD|WS_CLIPSIBLINGS|(nb_pages?0:WS_VISIBLE),0,0,S(PAGE_W),
	S(PAGE_H),wd,NULL,hinst,NULL);
  building_page=pages[nb_pages];
  building_zones=0;
  nb_pages++;
}



/* ---- User interface ---- */

/* The function is passed the id of the extension API's shared memory block,
   to pass to an extension program. */
int cwirc_ui(int ext_shmid)
{
  INITCOMMONCONTROLSEX icc;
  NONCLIENTMETRICSW ncm;
  WNDCLASSEXW wc;
  LOGFONTW lf;
  MSG msg;
  HDC hdc;
  int i;

  extension_shmid=ext_shmid;
  hinst=GetModuleHandleW(NULL);

  /* Find out the list of available CWirc extensions */
  get_available_cwirc_extensions();

  /* Save some internal values locally, so we can control when they change */
  local_do_mouse_input=sharedmem->do_mouse_input;
  local_do_key_input=sharedmem->do_key_input;
  local_do_usbkey_input=sharedmem->do_usbkey_input;
  local_do_snddev_output=sharedmem->do_snddev_output;
  local_do_sounder_output=sharedmem->do_sounder_output;
  local_cwsound=sharedmem->cwsound;
  local_debounce=sharedmem->debounce;
  local_recv_buffering=sharedmem->recv_buffering;
  local_send_callsign_with_cw=sharedmem->send_callsign_with_cw;
  local_send_gridsquare_with_cw=sharedmem->send_gridsquare_with_cw;
  local_reply_to_ctcp=sharedmem->reply_to_ctcp;
  local_give_callsign_in_ctcp_reply=sharedmem->give_callsign_in_ctcp_reply;
  local_give_gridsquare_in_ctcp_reply=sharedmem->give_gridsquare_in_ctcp_reply;
  local_give_cwchannel_in_ctcp_reply=sharedmem->give_cwchannel_in_ctcp_reply;

  icc.dwSize=sizeof(icc);
  icc.dwICC=ICC_TAB_CLASSES|ICC_BAR_CLASSES|ICC_UPDOWN_CLASS|
	ICC_STANDARD_CLASSES;
  InitCommonControlsEx(&icc);

  /* Screen resolution and the system's dialog font */
  hdc=GetDC(NULL);
  dpi=GetDeviceCaps(hdc,LOGPIXELSY);
  ReleaseDC(NULL,hdc);
  ncm.cbSize=sizeof(ncm);
  SystemParametersInfoW(SPI_GETNONCLIENTMETRICS,sizeof(ncm),&ncm,0);
  font=CreateFontIndirectW(&ncm.lfMessageFont);
  lf=ncm.lfMessageFont;
  lf.lfHeight=lf.lfHeight*9/5;
  lf.lfWeight=FW_BOLD;
  title_font=CreateFontIndirectW(&lf);
  lf=ncm.lfMessageFont;
  lf.lfHeight=lf.lfHeight*4/3;
  subtitle_font=CreateFontIndirectW(&lf);

  /* The images */
  smeter_bg=cwirc_xpm_to_bitmap(smeter_xpm,GetSysColor(COLOR_BTNFACE),
	&smeter_width,&smeter_height);
  sidetone_bg=cwirc_xpm_to_bitmap(sidetone_xpm,GetSysColor(COLOR_BTNFACE),
	&smeter_width,&smeter_height);
  straightkey_bg=cwirc_xpm_to_bitmap(straightkey_xpm,GetSysColor(COLOR_BTNFACE),
	&morsekey_width,&morsekey_height);
  iambickey_bg=cwirc_xpm_to_bitmap(iambickey_xpm,GetSysColor(COLOR_BTNFACE),
	&morsekey_width,&morsekey_height);
  for(i=0;i<=100;i++)
    calculate_smeter_needle_coordinates(i,&needle_x1[i],&needle_y1[i],
	&needle_x2[i],&needle_y2[i]);

  /* Window classes */
  memset(&wc,0,sizeof(wc));
  wc.cbSize=sizeof(wc);
  wc.hInstance=hinst;
  wc.hCursor=LoadCursorW(NULL,(LPCWSTR)IDC_ARROW);
  wc.hbrBackground=(HBRUSH)(COLOR_BTNFACE+1);

  wc.lpfnWndProc=main_proc;
  wc.lpszClassName=L"CWircPanel";
  wc.hIcon=LoadIconW(hinst,MAKEINTRESOURCEW(1));
  if(wc.hIcon==NULL)
    wc.hIcon=LoadIconW(NULL,(LPCWSTR)IDI_APPLICATION);
  RegisterClassExW(&wc);
  wc.hIcon=NULL;

  wc.lpfnWndProc=page_proc;
  wc.lpszClassName=L"CWircPage";
  RegisterClassExW(&wc);

  wc.lpfnWndProc=smeter_proc;
  wc.lpszClassName=L"CWircSMeter";
  wc.hCursor=LoadCursorW(NULL,(LPCWSTR)IDC_HAND);
  RegisterClassExW(&wc);

  wc.lpfnWndProc=morsekey_proc;
  wc.lpszClassName=L"CWircKey";
  RegisterClassExW(&wc);

  /* The main window and the tab control ; they're sized in layout() once
     the pages exist */
  wd=CreateWindowExW(WS_EX_CONTROLPARENT,L"CWircPanel",L"CWirc",
	WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX|WS_CLIPCHILDREN,
	CW_USEDEFAULT,CW_USEDEFAULT,S(PAGE_W+40),S(PAGE_H+80),NULL,NULL,hinst,
	NULL);
  tab=CreateWindowExW(0,WC_TABCONTROLW,L"",WS_CHILD|WS_VISIBLE|WS_CLIPSIBLINGS|
	WS_TABSTOP,S(6),S(6),S(PAGE_W+12),S(PAGE_H+40),wd,(HMENU)ID_TAB,hinst,
	NULL);
  SendMessageW(tab,WM_SETFONT,(WPARAM)font,FALSE);

  build_pages();
  layout();
  building=0;

  ShowWindow(wd,SW_SHOWNORMAL);
  UpdateWindow(wd);
  SetForegroundWindow(wd);

  /* Add the periodic timeout */
  SetTimer(wd,1,20,NULL);

  /* Main loop */
  while(GetMessageW(&msg,NULL,0,0)>0)
  {
    if(IsDialogMessageW(wd,&msg))
      continue;
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }

  /* Save the current settings in the configuration file */
  cwirc_save_rcfile(cwirc_rcfile_path());

  DeleteObject(smeter_bg);
  DeleteObject(sidetone_bg);
  DeleteObject(straightkey_bg);
  DeleteObject(iambickey_bg);
  DeleteObject(font);
  DeleteObject(title_font);
  DeleteObject(subtitle_font);

  return(0);
}



/* Fill the sound device list with the system's output devices */
static void list_sound_devices(HWND cb)
{
  WAVEOUTCAPSW caps;
  char name[MAXPNAMELEN*3];
  UINT i,n;

  combo_add(cb,"default");
  n=waveOutGetNumDevs();
  for(i=0;i<n;i++)
    if(waveOutGetDevCapsW(i,&caps,sizeof(caps))==MMSYSERR_NOERROR)
    {
      WideCharToMultiByte(CP_UTF8,0,caps.szPname,-1,name,sizeof(name),NULL,
	NULL);
      combo_add(cb,name);
    }
}



/* Fill the serial device list with the system's COM ports */
/* Add a USB device to the USB keyer device list */
static void add_usbkey_device(const char *spec,const char *name,void *cb)
{
  char buf[300];

  snprintf(buf,sizeof(buf),"%s %s",spec,name);
  combo_add((HWND)cb,buf);
}



static void list_serial_devices(HWND cb)
{
  HKEY key;
  wchar_t name[256],data[256];
  DWORD i,nlen,dlen,type;

  if(RegOpenKeyExW(HKEY_LOCAL_MACHINE,L"HARDWARE\\DEVICEMAP\\SERIALCOMM",0,
	KEY_READ,&key)!=ERROR_SUCCESS)
    return;
  for(i=0;;i++)
  {
    nlen=256;
    dlen=sizeof(data)-sizeof(wchar_t);
    if(RegEnumValueW(key,i,name,&nlen,NULL,&type,(BYTE *)data,&dlen)!=
	ERROR_SUCCESS)
      break;
    if(type==REG_SZ)
    {
      data[dlen/sizeof(wchar_t)]=0;
      SendMessageW(cb,CB_ADDSTRING,0,(LPARAM)data);
    }
  }
  RegCloseKey(key);
}



/* Create all the notebook pages */
static void build_pages(void)
{
  char buf[64];
  HWND hwnd;
  int i;

  /* ---- Main ---- */
  new_page("Main");

  smeter_wdg=mk(L"CWircSMeter",NULL,0,WS_EX_CLIENTEDGE,8,8,
	smeter_width+4,smeter_height+4,0);

  group("Channel",180,2,100,96);
  hwnd=combo(ID_PRESET,0,190,24,80);
  for(i=0;i<5;i++)
  {
    sprintf(buf,"PR %d",i+1);
    combo_add(hwnd,buf);
  }
  SendMessageW(hwnd,CB_SETCURSEL,sharedmem->currcwchannel,0);
  channel_spinner=spinner(ID_CHANNEL,0,3999,
	sharedmem->cwchannel[sharedmem->currcwchannel],1,1,190,62,80);

  group(NULL,288,2,196,96);
  for(i=0;i<4;i++)
  {
    trackbar(ID_RXPITCH+i,i<2?-50:0,i<2?50:100,i==0?sharedmem->cwrxpitch:
	i==1?sharedmem->cwtxpitch:i==2?sharedmem->squelch:sharedmem->volume,
	294,12+i*21,112);
    label(i==0?"RX pitch":i==1?"TX pitch":i==2?"Squelch":"AF gain",
	410,12+i*21,70,18);
  }

  group("Key",492,2,84,96);
  radio(ID_STRAIGHT,"straight",!sharedmem->doiambic,1,502,30,70);
  radio(ID_IAMBIC,"iambic",sharedmem->doiambic,0,502,54,70);

  building_zones=Z_IAMBIC_KEYER;
  group("Keyer",584,2,84,96);
  label("WPM",596,30,60,18);
  spinner(ID_WPM,1,60,sharedmem->wpm,1,0,596,50,62);
  building_zones=0;

  morsekey_wdg=mk(L"CWircKey",NULL,0,WS_EX_CLIENTEDGE,676,8,
	morsekey_width+4,morsekey_height+4,0);

  decoder_text_entry=mk(WC_EDITW,NULL,ES_READONLY|ES_AUTOHSCROLL|WS_TABSTOP|
	WS_GROUP,WS_EX_CLIENTEDGE,8,106,566,24,ID_DECODER_TEXT);
  decoder_wpm_button=button(ID_DECODER_RESET,"? WPM",578,105,90,26);
  hwnd=combo(ID_LANGUAGE,0,676,106,164);
  for(i=0;i<NB_CW_CODE_SETS;i++)
    combo_add(hwnd,cwirc_cw_table[i].lang_menu_entry);
  SendMessageW(hwnd,CB_SETCURSEL,sharedmem->cwcodeset,0);

  /* ---- Keyer settings ---- */
  new_page("Keyer settings");
  building_zones=Z_KEYER_SETTINGS;

  group("Iambic mode",8,4,120,116);
  radio(ID_MODEA,"mode-A",sharedmem->iambicmode==0,1,20,36,100);
  radio(ID_MODEB,"mode-B",sharedmem->iambicmode==1,0,20,62,100);

  group("Memory",136,4,130,116);
  check(ID_DITMEMORY,"dit memory",sharedmem->do_ditmemory,148,36,110);
  check(ID_DAHMEMORY,"dah memory",sharedmem->do_dahmemory,148,62,110);

  building_zones=Z_KEYER_SETTINGS|Z_KEYER_OPTIONS;
  group("Options",274,4,230,116);
  building_zones=Z_KEYER_SETTINGS|Z_KEYER_OPTIONS|Z_MIDELEMENTMODEB;
  check(ID_MIDELEMENTMODEB,"mid-element mode-B",sharedmem->do_midelementmodeB,
	286,24,210);
  building_zones=Z_KEYER_SETTINGS|Z_KEYER_OPTIONS;
  check(ID_AUTOCHARSPACING,"auto character spacing",
	sharedmem->do_autocharspacing,286,46,210);
  building_zones=Z_KEYER_SETTINGS|Z_KEYER_OPTIONS|Z_AUTOWORDSPACING;
  check(ID_AUTOWORDSPACING,"auto word spacing",sharedmem->do_autowordspacing,
	286,68,210);
  building_zones=Z_KEYER_SETTINGS|Z_KEYER_OPTIONS;
  check(ID_INVERTPADDLES,"invert paddles",sharedmem->invertpaddles,286,90,210);

  building_zones=Z_KEYER_SETTINGS;
  label("Dit weight (%)",520,36,110,18);
  spinner(ID_DITWEIGHT,15,85,sharedmem->dit_weight,1,0,520,56,70);
  building_zones=0;

  /* ---- Extensions, if there are any ---- */
  if(cwirc_extensions[0][0])
  {
    new_page("Extensions");
    group("Available extensions",8,4,832,116);
    for(i=0;i<MAX_CWIRC_EXTENSIONS && cwirc_extensions[i][0];i++)
      button(ID_EXTENSION0+i,cwirc_extensions[i],20+(i%6)*136,
	30+(i/6)*40,126,28);
  }

  /* ---- Simulation ---- */
  new_page("Simulation");

  group("QRN simulation",8,4,260,116);
  check(ID_SIMULATE_QRN,"simulate QRN",sharedmem->simulate_qrn,20,30,230);
  trackbar(ID_QRNLEVEL,0,100,sharedmem->qrnlevel,20,62,130);
  label("QRN level",156,62,100,18);

  building_zones=Z_PROPAG_SIM;
  propag_sim_frame=group(sharedmem->gridsquare[0]?"Propagation simulation":
	"Propagation simulation [needs the grid square to be set]",
	276,4,564,116);
  check(ID_SIMULATE_SIGNAL_STRENGTH,
	"simulate signal strength for signals with grid squares",
	sharedmem->simulate_signal_strength,288,28,540);
  building_zones=Z_PROPAG_SIM|Z_SPORADICE;
  check(ID_SIMULATE_SPORADICE,"simulate sporadic-E for weak signals",
	sharedmem->simulate_sporadicE,288,54,540);
  building_zones=Z_PROPAG_SIM|Z_DEFAULT_SIGNAL;
  trackbar(ID_DEFAULT_SIGNAL_STRENGTH,0,100,sharedmem->default_signal_strength,
	288,84,130);
  label("default signal strength for signals without grid squares",
	424,84,400,18);
  building_zones=0;

  /* ---- Personal info ---- */
  new_page("Personal info");

  group("CTCP",8,4,260,116);
  check(ID_REPLY_TO_CTCP,"reply to CTCP CWIRC queries",local_reply_to_ctcp,
	20,24,240);
  building_zones=Z_CTCP_PARAMS;
  check(ID_GIVE_CALLSIGN,"send callsign in CTCP reply",
	local_give_callsign_in_ctcp_reply,36,48,224);
  check(ID_GIVE_GRIDSQUARE,"send grid square in CTCP reply",
	local_give_gridsquare_in_ctcp_reply,36,70,224);
  check(ID_GIVE_CWCHANNEL,"send current channel in CTCP reply",
	local_give_cwchannel_in_ctcp_reply,36,92,224);
  building_zones=0;

  group("Additional info in signal",276,4,200,116);
  check(ID_SEND_CALLSIGN,"send callsign with CW",local_send_callsign_with_cw,
	288,40,180);
  check(ID_SEND_GRIDSQUARE,"send grid square with CW",
	local_send_gridsquare_with_cw,288,66,180);

  building_zones=Z_CALLSIGN;
  label("Callsign",492,12,130,18);
  callsign_entry=mk(WC_EDITW,sharedmem->callsign,ES_AUTOHSCROLL|ES_UPPERCASE|
	WS_TABSTOP|WS_GROUP,WS_EX_CLIENTEDGE,492,32,130,22,ID_CALLSIGN);
  SendMessageW(callsign_entry,EM_SETLIMITTEXT,MAX_NICK_SIZE-1,0);
  building_zones=0;
  label("Grid square",492,64,130,18);
  gridsquare_entry=mk(WC_EDITW,sharedmem->gridsquare,ES_AUTOHSCROLL|
	ES_UPPERCASE|WS_TABSTOP|WS_GROUP,WS_EX_CLIENTEDGE,492,84,130,22,
	ID_GRIDSQUARE);
  SendMessageW(gridsquare_entry,EM_SETLIMITTEXT,MAX_GRIDSQUARE_SIZE-1,0);

  button(ID_PERSONAL_INFO_SAVE,"Change/Save",644,48,110,28);

  /* ---- I/O configuration ---- */
  new_page("I/O configuration");

  group("CW input",8,4,100,116);
  radio(ID_MOUSEINPUT,"mouse",local_do_mouse_input && !local_do_key_input,1,
	18,30,84);
  radio(ID_KEYINPUT,"real key",!local_do_mouse_input && local_do_key_input,0,
	18,54,84);
  radio(ID_BOTHINPUT,"both",local_do_mouse_input && local_do_key_input,0,
	18,78,84);

  group("CW output",116,4,110,116);
  radio(ID_SNDDEVOUTPUT,"soundcard",local_do_snddev_output &&
	!local_do_sounder_output,1,126,30,94);
  radio(ID_SOUNDEROUTPUT,"sounder",!local_do_snddev_output &&
	local_do_sounder_output,0,126,54,94);
  radio(ID_BOTHOUTPUT,"both",local_do_snddev_output && local_do_sounder_output,
	0,126,78,94);

  building_zones=Z_CWSOUND;
  group("CW sound",234,4,124,116);
  radio(ID_CWSOUND_BEEPS,"beeps",local_cwsound==0,1,244,30,108);
  radio(ID_CWSOUND_CLICKS,"sounder clicks",local_cwsound==1,0,244,54,108);

  building_zones=Z_DEBOUNCE;
  label("Key debounce",370,12,100,18);
  spinner(ID_DEBOUNCE,1,15,local_debounce,1,0,370,32,70);
  building_zones=0;
  label("Recv buffering",370,64,100,18);
  spinner(ID_RECV_BUFFERING,100,3000,local_recv_buffering,100,0,370,84,80);

  building_zones=Z_SOUND_DEVICE;
  label("Sound device",466,12,180,18);
  snddev_entry=combo(ID_SNDDEV,1,466,32,180);
  SendMessageW(snddev_entry,CB_LIMITTEXT,FILENAME_MAX-1,0);
  list_sound_devices(snddev_entry);
  set_text(snddev_entry,sharedmem->snddev);
  building_zones=Z_SERIAL_DEVICE;
  label("Serial device",466,64,180,18);
  serialdev_entry=combo(ID_SERIALDEV,1,466,84,180);
  SendMessageW(serialdev_entry,CB_LIMITTEXT,FILENAME_MAX-1,0);
  list_serial_devices(serialdev_entry);
  set_text(serialdev_entry,sharedmem->serialdev);
  building_zones=0;

  check(ID_USBKEY,"USB keyer",local_do_usbkey_input,656,12,180);
  building_zones=Z_USBKEY_DEVICE;
  usbkeydev_entry=combo(ID_USBKEYDEV,1,656,32,184);
  SendMessageW(usbkeydev_entry,CB_LIMITTEXT,FILENAME_MAX-1,0);
  SendMessageW(usbkeydev_entry,CB_SETDROPPEDWIDTH,S(320),0);
  cwirc_usbkey_list(add_usbkey_device,usbkeydev_entry);
  set_text(usbkeydev_entry,sharedmem->usbkeydev);
  building_zones=0;

  button(ID_IO_CONFIG_SAVE,"Change/Save",730,80,110,28);

  /* ---- About ---- */
  new_page("About");
  label("CWirc - IRC Morse code chat application\n"
	"Version: " VERSION " (Windows)\n"
	"(c) Pierre-Philippe Coupard F8EJF <pcoupard@skynet.be>\n"
	"2.1.0 : Steve Thielemann KX4XD\n\n"
	"This program is distributed under the terms of the GNU "
	"General Public License",16,16,500,130);
  hwnd=label("CWirc " VERSION,560,24,260,36);
  SendMessageW(hwnd,WM_SETFONT,(WPARAM)title_font,FALSE);
  hwnd=label("by F8EJF",560,64,260,26);
  SendMessageW(hwnd,WM_SETFONT,(WPARAM)subtitle_font,FALSE);

  /* Initial zone states */
  zones_enabled=~0u;
  set_zone(Z_IAMBIC_KEYER,sharedmem->doiambic);
  set_zone(Z_KEYER_SETTINGS,sharedmem->doiambic);
  set_zone(Z_KEYER_OPTIONS,local_do_snddev_output);
  set_zone(Z_MIDELEMENTMODEB,sharedmem->iambicmode==1);
  set_zone(Z_AUTOWORDSPACING,sharedmem->do_autocharspacing);
  set_zone(Z_CWSOUND,local_do_snddev_output);
  set_zone(Z_DEBOUNCE,local_do_key_input);
  set_zone(Z_SOUND_DEVICE,local_do_snddev_output);
  set_zone(Z_SERIAL_DEVICE,local_do_key_input || local_do_sounder_output);
  set_zone(Z_USBKEY_DEVICE,local_do_usbkey_input);
  set_zone(Z_CTCP_PARAMS,local_reply_to_ctcp);
  set_zone(Z_CALLSIGN,local_send_callsign_with_cw ||
	local_give_callsign_in_ctcp_reply);
  set_zone(Z_PROPAG_SIM,sharedmem->gridsquare[0]!=0);
  set_zone(Z_SPORADICE,sharedmem->simulate_signal_strength);
  set_zone(Z_DEFAULT_SIGNAL,sharedmem->simulate_signal_strength);
}



/* Size the tab control to hold PAGE_W x PAGE_H pages, the window around it,
   and put the pages over the tab control's display area */
static void layout(void)
{
  RECT rc;
  int i;

  rc.left=0;
  rc.top=0;
  rc.right=S(PAGE_W);
  rc.bottom=S(PAGE_H);
  SendMessageW(tab,TCM_ADJUSTRECT,TRUE,(LPARAM)&rc);
  SetWindowPos(tab,NULL,S(6),S(6),rc.right-rc.left,rc.bottom-rc.top,
	SWP_NOZORDER);

  rc.right=rc.right-rc.left+S(12);
  rc.bottom=rc.bottom-rc.top+S(12);
  rc.left=0;
  rc.top=0;
  AdjustWindowRectEx(&rc,WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX,
	FALSE,WS_EX_CONTROLPARENT);
  SetWindowPos(wd,NULL,0,0,rc.right-rc.left,rc.bottom-rc.top,
	SWP_NOMOVE|SWP_NOZORDER);

  GetClientRect(tab,&rc);
  SendMessageW(tab,TCM_ADJUSTRECT,FALSE,(LPARAM)&rc);
  MapWindowPoints(tab,wd,(POINT *)&rc,2);
  for(i=0;i<nb_pages;i++)
    SetWindowPos(pages[i],HWND_TOP,rc.left,rc.top,rc.right-rc.left,
	rc.bottom-rc.top,0);
}



/* ---- Window procedures ---- */

static LRESULT CALLBACK main_proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp)
{
  NMHDR *nm;
  int i,sel;

  switch(msg)
  {
  case WM_NOTIFY:
    nm=(NMHDR *)lp;
    if(nm->idFrom==ID_TAB && nm->code==TCN_SELCHANGE)
    {
      sel=(int)SendMessageW(tab,TCM_GETCURSEL,0,0);
      for(i=0;i<nb_pages;i++)
        ShowWindow(pages[i],i==sel?SW_SHOW:SW_HIDE);
    }
    break;

  case WM_TIMER:
    timeout();
    return(0);

  case WM_CLOSE:
    /* Stop the frontend */
    sharedmem->stop_frontend=1;
    DestroyWindow(hwnd);
    return(0);

  case WM_DESTROY:
    sharedmem->stop_frontend=1;
    KillTimer(hwnd,1);
    PostQuitMessage(0);
    return(0);
  }

  return(DefWindowProcW(hwnd,msg,wp,lp));
}



static LRESULT CALLBACK page_proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp)
{
  switch(msg)
  {
  case WM_COMMAND:
    command(LOWORD(wp),HIWORD(wp),(HWND)lp);
    return(0);

  case WM_HSCROLL:
    if(lp)
      scrolled((HWND)lp);
    return(0);
  }

  return(DefWindowProcW(hwnd,msg,wp,lp));
}



/* Draw the S-meter (value is 0 -> 100) */
static void draw_smeter(HDC hdc,int value)
{
  HDC mem,src;
  HBITMAP off,old_off,old_src;
  HPEN pen,old_pen;
  RECT rc;

  if(value>100)
    value=100;
  if(value<0)
    value=0;

  /* Compose the background and the needle at the image's own size, then
     scale it to the widget */
  mem=CreateCompatibleDC(hdc);
  src=CreateCompatibleDC(hdc);
  off=CreateCompatibleBitmap(hdc,smeter_width,smeter_height);
  old_off=SelectObject(mem,off);
  old_src=SelectObject(src,sharedmem->sidetone_mode?sidetone_bg:smeter_bg);
  BitBlt(mem,0,0,smeter_width,smeter_height,src,0,0,SRCCOPY);
  pen=CreatePen(PS_SOLID,1,RGB(0,0,0));
  old_pen=SelectObject(mem,pen);
  MoveToEx(mem,needle_x1[value],needle_y1[value],NULL);
  LineTo(mem,needle_x2[value],needle_y2[value]);
  SelectObject(mem,old_pen);
  DeleteObject(pen);

  GetClientRect(smeter_wdg,&rc);
  SetStretchBltMode(hdc,HALFTONE);
  StretchBlt(hdc,0,0,rc.right,rc.bottom,mem,0,0,smeter_width,smeter_height,
	SRCCOPY);

  SelectObject(src,old_src);
  SelectObject(mem,old_off);
  DeleteObject(off);
  DeleteDC(src);
  DeleteDC(mem);
}



static LRESULT CALLBACK smeter_proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp)
{
  PAINTSTRUCT ps;
  HDC hdc;

  switch(msg)
  {
  case WM_PAINT:
    hdc=BeginPaint(hwnd,&ps);
    draw_smeter(hdc,signal_strength);
    EndPaint(hwnd,&ps);
    return(0);

  case WM_ERASEBKGND:
    return(1);

  case WM_LBUTTONDOWN:
  case WM_RBUTTONDOWN:
  case WM_MBUTTONDOWN:
    /* Toggle sidetone mode */
    sharedmem->sidetone_mode=!sharedmem->sidetone_mode;
    InvalidateRect(hwnd,NULL,FALSE);
    return(0);
  }

  return(DefWindowProcW(hwnd,msg,wp,lp));
}



static LRESULT CALLBACK morsekey_proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp)
{
  PAINTSTRUCT ps;
  HDC hdc,src;
  HBITMAP old;
  RECT rc;

  switch(msg)
  {
  case WM_PAINT:
    hdc=BeginPaint(hwnd,&ps);
    src=CreateCompatibleDC(hdc);
    old=SelectObject(src,sharedmem->doiambic?iambickey_bg:straightkey_bg);
    GetClientRect(hwnd,&rc);
    SetStretchBltMode(hdc,HALFTONE);
    StretchBlt(hdc,0,0,rc.right,rc.bottom,src,0,0,morsekey_width,
	morsekey_height,SRCCOPY);
    SelectObject(src,old);
    DeleteDC(src);
    EndPaint(hwnd,&ps);
    return(0);

  case WM_ERASEBKGND:
    return(1);

  /* Left button = dit paddle / straight key, the others = dah paddle */
  case WM_LBUTTONDOWN:
    sharedmem->mouseinputbutton0=1;
    SetCapture(hwnd);
    return(0);

  case WM_RBUTTONDOWN:
  case WM_MBUTTONDOWN:
    sharedmem->mouseinputbutton1=1;
    SetCapture(hwnd);
    return(0);

  case WM_LBUTTONUP:
    sharedmem->mouseinputbutton0=0;
    if(!sharedmem->mouseinputbutton1)
      ReleaseCapture();
    return(0);

  case WM_RBUTTONUP:
  case WM_MBUTTONUP:
    sharedmem->mouseinputbutton1=0;
    if(!sharedmem->mouseinputbutton0)
      ReleaseCapture();
    return(0);

  case WM_CAPTURECHANGED:
    /* Lost the mouse (another window grabbed it) : don't leave the key down */
    if((HWND)lp!=hwnd)
      sharedmem->mouseinputbutton0=sharedmem->mouseinputbutton1=0;
    return(0);
  }

  return(DefWindowProcW(hwnd,msg,wp,lp));
}



/* ---- Control events ---- */

/* A trackbar moved */
static void scrolled(HWND ctl)
{
  int v=(int)SendMessageW(ctl,TBM_GETPOS,0,0);

  switch(GetDlgCtrlID(ctl))
  {
  case ID_RXPITCH: sharedmem->cwrxpitch=v; break;
  case ID_TXPITCH: sharedmem->cwtxpitch=v; break;
  case ID_SQUELCH: sharedmem->squelch=v; break;
  case ID_VOLUME: sharedmem->volume=v; break;
  case ID_QRNLEVEL: sharedmem->qrnlevel=v; break;
  case ID_DEFAULT_SIGNAL_STRENGTH: sharedmem->default_signal_strength=v; break;
  }
}



/* A new preset channel is selected */
static void preset_channel_changed(int preset)
{
  int i;

  /* Did the user select another preset channel ? */
  if(preset<0 || preset>4 || preset==sharedmem->currcwchannel)
    return;

  /* Acquire the semaphore */
  if(!cwirc_sem_P(sharedmem->semid,SEM_ST))
  {
    /* If the actual channel changed, clear the reception buffer */
    if(sharedmem->cwchannel[preset]!=sharedmem->cwchannel[
	sharedmem->currcwchannel])
    {
      for(i=0;i<MAX_SENDERS;i++)
        sharedmem->sender[i].name[0]=0;
    }

    /* Change the current preset channel */
    sharedmem->currcwchannel=preset;

    /* Release the semaphore */
    cwirc_sem_V(sharedmem->semid,SEM_ST);
  }

  /* Update the spinner's value */
  set_spinner(channel_spinner,sharedmem->cwchannel[sharedmem->currcwchannel]);
}



/* The "Channel" spinner changed */
static void channel_changed(int new_chan)
{
  int i;

  /* If the channel has changed, clear the reception buffer */
  if(new_chan!=sharedmem->cwchannel[sharedmem->currcwchannel])
  {
    /* Acquire the semaphore */
    if(!cwirc_sem_P(sharedmem->semid,SEM_ST))
    {
      for(i=0;i<MAX_SENDERS;i++)
        sharedmem->sender[i].name[0]=0;

      /* Change the channel */
      sharedmem->cwchannel[sharedmem->currcwchannel]=new_chan;

      /* Release the semaphore */
      cwirc_sem_V(sharedmem->semid,SEM_ST);
    }
  }
}



/* The I/O configuration "Change/Save" button */
static void io_config_save(void)
{
  /* Acquire semaphore to prevent reconfiguring I/O process while it works*/
  cwirc_sem_P(sharedmem->semid,SEM_IO_PROCESS_WORKING);

  /* Install the new settings "live" */
  sharedmem->do_mouse_input=local_do_mouse_input;
  sharedmem->do_key_input=local_do_key_input;
  sharedmem->do_snddev_output=local_do_snddev_output;
  sharedmem->cwsound=local_cwsound;
  sharedmem->do_sounder_output=local_do_sounder_output;
  sharedmem->debounce=local_debounce;
  sharedmem->recv_buffering=local_recv_buffering;
  get_text(snddev_entry,sharedmem->snddev,FILENAME_MAX);
  get_text(serialdev_entry,sharedmem->serialdev,FILENAME_MAX);
  sharedmem->do_usbkey_input=local_do_usbkey_input;
  get_text(usbkeydev_entry,sharedmem->usbkeydev,FILENAME_MAX);

  /* Tell the I/O process to reconfigure itself */
  sharedmem->reconfigure_io_process=1;

  /* Release semaphore to prevent reconfiguring I/O process while it works*/
  cwirc_sem_V(sharedmem->semid,SEM_IO_PROCESS_WORKING);

  /* Save the settings in the configuration file */
  cwirc_save_rcfile(cwirc_rcfile_path());
}



/* The personal info "Change/Save" button */
static void personal_info_save(void)
{
  char buf[MAX_NICK_SIZE];
  int i,j,k;

  /* Install the new settings "live" */
  sharedmem->reply_to_ctcp=local_reply_to_ctcp;
  sharedmem->give_callsign_in_ctcp_reply=local_give_callsign_in_ctcp_reply;
  sharedmem->give_gridsquare_in_ctcp_reply=local_give_gridsquare_in_ctcp_reply;
  sharedmem->give_cwchannel_in_ctcp_reply=local_give_cwchannel_in_ctcp_reply;
  sharedmem->send_callsign_with_cw=local_send_callsign_with_cw;
  sharedmem->send_gridsquare_with_cw=local_send_gridsquare_with_cw;

  /* Acquire semaphore to access the personal info */
  cwirc_sem_P(sharedmem->semid,SEM_PERSONAL_INFO);

  /* Force callsign to be upper-case and containing only approved characters*/
  get_text(callsign_entry,buf,MAX_NICK_SIZE);

  k=(int)strlen(buf);
  sharedmem->callsign[0]=0;
  for(i=j=0;i<k;i++)
    if(buf[i]>='!' && buf[i]!=',' && buf[i]<='}')
    {
      sharedmem->callsign[j++]=toupper((unsigned char)buf[i]);
      sharedmem->callsign[j]=0;
    }

  /* Check the grid square */
  get_text(gridsquare_entry,buf,MAX_GRIDSQUARE_SIZE);
  if(!buf[0] || cwirc_is_grid_square(buf))
  {
    /* Force the grid square to be upper-case */
    k=(int)strlen(buf);
    for(i=0;i<k;i++)
      sharedmem->gridsquare[i]=toupper((unsigned char)buf[i]);
    sharedmem->gridsquare[i]=0;
  }

  /* Release semaphore */
  cwirc_sem_V(sharedmem->semid,SEM_PERSONAL_INFO);

  /* Force the formatted callsign and grid square back to the text entries */
  set_text(callsign_entry,sharedmem->callsign);
  set_text(gridsquare_entry,sharedmem->gridsquare);

  /* Save the settings in the configuration file */
  cwirc_save_rcfile(cwirc_rcfile_path());

  /* Change the sensitivity and title of the propagation simulation zone in
     case a valid grid square was given */
  set_zone(Z_PROPAG_SIM,sharedmem->gridsquare[0]!=0);
  set_text(propag_sim_frame,sharedmem->gridsquare[0]?"Propagation simulation":
	"Propagation simulation [needs the grid square to be set]");
}



/* A button, check box, radio button, combo box or entry changed */
static void command(int id,int code,HWND ctl)
{
  char *errmsg;
  T_BOOL on;
  int v;

  if(building)
    return;

  /* Spinners and combo boxes */
  if(code==EN_CHANGE)
  {
    if(!spinner_value(ctl,&v))
      return;
    switch(id)
    {
    case ID_CHANNEL: channel_changed(v); break;
    case ID_WPM: sharedmem->wpm=v; break;
    case ID_DITWEIGHT: sharedmem->dit_weight=v; break;
    case ID_DEBOUNCE: local_debounce=v; break;
    case ID_RECV_BUFFERING: local_recv_buffering=v; break;
    }
    return;
  }
  if(code==CBN_SELCHANGE)
  {
    v=(int)SendMessageW(ctl,CB_GETCURSEL,0,0);
    if(id==ID_PRESET)
      preset_channel_changed(v);
    else if(id==ID_LANGUAGE && v>=0 && v<NB_CW_CODE_SETS)
      sharedmem->cwcodeset=v;
    return;
  }
  if(code!=BN_CLICKED)
    return;

  /* Extension buttons */
  if(id>=ID_EXTENSION0 && id<ID_EXTENSION0+MAX_CWIRC_EXTENSIONS)
  {
    if((errmsg=exec_extension_program(cwirc_extensions[id-ID_EXTENSION0],
	extension_shmid))!=NULL)
      error_popup(errmsg);
    return;
  }

  on=is_checked(ctl);

  switch(id)
  {
  case ID_STRAIGHT:
  case ID_IAMBIC:
    sharedmem->doiambic=(id==ID_IAMBIC);
    set_zone(Z_IAMBIC_KEYER,sharedmem->doiambic);
    set_zone(Z_KEYER_SETTINGS,sharedmem->doiambic);
    InvalidateRect(morsekey_wdg,NULL,FALSE);
    break;

  case ID_DECODER_RESET:
    sharedmem->reset_decoder=1;
    break;

  case ID_MODEA:
  case ID_MODEB:
    sharedmem->iambicmode=(id==ID_MODEB)?1:0;
    set_zone(Z_MIDELEMENTMODEB,id==ID_MODEB);
    break;

  case ID_DITMEMORY: sharedmem->do_ditmemory=on; break;
  case ID_DAHMEMORY: sharedmem->do_dahmemory=on; break;
  case ID_MIDELEMENTMODEB: sharedmem->do_midelementmodeB=on; break;

  case ID_AUTOCHARSPACING:
    sharedmem->do_autocharspacing=on;
    set_zone(Z_AUTOWORDSPACING,on);
    break;

  case ID_AUTOWORDSPACING: sharedmem->do_autowordspacing=on; break;
  case ID_INVERTPADDLES: sharedmem->invertpaddles=on; break;

  case ID_MOUSEINPUT:
    local_do_mouse_input=1;
    local_do_key_input=0;
    set_zone(Z_DEBOUNCE,0);
    set_zone(Z_SERIAL_DEVICE,local_do_sounder_output);
    break;

  case ID_KEYINPUT:
    local_do_mouse_input=0;
    local_do_key_input=1;
    set_zone(Z_DEBOUNCE,1);
    set_zone(Z_SERIAL_DEVICE,1);
    break;

  case ID_BOTHINPUT:
    local_do_mouse_input=1;
    local_do_key_input=1;
    set_zone(Z_DEBOUNCE,1);
    set_zone(Z_SERIAL_DEVICE,1);
    break;

  case ID_SNDDEVOUTPUT:
    local_do_snddev_output=1;
    local_do_sounder_output=0;
    set_zone(Z_SOUND_DEVICE,1);
    set_zone(Z_SERIAL_DEVICE,local_do_key_input);
    set_zone(Z_CWSOUND,1);
    break;

  case ID_SOUNDEROUTPUT:
    local_do_snddev_output=0;
    local_do_sounder_output=1;
    set_zone(Z_SOUND_DEVICE,0);
    set_zone(Z_SERIAL_DEVICE,1);
    set_zone(Z_CWSOUND,0);
    break;

  case ID_BOTHOUTPUT:
    local_do_snddev_output=1;
    local_do_sounder_output=1;
    set_zone(Z_SOUND_DEVICE,1);
    set_zone(Z_SERIAL_DEVICE,1);
    set_zone(Z_CWSOUND,1);
    break;

  case ID_USBKEY:
    local_do_usbkey_input=on;
    set_zone(Z_USBKEY_DEVICE,on);
    break;

  case ID_CWSOUND_BEEPS: local_cwsound=0; break;
  case ID_CWSOUND_CLICKS: local_cwsound=1; break;

  case ID_IO_CONFIG_SAVE:
    io_config_save();
    break;

  case ID_REPLY_TO_CTCP:
    local_reply_to_ctcp=on;
    set_zone(Z_CTCP_PARAMS,on);
    set_zone(Z_CALLSIGN,local_send_callsign_with_cw ||
	(on && local_give_callsign_in_ctcp_reply));
    break;

  case ID_GIVE_CALLSIGN:
    local_give_callsign_in_ctcp_reply=on;
    set_zone(Z_CALLSIGN,on || local_send_callsign_with_cw);
    break;

  case ID_GIVE_GRIDSQUARE: local_give_gridsquare_in_ctcp_reply=on; break;
  case ID_GIVE_CWCHANNEL: local_give_cwchannel_in_ctcp_reply=on; break;

  case ID_SEND_CALLSIGN:
    local_send_callsign_with_cw=on;
    set_zone(Z_CALLSIGN,on || (local_reply_to_ctcp &&
	local_give_callsign_in_ctcp_reply));
    break;

  case ID_SEND_GRIDSQUARE: local_send_gridsquare_with_cw=on; break;
  case ID_SIMULATE_QRN: sharedmem->simulate_qrn=on; break;

  case ID_SIMULATE_SIGNAL_STRENGTH:
    sharedmem->simulate_signal_strength=on;
    set_zone(Z_SPORADICE,on);
    set_zone(Z_DEFAULT_SIGNAL,on);
    break;

  case ID_SIMULATE_SPORADICE: sharedmem->simulate_sporadicE=on; break;

  case ID_PERSONAL_INFO_SAVE:
    personal_info_save();
    break;
  }
}



/* Decode an XPM image into a 32-bit DIB : transparent pixels get the given
   color. Return NULL on error. */
static HBITMAP cwirc_xpm_to_bitmap(char **xpm,COLORREF transparent,
	int *width,int *height)
{
  BITMAPINFO bi;
  uint32_t *pixels;
  DWORD *bits;
  DWORD bg;
  HBITMAP bmp;
  int w,h,i;

  if((pixels=cwirc_xpm_decode(xpm,&w,&h))==NULL)
    return(NULL);

  /* Top-down 32-bit DIB */
  memset(&bi,0,sizeof(bi));
  bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
  bi.bmiHeader.biWidth=w;
  bi.bmiHeader.biHeight=-h;
  bi.bmiHeader.biPlanes=1;
  bi.bmiHeader.biBitCount=32;
  bi.bmiHeader.biCompression=BI_RGB;
  if((bmp=CreateDIBSection(NULL,&bi,DIB_RGB_COLORS,(void **)&bits,NULL,0))
	==NULL)
  {
    free(pixels);
    return(NULL);
  }

  /* The DIB's pixels are 0x00RRGGBB, like ours without the alpha */
  bg=((DWORD)GetRValue(transparent)<<16)|(GetGValue(transparent)<<8)|
	GetBValue(transparent);
  for(i=0;i<w*h;i++)
    bits[i]=pixels[i]>>24?pixels[i]&0xFFFFFF:bg;

  free(pixels);
  *width=w;
  *height=h;
  return(bmp);
}



/* Calculate the coordinates of the S-meter's needle within the S-meter box
   given the meter's value */
static void calculate_smeter_needle_coordinates(int value,T_U8 *x1,T_U8 *y1,
	T_U8 *x2,T_U8 *y2)
{
  double nr_rad;
  double angle;
  int nl;
  int ncx,ncy,ntx,nty;
  int x,y,w,h;

  w=smeter_width;
  h=smeter_height;
  x=w/2;
  y=(h+SMETER_ARC_DOWN_OFFSET)/2;

  /* Calculate the needle range in radians */
  nr_rad=(SMETER_NEEDLE_RANGE*M_PI)/180;

  /* Calculate the needle's length in the S-meter rectangle */
  nl=(int)(w/(2*tan(nr_rad/2)*cos(nr_rad/2)));

  /* Calculate the angle of the needle with the given value */
  angle=((50-value)*nr_rad)/100+M_PI_2;

  /* Calculate the coordinates of the needle's ends in the S-meter rectangle */
  ncx=0;
  ncy=h-nl;
  ntx=(int)(nl*cos(angle));
  nty=(int)(ncy+nl*sin(angle));

  /* Calculate where the needle intersects with the absissa in the rectangle
     box, so we clip what's below it and that's not supposed to be visible */
  if(nl>h)
  {
    ncx=((ncx+ntx)*(nl-h))/nl;
    ncy=0;
  }

  /* Calculate the final line's endpoints' coordinates */
  *x1=(T_U8)(x+ncx);
  *y1=(T_U8)(y+h/2-ncy);
  *x2=(T_U8)(x+(ntx*.8));
  *y2=(T_U8)(y+h/2-(nty*.8));
}



/* Error message box. It's modal, but the timer keeps running underneath. */
static void error_popup(const char *message)
{
  wchar_t buf[1024];

  popup_open++;
  MessageBoxW(wd,widen(message,buf,1024),L"CWirc error",
	MB_OK|MB_ICONWARNING);
  popup_open--;
}



/* Timer callback : update the S-meter, the automatic decoder line and watch
   for external orders to stop the frontend. */
static void timeout(void)
{
  char msg[FRONTEND_MSG_SIZE];
  char wpm[16];

  /* Notice if the I/O process or the extension program have exited */
  cwirc_frontend_poll();

  /* Check if we have a message from the I/O process (one popup at a time) */
  msg[0]=0;
  if(!popup_open && !cwirc_sem_P(sharedmem->semid,SEM_IO_PROCESS_MSG))
  {
    if(sharedmem->io_process_msg[0])
    {
      strncpy(msg,sharedmem->io_process_msg,sizeof(msg));
      msg[sizeof(msg)-1]=0;
      sharedmem->io_process_msg[0]=0;
    }

    /* Release the semaphore */
    cwirc_sem_V(sharedmem->semid,SEM_IO_PROCESS_MSG);
  }

  /* Do we need to stop the gui ? */
  if(sharedmem->stop_frontend)
  {
    DestroyWindow(wd);
    return;
  }

  if(msg[0])
    error_popup(msg);

  /* Emulate the S-meter */
  signal_strength_prev=signal_strength;
  signal_strength=(signal_strength+sharedmem->recv_signal)/2;
  if(signal_strength!=signal_strength_prev)
    InvalidateRect(smeter_wdg,NULL,FALSE);

  /* Has the decoded morse line been updated ? */
  if(sharedmem->decoded_msg_updated)
  {
    int len;

    /* Update the decoded morse line, showing its end */
    set_text(decoder_text_entry,sharedmem->decoded_msg_buf);
    len=GetWindowTextLengthW(decoder_text_entry);
    SendMessageW(decoder_text_entry,EM_SETSEL,len,len);
    SendMessageW(decoder_text_entry,EM_SCROLLCARET,0,0);

    /* Update the WPM label */
    if(sharedmem->decoded_msg_wpm>-1)
      sprintf(wpm,"%.0f WPM",sharedmem->decoded_msg_wpm);
    else
      sprintf(wpm,"? WPM");
    set_text(decoder_wpm_button,wpm);

    sharedmem->decoded_msg_updated=0;
  }
}
