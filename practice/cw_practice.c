/* cw_practice - CWirc extension that sends blocks of text or random code
   groups as morse, for code practice.
   (c) Steve Thielemann KX4XD - 2026

   CWirc lists every executable in its extensions directory as a button on the
   "Extensions" area of its main tab. Clicking this one starts sending; clicking
   it again stops it. What gets sent is set in practice.conf, in
   ~/.config/cwirc (Linux) or %APPDATA%\CWirc (Windows), which is created with
   commented defaults the first time it runs.

   In sidetone mode (click the S-meter) you are the only one who hears it,
   which is handy for solo copying practice. In normal mode it goes out on the
   current CW channel, so everybody tuned there can copy along.

   Usage:
     cw_practice --cwirc <shmid>   (how CWirc starts it)
     cw_practice --print           show what would be sent and its morse,
                                   without needing CWirc

   This program is distributed under the terms of the GNU General Public License
   See the COPYING file for details
*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>
#include <errno.h>
#include <signal.h>
#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

#include "types.h"
#include "extension.h"
#include "ipc.h"
#include "platform.h"

#define SAMPLE_RATE	44100
#define MAX_TEXT	(1024*1024)
#define KOCH_ORDER	"KMURESNAPTLWI.JZ=FOY,VG5/Q92H38B?47C1D60X"

/* Settings */
static double wpm=20;		/* Character speed */
static double eff_wpm=0;	/* Farnsworth effective speed (0 = same) */
static char mode[32]="groups";	/* groups | text | words */
static char textpath[1024]="";	/* File, or directory to pick a file from */
static int block_words=50;	/* text mode : words per block (0 = all) */
static int nb_groups=25;	/* groups / words mode : how many */
static int group_len=5;		/* groups mode : characters per group */
static int koch=0;		/* groups mode : use first N Koch characters */
static char charset[128]="ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
static char preamble[128]="VVV VVV";
static char postamble[128]="<AR>";
static double start_delay=2;	/* Seconds before sending starts */

static struct cwirc_extension_api *api=NULL;

/* Morse table */
static const struct { char c; const char *code; } morse[]=
{
  {'A',".-"},{'B',"-..."},{'C',"-.-."},{'D',"-.."},{'E',"."},{'F',"..-."},
  {'G',"--."},{'H',"...."},{'I',".."},{'J',".---"},{'K',"-.-"},{'L',".-.."},
  {'M',"--"},{'N',"-."},{'O',"---"},{'P',".--."},{'Q',"--.-"},{'R',".-."},
  {'S',"..."},{'T',"-"},{'U',"..-"},{'V',"...-"},{'W',".--"},{'X',"-..-"},
  {'Y',"-.--"},{'Z',"--.."},
  {'0',"-----"},{'1',".----"},{'2',"..---"},{'3',"...--"},{'4',"....-"},
  {'5',"....."},{'6',"-...."},{'7',"--..."},{'8',"---.."},{'9',"----."},
  {'.',".-.-.-"},{',',"--..--"},{'?',"..--.."},{'/',"-..-."},{'=',"-...-"},
  {'+',".-.-."},{'-',"-....-"},{'(',"-.--."},{')',"-.--.-"},{'\'',".----."},
  {':',"---..."},{';',"-.-.-."},{'"',".-..-."},{'@',".--.-."},{'!',"-.-.--"},
  {'&',".-..."},{'_',"..--.-"},{'$',"...-..-"},
  {0,NULL}
};

static const char *morse_of(char c)
{
  int i;

  c=toupper((unsigned char)c);
  for(i=0;morse[i].c;i++)
    if(morse[i].c==c)
      return(morse[i].code);
  return(NULL);
}



/* ---- Timing, driven by CWirc's audio sample clock ---- */

static int semno=0;
static long long clock_samples=0;	/* Samples elapsed since we started */

/* Wait until CWirc has produced "until" samples since we started */
static void wait_until(long long until)
{
  int avail;

  if(!api)	/* --print mode : nothing to wait for */
  {
    clock_samples=until;
    return;
  }

  while(clock_samples<until)
  {
    if(cwirc_sem_P(api->semid,semno))
      exit(1);
    avail=api->out_audiobuf_end-api->out_audiobuf_start;
    if(avail<0)
      avail+=AUDIOBUF_SIZE;
    api->out_audiobuf_start=api->out_audiobuf_end;	/* Consume them */
    cwirc_sem_V(api->semid,semno);
    semno=semno?0:1;
    clock_samples+=avail;
  }
}

static long long ms_to_samples(double ms)
{
  return((long long)(ms*SAMPLE_RATE/1000.0+0.5));
}

static void key(int down,double ms)
{
  if(api)
    api->in_key=down;
  wait_until(clock_samples+ms_to_samples(ms));
}



/* ---- Sending ---- */

static double dit_ms,char_gap_ms,word_gap_ms;

static void compute_timing(void)
{
  double ta;

  dit_ms=1200.0/wpm;
  char_gap_ms=3*dit_ms;
  word_gap_ms=7*dit_ms;

  /* Farnsworth spacing (ARRL formula) : characters at full speed, extra
     space between characters and words to bring the overall speed down */
  if(eff_wpm>0 && eff_wpm<wpm)
  {
    ta=(60.0*wpm-37.2*eff_wpm)/(eff_wpm*wpm)*1000.0;	/* ms */
    char_gap_ms=3*ta/19;
    word_gap_ms=7*ta/19;
  }
}

/* Send one sequence of dits and dahs. The gap after it is handled by the
   caller. */
static void send_code(const char *code)
{
  for(;*code;code++)
  {
    key(1,*code=='-'?3*dit_ms:dit_ms);
    key(0,code[1]?dit_ms:0);
  }
}

/* Send a text, with <XX> denoting a prosign (letters run together). Prints
   the morse to "out" if not NULL. */
static void send_text(const char *s,FILE *out)
{
  int pending_gap=0;	/* 0 none, 1 char, 2 word */
  const char *code;
  char prosign[64];

  while(*s)
  {
    if(isspace((unsigned char)*s))
    {
      pending_gap=2;
      s++;
      continue;
    }

    /* Build the code of this character or prosign */
    prosign[0]=0;
    if(*s=='<' && strchr(s,'>'))
    {
      for(s++;*s && *s!='>';s++)
        if((code=morse_of(*s))!=NULL &&
		strlen(prosign)+strlen(code)<sizeof(prosign))
          strcat(prosign,code);
      if(*s=='>')
        s++;
    }
    else
    {
      if((code=morse_of(*s))!=NULL)
        strcpy(prosign,code);
      s++;
    }
    if(!prosign[0])	/* Unknown character : skip it */
      continue;

    if(pending_gap==2)
    {
      key(0,word_gap_ms);
      if(out)
        fputs(" / ",out);
    }
    else if(pending_gap==1)
    {
      key(0,char_gap_ms);
      if(out)
        fputc(' ',out);
    }
    send_code(prosign);
    if(out)
      fputs(prosign,out);
    pending_gap=1;
  }
  if(out)
    fputc('\n',out);
}



/* ---- Building what to send ---- */

static char *read_file(const char *path)
{
  FILE *f;
  char *buf;
  size_t n;

  if((f=fopen(path,"r"))==NULL)
    return(NULL);
  buf=malloc(MAX_TEXT+1);
  n=fread(buf,1,MAX_TEXT,f);
  buf[n]=0;
  fclose(f);
  return(buf);
}

/* If path is a directory, pick a random regular file in it */
static char *pick_text_file(const char *path)
{
  static char chosen[2048];
  const char *name;
  cwirc_dir *d;
  int n=0;

  if(!cwirc_is_dir(path))
    return((char *)path);
  if((d=cwirc_dir_open(path))==NULL)
    return(NULL);
  chosen[0]=0;
  while((name=cwirc_dir_next(d))!=NULL)
  {
    char full[2048];

    if(name[0]=='.')
      continue;
    snprintf(full,sizeof(full),"%s%c%s",path,CWIRC_PATH_SEP,name);
    if(cwirc_is_file(full) && rand()%(++n)==0)
      strcpy(chosen,full);	/* Reservoir sampling : uniform pick */
  }
  cwirc_dir_close(d);
  return(chosen[0]?chosen:NULL);
}

/* Keep only characters we can send, collapsing all whitespace */
static void clean_text(char *s)
{
  char *start=s,*d=s;
  int space=0;

  for(;*s;s++)
  {
    if(isspace((unsigned char)*s))
      space=1;
    else if(morse_of(*s) || *s=='<' || *s=='>')
    {
      if(space && d>start)
        *d++=' ';
      space=0;
      *d++=toupper((unsigned char)*s);
    }
  }
  *d=0;
}

/* Text mode : a block of block_words words from a file, starting at a
   random paragraph */
static char *make_text_block(void)
{
  char *path,*raw,*p,*starts[4096],*out;
  int nstarts=0,words,i;

  if(!textpath[0])
  {
    fprintf(stderr,"cw_practice : mode=text needs file= in the config.\n");
    return(NULL);
  }
  if((path=pick_text_file(textpath))==NULL || (raw=read_file(path))==NULL)
  {
    fprintf(stderr,"cw_practice : cannot read \"%s\".\n",textpath);
    return(NULL);
  }

  /* Paragraph starts : beginning of file, and after each blank line */
  starts[nstarts++]=raw;
  for(p=raw;*p && nstarts<4096;p++)
    if(p[0]=='\n' && p[1]=='\n')
    {
      while(*p=='\n' || *p=='\r')
        p++;
      if(*p)
        starts[nstarts++]=p;
      p--;
    }
  p=block_words>0?starts[rand()%nstarts]:raw;

  out=strdup(p);
  free(raw);
  clean_text(out);

  /* Cut after block_words words */
  if(block_words>0)
    for(i=0,words=1;out[i];i++)
      if(out[i]==' ' && ++words>block_words)
      {
        out[i]=0;
        break;
      }
  return(out);
}

/* Words mode : nb_groups random words taken from a file */
static char *make_random_words(void)
{
  char *path,*raw,**w,*out,*tok;
  int n=0,i;

  if(!textpath[0] || (path=pick_text_file(textpath))==NULL ||
	(raw=read_file(path))==NULL)
  {
    fprintf(stderr,"cw_practice : mode=words needs a readable file=.\n");
    return(NULL);
  }
  clean_text(raw);
  w=malloc(sizeof(char *)*(strlen(raw)/2+2));
  for(tok=strtok(raw," ");tok;tok=strtok(NULL," "))
    w[n++]=tok;
  if(!n)
  {
    free(w);
    free(raw);
    return(NULL);
  }
  out=malloc(nb_groups*64+1);
  out[0]=0;
  for(i=0;i<nb_groups;i++)
  {
    if(i)
      strcat(out," ");
    strncat(out,w[rand()%n],62);
  }
  free(w);
  free(raw);
  return(out);
}

/* Groups mode : random code groups */
static char *make_groups(void)
{
  char set[128],*out;
  int i,j,k=0,len;

  if(koch>=2)
  {
    len=koch<(int)strlen(KOCH_ORDER)?koch:(int)strlen(KOCH_ORDER);
    memcpy(set,KOCH_ORDER,len);
    set[len]=0;
  }
  else
  {
    for(i=0,len=0;charset[i] && len<127;i++)	/* Keep sendable chars only */
      if(morse_of(charset[i]))
        set[len++]=toupper((unsigned char)charset[i]);
    set[len]=0;
  }
  if(!len || group_len<1 || nb_groups<1)
    return(NULL);

  out=malloc(nb_groups*(group_len+1)+1);
  for(i=0;i<nb_groups;i++)
  {
    if(i)
      out[k++]=' ';
    for(j=0;j<group_len;j++)
      out[k++]=set[rand()%len];
  }
  out[k]=0;
  return(out);
}



/* ---- Configuration ---- */

static const char default_conf[]=
"# cw_practice settings - this file is re-read every time practice starts\n"
"\n"
"# Character speed, in words per minute\n"
"wpm=20\n"
"# Farnsworth overall speed (extra spacing between characters and words).\n"
"# 0 = no Farnsworth spacing\n"
"effective_wpm=0\n"
"\n"
"# What to send :\n"
"#   groups : random code groups (see groups, group_length, koch, charset)\n"
"#   text   : a block of text from a file (see file, block_words)\n"
"#   words  : random words picked from a file (see file, groups)\n"
"mode=groups\n"
"\n"
"# Text file for text/words modes. If this is a directory, a random file in\n"
"# it is used each time. ~ means your home directory.\n"
#ifdef _WIN32
"file=~/AppData/Roaming/CWirc/texts\n"
#else
"file=~/.config/cwirc/texts\n"
#endif
"# text mode : how many words to send, starting at a random paragraph.\n"
"# 0 = send the whole file.\n"
"block_words=50\n"
"\n"
"# groups/words modes : how many groups (or words) to send\n"
"groups=25\n"
"group_length=5\n"
"# Koch method : use only the first N characters of the Koch order\n"
"# (" KOCH_ORDER ")\n"
"# 0 = use charset instead\n"
"koch=0\n"
"charset=ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789\n"
"\n"
"# Sent before and after the practice. <AR>, <SK>, <BT>, <KN> are prosigns.\n"
"preamble=VVV VVV\n"
"postamble=<AR>\n"
"# Seconds to wait before starting\n"
"start_delay=2\n";

static const char sample_text[]=
"The quick brown fox jumps over the lazy dog. Pack my box with five dozen\n"
"liquor jugs.\n"
"\n"
"Morse code was used on telegraph lines long before radio. Operators could\n"
"copy messages by ear at thirty words per minute or more.\n"
"\n"
"Learning to copy in your head takes practice. Listen to the rhythm of each\n"
"character rather than counting dits and dahs.\n";

static void expand_home(char *dst,const char *src,size_t size)
{
  cwirc_expand_path(dst,size,src);
}

static void load_config(FILE *log)
{
  char dir[1024],path[1100],line[1200],*eq,*v,*e;
  FILE *f;

  if(cwirc_user_dir(dir,sizeof(dir)))
    return;
  snprintf(path,sizeof(path),"%s%cpractice.conf",dir,CWIRC_PATH_SEP);

  if((f=fopen(path,"r"))==NULL)
  {
    /* First run : create the config file and a sample text directory */
    if((f=fopen(path,"w"))!=NULL)
    {
      fputs(default_conf,f);
      fclose(f);
      fprintf(log,"cw_practice : created %s\n",path);
    }
    snprintf(line,sizeof(line),"%s%ctexts",dir,CWIRC_PATH_SEP);
    if(cwirc_mkdir(line)==0)
    {
      snprintf(line,sizeof(line),"%s%ctexts%csample.txt",dir,CWIRC_PATH_SEP,
	CWIRC_PATH_SEP);
      if((f=fopen(line,"w"))!=NULL)
      {
        fputs(sample_text,f);
        fclose(f);
      }
    }
    if((f=fopen(path,"r"))==NULL)
      return;
  }

  while(fgets(line,sizeof(line),f))
  {
    for(v=line;isspace((unsigned char)*v);v++);
    if(*v=='#' || !(eq=strchr(v,'=')))
      continue;
    *eq=0;
    for(e=eq-1;e>=v && isspace((unsigned char)*e);e--)
      *e=0;
    for(eq++;isspace((unsigned char)*eq);eq++);
    for(e=eq+strlen(eq)-1;e>=eq && isspace((unsigned char)*e);e--)
      *e=0;

    if(!strcmp(v,"wpm")) wpm=atof(eq);
    else if(!strcmp(v,"effective_wpm")) eff_wpm=atof(eq);
    else if(!strcmp(v,"mode")) snprintf(mode,sizeof(mode),"%s",eq);
    else if(!strcmp(v,"file")) expand_home(textpath,eq,sizeof(textpath));
    else if(!strcmp(v,"block_words")) block_words=atoi(eq);
    else if(!strcmp(v,"groups")) nb_groups=atoi(eq);
    else if(!strcmp(v,"group_length")) group_len=atoi(eq);
    else if(!strcmp(v,"koch")) koch=atoi(eq);
    else if(!strcmp(v,"charset")) snprintf(charset,sizeof(charset),"%s",eq);
    else if(!strcmp(v,"preamble")) snprintf(preamble,sizeof(preamble),"%s",eq);
    else if(!strcmp(v,"postamble"))
      snprintf(postamble,sizeof(postamble),"%s",eq);
    else if(!strcmp(v,"start_delay")) start_delay=atof(eq);
    else fprintf(log,"cw_practice : unknown setting \"%s\"\n",v);
  }
  fclose(f);

  if(wpm<3) wpm=3;
  if(wpm>80) wpm=80;
}

/* Save what was sent so you can check your copy */
static void save_answer(const char *text)
{
  char dir[1024],path[1100];
  FILE *f;

  if(cwirc_user_dir(dir,sizeof(dir)))
    return;
  snprintf(path,sizeof(path),"%s%cpractice-last.txt",dir,CWIRC_PATH_SEP);
  if((f=fopen(path,"w"))!=NULL)
  {
    fprintf(f,"%s\n",text);
    fclose(f);
  }
}



static void stop_hdlr(int sig)
{
  (void)sig;
  if(api)
    api->in_key=0;	/* Never leave the key down */
  _exit(0);
}

int main(int argc,char *argv[])
{
  int print_only=0,shmid=-1;
  char *end;
  char *body=NULL;
  FILE *log=stderr;

  if(argc==3 && !strcmp(argv[1],"--cwirc"))
  {
    /* The shared memory id (0 is valid with System V IPC) */
    shmid=strtol(argv[2],&end,0);
    if(end==argv[2] || *end)
      shmid=-1;
  }
  else if(argc==2 && !strcmp(argv[1],"--print"))
    print_only=1;
  else
  {
    fprintf(stderr,"Usage: %s --print\n"
	"(CWirc runs it as \"%s --cwirc <shmid>\")\n",argv[0],argv[0]);
    return(1);
  }

  srand(time(NULL)^cwirc_getpid());
  load_config(log);
  compute_timing();

  if(!strcmp(mode,"text"))
    body=make_text_block();
  else if(!strcmp(mode,"words"))
    body=make_random_words();
  else
    body=make_groups();
  if(!body || !body[0])
  {
    fprintf(log,"cw_practice : nothing to send (check practice.conf).\n");
    return(1);
  }
  save_answer(body);

  if(print_only)
  {
    printf("wpm %.0f, effective %.0f : dit %.1fms, char gap %.1fms, "
	"word gap %.1fms\n\n%s %s %s\n\n",wpm,eff_wpm>0?eff_wpm:wpm,dit_ms,
	char_gap_ms,word_gap_ms,preamble,body,postamble);
    send_text(preamble,stdout);
    send_text(body,stdout);
    send_text(postamble,stdout);
    printf("\nduration : %.1f s\n",(double)clock_samples/SAMPLE_RATE);
    return(0);
  }

  if(shmid==-1 ||
	(api=(struct cwirc_extension_api *)cwirc_shm_attach(shmid))==
	(struct cwirc_extension_api *)-1)
  {
    api=NULL;
    fprintf(log,"cw_practice : cannot attach to CWirc's shared memory.\n");
    return(1);
  }
#ifdef SIGHUP
  signal(SIGHUP,stop_hdlr);
#endif
  signal(SIGTERM,stop_hdlr);
  signal(SIGINT,stop_hdlr);

  api->in_key=0;
  wait_until(ms_to_samples(start_delay*1000));
  if(preamble[0])
  {
    send_text(preamble,NULL);
    key(0,word_gap_ms);
  }
  send_text(body,NULL);
  if(postamble[0])
  {
    key(0,word_gap_ms);
    send_text(postamble,NULL);
  }
  api->in_key=0;

  cwirc_shm_detach(api);
  return(0);
}
