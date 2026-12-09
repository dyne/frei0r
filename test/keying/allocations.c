/* Test-only linker wrapping measures plugin-requested allocation sizes/calls.
 * It excludes libc-internal overhead and allocator-resident pages. */
#include <stddef.h>
#include <stdlib.h>

void *__real_malloc(size_t);
void *__real_calloc(size_t,size_t);
void *__real_realloc(void *,size_t);
void __real_free(void *);

int keying_measure;
size_t keying_calls, keying_bytes, keying_live, keying_peak;
static void *pointers[128];
static size_t sizes[128];

static void remove_pointer(void *p)
{
  unsigned int i;
  if (!p) return;
  for (i=0;i<128;++i) if (pointers[i]==p) {
    keying_live-=sizes[i]; pointers[i]=NULL; sizes[i]=0; return;
  }
}
static void record(void *p,size_t bytes)
{
  unsigned int i;
  if (!keying_measure || !p) return;
  ++keying_calls; keying_bytes+=bytes; keying_live+=bytes;
  if (keying_live>keying_peak) keying_peak=keying_live;
  for (i=0;i<128;++i) if (!pointers[i]) { pointers[i]=p; sizes[i]=bytes; return; }
  abort();
}
void *__wrap_malloc(size_t bytes)
{
  void *p=__real_malloc(bytes); record(p,bytes); return p;
}
void *__wrap_calloc(size_t count,size_t size)
{
  void *p=__real_calloc(count,size); record(p,count*size); return p;
}
void *__wrap_realloc(void *old,size_t bytes)
{
  unsigned int index=128,i;
  for (i=0;i<128;++i) if (pointers[i]==old && old) { index=i; break; }
  void *p=__real_realloc(old,bytes);
  if (p || !bytes) {
    if (index<128) { keying_live-=sizes[index]; pointers[index]=NULL; sizes[index]=0; }
    record(p,bytes);
  }
  return p;
}
void __wrap_free(void *p) { remove_pointer(p); __real_free(p); }
