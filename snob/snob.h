#ifndef SNOB_H_
#define SNOB_H_
#include <stdio.h>
#include <stdlib.h>

/*hidden types*/
typedef struct dict_t dict_t;
typedef struct word_t word_t;
struct word_t {
	char *word;
};


#define UHASHSIZE (1<<16)	/*open hash name table size; must be power of two!!*/

extern void dict_destroy(dict_t *dict);

typedef unsigned long ulong;
struct dict_t {
	word_t * w; /*a pointer to a particularly sorted array of word_t pointers*/
	ulong wcount; /*how many words there are*/
	size_t maxlen;
    char *text;
    size_t size; /*of the whole text array*/
};


/*--------------------------------------------------------------
*/
typedef struct real_pcre re_t; /*declaration only*/

#endif /*SNOB_H_*/


