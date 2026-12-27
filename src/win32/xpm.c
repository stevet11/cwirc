/* CWirc - minimal XPM decoder, so the Windows GUI can use the same images
   as the GTK one.
   (c) Steve Thielemann KX4XD - 2026

   Handles what CWirc's images use : 1 or 2 characters per
   pixel, "c #RRGGBB" (or #RRRRGGGGBBBB) and "c None" colors.

   This program is distributed under the terms of the GNU General Public License
   See the COPYING file for details
*/
#include <windows.h>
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



HBITMAP cwirc_xpm_to_bitmap(char **xpm,COLORREF transparent,int *width,
	int *height)
{
  int w,h,nc,cpp,i,x,y,key;
  long *table;
  long rgb,bg;
  const char *line,*p;
  BITMAPINFO bi;
  DWORD *bits;
  HBITMAP bmp;

  if(sscanf(xpm[0],"%d %d %d %d",&w,&h,&nc,&cpp)!=4 || cpp<1 || cpp>2 ||
	w<=0 || h<=0)
    return(NULL);

  bg=((long)GetRValue(transparent)<<16)|(GetGValue(transparent)<<8)|
	GetBValue(transparent);

  if((table=malloc(sizeof(long)*(cpp==1?256:65536)))==NULL)
    return(NULL);
  for(i=0;i<(cpp==1?256:65536);i++)
    table[i]=bg;

  /* Color table */
  for(i=0;i<nc;i++)
  {
    line=xpm[1+i];
    key=cpp==1?(unsigned char)line[0]:
	((unsigned char)line[0]<<8)|(unsigned char)line[1];

    /* Find the "c" visual and its value */
    rgb=bg;
    for(p=line+cpp;*p;p++)
      if((p[0]=='c') && (p[-1]==' ' || p[-1]=='\t') &&
	(p[1]==' ' || p[1]=='\t'))
      {
        for(p++;*p==' ' || *p=='\t';p++);
        if((rgb=parse_color(p))==-1)
          rgb=bg;
        break;
      }
    table[key]=rgb;
  }

  /* Top-down 32-bit DIB */
  memset(&bi,0,sizeof(bi));
  bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
  bi.bmiHeader.biWidth=w;
  bi.bmiHeader.biHeight=-h;
  bi.bmiHeader.biPlanes=1;
  bi.bmiHeader.biBitCount=32;
  bi.bmiHeader.biCompression=BI_RGB;
  if((bmp=CreateDIBSection(NULL,&bi,DIB_RGB_COLORS,(void **)&bits,NULL,0))
	==NULL)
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
      bits[y*w+x]=(DWORD)table[key];
    }
  }

  free(table);
  *width=w;
  *height=h;
  return(bmp);
}
