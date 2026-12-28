/* um: unmounts what UMOUNT names (UMFORCE=1: also when in use). Loaded into /bin/date, prints the result and ends it. */
extern int printf(const char*,...),unmount(const char*,int),fflush(void*); extern int*__error(void); extern void _exit(int); extern char*getenv(const char*);
__attribute__((constructor)) static void go(void){const char*d=getenv("UMOUNT");int r;if(!d)return;r=unmount(d,getenv("UMFORCE")?0x80000:0);printf("unmount %d errno %d\n",r,r?*__error():0);fflush(0);_exit(r?1:0);}
__attribute__((visibility("default"),used,retain)) int um_name(void){return 1;}
