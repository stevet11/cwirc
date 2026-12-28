/* CWirc - platform services, POSIX version (Linux, BSD)
   (c) Steve Thielemann KX4XD - 2026

   This program is distributed under the terms of the GNU General Public License
   See the COPYING file for details
*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <signal.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <sys/time.h>
#include <sys/resource.h>

#include "platform.h"
#include "common.h"



/* ---- Time ---- */
void cwirc_sleep_ms(int ms)
{
  usleep(ms*1000);
}



/* ---- Background tasks : forked children ---- */
int cwirc_task_start(cwirc_task_t *task,int (*fn)(void *),void *arg)
{
  pid_t pid;

  switch((pid=fork()))
  {
  case -1:
    *task=0;
    return(-1);

  case 0:			/* I'm the child */
    _exit(fn(arg));
  }

  *task=pid;
  return(0);
}



void cwirc_task_wait(cwirc_task_t *task)
{
  if(*task>0)
    waitpid((pid_t)*task,NULL,0);
  *task=0;
}



int cwirc_task_done(cwirc_task_t *task)
{
  /* Reap only our own children, without blocking. Never wait() for any child:
     GTK/gdk-pixbuf (glycin) spawns image loader processes from its own
     threads and waits for them itself. */
  if(*task<=0)
    return(1);
  if(waitpid((pid_t)*task,NULL,WNOHANG)==(pid_t)*task)
  {
    *task=0;
    return(1);
  }
  return(0);
}



int cwirc_task_wait_ms(cwirc_task_t *task,int ms)
{
  for(;;)
  {
    if(cwirc_task_done(task))
      return(0);
    if(ms<=0)
      return(-1);
    usleep(10000);
    ms-=10;
  }
}



void cwirc_task_kill(cwirc_task_t *task)
{
  if(*task>0)
  {
    kill((pid_t)*task,SIGKILL);
    waitpid((pid_t)*task,NULL,0);
  }
  *task=0;
}



/* ---- Child programs ---- */
cwirc_proc_t cwirc_proc_spawn(const char *path,const char *const argv[],
	int search_path,FILE **out)
{
  int fds[2];
  pid_t pid;

  if(out!=NULL && pipe(fds))
    return(0);

  switch((pid=fork()))
  {
  case -1:
    if(out!=NULL)
    {
      close(fds[0]);
      close(fds[1]);
    }
    return(0);

  case 0:			/* I'm the child */
    if(out!=NULL)
    {
      /* Connect my stdout to the pipe and close the reading end */
      dup2(fds[1],1);
      close(fds[1]);
      close(fds[0]);
    }
    else
      /* Close the child's stdout so it doesn't trickle down to the HexChat
         window */
      close(1);

    execv(path,(char *const *)argv);
    if(search_path)
      execvp(argv[0],(char *const *)argv);
    printf("CWirc : error : cannot execute \"%s\".\n",path);
    fprintf(stderr,"Error : cannot execute \"%s\".\n",path);
    fflush(stdout);
    fflush(stderr);
    _exit(127);
  }

  if(out!=NULL)
  {
    close(fds[1]);
    if((*out=fdopen(fds[0],"r"))==NULL)
      close(fds[0]);
  }

  return(pid);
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
  if(proc>0)
    kill((pid_t)proc,force?SIGKILL:SIGHUP);
}



int cwirc_proc_id(cwirc_proc_t proc)
{
  return((int)proc);
}



/* ---- Signals ---- */
void cwirc_catch_exit_signals(void (*handler)(int))
{
  int sigs[]={SIGHUP,SIGINT,SIGPIPE,SIGIO,SIGPROF,SIGTERM,SIGUSR1,SIGUSR2,
		SIGVTALRM,SIGURG,-1};
  int i;

  for(i=0;sigs[i]!=-1;i++)
    signal(sigs[i],handler);
}



/* ---- Scheduling ---- */
static int normal_priority=-99;

void cwirc_priority_boost(void)
{
  /* Find out our current priority */
  errno=0;
  normal_priority=getpriority(PRIO_PROCESS,0);
  if(errno)			/* Error finding out the priority ? */
    normal_priority=-99;	/* Forget about the whole priority thing */

  /* Try to renice ourselves, then immediately drop root privileges. If this
     fails, it's not an error as the user would only install the frontend
     binary suid root to allow it to renice itself, to cure "scratchy" sound
     with low-end soundcards. */
  if(normal_priority!=-99)
    if(setpriority(PRIO_PROCESS,0,-20)){};
  if(setreuid(getuid(),getuid())){};
  if(setregid(getgid(),getgid())){};
}



void cwirc_priority_restore(void)
{
  if(normal_priority!=-99)
    if(setpriority(PRIO_PROCESS,0,normal_priority)){};
}



void cwirc_io_task_init(void)
{
}



void cwirc_io_task_exit(void)
{
}



/* ---- Files and directories ---- */
void cwirc_expand_path(char *dst,size_t size,const char *src)
{
  const char *home=getenv("HOME");

  if(src[0]=='~' && (src[1]=='/' || !src[1]) && home)
    snprintf(dst,size,"%s%s",home,src+1);
  else
    snprintf(dst,size,"%s",src);
}



const char *cwirc_rcfile_path(void)
{
  static char path[CWIRC_PATH_MAX];

  if(!path[0])
    cwirc_expand_path(path,sizeof(path),"~/.cwircrc");
  return(path);
}



int cwirc_user_dir(char *dst,size_t size)
{
  char config[CWIRC_PATH_MAX];

  cwirc_expand_path(config,sizeof(config),"~/.config");
  if(config[0]=='~')
    return(-1);
  cwirc_mkdir(config);
  snprintf(dst,size,"%s/cwirc",config);
  cwirc_mkdir(dst);
  return(cwirc_is_dir(dst)?0:-1);
}



int cwirc_mkdir(const char *path)
{
  return(mkdir(path,0755)==0?0:-1);
}



const char *cwirc_frontend_path(void)
{
  return(FRONTEND_PATH);
}



const char *cwirc_extensions_dir(void)
{
  return(EXTENSIONS_DIR);
}



int cwirc_is_dir(const char *path)
{
  struct stat st;

  return(stat(path,&st)==0 && S_ISDIR(st.st_mode));
}



int cwirc_is_file(const char *path)
{
  struct stat st;

  return(stat(path,&st)==0 && S_ISREG(st.st_mode));
}



int cwirc_is_executable(const char *path)
{
  return(cwirc_is_file(path) && !access(path,X_OK));
}



struct cwirc_dir
{
  DIR *d;
};

cwirc_dir *cwirc_dir_open(const char *path)
{
  cwirc_dir *dir;
  DIR *d;

  if((d=opendir(path))==NULL)
    return(NULL);
  if((dir=malloc(sizeof(*dir)))==NULL)
  {
    closedir(d);
    return(NULL);
  }
  dir->d=d;
  return(dir);
}



const char *cwirc_dir_next(cwirc_dir *dir)
{
  struct dirent *de;

  while((de=readdir(dir->d))!=NULL)
    if(strcmp(de->d_name,".") && strcmp(de->d_name,".."))
      return(de->d_name);
  return(NULL);
}



void cwirc_dir_close(cwirc_dir *dir)
{
  if(dir!=NULL)
  {
    closedir(dir->d);
    free(dir);
  }
}



int cwirc_getpid(void)
{
  return((int)getpid());
}
