/* Stored-byte oracles and deterministic history/parameter captures. This
 * fixture links one ordinary plugin directly, including on MSVC. */
#include <frei0r.h>
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned int checks, failures;
static int is(const char *name) { return !strcmp(NEIGHBORHOOD_PLUGIN, name); }
static const char *types[] = {"Cross5", "Square3x3", "Bilevel", "Diamond3x3",
  "Square5x5", "Temp3", "Temp5", "ArceBI", "ML3D", "ML3dEX", "VarSize"};

static void compare(const char *mode, unsigned int w, unsigned int h,
                    unsigned int phase, const void *expected, const void *actual,
                    int alpha)
{
  const unsigned char *a = expected, *b = actual;
  size_t i;
  ++checks;
  for (i = alpha ? 3 : 0; i < (size_t)w*h*4; i += alpha ? 4 : 1)
    if (a[i] != b[i]) {
      if (failures++ < 10)
        fprintf(stderr, "%s %ux%u phase=%u %s pixel=%zu,%zu channel=%c expected=%u actual=%u\n",
          NEIGHBORHOOD_PLUGIN,w,h,phase,mode,(i/4)%w,(i/4)/w,"RGBA"[i%4],a[i],b[i]);
      return;
    }
}

static void parameters(f0r_instance_t p, unsigned int phase)
{
  static const double values[] = {0, 0.125, 0.5, 1, 0.25, 0.75};
  f0r_plugin_info_t info;
  int i;
  if (!phase) return;
  f0r_get_plugin_info(&info);
  for (i=0;i<info.num_params;++i) {
    double v = values[(phase+i)%6];
    if(is("posterize")) v=((phase-1)%49)/48.0;
    if(is("threshold0r")) v=((phase-1)%256)/255.0;
    if (is("medians") && i == 0) {
      const char *type = types[(phase-1)%11];
      f0r_set_param_value(p, &type, i);
      continue;
    }
    if (is("medians")) v = phase%2 ? 0.02 : 0.04; /* radius 1 or 2 */
    if (is("denoise_hqdn3d")) {
      static const double presets[][2] = {{0,0},{0.04,0},{0,0.06},{0.1,0.2},{0.04,0.06}};
      v = presets[(phase-1)%5][i];
    }
    f0r_set_param_value(p, &v, i);
  }
}

static unsigned char brightness(const unsigned char *p)
{ return (p[0]+p[1]+p[2])/3; }

static unsigned char median(unsigned char *values, unsigned int n)
{
  unsigned int i,j;
  for(i=1;i<n;++i) {
    unsigned char v=values[i];
    for(j=i;j && values[j-1]>v;--j)values[j]=values[j-1];
    values[j]=v;
  }
  return values[n/2];
}

static int reference_median(f0r_instance_t p,const unsigned char *src,
                            unsigned char *dst,unsigned int w,unsigned int h)
{
  const char *type;
  unsigned int x,y,c,radius;
  int shape;
  f0r_get_param_value(p,&type,0);
  for(shape=0;shape<5;++shape)if(!strcmp(type,types[shape]))break;
  if(shape==5)return 0; /* The differential fixture covers temporal algorithms. */
  radius=shape>=3?2:1;
  memset(dst,0xa5,(size_t)w*h*4);
  for(y=0;y<h;++y)for(x=0;x<w;++x) {
    size_t i=((size_t)y*w+x)*4;
    dst[i+3]=src[i+3];
    if(x<radius||x+radius>=w||y<radius||y+radius>=h)continue;
    for(c=0;c<3;++c) {
      unsigned char v[25],diagonal[5],bilevel[3];
      unsigned int n=0,nd=0;
      int dx,dy;
      for(dy=-(int)radius;dy<=(int)radius;++dy)
        for(dx=-(int)radius;dx<=(int)radius;++dx) {
          unsigned char sample=src[(((ptrdiff_t)y+dy)*w+x+dx)*4+c];
          if(shape==0||shape==2) {
            if(dx==0||dy==0)v[n++]=sample;
            if(shape==2 && (dx==dy||dx==-dy))diagonal[nd++]=sample;
          } else if(shape!=3 || abs(dx)+abs(dy)<=2)v[n++]=sample;
        }
      if(shape==2) {
        bilevel[0]=median(v,n);bilevel[1]=median(diagonal,nd);bilevel[2]=src[i+c];
        dst[i+c]=median(bilevel,3);
      } else dst[i+c]=median(v,n);
    }
  }
  return 1;
}

static int reference(f0r_instance_t p, const unsigned char *src,
                     unsigned char *dst, unsigned int w, unsigned int h)
{
  unsigned int x,y,c;
  double az=0,el=0,bump=0;
  int lx=0,ly=0,lz=0,nz=0;
  if(is("medians"))return reference_median(p,src,dst,w,h);
  if (is("emboss")) {
    f0r_get_param_value(p,&az,0); f0r_get_param_value(p,&el,1); f0r_get_param_value(p,&bump,2);
    az *= 360; el *= 90; bump *= 40;
    if (az<0) az=0; if (az>360) az=360;
    if (el<0) el=0; if (el>90) el=90;
    if (bump<1) bump=1; if (bump>40) bump=40;
    az *= 3.14159/180; el *= 3.14159/180;
    lx=(int)(cos(az)*cos(el)*255.9); ly=(int)(sin(az)*cos(el)*255.9);
    lz=(int)(sin(el)*255.9); nz=(int)(6*255/bump);
  } else if (!is("sobel") && !is("posterize") && !is("threshold0r")) return 0;
  memcpy(dst,src,(size_t)w*h*4);
  for (y=0;y<h;++y) for (x=0;x<w;++x) {
    size_t i=((size_t)y*w+x)*4;
    if (is("emboss")) {
      int shade=lz;
      /* Preserve the original footprint: current row and next two rows. */
      if (x>0 && x+2<w && y>0 && y+2<h) {
        int nx=0,ny=0,k;
        const unsigned char *center=src+i;
        ptrdiff_t row=(ptrdiff_t)w*4;
        for (k=0;k<3;++k) {
          nx += brightness(center+k*row-4)-brightness(center+k*row+4);
          ny += brightness(center+2*row+4*(k-1))-brightness(center+4*(k-1));
        }
        if (nx || ny) {
          int dot=nx*lx+ny*ly+nz*lz;
          shade=dot<0 ? 0 : (int)(dot/sqrt((double)(nx*nx+ny*ny+nz*nz)));
        }
      }
      dst[i]=dst[i+1]=dst[i+2]=(unsigned char)shade;
    } else for (c=0;c<3;++c) {
      int v=src[i+c];
      if (is("sobel") && x>0 && x+1<w && y>0 && y+1<h) {
        const unsigned char *s=src+i+c;
        ptrdiff_t row=(ptrdiff_t)w*4;
        int gy=s[-row-4]+2*s[-row]+s[-row+4]-s[row-4]-2*s[row]-s[row+4];
        int gx=s[-row+4]+2*s[4]+s[row+4]-s[-row-4]-2*s[-4]-s[row-4];
        v=abs(gx)+abs(gy); if(v>255)v=255;
      } else if (is("posterize")) {
        double levels; int n;
        f0r_get_param_value(p,&levels,0); n=(int)(levels*48+2);
        if(n<2)n=2; if(n>50)n=50;
        v=255*(n*v/256)/(n-1);
      } else if (is("threshold0r")) {
        double threshold; int t;
        f0r_get_param_value(p,&threshold,0); t=(int)(threshold*255+0.000001);
        v=t==255 ? 0 : v>=t ? 255 : 0;
      }
      dst[i+c]=(unsigned char)v;
    }
  }
  return 1;
}

static int exercise(unsigned int w,unsigned int h,FILE *dump)
{
  size_t bytes=(size_t)w*h*4,i;
  uint32_t *input=malloc(bytes),*out=malloc(bytes),*alias=malloc(bytes);
  uint32_t *expected=malloc(bytes),*saved=malloc(bytes),*replay=malloc(bytes);
  f0r_instance_t a=f0r_construct(w,h),b=f0r_construct(w,h),r=f0r_construct(w,h);
  unsigned int phase;
  int status=0;
  if(!input||!out||!alias||!expected||!saved||!replay||!a||!b||!r) return 2;
  unsigned int phases=is("posterize")?51:is("threshold0r")?258:24;
  for(phase=0;phase<phases;++phase) {
    unsigned char *s=(unsigned char *)input;
    parameters(a,phase); parameters(b,phase); parameters(r,phase);
    for(i=0;i<bytes/4;++i) {
      unsigned int x=(unsigned int)(i%w),y=(unsigned int)(i/w);
      s[4*i]=(unsigned char)(13+19*x+3*y+11*phase);
      s[4*i+1]=(unsigned char)(73+7*x+17*y+23*phase);
      s[4*i+2]=(unsigned char)(199+11*x+5*y+31*phase);
      s[4*i+3]=(unsigned char)(i*127+phase);
      if(phase%6==0) s[4*i]=s[4*i+1]=s[4*i+2]=(unsigned char)(phase*7);
    }
    memcpy(saved,input,bytes); memcpy(alias,input,bytes);
    memset(out,0xa5,bytes); memset(replay,0xa5,bytes);
    f0r_update(a,phase/25.0,input,out);
    f0r_update(r,phase/25.0,input,replay);
    compare("input-unchanged",w,h,phase,saved,input,0);
    compare("history-replay",w,h,phase,out,replay,0);
    compare("alpha",w,h,phase,input,out,1);
    if(reference(a,(unsigned char*)input,(unsigned char*)expected,w,h))
      compare("byte-reference",w,h,phase,expected,out,0);
    f0r_update(b,phase/25.0,alias,alias);
    memcpy(expected,out,bytes);
    if(is("medians")) {
      const char *type; unsigned int x,y,radius=1;
      f0r_get_param_value(a,&type,0);
      if(!strcmp(type,"Diamond3x3")||!strcmp(type,"Square5x5"))radius=2;
      if(!strcmp(type,"Temp3")||!strcmp(type,"Temp5")||!strcmp(type,"VarSize"))radius=0;
      /* This plugin deliberately leaves spatial RGB borders in the caller's
       * output buffer; alias borders therefore retain the input, not 0xa5. */
      for(y=0;y<h;++y)for(x=0;x<w;++x)
        if(x<radius||x+radius>=w||y<radius||y+radius>=h)
          memcpy((unsigned char*)expected+((size_t)y*w+x)*4,s+((size_t)y*w+x)*4,3);
    }
    compare("in-place",w,h,phase,expected,alias,0);
    if(dump) {
      fprintf(dump,"%u %u %u separate\n",w,h,phase);
      if(fwrite(out,1,bytes,dump)!=bytes)status=2;
      fprintf(dump,"%u %u %u alias\n",w,h,phase);
      if(fwrite(alias,1,bytes,dump)!=bytes)status=2;
    }
  }
  f0r_destruct(a);f0r_destruct(b);f0r_destruct(r);
  free(input);free(out);free(alias);free(expected);free(saved);free(replay);
  return status;
}

int main(int argc,char **argv)
{
  static const unsigned int sizes[][2]={{8,8},{9,7},{13,11},{32,24},{320,240}};
  FILE *dump=NULL;
  unsigned int i;
  int status=0;
  if(argc!=1 && (argc!=3||strcmp(argv[1],"--dump")))return 2;
  if(argc==3 && !(dump=fopen(argv[2],"wb")))return 2;
  if(!f0r_init())return 2;
  for(i=0;i<sizeof(sizes)/sizeof(sizes[0]);++i)
    if(exercise(sizes[i][0],sizes[i][1],dump))status=2;
  f0r_deinit();if(dump&&fclose(dump))status=2;
  printf("plugin=%s checks=%u failed=%u\n",NEIGHBORHOOD_PLUGIN,checks,failures);
  return status?status:failures?1:0;
}
