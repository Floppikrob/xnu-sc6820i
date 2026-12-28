/* screen shot from the shell: loaded into a harmless program, writes $SHOT as png */
extern int printf(const char*,...),fflush(void*); extern void*dlopen(const char*,int),*dlsym(void*,const char*); extern void _exit(int); extern char*getenv(const char*);
__attribute__((visibility("default"),used,retain)) int fc_name(void){return 1;}
__attribute__((constructor)) static void go(void){ char*o=getenv("SHOT"); if(!o)return;
 void*u=dlopen("/System/Library/Frameworks/UIKit.framework/UIKit",2),*c=dlopen("/usr/lib/libobjc.A.dylib",2),*f=dlopen("/System/Library/Frameworks/CoreFoundation.framework/CoreFoundation",2);
 void*(*cls)(const char*)=dlsym(c,"objc_getClass"),*(*sel)(const char*)=dlsym(c,"sel_registerName"),*(*msg)()=dlsym(c,"objc_msgSend");
 void*(*shot)(void)=dlsym(u,"UIGetScreenImage"),*(*png)(void*)=dlsym(u,"UIImagePNGRepresentation"),*(*str)(void*,const char*,unsigned)=dlsym(f,"CFStringCreateWithCString");
 printf("parts %d %d %d\n",!!shot,!!png,!!str); msg(msg(cls("NSAutoreleasePool"),sel("alloc")),sel("init"));
 void*i=shot(); printf("picture %p\n",i); void*m=msg(cls("UIImage"),sel("imageWithCGImage:"),i); void*d=png(m);
 printf("bytes %d written %d\n",(int)msg(d,sel("length")),(int)msg(d,sel("writeToFile:atomically:"),str(0,o,0x08000100),1)&255); fflush(0); _exit(0);}
