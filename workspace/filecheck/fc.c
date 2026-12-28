/* filecheck: what programs do with files, each step tried on its own. Loaded into a harmless program (DYLD_INSERT_LIBRARIES), prints and ends it. */
typedef unsigned int u32; typedef unsigned long size_t;
extern int printf(const char*,...),open(const char*,int,...),close(int),fcntl(int,int,...),unlink(const char*),fsync(int),rename(const char*,const char*),msync(void*,size_t,int),munmap(void*,size_t),setxattr(const char*,const char*,const void*,size_t,u32,int),setattrlist(const char*,void*,void*,size_t,u32),flock(int,int),exchangedata(const char*,const char*,u32),memcmp(const void*,const void*,size_t),fflush(void*);
extern int ftruncate(int,u32,u32); extern long read(int,void*,size_t),write(int,const void*,size_t),pwrite(int,const void*,size_t,u32,u32),pread(int,void*,size_t,u32,u32),getxattr(const char*,const char*,void*,size_t,u32,int);
extern void*mmap(void*,size_t,int,int,int,u32,u32),*malloc(size_t),*dlopen(const char*,int),*dlsym(void*,const char*); extern int*__error(void); extern void _exit(int); extern char*getenv(const char*);
#define E (r<0?*__error():0)
#define MB 1048576u
static char N[200],M[200]; static u32 *B;
static void put(char*o,const char*a,const char*b){while(*a)*o++=*a++;while((*o++=*b++));}
static void fill(u32 at,u32 seed){u32 i;for(i=0;i<MB/4;i++)B[i]=(at+i)*2654435761u^seed;}
static u32 bad(u32 at,u32 seed){u32 i,n=0;for(i=0;i<MB/4;i++)n+=B[i]!=((at+i)*2654435761u^seed);return n;}
static void back(const char*how,u32 mb,u32 seed){int f=open(N,0),r;u32 i,b=0,s=0;fcntl(f,48,1);for(i=0;i<mb;i++){r=read(f,B,MB);if(r!=(int)MB)s++;b+=bad(i*MB/4,seed);}close(f);printf("%-28s %u MB: %u wrong words, %u short reads\n",how,mb,b,s);}
static void base(const char*what,int flags,const char*first){
 void*h=dlopen("/usr/lib/libsqlite3.dylib",2); int(*op)(const char*,void**,int,const char*)=dlsym(h,"sqlite3_open_v2"),(*ex)(void*,const char*,void*,void*,char**)=dlsym(h,"sqlite3_exec"),(*cl)(void*)=dlsym(h,"sqlite3_close"),(*xe)(void*)=dlsym(h,"sqlite3_extended_errcode");
 void*d=0;char*m=0;int a,b=0,c=0,x=0; char t[210]; unlink(N); put(t,N,"-wal");unlink(t); put(t,N,"-shm");unlink(t);
 a=op(N,&d,6|flags,0); if(first)b=ex(d,first,0,0,&m); c=ex(d,"create table t(a,b);begin;insert into t values(1,2);insert into t select a+1,b from t;commit",0,0,&m); x=xe(d); printf("database %-19s open %d first %d fill %d (more %x) %s\n",what,a,b,c,x,m?m:""); cl(d); put(t,N,"-wal");unlink(t); put(t,N,"-shm");unlink(t); unlink(N);}
__attribute__((constructor)) static void go(void){
 const char*D=getenv("FCDIR"); int f,r,i; u32 mb=24,k; char c[8]; if(!D)return; put(N,D,"/fc.a"); put(M,D,"/fc.b"); B=malloc(MB);
 f=open(N,0x602,0644); printf("%s: file %d\n",D,f);
 for(i=1;i<=4;i++){r=fcntl(f,64,i);printf("set class %d: %d errno %d  ",i,r,E);r=fcntl(f,63);printf("get %d errno %d\n",r,E);}
 r=fcntl(f,77);printf("protection level: %d errno %d\n",r,E);
 {struct{unsigned short n,z;u32 c,v,d,l,k;}a={5,0,0x40000000,0,0,0,0};u32 v=3;r=setattrlist(N,&a,&v,4,0);printf("class by attribute: %d errno %d\n",r,E);}
 r=setxattr(N,"com.x.t","hello",5,0,0);printf("xattr: %d errno %d",r,E);r=getxattr(N,"com.x.t",c,8,0,0);printf(" read %d\n",r);
 {struct{short a,b,c,d;}q={0};struct{u32 s0,s1,l0,l1;int pid;short t,w;}l={0,0,0,0,0,3,0};(void)q;r=fcntl(f,8,&l);printf("record lock: %d errno %d",r,E);} r=flock(f,2|4);printf("  flock: %d errno %d\n",r,E);
 {struct{u32 fl;int mode;u32 o0,o1,l0,l1,a0,a1;}p={4,3,0,0,8*MB,0,0,0};r=fcntl(f,42,&p);printf("reserve room: %d errno %d got %u\n",r,E,p.a0);}
 {extern int syscall(int,...);unlink(M);r=syscall(216,M,0x602,3,0,0644);printf("open protected: %d errno %d",r,E);if(r>=0){int g=r;r=write(g,"x",1);printf(" write %d errno %d",r,E);close(g);}printf("\n");}
 r=fcntl(f,51);printf("full sync: %d errno %d\n",r,E); close(f);
 f=open(N,0x602,0644);for(k=0;k<mb;k++){fill(k*MB/4,1);r=write(f,B,MB);if(r!=(int)MB)printf("write %u: %d errno %d\n",k,r,E);}close(f);back("written in order",mb,1);
 f=open(N,0x602,0644);r=ftruncate(f,mb*MB,0);for(i=mb*16-1;i>=0;i--){u32 b=(u32)i*7%(mb*16),j;u32*p=B;for(j=0;j<16384;j++)p[j]=(b*16384+j)*2654435761u^2;r=pwrite(f,B,65536,b*65536,0);if(r!=65536)printf("pwrite %u: %d errno %d\n",b,r,E);}close(f);back("written out of order",mb,2);
 f=open(N,0x602,0644);r=ftruncate(f,mb*MB,0);{u32*p=mmap(0,mb*MB,3,1,f,0,0);if((long)p==-1)printf("map: errno %d\n",*__error());else{for(k=0;k<mb*MB/4;k++)p[k]=k*2654435761u^3;r=msync(p,mb*MB,0x10);printf("msync %d errno %d\n",r,E);munmap(p,mb*MB);}}close(f);back("written through a map",mb,3);
 f=open(M,0x602,0644);for(k=0;k<mb;k++){fill(k*MB/4,4);write(f,B,MB);}close(f);r=exchangedata(N,M,0);printf("exchange: %d errno %d\n",r,E);back("after the exchange",mb,4);r=rename(M,N);printf("rename over: %d errno %d\n",r,E);back("after the rename",mb,3);
 base("plain",0,0);base("wal",0,"pragma journal_mode=wal");base("memory journal",0,"pragma journal_mode=memory");base("class C",0x300000,0);base("class C, wal",0x300000,"pragma journal_mode=wal");base("class A",0x100000,0);base("class B",0x200000,0);base("class none",0x400000,0);
 unlink(N);unlink(M);printf("done\n");fflush(0);_exit(0);}
__attribute__((visibility("default"),used,retain)) int fc_name(void){return 1;}
