/* CWirc - IPC routines, Windows version
   (c) Steve Thielemann KX4XD - 2026

   The rest of CWirc identifies shared memory blocks and semaphore sets by an
   int, as with System V IPC. Here that int names Windows objects in the
   session namespace :

     shared memory : Local\cwirc-shm-<id>      (file mapping on the page file)
     semaphores    : Local\cwirc-sem-<id>-<n>  (one semaphore per member)

   Named objects only live while some process holds a handle, so the creator
   keeps its handles until cwirc_shm_free()/cwirc_sem_destroy(). Other
   processes open them by name the first time they use them.

   Attaching the same block twice in one process returns the same view (the
   frontend's GUI and I/O thread share their process) and detaching only
   unmaps it on the last detach.

   This program is distributed under the terms of the GNU General Public License
   See the COPYING file for details
*/
#include <windows.h>
#include <stdio.h>

#include "ipc.h"



#define MAX_SHM		8
#define MAX_SEMSETS	8
#define MAX_SEMS	8

struct shm_entry
{
  int id;
  HANDLE owner;		/* Creator's handle (keeps the mapping alive) */
  HANDLE map;		/* Handle used for our view */
  void *view;
  int refs;
};

struct semset_entry
{
  int id;
  int nb;
  int owner;		/* We created it */
  HANDLE sem[MAX_SEMS];
};

static struct shm_entry shms[MAX_SHM];
static struct semset_entry semsets[MAX_SEMSETS];
static SRWLOCK lock=SRWLOCK_INIT;
static LONG id_counter=0;



static void shm_name(char *buf,size_t size,int id)
{
  snprintf(buf,size,"Local\\cwirc-shm-%08x",(unsigned)id);
}



static void sem_name(char *buf,size_t size,int id,int n)
{
  snprintf(buf,size,"Local\\cwirc-sem-%08x-%d",(unsigned)id,n);
}



/* A fresh, positive, non-zero id */
static int new_id(int key)
{
  unsigned v;

  v=(unsigned)GetCurrentProcessId()*2654435761u ^ (unsigned)GetTickCount()
	^ ((unsigned)InterlockedIncrement(&id_counter)<<20) ^ (unsigned)key;
  v&=0x7fffffff;
  return(v?(int)v:1);
}



/* ---- Semaphores ---- */

static struct semset_entry *find_semset(int id)
{
  int i;

  for(i=0;i<MAX_SEMSETS;i++)
    if(semsets[i].nb && semsets[i].id==id)
      return(&semsets[i]);
  return(NULL);
}



static struct semset_entry *free_semset(void)
{
  int i;

  for(i=0;i<MAX_SEMSETS;i++)
    if(!semsets[i].nb)
      return(&semsets[i]);
  return(NULL);
}



/* Create a semaphore set, each member initialized to 1 */
int cwirc_sem_create(int key,int nb_sems)
{
  struct semset_entry *e;
  char name[64];
  int tries,id,i;

  if(nb_sems<1 || nb_sems>MAX_SEMS)
    return(-1);

  AcquireSRWLockExclusive(&lock);
  if((e=free_semset())==NULL)
  {
    ReleaseSRWLockExclusive(&lock);
    return(-1);
  }

  for(tries=0;tries<16;tries++)
  {
    id=new_id(key+tries);
    for(i=0;i<nb_sems;i++)
    {
      sem_name(name,sizeof(name),id,i);
      e->sem[i]=CreateSemaphoreA(NULL,1,0x7fffffff,name);
      if(e->sem[i]==NULL || GetLastError()==ERROR_ALREADY_EXISTS)
      {
        /* Name clash or failure : undo and pick another id */
        if(e->sem[i]!=NULL)
          CloseHandle(e->sem[i]);
        while(i--)
          CloseHandle(e->sem[i]);
        break;
      }
    }
    if(i==nb_sems)
    {
      e->id=id;
      e->nb=nb_sems;
      e->owner=1;
      ReleaseSRWLockExclusive(&lock);
      return(id);
    }
  }

  ReleaseSRWLockExclusive(&lock);
  return(-1);
}



/* Get the handle of a semaphore, opening the set by name if needed */
static HANDLE get_sem(int semid,int semnum)
{
  struct semset_entry *e;
  HANDLE h=NULL;
  char name[64];

  if(semnum<0 || semnum>=MAX_SEMS)
    return(NULL);

  AcquireSRWLockShared(&lock);
  if((e=find_semset(semid))!=NULL && semnum<e->nb)
    h=e->sem[semnum];
  ReleaseSRWLockShared(&lock);
  if(h!=NULL)
    return(h);

  /* Not known to this process yet : open it */
  AcquireSRWLockExclusive(&lock);
  if((e=find_semset(semid))==NULL)
  {
    if((e=free_semset())==NULL)
    {
      ReleaseSRWLockExclusive(&lock);
      return(NULL);
    }
    e->id=semid;
    e->owner=0;
    e->nb=0;
  }
  while(e->nb<=semnum)
  {
    sem_name(name,sizeof(name),semid,e->nb);
    if((e->sem[e->nb]=OpenSemaphoreA(SEMAPHORE_MODIFY_STATE|SYNCHRONIZE,FALSE,
	name))==NULL)
      break;
    e->nb++;
  }
  h=semnum<e->nb?e->sem[semnum]:NULL;
  ReleaseSRWLockExclusive(&lock);

  return(h);
}



/* Decrement a semaphore == P() */
int cwirc_sem_dec(int semid,int semnum)
{
  HANDLE h;

  if((h=get_sem(semid,semnum))==NULL)
    return(-1);
  return(WaitForSingleObject(h,INFINITE)==WAIT_OBJECT_0?0:-1);
}



/* Increment a semaphore == V() */
int cwirc_sem_inc(int semid,int semnum)
{
  HANDLE h;

  if((h=get_sem(semid,semnum))==NULL)
    return(-1);
  return(ReleaseSemaphore(h,1,NULL)?0:-1);
}



/* Destroy the semaphore set : close our handles. The objects disappear when
   the last process using them closes its handles. */
int cwirc_sem_destroy(int semid)
{
  struct semset_entry *e;
  int i;

  AcquireSRWLockExclusive(&lock);
  if((e=find_semset(semid))==NULL)
  {
    ReleaseSRWLockExclusive(&lock);
    return(-1);
  }
  for(i=0;i<e->nb;i++)
    CloseHandle(e->sem[i]);
  e->nb=0;
  e->id=0;
  ReleaseSRWLockExclusive(&lock);

  return(0);
}



/* ---- Shared memory ---- */

static struct shm_entry *find_shm_id(int id)
{
  int i;

  for(i=0;i<MAX_SHM;i++)
    if(shms[i].id==id && (shms[i].owner!=NULL || shms[i].view!=NULL))
      return(&shms[i]);
  return(NULL);
}



static struct shm_entry *find_shm_view(void *view)
{
  int i;

  for(i=0;i<MAX_SHM;i++)
    if(shms[i].view==view && view!=NULL)
      return(&shms[i]);
  return(NULL);
}



static struct shm_entry *free_shm(void)
{
  int i;

  for(i=0;i<MAX_SHM;i++)
    if(shms[i].owner==NULL && shms[i].view==NULL)
      return(&shms[i]);
  return(NULL);
}



/* Allocate a shared memory block (zero-filled). Return its id or -1 */
int cwirc_shm_alloc(int key,int size)
{
  struct shm_entry *e;
  char name[64];
  HANDLE h;
  int tries,id;

  AcquireSRWLockExclusive(&lock);
  if((e=free_shm())==NULL)
  {
    ReleaseSRWLockExclusive(&lock);
    return(-1);
  }

  for(tries=0;tries<16;tries++)
  {
    id=new_id(key+tries);
    shm_name(name,sizeof(name),id);
    h=CreateFileMappingA(INVALID_HANDLE_VALUE,NULL,PAGE_READWRITE,0,
	(DWORD)size,name);
    if(h==NULL)
      break;
    if(GetLastError()==ERROR_ALREADY_EXISTS)
    {
      CloseHandle(h);
      continue;
    }
    e->id=id;
    e->owner=h;
    e->map=NULL;
    e->view=NULL;
    e->refs=0;
    ReleaseSRWLockExclusive(&lock);
    return(id);
  }

  ReleaseSRWLockExclusive(&lock);
  return(-1);
}



/* Attach the shared memory block. Return a pointer to it, or (void *)-1 */
void *cwirc_shm_attach(int shmid)
{
  struct shm_entry *e;
  char name[64];
  HANDLE h;
  void *view;

  AcquireSRWLockExclusive(&lock);

  /* Already attached in this process : share the view */
  if((e=find_shm_id(shmid))!=NULL && e->view!=NULL)
  {
    e->refs++;
    view=e->view;
    ReleaseSRWLockExclusive(&lock);
    return(view);
  }

  if(e==NULL && (e=free_shm())==NULL)
  {
    ReleaseSRWLockExclusive(&lock);
    return((void *)-1);
  }

  shm_name(name,sizeof(name),shmid);
  if((h=OpenFileMappingA(FILE_MAP_ALL_ACCESS,FALSE,name))==NULL)
  {
    ReleaseSRWLockExclusive(&lock);
    return((void *)-1);
  }
  if((view=MapViewOfFile(h,FILE_MAP_ALL_ACCESS,0,0,0))==NULL)
  {
    CloseHandle(h);
    ReleaseSRWLockExclusive(&lock);
    return((void *)-1);
  }

  e->id=shmid;
  e->map=h;
  e->view=view;
  e->refs=1;
  ReleaseSRWLockExclusive(&lock);

  return(view);
}



/* Detach the shared memory block. */
int cwirc_shm_detach(void *shm)
{
  struct shm_entry *e;

  AcquireSRWLockExclusive(&lock);
  if((e=find_shm_view(shm))==NULL)
  {
    ReleaseSRWLockExclusive(&lock);
    return(-1);
  }
  if(--e->refs<=0)
  {
    UnmapViewOfFile(e->view);
    CloseHandle(e->map);
    e->view=NULL;
    e->map=NULL;
    e->refs=0;
    if(e->owner==NULL)
      e->id=0;
  }
  ReleaseSRWLockExclusive(&lock);

  return(0);
}



/* Free the shared memory block : drop the creator's handle. The block
   disappears when every process has detached from it. */
int cwirc_shm_free(int shmid)
{
  struct shm_entry *e;

  AcquireSRWLockExclusive(&lock);
  if((e=find_shm_id(shmid))==NULL || e->owner==NULL)
  {
    ReleaseSRWLockExclusive(&lock);
    return(-1);
  }
  CloseHandle(e->owner);
  e->owner=NULL;
  if(e->view==NULL)
    e->id=0;
  ReleaseSRWLockExclusive(&lock);

  return(0);
}
