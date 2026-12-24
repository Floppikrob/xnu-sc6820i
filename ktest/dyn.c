/* Started through dyld. */
#include "sys.h"
int main(int argc, char **argv) { puts_("dynamic program runs, argument: "); puts_(argc > 1 ? argv[1] : "none"); puts_("\n"); return 0; }
