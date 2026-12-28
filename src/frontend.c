/* CWirc - X-Chat plugin for sending and receiving raw morse code over IRC
   (c) Pierre-Philippe Coupard - 18/06/2003
   Changed by Steve Thielemann KX4XD - 2026 : HexChat, Windows, mIRC/AdiIRC, USB keyers
   (the changes since CWirc 2.0.0 are in the git history)

   Frontend application.

   This program is distributed under the terms of the GNU General Public License
   See the COPYING file for details
*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <signal.h>

#include "types.h"
#include "cwirc.h"
#include "common.h"
#include "rcfile.h"
#include "cwio.h"
#include "gui.h"
#include "extension.h"
#include "ipc.h"
#include "platform.h"



/* Global variables */
struct cwirc_shm_block *sharedmem;
int shmid;
int ext_shmid;		/* Extension API's shared memory id */
struct cwirc_extension_api *ext_sharedmem;



/* Prototypes */
static void clean_exit_hdlr(int nothing);



/* Main Function */
int main(int argc,char *argv[])
{
  char *errmsg;
  char *end=NULL;
  int i;

  /* What we print goes to the plugin through a pipe : don't hold it back */
  setvbuf(stdout,NULL,_IONBF,0);

  /* Try to get a better priority for the I/O process, drop privileges */
  cwirc_priority_boost();

  /* We need one argument only, and it needs to be the shared memory id
     (which can be 0 with System V IPC) */
  if(argc==2)
    shmid=strtol(argv[1],&end,0);
  if(argc!=2 || end==argv[1] || *end)
  {
    printf("Error: %s is a frontend for the CWirc HexChat plugin.\n",argv[0]);
    printf("       It cannot be used as a standalone application.\n");
    cwirc_sleep_ms(250);
    return(-1);
  }

  /* Attach to the shared memory block */
  if((sharedmem=(struct cwirc_shm_block *)cwirc_shm_attach(shmid))
	==(struct cwirc_shm_block *)-1)
  {
    printf("CWirc (frontend) : error : can't attach to the shared memory.\n");
    cwirc_sleep_ms(250);
    return(-1);
  }

  /* Check the plugin's version number against ours */
  if(strncmp(sharedmem->version,VERSION,strlen(VERSION)))
  {
    printf("CWirc (frontend) : error : plugin/frontend version mismatch.\n");
    cwirc_sleep_ms(250);
    return(-1);
  }

  sharedmem->mouseinputbutton0=0;
  sharedmem->mouseinputbutton1=0;
  sharedmem->cwcodeset=0;
  sharedmem->decoded_msg_buf[0]=0;
  sharedmem->decoded_msg_buf_char_markers[0]=0;
  sharedmem->decoded_msg_wpm=-1;
  sharedmem->decoded_msg_updated=0;
  sharedmem->reset_decoder=0;
  sharedmem->sidetone_mode=0;

  /* Read/check the config file */
  if((errmsg=cwirc_parse_rcfile(cwirc_rcfile_path()))!=NULL)
  {
    printf("CWirc : error : %s\n",errmsg);
    cwirc_shm_detach(sharedmem);
    cwirc_sleep_ms(250);
    return(-1);
  }

  /* Seed the RNG with something vaguely random */
  srand(time(NULL));

  /* Create a shared memory block for the extension API */
  while((i=rand())==shmid);
  if((ext_shmid=cwirc_shm_alloc(i,sizeof(struct cwirc_extension_api)))==-1)
  {
    printf("CWirc : error : can't create shared memory for the extension API\n");
    cwirc_shm_detach(sharedmem);
    cwirc_sleep_ms(250);
    return(-1);
  }

  /* Attach to the extension API's shared memory block */
  if((ext_sharedmem=(struct cwirc_extension_api *)cwirc_shm_attach(ext_shmid))
	==(struct cwirc_extension_api *)-1)
  {
    printf("CWirc (frontend) : error : can't attach to the extension API's "
    		"shared memory\n");
    cwirc_shm_free(ext_shmid);
    cwirc_shm_detach(sharedmem);
    cwirc_sleep_ms(250);
    return(-1);
  }

  /* Create 2 semaphores to sync an extension program and allow it to safely
     get audio out of the extension API's audio buffer */
  while((i=rand())==sharedmem->semid);
  if((ext_sharedmem->semid=cwirc_sem_create(i,2))==-1)
  {
    printf("CWirc (frontend) : error : can't create sync semaphores for the "
		"extension API\n");
    cwirc_shm_detach(ext_sharedmem);
    cwirc_shm_free(ext_shmid);
    cwirc_shm_detach(sharedmem);
    cwirc_sleep_ms(250);
    return(-1);
  }

  /* Acquire the 2 semaphores before any extension program has a chance to
     start */
  for(i=0;i<2;i++)
    if(cwirc_sem_P(ext_sharedmem->semid,i)!=0)
    {
      printf("CWirc (frontend) : error : can't acquire sync semaphore #%d for "
      		"the extension API\n",i);
      cwirc_shm_detach(ext_sharedmem);
      cwirc_shm_free(ext_shmid);
      cwirc_shm_detach(sharedmem);
      cwirc_sleep_ms(250);
      return(-1);
    }

  /* Initialize the extension API */
  ext_sharedmem->out_audiobuf_start=0;
  ext_sharedmem->out_audiobuf_end=0;
  ext_sharedmem->in_key=0;
  ext_sharedmem->pid=-1;

  /* Make sure we catch termination signals to exit cleanly */
  cwirc_catch_exit_signals(clean_exit_hdlr);

  /* Spawn the I/O process */
  if(cwirc_spawn_io_process(shmid,ext_shmid)==-1)
  {
    printf("CWirc : error : can't spawn I/O process.\n");
    cwirc_sem_destroy(ext_sharedmem->semid);
    cwirc_shm_detach(ext_sharedmem);
    cwirc_shm_free(ext_shmid);
    cwirc_shm_detach(sharedmem);
    cwirc_sleep_ms(250);
    return(-1);
  }

  /* The I/O process is running, possibly with nicer priority. The user
     interface doesn't need that however, so renice ourselves down now. */
  cwirc_priority_restore();

  printf("CWirc enabled!\n");
  fflush(stdout);

  /* Run the user interface */
  cwirc_ui(ext_shmid);

  /* We're stopping anyway : from now on, termination signals must not reach
     clean_exit_hdlr(), which would write to the shared memory after we
     detach it */
  cwirc_catch_exit_signals(SIG_IGN);

  /* If an extension program is running, stop it */
  cwirc_stop_extension();

  /* Wait for the I/O process to finish */
  sharedmem->stop_frontend=1;
  cwirc_wait_io_process();

  /* Clean things up */
  cwirc_sem_destroy(ext_sharedmem->semid);
  cwirc_shm_detach(ext_sharedmem);
  cwirc_shm_free(ext_shmid);
  cwirc_shm_detach(sharedmem);

  return(0);
}



/* Called regularly by the user interface : notice when the I/O process or
   the extension program have exited */
void cwirc_frontend_poll(void)
{
  if(cwirc_io_process_done())
    sharedmem->stop_frontend=1;	/* I/O process died : terminate frontend */

  cwirc_extension_poll();
}



/* Signal handler to make sure we reap the I/O process before dying. */
static void clean_exit_hdlr(int nothing)
{
  /* Terminate the I/O process. */
  sharedmem->stop_frontend=1;
}
