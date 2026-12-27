/* CWirc - minimal XPM decoder, shared by the GTK and Windows GUIs, so they
   don't depend on an XPM loader (newer gdk-pixbuf versions drop theirs).
   (c) Steve Thielemann KX4XD - 2026

   Handles what CWirc's images use : 1 or 2 characters per
   pixel, "c #RRGGBB" (or #RRRRGGGGBBBB) and "c None" colors.

   This program is distributed under the terms of the GNU General Public License
   See the COPYING file for details
*/
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#include "xpm.h"



static int hexval(char c)
{
  if(c>='0' && c<='9') return(c-'0');
  if(c>='a' && c<='f') return(c-'a'+10);
  if(c>='A' && c<='F') return(c-'A'+10);
  return(0);
}



/* Parse "#RRGGBB" or "#RRRRGGGGBBBB" into 0x00RRGGBB. Return -1 for "None"
   or anything we don't understand */
static long parse_color(const char *s)
{
  size_t n;
  int r,g,b,d;

  if(s[0]!='#')
    return(-1);
  s++;
  for(n=0;s[n] && !strchr(" \t\"",s[n]);n++);
  if(n%3 || !n)
    return(-1);
  d=(int)(n/3);
  r=hexval(s[0])*16+(d>1?hexval(s[1]):hexval(s[0]));
  g=hexval(s[d])*16+(d>1?hexval(s[d+1]):hexval(s[d]));
  b=hexval(s[2*d])*16+(d>1?hexval(s[2*d+1]):hexval(s[2*d]));
  return(((long)r<<16)|(g<<8)|b);
}



uint32_t *cwirc_xpm_decode(char **xpm,int *width,int *height)
{
  int w,h,nc,cpp,i,x,y,key;
  uint32_t *table,*pixels;
  long rgb;
  const char *line,*p;

  if(sscanf(xpm[0],"%d %d %d %d",&w,&h,&nc,&cpp)!=4 || cpp<1 || cpp>2 ||
	w<=0 || h<=0 || nc<=0)
    return(NULL);

  /* Undefined colors are transparent */
  if((table=calloc(cpp==1?256:65536,sizeof(uint32_t)))==NULL)
    return(NULL);

  /* Color table */
  for(i=0;i<nc;i++)
  {
    line=xpm[1+i];
    key=cpp==1?(unsigned char)line[0]:
	((unsigned char)line[0]<<8)|(unsigned char)line[1];

    /* Find the "c" visual and its value */
    rgb=-1;
    for(p=line+cpp;*p;p++)
      if((p[0]=='c') && (p[-1]==' ' || p[-1]=='\t') &&
	(p[1]==' ' || p[1]=='\t'))
      {
        for(p++;*p==' ' || *p=='\t';p++);
        rgb=parse_color(p);
        break;
      }
    table[key]=rgb==-1?0:0xFF000000u|(uint32_t)rgb;
  }

  if((pixels=malloc(sizeof(uint32_t)*w*h))==NULL)
  {
    free(table);
    return(NULL);
  }

  for(y=0;y<h;y++)
  {
    line=xpm[1+nc+y];
    for(x=0;x<w;x++)
    {
      key=cpp==1?(unsigned char)line[x]:
	((unsigned char)line[x*2]<<8)|(unsigned char)line[x*2+1];
      pixels[y*w+x]=table[key];
    }
  }

  free(table);
  *width=w;
  *height=h;
  return(pixels);
}
