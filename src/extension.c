/* CWirc - X-Chat plugin for sending and receiving raw morse code over IRC
   (c) Pierre-Philippe Coupard - 18/06/2003
   Changed by Steve Thielemann KX4XD - 2026 : HexChat, Windows, mIRC/AdiIRC, USB keyers
   (the changes since CWirc 2.0.0 are in the git history)

   CWirc extensions routines

   This program is distributed under the terms of the GNU General Public License
   See the COPYING file for details
*/
#include <stdio.h>
#include <string.h>

#include "types.h"
#include "cwirc.h"
#include "extension.h"
#include "ipc.h"
#include "common.h"
#include "platform.h"



/* Variables */
char cwirc_extensions[MAX_CWIRC_EXTENSIONS][FILENAME_MAX];
extern struct cwirc_extension_api *ext_sharedmem;	/* In frontend.c */
static cwirc_proc_t ext_proc=0;



/* Browse the CWirc extensions directory and store the names of the programs
   present there (without the .exe suffix on Windows) */
void get_available_cwirc_extensions(void)
{
  cwirc_dir *extdir;
  const char *name;
  char fullpathname[CWIRC_PATH_MAX];
  size_t len,suffixlen=strlen(CWIRC_EXE_SUFFIX);
  int i;
  
  /* Initialize the extensions table */
  for(i=0;i<MAX_CWIRC_EXTENSIONS;i++)
    cwirc_extensions[i][0]=0;

  /* Open the extensions directory */
  if((extdir=cwirc_dir_open(cwirc_extensions_dir()))==NULL)
    return;

  /* Browse the content of the directory */
  for(i=0;i<MAX_CWIRC_EXTENSIONS && (name=cwirc_dir_next(extdir))!=NULL;)
  {
    /* Is the directory entry an executable file ? */
    snprintf(fullpathname,sizeof(fullpathname),"%s%c%s",cwirc_extensions_dir(),
	CWIRC_PATH_SEP,name);
    len=strlen(name);
    if(cwirc_is_executable(fullpathname) && len>suffixlen &&
	len-suffixlen<FILENAME_MAX)
    {
      memcpy(cwirc_extensions[i],name,len-suffixlen);
      cwirc_extensions[i][len-suffixlen]=0;
      i++;
    }
  }

  /* Close the directory */
  cwirc_dir_close(extdir);
}



/* Execute an extension program, passing it "--cwirc" as first argument, and
   the extension API's shared memory id as second argument. If it's already
   running, stop it instead. Return NULL or an error message. */
char *exec_extension_program(char *fname,int ext_shmid)
{
  static char errmsg[64];
  char shmid_string[32];
  char fullpathname[CWIRC_PATH_MAX];
  const char *argv[4];

  /* If the extension we started earlier has already exited, forget it */
  cwirc_extension_poll();

  /* If an extension process is already running, clicking again stops it */
  if(ext_proc)
  {
    cwirc_proc_stop(ext_proc,0);
    ext_sharedmem->in_key=0;		/* Don't leave the key stuck down */
    return(NULL);
  }

  /* Spawn the extension program */
  snprintf(shmid_string,sizeof(shmid_string),"0x%0x",ext_shmid);
  snprintf(fullpathname,sizeof(fullpathname),"%s%c%s%s",cwirc_extensions_dir(),
	CWIRC_PATH_SEP,fname,CWIRC_EXE_SUFFIX);
  argv[0]=fname;
  argv[1]="--cwirc";
  argv[2]=shmid_string;
  argv[3]=NULL;
  if((ext_proc=cwirc_proc_spawn(fullpathname,argv,0,NULL))==0)
  {
    snprintf(errmsg,sizeof(errmsg),"Error : cannot start %s.",fname);
    return(errmsg);
  }

  ext_sharedmem->pid=cwirc_proc_id(ext_proc);
  
  return(NULL);
}



/* Notice when the extension program has exited. Called regularly. */
void cwirc_extension_poll(void)
{
  if(ext_proc && cwirc_proc_done(&ext_proc))
  {
    ext_proc=0;
    ext_sharedmem->pid=-1;
  }
}



/* If an extension program is running, stop it (when the frontend exits) */
void cwirc_stop_extension(void)
{
  cwirc_extension_poll();
  if(!ext_proc)
    return;

  /* Try nicely at first */
  cwirc_proc_stop(ext_proc,0);
  cwirc_sleep_ms(1000);

  /* If the process still isn't dead by now, be a little more persuasive */
  cwirc_extension_poll();
  if(ext_proc)
  {
    cwirc_proc_stop(ext_proc,1);
    cwirc_proc_wait(&ext_proc);
    ext_sharedmem->pid=-1;
  }
  ext_sharedmem->in_key=0;
}
