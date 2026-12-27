/* CWirc - (c) Pierre-Philippe Coupard
   Changed by Steve Thielemann KX4XD - 2026 : HexChat, Windows, mIRC/AdiIRC, USB keyers
   (the changes since CWirc 2.0.0 are in the git history)

   This program is distributed under the terms of the GNU General Public License
   See the COPYING file for details
*/

/* Definitions */
#define XMIT_BUF_DELAY		2000	/* ms */
#define DEBOUNCE_BUF_MAX_SIZE	30



/* Prototypes */
int cwirc_spawn_io_process(int shmid,int ext_shmid);
int cwirc_io_process_done(void);
void cwirc_wait_io_process(void);
