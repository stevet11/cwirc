/* CWirc - (c) Pierre-Philippe Coupard
   Changed by Steve Thielemann KX4XD - 2026 : HexChat, Windows, mIRC/AdiIRC, USB keyers
   (the changes since CWirc 2.0.0 are in the git history)

   This program is distributed under the terms of the GNU General Public License
   See the COPYING file for details
*/

/* Prototypes */
int cwirc_ui(int ext_shmid);		/* posix/gui_gtk.c, win32/gui_win32.c */
void cwirc_frontend_poll(void);		/* frontend.c : call it regularly */
