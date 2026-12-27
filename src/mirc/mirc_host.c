/* CWirc - mIRC (and AdiIRC) host for the plugin
   (c) Steve Thielemann KX4XD - 2026

   mIRC has no plugin API like HexChat's : its scripts call DLL routines with
   $dll(). So CWirc for mIRC is the HexChat plugin (plugin.c, unchanged) on
   top of this file, which provides the few HexChat functions it uses, plus a
   script (cwirc.mrc) that calls in here :

     $dll(cwirc.dll,command,<header> TAB name TAB args)   /CW, /CWLOCK ...
     $dll(cwirc.dll,event,<header> TAB type TAB nick TAB text)
                         a message came in : returns 1 if it's to be hidden
     $dll(cwirc.dll,tick,<header>)   every 10ms (HexChat's timer hooks)
     $dll(cwirc.dll,next,)           the next thing to do : see below

   The header gives the context the call is about (HexChat's "context") and
   the active window (where HexChat's find_context(NULL,NULL) points) :

     cid TAB target TAB server TAB active cid TAB active TAB active server
     TAB my nick TAB type TAB active type

   The types are HexChat's window types (1 server/status, 2 channel, 3
   query, 0 unknown : then they're guessed from the window's name). The
   plugin only sends CW to channels and queries.

   The plugin never calls into mIRC : what it wants done goes into a queue,
   which the script empties with $dll(cwirc.dll,next,) after each call. Each
   entry is one line, TAB separated :

     MSG TAB cid TAB target TAB text       send a message (quietly)
     NOTICE TAB cid TAB target TAB text    send a notice (quietly)
     ECHO TAB cid TAB target TAB text      show a line in a window

   (target "-" : none, the active window)

   The script sends them from variables, which mIRC doesn't evaluate again,
   so frames can hold "$", "%" or "|" safely.

   Strings are exchanged as UTF-16 (mUnicode) and converted to UTF-8.

   This program is distributed under the terms of the GNU General Public License
   See the COPYING file for details
*/
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

#include "common.h"
#include "hexchat-plugin.h"

/* plugin.c calls the API through the handle on Windows : the macros of
   hexchat-plugin.h would rename the functions below */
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

/* The plugin's entry points (plugin.c) */
int hexchat_plugin_init(hexchat_plugin *plugin_handle,char **plugin_name,
	char **plugin_desc,char **plugin_version,char *arg);
int hexchat_plugin_deinit(void);



/* mIRC's DLL interface */
typedef struct
{
  DWORD mVersion;
  HWND mHwnd;
  BOOL mKeep;
  BOOL mUnicode;
  DWORD mBeta;
  DWORD mBytes;
} LOADINFO;

#define MIRC_RESULT	3	/* Return code : data holds the $dll() result */

#define FIELD_SIZE	512
#define TEXT_SIZE	4096
#define MAX_HOOKS	32
#define QUEUE_SIZE	128
#define MAX_WORDS	32
#define HEADER_FIELDS	9



/* HexChat's contexts are (connection, window) pairs here */
struct context
{
  int cid;
  char target[FIELD_SIZE];
  char server[FIELD_SIZE];
  int type;		/* HexChat window type, 0 : unknown */
};

enum {HOOK_COMMAND,HOOK_PRINT,HOOK_TIMER};

struct _hexchat_hook
{
  int used;
  int type;
  char name[64];
  void *cb;
  void *userdata;
};

static hexchat_plugin plugin;
static struct _hexchat_hook hooks[MAX_HOOKS];
static int plugin_loaded=0;
static DWORD max_chars=900;		/* Room in data, from mBytes */

/* The contexts : the one the call is about, the active window, and one
   looked up by server and channel (a locked channel) */
static struct context ctx_call,ctx_active,ctx_found;
static struct context *ctx_current=&ctx_call;
static char my_nick[FIELD_SIZE];

/* Known connections : server name -> cid, learnt from the headers */
#define MAX_SERVERS 16
static struct {int cid; char server[FIELD_SIZE];} servers[MAX_SERVERS];

/* What the plugin wants done */
static char *queue[QUEUE_SIZE];
static int queue_head,queue_len;



/* ---- Strings ---- */

/* Split s (modified) on tabs into at most max fields. Return the count */
static int split(char *s,char **fields,int max)
{
  int n=0;

  fields[n++]=s;
  while(n<max && (s=strchr(s,'\t'))!=NULL)
  {
    *s++=0;
    fields[n++]=s;
  }
  return(n);
}



static void copy(char *dst,const char *src,size_t size)
{
  snprintf(dst,size,"%s",src?src:"");
}



/* ---- The action queue ---- */
static void enqueue(const char *what,const struct context *ctx,
	const char *target,const char *text)
{
  char *line;
  size_t size;

  if(queue_len>=QUEUE_SIZE)
    return;				/* The script isn't keeping up : drop it */
  size=strlen(what)+strlen(target)+strlen(text)+32;
  if((line=malloc(size))==NULL)
    return;
  /* mIRC's $gettok() skips empty fields : "-" stands for no target */
  snprintf(line,size,"%s\t%d\t%s\t%s",what,ctx->cid,target[0]?target:"-",
	text[0]?text:" ");
  queue[(queue_head+queue_len++)%QUEUE_SIZE]=line;
}



/* Remove the newline the plugin ends its lines with */
static void chomp(char *s)
{
  size_t n=strlen(s);

  while(n && (s[n-1]=='\n' || s[n-1]=='\r'))
    s[--n]=0;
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
      copy(hooks[i].name,name,sizeof(hooks[i].name));
      hooks[i].cb=cb;
      hooks[i].userdata=ud;
      return(&hooks[i]);
    }
  return(NULL);
}

static hexchat_hook *hexchat_hook_command(hexchat_plugin *ph,const char *name,
	int pri,int (*callb)(char *word[],char *word_eol[],void *user_data),
	const char *help_text,void *userdata)
{
  return(add_hook(HOOK_COMMAND,name,(void *)callb,userdata));
}

static hexchat_hook *hexchat_hook_print(hexchat_plugin *ph,const char *name,
	int pri,int (*callb)(char *word[],void *user_data),void *userdata)
{
  return(add_hook(HOOK_PRINT,name,(void *)callb,userdata));
}

static hexchat_hook *hexchat_hook_timer(hexchat_plugin *ph,int timeout,
	int (*callb)(void *user_data),void *userdata)
{
  /* The script calls "tick" every 10ms, which is what CWirc asks for */
  return(add_hook(HOOK_TIMER,"timer",(void *)callb,userdata));
}

static void *hexchat_unhook(hexchat_plugin *ph,hexchat_hook *hook)
{
  if(hook==NULL)
    return(NULL);
  hook->used=0;
  return(hook->userdata);
}

/* Show a line in the current context's window */
static void hexchat_print(hexchat_plugin *ph,const char *text)
{
  char buf[TEXT_SIZE],*line,*next;

  copy(buf,text,sizeof(buf));
  chomp(buf);
  for(line=buf;line!=NULL;line=next)	/* One ECHO per line */
  {
    if((next=strchr(line,'\n'))!=NULL)
      *next++=0;
    enqueue("ECHO",ctx_current,ctx_current->target,line);
  }
}

static void hexchat_printf(hexchat_plugin *ph,const char *format,...)
{
  char buf[TEXT_SIZE];
  va_list ap;

  va_start(ap,format);
  vsnprintf(buf,sizeof(buf),format,ap);
  va_end(ap);
  hexchat_print(ph,buf);
}

/* Call the print hooks for an event. Return what the plugin says */
static int run_print_hooks(const char *event,const char *word1,
	const char *word2)
{
  static char empty[]="";
  char *word[MAX_WORDS];
  char w1[FIELD_SIZE],w2[TEXT_SIZE];
  int i,eat=HEXCHAT_EAT_NONE;

  copy(w1,word1,sizeof(w1));
  copy(w2,word2,sizeof(w2));
  for(i=0;i<MAX_WORDS;i++)
    word[i]=empty;
  word[1]=w1;
  word[2]=w2;
  for(i=0;i<MAX_HOOKS;i++)
    if(hooks[i].used && hooks[i].type==HOOK_PRINT &&
	!strcmp(hooks[i].name,event))
      eat|=((int (*)(char **,void *))hooks[i].cb)(word,hooks[i].userdata);
  return(eat);
}

/* The plugin sends messages and notices with "MSG target text" and
   "NOTICE target text" : the rest (ADDBUTTON ...) doesn't apply */
static void hexchat_command(hexchat_plugin *ph,const char *command)
{
  char buf[TEXT_SIZE],*target,*text;
  int notice;

  copy(buf,command,sizeof(buf));
  notice=!_strnicmp(buf,"NOTICE ",7);
  if(!notice && _strnicmp(buf,"MSG ",4))
    return;
  target=buf+(notice?7:4);
  if((text=strchr(target,' '))==NULL)
    return;
  *text++=0;
  if(target[0]=='=')			/* DCC chat : not done here */
    target++;

  enqueue(notice?"NOTICE":"MSG",ctx_current,target,text);

  /* HexChat would show our message, and the plugin watches that to say
     "<nick> sending cw ..." : the script sends quietly, so tell it here */
  run_print_hooks(notice?"Notice Send":"Your Message",my_nick,text);
}

static void hexchat_commandf(hexchat_plugin *ph,const char *format,...)
{
  char buf[TEXT_SIZE];
  va_list ap;

  va_start(ap,format);
  vsnprintf(buf,sizeof(buf),format,ap);
  va_end(ap);
  hexchat_command(ph,buf);
}

static hexchat_context *hexchat_find_context(hexchat_plugin *ph,
	const char *servname,const char *channel)
{
  int i;

  /* The window in focus */
  if(channel==NULL)
    return((hexchat_context *)&ctx_active);

  if(!_stricmp(channel,ctx_active.target) &&
	(servname==NULL || !_stricmp(servname,ctx_active.server)))
    return((hexchat_context *)&ctx_active);

  /* A channel on a known connection */
  for(i=0;i<MAX_SERVERS;i++)
    if(servers[i].server[0] &&
	(servname==NULL || !_stricmp(servname,servers[i].server)))
    {
      ctx_found.cid=servers[i].cid;
      copy(ctx_found.server,servers[i].server,sizeof(ctx_found.server));
      copy(ctx_found.target,channel,sizeof(ctx_found.target));
      ctx_found.type=0;
      return((hexchat_context *)&ctx_found);
    }
  return(NULL);
}

static hexchat_context *hexchat_get_context(hexchat_plugin *ph)
{
  return((hexchat_context *)ctx_current);
}

static int hexchat_set_context(hexchat_plugin *ph,hexchat_context *ctx)
{
  if(ctx==NULL)
    return(0);
  ctx_current=(struct context *)ctx;
  return(1);
}

static const char *hexchat_get_info(hexchat_plugin *ph,const char *id)
{
  if(!strcmp(id,"channel"))
    return(ctx_current->target);
  if(!strcmp(id,"server"))
    return(ctx_current->server);
  if(!strcmp(id,"nick"))
    return(my_nick);
  return(NULL);
}

/* One list : "channels", over the contexts the plugin can have, for the type
   of their window (the plugin only sends CW to channels and queries). No
   "dcc" list : mIRC's DCC chats aren't reachable this way. */
struct _hexchat_list
{
  int next;
};

static struct context *const list_ctx[]={&ctx_call,&ctx_active,&ctx_found};
#define LIST_SIZE (int)(sizeof(list_ctx)/sizeof(list_ctx[0]))
static hexchat_list channels_list;

/* HexChat's window types : 1 server (here : the status window, and mIRC's
   other named windows, "Message Window" ... whose names have a space),
   2 channel, 3 query, 4 custom (@window). The script says ; when it
   couldn't, guess from the name */
static int window_type(const struct context *ctx)
{
  if(ctx->type>0)
    return(ctx->type);
  if(!ctx->target[0] || strchr(ctx->target,' ')!=NULL)
    return(1);
  if(ctx->target[0]=='@')
    return(4);
  if(strchr("#&!+",ctx->target[0])!=NULL)
    return(2);
  return(3);
}

static hexchat_list *hexchat_list_get(hexchat_plugin *ph,const char *name)
{
  if(strcmp(name,"channels"))
    return(NULL);
  channels_list.next=0;
  return(&channels_list);
}

static int hexchat_list_next(hexchat_plugin *ph,hexchat_list *xlist)
{
  if(xlist->next>=LIST_SIZE)
    return(0);
  xlist->next++;
  return(1);
}

static const char *hexchat_list_str(hexchat_plugin *ph,hexchat_list *xlist,
	const char *name)
{
  const struct context *ctx;

  if(xlist->next<1)
    return(NULL);
  ctx=list_ctx[xlist->next-1];
  if(!strcmp(name,"context"))
    return((const char *)ctx);
  if(!strcmp(name,"channel"))
    return(ctx->target);
  if(!strcmp(name,"server"))
    return(ctx->server);
  return(NULL);
}

static int hexchat_list_int(hexchat_plugin *ph,hexchat_list *xlist,
	const char *name)
{
  if(xlist->next<1)
    return(-1);
  if(!strcmp(name,"type"))
    return(window_type(list_ctx[xlist->next-1]));
  return(-1);
}

static void hexchat_list_free(hexchat_plugin *ph,hexchat_list *xlist)
{
}



/* ---- Calls from the script ---- */

/* Remember a connection's server name */
static void learn_server(int cid,const char *server)
{
  int i,free_slot=-1;

  if(!server[0])
    return;
  for(i=0;i<MAX_SERVERS;i++)
  {
    if(servers[i].cid==cid && servers[i].server[0])
    {
      copy(servers[i].server,server,sizeof(servers[i].server));
      return;
    }
    if(!servers[i].server[0] && free_slot==-1)
      free_slot=i;
  }
  if(free_slot!=-1)
  {
    servers[free_slot].cid=cid;
    copy(servers[free_slot].server,server,sizeof(servers[free_slot].server));
  }
}

/* Read the header fields into the contexts. Return the fields after it */
static char **read_header(char **fields,int n)
{
  static char empty[]="";
  int i;

  for(i=n;i<HEADER_FIELDS;i++)
    fields[i]=empty;
  ctx_call.cid=atoi(fields[0]);
  copy(ctx_call.target,fields[1],sizeof(ctx_call.target));
  copy(ctx_call.server,fields[2],sizeof(ctx_call.server));
  ctx_active.cid=atoi(fields[3]);
  copy(ctx_active.target,fields[4],sizeof(ctx_active.target));
  copy(ctx_active.server,fields[5],sizeof(ctx_active.server));
  copy(my_nick,fields[6],sizeof(my_nick));
  ctx_call.type=atoi(fields[7]);
  ctx_active.type=atoi(fields[8]);
  learn_server(ctx_call.cid,ctx_call.server);
  learn_server(ctx_active.cid,ctx_active.server);
  ctx_current=&ctx_call;
  return(fields+HEADER_FIELDS);
}

static void start_plugin(void)
{
  char *name,*desc,*version;

  if(plugin_loaded)
    return;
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
  plugin_loaded=hexchat_plugin_init(&plugin,&name,&desc,&version,NULL)==1;
}

/* /CW, /CWLOCK, /CWUNLOCK : name TAB arguments */
static const char *do_command(char **f)
{
  static char empty[]="";
  char *word[MAX_WORDS],*word_eol[MAX_WORDS];
  char line[TEXT_SIZE],args[TEXT_SIZE],*p;
  int i,n;

  /* word[1] is the command, word_eol[1] all of it, as HexChat does */
  snprintf(line,sizeof(line),"%s%s%s",f[0],f[1][0]?" ":"",f[1]);
  copy(args,line,sizeof(args));
  for(i=0;i<MAX_WORDS;i++)
    word[i]=word_eol[i]=empty;
  for(n=1,p=args;n<MAX_WORDS && *p;n++)
  {
    while(*p==' ')
      p++;
    if(!*p)
      break;
    word[n]=p;
    word_eol[n]=line+(p-args);
    if((p=strchr(p,' '))==NULL)
      break;
    *p++=0;
  }

  for(i=0;i<MAX_HOOKS;i++)
    if(hooks[i].used && hooks[i].type==HOOK_COMMAND &&
	!_stricmp(hooks[i].name,word[1]))
    {
      ((int (*)(char **,char **,void *))hooks[i].cb)(word,word_eol,
	hooks[i].userdata);
      return("1");
    }
  return("0");
}

/* An incoming message : type TAB nick TAB text. HexChat's events :
   "Channel Message", "Private Message", "Notice", "CTCP Generic" (whose
   words are the CTCP and the nick) */
static const char *do_event(char **f)
{
  int eat;

  if(!strcmp(f[0],"CTCP Generic") || !strcmp(f[0],"CTCP Generic to Channel"))
    eat=run_print_hooks(f[0],f[2],f[1]);
  else
    eat=run_print_hooks(f[0],f[1],f[2]);
  return(eat!=HEXCHAT_EAT_NONE?"1":"0");
}

static const char *do_tick(void)
{
  int i;

  for(i=0;i<MAX_HOOKS;i++)
    if(hooks[i].used && hooks[i].type==HOOK_TIMER)
    {
      ctx_current=&ctx_active;
      ((int (*)(void *))hooks[i].cb)(hooks[i].userdata);
    }
  return("");
}



/* Turn a call's data into UTF-8, run it, put the result back */
static int call(wchar_t *data,const char *(*fn)(char **),int with_args)
{
  static char in[TEXT_SIZE*2];
  char *fields[HEADER_FIELDS+4];
  const char *result;
  int n;

  WideCharToMultiByte(CP_UTF8,0,data,-1,in,sizeof(in),NULL,NULL);
  in[sizeof(in)-1]=0;
  start_plugin();
  n=split(in,fields,with_args?HEADER_FIELDS+3:HEADER_FIELDS);
  while(n<HEADER_FIELDS+3)
    fields[n++]="";
  result=fn(read_header(fields,HEADER_FIELDS));
  MultiByteToWideChar(CP_UTF8,0,result,-1,data,max_chars);
  data[max_chars-1]=0;
  return(MIRC_RESULT);
}

static const char *tick_fn(char **f)
{
  return(do_tick());
}



/* ---- The routines mIRC calls ---- */
void __stdcall LoadDll(LOADINFO *li)
{
  li->mKeep=TRUE;			/* Stay loaded between calls */
  li->mUnicode=TRUE;			/* UTF-16 strings */
  if(li->mBytes/sizeof(wchar_t)>16 && li->mBytes/sizeof(wchar_t)<max_chars)
    max_chars=li->mBytes/sizeof(wchar_t);
}

int __stdcall UnloadDll(int mTimeout)
{
  /* mIRC unloads DLLs that haven't been called for 10 minutes : not us */
  if(mTimeout==1)
    return(0);

  if(plugin_loaded)
    hexchat_plugin_deinit();
  plugin_loaded=0;
  while(queue_len)			/* Nobody will read these anymore */
  {
    free(queue[queue_head]);
    queue_head=(queue_head+1)%QUEUE_SIZE;
    queue_len--;
  }
  return(1);
}

int __stdcall command(HWND mWnd,HWND aWnd,wchar_t *data,wchar_t *parms,
	BOOL show,BOOL nopause)
{
  return(call(data,do_command,1));
}

int __stdcall event(HWND mWnd,HWND aWnd,wchar_t *data,wchar_t *parms,
	BOOL show,BOOL nopause)
{
  return(call(data,do_event,1));
}

int __stdcall tick(HWND mWnd,HWND aWnd,wchar_t *data,wchar_t *parms,
	BOOL show,BOOL nopause)
{
  return(call(data,tick_fn,0));
}

/* The next queued action, or nothing */
int __stdcall next(HWND mWnd,HWND aWnd,wchar_t *data,wchar_t *parms,
	BOOL show,BOOL nopause)
{
  data[0]=0;
  if(queue_len)
  {
    MultiByteToWideChar(CP_UTF8,0,queue[queue_head],-1,data,max_chars);
    data[max_chars-1]=0;
    free(queue[queue_head]);
    queue_head=(queue_head+1)%QUEUE_SIZE;
    queue_len--;
  }
  return(MIRC_RESULT);
}

/* The plugin's version, for the script */
int __stdcall version(HWND mWnd,HWND aWnd,wchar_t *data,wchar_t *parms,
	BOOL show,BOOL nopause)
{
  MultiByteToWideChar(CP_UTF8,0,VERSION,-1,data,max_chars);
  return(MIRC_RESULT);
}
