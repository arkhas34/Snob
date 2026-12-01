#ifndef SNOBNAMES_H_
#define SNOBNAMES_H_
/* Things related to name management */

//private
typedef struct name_t {
	char * orgname;
	char * substname;
	int value;
	unsigned attrib; //see masks 
	struct name_t *next; //in hash bucket
} name_t;

struct namedata_t {
    name_t **table; //hash table
    const char *(*obf)(const namedata_t *namedata, name_t *pname); //obfuscation func
    void *obfdata; //whatever data the obf func may need to access
    const char *prefix, *suffix;
    size_t obflen;
    unsigned int flags;
    unsigned long currvalue;
    unsigned long count; //number of names found
};

name_t *snob_add_name(namedata_t *namedata, const char *name);

void name_setattr(name_t *name, unsigned int flags);
int name_preserve(const name_t *name);
const char *name_orgname(const name_t *name);
void name_delete(namedata_t *namedata);


#endif //SNOBNAMES_H_
