/* Stored-byte frame references, seeded replay, offsets and parameter changes.
 * Link directly to one ordinary plugin so the same fixture runs on MSVC. */
#include <frei0r.h>
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned int checks, failures, rng_checksum;
static int is(const char *id) { return !strcmp(FRAME_PLUGIN,id); }
static void compare(const char *mode,unsigned int w,unsigned int h,unsigned int phase,
                    const void *expected,const void *actual)
{
  const unsigned char *a=expected,*b=actual;
  size_t i;
  ++checks;
  for(i=0;i<(size_t)w*h*4;++i)if(a[i]!=b[i]) {
    if(failures++<10)fprintf(stderr,"%s %ux%u phase=%u %s pixel=%zu,%zu byte=%zu expected=%u actual=%u\n",
      FRAME_PLUGIN,w,h,phase,mode,(i/4)%w,(i/4)/w,i%4,a[i],b[i]);
    return;
  }
}
static void parameters(f0r_instance_t p,unsigned int phase)
{
  f0r_plugin_info_t info;int i;
  static const double values[]={0,0.5,1,0.25,0.75,0.125};
  if(!phase)return;
  f0r_get_plugin_info(&info);
  for(i=0;i<info.num_params;++i) {
    double v=values[(phase+i)%6];
    if(is("cartoon"))v=i?(phase==23?1:(phase%4)/256.0):values[phase%6];
    if(is("dither"))v=i?((phase-1)%10)/9.0:((phase-1)%49)/48.0;
    if(is("filmgrain")) {
      static const double presets[][7]={{0,0,0,0,0,0,0},{0.5,0.75,1,0.5,0,0.2,0.5},
        {0.5,0.75,1,0.5,0.5,0.2,0.5},{1,1,0.5,0.25,1,1,1},{0,1,1,1,0.25,0,0}};
      v=presets[(phase-1)%5][i];
    }
    if(is("distort0r")) {
      static const double presets[][4]={{0,0,0,0},{0.5,0.2,0,0.3},{1,0.7,1,0.5},{0.125,1,1,1}};
      v=presets[(phase-1)%4][i];
    }
    f0r_set_param_value(p,&v,i);
  }
}

static int contrast(const unsigned char *a,const unsigned char *b)
{
  int c,sum=0;
  for(c=0;c<3;++c){int d=a[c]-b[c];sum+=d*d;}
  return sum;
}
static int reference(f0r_instance_t p,const unsigned char *src,unsigned char *dst,
                     unsigned int w,unsigned int h)
{
  unsigned int x,y,c;
  if(is("scanline0r")) {
    for(y=0;y<h;++y)for(x=0;x<w*4;++x)dst[(size_t)y*w*4+x]=src[(size_t)y*w*4+x]>>(y%2);
    return 1;
  }
  if(is("dither")) {
    double amount,matrix;int levels;
    static const unsigned int threshold[4]={0,2,3,1};
    f0r_get_param_value(p,&amount,0);f0r_get_param_value(p,&matrix,1);
    if((int)(matrix*9)!=0)return 0;
    levels=(int)(amount*48+2);memcpy(dst,src,(size_t)w*h*4);
    for(y=0;y<h;++y)for(x=0;x<w;++x)for(c=0;c<3;++c) {
      size_t i=((size_t)y*w+x)*4+c;int v=src[i];
      int rank=(levels-1)*v/256+(v*5/256>(int)threshold[(y%2)*2+x%2]);
      dst[i]=(unsigned char)(255*rank/(levels-1));
    }
    return 1;
  }
  if(is("rgbsplit0r")) {
    double a,b;int sx,sy;
    f0r_get_param_value(p,&a,0);f0r_get_param_value(p,&b,1);
    sy=(int)lround((a-0.5)*h/8.0);sx=(int)lround((b-0.5)*w/8.0);
    for(y=0;y<h;++y)for(x=0;x<w;++x) {
      size_t i=((size_t)y*w+x)*4;
      int rx=(int)x+sx,ry=(int)y+sy,bx=(int)x-sx,by=(int)y-sy;
      int red=rx>=0&&rx<(int)w&&ry>=0&&ry<(int)h;
      int blue=bx>=0&&bx<(int)w&&by>=0&&by<(int)h;
      dst[i]=red?src[((size_t)ry*w+rx)*4]:0;
      dst[i+1]=src[i+1];dst[i+2]=blue?src[((size_t)by*w+bx)*4+2]:0;
      dst[i+3]=src[i+3]|(red?src[((size_t)ry*w+rx)*4+3]:0)|(blue?src[((size_t)by*w+bx)*4+3]:0);
    }
    return 1;
  }
  if(is("pixeliz0r")) {
    double a,b,pass;unsigned int bw,bh;
    f0r_get_param_value(p,&a,0);f0r_get_param_value(p,&b,1);f0r_get_param_value(p,&pass,2);
    bw=1+(unsigned int)lround(a*(w/2));bh=1+(unsigned int)lround(b*(h/2));
    for(y=0;y<h;y+=bh)for(x=0;x<w;x+=bw) {
      unsigned int xx,yy,nx=bw<w-x?bw:w-x,ny=bh<h-y?bh:h-y;
      for(c=0;c<4;++c) {
        unsigned int sum=0;
        for(yy=0;yy<ny;++yy)for(xx=0;xx<nx;++xx)sum+=src[((size_t)(y+yy)*w+x+xx)*4+c];
        for(yy=0;yy<ny;++yy)for(xx=0;xx<nx;++xx) {
          size_t i=((size_t)(y+yy)*w+x+xx)*4+c;
          dst[i]=c==3&&pass>=0.5?src[i]:(unsigned char)(sum/(nx*ny));
        }
      }
    }
    return 1;
  }
  if(is("cartoon")) {
    double trip,diff,threshold;int d;
    f0r_get_param_value(p,&trip,0);f0r_get_param_value(p,&diff,1);
    d=(int)(diff*256);threshold=1.0/(1.0-trip)-1.0;
    for(y=0;y<h;++y)for(x=0;x<w;++x) {
      /* Neighbours outside of the frame use the nearest pixel inside it. */
      size_t l=x<(unsigned int)d?0:x-d,r=x+d<w?x+d:w-1,i=((size_t)y*w+x)*4;
      const unsigned char *up=src+(size_t)(y<(unsigned int)d?0:y-d)*w*4,*row=src+(size_t)y*w*4,
        *down=src+(size_t)(y+d<h?y+d:h-1)*w*4;
      int edge=contrast(row+4*l,row+4*r)>threshold||contrast(up+4*x,down+4*x)>threshold||
        contrast(up+4*l,down+4*r)>threshold||contrast(up+4*r,down+4*l)>threshold;
      for(c=0;c<3;++c)dst[i+c]=edge?0:src[i+c]&0xe0;
      dst[i+3]=edge?255:src[i+3];
    }
    return 1;
  }
  return 0;
}

static int exercise(unsigned int w,unsigned int h,FILE *dump)
{
  size_t bytes=(size_t)w*h*4,i;
  uint32_t *input=malloc(bytes),*out=malloc(bytes),*alias=malloc(bytes),*saved=malloc(bytes),*expected=malloc(bytes),*replay=malloc(bytes);
  f0r_instance_t a=f0r_construct(w,h),b=f0r_construct(w,h),r=f0r_construct(w,h);
  unsigned int phase,phases=is("dither")?51:24;int status=0;
  if(!input||!out||!alias||!saved||!expected||!replay||!a||!b||!r)return 2;
  for(phase=0;phase<phases;++phase) {
    unsigned char *s=(unsigned char *)input;unsigned int seed=0x2345+phase*97+w*5+h;
    int next,next_replay;double time;
    static const double times[]={0,0.04,0.125,1.25,0.12,2.4};
    time=times[phase%6];parameters(a,phase);parameters(b,phase);parameters(r,phase);
    for(i=0;i<bytes/4;++i) {
      unsigned int x=(unsigned int)(i%w),y=(unsigned int)(i/w);
      s[4*i]=(unsigned char)(13+19*x+3*y+11*phase);s[4*i+1]=(unsigned char)(73+7*x+17*y+23*phase);
      s[4*i+2]=(unsigned char)(199+11*x+5*y+31*phase);s[4*i+3]=phase%3==0?255:phase%3==1?0:(unsigned char)(i*127+phase);
    }
    memcpy(saved,input,bytes);memcpy(alias,input,bytes);memset(out,0xa5,bytes);memset(replay,0xa5,bytes);
    srand(seed);f0r_update(a,time,input,out);next=rand();
    srand(seed);f0r_update(r,time,input,replay);next_replay=rand();
    ++checks;if(next!=next_replay)++failures;
    rng_checksum=rng_checksum*16777619u+(unsigned int)next;
    compare("input-unchanged",w,h,phase,saved,input);compare("seeded-replay",w,h,phase,out,replay);
    if(is("filmgrain")||is("dither")) {
      memcpy(expected,out,bytes);
      for(i=3;i<bytes;i+=4)((unsigned char*)expected)[i]=s[i];
      compare("preserve-alpha",w,h,phase,expected,out);
    }
    if(reference(a,(unsigned char*)input,(unsigned char*)expected,w,h))compare("byte-reference",w,h,phase,expected,out);
    srand(seed);f0r_update(b,time,alias,alias);next_replay=rand();
    ++checks;if(next!=next_replay)++failures;
    if(reference(a,(unsigned char*)input,(unsigned char*)expected,w,h))compare("alias-reference",w,h,phase,expected,alias);
    else if(!is("distort0r"))compare("in-place",w,h,phase,out,alias);
    if(dump) {
      fprintf(dump,"%u %u %u separate\n",w,h,phase);if(fwrite(out,1,bytes,dump)!=bytes)status=2;
      fprintf(dump,"%u %u %u alias\n",w,h,phase);if(fwrite(alias,1,bytes,dump)!=bytes)status=2;
    }
  }
  f0r_destruct(a);f0r_destruct(b);f0r_destruct(r);
  free(input);free(out);free(alias);free(saved);free(expected);free(replay);return status;
}
int main(int argc,char **argv)
{
  static const unsigned int sizes[][2]={{8,8},{16,16},{32,24},{320,240}};
  FILE *dump=NULL;unsigned int i;int status=0;
  if(argc!=1&&(argc!=3||strcmp(argv[1],"--dump")))return 2;
  if(argc==3&&!(dump=fopen(argv[2],"wb")))return 2;
  if(!f0r_init())return 2;
  for(i=0;i<sizeof(sizes)/sizeof(sizes[0]);++i)if(exercise(sizes[i][0],sizes[i][1],dump))status=2;
#ifndef FRAME_BASELINE
  if(is("scanline0r")&&exercise(13,11,dump))status=2;
#endif
  f0r_deinit();if(dump&&fclose(dump))status=2;
  printf("plugin=%s checks=%u failed=%u rng32=%u\n",FRAME_PLUGIN,checks,failures,rng_checksum);
  return status?status:failures?1:0;
}
