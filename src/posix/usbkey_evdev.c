/* CWirc - USB keyer input, Linux version (evdev)
   (c) Steve Thielemann KX4XD - 2026

   Reads the keyer's input event devices (a HID keyer usually has a mouse and
   a keyboard interface : all the ones that match are used), and grabs them so
   the keyer's clicks and keys don't reach the desktop.

   The event devices are only readable by root and the "input" group by
   default. A udev rule gives the logged-in user access to just the keyer :
     SUBSYSTEM=="input", ATTRS{idVendor}=="34bf", ATTRS{idProduct}=="ff0b", \
	TAG+="uaccess"
   in /etc/udev/rules.d/70-cwirc-usbkey.rules

   This program is distributed under the terms of the GNU General Public License
   See the COPYING file for details
*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/ioctl.h>
#include <linux/input.h>

#include "iodev.h"



#define MAX_FDS		8
#define INPUT_DIR	"/dev/input"
#define SYSFS_INPUT	"/sys/class/input"



static int fds[MAX_FDS];
static int nb_fds=0;
static T_BOOL left,right,middle,lctrl,rctrl;
static char errmsg[512];



/* Read a one-line sysfs file into buf, without the newline. 0 or -1 */
static int read_sysfs(const char *event,const char *what,char *buf,int size)
{
  char path[512];
  FILE *f;

  snprintf(path,sizeof(path),SYSFS_INPUT "/%s/device/%s",event,what);
  if((f=fopen(path,"r"))==NULL)
    return(-1);
  if(fgets(buf,size,f)==NULL)
    buf[0]=0;
  fclose(f);
  buf[strcspn(buf,"\n")]=0;
  return(0);
}



/* "vvvv:pppp", alone or followed by a space and the name (as listed) */
static int parse_ids(const char *spec,unsigned *v,unsigned *p)
{
  int i;

  for(i=0;i<9;i++)
    if(i==4?spec[i]!=':':!isxdigit((unsigned char)spec[i]))
      return(0);
  if(spec[9] && spec[9]!=' ')
    return(0);
  return(sscanf(spec,"%4x:%4x",v,p)==2);
}



/* Case-insensitive substring search */
static int contains(const char *hay,const char *needle)
{
  size_t n=strlen(needle);

  for(;*hay;hay++)
    if(!strncasecmp(hay,needle,n))
      return(1);
  return(0);
}



/* Is /dev/input/<event> a device matching spec ? */
static int matches(const char *event,const char *spec)
{
  char vid[16],pid[16],name[256];
  unsigned v,p;

  if(read_sysfs(event,"id/vendor",vid,sizeof(vid)) ||
	read_sysfs(event,"id/product",pid,sizeof(pid)))
    return(0);
  if(read_sysfs(event,"name",name,sizeof(name)))
    name[0]=0;

  /* vvvv:pppp */
  if(parse_ids(spec,&v,&p))
    return(strtoul(vid,NULL,16)==v && strtoul(pid,NULL,16)==p);

  return(spec[0] && contains(name,spec));
}



static int is_event(const struct dirent *d)
{
  return(!strncmp(d->d_name,"event",5));
}



/* Is a key or button down right now ? */
static T_BOOL key_down(const unsigned char *bits,int code)
{
  return((bits[code/8]>>(code%8))&1);
}



/* Add an opened event device to our list, grabbing it */
static void add_fd(int fd)
{
  unsigned char bits[KEY_MAX/8+1];

  /* Grab it, so the keyer doesn't click and type on the desktop. Not fatal :
     a FIFO used for testing can't be grabbed */
  ioctl(fd,EVIOCGRAB,1);

  /* Pick up the current state of the buttons */
  memset(bits,0,sizeof(bits));
  if(ioctl(fd,EVIOCGKEY(sizeof(bits)),bits)>=0)
  {
    left|=key_down(bits,BTN_LEFT);
    right|=key_down(bits,BTN_RIGHT);
    middle|=key_down(bits,BTN_MIDDLE);
    lctrl|=key_down(bits,KEY_LEFTCTRL);
    rctrl|=key_down(bits,KEY_RIGHTCTRL);
  }
  fds[nb_fds++]=fd;
}



char *cwirc_usbkey_open(const char *device)
{
  struct dirent **list;
  char path[300];
  int n,i,fd;
  int denied=0;

  cwirc_usbkey_close();
  left=right=middle=lctrl=rctrl=0;

  /* An explicit device path */
  if(device[0]=='/')
  {
    if((fd=open(device,O_RDONLY|O_NONBLOCK))==-1)
    {
      snprintf(errmsg,sizeof(errmsg),"cannot open USB keyer %s : %s",device,
	strerror(errno));
      return(errmsg);
    }
    add_fd(fd);
    return(NULL);
  }

  /* Look for the matching event devices */
  if((n=scandir(SYSFS_INPUT,&list,is_event,alphasort))<0)
  {
    snprintf(errmsg,sizeof(errmsg),"cannot list the input devices : %s",
	strerror(errno));
    return(errmsg);
  }
  for(i=0;i<n;i++)
  {
    if(nb_fds<MAX_FDS && matches(list[i]->d_name,device))
    {
      snprintf(path,sizeof(path),INPUT_DIR "/%s",list[i]->d_name);
      if((fd=open(path,O_RDONLY|O_NONBLOCK))!=-1)
        add_fd(fd);
      else if(errno==EACCES)
        denied=1;
    }
    free(list[i]);
  }
  free(list);

  if(nb_fds)
    return(NULL);
  if(denied)
    snprintf(errmsg,sizeof(errmsg),"no permission to read the USB keyer "
	"\"%s\". Add a udev rule (see README.usbkey) or join the \"input\" "
	"group.",device);
  else
    snprintf(errmsg,sizeof(errmsg),"no USB keyer matches \"%s\" (is it "
	"plugged in ?)",device);
  return(errmsg);
}



int cwirc_usbkey_read(T_BOOL *button0,T_BOOL *button1)
{
  struct input_event ev[32];
  ssize_t r;
  int i,j,lost=0;

  for(i=0;i<nb_fds;i++)
    for(;;)
    {
      if((r=read(fds[i],ev,sizeof(ev)))<=0)
      {
        if(r==0 || (errno!=EAGAIN && errno!=EINTR))
          lost=1;	/* Unplugged (ENODEV), or the test FIFO was closed */
        break;
      }
      for(j=0;j<(int)(r/sizeof(ev[0]));j++)
        if(ev[j].type==EV_KEY && ev[j].value!=2)	/* Not autorepeats */
          switch(ev[j].code)
          {
          case BTN_LEFT: left=ev[j].value; break;
          case BTN_RIGHT: right=ev[j].value; break;
          case BTN_MIDDLE: middle=ev[j].value; break;
          case KEY_LEFTCTRL: lctrl=ev[j].value; break;
          case KEY_RIGHTCTRL: rctrl=ev[j].value; break;
          }
    }

  if(lost || !nb_fds)
  {
    cwirc_usbkey_close();
    *button0=*button1=0;
    return(-1);
  }

  *button0=left || lctrl;
  *button1=right || middle || rctrl;
  return(0);
}



void cwirc_usbkey_close(void)
{
  int i;

  for(i=0;i<nb_fds;i++)
    close(fds[i]);		/* Also releases the grab */
  nb_fds=0;
  left=right=middle=lctrl=rctrl=0;
}



void cwirc_usbkey_list(void (*cb)(const char *spec,const char *name,void *ud),
	void *ud)
{
  struct dirent **list;
  char vid[16],pid[16],name[256],seen[64][10];
  const char *n;
  int nb,i,j,nb_seen=0;

  if((nb=scandir(SYSFS_INPUT,&list,is_event,alphasort))<0)
    return;
  for(i=0;i<nb;i++)
  {
    if(!read_sysfs(list[i]->d_name,"id/vendor",vid,sizeof(vid)) &&
	!read_sysfs(list[i]->d_name,"id/product",pid,sizeof(pid)) &&
	!read_sysfs(list[i]->d_name,"name",name,sizeof(name)) &&
	strcmp(vid,"0000") && nb_seen<64)
    {
      /* One entry per USB device */
      snprintf(seen[nb_seen],sizeof(seen[0]),"%.4s:%.4s",vid,pid);
      for(j=0;j<nb_seen && strcmp(seen[j],seen[nb_seen]);j++);
      if(j==nb_seen)
      {
        for(n=name;*n==' ';n++);
        cb(seen[nb_seen++],n,ud);
      }
    }
    free(list[i]);
  }
  free(list);
}
