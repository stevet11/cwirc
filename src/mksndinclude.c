/* CWirc - (c) Pierre-Philippe Coupard
   Changed by Steve Thielemann KX4XD - 2026 : HexChat, Windows, mIRC/AdiIRC, USB keyers
   (the changes since CWirc 2.0.0 are in the git history)
*/

/* This program takes a mono / 16 bit WAV file on its standard input (or the
   file named as second argument) and writes, on its standard output (or into
   the file named as third argument),
   a C include file containing all the samples.
   It does not do any error checking : if the format isn't exactly the one
   above, the resulting samples in the include file will be wrong. The name of
   the resulting resulting variable defined in the include file is passed as
   first argument.

   (c) Pierre-Philippe Coupard - 15/08/2003

   This program is distributed under the terms of the GNU General Public License
   See the COPYING file for details
*/
#include <stdio.h>

#include "types.h"



/* Main program */
int main(int argc,char *argv[])
{
  T_BOOL little_endian=0;
  T_U8 c1,c2;
  T_S16 sample;
  T_U8 *sptr;
  long sampleno=0;
  FILE *in=stdin;
  FILE *out=stdout;
  int i;

  sptr=(T_U8 *)&sample;

  if(argc<2)
  {
    fprintf(stderr,"Usage: %s <variable name> [file.wav [file.h]]\n",argv[0]);
    return(1);
  }

  /* Read the WAV file given as argument in binary mode (stdin is a text
     stream on Windows) */
  if(argc>2 && (in=fopen(argv[2],"rb"))==NULL)
  {
    perror(argv[2]);
    return(1);
  }
  if(argc>3 && (out=fopen(argv[3],"w"))==NULL)
  {
    perror(argv[3]);
    return(1);
  }

  /* Do the endianness test */
  i=1;
  if(((char *)&i)[0])
    little_endian=1;

  /* Read and ignore 44 bytes (the header) */
  for(i=0;i<44;i++)
    getc(in);

  fprintf(out,"static const T_S16 %s[]={\n",argv[1]);

  /* Read and convert the samples */
  while(!feof(in))
  {
    c1=getc(in);
    c2=getc(in);

    if(little_endian)
    {
      sptr[0]=c1;
      sptr[1]=c2;
    }
    else
    {
      sptr[0]=c2;
      sptr[1]=c1;
    }

    if(sampleno>0)
    {
      fprintf(out,",");
      if(sampleno%8==0)
        fprintf(out,"\n");
    }

    fprintf(out,"%d",sample);
    sampleno++;
  }
  fprintf(out,"};\n\n");

  fprintf(out,"static const long %s_nbsamples=%ld;\n",argv[1],sampleno);

  return(0);
}
