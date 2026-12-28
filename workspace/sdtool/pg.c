/* pg: touches every page of a file through a map, as a starting program does, and counts the pages that could not be brought in. PGFILE; PGDROP=1 throws the pages out first. */
typedef unsigned int u32; typedef unsigned long size_t;
extern int printf(const char*,...),open(const char*,int,...),close(int),fflush(void*),msync(void*,size_t,int),mincore(const void*,size_t,char*),munmap(void*,size_t); extern int*__error(void); extern void _exit(int); extern char*getenv(const char*);
extern long write(int,const void*,size_t); extern int lseek(int,u32,u32,int); extern void*mmap(void*,size_t,int,int,int,u32,u32),*malloc(size_t);
__attribute__((constructor)) static void go(void){const char*n=getenv("PGFILE");int f,o,r,round;u32 i,size,pages,bad,in;char*p,*v;if(!n)return;
 f=open(n,0);size=lseek(f,0,0,2);pages=(size+4095)/4096;o=open("/private/var/tmp/pg.out",0x601,0600);v=malloc(pages);
 for(round=0;round<4;round++){p=mmap(0,size,round&1?1:5,2,f,0,0);if((long)p==-1){printf("map errno %d\n",*__error());break;}
  if(getenv("PGDROP")){r=msync(p,size,2);if(r)printf("drop errno %d\n",*__error());}
  mincore(p,size,v);for(i=in=0;i<pages;i++)in+=v[i]&1;
  for(i=bad=0;i<pages;i++){u32 k=(i*769)%pages;long w;if(pages%769==0)k=i;lseek(o,0,0,0);w=write(o,p+k*4096,4);if(w!=4){if(bad++<12)printf(" page %x errno %d again %ld\n",k,*__error(),write(o,p+k*4096,4));}}
  printf("round %d %s: %u pages, %u were there, %u bad\n",round,round&1?"read":"exec",pages,in,bad);munmap(p,size);}
 fflush(0);_exit(0);}
__attribute__((visibility("default"),used,retain)) int pg_name(void){return 1;}
