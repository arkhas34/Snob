#ifndef _CONFIG_H_
#define _CONFIG_H_

//LINK_SIZE must be either 2, 3, or 4
//#define LINK_SIZE 2
#include "config.in"

#undef HAVE_MEMMOVE
#define HAVE_MEMMOVE 1

#undef HAVE_STRERROR
#define HAVE_STRERROR 1

//Comment out for a chance to exhaust the stack
#define NO_RECURSE

#endif //_CONFIG_H_

