/* nc: a program's input and output are /dev/null, as on every iPhone; here they came to be the console, a terminal. */
extern int open(const char*,int,...),close(int),dup2(int,int),isatty(int);
__attribute__((constructor)) static void go(void){int i,f=-1;for(i=0;i<3;i++)if(isatty(i)){if(f<0)f=open("/dev/null",2);if(f>=0)dup2(f,i);}if(f>2)close(f);}
__attribute__((visibility("default"),used,retain)) int nc_name(void){return 1;}
