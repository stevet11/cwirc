/* CWirc - platform services, Windows version
   (c) Steve Thielemann KX4XD - 2026

   Paths are UTF-8 everywhere in CWirc ; they're converted to UTF-16 for the
   wide Windows APIs here. (The frontend and the extensions also run with the
   UTF-8 code page, set in their manifest, so the C library's fopen() takes
   UTF-8 too.)

   Install layout (everything in HexChat's per-user addons folder) :

     %APPDATA%\HexChat\addons\cwirc.dll                      the plugin
     %APPDATA%\HexChat\addons\cwirc\cwirc_frontend.exe       the frontend
     %APPDATA%\HexChat\addons\cwirc\extensions\*.exe          extensions

   Settings go into %APPDATA%\CWirc.

   This program is distributed under the terms of the GNU General Public License
   See the COPYING file for details
*/
#include <windows.h>
#include <mmsystem.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <io.h>
#include <fcntl.h>

#include "platform.h"
#include "common.h"



/* ---- UTF-8 <-> UTF-16 ---- */
static wchar_t *widen(const char *s)
{
  wchar_t *w;
  int n;

  if((n=MultiByteToWideChar(CP_UTF8,0,s,-1,NULL,0))<=0)
    return(NULL);
  if((w=malloc(n*sizeof(wchar_t)))==NULL)
    return(NULL);
  MultiByteToWideChar(CP_UTF8,0,s,-1,w,n);
  return(w);
}



static void narrow(char *dst,size_t size,const wchar_t *w)
{
  if(!WideCharToMultiByte(CP_UTF8,0,w,-1,dst,(int)size,NULL,NULL))
    dst[0]=0;
}



/* Get an environment variable as UTF-8. Return 0 or -1 */
static int get_env(const wchar_t *var,char *dst,size_t size)
{
  wchar_t buf[CWIRC_PATH_MAX];
  DWORD n;

  n=GetEnvironmentVariableW(var,buf,CWIRC_PATH_MAX);
  if(n==0 || n>=CWIRC_PATH_MAX)
    return(-1);
  narrow(dst,size,buf);
  return(dst[0]?0:-1);
}



/* ---- Time ---- */
void cwirc_sleep_ms(int ms)
{
  Sleep(ms);
}



/* ---- Background tasks : threads ---- */
struct task_start
{
  int (*fn)(void *);
  void *arg;
};

static DWORD WINAPI task_thread(LPVOID p)
{
  struct task_start ts=*(struct task_start *)p;

  free(p);
  return((DWORD)ts.fn(ts.arg));
}



int cwirc_task_start(cwirc_task_t *task,int (*fn)(void *),void *arg)
{
  struct task_start *ts;
  HANDLE h;

  *task=0;
  if((ts=malloc(sizeof(*ts)))==NULL)
    return(-1);
  ts->fn=fn;
  ts->arg=arg;
  if((h=CreateThread(NULL,0,task_thread,ts,0,NULL))==NULL)
  {
    free(ts);
    return(-1);
  }

  *task=(cwirc_task_t)h;
  return(0);
}



void cwirc_task_wait(cwirc_task_t *task)
{
  if(*task)
  {
    WaitForSingleObject((HANDLE)*task,INFINITE);
    CloseHandle((HANDLE)*task);
  }
  *task=0;
}



int cwirc_task_wait_ms(cwirc_task_t *task,int ms)
{
  if(!*task)
    return(0);
  if(WaitForSingleObject((HANDLE)*task,ms<0?0:(DWORD)ms)==WAIT_OBJECT_0)
  {
    CloseHandle((HANDLE)*task);
    *task=0;
    return(0);
  }
  return(-1);
}



void cwirc_task_kill(cwirc_task_t *task)
{
  /* TerminateThread() could leave locks held, inside HexChat or mIRC : wait */
  cwirc_task_wait(task);
}



int cwirc_task_done(cwirc_task_t *task)
{
  if(!*task)
    return(1);
  if(WaitForSingleObject((HANDLE)*task,0)==WAIT_OBJECT_0)
  {
    CloseHandle((HANDLE)*task);
    *task=0;
    return(1);
  }
  return(0);
}



/* ---- Child programs ---- */

/* Append an argument to a command line, quoted the way the C runtime's
   argument parser expects */
static void append_arg(wchar_t *cmd,size_t size,const wchar_t *arg)
{
  size_t len=wcslen(cmd);
  int backslashes;

  if(len && len<size-1)
    cmd[len++]=L' ';
  if(len<size-1)
    cmd[len++]=L'"';
  for(;*arg && len<size-3;arg++)
  {
    for(backslashes=0;*arg==L'\\';arg++)
      backslashes++;
    if(!*arg)
    {
      /* Double backslashes before the closing quote */
      while(backslashes-- && len<size-3)
      {
        cmd[len++]=L'\\';
        cmd[len++]=L'\\';
      }
      break;
    }
    if(*arg==L'"')
    {
      backslashes=backslashes*2+1;
      while(backslashes-- && len<size-3)
        cmd[len++]=L'\\';
    }
    else
      while(backslashes-- && len<size-3)
        cmd[len++]=L'\\';
    cmd[len++]=*arg;
  }
  cmd[len++]=L'"';
  cmd[len]=0;
}



cwirc_proc_t cwirc_proc_spawn(const char *path,const char *const argv[],
	int search_path,FILE **out)
{
  wchar_t cmd[4096];
  wchar_t *wpath,*warg;
  STARTUPINFOEXW si;
  PROCESS_INFORMATION pi;
  SECURITY_ATTRIBUTES sa;
  HANDLE rd=NULL,wr=NULL;
  SIZE_T attrsize=0;
  LPPROC_THREAD_ATTRIBUTE_LIST attrs=NULL;
  BOOL ok;
  int fd,i;

  /* Build the command line */
  cmd[0]=0;
  for(i=0;argv[i]!=NULL;i++)
  {
    /* argv[0] is the program itself : use the full path */
    if((warg=widen(i==0?path:argv[i]))==NULL)
      return(0);
    append_arg(cmd,sizeof(cmd)/sizeof(cmd[0]),warg);
    free(warg);
  }

  memset(&si,0,sizeof(si));
  si.StartupInfo.cb=sizeof(si);

  if(out!=NULL)
  {
    /* Pipe for the child's stdout and stderr. Only the write end is
       inheritable, and only it is handed to the child. */
    sa.nLength=sizeof(sa);
    sa.lpSecurityDescriptor=NULL;
    sa.bInheritHandle=TRUE;
    if(!CreatePipe(&rd,&wr,&sa,0))
      return(0);
    SetHandleInformation(rd,HANDLE_FLAG_INHERIT,0);

    InitializeProcThreadAttributeList(NULL,1,0,&attrsize);
    if((attrs=malloc(attrsize))==NULL ||
	!InitializeProcThreadAttributeList(attrs,1,0,&attrsize) ||
	!UpdateProcThreadAttribute(attrs,0,PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
	&wr,sizeof(wr),NULL,NULL))
    {
      free(attrs);
      CloseHandle(rd);
      CloseHandle(wr);
      return(0);
    }
    si.lpAttributeList=attrs;
    si.StartupInfo.dwFlags=STARTF_USESTDHANDLES;
    si.StartupInfo.hStdInput=NULL;
    si.StartupInfo.hStdOutput=wr;
    si.StartupInfo.hStdError=wr;
  }

  if((wpath=widen(path))==NULL)
    ok=FALSE;
  else
  {
    ok=CreateProcessW(wpath,cmd,NULL,NULL,out!=NULL,
	CREATE_NO_WINDOW|(out!=NULL?EXTENDED_STARTUPINFO_PRESENT:0),NULL,NULL,
	&si.StartupInfo,&pi);
    free(wpath);
  }

  /* Not found there : look for argv[0] in the PATH */
  if(!ok && search_path)
  {
    cmd[0]=0;
    for(i=0;argv[i]!=NULL;i++)
    {
      if((warg=widen(argv[i]))==NULL)
        break;
      append_arg(cmd,sizeof(cmd)/sizeof(cmd[0]),warg);
      free(warg);
    }
    ok=CreateProcessW(NULL,cmd,NULL,NULL,out!=NULL,
	CREATE_NO_WINDOW|(out!=NULL?EXTENDED_STARTUPINFO_PRESENT:0),NULL,NULL,
	&si.StartupInfo,&pi);
  }

  if(attrs!=NULL)
  {
    DeleteProcThreadAttributeList(attrs);
    free(attrs);
  }
  if(wr!=NULL)
    CloseHandle(wr);

  if(!ok)
  {
    if(rd!=NULL)
      CloseHandle(rd);
    return(0);
  }
  CloseHandle(pi.hThread);

  if(out!=NULL)
  {
    *out=NULL;
    if((fd=_open_osfhandle((intptr_t)rd,_O_RDONLY|_O_TEXT))==-1)
      CloseHandle(rd);
    else if((*out=_fdopen(fd,"r"))==NULL)
      _close(fd);
  }

  return((cwirc_proc_t)pi.hProcess);
}



int cwirc_proc_done(cwirc_proc_t *proc)
{
  return(cwirc_task_done(proc));
}



void cwirc_proc_wait(cwirc_proc_t *proc)
{
  cwirc_task_wait(proc);
}



void cwirc_proc_stop(cwirc_proc_t proc,int force)
{
  (void)force;
  if(proc)
    TerminateProcess((HANDLE)proc,1);
}



int cwirc_proc_id(cwirc_proc_t proc)
{
  return(proc?(int)GetProcessId((HANDLE)proc):-1);
}



/* ---- Signals ---- */
void cwirc_catch_exit_signals(void (*handler)(int))
{
  /* Nothing to do : the watchdog is a thread inside HexChat, whose signal
     handling we must not touch, and the frontend is stopped through the
     shared memory block */
  (void)handler;
}



/* ---- Scheduling ---- */
void cwirc_priority_boost(void)
{
}



void cwirc_priority_restore(void)
{
}



void cwirc_io_task_init(void)
{
  /* 1ms timer resolution and a high priority for the audio thread */
  timeBeginPeriod(1);
  SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_TIME_CRITICAL);
}



void cwirc_io_task_exit(void)
{
  timeEndPeriod(1);
}



/* ---- Files and directories ---- */
void cwirc_expand_path(char *dst,size_t size,const char *src)
{
  char home[CWIRC_PATH_MAX];

  if(src[0]=='~' && (src[1]=='/' || src[1]=='\\' || !src[1]) &&
	!get_env(L"USERPROFILE",home,sizeof(home)))
    snprintf(dst,size,"%s%s",home,src+1);
  else
    snprintf(dst,size,"%s",src);
}



int cwirc_user_dir(char *dst,size_t size)
{
  char appdata[CWIRC_PATH_MAX];

  if(get_env(L"APPDATA",appdata,sizeof(appdata)))
  {
    cwirc_expand_path(appdata,sizeof(appdata),"~\\AppData\\Roaming");
    if(appdata[0]=='~')
      return(-1);
  }
  snprintf(dst,size,"%s\\CWirc",appdata);
  cwirc_mkdir(dst);
  return(cwirc_is_dir(dst)?0:-1);
}



const char *cwirc_rcfile_path(void)
{
  static char path[CWIRC_PATH_MAX];
  char dir[CWIRC_PATH_MAX];

  if(!path[0])
  {
    if(cwirc_user_dir(dir,sizeof(dir)))
      snprintf(path,sizeof(path),"cwircrc");
    else
      snprintf(path,sizeof(path),"%s\\cwircrc",dir);
  }
  return(path);
}



int cwirc_mkdir(const char *path)
{
  wchar_t *w;
  BOOL ok;

  if((w=widen(path))==NULL)
    return(-1);
  ok=CreateDirectoryW(w,NULL);
  free(w);
  return(ok?0:-1);
}



/* Directory of the module (DLL or EXE) this code is linked into */
static void module_dir(char *dst,size_t size)
{
  HMODULE hm=NULL;
  wchar_t buf[CWIRC_PATH_MAX];
  wchar_t *p;

  dst[0]=0;
  if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|
	GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,(LPCWSTR)module_dir,&hm))
    return;
  if(!GetModuleFileNameW(hm,buf,CWIRC_PATH_MAX) ||
	GetLastError()==ERROR_INSUFFICIENT_BUFFER)
    return;
  if((p=wcsrchr(buf,L'\\'))!=NULL)
    *p=0;
  narrow(dst,size,buf);
}



/* The frontend sits in a "cwirc" folder next to the plugin DLL (HexChat would
   try to load anything in its addons folder), or right next to it. */
const char *cwirc_frontend_path(void)
{
  static char path[CWIRC_PATH_MAX];
  char dir[CWIRC_PATH_MAX];

  if(!path[0])
  {
    module_dir(dir,sizeof(dir));
    snprintf(path,sizeof(path),"%s\\cwirc\\%s.exe",dir,FRONTEND);
    if(!cwirc_is_file(path))
    {
      char alt[CWIRC_PATH_MAX];

      snprintf(alt,sizeof(alt),"%s\\%s.exe",dir,FRONTEND);
      if(cwirc_is_file(alt))
        snprintf(path,sizeof(path),"%s",alt);
    }
  }
  return(path);
}



/* Extensions are in the "extensions" folder next to the frontend */
const char *cwirc_extensions_dir(void)
{
  static char path[CWIRC_PATH_MAX];
  char dir[CWIRC_PATH_MAX];

  if(!path[0])
  {
    module_dir(dir,sizeof(dir));
    snprintf(path,sizeof(path),"%s\\extensions",dir);
  }
  return(path);
}



static DWORD attributes(const char *path)
{
  wchar_t *w;
  DWORD a;

  if((w=widen(path))==NULL)
    return(INVALID_FILE_ATTRIBUTES);
  a=GetFileAttributesW(w);
  free(w);
  return(a);
}



int cwirc_is_dir(const char *path)
{
  DWORD a=attributes(path);

  return(a!=INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY));
}



int cwirc_is_file(const char *path)
{
  DWORD a=attributes(path);

  return(a!=INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY));
}



int cwirc_is_executable(const char *path)
{
  size_t len=strlen(path);

  return(len>4 && !_stricmp(path+len-4,".exe") && cwirc_is_file(path));
}



struct cwirc_dir
{
  HANDLE h;
  WIN32_FIND_DATAW fd;
  int first;
  char name[MAX_PATH*3];
};

cwirc_dir *cwirc_dir_open(const char *path)
{
  cwirc_dir *dir;
  char pattern[CWIRC_PATH_MAX];
  wchar_t *w;

  snprintf(pattern,sizeof(pattern),"%s\\*",path);
  if((w=widen(pattern))==NULL)
    return(NULL);
  if((dir=malloc(sizeof(*dir)))==NULL)
  {
    free(w);
    return(NULL);
  }
  dir->h=FindFirstFileW(w,&dir->fd);
  free(w);
  if(dir->h==INVALID_HANDLE_VALUE)
  {
    free(dir);
    return(NULL);
  }
  dir->first=1;
  return(dir);
}



const char *cwirc_dir_next(cwirc_dir *dir)
{
  for(;;)
  {
    if(!dir->first && !FindNextFileW(dir->h,&dir->fd))
      return(NULL);
    dir->first=0;
    if(wcscmp(dir->fd.cFileName,L".") && wcscmp(dir->fd.cFileName,L".."))
    {
      narrow(dir->name,sizeof(dir->name),dir->fd.cFileName);
      return(dir->name);
    }
  }
}



void cwirc_dir_close(cwirc_dir *dir)
{
  if(dir!=NULL)
  {
    FindClose(dir->h);
    free(dir);
  }
}



int cwirc_getpid(void)
{
  return((int)GetCurrentProcessId());
}
