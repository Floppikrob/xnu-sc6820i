/* ob: an observer inside one program (loaded by Substrate's filter). Writes what stopped it, then lets it end as it would have. */
typedef unsigned int u32; typedef unsigned long size_t;
extern int snprintf(char*,size_t,const char*,...),open(const char*,int,...),close(int),sigaction(int,const void*,void*),mincore(const void*,size_t,char*),getpid(void),raise(int); extern char*getenv(const char*); extern long write(int,const void*,size_t);
extern u32 mach_task_self_; extern int vm_region_recurse(u32,u32*,u32*,u32*,int*,u32*),vm_read_overwrite(u32,u32,u32,u32,u32*); extern int dladdr(const void*,void*); extern size_t strlen(const char*); extern long time(long*);
extern void*dlsym(void*,const char*),*dlopen(const char*,int); static void*(*objc_msgSend)(void*,void*,...),*(*sel_registerName)(const char*); extern u32 _dyld_image_count(void); extern const char*_dyld_get_image_name(u32); extern const void*_dyld_get_image_header(u32); extern int _dyld_get_image_vmaddr_slide(u32);
static char path[300],L[700]; static u32 stack[8192];
#define W(...) do{int n_=snprintf(L,sizeof L,__VA_ARGS__);int f_=open(path,0x209,0644);if(n_>(int)sizeof L-1)n_=sizeof L-1;if(f_>=0){write(f_,L,n_);close(f_);}}while(0)
static u32 rd(u32 a,int*ok){u32 v=0,n=4;int r=vm_read_overwrite(mach_task_self_,a,4,(u32)&v,&n);if(ok)*ok=r;return v;}
static void name(const char*w,u32 a){struct{const char*f;void*b;const char*s;void*sa;}i={0};if(dladdr((void*)a,&i)&&i.f){const char*p=i.f+strlen(i.f);while(p>i.f&&p[-1]!='/')p--;W("  %s %08x %s+%x %s+%x\n",w,a,p,a-(u32)i.b,i.s?i.s:"-",i.s?a-(u32)i.sa:0);}else W("  %s %08x\n",w,a);}
static void area(u32 a){u32 at=a,size=0,depth=9,cnt=19,in[19]={0};int r=vm_region_recurse(mach_task_self_,&at,&size,&depth,(int*)in,&cnt),ok;char v=0;u32 x=rd(a&~3,&ok);
 W("  area of %08x: %d at %x size %x prot %x max %x inherit %x offset %x tag %x resident %x shared %x dirty %x depth %x share %x obj %x; read %d -> %08x, mincore %d %x\n",a,r,at,size,in[0],in[1],in[2],in[3],in[5],in[6],in[7],in[9],depth,((unsigned char*)(in+12))[1],in[14],ok,x,mincore((void*)(a&~4095),4096,&v),v);
 {u32 p=0;int k=0;while(k<40){u32 s=0,c=19;at=p;depth=9;if(vm_region_recurse(mach_task_self_,&at,&s,&depth,(int*)in,&c))break;if(at+s>(a&~0xfffff)-0x600000&&at<(a&~0xfffff)+0x1800000){W("   %08x-%08x prot %x/%x offset %x tag %x\n",at,at+s,in[0],in[1],in[3],in[5]);k++;}if(at>a+0x1800000)break;p=at+s;}}}
static void hit(int s,u32*info,u32*uc){static int n;u32*m=(u32*)uc[7],*r=m+3,fp,k;if(n++){struct{void*h;u32 a;int f;}d={0,0,0};sigaction(s,&d,0);return;}
 W("signal %d code %d address %08x, exception %x fsr %x far %x pid %d\n r0 %08x %08x %08x %08x r4 %08x %08x %08x %08x r8 %08x %08x %08x %08x r12 %08x sp %08x lr %08x pc %08x cpsr %08x\n",s,info[2],info[6],m[0],m[1],m[2],getpid(),r[0],r[1],r[2],r[3],r[4],r[5],r[6],r[7],r[8],r[9],r[10],r[11],r[12],r[13],r[14],r[15],r[16]);
 name("pc",r[15]);name("lr",r[14]);for(fp=r[7],k=0;k<40&&fp>0x1000;k++){int a,b;u32 nx=rd(fp,&a),l=rd(fp+4,&b);if(a||b)break;name("by",l);if(nx<=fp)break;fp=nx;}
 if(s==10||s==11)area(r[15]);
 {struct{void*h;u32 a;int f;}d={0,0,0};sigaction(s,&d,0);}}
static const char*text(void*o){void*d=o?objc_msgSend(o,sel_registerName("description")):0;const char*c=d?objc_msgSend(d,sel_registerName("UTF8String")):0;return c?c:"-";}
static void ex(void*e){void*a;int i,n;W("EXCEPTION %.200s: %.420s\n",text(objc_msgSend(e,sel_registerName("name"))),text(objc_msgSend(e,sel_registerName("reason"))));a=objc_msgSend(e,sel_registerName("callStackReturnAddresses"));n=a?(int)objc_msgSend(a,sel_registerName("count")):0;for(i=0;i<n&&i<40;i++)name("at",(u32)objc_msgSend(objc_msgSend(a,sel_registerName("objectAtIndex:"),i),sel_registerName("unsignedIntValue")));}
extern int atexit(void(*)(void)); extern int backtrace(void**,int);
static void bye(void){void*a[40];int n=backtrace(a,40),i;W("EXIT asked for, after %ld\n",time(0));for(i=0;i<n;i++)name("from",(u32)a[i]);}
static void who(const char*w,int c){void*a[40];int n=backtrace(a,40),i;W("%s %d\n",w,c);for(i=0;i<n;i++)name("from",(u32)a[i]);}
static void(*o_exit)(int);static void n_exit(int c){who("_exit",c);o_exit(c);} static int(*o_kill)(int,int);static int n_kill(int p,int c){if(p==getpid())who("kill self",c);return o_kill(p,c);}
static int(*o_pk)(int,int);static int n_pk(int p,int c){who("pthread_kill",c);return o_pk(p,c);} static int(*o_term)(u32);static int n_term(u32 t){who("task_terminate",t);return o_term(t);}
static void hooks(void){void*h=dlopen("/Library/Frameworks/CydiaSubstrate.framework/CydiaSubstrate",2),*k=dlopen("/usr/lib/system/libsystem_kernel.dylib",2);void(*m)(void*,void*,void*)=h?dlsym(h,"MSHookFunction"):0;void*f;if(!m||!k){W("no hooks %x %x\n",(u32)h,(u32)k);return;}
 if((f=dlsym(k,"__exit"))||(f=dlsym(k,"_exit")))m(f,n_exit,&o_exit);if((f=dlsym(k,"kill")))m(f,n_kill,&o_kill);if((f=dlsym(k,"__pthread_kill")))m(f,n_pk,&o_pk);if((f=dlsym(k,"task_terminate")))m(f,n_term,&o_term);W("hooks in\n");}
extern int fcntl(int,int,...),isatty(int),ioctl(int,u32,...),sysctl(int*,u32,void*,size_t*,void*,size_t); extern int*__error(void);
static void fds(void){int i;for(i=0;i<5;i++){char p[1100]="";u32 w[2]={0};int r=fcntl(i,50,p),e=r?*__error():0,t=isatty(i),o=ioctl(i,0x40087468,w),q=o?*__error():0;W("fd %d: path %d %d %s, tty %d, size %d %d %x %x\n",i,r,e,p,t,o,q,w[0],w[1]);}{int m[4]={1,14,1,getpid()};static u32 k[200];size_t n=492;int r=sysctl(m,4,k,&n,0,0);W("proc %d flags %x\n",r,k[4]);}}
extern int pthread_create(void*,const void*,void*(*)(void*),void*),usleep(u32),strcmp(const char*,const char*),mprotect(void*,size_t,int); extern const char*getprogname(void);
struct sa{void*h;u32 mask;int f;}; static const int S[]={4,5,6,8,10,11,12};
static void again(int w){int i;for(i=0;i<7;i++){struct sa a={hit,0,0x41},o={0};if(sigaction(S[i],0,&o)==0&&o.h!=(void*)hit){if(w)W("handler of %d was %08x\n",S[i],(u32)o.h);if(w)name("handler",(u32)o.h);sigaction(S[i],&a,0);}}}
static void*watch(void*x){static u32 was[2][4];u32 sl=_dyld_get_image_vmaddr_slide(0);static const u32 A[]={0x4c4638,0x59fbd0};int i,k;
 for(i=0;i<3000;i++){for(k=0;k<2;k++){u32 at=(A[k]+sl)&~4095,sz=0,d=9,c=19,in[19]={0};int r=vm_region_recurse(mach_task_self_,&at,&sz,&d,(int*)in,&c);u32 n[4]={at,sz,in[0]|in[1]<<8|(u32)r<<16,in[12]>>8&255};if(n[0]!=was[k][0]||n[1]!=was[k][1]||n[2]!=was[k][2]||n[3]!=was[k][3]){was[k][0]=n[0];was[k][1]=n[1];was[k][2]=n[2];was[k][3]=n[3];W("%d ms ",i*10);area(A[k]+sl);}}again(1);usleep(10000);}return 0;}
static void*beat(void*x){int i;for(i=0;i<200;i++){W("alive %d\n",i);usleep(i<50?20000:100000);}return 0;}
__attribute__((constructor)) static void go(void){const char*h=getenv("HOME");static const char*T[]={"%s/Library/Caches/ob.txt","%s/tmp/ob.txt","%s/Library/ob.txt","/private/var/tmp/ob.txt","/private/var/mobile/Media/ob.txt"};int i,f=-1;
 for(i=0;i<5;i++){snprintf(path,sizeof path,T[i],h?h:"/private/var/mobile");f=open(path,0x209,0644);if(f>=0)break;}close(f);if(f<0)return;
 W("==== started %ld pid %d, %u images, slide %x\n",time(0),getpid(),_dyld_image_count(),_dyld_get_image_vmaddr_slide(0));for(i=0;i<(int)_dyld_image_count();i++){const char*q=_dyld_get_image_name(i);if(q[1]=='L'||q[1]=='p')W("  image %s\n",q);}
 fds();atexit(bye);hooks();
 {struct{u32 sp,sz;int f;}st={(u32)stack,sizeof stack,0};extern int sigaltstack(void*,void*);sigaltstack(&st,0);again(0);}
 {void*t;if(strcmp(getprogname(),"AppStore"))pthread_create(&t,0,beat,0);}
 {void*o=dlopen("/usr/lib/libobjc.A.dylib",2),*F=dlopen("/System/Library/Frameworks/Foundation.framework/Foundation",2);void(*set)(void*);objc_msgSend=dlsym(o,"objc_msgSend");sel_registerName=dlsym(o,"sel_registerName");set=dlsym(F,"NSSetUncaughtExceptionHandler");if(set&&objc_msgSend&&sel_registerName)set(ex);}}
__attribute__((visibility("default"),used,retain)) int ob_name(void){return 1;}
