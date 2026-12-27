/* CWirc - X-Chat plugin for sending and receiving raw morse code over IRC
   (c) Pierre-Philippe Coupard - 18/06/2003
   Changed by Steve Thielemann KX4XD - 2026 : HexChat, Windows, mIRC/AdiIRC, USB keyers
   (the changes since CWirc 2.0.0 are in the git history)

   Graphical user interface (GTK 3, POSIX)

   This program is distributed under the terms of the GNU General Public License
   See the COPYING file for details
*/
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include <math.h>
#include <unistd.h>
#include <sys/types.h>
#include <gtk/gtk.h>

#include "types.h"
#include "gui.h"
#include "common.h"
#include "cwirc.h"
#include "rcfile.h"
#include "grid.h"
#include "cwio.h"
#include "cwdecoder.h"
#include "extension.h"
#include "keyer.h"
#include "ipc.h"
#include "platform.h"
#include "iodev.h"
#include "xpm.h"
#include "smeter.xpm"
#include "sidetone.xpm"
#include "straightkey.xpm"
#include "iambickey.xpm"



/* Definitions */
#define SMETER_NEEDLE_RANGE	83	/* degrees */
#define SMETER_NEEDLE_COLOR	"black"
#define SMETER_ARC_DOWN_OFFSET	14	/* Pixels */

#define IAMBIC_RADIO_BUTTON				1
#define MODEB_TOGGLE_BUTTON				2
#define DECODER_RESET_BUTTON				3
#define DITMEMORY_TOGGLE_BUTTON				4
#define DAHMEMORY_TOGGLE_BUTTON				5
#define MIDELEMENTMODEB_TOGGLE_BUTTON			6
#define AUTOCHARSPACING_TOGGLE_BUTTON			7
#define AUTOWORDSPACING_TOGGLE_BUTTON			8
#define INVERTPADDLES_TOGGLE_BUTTON			9
#define MOUSEINPUT_TOGGLE_BUTTON			10
#define KEYINPUT_TOGGLE_BUTTON				11
#define BOTHINPUT_TOGGLE_BUTTON				12
#define SNDDEVOUTPUT_TOGGLE_BUTTON			13
#define SOUNDEROUTPUT_TOGGLE_BUTTON			14
#define BOTHOUTPUT_TOGGLE_BUTTON			15
#define CWSOUND_BEEPS_RADIO_BUTTON			16
#define IO_CONFIG_SAVE_BUTTON				17
#define REPLY_TO_CTCP_TOGGLE_BUTTON			18
#define GIVE_CALLSIGN_IN_CTCP_REPLY_TOGGLE_BUTTON	19
#define GIVE_GRIDSQUARE_IN_CTCP_REPLY_TOGGLE_BUTTON	20
#define GIVE_CWCHANNEL_IN_CTCP_REPLY_TOGGLE_BUTTON	21
#define SEND_CALLSIGN_WITH_CW_TOGGLE_BUTTON		22
#define SEND_GRIDSQUARE_WITH_CW_TOGGLE_BUTTON		23
#define SIMULATE_QRN_TOGGLE_BUTTON			24
#define SIMULATE_SIGNAL_STRENGTH_TOGGLE_BUTTON		25
#define SIMULATE_SPORADICE_TOGGLE_BUTTON		26
#define PERSONAL_INFO_SAVE_BUTTON			27
#define USBKEY_TOGGLE_BUTTON				28

#define SMETER		1
#define MORSEKEY	2

/* What a widget does in its grid_attach() cell (as GtkTable's attach options) */
#define ATTACH_SHRINK	0	/* Natural size, centered in the cell */
#define ATTACH_EXPAND	1	/* The cell gets a share of the extra space */
#define ATTACH_FILL	2	/* The widget fills its cell */



/* Global variables */
static GtkWidget *wd;
static GtkWidget *popup_wd;
static GtkWidget *notebook;
static GtkWidget *table;
static GtkWidget *table2;
static GtkWidget *frame;
static GtkWidget *align_wdg;
static GtkWidget *hbox;
static GtkWidget *vbox,*vbox2;
static GtkWidget *label;
static GtkWidget *combo;
static GtkWidget *iambic_keyer_zone;
static GtkWidget *keyer_settings_zone;
static GtkWidget *cwsound_zone;
static GtkWidget *key_debounce_zone;
static GtkWidget *sound_device_zone;
static GtkWidget *serial_device_zone;
static GtkWidget *usbkey_device_zone;
static GtkWidget *ctcp_params_zone;
static GtkWidget *callsign_zone;
static GtkWidget *propag_sim_zone;
static GtkWidget *simulate_sporadicE_zone;
static GtkWidget *default_signal_strength_zone1;
static GtkWidget *default_signal_strength_zone2;
static GtkAdjustment *adj;
static GtkAdjustment *channel_spinner_adj;
static GtkWidget *spinner;
static GtkWidget *scrollbar;
static GtkWidget *button;
static GtkWidget *midelementmodeB_button;
static GtkWidget *autowordspacing_button;
static GtkWidget *decoder_text_entry;
static GtkWidget *decoder_wpm_label;
static GtkWidget *snddev_text_entry;
static GtkWidget *serialdev_text_entry;
static GtkWidget *usbkeydev_combo;
static GtkWidget *callsign_text_entry;
static GtkWidget *gridsquare_text_entry;
static GdkRGBA smeter_needle_color;
static GdkPixbuf *smeter_bg_pixbuf;
static GdkPixbuf *sidetone_bg_pixbuf;
static GdkPixbuf *straightkey_bg_pixbuf;
static GdkPixbuf *iambickey_bg_pixbuf;
static GtkWidget *smeter_drawingarea;
static GtkWidget *morsekey_drawingarea;
static gint smeter_width;
static gint smeter_height;
static gint morsekey_width;
static gint morsekey_height;
static int signal_strength_prev=0;
static int signal_strength=0;
static T_BOOL local_do_mouse_input;
static T_BOOL local_do_key_input;
static T_BOOL local_do_usbkey_input;
static T_BOOL local_do_snddev_output;
static T_BOOL local_do_sounder_output;
static int local_cwsound;
static int local_debounce;
static int local_recv_buffering;
static T_BOOL local_send_callsign_with_cw;
static T_BOOL local_send_gridsquare_with_cw;
static T_BOOL local_reply_to_ctcp;
static T_BOOL local_give_callsign_in_ctcp_reply;
static T_BOOL local_give_gridsquare_in_ctcp_reply;
static T_BOOL local_give_cwchannel_in_ctcp_reply;



/* Prototypes */
static gboolean gtk_delete_event(GtkWidget *wdg,GdkEvent *ev,gpointer data);
static void gtk_destroy(GtkWidget *wdg,GdkEvent *ev,gpointer data);
static void current_preset_channel_changed(GtkComboBox *combo,gpointer data);
static void channel_changed(GtkWidget *wd,GtkSpinButton *spinner);
static void rxpitch_changed(GtkWidget *wd,GtkRange *scrollbar);
static void txpitch_changed(GtkWidget *wd,GtkRange *scrollbar);
static void squelch_changed(GtkWidget *wd,GtkRange *scrollbar);
static void volume_changed(GtkWidget *wd,GtkRange *scrollbar);
static void qrnlevel_changed(GtkWidget *wd,GtkRange *scrollbar);
static void default_signal_strength_changed(GtkWidget *wd,GtkRange *scrollbar);
static void wpm_changed(GtkWidget *wd,GtkSpinButton *spinner);
static void cw_decoder_language_changed(GtkComboBox *combo,gpointer data);
static void dit_weight_changed(GtkWidget *wd,GtkSpinButton *spinner);
static void extension_program_button_clicked(GtkWidget *wd,gpointer data);
static void debounce_changed(GtkWidget *wd,GtkSpinButton *spinner);
static void recv_buffering_changed(GtkWidget *wd,GtkSpinButton *spinner);
static void button_changed(GtkWidget *wd,gpointer button);
static void add_usbkey_device(const char *spec,const char *name,void *combo);
static gboolean smeter_draw_event(GtkWidget *wdg,cairo_t *cr,gpointer data);
static gboolean smeter_pressed_event(GtkWidget *wdg,GdkEventButton *ev,
	gpointer data);
static gboolean morsekey_draw_event(GtkWidget *wdg,cairo_t *cr,gpointer data);
static gboolean morsekey_pressed_event(GtkWidget *wdg,GdkEventButton *ev,
	gpointer data);
static gboolean morsekey_released_event(GtkWidget *wdg,GdkEventButton *ev,
	gpointer data);
static void calculate_smeter_needle_coordinates(int value,T_U8 *x1,T_U8 *y1,
	T_U8 *x2,T_U8 *y2);
static void error_popup(char *message);
static GdkPixbuf *pixbuf_from_xpm(char **xpm);
static void grid_attach(GtkWidget *grid,GtkWidget *child,int left,int right,
	int top,int bottom,int xoptions,int yoptions,int xpadding,int ypadding);
static GtkWidget *align_new(float xalign,float yalign,float xscale,
	float yscale);
static void align_add(GtkWidget *align,GtkWidget *child);
static gint gtk_timeout(gpointer data);
static int extension_shmid;



/* User interface. The function is passed the id of the extension API's shared
   memory block, to pass to an extension program. */
int cwirc_ui(int ext_shmid)
{
  gint argc;
  gchar **argv;
  char buf[10];
  int i;

  extension_shmid=ext_shmid;

  /* Find out the list of available CWirc extensions */
  get_available_cwirc_extensions();

  /* Save some internal values locally, so we can control when they change */
  local_do_mouse_input=sharedmem->do_mouse_input;
  local_do_key_input=sharedmem->do_key_input;
  local_do_usbkey_input=sharedmem->do_usbkey_input;
  local_do_snddev_output=sharedmem->do_snddev_output;
  local_do_sounder_output=sharedmem->do_sounder_output;
  local_cwsound=sharedmem->cwsound;
  local_debounce=sharedmem->debounce;
  local_recv_buffering=sharedmem->recv_buffering;
  local_send_callsign_with_cw=sharedmem->send_callsign_with_cw;
  local_send_gridsquare_with_cw=sharedmem->send_gridsquare_with_cw;
  local_reply_to_ctcp=sharedmem->reply_to_ctcp;
  local_give_callsign_in_ctcp_reply=sharedmem->give_callsign_in_ctcp_reply;
  local_give_gridsquare_in_ctcp_reply=sharedmem->give_gridsquare_in_ctcp_reply;
  local_give_cwchannel_in_ctcp_reply=sharedmem->give_cwchannel_in_ctcp_reply;

  /* Initialize GTK */
  argc=1;
  argv=g_new(gchar *,1);
  argv[0]=g_strdup("CWirc");
  gtk_init(&argc,(char ***)&argv);

  /* Create the window for the control panel */
  wd=gtk_window_new(GTK_WINDOW_TOPLEVEL);
  g_signal_connect(G_OBJECT(wd),"delete_event",G_CALLBACK(gtk_delete_event),
			NULL);
  g_signal_connect(G_OBJECT(wd),"destroy",G_CALLBACK(gtk_destroy),NULL);
  gtk_window_set_title(GTK_WINDOW(wd),"CWirc");

  /* Create the S-meter and "sidetone" pixbufs, and the needle's color */
  smeter_bg_pixbuf=pixbuf_from_xpm(smeter_xpm);
  sidetone_bg_pixbuf=pixbuf_from_xpm(sidetone_xpm);
  smeter_width=gdk_pixbuf_get_width(smeter_bg_pixbuf);
  smeter_height=gdk_pixbuf_get_height(smeter_bg_pixbuf);
  gdk_rgba_parse(&smeter_needle_color,SMETER_NEEDLE_COLOR);

  /* Create the "straight key icon" and "iambic key icon" pixbufs */
  straightkey_bg_pixbuf=pixbuf_from_xpm(straightkey_xpm);
  iambickey_bg_pixbuf=pixbuf_from_xpm(iambickey_xpm);
  morsekey_width=gdk_pixbuf_get_width(straightkey_bg_pixbuf);
  morsekey_height=gdk_pixbuf_get_height(straightkey_bg_pixbuf);

  /* Create the notebook for the tabbed pages inside the window */
  notebook=gtk_notebook_new();
  gtk_notebook_set_tab_pos (GTK_NOTEBOOK(notebook),GTK_POS_TOP);
  gtk_container_add(GTK_CONTAINER(wd),notebook);

  /* Create the first page of the notebook with a table inside */
  label=gtk_label_new("Main");
  table=gtk_grid_new();
  gtk_notebook_append_page(GTK_NOTEBOOK(notebook),table,label);

  /* Create the S-meter drawing area inside an alignment widget, inside a
     frame, inside the table */
  frame=gtk_frame_new(NULL);
  gtk_frame_set_shadow_type(GTK_FRAME(frame),GTK_SHADOW_ETCHED_OUT);
  grid_attach(table,frame,0,1,0,1,ATTACH_SHRINK,ATTACH_SHRINK,
	7,7);

  align_wdg=align_new(.5,.5,0,0);
  gtk_container_add(GTK_CONTAINER(frame),align_wdg);

  smeter_drawingarea=gtk_drawing_area_new(); 
  gtk_widget_set_size_request(smeter_drawingarea,smeter_width,smeter_height);
  g_signal_connect(G_OBJECT(smeter_drawingarea),"draw",
		G_CALLBACK(smeter_draw_event),NULL);
  g_signal_connect(G_OBJECT(smeter_drawingarea),"button_press_event",
		G_CALLBACK(smeter_pressed_event),NULL);
  gtk_widget_add_events(smeter_drawingarea,GDK_BUTTON_PRESS_MASK);
  align_add(align_wdg,smeter_drawingarea);

  /* Create a vbox to contain the preset channel selector and the channel
     spinner, inside a labeled frame, inside the table */
  frame=gtk_frame_new(NULL);
  gtk_frame_set_shadow_type(GTK_FRAME(frame),GTK_SHADOW_ETCHED_OUT);
  gtk_frame_set_label(GTK_FRAME(frame),"Channel");
  gtk_frame_set_label_align(GTK_FRAME(frame),0,.5);
  grid_attach(table,frame,1,2,0,1,
	ATTACH_FILL|ATTACH_EXPAND,ATTACH_FILL|ATTACH_EXPAND,7,7);

  vbox=gtk_box_new(GTK_ORIENTATION_VERTICAL,0);
  gtk_container_add(GTK_CONTAINER(frame),vbox);

  /* Create the preset channel selector inside an alignment widget, inside the
     vbox */
  align_wdg=align_new(.5,.75,1,0);
  gtk_box_pack_start(GTK_BOX(vbox),align_wdg,TRUE,TRUE,0);

  combo=gtk_combo_box_text_new();
  strcpy(buf,"PR x");
  for(i=0;i<5;i++)
  {
    buf[3]='1'+i;
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(combo),buf);
  }
  gtk_combo_box_set_active(GTK_COMBO_BOX(combo),sharedmem->currcwchannel);
  g_signal_connect(G_OBJECT(combo),"changed",
		G_CALLBACK(current_preset_channel_changed),NULL);
  align_add(align_wdg,combo);

  /* Create the "Channel" spinner inside an alignment widget, inside the vbox */
  align_wdg=align_new(.5,.25,1,0);
  gtk_box_pack_start(GTK_BOX(vbox),align_wdg,TRUE,TRUE,0);

  channel_spinner_adj=(GtkAdjustment *)gtk_adjustment_new(sharedmem->cwchannel[
	sharedmem->currcwchannel],0,3999,1,10,0);
  spinner=gtk_spin_button_new(channel_spinner_adj,0.1,0);
  gtk_spin_button_set_wrap(GTK_SPIN_BUTTON(spinner),TRUE);
  g_signal_connect(G_OBJECT(channel_spinner_adj),"value_changed",
	G_CALLBACK(channel_changed),(gpointer)spinner);
  align_add(align_wdg,spinner);

  /* Create a second table to contain the sound settings inside a frame, inside
     the first table */
  frame=gtk_frame_new(NULL);
  gtk_frame_set_shadow_type(GTK_FRAME(frame),GTK_SHADOW_ETCHED_OUT);
  grid_attach(table,frame,2,3,0,1,
	ATTACH_FILL|ATTACH_EXPAND,ATTACH_FILL|ATTACH_EXPAND,7,7);

  table2=gtk_grid_new();
  gtk_container_add(GTK_CONTAINER(frame),table2);

  /* Create the "RX pitch", "TX pitch", "Squelch" and "AF gain" scrollbars
     inside alignment widgets, inside the second table */
  for(i=0;i<4;i++)
  {
    align_wdg=align_new(.5,.5,1,0);
    grid_attach(table2,align_wdg,0,1,i,i+1,
  	ATTACH_FILL|ATTACH_EXPAND,ATTACH_FILL|ATTACH_EXPAND,3,0);
  
    adj=(GtkAdjustment *)gtk_adjustment_new(i==0?sharedmem->cwrxpitch:
	i==1?sharedmem->cwtxpitch:i==2?sharedmem->squelch:sharedmem->volume,
	(i<2?-50:0),(i<2?50:100),
	1,5,0);
    scrollbar=gtk_scrollbar_new(GTK_ORIENTATION_HORIZONTAL,adj);
    gtk_widget_set_size_request(GTK_WIDGET(scrollbar),100,-1);
    g_signal_connect(G_OBJECT(adj),"value_changed",G_CALLBACK(
	i==0?rxpitch_changed:i==1?txpitch_changed:
	i==2?squelch_changed:volume_changed),
	(gpointer)scrollbar);
    align_add(align_wdg,scrollbar);
  
    align_wdg=align_new(.5,.5,1,0);
    grid_attach(table2,align_wdg,1,2,i,i+1,
  	ATTACH_FILL|ATTACH_EXPAND,ATTACH_FILL|ATTACH_EXPAND,3,0);
  
    label=gtk_label_new(i==0?"RX pitch":i==1?"TX pitch":
			i==2?"Squelch":"AF gain");
    gtk_label_set_xalign(GTK_LABEL(label),0);
    align_add(align_wdg,label);
  }

  /* Create the straight/iambic radio buttons inside an vbox, inside an
     alignment widget, inside a labelled frame, inside the table. */
  frame=gtk_frame_new(NULL);
  gtk_frame_set_shadow_type(GTK_FRAME(frame),GTK_SHADOW_ETCHED_OUT);
  gtk_frame_set_label(GTK_FRAME(frame),"Key");
  gtk_frame_set_label_align(GTK_FRAME(frame),0,.5);
  grid_attach(table,frame,3,4,0,1,
	ATTACH_FILL|ATTACH_EXPAND,ATTACH_FILL|ATTACH_EXPAND,7,7);

  align_wdg=align_new(.5,.5,0,0);
  gtk_container_add(GTK_CONTAINER(frame),align_wdg);

  vbox=gtk_box_new(GTK_ORIENTATION_VERTICAL,0);
  align_add(align_wdg,vbox);

  button=gtk_radio_button_new_with_label(NULL,"straight");
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(button),
	sharedmem->doiambic?FALSE:TRUE);
  gtk_box_pack_start(GTK_BOX(vbox),button,FALSE,TRUE,0);

  button=gtk_radio_button_new_with_label_from_widget
	(GTK_RADIO_BUTTON(button),"iambic");
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(button),
	sharedmem->doiambic?TRUE:FALSE);
  g_signal_connect(G_OBJECT(button),"clicked",
		G_CALLBACK(button_changed),(gpointer)IAMBIC_RADIO_BUTTON);
  gtk_box_pack_start(GTK_BOX(vbox),button,FALSE,TRUE,0);

  /* Create the WPM spinner inside an alignment widget, inside an hbox, inside
     a labelled frame, inside the table */
  iambic_keyer_zone=gtk_frame_new(NULL);
  gtk_frame_set_shadow_type(GTK_FRAME(iambic_keyer_zone),GTK_SHADOW_ETCHED_OUT);
  gtk_frame_set_label(GTK_FRAME(iambic_keyer_zone),"Keyer");
  gtk_frame_set_label_align(GTK_FRAME(iambic_keyer_zone),0,.5);
  gtk_widget_set_sensitive(iambic_keyer_zone,sharedmem->doiambic?TRUE:FALSE);
  grid_attach(table,iambic_keyer_zone,4,5,0,1,
	ATTACH_FILL|ATTACH_EXPAND,ATTACH_FILL|ATTACH_EXPAND,7,7);

  hbox=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,0);
  gtk_container_add(GTK_CONTAINER(iambic_keyer_zone),hbox);

  align_wdg=align_new(.5,.5,0,0);
  gtk_box_pack_start(GTK_BOX(hbox),align_wdg,TRUE,TRUE,5);

  vbox=gtk_box_new(GTK_ORIENTATION_VERTICAL,0);
  align_add(align_wdg,vbox);

  label=gtk_label_new("WPM");
  gtk_label_set_xalign(GTK_LABEL(label),0);
  gtk_box_pack_start(GTK_BOX(vbox),label,FALSE,TRUE,0);

  adj=(GtkAdjustment *)gtk_adjustment_new(sharedmem->wpm,1,60,1,5,0);
  spinner=gtk_spin_button_new(adj,0.1,0);
  gtk_spin_button_set_wrap(GTK_SPIN_BUTTON(spinner),FALSE);
  g_signal_connect(G_OBJECT(adj),"value_changed",
	G_CALLBACK(wpm_changed),(gpointer)spinner);
  gtk_box_pack_start(GTK_BOX(vbox),spinner,FALSE,TRUE,0);
  
  /* Create the "morse key icon" drawing area inside an alignment widget, inside
     a frame, inside the table */
  frame=gtk_frame_new(NULL);
  gtk_frame_set_shadow_type(GTK_FRAME(frame),GTK_SHADOW_ETCHED_OUT);
  grid_attach(table,frame,5,6,0,1,ATTACH_SHRINK,ATTACH_SHRINK,
	7,7);

  align_wdg=align_new(.5,.5,0,0);
  gtk_container_add(GTK_CONTAINER(frame),align_wdg);

  morsekey_drawingarea=gtk_drawing_area_new(); 
  gtk_widget_set_size_request(morsekey_drawingarea,morsekey_width,
		morsekey_height);
  g_signal_connect(G_OBJECT(morsekey_drawingarea),"draw",
		G_CALLBACK(morsekey_draw_event),NULL);
  g_signal_connect(G_OBJECT(morsekey_drawingarea),"button_press_event",
		G_CALLBACK(morsekey_pressed_event),NULL);
  g_signal_connect(G_OBJECT(morsekey_drawingarea),"button_release_event",
		G_CALLBACK(morsekey_released_event),NULL);
  gtk_widget_add_events(morsekey_drawingarea,GDK_BUTTON_PRESS_MASK |
						GDK_BUTTON_RELEASE_MASK);
  align_add(align_wdg,morsekey_drawingarea);

  /* Create the decoder text entry and speedo/reset button inside an hbox,
     inside a frame, inside the table */
  frame=gtk_frame_new(NULL);
  grid_attach(table,frame,0,5,1,2,
	ATTACH_FILL|ATTACH_SHRINK,ATTACH_FILL|ATTACH_SHRINK,7,7);

  hbox=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,0);
  gtk_container_add(GTK_CONTAINER(frame),hbox);

  decoder_text_entry=gtk_entry_new();
  gtk_editable_set_editable(GTK_EDITABLE(decoder_text_entry),FALSE);
  gtk_box_pack_start(GTK_BOX(hbox),decoder_text_entry,TRUE,TRUE,0);

  button=gtk_button_new();
  decoder_wpm_label=gtk_label_new("? WPM");
  gtk_container_add(GTK_CONTAINER(button),decoder_wpm_label);
  g_signal_connect(G_OBJECT(button),"clicked",
		G_CALLBACK(button_changed),(gpointer)DECODER_RESET_BUTTON);
  gtk_box_pack_start(GTK_BOX(hbox),button,FALSE,TRUE,0);

  /* Create the morse decoder language selector inside the table */
  combo=gtk_combo_box_text_new();
  for(i=0;i<NB_CW_CODE_SETS;i++)
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(combo),
		cwirc_cw_table[i].lang_menu_entry);
  gtk_combo_box_set_active(GTK_COMBO_BOX(combo),sharedmem->cwcodeset);
  g_signal_connect(G_OBJECT(combo),"changed",
		G_CALLBACK(cw_decoder_language_changed),NULL);
  grid_attach(table,combo,5,6,1,2,
	ATTACH_FILL|ATTACH_SHRINK,ATTACH_FILL|ATTACH_SHRINK,7,7);

  /* Create the second page of the notebook with a table inside */
  label=gtk_label_new("Keyer settings");
  keyer_settings_zone=gtk_grid_new();
  gtk_widget_set_sensitive(keyer_settings_zone,sharedmem->doiambic?TRUE:FALSE);
  gtk_notebook_append_page(GTK_NOTEBOOK(notebook),keyer_settings_zone,label);

  /* Create the "Iambic mode" radio buttons inside an vbox, inside an alignment
     widget, inside a labelled frame, inside the table */
  frame=gtk_frame_new(NULL);
  gtk_frame_set_shadow_type(GTK_FRAME(frame),GTK_SHADOW_ETCHED_OUT);
  gtk_frame_set_label(GTK_FRAME(frame),"Iambic mode");
  gtk_frame_set_label_align(GTK_FRAME(frame),0,.5);
  grid_attach(keyer_settings_zone,frame,0,1,0,1,
	ATTACH_FILL|ATTACH_EXPAND,ATTACH_FILL|ATTACH_EXPAND,7,7);

  align_wdg=align_new(.5,.5,0,0);
  gtk_container_add(GTK_CONTAINER(frame),align_wdg);

  vbox=gtk_box_new(GTK_ORIENTATION_VERTICAL,0);
  align_add(align_wdg,vbox);

  button=gtk_radio_button_new_with_label(NULL,"mode-A");
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(button),
	sharedmem->iambicmode==0?TRUE:FALSE);
  gtk_box_pack_start(GTK_BOX(vbox),button,FALSE,TRUE,0);
  
  button=gtk_radio_button_new_with_label_from_widget
	(GTK_RADIO_BUTTON(button),"mode-B");
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(button),
	sharedmem->iambicmode==1?TRUE:FALSE);
  g_signal_connect(G_OBJECT(button),"clicked",
		G_CALLBACK(button_changed),(gpointer)MODEB_TOGGLE_BUTTON);
  gtk_box_pack_start(GTK_BOX(vbox),button,FALSE,TRUE,0);

  /* Create the "Memory" check buttons inside an vbox, inside an alignment
     widget, inside a labelled frame, inside the table */
  frame=gtk_frame_new(NULL);
  gtk_frame_set_shadow_type(GTK_FRAME(frame),GTK_SHADOW_ETCHED_OUT);
  gtk_frame_set_label(GTK_FRAME(frame),"Memory");
  gtk_frame_set_label_align(GTK_FRAME(frame),0,.5);
  grid_attach(keyer_settings_zone,frame,1,2,0,1,
	ATTACH_FILL|ATTACH_EXPAND,ATTACH_FILL|ATTACH_EXPAND,7,7);

  align_wdg=align_new(.5,.5,0,0);
  gtk_container_add(GTK_CONTAINER(frame),align_wdg);

  vbox=gtk_box_new(GTK_ORIENTATION_VERTICAL,0);
  align_add(align_wdg,vbox);

  button=gtk_check_button_new_with_label("dit memory");
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(button),
	sharedmem->do_ditmemory?TRUE:FALSE);
  g_signal_connect(G_OBJECT(button),"clicked",
		G_CALLBACK(button_changed),(gpointer)DITMEMORY_TOGGLE_BUTTON);
  gtk_box_pack_start(GTK_BOX(vbox),button,FALSE,TRUE,0);

  button=gtk_check_button_new_with_label("dah memory");
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(button),
	sharedmem->do_dahmemory?TRUE:FALSE);
  g_signal_connect(G_OBJECT(button),"clicked",
		G_CALLBACK(button_changed),(gpointer)DAHMEMORY_TOGGLE_BUTTON);
  gtk_box_pack_start(GTK_BOX(vbox),button,FALSE,TRUE,0);

  /* Create the "Options" check buttons inside an vbox, inside an alignment
     widget, inside a labelled frame, inside the table */
  frame=gtk_frame_new(NULL);
  gtk_frame_set_shadow_type(GTK_FRAME(frame),GTK_SHADOW_ETCHED_OUT);
  gtk_frame_set_label(GTK_FRAME(frame),"Options");
  gtk_frame_set_label_align(GTK_FRAME(frame),0,.5);
  gtk_widget_set_sensitive(frame,local_do_snddev_output?TRUE:FALSE);
  grid_attach(keyer_settings_zone,frame,2,3,0,1,
	ATTACH_FILL|ATTACH_EXPAND,ATTACH_FILL|ATTACH_EXPAND,7,7);

  align_wdg=align_new(.5,.5,0,0);
  gtk_container_add(GTK_CONTAINER(frame),align_wdg);

  vbox=gtk_box_new(GTK_ORIENTATION_VERTICAL,0);
  align_add(align_wdg,vbox);

  midelementmodeB_button=gtk_check_button_new_with_label("mid-element mode-B");
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(midelementmodeB_button),
	sharedmem->do_midelementmodeB?TRUE:FALSE);
  g_signal_connect(G_OBJECT(midelementmodeB_button),"clicked",
		G_CALLBACK(button_changed),
		(gpointer)MIDELEMENTMODEB_TOGGLE_BUTTON);
  gtk_box_pack_start(GTK_BOX(vbox),midelementmodeB_button,FALSE,TRUE,0);
  gtk_widget_set_sensitive(midelementmodeB_button,sharedmem->iambicmode==1?
	TRUE:FALSE);

  button=gtk_check_button_new_with_label("auto character spacing");
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(button),
	sharedmem->do_autocharspacing?TRUE:FALSE);
  g_signal_connect(G_OBJECT(button),"clicked",
		G_CALLBACK(button_changed),
		(gpointer)AUTOCHARSPACING_TOGGLE_BUTTON);
  gtk_box_pack_start(GTK_BOX(vbox),button,FALSE,TRUE,0);

  autowordspacing_button=gtk_check_button_new_with_label("auto word spacing");
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(autowordspacing_button),
	sharedmem->do_autowordspacing?TRUE:FALSE);
  g_signal_connect(G_OBJECT(autowordspacing_button),"clicked",
		G_CALLBACK(button_changed),
		(gpointer)AUTOWORDSPACING_TOGGLE_BUTTON);
  gtk_box_pack_start(GTK_BOX(vbox),autowordspacing_button,FALSE,TRUE,0);
  gtk_widget_set_sensitive(autowordspacing_button,sharedmem->do_autocharspacing?
	TRUE:FALSE);

  button=gtk_check_button_new_with_label("invert paddles");
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(button),
	sharedmem->invertpaddles?TRUE:FALSE);
  g_signal_connect(G_OBJECT(button),"clicked",
		G_CALLBACK(button_changed),
		(gpointer)INVERTPADDLES_TOGGLE_BUTTON);
  gtk_box_pack_start(GTK_BOX(vbox),button,FALSE,TRUE,0);

  /* Create a vbox to contain the "dit weight" spinner, inside an alignment
     widget, inside the table */
  align_wdg=align_new(.5,.5,0,0);
  grid_attach(keyer_settings_zone,align_wdg,3,4,0,1,
	ATTACH_FILL|ATTACH_EXPAND,ATTACH_FILL|ATTACH_EXPAND,7,7);

  vbox=gtk_box_new(GTK_ORIENTATION_VERTICAL,0);
  align_add(align_wdg,vbox);

  /* Create the "dit weight" spinner inside an alignment widget inside the
     vbox */
  align_wdg=align_new(.5,.5,0,0);
  gtk_box_pack_start(GTK_BOX(vbox),align_wdg,TRUE,TRUE,5);

  vbox2=gtk_box_new(GTK_ORIENTATION_VERTICAL,0);
  align_add(align_wdg,vbox2);

  label=gtk_label_new("Dit weight (%)");
  gtk_label_set_xalign(GTK_LABEL(label),0);
  gtk_box_pack_start(GTK_BOX(vbox2),label,FALSE,TRUE,0);

  adj=(GtkAdjustment *)gtk_adjustment_new(sharedmem->dit_weight,15,85,1,5,0);
  spinner=gtk_spin_button_new(adj,0.1,0);
  gtk_spin_button_set_wrap(GTK_SPIN_BUTTON(spinner),FALSE);
  g_signal_connect(G_OBJECT(adj),"value_changed",
	G_CALLBACK(dit_weight_changed),(gpointer)spinner);
  gtk_box_pack_start(GTK_BOX(vbox2),spinner,FALSE,TRUE,0);

  /* Are there one or more CWirc extensions available ? */
  if(cwirc_extensions[0][0])
  {
    /* Create a third, intersticial page to run them */
    label=gtk_label_new("Extensions");
    table=gtk_grid_new();
    gtk_notebook_append_page(GTK_NOTEBOOK(notebook),table,label);

    /* Create an hbox to contain the extensions start buttons inside an vbox,
       inside an alignment widget, inside a labelled frame, inside the table */
    frame=gtk_frame_new(NULL);
    gtk_frame_set_shadow_type(GTK_FRAME(frame),GTK_SHADOW_ETCHED_OUT);
    gtk_frame_set_label(GTK_FRAME(frame),"Available extensions");
    gtk_frame_set_label_align(GTK_FRAME(frame),0,.5);
    grid_attach(table,frame,0,1,0,2,
	ATTACH_FILL|ATTACH_EXPAND,ATTACH_FILL|ATTACH_EXPAND,7,7);

    align_wdg=align_new(.5,.5,0,0);
    gtk_container_add(GTK_CONTAINER(frame),align_wdg);

    hbox=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,0);
    align_add(align_wdg,hbox);

    /* Populate the hbox with extension program names */
    for(i=0;i<MAX_CWIRC_EXTENSIONS && cwirc_extensions[i][0];i++)
    {
      button=gtk_button_new_with_label(cwirc_extensions[i]);
      g_signal_connect(G_OBJECT(button),"clicked",
		G_CALLBACK(extension_program_button_clicked),GINT_TO_POINTER(i));
      gtk_box_pack_start(GTK_BOX(hbox),button,FALSE,TRUE,10);
    }
  }

  /* Create the third (or fourth) page of the notebook with a table inside */
  label=gtk_label_new("Simulation");
  table=gtk_grid_new();
  gtk_notebook_append_page(GTK_NOTEBOOK(notebook),table,label);

  /* Create a second table containing the QRN simulation settings inside an
     alignment widget, inside a labelled frame, inside the table */
  frame=gtk_frame_new(NULL);
  gtk_frame_set_shadow_type(GTK_FRAME(frame),GTK_SHADOW_ETCHED_OUT);
  gtk_frame_set_label(GTK_FRAME(frame),"QRN simulation");
  gtk_frame_set_label_align(GTK_FRAME(frame),0,.5);
  grid_attach(table,frame,0,1,0,1,
	ATTACH_FILL|ATTACH_EXPAND,ATTACH_FILL|ATTACH_EXPAND,7,7);

  align_wdg=align_new(.5,.5,0,.5);
  gtk_container_add(GTK_CONTAINER(frame),align_wdg);

  table2=gtk_grid_new();
  align_add(align_wdg,table2);

  /* Create the "simulate QRN" check button inside an alignment widget inside
     the second table */
  align_wdg=align_new(.5,.5,1,0);
  grid_attach(table2,align_wdg,0,2,0,1,
	ATTACH_FILL|ATTACH_EXPAND,ATTACH_FILL|ATTACH_EXPAND,3,0);

  button=gtk_check_button_new_with_label("simulate QRN");
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(button),
	sharedmem->simulate_qrn?TRUE:FALSE);
  g_signal_connect(G_OBJECT(button),"clicked",
		G_CALLBACK(button_changed),
		(gpointer)SIMULATE_QRN_TOGGLE_BUTTON);
  align_add(align_wdg,button);

  /* Create the "QRN level" scrollbar inside an alignment widget inside the
     second table */
  align_wdg=align_new(.5,.5,1,0);
  grid_attach(table2,align_wdg,0,1,1,2,
	ATTACH_FILL|ATTACH_EXPAND,ATTACH_FILL|ATTACH_EXPAND,3,0);

  adj=(GtkAdjustment *)gtk_adjustment_new(sharedmem->qrnlevel,0,100,1,5,0);
  scrollbar=gtk_scrollbar_new(GTK_ORIENTATION_HORIZONTAL,adj);
  gtk_widget_set_size_request(GTK_WIDGET(scrollbar),100,-1);
  g_signal_connect(G_OBJECT(adj),"value_changed",
	G_CALLBACK(qrnlevel_changed),(gpointer)scrollbar);
  align_add(align_wdg,scrollbar);

  align_wdg=align_new(.5,.5,1,0);
  grid_attach(table2,align_wdg,1,2,1,2,
	ATTACH_FILL|ATTACH_EXPAND,ATTACH_FILL|ATTACH_EXPAND,3,0);

  label=gtk_label_new("QRN level");
  gtk_label_set_xalign(GTK_LABEL(label),0);
  align_add(align_wdg,label);

  /* Create a second table containing the propagation simulation settings
     inside an alignment widget, inside a labelled frame, inside the table */
  propag_sim_zone=gtk_frame_new(NULL);
  gtk_frame_set_shadow_type(GTK_FRAME(propag_sim_zone),GTK_SHADOW_ETCHED_OUT);
  gtk_frame_set_label(GTK_FRAME(propag_sim_zone),sharedmem->gridsquare[0]?
	"Propagation simulation":
	"Propagation simulation [needs the grid square to be set]");
  gtk_frame_set_label_align(GTK_FRAME(propag_sim_zone),0,.5);
  gtk_widget_set_sensitive(propag_sim_zone,sharedmem->gridsquare[0]?TRUE:FALSE);
  grid_attach(table,propag_sim_zone,1,2,0,1,
	ATTACH_FILL|ATTACH_EXPAND,ATTACH_FILL|ATTACH_EXPAND,7,7);

  align_wdg=align_new(.5,.5,0,.5);
  gtk_container_add(GTK_CONTAINER(propag_sim_zone),align_wdg);

  table2=gtk_grid_new();
  align_add(align_wdg,table2);

  /* Create the "simulate signal strength ..." check button inside an alignment
     widget inside the second table */
  align_wdg=align_new(.5,.5,1,0);
  grid_attach(table2,align_wdg,0,2,0,1,
	ATTACH_FILL|ATTACH_EXPAND,ATTACH_FILL|ATTACH_EXPAND,3,0);

  button=gtk_check_button_new_with_label(
	"simulate signal strength for signals with grid squares");
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(button),
	sharedmem->simulate_signal_strength?TRUE:FALSE);
  g_signal_connect(G_OBJECT(button),"clicked",
		G_CALLBACK(button_changed),
		(gpointer)SIMULATE_SIGNAL_STRENGTH_TOGGLE_BUTTON);
  align_add(align_wdg,button);

  /* Create the "simulate sporadic-E ..." check button inside an alignment
     widget inside the second table */
  simulate_sporadicE_zone=align_new(.5,.5,1,0);
  gtk_widget_set_sensitive(simulate_sporadicE_zone,
	sharedmem->simulate_signal_strength?TRUE:FALSE);
  grid_attach(table2,simulate_sporadicE_zone,0,2,1,2,
	ATTACH_FILL|ATTACH_EXPAND,ATTACH_FILL|ATTACH_EXPAND,3,0);

  button=gtk_check_button_new_with_label(
	"simulate sporadic-E for weak signals");
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(button),
	sharedmem->simulate_sporadicE?TRUE:FALSE);
  g_signal_connect(G_OBJECT(button),"clicked",
		G_CALLBACK(button_changed),
		(gpointer)SIMULATE_SPORADICE_TOGGLE_BUTTON);
  align_add(simulate_sporadicE_zone,button);

  /* Create the "default signal strength ..." scrollbar inside an alignment
     widget inside the second table */
  default_signal_strength_zone1=align_new(.5,.5,1,0);
  gtk_widget_set_sensitive(default_signal_strength_zone1,
	sharedmem->simulate_signal_strength?TRUE:FALSE);
  grid_attach(table2,default_signal_strength_zone1,0,1,2,3,
	ATTACH_FILL|ATTACH_EXPAND,ATTACH_FILL|ATTACH_EXPAND,3,0);

  adj=(GtkAdjustment *)gtk_adjustment_new(sharedmem->default_signal_strength,
	0,100,1,5,0);
  scrollbar=gtk_scrollbar_new(GTK_ORIENTATION_HORIZONTAL,adj);
  gtk_widget_set_size_request(GTK_WIDGET(scrollbar),100,-1);
  g_signal_connect(G_OBJECT(adj),"value_changed",
	G_CALLBACK(default_signal_strength_changed),(gpointer)scrollbar);
  align_add(default_signal_strength_zone1,scrollbar);

  default_signal_strength_zone2=align_new(.5,.5,1,0);
  gtk_widget_set_sensitive(default_signal_strength_zone2,
	sharedmem->simulate_signal_strength?TRUE:FALSE);
  grid_attach(table2,default_signal_strength_zone2,1,2,2,3,
	ATTACH_FILL|ATTACH_EXPAND,ATTACH_FILL|ATTACH_EXPAND,3,0);

  label=gtk_label_new(
	"default signal strength for signals without grid squares");
  gtk_label_set_xalign(GTK_LABEL(label),0);
  align_add(default_signal_strength_zone2,label);

  /* Create the fourth (or fifth) page of the notebook with a table inside */
  label=gtk_label_new("Personal info");
  table=gtk_grid_new();
  gtk_notebook_append_page(GTK_NOTEBOOK(notebook),table,label);

  /* Create a zone to contain the CTCP buttons inside an vbox, inside an
     alignment widget, inside a labelled frame, inside the table */
  frame=gtk_frame_new(NULL);
  gtk_frame_set_shadow_type(GTK_FRAME(frame),GTK_SHADOW_ETCHED_OUT);
  gtk_frame_set_label(GTK_FRAME(frame),"CTCP");
  gtk_frame_set_label_align(GTK_FRAME(frame),0,.5);
  grid_attach(table,frame,0,1,0,2,
	ATTACH_FILL|ATTACH_EXPAND,ATTACH_FILL|ATTACH_EXPAND,7,7);

  align_wdg=align_new(.5,.5,0,0);
  gtk_container_add(GTK_CONTAINER(frame),align_wdg);

  vbox=gtk_box_new(GTK_ORIENTATION_VERTICAL,0);
  align_add(align_wdg,vbox);

  /* Create the "reply to CTCP CWIRC queries" check button inside the vbox */
  button=gtk_check_button_new_with_label("reply to CTCP CWIRC queries");
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(button),
	local_reply_to_ctcp?TRUE:FALSE);
  g_signal_connect(G_OBJECT(button),"clicked",
		G_CALLBACK(button_changed),
		(gpointer)REPLY_TO_CTCP_TOGGLE_BUTTON);
  gtk_box_pack_start(GTK_BOX(vbox),button,FALSE,TRUE,0);

  /* Create the "send callsign in CTCP reply", "send grid square in CTCP reply"
     and "send current channel in CTCP reply" check buttons inside a second
     vbox, inside the vbox */
  ctcp_params_zone=gtk_box_new(GTK_ORIENTATION_VERTICAL,0);
  gtk_widget_set_sensitive(ctcp_params_zone,local_reply_to_ctcp?TRUE:FALSE);
  gtk_box_pack_start(GTK_BOX(vbox),ctcp_params_zone,FALSE,TRUE,0);

  button=gtk_check_button_new_with_label("send callsign in CTCP reply");
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(button),
	local_give_callsign_in_ctcp_reply?TRUE:FALSE);
  g_signal_connect(G_OBJECT(button),"clicked",
		G_CALLBACK(button_changed),
		(gpointer)GIVE_CALLSIGN_IN_CTCP_REPLY_TOGGLE_BUTTON);
  gtk_box_pack_start(GTK_BOX(ctcp_params_zone),button,FALSE,TRUE,0);

  button=gtk_check_button_new_with_label("send grid square in CTCP reply");
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(button),
	local_give_gridsquare_in_ctcp_reply?TRUE:FALSE);
  g_signal_connect(G_OBJECT(button),"clicked",
		G_CALLBACK(button_changed),
		(gpointer)GIVE_GRIDSQUARE_IN_CTCP_REPLY_TOGGLE_BUTTON);
  gtk_box_pack_start(GTK_BOX(ctcp_params_zone),button,FALSE,TRUE,0);

  button=gtk_check_button_new_with_label("send current channel in CTCP reply");
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(button),
	local_give_cwchannel_in_ctcp_reply?TRUE:FALSE);
  g_signal_connect(G_OBJECT(button),"clicked",
		G_CALLBACK(button_changed),
		(gpointer)GIVE_CWCHANNEL_IN_CTCP_REPLY_TOGGLE_BUTTON);
  gtk_box_pack_start(GTK_BOX(ctcp_params_zone),button,FALSE,TRUE,0);

  /* Create a zone to contain the "send [..] with CW" buttons inside an vbox,
     inside an alignment widget, inside a labelled frame, inside the table */
  frame=gtk_frame_new(NULL);
  gtk_frame_set_shadow_type(GTK_FRAME(frame),GTK_SHADOW_ETCHED_OUT);
  gtk_frame_set_label(GTK_FRAME(frame),"Additional info in signal");
  gtk_frame_set_label_align(GTK_FRAME(frame),0,.5);
  grid_attach(table,frame,1,2,0,2,
	ATTACH_FILL|ATTACH_EXPAND,ATTACH_FILL|ATTACH_EXPAND,7,7);

  align_wdg=align_new(.5,.5,0,0);
  gtk_container_add(GTK_CONTAINER(frame),align_wdg);

  vbox=gtk_box_new(GTK_ORIENTATION_VERTICAL,0);
  align_add(align_wdg,vbox);

  /* Create the "send callsign with CW" check button inside the vbox */
  button=gtk_check_button_new_with_label("send callsign with CW");
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(button),
	local_send_callsign_with_cw?TRUE:FALSE);
  g_signal_connect(G_OBJECT(button),"clicked",
		G_CALLBACK(button_changed),
		(gpointer)SEND_CALLSIGN_WITH_CW_TOGGLE_BUTTON);
  gtk_box_pack_start(GTK_BOX(vbox),button,FALSE,TRUE,0);

  /* Create the "send grid square with CW" check button inside the vbox */
  button=gtk_check_button_new_with_label("send grid square with CW");
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(button),
	local_send_gridsquare_with_cw?TRUE:FALSE);
  g_signal_connect(G_OBJECT(button),"clicked",
		G_CALLBACK(button_changed),
		(gpointer)SEND_GRIDSQUARE_WITH_CW_TOGGLE_BUTTON);
  gtk_box_pack_start(GTK_BOX(vbox),button,FALSE,TRUE,0);

  /* Create a vbox to contain the callsign and grid square text entries, inside
     an alignment widget, inside the table */
  align_wdg=align_new(.5,.5,0,0);
  grid_attach(table,align_wdg,2,3,0,1,
	ATTACH_FILL|ATTACH_EXPAND,ATTACH_FILL|ATTACH_EXPAND,7,7);

  vbox=gtk_box_new(GTK_ORIENTATION_VERTICAL,0);
  align_add(align_wdg,vbox);

  /* Create the callsign entry, inside an alignment widget, inside the vbox */
  callsign_zone=align_new(.5,.5,0,0);
  gtk_widget_set_sensitive(callsign_zone,local_send_callsign_with_cw ||
	local_give_callsign_in_ctcp_reply?TRUE:FALSE);
  gtk_box_pack_start(GTK_BOX(vbox),callsign_zone,TRUE,TRUE,5);

  vbox2=gtk_box_new(GTK_ORIENTATION_VERTICAL,0);
  align_add(callsign_zone,vbox2);

  label=gtk_label_new("Callsign");
  gtk_label_set_xalign(GTK_LABEL(label),0);
  gtk_box_pack_start(GTK_BOX(vbox2),label,FALSE,TRUE,0);

  callsign_text_entry=gtk_entry_new();
  gtk_editable_set_editable(GTK_EDITABLE(callsign_text_entry),TRUE);
  gtk_entry_set_max_length(GTK_ENTRY(callsign_text_entry),MAX_NICK_SIZE-1);
  gtk_entry_set_text(GTK_ENTRY(callsign_text_entry),sharedmem->callsign);
  gtk_box_pack_start(GTK_BOX(vbox2),callsign_text_entry,FALSE,TRUE,0);

  /* Create the grid square entry, inside an alignment widget, inside the vbox*/
  align_wdg=align_new(.5,.5,0,0);
  gtk_box_pack_start(GTK_BOX(vbox),align_wdg,TRUE,TRUE,5);

  vbox2=gtk_box_new(GTK_ORIENTATION_VERTICAL,0);
  align_add(align_wdg,vbox2);

  label=gtk_label_new("Grid square");
  gtk_label_set_xalign(GTK_LABEL(label),0);
  gtk_box_pack_start(GTK_BOX(vbox2),label,FALSE,TRUE,0);

  gridsquare_text_entry=gtk_entry_new();
  gtk_editable_set_editable(GTK_EDITABLE(gridsquare_text_entry),TRUE);
  gtk_entry_set_max_length(GTK_ENTRY(gridsquare_text_entry),
	MAX_GRIDSQUARE_SIZE-1);
  gtk_entry_set_text(GTK_ENTRY(gridsquare_text_entry),sharedmem->gridsquare);
  gtk_box_pack_start(GTK_BOX(vbox2),gridsquare_text_entry,FALSE,TRUE,0);

  /* Create a save/change button inside an alignment widget, inside the table */
  align_wdg=align_new(.5,.5,0,0);
  grid_attach(table,align_wdg,3,4,0,1,
	ATTACH_FILL|ATTACH_EXPAND,ATTACH_FILL|ATTACH_EXPAND,7,7);

  button=gtk_button_new_with_label("Change/Save");
  g_signal_connect(G_OBJECT(button),"clicked",
		G_CALLBACK(button_changed),(gpointer)PERSONAL_INFO_SAVE_BUTTON);
  align_add(align_wdg,button);

  /* Create the fifth (sixth) page of the notebook with a table inside */
  label=gtk_label_new("I/O configuration");
  table=gtk_grid_new();
  gtk_notebook_append_page(GTK_NOTEBOOK(notebook),table,label);

  /* Create the "CW input" radio buttons inside an vbox, inside an alignment
     widget, inside a labelled frame, inside the table */
  frame=gtk_frame_new(NULL);
  gtk_frame_set_shadow_type(GTK_FRAME(frame),GTK_SHADOW_ETCHED_OUT);
  gtk_frame_set_label(GTK_FRAME(frame),"CW input");
  gtk_frame_set_label_align(GTK_FRAME(frame),0,.5);
  grid_attach(table,frame,0,1,0,1,
	ATTACH_FILL|ATTACH_EXPAND,ATTACH_FILL|ATTACH_EXPAND,7,7);

  align_wdg=align_new(.5,.5,0,0);
  gtk_container_add(GTK_CONTAINER(frame),align_wdg);

  vbox=gtk_box_new(GTK_ORIENTATION_VERTICAL,0);
  align_add(align_wdg,vbox);

  button=gtk_radio_button_new_with_label(NULL,"mouse");
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(button),
	local_do_mouse_input && !local_do_key_input?TRUE:FALSE);
  g_signal_connect(G_OBJECT(button),"clicked",
		G_CALLBACK(button_changed),(gpointer)MOUSEINPUT_TOGGLE_BUTTON);
  gtk_box_pack_start(GTK_BOX(vbox),button,FALSE,TRUE,0);
  
  button=gtk_radio_button_new_with_label_from_widget
	(GTK_RADIO_BUTTON(button),"real key");
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(button),
	!local_do_mouse_input && local_do_key_input?TRUE:FALSE);
  g_signal_connect(G_OBJECT(button),"clicked",
		G_CALLBACK(button_changed),(gpointer)KEYINPUT_TOGGLE_BUTTON);
  gtk_box_pack_start(GTK_BOX(vbox),button,FALSE,TRUE,0);

  button=gtk_radio_button_new_with_label_from_widget
	(GTK_RADIO_BUTTON(button),"both");
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(button),
	local_do_mouse_input && local_do_key_input?TRUE:FALSE);
  g_signal_connect(G_OBJECT(button),"clicked",
		G_CALLBACK(button_changed),(gpointer)BOTHINPUT_TOGGLE_BUTTON);
  gtk_box_pack_start(GTK_BOX(vbox),button,FALSE,TRUE,0);

  /* Create the "CW output" radio buttons inside an vbox, inside an alignment
     widget, inside a labelled frame, inside the table */
  frame=gtk_frame_new(NULL);
  gtk_frame_set_shadow_type(GTK_FRAME(frame),GTK_SHADOW_ETCHED_OUT);
  gtk_frame_set_label(GTK_FRAME(frame),"CW output");
  gtk_frame_set_label_align(GTK_FRAME(frame),0,.5);
  grid_attach(table,frame,1,2,0,1,
	ATTACH_FILL|ATTACH_EXPAND,ATTACH_FILL|ATTACH_EXPAND,7,7);

  align_wdg=align_new(.5,.5,0,0);
  gtk_container_add(GTK_CONTAINER(frame),align_wdg);

  vbox=gtk_box_new(GTK_ORIENTATION_VERTICAL,0);
  align_add(align_wdg,vbox);

  button=gtk_radio_button_new_with_label(NULL,"soundcard");
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(button),
	local_do_snddev_output && !local_do_sounder_output?TRUE:FALSE);
  g_signal_connect(G_OBJECT(button),"clicked",
		G_CALLBACK(button_changed),
		(gpointer)SNDDEVOUTPUT_TOGGLE_BUTTON);
  gtk_box_pack_start(GTK_BOX(vbox),button,FALSE,TRUE,0);

  button=gtk_radio_button_new_with_label_from_widget
	(GTK_RADIO_BUTTON(button),"sounder");
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(button),
	!local_do_snddev_output && local_do_sounder_output?TRUE:FALSE);
  g_signal_connect(G_OBJECT(button),"clicked",
		G_CALLBACK(button_changed),
		(gpointer)SOUNDEROUTPUT_TOGGLE_BUTTON);
#ifndef LINUX
  gtk_widget_set_sensitive(button,FALSE);
#endif
  gtk_box_pack_start(GTK_BOX(vbox),button,FALSE,TRUE,0);

  button=gtk_radio_button_new_with_label_from_widget
	(GTK_RADIO_BUTTON(button),"both");
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(button),
	local_do_snddev_output && local_do_sounder_output?TRUE:FALSE);
  g_signal_connect(G_OBJECT(button),"clicked",
		G_CALLBACK(button_changed),(gpointer)BOTHOUTPUT_TOGGLE_BUTTON);
  gtk_box_pack_start(GTK_BOX(vbox),button,FALSE,TRUE,0);

  /* Create the "CW sound" radio buttons inside an vbox, inside an alignment
     widget, inside a labelled frame, inside the table */
  cwsound_zone=gtk_frame_new(NULL);
  gtk_frame_set_shadow_type(GTK_FRAME(cwsound_zone),GTK_SHADOW_ETCHED_OUT);
  gtk_frame_set_label(GTK_FRAME(cwsound_zone),"CW sound");
  gtk_frame_set_label_align(GTK_FRAME(cwsound_zone),0,.5);
  gtk_widget_set_sensitive(cwsound_zone,local_do_snddev_output?TRUE:FALSE);
  grid_attach(table,cwsound_zone,2,3,0,1,
	ATTACH_FILL|ATTACH_EXPAND,ATTACH_FILL|ATTACH_EXPAND,7,7);

  align_wdg=align_new(.5,.5,0,0);
  gtk_container_add(GTK_CONTAINER(cwsound_zone),align_wdg);

  vbox=gtk_box_new(GTK_ORIENTATION_VERTICAL,0);
  align_add(align_wdg,vbox);

  button=gtk_radio_button_new_with_label(NULL,"beeps");
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(button),
	local_cwsound==0?TRUE:FALSE);
  g_signal_connect(G_OBJECT(button),"clicked",
		G_CALLBACK(button_changed),
		(gpointer)CWSOUND_BEEPS_RADIO_BUTTON);
  gtk_box_pack_start(GTK_BOX(vbox),button,FALSE,TRUE,0);

  button=gtk_radio_button_new_with_label_from_widget
	(GTK_RADIO_BUTTON(button),"sounder clicks");
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(button),
	local_cwsound==1?TRUE:FALSE);
  gtk_box_pack_start(GTK_BOX(vbox),button,FALSE,TRUE,0);

  /* Create a vbox to contain the "debounce" and "recv_buffering" spinners,
     inside an alignment widget, inside the table */
  align_wdg=align_new(.5,.5,0,0);
  grid_attach(table,align_wdg,3,4,0,1,
	ATTACH_FILL|ATTACH_EXPAND,ATTACH_FILL|ATTACH_EXPAND,7,7);

  vbox=gtk_box_new(GTK_ORIENTATION_VERTICAL,0);
  align_add(align_wdg,vbox);

  /* Create the "debounce" spinner inside an alignment widget inside the vbox */
  key_debounce_zone=align_new(.5,.5,0,0);
  gtk_widget_set_sensitive(key_debounce_zone,local_do_key_input?TRUE:FALSE);
  gtk_box_pack_start(GTK_BOX(vbox),key_debounce_zone,TRUE,TRUE,5);

  vbox2=gtk_box_new(GTK_ORIENTATION_VERTICAL,0);
  align_add(key_debounce_zone,vbox2);

  label=gtk_label_new("Key debounce");
  gtk_label_set_xalign(GTK_LABEL(label),0);
  gtk_box_pack_start(GTK_BOX(vbox2),label,FALSE,TRUE,0);

  adj=(GtkAdjustment *)gtk_adjustment_new(local_debounce,1,15,1,1,0);
  spinner=gtk_spin_button_new(adj,0.1,0);
  gtk_spin_button_set_wrap(GTK_SPIN_BUTTON(spinner),FALSE);
  g_signal_connect(G_OBJECT(adj),"value_changed",
	G_CALLBACK(debounce_changed),(gpointer)spinner);
  gtk_box_pack_start(GTK_BOX(vbox2),spinner,FALSE,TRUE,0);

  /* Create the "recv buffering" spinner inside an alignment widget inside the
     vbox */
  align_wdg=align_new(.5,.5,0,0);
  gtk_box_pack_start(GTK_BOX(vbox),align_wdg,TRUE,TRUE,5);

  vbox2=gtk_box_new(GTK_ORIENTATION_VERTICAL,0);
  align_add(align_wdg,vbox2);

  label=gtk_label_new("Recv buffering");
  gtk_label_set_xalign(GTK_LABEL(label),0);
  gtk_box_pack_start(GTK_BOX(vbox2),label,FALSE,TRUE,0);

  adj=(GtkAdjustment *)gtk_adjustment_new(local_recv_buffering,
	100,3000,100,500,0);
  spinner=gtk_spin_button_new(adj,0.1,0);
  gtk_spin_button_set_wrap(GTK_SPIN_BUTTON(spinner),FALSE);
  g_signal_connect(G_OBJECT(adj),"value_changed",
	G_CALLBACK(recv_buffering_changed),(gpointer)spinner);
  gtk_box_pack_start(GTK_BOX(vbox2),spinner,FALSE,TRUE,0);

  /* Create a vbox to contain the sound device and serial device lines, inside
     an alignment widget, inside the table */
  align_wdg=align_new(.5,.5,0,0);
  grid_attach(table,align_wdg,4,5,0,1,
	ATTACH_FILL|ATTACH_EXPAND,ATTACH_FILL|ATTACH_EXPAND,7,7);

  vbox=gtk_box_new(GTK_ORIENTATION_VERTICAL,0);
  align_add(align_wdg,vbox);

  /* Create the sound device entry, inside an alignment widget, inside the
     vbox */
  sound_device_zone=align_new(.5,.5,0,0);
  gtk_widget_set_sensitive(sound_device_zone,local_do_snddev_output?
	TRUE:FALSE);
  gtk_box_pack_start(GTK_BOX(vbox),sound_device_zone,TRUE,TRUE,5);

  vbox2=gtk_box_new(GTK_ORIENTATION_VERTICAL,0);
  align_add(sound_device_zone,vbox2);

  label=gtk_label_new("Sound device");
  gtk_label_set_xalign(GTK_LABEL(label),0);
  gtk_box_pack_start(GTK_BOX(vbox2),label,FALSE,TRUE,0);

  snddev_text_entry=gtk_entry_new();
  gtk_editable_set_editable(GTK_EDITABLE(snddev_text_entry),TRUE);
  gtk_entry_set_max_length(GTK_ENTRY(snddev_text_entry),FILENAME_MAX-1);
  gtk_entry_set_text(GTK_ENTRY(snddev_text_entry),sharedmem->snddev);
  gtk_box_pack_start(GTK_BOX(vbox2),snddev_text_entry,FALSE,TRUE,0);

  /* Create the serial device entry, inside an alignment widget, inside the
     vbox */
  serial_device_zone=align_new(.5,.5,0,0);
  gtk_widget_set_sensitive(serial_device_zone,local_do_key_input ||
	local_do_sounder_output?TRUE:FALSE);
  gtk_box_pack_start(GTK_BOX(vbox),serial_device_zone,TRUE,TRUE,5);

  vbox2=gtk_box_new(GTK_ORIENTATION_VERTICAL,0);
  align_add(serial_device_zone,vbox2);

  label=gtk_label_new("Serial device");
  gtk_label_set_xalign(GTK_LABEL(label),0);
  gtk_box_pack_start(GTK_BOX(vbox2),label,FALSE,TRUE,0);

  serialdev_text_entry=gtk_entry_new();
  gtk_editable_set_editable(GTK_EDITABLE(serialdev_text_entry),TRUE);
  gtk_entry_set_max_length(GTK_ENTRY(serialdev_text_entry),FILENAME_MAX-1);
  gtk_entry_set_text(GTK_ENTRY(serialdev_text_entry),sharedmem->serialdev);
  gtk_box_pack_start(GTK_BOX(vbox2),serialdev_text_entry,FALSE,TRUE,0);

  /* Create the "USB keyer" check button and its device entry (with the USB
     mice and keyboards to pick from), inside the vbox */
  vbox2=gtk_box_new(GTK_ORIENTATION_VERTICAL,0);
  gtk_box_pack_start(GTK_BOX(vbox),vbox2,TRUE,TRUE,5);

  button=gtk_check_button_new_with_label("USB keyer");
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(button),
	local_do_usbkey_input?TRUE:FALSE);
  g_signal_connect(G_OBJECT(button),"clicked",
		G_CALLBACK(button_changed),(gpointer)USBKEY_TOGGLE_BUTTON);
  gtk_box_pack_start(GTK_BOX(vbox2),button,FALSE,TRUE,0);

  usbkey_device_zone=align_new(0,.5,1,0);
  gtk_widget_set_sensitive(usbkey_device_zone,local_do_usbkey_input?
	TRUE:FALSE);
  gtk_box_pack_start(GTK_BOX(vbox2),usbkey_device_zone,FALSE,TRUE,0);

  usbkeydev_combo=gtk_combo_box_text_new_with_entry();
  cwirc_usbkey_list(add_usbkey_device,usbkeydev_combo);
  gtk_entry_set_max_length(GTK_ENTRY(gtk_bin_get_child(GTK_BIN(usbkeydev_combo))),
	FILENAME_MAX-1);
  gtk_entry_set_text(GTK_ENTRY(gtk_bin_get_child(GTK_BIN(usbkeydev_combo))),
	sharedmem->usbkeydev);
  align_add(usbkey_device_zone,usbkeydev_combo);

  /* Create a save/change button inside an alignment widget, inside the table */
  align_wdg=align_new(.5,.5,0,0);
  grid_attach(table,align_wdg,5,6,0,1,
	ATTACH_FILL|ATTACH_EXPAND,ATTACH_FILL|ATTACH_EXPAND,7,7);

  button=gtk_button_new_with_label("Change/Save");
  g_signal_connect(G_OBJECT(button),"clicked",
		G_CALLBACK(button_changed),(gpointer)IO_CONFIG_SAVE_BUTTON);
  align_add(align_wdg,button);

  /* Create the sixth (or seventh) page of the notebook with a table inside */
  label=gtk_label_new("About");
  table=gtk_grid_new();
  gtk_notebook_append_page(GTK_NOTEBOOK(notebook),table,label);

  /* Create the title/author label inside the table */
  label=gtk_label_new("<span size=\"x-large\">CWirc " VERSION "</span>\n"
			"<span size=\"large\">by F8EJF</span>");
  gtk_label_set_use_markup(GTK_LABEL(label),TRUE);
  grid_attach(table,label,1,2,0,1,
	ATTACH_FILL|ATTACH_EXPAND,ATTACH_FILL|ATTACH_EXPAND,7,7);

  /* Create the general information label inside the table */
  label=gtk_label_new("CWirc - IRC Morse code chat application\n"
		"Version: " VERSION "\n"
		"(c) Pierre-Philippe Coupard F8EJF <pcoupard@skynet.be>\n"
		"2.1.0 : Steve Thielemann KX4XD\n\n"
		"This program is distributed under the terms of the GNU "
				"General Public License");
  grid_attach(table,label,0,1,0,1,
	ATTACH_FILL|ATTACH_EXPAND,ATTACH_FILL|ATTACH_EXPAND,7,7);

  /* Make the window non-resizable */
  gtk_window_set_resizable(GTK_WINDOW(wd),FALSE);

  /* Show all the widgets and the window */
  gtk_widget_show_all(wd);

  /* Add the periodic timeout */
  g_timeout_add(20,gtk_timeout,NULL);

  /* Enter the main GTK loop */
  gtk_main();

  /* Save the current settings in the configuration file */
  cwirc_save_rcfile(cwirc_rcfile_path());

  return(0);
}



/* GTK callback to handle the "delete_event" signals */
static gboolean gtk_delete_event(GtkWidget *wdg,GdkEvent *ev,gpointer data)
{
  /* Stop the frontend */
  sharedmem->stop_frontend=1;

  return(FALSE);
}



/* GTK callback to handle the "destroy" signals */
static void gtk_destroy(GtkWidget *wdg,GdkEvent *ev,gpointer data)
{
  /* Stop the frontend */
  sharedmem->stop_frontend=1;

  gtk_main_quit();
}



/* GTK callback for when a new preset channel is selected. */
static void current_preset_channel_changed(GtkComboBox *combo,gpointer data)
{
  int sel=gtk_combo_box_get_active(combo);
  int i;
  
  /* Did the user select another preset channel ? */
  if(sel>=0 && sel!=sharedmem->currcwchannel)
  {
    /* Acquire the semaphore */
    if(!cwirc_sem_P(sharedmem->semid,SEM_ST))
    {
      /* If the actual channel changed, clear the reception buffer */
      if(sharedmem->cwchannel[sel]!=sharedmem->cwchannel[
		sharedmem->currcwchannel])
      {
        for(i=0;i<MAX_SENDERS;i++)
          sharedmem->sender[i].name[0]=0;
      }

      /* Change the current preset channel and update the spinner's value */
      sharedmem->currcwchannel=sel;
      gtk_adjustment_set_value(GTK_ADJUSTMENT(channel_spinner_adj),
		sharedmem->cwchannel[sharedmem->currcwchannel]);

      /* Release the semaphore */
      cwirc_sem_V(sharedmem->semid,SEM_ST);
    }
  }
}



/* GTK callback for when the value of the "Channel" spinner changes */
static void channel_changed(GtkWidget *wd,GtkSpinButton *spinner)
{
  int new_chan;
  int i;

  new_chan=gtk_spin_button_get_value_as_int(spinner);

  /* If the channel has changed, clear the reception buffer */
  if(new_chan!=sharedmem->cwchannel[sharedmem->currcwchannel])
  {
    /* Acquire the semaphore */
    if(!cwirc_sem_P(sharedmem->semid,SEM_ST))
    {
      for(i=0;i<MAX_SENDERS;i++)
        sharedmem->sender[i].name[0]=0;

      /* Change the channel */
      sharedmem->cwchannel[sharedmem->currcwchannel]=new_chan;

      /* Release the semaphore */
      cwirc_sem_V(sharedmem->semid,SEM_ST);
    }
  }
}



/* GTK callback for when the value of the "RX pitch" scrollbar changes */
static void rxpitch_changed(GtkWidget *wd,GtkRange *scrollbar)
{
  sharedmem->cwrxpitch=gtk_adjustment_get_value(
		gtk_range_get_adjustment(scrollbar));
}



/* GTK callback for when the value of the "TX pitch" scrollbar changes */
static void txpitch_changed(GtkWidget *wd,GtkRange *scrollbar)
{
  sharedmem->cwtxpitch=gtk_adjustment_get_value(
		gtk_range_get_adjustment(scrollbar));
}



/* GTK callback for when the value of the "Squelch" scrollbar changes */
static void squelch_changed(GtkWidget *wd,GtkRange *scrollbar)
{
  sharedmem->squelch=gtk_adjustment_get_value(
		gtk_range_get_adjustment(scrollbar));
}



/* GTK callback for when the value of the "Volume" scrollbar changes */
static void volume_changed(GtkWidget *wd,GtkRange *scrollbar)
{
  sharedmem->volume=gtk_adjustment_get_value(
		gtk_range_get_adjustment(scrollbar));
}



/* GTK callback for when the value of the "QRN level" scrollbar changes */
static void qrnlevel_changed(GtkWidget *wd,GtkRange *scrollbar)
{
  sharedmem->qrnlevel=gtk_adjustment_get_value(
		gtk_range_get_adjustment(scrollbar));
}



/* GTK callback for when the value of the "default signal strength ..."
   scrollbar changes */
static void default_signal_strength_changed(GtkWidget *wd,GtkRange *scrollbar)
{
  sharedmem->default_signal_strength=gtk_adjustment_get_value(
		gtk_range_get_adjustment(scrollbar));
}



/* GTK callback for when the value of the "WPM" spinner changes */
static void wpm_changed(GtkWidget *wd,GtkSpinButton *spinner)
{
  sharedmem->wpm=gtk_spin_button_get_value_as_int(spinner);
}



/* GTK callback for when another CW decoder language is selected. */
static void cw_decoder_language_changed(GtkComboBox *combo,gpointer data)
{
  int sel=gtk_combo_box_get_active(combo);

  if(sel>=0 && sel!=sharedmem->cwcodeset)
    sharedmem->cwcodeset=sel;
}



/* GTK callback for when the value of the "dit weight" spinner changes */
static void dit_weight_changed(GtkWidget *wd,GtkSpinButton *spinner)
{
  sharedmem->dit_weight=gtk_spin_button_get_value_as_int(spinner);
}



/* GTK callback for when an extension program has been selected */
static void extension_program_button_clicked(GtkWidget *wd,gpointer data)
{
  char *errmsg;
  
  if((errmsg=exec_extension_program(cwirc_extensions[GPOINTER_TO_INT(data)],
	extension_shmid))!=NULL)
    error_popup(errmsg);
}



/* GTK callback for when the value of the "debounce" spinner changes */
static void debounce_changed(GtkWidget *wd,GtkSpinButton *spinner)
{
  local_debounce=gtk_spin_button_get_value_as_int(spinner);
}



/* GTK callback for when the value of the "recv_buffering" spinner changes */
static void recv_buffering_changed(GtkWidget *wd,GtkSpinButton *spinner)
{
  local_recv_buffering=gtk_spin_button_get_value_as_int(spinner);
}



/* Add a USB device to the USB keyer device list */
static void add_usbkey_device(const char *spec,const char *name,void *combo)
{
  char buf[300];

  snprintf(buf,sizeof(buf),"%s %s",spec,name);
  gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(combo),buf);
}



/* GTK callback when any of the panel's simple, toggle or radio button change */
static void button_changed(GtkWidget *wd,gpointer button)
{
  char buf[MAX_NICK_SIZE];
  int i,j,k;
  T_BOOL button_active=0;

  /* Get the button's state */
  if(GPOINTER_TO_INT(button)!=IO_CONFIG_SAVE_BUTTON &&
	GPOINTER_TO_INT(button)!=PERSONAL_INFO_SAVE_BUTTON &&
	GPOINTER_TO_INT(button)!=DECODER_RESET_BUTTON)
    button_active=gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(wd))?1:0;

  /* What button was clicked ? */
  switch(GPOINTER_TO_INT(button))
  {
  case IAMBIC_RADIO_BUTTON:
    /* The "iambic" toggle changed state. Since "iambic" is the negation of
       "straight" in our toggle buttons pair, we don't watch "straight". */
    sharedmem->doiambic=button_active;
    gtk_widget_set_sensitive(iambic_keyer_zone,button_active?TRUE:FALSE);
    gtk_widget_set_sensitive(keyer_settings_zone,button_active?TRUE:FALSE);
    gtk_widget_queue_draw(morsekey_drawingarea);
    break;

  case DECODER_RESET_BUTTON:
    sharedmem->reset_decoder=1;
    break;

  case MODEB_TOGGLE_BUTTON:
    /* The "mode-B" radio button changes state. Since "mode-A" is the negation
       of "mode-B" in our toggle buttons pair, we don't watch "mode-A" */
    sharedmem->iambicmode=button_active?1:0;
    gtk_widget_set_sensitive(midelementmodeB_button,button_active?TRUE:FALSE);
    break;

  case DITMEMORY_TOGGLE_BUTTON:
    /* The "dit memory" toggle changed state */
    sharedmem->do_ditmemory=button_active;
    break;

  case DAHMEMORY_TOGGLE_BUTTON:
    /* The "dah memory" toggle changed state */
    sharedmem->do_dahmemory=button_active;
    break;

  case MIDELEMENTMODEB_TOGGLE_BUTTON:
    /* The "mid-element mode-B" toggle changed state */
    sharedmem->do_midelementmodeB=button_active;
    break;

  case AUTOCHARSPACING_TOGGLE_BUTTON:
    /* The "auto character spacing" toggle changed state. */
    sharedmem->do_autocharspacing=button_active;
    gtk_widget_set_sensitive(autowordspacing_button,button_active?TRUE:FALSE);
    break;

  case AUTOWORDSPACING_TOGGLE_BUTTON:
    /* The "auto word spacing" toggle changed state. */
    sharedmem->do_autowordspacing=button_active;
    break;

  case INVERTPADDLES_TOGGLE_BUTTON:
    /* The "invert paddles" toggle changed state. */
    sharedmem->invertpaddles=button_active;
    break;

  case MOUSEINPUT_TOGGLE_BUTTON:
    /* The "mouse" toggle changed state. */
    if(button_active)
    {
      local_do_mouse_input=1;
      local_do_key_input=0;
      gtk_widget_set_sensitive(key_debounce_zone,FALSE);
      gtk_widget_set_sensitive(serial_device_zone,local_do_sounder_output?
  	TRUE:FALSE);
    }
    break;

  case KEYINPUT_TOGGLE_BUTTON:
    /* The "real key" toggle changed state. */
    if(button_active)
    {
      local_do_mouse_input=0;
      local_do_key_input=1;
      gtk_widget_set_sensitive(key_debounce_zone,TRUE);
      gtk_widget_set_sensitive(serial_device_zone,TRUE);
    }
    break;

  case BOTHINPUT_TOGGLE_BUTTON:
    /* The "both" (input) toggle changed state. */
    if(button_active)
    {
      local_do_mouse_input=1;
      local_do_key_input=1;
      gtk_widget_set_sensitive(key_debounce_zone,TRUE);
      gtk_widget_set_sensitive(serial_device_zone,TRUE);
    }
    break;

  case SNDDEVOUTPUT_TOGGLE_BUTTON:
    /* The "soundcard" toggle changed state. */
    if(button_active)
    {
      local_do_snddev_output=1;
      local_do_sounder_output=0;
      gtk_widget_set_sensitive(sound_device_zone,TRUE);
      gtk_widget_set_sensitive(serial_device_zone,local_do_key_input?
		TRUE:FALSE);
      gtk_widget_set_sensitive(cwsound_zone,TRUE);
    }
    break;

  case SOUNDEROUTPUT_TOGGLE_BUTTON:
    /* The "sounder" toggle changed state. */
    if(button_active)
    {
      local_do_snddev_output=0;
      local_do_sounder_output=1;
      gtk_widget_set_sensitive(sound_device_zone,FALSE);
      gtk_widget_set_sensitive(serial_device_zone,TRUE);
      gtk_widget_set_sensitive(cwsound_zone,FALSE);
    }
    break;

  case BOTHOUTPUT_TOGGLE_BUTTON:
    /* The "both" (output) toggle changed state. */
    if(button_active)
    {
      local_do_snddev_output=1;
      local_do_sounder_output=1;
      gtk_widget_set_sensitive(sound_device_zone,TRUE);
      gtk_widget_set_sensitive(serial_device_zone,TRUE);
      gtk_widget_set_sensitive(cwsound_zone,TRUE);
    }
    break;

  case CWSOUND_BEEPS_RADIO_BUTTON:
    /* The "beeps" toggle changed state. Since "sounder clicks" is the negation
       of "beeps" in our toggle buttons pair, we don't watch "sounder clicks".*/
    local_cwsound=button_active?0:1;
    break;

  case IO_CONFIG_SAVE_BUTTON:
    /* The "Save/Change" button (I/O config) was pressed : */
    /* Acquire semaphore to prevent reconfiguring I/O process while it works*/
    cwirc_sem_P(sharedmem->semid,SEM_IO_PROCESS_WORKING);
  
    /* Install the new settings "live" */
    sharedmem->do_mouse_input=local_do_mouse_input;
    sharedmem->do_key_input=local_do_key_input;
    sharedmem->do_snddev_output=local_do_snddev_output;
    sharedmem->cwsound=local_cwsound;
    sharedmem->do_sounder_output=local_do_sounder_output;
    sharedmem->debounce=local_debounce;
    sharedmem->recv_buffering=local_recv_buffering;
    strncpy(sharedmem->snddev,
  	gtk_entry_get_text(GTK_ENTRY(snddev_text_entry)),FILENAME_MAX);
    sharedmem->snddev[FILENAME_MAX-1]=0;
    strncpy(sharedmem->serialdev,
  	gtk_entry_get_text(GTK_ENTRY(serialdev_text_entry)),FILENAME_MAX);
    sharedmem->serialdev[FILENAME_MAX-1]=0;
    sharedmem->do_usbkey_input=local_do_usbkey_input;
    strncpy(sharedmem->usbkeydev,
	gtk_entry_get_text(GTK_ENTRY(gtk_bin_get_child(GTK_BIN(usbkeydev_combo)))),
	FILENAME_MAX);
    sharedmem->usbkeydev[FILENAME_MAX-1]=0;
  
    /* Tell the I/O process to reconfigure itself */
    sharedmem->reconfigure_io_process=1;
  
    /* Release semaphore to prevent reconfiguring I/O process while it works*/
    cwirc_sem_V(sharedmem->semid,SEM_IO_PROCESS_WORKING);
  
    /* Save the settings in the configuration file */
    cwirc_save_rcfile(cwirc_rcfile_path());
    break;

  case USBKEY_TOGGLE_BUTTON:
    /* The "USB keyer" toggle changed state */
    local_do_usbkey_input=button_active;
    gtk_widget_set_sensitive(usbkey_device_zone,button_active?TRUE:FALSE);
    break;

  case REPLY_TO_CTCP_TOGGLE_BUTTON:
    /* The "reply to CTCP queries" button was pressed */
    local_reply_to_ctcp=button_active;
    gtk_widget_set_sensitive(ctcp_params_zone,button_active?TRUE:FALSE);
    if(button_active)
      gtk_widget_set_sensitive(callsign_zone,local_give_callsign_in_ctcp_reply?
  	TRUE:local_send_callsign_with_cw?TRUE:FALSE);
    else
      gtk_widget_set_sensitive(callsign_zone,local_send_callsign_with_cw?
  	TRUE:FALSE);
    break;

  case GIVE_CALLSIGN_IN_CTCP_REPLY_TOGGLE_BUTTON:
    /* The "send callsign in CTCP reply" toggle changed state */
    local_give_callsign_in_ctcp_reply=button_active;
    if(gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(wd)))
      gtk_widget_set_sensitive(callsign_zone,TRUE);
    else
      gtk_widget_set_sensitive(callsign_zone,local_send_callsign_with_cw?
  	TRUE:FALSE);
    break;

  case GIVE_GRIDSQUARE_IN_CTCP_REPLY_TOGGLE_BUTTON:
    /* The "send grid square in CTCP reply" toggle changed state */
    local_give_gridsquare_in_ctcp_reply=button_active;
    break;
  
  case GIVE_CWCHANNEL_IN_CTCP_REPLY_TOGGLE_BUTTON:
    /* The "send current channel in CTCP reply" toggle changed state */
    local_give_cwchannel_in_ctcp_reply=button_active;
    break;

  case SEND_CALLSIGN_WITH_CW_TOGGLE_BUTTON:
    /* The "send callsign with CW" toggle changed state */
    local_send_callsign_with_cw=button_active;
    if(button_active)
      gtk_widget_set_sensitive(callsign_zone,TRUE);
    else
      gtk_widget_set_sensitive(callsign_zone,local_reply_to_ctcp &&
  	local_give_callsign_in_ctcp_reply?TRUE:FALSE);
    break;

  case SEND_GRIDSQUARE_WITH_CW_TOGGLE_BUTTON:
    /* The "send grid square with CW" toggle changed state */
    local_send_gridsquare_with_cw=button_active;
    break;

  case SIMULATE_QRN_TOGGLE_BUTTON:
    /* The "simulate QRN" button changed state */
    sharedmem->simulate_qrn=button_active;
    break;

  case SIMULATE_SIGNAL_STRENGTH_TOGGLE_BUTTON:
    /* The "simulate signal strength ..." toggle changed state */
    sharedmem->simulate_signal_strength=button_active;
    gtk_widget_set_sensitive(simulate_sporadicE_zone,button_active?TRUE:FALSE);
    gtk_widget_set_sensitive(default_signal_strength_zone1,button_active?
		TRUE:FALSE);
    gtk_widget_set_sensitive(default_signal_strength_zone2,button_active?
		TRUE:FALSE);
    break;

  case SIMULATE_SPORADICE_TOGGLE_BUTTON:
    /* The "simulate sporadic-E ..." toggle changed state */
    sharedmem->simulate_sporadicE=button_active;
    break;

  case PERSONAL_INFO_SAVE_BUTTON:
    /* The "Save/Change" button (personal info) was pressed : */
    /* Install the new settings "live" */
    sharedmem->reply_to_ctcp=local_reply_to_ctcp;
    sharedmem->give_callsign_in_ctcp_reply=local_give_callsign_in_ctcp_reply;
    sharedmem->give_gridsquare_in_ctcp_reply=
					local_give_gridsquare_in_ctcp_reply;
    sharedmem->give_cwchannel_in_ctcp_reply=local_give_cwchannel_in_ctcp_reply;
    sharedmem->send_callsign_with_cw=local_send_callsign_with_cw;
    sharedmem->send_gridsquare_with_cw=local_send_gridsquare_with_cw;
  
    /* Acquire semaphore to access the personal info */
    cwirc_sem_P(sharedmem->semid,SEM_PERSONAL_INFO);
  
    /* Force callsign to be upper-case and containing only approved characters*/
    strncpy(buf,gtk_entry_get_text(GTK_ENTRY(callsign_text_entry)),
		MAX_NICK_SIZE);
    buf[MAX_NICK_SIZE-1]=0;
  
    k=strlen(buf);
    sharedmem->callsign[0]=0;
    for(i=j=0;i<k;i++)
      if(buf[i]>='!' && buf[i]!=',' && buf[i]<='}')
      {
        sharedmem->callsign[j++]=toupper(buf[i]);
        sharedmem->callsign[j]=0;
      }
  
    /* Force the formatted callsign back to the text entry */
    gtk_entry_set_text(GTK_ENTRY(callsign_text_entry),sharedmem->callsign);
  
    /* Check the grid square */
    strncpy(buf,gtk_entry_get_text(GTK_ENTRY(gridsquare_text_entry)),
  	MAX_GRIDSQUARE_SIZE);
    if(!buf[0] || cwirc_is_grid_square(buf))
    {
      /* Force the grid square to be upper-case */
      k=strlen(buf);
      for(i=0;i<k;i++)
        sharedmem->gridsquare[i]=toupper(buf[i]);
      sharedmem->gridsquare[i]=0;
    }
  
    /* Force the formatted grid square back to the text entry */
    gtk_entry_set_text(GTK_ENTRY(gridsquare_text_entry),sharedmem->gridsquare);
  
    /* Release semaphore to prevent reconfiguring I/O process while it works*/
    cwirc_sem_V(sharedmem->semid,SEM_PERSONAL_INFO);
  
    /* Save the settings in the configuration file */
    cwirc_save_rcfile(cwirc_rcfile_path());
  
    /* Change the sensitivity and title of the propagation simulation zone in
       case a valid grid square was given */
    gtk_widget_set_sensitive(propag_sim_zone,sharedmem->gridsquare[0]?
		TRUE:FALSE);
    gtk_frame_set_label(GTK_FRAME(propag_sim_zone),sharedmem->gridsquare[0]?
  	"Propagation simulation":
  	"Propagation simulation [needs the grid square to be set]");
    break;
  }
}



/* Draw callback for the S-meter : the background image (S-meter or sidetone
   scale), then the needle on top of it */
static gboolean smeter_draw_event(GtkWidget *wdg,cairo_t *cr,gpointer data)
{
  static T_U8 x1[101],y1[101],x2[101],y2[101];
  static int i=1;
  int value;

  /* Is this the first call to this function ? */
  if(i)
  {
    /* Precalculate the needle line coordinates for all possible meter values */
    for(i=0;i<=100;i++)
      calculate_smeter_needle_coordinates(i,&x1[i],&y1[i],&x2[i],&y2[i]);

    i=0;
  }

  /* Make sure the value is bound */
  value=signal_strength;
  if(value<0)
    value=0;
  if(value>100)
    value=100;

  gdk_cairo_set_source_pixbuf(cr,sharedmem->sidetone_mode?
		sidetone_bg_pixbuf:smeter_bg_pixbuf,0,0);
  cairo_paint(cr);

  /* Draw the needle on pixel centers, so a 1-pixel line stays sharp */
  gdk_cairo_set_source_rgba(cr,&smeter_needle_color);
  cairo_set_line_width(cr,1);
  cairo_move_to(cr,x1[value]+.5,y1[value]+.5);
  cairo_line_to(cr,x2[value]+.5,y2[value]+.5);
  cairo_stroke(cr);

  return(TRUE);
}



/* Mouse button press event callback for the S-meter */
static gboolean smeter_pressed_event(GtkWidget *wdg,GdkEventButton *ev,
	gpointer data)
{
  if(ev->type==GDK_BUTTON_PRESS)	/* Filter out double-clicks here */
  {
    sharedmem->sidetone_mode=!sharedmem->sidetone_mode;
    gtk_widget_queue_draw(smeter_drawingarea);
  }

  return(TRUE);
}



/* Draw callback for the "morse key icon" */
static gboolean morsekey_draw_event(GtkWidget *wdg,cairo_t *cr,gpointer data)
{
  gdk_cairo_set_source_pixbuf(cr,sharedmem->doiambic?
		iambickey_bg_pixbuf:straightkey_bg_pixbuf,0,0);
  cairo_paint(cr);

  return(TRUE);
}



/* Mouse button press event callback for the "morse key icon" */
static gboolean morsekey_pressed_event(GtkWidget *wdg,GdkEventButton *ev,
	gpointer data)
{
  if(ev->type==GDK_BUTTON_PRESS)	/* Filter out double-clicks here */
  {
    if(ev->button==1)
      sharedmem->mouseinputbutton0=1;
    else
      sharedmem->mouseinputbutton1=1;
  }

  return(TRUE);
}



/* Mouse button release event callback for the "morse key icon" */
static gboolean morsekey_released_event(GtkWidget *wdg,GdkEventButton *ev,
	gpointer data)
{
  if(ev->button==1)
    sharedmem->mouseinputbutton0=0;
  else
    sharedmem->mouseinputbutton1=0;

  return(TRUE);
}



/* Calculate the coordinates of the S-meter's needle within the S-meter box
   given the meter's value */
static void calculate_smeter_needle_coordinates(int value,T_U8 *x1,T_U8 *y1,
	T_U8 *x2,T_U8 *y2)
{
  double nr_rad;
  double angle;
  int nl;
  int ncx,ncy,ntx,nty;
  int x,y,w,h;

  w=smeter_width;
  h=smeter_height;
  x=w/2;
  y=(h+SMETER_ARC_DOWN_OFFSET)/2;

  /* Calculate the needle range in radians */
  nr_rad=(SMETER_NEEDLE_RANGE*M_PI)/180;

  /* Calculate the needle's length in the S-meter rectangle */
  nl=w/(2*tan(nr_rad/2)*cos(nr_rad/2));

  /* Calculate the angle of the needle with the given value */
  angle=((50-value)*nr_rad)/100+M_PI_2;

  /* Calculate the coordinates of the needle's ends in the S-meter rectangle */
  ncx=0;
  ncy=h-nl;
  ntx=nl*cos(angle);
  nty=ncy+nl*sin(angle);

  /* Calculate where the needle intersects with the absissa in the rectangle
     box, so we clip what's below it and that's not supposed to be visible */
  if(nl>h)
  {
    ncx=((ncx+ntx)*(nl-h))/nl;
    ncy=0;
  }

  /* Calculate the final line's endpoints' coordinates */
  *x1=x+ncx;
  *y1=y+h/2-ncy;
  *x2=x+(ntx*.8);
  *y2=y+h/2-(nty*.8);
}



/* Attach a widget to a grid the way gtk_table_attach() did with a GtkTable :
   columns left to right-1, rows top to bottom-1, the cell's attach options
   and the padding around the widget */
static void grid_attach(GtkWidget *grid,GtkWidget *child,int left,int right,
	int top,int bottom,int xoptions,int yoptions,int xpadding,int ypadding)
{
  gtk_widget_set_hexpand(child,xoptions&ATTACH_EXPAND?TRUE:FALSE);
  gtk_widget_set_vexpand(child,yoptions&ATTACH_EXPAND?TRUE:FALSE);
  gtk_widget_set_halign(child,xoptions&ATTACH_FILL?GTK_ALIGN_FILL:
	GTK_ALIGN_CENTER);
  gtk_widget_set_valign(child,yoptions&ATTACH_FILL?GTK_ALIGN_FILL:
	GTK_ALIGN_CENTER);
  gtk_widget_set_margin_start(child,xpadding);
  gtk_widget_set_margin_end(child,xpadding);
  gtk_widget_set_margin_top(child,ypadding);
  gtk_widget_set_margin_bottom(child,ypadding);
  gtk_grid_attach(GTK_GRID(grid),child,left,top,right-left,bottom-top);
}



/* GtkAlignment's job : place one child in the space the container gets.
   A scale of 1 stretches the child, otherwise it keeps its natural size at
   the start (align < .5), center (.5) or end (> .5). align_add() puts the
   child in. */
static GtkAlign align_from(float align,float scale)
{
  if(scale>=1)
    return(GTK_ALIGN_FILL);
  return(align<.5?GTK_ALIGN_START:align>.5?GTK_ALIGN_END:GTK_ALIGN_CENTER);
}

static GtkWidget *align_new(float xalign,float yalign,float xscale,
	float yscale)
{
  GtkWidget *box;

  box=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,0);

  /* Expand only where it's packed or attached to expand, like GtkAlignment */
  gtk_widget_set_hexpand(box,FALSE);
  gtk_widget_set_vexpand(box,FALSE);
  g_object_set_data(G_OBJECT(box),"cwirc-halign",
	GINT_TO_POINTER(align_from(xalign,xscale)));
  g_object_set_data(G_OBJECT(box),"cwirc-valign",
	GINT_TO_POINTER(align_from(yalign,yscale)));
  return(box);
}

static void align_add(GtkWidget *align,GtkWidget *child)
{
  gtk_widget_set_halign(child,
	GPOINTER_TO_INT(g_object_get_data(G_OBJECT(align),"cwirc-halign")));
  gtk_widget_set_valign(child,
	GPOINTER_TO_INT(g_object_get_data(G_OBJECT(align),"cwirc-valign")));
  gtk_box_pack_start(GTK_BOX(align),child,TRUE,TRUE,0);
}



/* Make a pixbuf from one of our XPM images, with the shared decoder : newer
   gdk-pixbuf versions don't load XPM anymore */
static void free_pixels(guchar *pixels,gpointer data)
{
  g_free(pixels);
}

static GdkPixbuf *pixbuf_from_xpm(char **xpm)
{
  uint32_t *pixels;
  guchar *rgba;
  int w,h,i;

  /* Our images are built in : only running out of memory can fail here */
  if((pixels=cwirc_xpm_decode(xpm,&w,&h))==NULL)
    g_error("CWirc : cannot decode a built-in image");

  rgba=g_malloc((gsize)w*h*4);
  for(i=0;i<w*h;i++)
  {
    rgba[i*4]=(pixels[i]>>16)&0xFF;
    rgba[i*4+1]=(pixels[i]>>8)&0xFF;
    rgba[i*4+2]=pixels[i]&0xFF;
    rgba[i*4+3]=pixels[i]>>24;
  }
  free(pixels);

  return(gdk_pixbuf_new_from_data(rgba,GDK_COLORSPACE_RGB,TRUE,8,w,h,w*4,
	free_pixels,NULL));
}



/* Make an error popup with a message and an OK button */
static void error_popup(char *message)
{
  /* Create the popup window */
  popup_wd=gtk_dialog_new();
  gtk_window_set_title(GTK_WINDOW(popup_wd),"Error");
  gtk_window_set_transient_for(GTK_WINDOW(popup_wd),GTK_WINDOW(wd));

  label=gtk_label_new(message);
  gtk_widget_set_margin_start(label,10);
  gtk_widget_set_margin_end(label,10);
  gtk_widget_set_margin_top(label,10);
  gtk_widget_set_margin_bottom(label,10);
  gtk_box_pack_start(GTK_BOX(gtk_dialog_get_content_area(GTK_DIALOG(popup_wd))),
	label,TRUE,TRUE,0);

  /* The "Okay" button, or closing the popup, destroys it */
  gtk_dialog_add_button(GTK_DIALOG(popup_wd),"Okay",GTK_RESPONSE_OK);
  g_signal_connect(G_OBJECT(popup_wd),"response",
	G_CALLBACK(gtk_widget_destroy),NULL);

  gtk_widget_show_all(popup_wd);
}



/* GTK timeout callback : this is were we update the S-meter, the automatic
   decoder line and watch for external orders to stop the frontend. */
static gint gtk_timeout(gpointer data)
{
  char wpm[9];

  /* Notice if the I/O process or the extension program have exited */
  cwirc_frontend_poll();

  /* Check if we have a message from the I/O process */
  if(!cwirc_sem_P(sharedmem->semid,SEM_IO_PROCESS_MSG))	/* Acquire semaphore */
  {
    if(sharedmem->io_process_msg[0])
    {
      error_popup(sharedmem->io_process_msg);
      sharedmem->io_process_msg[0]=0;
    }

    /* Release the semaphore */
    cwirc_sem_V(sharedmem->semid,SEM_IO_PROCESS_MSG);
  }

  
  /* Do we need to stop the gui ? */
  if(sharedmem->stop_frontend)
  {
    gtk_main_quit();
    return(FALSE);
  }

  /* Emulate the S-meter */
  signal_strength_prev=signal_strength;
  signal_strength=(signal_strength+sharedmem->recv_signal)/2;
  if(signal_strength!=signal_strength_prev)
    gtk_widget_queue_draw(smeter_drawingarea);

  /* Has the decoded morse line been updated ? */
  if(sharedmem->decoded_msg_updated)
  {
    /* Update the decoded morse line */
    gtk_entry_set_text(GTK_ENTRY(decoder_text_entry),
	sharedmem->decoded_msg_buf);
    gtk_editable_set_position(GTK_EDITABLE(decoder_text_entry),-1);

    /* Update the WPM label */
    if(sharedmem->decoded_msg_wpm>-1)
      sprintf(wpm,"%.0f WPM",sharedmem->decoded_msg_wpm);
    else
      sprintf(wpm,"? WPM");
    gtk_label_set_text(GTK_LABEL(decoder_wpm_label),wpm);

    sharedmem->decoded_msg_updated=0;
  }

  return(TRUE);
}
