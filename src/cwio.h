/* Definitions */
#define XMIT_BUF_DELAY		2000	/* ms */
#define DEBOUNCE_BUF_MAX_SIZE	30



/* Prototypes */
int cwirc_spawn_io_process(int shmid,int ext_shmid);
int cwirc_io_process_done(void);
void cwirc_wait_io_process(void);
