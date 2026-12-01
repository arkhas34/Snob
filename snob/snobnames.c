/* Name handling in snob */
#include <stdlib.h>
//#include <assert.h>
#include "snob.h"
#include "snobpriv.h"
#include "snobnames.h"

/**************** Simple name hashing algorithm *******************
 ******** (djb2, http://www.cs.yorku.ca/~oz/hash.html ************/
static unsigned int hash(const char *str)
{
    unsigned long hash_ = 5381;
    unsigned int c;

    while ((c = *(const unsigned char *)str++) != 0)
        hash_ = ((hash_ << 5) + hash_) ^ c; /* hash * 33 + c */

    return hash_ & (UHASHSIZE-1); 
}

//------------------- obfuscation function ----------------
//Default and so far the only option
static const char *obf_simple(const namedata_t *namedata, name_t *pname)
{
    char *p;
    if((pname->attrib & SNOBNAM_PRESERVE) != 0) {
        return pname->orgname;
    }
    if(pname->substname != NULL) {
        return pname->substname; //cache, sort of
    }
    p = snob_malloc(namedata->obflen);
    if(p != NULL) {
        sprintf(p, "%s%08X%s", namedata->prefix, pname->value, namedata->suffix);
        pname->substname = p;
    }
    return p;
}
//---------------------------------------------------------

namedata_t *snob_name_init(unsigned flags)
{
    namedata_t *namedata;
    name_t **table;
    
    namedata = snob_malloc(sizeof(*namedata) + UHASHSIZE*sizeof(*table));
    if(namedata == NULL) {
        return NULL;
    }

    namedata->table = table = (name_t **)(namedata+1);
    memset(table, 0, UHASHSIZE*sizeof(*table)); //a shortcut assuming NULL is all 0's
    namedata->flags = flags;
    namedata->currvalue = 0L;
    //This may change and proper deletion may be needed!
    namedata->obf = obf_simple;
    namedata->obfdata = NULL;
    namedata->prefix = "C";
    namedata->suffix = "";
    namedata->obflen = strlen(namedata->prefix) + strlen(namedata->suffix) + 8 + 1;
    namedata->count = 0;

    return namedata;
}


static name_t *snob_newname(namedata_t *namedata, unsigned int index, const char *name)
{
    size_t len = strlen(name) + 1;
    name_t *pname = snob_malloc(sizeof(*pname) + len);
    if(pname != NULL) {
        pname->orgname = (char *)(pname+1);
        strcpy(pname->orgname, name);
        pname->substname = NULL; //defer creating obfuscated name to the bitter end
        pname->attrib = namedata->flags;
        pname->next = namedata->table[index];
        namedata->table[index] = pname;
        pname->value = namedata->currvalue++;

    }
    return pname;
}

name_t *snob_add_name(namedata_t *namedata, const char *name)
{
	name_t **bucket;
	name_t *p;
	
    unsigned int h = hash(name);
	bucket = namedata->table + h; //hash bucket ptr
	for(p = *bucket; p; p=p->next) {
		if(strcmp(p->orgname, name) == 0) {
			break;
		}
	}
	
	if(p == NULL) {
        //we haven't seen this name yet
        p = snob_newname(namedata, h, name);
        namedata->count++;
    }
    else {
        p->attrib |= namedata->flags;
    }

	return p;
}


//simple wrappers

void name_setattr(name_t *name, unsigned int flags)
{
    name->attrib |= flags & (SNOBNAM_PRESERVE); //TODO: any other flags to save?
}

int name_preserve(const name_t *name)
{
    return name->attrib & SNOBNAM_PRESERVE;
}

const char *name_orgname(const name_t *name)
{
    return name->orgname;
}

//---------- destruction stuff ------------------

//a dumb helper, good only for destruction of the whole bucket
static void name_delname(name_t *name)
{
    if(name != NULL) {
        if(name->substname != NULL) {
            snob_free(name->substname);
        }
        snob_free(name);
    }
}

void name_delete(namedata_t *namedata)
{
    if(namedata != NULL) {
        name_t **table = namedata->table; //hash table
        size_t i;
        name_t *temp, *temp1;
        //delete all hash entries of all buckets
        for(i=0; i<UHASHSIZE; i++) {
            for(temp = table[i]; temp != NULL; temp = temp1) {
                temp1 = temp->next;
                name_delname(temp);
            }
        }
        //note that table is not allocated separately, so it's not freed
        if(namedata->obfdata != NULL && (namedata->flags & SNOBNAM_OWNOBFDATA) != 0) {
            snob_free(namedata->obfdata);
        }
        snob_free(namedata);
    }
}

static int namecmp(const void *n1, const void *n2)
{
    const name_t *name1 = *(const name_t **)n1;
    const name_t *name2 = *(const name_t **)n2;
    return name1->value - name2->value;
}

//Produces an array of pointers to names sorted by value
static name_t **name_collect(const namedata_t *namedata)
{
    unsigned long i, size = namedata->count;
    unsigned long n;
    name_t *temp;
    name_t **narray = snob_malloc(size * sizeof(*narray));
    if(narray == NULL) {
        return NULL;
    }
    for(i=0, n=0; i<UHASHSIZE; i++) {
        for(temp = namedata->table[i]; temp != NULL; temp = temp->next) {
            narray[n++] = temp;
        }
    }
    qsort(narray, size, sizeof(*narray), namecmp);
    return narray;
}

//Map output function
int name_map(const namedata_t *namedata, int (*outfunc)(const char *obfname, const char *orgname, void *data), void *data)
{
    unsigned long i, size = namedata->count;
    int err = SNOBERR_OK;

    name_t **narray;
    if(outfunc == NULL || size == 0) {
        return SNOBERR_OK;
    }

    narray = name_collect(namedata);
    if(narray == NULL) {
        return SNOBERR_NOMEM;
    }

    for(i=0; i<size; i++) {
        if(narray[i]->substname != NULL && (narray[i]->attrib & SNOBNAM_PRESERVE) == 0) {
            err = outfunc(narray[i]->substname, narray[i]->orgname, data);
            if(err != SNOBERR_OK) {
                break;
            }
        }
    }

    snob_free(narray);
    return err;
}


