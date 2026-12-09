/* Typed mode/parameter, alias, tile-boundary and allocation contracts for #342.
 * Raw named dumps permit exact comparisons against pinned portable sources. */
#include <frei0r.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef KEYING_ALLOCATIONS
extern int keying_measure;
extern size_t keying_calls,keying_bytes,keying_live,keying_peak;
#else
static int keying_measure;
static size_t keying_calls,keying_bytes,keying_live,keying_peak;
#endif
static unsigned int checks,failures,legacy_alias_cases;
static FILE *allocation_log;

static void number(f0r_instance_t instance,int index,double value)
{ f0r_set_param_value(instance,&value,index); }
static void color(f0r_instance_t instance,int index,float r,float g,float b)
{ f0r_param_color_t c={r,g,b}; f0r_set_param_value(instance,&c,index); }
static void list(f0r_instance_t instance,int index,unsigned int value)
{ char text[16],*p=text; snprintf(text,sizeof(text),"%u",value); f0r_set_param_value(instance,&p,index); }

static unsigned int case_count(void)
{
  if (!strcmp(KEYING_PLUGIN,"select0r")) return 451;
  if (!strcmp(KEYING_PLUGIN,"keyspillm0pup")) return 401;
  if (!strcmp(KEYING_PLUGIN,"alpha0ps_alpha0ps")) return 225;
  if (!strcmp(KEYING_PLUGIN,"alpha0ps_alphaspot")) return 61;
  return 16;
}
static void configure(f0r_instance_t instance,unsigned int test)
{
  unsigned int n=test ? test-1 : 0;
  if (!test) return;
  if (!strcmp(KEYING_PLUGIN,"select0r")) {
    unsigned int inv=n%2,op=(n/2)%5,edge=(n/10)%5,shape=(n/50)%3,space=(n/150)%3;
    color(instance,0,0.125f,0.75f,0.375f);
    number(instance,1,inv);
    number(instance,2,0.2); number(instance,3,0.35); number(instance,4,0.15);
    number(instance,5,test%3 ? 0.3 : 0);
    number(instance,6,(space+0.25)/3); number(instance,7,(shape+0.25)/3);
    number(instance,8,(edge+0.25)/5); number(instance,9,(op+0.25)/5);
  } else if (!strcmp(KEYING_PLUGIN,"keyspillm0pup")) {
    unsigned int flags=n%4,op2=(n/4)%5,op1=(n/20)%5,mask=(n/100)%4;
    color(instance,0,0.125f,0.75f,0.25f); color(instance,1,0.8f,0.4f,0.25f);
    list(instance,2,mask); number(instance,3,test%3 ? 0.24 : 0);
    number(instance,4,test%7 ? 0.4 : 0); number(instance,5,test%5 ? 0.25 : 0.8);
    number(instance,6,test%11 ? 0.15 : 0);
    list(instance,7,op1); number(instance,8,0.55); list(instance,9,op2); number(instance,10,0.35);
    number(instance,11,flags&1); number(instance,12,flags>>1);
  } else if (!strcmp(KEYING_PLUGIN,"alpha0ps_alpha0ps")) {
    unsigned int inv=n%2,din=(n/2)%2,display=(n/4)%7,op=(n/28)%8;
    number(instance,0,(display+0.25)/7); number(instance,1,din);
    number(instance,2,(op+0.25)/8); number(instance,3,test%3/2.0);
    number(instance,4,test%3 ? 0.65 : 0); number(instance,5,inv);
  } else if (!strcmp(KEYING_PLUGIN,"alpha0ps_alphaspot")) {
    unsigned int preset=n%3,op=(n/3)%5,shape=(n/15)%4;
    number(instance,0,(shape+0.25)/4); number(instance,1,preset==1 ? 0.05 : 0.55);
    number(instance,2,preset==2 ? 0.95 : 0.4);
    number(instance,3,preset==0 ? 0.1 : 0.65); number(instance,4,preset==0 ? 0.2 : 0.45);
    number(instance,5,preset==0 ? 0.5 : preset==1 ? 0.63 : 0.25);
    number(instance,6,preset==0 ? 0 : 0.2); number(instance,7,preset==2 ? 0.7 : 0);
    number(instance,8,preset==2 ? 0.2 : 1); number(instance,9,(op+0.25)/5);
  } else {
    unsigned int preset=n%3,op=(n/3)%5;
    number(instance,0,preset==0 ? 0.5 : preset==1 ? 0.1 : 0.9);
    number(instance,1,preset==0 ? 0 : 0.65); number(instance,2,preset==0 ? 0.5 : preset==1 ? 0.63 : 0.25);
    number(instance,3,preset==2 ? 0.7 : 0); number(instance,4,preset==2 ? 0.2 : 1);
    number(instance,5,(op+0.25)/5);
  }
}
static int compare(const char *mode,unsigned int w,unsigned int h,unsigned int test,const void *a,const void *b,size_t bytes)
{
  const unsigned char *x=a,*y=b; size_t i;
  ++checks;
  for(i=0;i<bytes;++i) if(x[i]!=y[i]) {
    ++failures;fprintf(stderr,"%s %ux%u case=%u mode=%s pixel=%zu channel=%c expected=%u actual=%u\n",
      KEYING_PLUGIN,w,h,test,mode,i/4,"RGBA"[i%4],x[i],y[i]);return 1;
  }
  return 0;
}
static void fill(unsigned char *p,unsigned int w,unsigned int h,unsigned int test)
{
  static const unsigned char alpha[]={0,1,63,127,128,254,255};
  unsigned int i;
  for(i=0;i<w*h;++i,p+=4) {
    unsigned int x=i%w,y=i/w;
    p[0]=(unsigned char)(13+19*x+3*y+11*(test%3));
    p[1]=(unsigned char)(73+7*x+17*y+23*(test%3));
    p[2]=(unsigned char)(199+11*x+5*y+31*(test%3));
    p[3]=alpha[(x+3*y+test%3)%7];
    if(test%3==1 && (x==0 || y==0 || x+1==w || y+1==h || i%1024<3 || i%1024>1020)) p[3]=255;
    if(test%3==2 && (x%13==0 || y%11==0)) p[3]=0;
  }
}
static void measured_update(f0r_instance_t instance,unsigned int w,unsigned int h,unsigned int test,
                            const char *phase,const uint32_t *input,uint32_t *out)
{
  size_t before=keying_live;
  keying_calls=keying_bytes=0; keying_peak=keying_live; keying_measure=1;
  f0r_update(instance,test/25.0,input,out);
  keying_measure=0;
  if(allocation_log) fprintf(allocation_log,"%u %u %u %s %zu %zu %zu %zu %zu\n",w,h,test,phase,
    keying_calls,keying_bytes,before,keying_live,keying_peak);
}
static int exercise(unsigned int w,unsigned int h,FILE *dump)
{
  const size_t bytes=(size_t)w*h*4;
  void *raw[5];uint32_t *data[5];unsigned int i,test;
  f0r_instance_t reused=NULL,alias_instance=NULL;
  int status=0;
  for(i=0;i<5;++i) {
    raw[i]=malloc(bytes+47);data[i]=raw[i] ? (uint32_t *)(((uintptr_t)raw[i]+31)&~(uintptr_t)15) : NULL;
    if(!data[i]) status=2;else memset((unsigned char *)data[i]-16,0xa5,bytes+32);
  }
  keying_measure=1; reused=f0r_construct(w,h);alias_instance=f0r_construct(w,h);keying_measure=0;
  if(!reused || !alias_instance) status=2;
  if(status) goto cleanup;
  for(test=0;test<case_count();++test) {
    f0r_instance_t fresh;
    unsigned char *input=(unsigned char *)data[0],*out=(unsigned char *)data[1];
    int legacy_alias=0;
    fill(input,w,h,test);memcpy(data[2],input,bytes);memcpy(data[4],input,bytes);
    keying_measure=1;configure(reused,test);configure(alias_instance,test);fresh=f0r_construct(w,h);configure(fresh,test);keying_measure=0;
    if(!fresh) {status=2;break;}
    measured_update(reused,w,h,test,"first",data[0],data[1]);
    f0r_update(fresh,test/25.0,data[0],data[3]);f0r_destruct(fresh);
    compare("parameter-refresh",w,h,test,data[3],data[1],bytes);
    /* Original gradient coordinate rounding at position=.1, width=.65,
     * tilt=.63, min=0, max=1. Rounding a row base first changes 92 to 91. */
    if(!strcmp(KEYING_PLUGIN,"alpha0ps_alphagrad") && w==1280 && h==720 && test==2) {
      ++checks;
      if(out[((size_t)19*w+66)*4+3]!=92) {
        ++failures;fprintf(stderr,"alphagrad 1280x720 case=2 gradient-rounding-boundary pixel=66,19 channel=A expected=92 actual=%u\n",
          out[((size_t)19*w+66)*4+3]);
      }
    }
    compare("input-unchanged",w,h,test,data[4],data[0],bytes);
    if(strcmp(KEYING_PLUGIN,"keyspillm0pup") && (strcmp(KEYING_PLUGIN,"alpha0ps_alpha0ps") || !test || ((test-1)/4)%7==0)) {
      for(i=0;i<bytes;++i) if(i%4!=3 && input[i]!=out[i]) {++failures;fprintf(stderr,"%s %ux%u case=%u RGB-preserved offset=%u\n",KEYING_PLUGIN,w,h,test,i);break;}
      ++checks;
    }
    measured_update(reused,w,h,test,"warm",data[0],data[3]);
    compare("repeated-frame",w,h,test,data[1],data[3],bytes);
    f0r_update(alias_instance,test/25.0,data[2],data[2]);
    if(!strcmp(KEYING_PLUGIN,"alpha0ps_alpha0ps") && test && ((test-1)/2)%2 && ((test-1)/4)%7) legacy_alias=1;
    if(legacy_alias) ++legacy_alias_cases;else compare("in-place",w,h,test,data[1],data[2],bytes);
    for(i=0;i<5;++i) {
      unsigned char guard[16];memset(guard,0xa5,sizeof(guard));
      compare("leading-guard",w,h,test,guard,(unsigned char *)data[i]-16,16);
      compare("trailing-guard",w,h,test,guard,(unsigned char *)data[i]+bytes,16);
    }
    if(dump) for(i=1;i<=2;++i) {
      if(fprintf(dump,"%u %u %u %s\n",w,h,test,i==1 ? "separate" : "in-place")<0 || fwrite(data[i],1,bytes,dump)!=bytes) {status=2;break;}
    }
    if(status) break;
  }
cleanup:
  if(reused) f0r_destruct(reused);if(alias_instance) f0r_destruct(alias_instance);
  for(i=0;i<5;++i) free(raw[i]);
  return status;
}
int main(int argc,char **argv)
{
  const unsigned int sizes[][2]={{32,24},{72,40},{136,72}};
  FILE *dump=NULL;unsigned int i;int status=0;
  for(i=1;i<(unsigned int)argc;++i) {
    if(!strcmp(argv[i],"--dump") && i+1<(unsigned int)argc) {dump=fopen(argv[++i],"wb");if(!dump)return 2;}
    else if(!strcmp(argv[i],"--allocations") && i+1<(unsigned int)argc) {allocation_log=fopen(argv[++i],"w");if(!allocation_log)return 2;}
    else return 2;
  }
  if(!f0r_init()) return 2;
  for(i=0;i<sizeof(sizes)/sizeof(sizes[0]);++i) if(exercise(sizes[i][0],sizes[i][1],dump)) status=2;
  if(!strcmp(KEYING_PLUGIN,"alpha0ps_alphagrad") && exercise(1280,720,dump)) status=2;
  f0r_deinit();if(dump && fclose(dump))status=2;if(allocation_log && fclose(allocation_log))status=2;
  printf("plugin=%s cases=%u sizes=%u checks=%u failed=%u historical-alias-cases=%u\n",KEYING_PLUGIN,case_count(),
    !strcmp(KEYING_PLUGIN,"alpha0ps_alphagrad") ? 4u : 3u,checks,failures,legacy_alias_cases);
  return status ? status : failures ? 1 : 0;
}
