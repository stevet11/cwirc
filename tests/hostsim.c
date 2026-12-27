/* hostsim - a stand-in for HexChat, to test the CWirc plugin end to end
   without IRC.
   (c) Steve Thielemann KX4XD - 2026

   It loads the plugin the way HexChat does, then :
     1. runs /CW and waits for the frontend to say "CWirc enabled!"
        (plugin -> watchdog -> frontend -> pipe -> shared memory -> plugin)
     2. --send TEXT (Windows) : keys TEXT in morse with mouse clicks on the
        control panel's key, and captures the frames the plugin sends as
        "MSG <channel> <frame>" commands
     3. --rx FILE / --loopback : feeds frames back in as channel messages from
        another nick, and (Windows) reads what the panel's decoder shows
     4. runs /CW again and waits for "CWirc disabled!"

   Usage :
     cwirc_hostsim <plugin> [--send TEXT] [--wpm N] [--rx FILE] [--loopback]
                   [--expect TEXT]

   Exit status 0 when every check passed.

   This program is distributed under the terms of the GNU General Public License
   See the COPYING file for details
*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <ctype.h>

#ifdef _WIN32
#include <windows.h>
#include <mmsystem.h>
#else
#include <dlfcn.h>
#include <time.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <linux/input.h>
#endif

#include "hexchat-plugin.h"

/* We are the host : implement the functions the Windows macros point to */
#undef hexchat_hook_command
#undef hexchat_hook_print
#undef hexchat_hook_timer
#undef hexchat_unhook
#undef hexchat_print
#undef hexchat_printf
#undef hexchat_command
#undef hexchat_commandf
#undef hexchat_find_context
#undef hexchat_get_context
#undef hexchat_set_context
#undef hexchat_get_info
#undef hexchat_list_get
#undef hexchat_list_next
#undef hexchat_list_str
#undef hexchat_list_int
#undef hexchat_list_free



#define MAX_HOOKS	32
#define MAX_FRAMES	256
#define LOG_SIZE	65536

enum { HOOK_COMMAND, HOOK_PRINT, HOOK_TIMER };

struct _hexchat_hook
{
  int used;
  int type;
  char name[64];
  void *cb;
  void *userdata;
};

static struct _hexchat_hook hooks[MAX_HOOKS];
static struct _hexchat_plugin plugin;
static char logbuf[LOG_SIZE];
static char *frames[MAX_FRAMES];
static int nb_frames;
static int failures;
static const char *channel="#cwtest";
static int server_tab=0;	/* --server-tab : the window is a server tab */
static int null_sound=0;	/* --null-sound : CWirc settings of our own,
				   with the "null" sound device */
static int nb_msgs;		/* MSG commands, to any target */



/* ---- Time ---- */
static double now_ms(void)
{
#ifdef _WIN32
  static LARGE_INTEGER freq;
  LARGE_INTEGER c;

  if(!freq.QuadPart)
    QueryPerformanceFrequency(&freq);
  QueryPerformanceCounter(&c);
  return((double)c.QuadPart*1000.0/(double)freq.QuadPart);
#else
  struct timespec ts;

  clock_gettime(CLOCK_MONOTONIC,&ts);
  return(ts.tv_sec*1000.0+ts.tv_nsec/1e6);
#endif
}



static void sleep_ms(int ms)
{
#ifdef _WIN32
  Sleep(ms);
#else
  usleep(ms*1000);
#endif
}



static void check(int ok,const char *what)
{
  printf("%s : %s\n",ok?"PASS":"FAIL",what);
  fflush(stdout);
  if(!ok)
    failures++;
}



/* ---- The HexChat API, as much as CWirc uses ---- */
static hexchat_hook *add_hook(int type,const char *name,void *cb,void *ud)
{
  int i;

  for(i=0;i<MAX_HOOKS;i++)
    if(!hooks[i].used)
    {
      hooks[i].used=1;
      hooks[i].type=type;
      snprintf(hooks[i].name,sizeof(hooks[i].name),"%s",name?name:"");
      hooks[i].cb=cb;
      hooks[i].userdata=ud;
      return(&hooks[i]);
    }
  fprintf(stderr,"hostsim : out of hooks\n");
  exit(2);
}

hexchat_hook *hexchat_hook_command(hexchat_plugin *ph,const char *name,
	int pri,int (*callb)(char *word[],char *word_eol[],void *user_data),
	const char *help_text,void *userdata)
{
  return(add_hook(HOOK_COMMAND,name,(void *)callb,userdata));
}

hexchat_hook *hexchat_hook_print(hexchat_plugin *ph,const char *name,int pri,
	int (*callb)(char *word[],void *user_data),void *userdata)
{
  return(add_hook(HOOK_PRINT,name,(void *)callb,userdata));
}

hexchat_hook *hexchat_hook_timer(hexchat_plugin *ph,int timeout,
	int (*callb)(void *user_data),void *userdata)
{
  return(add_hook(HOOK_TIMER,"timer",(void *)callb,userdata));
}

void *hexchat_unhook(hexchat_plugin *ph,hexchat_hook *hook)
{
  if(hook==NULL)
    return(NULL);
  hook->used=0;
  return(hook->userdata);
}

void hexchat_print(hexchat_plugin *ph,const char *text)
{
  printf("[hexchat] %s%s",text,text[0] && text[strlen(text)-1]=='\n'?"":"\n");
  fflush(stdout);
  if(strlen(logbuf)+strlen(text)+2<LOG_SIZE)
  {
    strcat(logbuf,text);
    strcat(logbuf,"\n");
  }
}

void hexchat_printf(hexchat_plugin *ph,const char *format,...)
{
  char buf[2048];
  va_list ap;

  va_start(ap,format);
  vsnprintf(buf,sizeof(buf),format,ap);
  va_end(ap);
  hexchat_print(ph,buf);
}

void hexchat_command(hexchat_plugin *ph,const char *command)
{
  char prefix[128];

  printf("[command] %s\n",command);
  fflush(stdout);
  if(!strncmp(command,"MSG ",4))
    nb_msgs++;

  /* "MSG #channel <frame>" : a frame going out */
  snprintf(prefix,sizeof(prefix),"MSG %s ",channel);
  if(!strncmp(command,prefix,strlen(prefix)) && nb_frames<MAX_FRAMES)
    frames[nb_frames++]=strdup(command+strlen(prefix));
}

void hexchat_commandf(hexchat_plugin *ph,const char *format,...)
{
  char buf[4096];
  va_list ap;

  va_start(ap,format);
  vsnprintf(buf,sizeof(buf),format,ap);
  va_end(ap);
  hexchat_command(ph,buf);
}

hexchat_context *hexchat_find_context(hexchat_plugin *ph,const char *servname,
	const char *channel)
{
  return((hexchat_context *)&plugin);
}

hexchat_context *hexchat_get_context(hexchat_plugin *ph)
{
  return((hexchat_context *)&plugin);
}

int hexchat_set_context(hexchat_plugin *ph,hexchat_context *ctx)
{
  return(1);
}

const char *hexchat_get_info(hexchat_plugin *ph,const char *id)
{
  if(!strcmp(id,"channel"))
    return(channel);
  if(!strcmp(id,"server"))
    return("irc.test");
  if(!strcmp(id,"nick"))
    return("me");
  return(NULL);
}

/* "channels" : our one window, a channel (type 2) or the server tab (1) */
struct _hexchat_list
{
  int next;
};
static hexchat_list channels_list;

hexchat_list *hexchat_list_get(hexchat_plugin *ph,const char *name)
{
  if(strcmp(name,"channels"))
    return(NULL);
  channels_list.next=0;
  return(&channels_list);
}

int hexchat_list_next(hexchat_plugin *ph,hexchat_list *xlist)
{
  return(xlist->next++==0);
}

const char *hexchat_list_str(hexchat_plugin *ph,hexchat_list *xlist,
	const char *name)
{
  if(!strcmp(name,"context"))
    return((const char *)&plugin);
  if(!strcmp(name,"channel"))
    return(channel);
  return("");
}

int hexchat_list_int(hexchat_plugin *ph,hexchat_list *xlist,const char *name)
{
  if(!strcmp(name,"type"))
    return(server_tab?1:2);
  return(0);
}

void hexchat_list_free(hexchat_plugin *ph,hexchat_list *xlist)
{
}



#ifdef _WIN32
/* ---- mIRC mode : the plugin built for mIRC (src/mirc), called the way
        src/mirc/cwirc.mrc calls it ---- */
typedef struct
{
  DWORD mVersion;
  HWND mHwnd;
  BOOL mKeep;
  BOOL mUnicode;
  DWORD mBeta;
  DWORD mBytes;
} MIRC_LOADINFO;
typedef int (__stdcall *mirc_proc)(HWND,HWND,wchar_t *,wchar_t *,BOOL,BOOL);

static int mirc_mode=0;
static void (__stdcall *mirc_load)(MIRC_LOADINFO *);
static int (__stdcall *mirc_unload)(int);
static mirc_proc mirc_command,mirc_event,mirc_tick,mirc_next;

/* Call a routine : header (connection 1, our channel, also the active window,
   with its type as the script gives it) TAB args. Return the result, UTF-8 */
static const char *mirc_call(mirc_proc proc,const char *args)
{
  static wchar_t data[8192];
  static char result[8192];
  char in[8192];

  snprintf(in,sizeof(in),"1\t%s\tirc.test\t1\t%s\tirc.test\tme\t%d\t%d%s%s",
	channel,channel,server_tab?1:2,server_tab?1:2,args[0]?"\t":"",args);
  MultiByteToWideChar(CP_UTF8,0,in,-1,data,8192);
  proc(NULL,NULL,data,NULL,FALSE,FALSE);
  WideCharToMultiByte(CP_UTF8,0,data,-1,result,sizeof(result),NULL,NULL);
  return(result);
}

void hexchat_print(hexchat_plugin *ph,const char *text);
void hexchat_command(hexchat_plugin *ph,const char *command);

/* Do what the DLL queued, as the script does */
static void mirc_run(void)
{
  static wchar_t data[8192];
  char line[8192],*f[4],*p;
  char cmd[8192];
  int n;

  for(;;)
  {
    data[0]=0;
    mirc_next(NULL,NULL,data,NULL,FALSE,FALSE);
    WideCharToMultiByte(CP_UTF8,0,data,-1,line,sizeof(line),NULL,NULL);
    if(!line[0])
      break;
    for(n=0,p=line;n<4;n++)
    {
      f[n]=p;
      if(n<3 && (p=strchr(p,'\t'))!=NULL)
        *p++=0;
      else if(n<3)
        p="";
    }
    if(!strcmp(f[0],"ECHO"))
      hexchat_print(NULL,f[3]);
    else
    {
      /* Same as what the HexChat plugin sends */
      snprintf(cmd,sizeof(cmd),"%s %s %s",f[0],f[2],f[3]);
      hexchat_command(NULL,cmd);
    }
  }
}
#endif



/* ---- Driving the plugin ---- */

/* Call every timer hook (HexChat calls CWirc's every 10ms) */
static void pump(void)
{
  int i;

#ifdef _WIN32
  if(mirc_mode)
  {
    mirc_call(mirc_tick,"");
    mirc_run();
    return;
  }
#endif

  for(i=0;i<MAX_HOOKS;i++)
    if(hooks[i].used && hooks[i].type==HOOK_TIMER)
      ((int (*)(void *))hooks[i].cb)(hooks[i].userdata);
}

/* Pump for ms milliseconds, or until text shows up in the log */
static int pump_until(const char *text,int ms)
{
  double end=now_ms()+ms;

  while(now_ms()<end)
  {
    pump();
    if(text!=NULL && strstr(logbuf,text))
      return(1);
    sleep_ms(10);
  }
  return(text==NULL);
}

static int run_command(const char *name)
{
  static char *word[32],*word_eol[32];
  static char empty[]="";
  char cmd[64];
  int i;

#ifdef _WIN32
  if(mirc_mode)
  {
    char args[128];
    int r;

    snprintf(args,sizeof(args),"%s\t",name);
    r=atoi(mirc_call(mirc_command,args));
    mirc_run();
    return(r?1:-1);
  }
#endif
  snprintf(cmd,sizeof(cmd),"%s",name);
  for(i=0;i<32;i++)
    word[i]=word_eol[i]=empty;
  word[1]=word_eol[1]=cmd;
  for(i=0;i<MAX_HOOKS;i++)
    if(hooks[i].used && hooks[i].type==HOOK_COMMAND &&
	!strcmp(hooks[i].name,name))
      return(((int (*)(char **,char **,void *))hooks[i].cb)(word,word_eol,
	hooks[i].userdata));
  return(-1);
}

/* A channel message from another nick */
static void receive(const char *nick,const char *text)
{
  static char *word[32];
  static char empty[]="";
  char n[64],t[4096];
  int i;

#ifdef _WIN32
  if(mirc_mode)
  {
    char args[4096];

    snprintf(args,sizeof(args),"Channel Message\t%s\t%s",nick,text);
    if(strcmp(mirc_call(mirc_event,args),"1"))
      printf("the plugin didn't take the frame\n");
    mirc_run();
    return;
  }
#endif
  snprintf(n,sizeof(n),"%s",nick);
  snprintf(t,sizeof(t),"%s",text);
  for(i=0;i<32;i++)
    word[i]=empty;
  word[1]=n;
  word[2]=t;
  for(i=0;i<MAX_HOOKS;i++)
    if(hooks[i].used && hooks[i].type==HOOK_PRINT &&
	!strcmp(hooks[i].name,"Channel Message"))
      ((int (*)(char **,void *))hooks[i].cb)(word,hooks[i].userdata);
}



#ifdef _WIN32
/* ---- Clicking on the Windows control panel ---- */
static HWND panel,key_wdg,decoder_wdg,reset_wdg,ext_wdg;
static const char *extension=NULL;

static BOOL CALLBACK find_controls(HWND hwnd,LPARAM lp)
{
  wchar_t cls[64],text[64];

  GetClassNameW(hwnd,cls,64);
  if(!wcscmp(cls,L"CWircKey"))
    key_wdg=hwnd;
  else if(!_wcsicmp(cls,L"Edit") &&
	(GetWindowLongW(hwnd,GWL_STYLE) & ES_READONLY))
    decoder_wdg=hwnd;
  else if(!_wcsicmp(cls,L"Button"))
  {
    GetWindowTextW(hwnd,text,64);
    if(wcsstr(text,L"WPM"))
      reset_wdg=hwnd;
    if(extension!=NULL)
    {
      wchar_t wext[64];

      MultiByteToWideChar(CP_UTF8,0,extension,-1,wext,64);
      if(!wcscmp(text,wext))
        ext_wdg=hwnd;
    }
  }
  return(TRUE);
}

static int find_panel(void)
{
  double end=now_ms()+5000;

  while(now_ms()<end)
  {
    pump();
    if((panel=FindWindowW(L"CWircPanel",NULL))!=NULL)
    {
      EnumChildWindows(panel,find_controls,0);
      if(key_wdg!=NULL && decoder_wdg!=NULL && reset_wdg!=NULL &&
	(extension==NULL || ext_wdg!=NULL))
        return(1);
    }
    sleep_ms(10);
  }
  printf("panel %p key %p decoder %p reset %p extension %p\n",(void *)panel,
	(void *)key_wdg,(void *)decoder_wdg,(void *)reset_wdg,(void *)ext_wdg);
  return(0);
}

/* Report (and close) any "CWirc error" message box */
static BOOL CALLBACK find_popup_text(HWND hwnd,LPARAM lp)
{
  wchar_t cls[64],text[512];
  char utf8[1024];

  GetClassNameW(hwnd,cls,64);
  if(!_wcsicmp(cls,L"Static"))
  {
    GetWindowTextW(hwnd,text,512);
    if(text[0])
    {
      WideCharToMultiByte(CP_UTF8,0,text,-1,utf8,sizeof(utf8),NULL,NULL);
      printf("error popup : %s\n",utf8);
      *(int *)lp=1;
    }
  }
  return(TRUE);
}

static int error_popups(void)
{
  HWND box;
  int found=0;

  while((box=FindWindowW(L"#32770",L"CWirc error"))!=NULL)
  {
    EnumChildWindows(box,find_popup_text,(LPARAM)&found);
    SendMessageTimeoutW(box,WM_CLOSE,0,0,SMTO_BLOCK,2000,NULL);
    found=found?found:1;
    pump_until(NULL,200);
  }
  return(found);
}

static void decoder_text(char *dst,int size)
{
  wchar_t buf[512];

  buf[0]=0;
  SendMessageTimeoutW(decoder_wdg,WM_GETTEXT,512,(LPARAM)buf,SMTO_BLOCK,2000,
	NULL);
  WideCharToMultiByte(CP_UTF8,0,buf,-1,dst,size,NULL,NULL);
}

static void reset_decoder(void)
{
  PostMessageW(reset_wdg,BM_CLICK,0,0);
  pump_until(NULL,300);
}

#endif



/* ---- Keying ---- */

/* How key() presses the key :
     post    posting the mouse messages to the key control (CWirc only)
     input   real mouse input over the key control (Windows' input path too ;
             needs the interactive desktop, and moves the mouse pointer)
     usbkey  real mouse input away from the key control, for the USB keyer
             (with the "injected" USB keyer device)
     fifo    Linux input events written to a FIFO, for the USB keyer (with the
             FIFO as the USB keyer device) */
enum {KEY_POST,KEY_INPUT,KEY_USBKEY,KEY_FIFO};
static int key_mode=KEY_POST;
#ifndef _WIN32
static int key_fifo=-1;
#endif

/* Actual key events, for --timing : time and state */
#define MAX_KEYED 1024
static double keyed_t[MAX_KEYED];
static int keyed_down[MAX_KEYED];
static int nb_keyed;

#ifdef _WIN32
/* Put the mouse pointer over the key, or away from it (over the panel's
   top left corner), with the panel on top */
static void point_at_key(int on_key)
{
  RECT rc;

  SetWindowPos(panel,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_SHOWWINDOW);
  SetForegroundWindow(panel);
  if(on_key)
  {
    GetWindowRect(key_wdg,&rc);
    SetCursorPos((rc.left+rc.right)/2,(rc.top+rc.bottom)/2);
  }
  else
  {
    GetWindowRect(panel,&rc);
    SetCursorPos(rc.left+60,rc.top+12);	/* The title bar */
  }
  pump_until(NULL,300);
}
#endif

/* Hold the (straight) key down or up for ms, while pumping */
static void key(int down,double ms)
{
  double end;

#ifdef _WIN32
  if(key_mode==KEY_INPUT || key_mode==KEY_USBKEY)
  {
    INPUT in;

    memset(&in,0,sizeof(in));
    in.type=INPUT_MOUSE;
    in.mi.dwFlags=down?MOUSEEVENTF_LEFTDOWN:MOUSEEVENTF_LEFTUP;
    SendInput(1,&in,sizeof(in));
  }
  else
    PostMessageW(key_wdg,down?WM_LBUTTONDOWN:WM_LBUTTONUP,down?MK_LBUTTON:0,
	MAKELPARAM(10,10));
#else
  {
    struct input_event ev[2];

    memset(ev,0,sizeof(ev));
    ev[0].type=EV_KEY;
    ev[0].code=BTN_LEFT;
    ev[0].value=down;
    ev[1].type=EV_SYN;
    ev[1].code=SYN_REPORT;
    if(key_fifo==-1 || write(key_fifo,ev,sizeof(ev))!=sizeof(ev))
      printf("cannot write to the key FIFO\n");
  }
#endif
  if(nb_keyed<MAX_KEYED)
  {
    keyed_t[nb_keyed]=now_ms();
    keyed_down[nb_keyed++]=down;
  }
  end=now_ms()+ms;
  while(now_ms()<end-2)
  {
    pump();
    sleep_ms(1);
  }
  while(now_ms()<end);
}

/* Key a fixed pattern of presses and gaps of various lengths, like a
   straight key at 10 to 30 WPM */
static void send_timing_pattern(void)
{
  static const int downs[]={40,60,120,180,50,90,250,70,150,45};
  static const int ups[]={40,60,90,150,55,200,45,120,75};
  int i;

  key(0,300);
  for(i=0;i<60;i++)
  {
    key(1,downs[i%10]);
    key(0,ups[i%9]);
  }
  key(0,500);
}

/* Print the keying as it actually happened : ms down (+) and up (-) */
static void print_keyed(void)
{
  int i;

  printf("KEYED");
  for(i=1;i+1<nb_keyed;i++)
    printf(" %+.1f",(keyed_down[i]?1:-1)*(keyed_t[i+1]-keyed_t[i]));
  printf("\n");
}



static const char *morse(char c)
{
  static const char *letters[]={".-","-...","-.-.","-..",".","..-.","--.",
	"....","..",".---","-.-",".-..","--","-.","---",".--.","--.-",".-.",
	"...","-","..-","...-",".--","-..-","-.--","--.."};
  static const char *digits[]={"-----",".----","..---","...--","....-",
	".....","-....","--...","---..","----."};

  c=toupper((unsigned char)c);
  if(c>='A' && c<='Z')
    return(letters[c-'A']);
  if(c>='0' && c<='9')
    return(digits[c-'0']);
  return(NULL);
}

static void send_text(const char *text,double wpm)
{
  double dit=1200.0/wpm;
  const char *code;

  for(;*text;text++)
  {
    if(*text==' ')
    {
      key(0,dit*4);		/* 3 already after the last character */
      continue;
    }
    if((code=morse(*text))==NULL)
      continue;
    for(;*code;code++)
    {
      key(1,*code=='.'?dit:dit*3);
      key(0,dit);
    }
    key(0,dit*2);
  }
}




/* Squeeze spaces, for comparing decoded text */
static void squeeze(char *s)
{
  char *d=s;

  for(;*s;s++)
    if(*s!=' ')
      *d++=toupper((unsigned char)*s);
  *d=0;
}



int main(int argc,char *argv[])
{
  int (*init)(hexchat_plugin *,char **,char **,char **,char *);
  int (*deinit)(void);
  char *name,*desc,*version;
  const char *send=NULL,*rxfile=NULL,*expect=NULL;
  double wpm=15;
  int loopback=0,timing=0;
  int i;
#ifdef _WIN32
  HMODULE lib;
  char text[512];
#else
  void *lib;
#endif

  setvbuf(stdout,NULL,_IONBF,0);
  if(argc<2)
  {
    fprintf(stderr,"Usage: %s <plugin> [--send TEXT] [--wpm N] [--rx FILE] "
	"[--loopback] [--expect TEXT]\n"
	"Windows : [--mirc] [--server-tab] [--null-sound] [--extension NAME] "
	"[--sendinput] "
	"[--timing post|input|usbkey]\n"
	"Linux : [--timing fifo:PATH]\n",
	argv[0]);
    return(2);
  }
  for(i=2;i<argc;i++)
  {
    if(!strcmp(argv[i],"--send") && i+1<argc) send=argv[++i];
    else if(!strcmp(argv[i],"--wpm") && i+1<argc) wpm=atof(argv[++i]);
    else if(!strcmp(argv[i],"--rx") && i+1<argc) rxfile=argv[++i];
    else if(!strcmp(argv[i],"--expect") && i+1<argc) expect=argv[++i];
    else if(!strcmp(argv[i],"--loopback")) loopback=1;
#ifdef _WIN32
    else if(!strcmp(argv[i],"--extension") && i+1<argc) extension=argv[++i];
    else if(!strcmp(argv[i],"--sendinput")) key_mode=KEY_INPUT;
    else if(!strcmp(argv[i],"--mirc")) mirc_mode=1;
    else if(!strcmp(argv[i],"--server-tab")) server_tab=1;
    else if(!strcmp(argv[i],"--null-sound")) null_sound=1;
    else if(!strcmp(argv[i],"--timing") && i+1<argc)
    {
      timing=1;
      i++;
      key_mode=!strcmp(argv[i],"input")?KEY_INPUT:
		!strcmp(argv[i],"usbkey")?KEY_USBKEY:KEY_POST;
    }
#else
    else if(!strcmp(argv[i],"--timing") && i+1<argc &&
	!strncmp(argv[i+1],"fifo:",5))
    {
      /* The frontend opens the FIFO as the USB keyer (usbkeydev in the rc
         file) : make it, and keep it open both ways so it never reads EOF */
      const char *path=argv[++i]+5;

      timing=1;
      key_mode=KEY_FIFO;
      unlink(path);
      if(mkfifo(path,0600) || (key_fifo=open(path,O_RDWR))==-1)
      {
        fprintf(stderr,"cannot make the FIFO %s\n",path);
        return(2);
      }
    }
#endif
    else
    {
      fprintf(stderr,"unknown option %s\n",argv[i]);
      return(2);
    }
  }

  /* Load the plugin */
#ifdef _WIN32
  timeBeginPeriod(1);
  /* A server tab's "channel" is the network name in HexChat ; mIRC's
     status window is "Status Window" */
  if(server_tab)
    channel=mirc_mode?"Status Window":"irc.test";

  /* No sound device (CI machines) : CWirc's settings go in a folder of our
     own, %TEMP%\cwirc-hostsim\CWirc\cwircrc, set to the "null" device. The
     frontend inherits APPDATA. */
  if(null_sound)
  {
    char dir[MAX_PATH],rc[MAX_PATH+32];
    FILE *f;

    GetTempPathA(sizeof(dir),dir);
    strncat(dir,"cwirc-hostsim",sizeof(dir)-strlen(dir)-1);
    CreateDirectoryA(dir,NULL);
    SetEnvironmentVariableA("APPDATA",dir);
    snprintf(rc,sizeof(rc),"%s\\CWirc",dir);
    CreateDirectoryA(rc,NULL);
    strncat(rc,"\\cwircrc",sizeof(rc)-strlen(rc)-1);
    if((f=fopen(rc,"w"))==NULL)
    {
      fprintf(stderr,"cannot write %s\n",rc);
      return(2);
    }
    fprintf(f,"snddev=null\n");
    fclose(f);
    printf("settings : %s (null sound device)\n",rc);
  }

  if((lib=LoadLibraryA(argv[1]))==NULL)
  {
    fprintf(stderr,"cannot load %s (error %lu)\n",argv[1],GetLastError());
    return(2);
  }
  init=(void *)GetProcAddress(lib,"hexchat_plugin_init");
  deinit=(void *)GetProcAddress(lib,"hexchat_plugin_deinit");
  if(mirc_mode)
  {
    MIRC_LOADINFO li;

    mirc_load=(void *)GetProcAddress(lib,"LoadDll");
    mirc_unload=(void *)GetProcAddress(lib,"UnloadDll");
    mirc_command=(mirc_proc)GetProcAddress(lib,"command");
    mirc_event=(mirc_proc)GetProcAddress(lib,"event");
    mirc_tick=(mirc_proc)GetProcAddress(lib,"tick");
    mirc_next=(mirc_proc)GetProcAddress(lib,"next");
    check(mirc_load && mirc_unload && mirc_command && mirc_event &&
	mirc_tick && mirc_next,"the mIRC DLL exports its routines");
    if(!mirc_load || !mirc_unload || !mirc_command || !mirc_event ||
	!mirc_tick || !mirc_next)
      return(1);

    /* As mIRC 7 does : keep it loaded, it asks for UTF-16 */
    memset(&li,0,sizeof(li));
    li.mVersion=7;
    li.mKeep=TRUE;
    li.mBytes=8192;
    mirc_load(&li);
    check(li.mKeep && li.mUnicode,"the DLL stays loaded, in UTF-16");

    /* The first call starts the plugin */
    pump();
    check(strstr(logbuf,"CWirc loaded")!=NULL,"plugin initializes");
  }
#else
  if((lib=dlopen(argv[1],RTLD_NOW))==NULL)
  {
    fprintf(stderr,"cannot load %s : %s\n",argv[1],dlerror());
    return(2);
  }
  init=(int (*)(hexchat_plugin *,char **,char **,char **,char *))
	dlsym(lib,"hexchat_plugin_init");
  deinit=(int (*)(void))dlsym(lib,"hexchat_plugin_deinit");
#endif
#ifdef _WIN32
  if(!mirc_mode)
#endif
  {
  check(init!=NULL && deinit!=NULL,"plugin exports its entry points");
  if(init==NULL || deinit==NULL)
    return(1);

  /* On Windows, the plugin calls the API through the handle */
  plugin.hexchat_hook_command=hexchat_hook_command;
  plugin.hexchat_hook_print=hexchat_hook_print;
  plugin.hexchat_hook_timer=hexchat_hook_timer;
  plugin.hexchat_unhook=hexchat_unhook;
  plugin.hexchat_print=hexchat_print;
  plugin.hexchat_printf=hexchat_printf;
  plugin.hexchat_command=hexchat_command;
  plugin.hexchat_commandf=hexchat_commandf;
  plugin.hexchat_find_context=hexchat_find_context;
  plugin.hexchat_get_context=hexchat_get_context;
  plugin.hexchat_set_context=hexchat_set_context;
  plugin.hexchat_get_info=hexchat_get_info;
  plugin.hexchat_list_get=hexchat_list_get;
  plugin.hexchat_list_next=hexchat_list_next;
  plugin.hexchat_list_str=hexchat_list_str;
  plugin.hexchat_list_int=hexchat_list_int;
  plugin.hexchat_list_free=hexchat_list_free;

  check(init(&plugin,&name,&desc,&version,NULL)==1 &&
	strstr(logbuf,"CWirc loaded"),"plugin initializes");
  }

  /* 1. Start the frontend */
  run_command("CW");
  check(pump_until("CWirc enabled!",15000),
	"/CW starts the frontend, which reports back through the plugin");
  if(strstr(logbuf,"error"))
    check(0,"no errors reported");

#ifdef _WIN32
  check(find_panel(),"control panel window is up");
  pump_until(NULL,1000);
  check(!error_popups(),"no error popup from the I/O thread");

  /* 2. Key some morse, or the timing pattern */
  if((send!=NULL || timing) && key_wdg!=NULL)
  {
    static const char *mode_names[]={"PostMessage","SendInput on the key",
	"SendInput for the USB keyer","FIFO"};

    reset_decoder();
    if(key_mode==KEY_INPUT || key_mode==KEY_USBKEY)
      point_at_key(key_mode==KEY_INPUT);
    if(timing)
    {
      printf("keying the timing pattern (%s) ...\n",mode_names[key_mode]);
      send_timing_pattern();
      print_keyed();
    }
    else
    {
      printf("keying \"%s\" at %.0f WPM ...\n",send,wpm);
      send_text(send,wpm);
    }
    pump_until(NULL,500);
    decoder_text(text,sizeof(text));
    printf("local decoder : \"%s\"\n",text);
    if(expect!=NULL)
    {
      char a[512],b[512];

      snprintf(a,sizeof(a),"%s",text);
      snprintf(b,sizeof(b),"%s",expect);
      squeeze(a);
      squeeze(b);
      check(strstr(a,b)!=NULL,"local keying decodes as expected");
    }

    /* Frames go out every 2s : wait for the last one */
    pump_until(NULL,3000);
    if(server_tab)
    {
      const char *warning="isn't sent from this window",*p;
      int n=0;

      for(p=logbuf;(p=strstr(p,warning))!=NULL;p+=strlen(warning))
        n++;
      check(nb_msgs==0,"nothing is sent from the server tab");
      check(n==1,"the user is told, once");
    }
    else
      check(nb_frames>0,"keying sends CW frames to the channel");
    for(i=0;i<nb_frames;i++)
      printf("TX %s\n",frames[i]);
  }
#endif

#ifndef _WIN32
  /* 2. Key the timing pattern into the USB keyer FIFO */
  if(timing)
  {
    pump_until(NULL,1500);		/* Let the I/O process open the FIFO */
    printf("keying the timing pattern (FIFO) ...\n");
    send_timing_pattern();
    print_keyed();
    pump_until(NULL,3000);		/* Frames go out every 2s */
    check(nb_frames>0,"keying sends CW frames to the channel");
    for(i=0;i<nb_frames;i++)
      printf("TX %s\n",frames[i]);
  }
#endif

#ifdef _WIN32
  /* 2b. Run an extension program for a while, then stop it */
  if(extension!=NULL)
  {
    int before=nb_frames;

    check(ext_wdg!=NULL,"extension button is there");
    if(ext_wdg!=NULL)
    {
      PostMessageW(ext_wdg,BM_CLICK,0,0);
      printf("running %s for 12s ...\n",extension);
      pump_until(NULL,12000);
      check(nb_frames>before,"the extension keys CWirc (frames sent)");
      for(i=before;i<nb_frames;i++)
        printf("EXT %s\n",frames[i]);
      PostMessageW(ext_wdg,BM_CLICK,0,0);	/* Clicking again stops it */
      pump_until(NULL,3000);
      before=nb_frames;
      pump_until(NULL,3000);
      check(nb_frames==before,"clicking again stops the extension");
    }
  }
#endif

  /* 3. Receive frames */
  if(rxfile!=NULL || (loopback && nb_frames))
  {
    char *rx[MAX_FRAMES];
    int nb_rx=0;

    if(rxfile!=NULL)
    {
      FILE *f;
      char line[4096];

      if((f=fopen(rxfile,"r"))!=NULL)
      {
        while(fgets(line,sizeof(line),f) && nb_rx<MAX_FRAMES)
        {
          line[strcspn(line,"\r\n")]=0;
          if(line[0])
            rx[nb_rx++]=strdup(line);
        }
        fclose(f);
      }
    }
    else
      for(i=0;i<nb_frames;i++)
        rx[nb_rx++]=frames[i];

#ifdef _WIN32
    reset_decoder();
#endif
    printf("receiving %d frames ...\n",nb_rx);
    for(i=0;i<nb_rx;i++)
    {
      receive("other",rx[i]);
      pump_until(NULL,i<nb_rx-1?2000:4000);
    }
    check(strstr(logbuf,"Receiving cw from other")!=NULL,
	"incoming frames are recognized");
#ifdef _WIN32
    decoder_text(text,sizeof(text));
    printf("received decoder : \"%s\"\n",text);
    if(expect!=NULL)
    {
      char a[512],b[512];

      snprintf(a,sizeof(a),"%s",text);
      snprintf(b,sizeof(b),"%s",expect);
      squeeze(a);
      squeeze(b);
      check(strstr(a,b)!=NULL,"received morse decodes as expected");
    }
#endif
  }

  /* 4. Stop */
#ifdef _WIN32
  check(!error_popups(),"no error popup at the end");
#endif
  run_command("CW");
  check(pump_until("CWirc disabled!",15000),"/CW again stops the frontend");
#ifdef _WIN32
  check(FindWindowW(L"CWircPanel",NULL)==NULL,"control panel is gone");
#endif
#ifdef _WIN32
  if(mirc_mode)
    /* What the DLL prints while unloading can't reach mIRC anymore */
    check(mirc_unload(0)==1,"the DLL unloads");
  else
#endif
  {
    deinit();
    check(strstr(logbuf,"CWirc unloaded")!=NULL,"plugin unloads");
  }

  printf("%s (%d failure%s)\n",failures?"FAILED":"ALL PASSED",failures,
	failures==1?"":"s");
  return(failures?1:0);
}
