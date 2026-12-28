/* CWirc - platform services
   (c) Steve Thielemann KX4XD - 2026

   Everything CWirc needs from the operating system that differs between
   POSIX (Linux, BSD) and Windows goes through these functions. The POSIX
   versions are in posix/platform_posix.c, the Windows ones in
   win32/platform_win32.c.

   Process model :

     POSIX   : HexChat -> plugin -> forked watchdog process -> cwirc_frontend
               cwirc_frontend -> forked I/O process
     Windows : HexChat -> plugin -> watchdog thread -> cwirc_frontend.exe
               cwirc_frontend.exe -> I/O thread

   Code written against cwirc_task_* runs in a child process on POSIX and in
   a thread on Windows, so it must only talk to the rest of the program
   through the shared memory block (which is what CWirc always did).

   This program is distributed under the terms of the GNU General Public License
   See the COPYING file for details
*/
#ifndef CWIRC_PLATFORM_H
#define CWIRC_PLATFORM_H

#include <stdio.h>
#include <stddef.h>
#include <stdint.h>

#ifdef _WIN32
#define CWIRC_EXPORT		__declspec(dllexport)
#define CWIRC_EXE_SUFFIX	".exe"
#define CWIRC_PATH_SEP		'\\'
#ifndef strcasecmp
#define strcasecmp		_stricmp
#endif
#else
#define CWIRC_EXPORT		__attribute__((visibility("default")))
#define CWIRC_EXE_SUFFIX	""
#define CWIRC_PATH_SEP		'/'
#endif

#define CWIRC_PATH_MAX		1024



/* ---- Time ---- */
void cwirc_sleep_ms(int ms);



/* ---- Background tasks : a forked child on POSIX, a thread on Windows ---- */
typedef intptr_t cwirc_task_t;		/* 0 = none */

/* Start fn(arg) in the background. Return 0 or -1 */
int cwirc_task_start(cwirc_task_t *task,int (*fn)(void *),void *arg);
/* Wait for the task to end. Does nothing if it's already been reaped */
void cwirc_task_wait(cwirc_task_t *task);
/* Return 1 (and reap it) if the task has ended, 0 if it's still running */
int cwirc_task_done(cwirc_task_t *task);
/* Wait at most ms milliseconds for the task to end. Return 0 (and reap it) if
   it has, -1 if it's still running */
int cwirc_task_wait_ms(cwirc_task_t *task,int ms);
/* Stop a task that won't end by itself, and reap it. On Windows a task is a
   thread, which can't be stopped safely : this waits for it instead. */
void cwirc_task_kill(cwirc_task_t *task);



/* ---- Child programs ---- */
typedef intptr_t cwirc_proc_t;		/* 0 = none */

/* Start the program at path with the NULL-terminated argv. If out isn't
   NULL, the child's stdout (and stderr on Windows) is connected to a pipe we
   can read from *out; otherwise the child's stdout is discarded. If
   search_path is set and path can't be run, argv[0] is looked up in the PATH.
   Return the process, or 0 if it couldn't be started (on POSIX, an exec
   failure is reported by the child on the pipe instead). */
cwirc_proc_t cwirc_proc_spawn(const char *path,const char *const argv[],
	int search_path,FILE **out);
/* Return 1 (and reap it) if the process has exited, 0 if it's still running*/
int cwirc_proc_done(cwirc_proc_t *proc);
/* Wait for the process to exit */
void cwirc_proc_wait(cwirc_proc_t *proc);
/* Ask the process to stop (SIGHUP), or force it (SIGKILL). On Windows both
   terminate it. */
void cwirc_proc_stop(cwirc_proc_t proc,int force);
/* The numeric process id, for display/bookkeeping */
int cwirc_proc_id(cwirc_proc_t proc);



/* ---- Signals ---- */
/* Call handler on the termination signals (HUP, INT, TERM, PIPE ...). No-op
   on Windows. */
void cwirc_catch_exit_signals(void (*handler)(int));



/* ---- Scheduling ---- */
/* Frontend start : try to get real-time-ish priority for the I/O process
   that's about to be spawned, then drop any setuid privileges */
void cwirc_priority_boost(void);
/* After spawning the I/O process : the GUI goes back to normal priority */
void cwirc_priority_restore(void);
/* Called at the start of the I/O task */
void cwirc_io_task_init(void);
void cwirc_io_task_exit(void);



/* ---- Files and directories ---- */
/* Expand a leading "~" to the user's home directory */
void cwirc_expand_path(char *dst,size_t size,const char *src);
/* The main settings file (~/.cwircrc, %APPDATA%\CWirc\cwircrc) */
const char *cwirc_rcfile_path(void);
/* The per-user CWirc directory (~/.config/cwirc, %APPDATA%\CWirc), created
   if needed. Return 0 or -1 */
int cwirc_user_dir(char *dst,size_t size);
/* Create a directory. Return 0 if it was created, -1 otherwise (including
   when it exists already) */
int cwirc_mkdir(const char *path);
/* Where the plugin finds the frontend program */
const char *cwirc_frontend_path(void);
/* Where the frontend finds the extension programs */
const char *cwirc_extensions_dir(void);

int cwirc_is_dir(const char *path);
int cwirc_is_file(const char *path);
/* Regular file we may run (POSIX : executable bit, Windows : .exe) */
int cwirc_is_executable(const char *path);

typedef struct cwirc_dir cwirc_dir;
cwirc_dir *cwirc_dir_open(const char *path);
/* Next entry name, skipping "." and "..". NULL at the end */
const char *cwirc_dir_next(cwirc_dir *dir);
void cwirc_dir_close(cwirc_dir *dir);

int cwirc_getpid(void);

#endif
