/* Shared pathname handling and executable-relative configuration paths.
 * Source: Snob-4/platform.c.  No additional platform header required.
 */
#include <stdlib.h>
#include <string.h>
#include "snob.h"
#include "snobpriv.h"

#if defined(_WIN32)
#define SNOB_ISSLASH(c) ((c) == '/' || (c) == '\\')
#define SNOB_SLASH '\\'
#elif defined(__linux__)
#define SNOB_ISSLASH(c) ((c) == '/')
#define SNOB_SLASH '/'
#else
#error "Snob: unsupported target OS"
#endif

const char *snob_get_ext(const char *name)
{
    const char *ext, *p;
    for(ext = "", p = name; *p != 0; p++) {
        if(*p == '.') {
            ext = p;
        }
        else if(SNOB_ISSLASH(*p)) {
            //the dot, if any, was in the path part
            ext = "";
        }
    }
    if(ext == NULL) {
        return ""; //dot not found: return empty string
    }
    return ext; //starting with dot, if found, or empty string if not
}

char *snob_strdup(const char *str)
{
    size_t len = strlen(str)+1;
    char *p = snob_malloc(len);
    if(p != NULL) {
        memcpy(p, str, len);
    }
    return p;
}

//a wrapper
static char *snob_get_default_dir_internal(char **last_slash)
{
    char *p = getArgv0(); //i.e., fully qualified version of argv[0]
    if(p != NULL) {
        char *bslash = strrchr(p, '\\');
        char *slash = strrchr(p, '/');
        if(bslash == NULL || (slash != NULL && slash > bslash)) {
            bslash = slash;
        }
        *last_slash = bslash;
    }
    return p;
}

char *snob_get_default_dir(void)
{
    char *last_slash;
    char *p = snob_get_default_dir_internal(&last_slash);
    if(p != NULL && last_slash != NULL) {
        *last_slash = 0; //terminate
    }
    return p;
}

//Prepend start-up directory to the confname
char *snob_get_default_conf(const char *confname)
{
    char *last_slash;
    char *p = snob_get_default_dir_internal(&last_slash);
    if(p == NULL) {
        return NULL;
    }
    if(last_slash == NULL) {
        snob_free(p);
        return NULL;
    }
	last_slash++; //skip the final slash
	{
		char *temp;
		size_t offset = last_slash - p;
		p = snob_realloc(temp = p,
			offset + strlen(confname) + 1);
		if(p == NULL) {
			snob_free(temp);
		}
		else {
			strcpy(p + offset, confname);
		}
	}   
    return p;
}



//--------------------- dir.file spec manipulation -----------------

#define isslash(c) SNOB_ISSLASH(c)
#define iswildcard(c) ((c)=='?' || (c)=='*')
#define SLASH SNOB_SLASH

//------------- I didn't want to do this but... -----------------
struct filespec_t {
    char *fname;
    size_t len_effective; //always without terminating slash, if any, unless the only thing
    size_t len_available;
    size_t chunk_size, init_chunk_size;
    size_t init_pos;
};

#define FSPEC_INIT_SIZE 1024
#define FSPEC_INCREMENT 512

void filespec_delete(filespec_t *fspec)
{
    if(fspec != NULL) {
        if(fspec->fname != NULL) {
            snob_free(fspec->fname);
        }
        snob_free(fspec);
    }
}

#if 0 /* fell out of use */
static void filespec_copyname(filespec_t *fspec, const char *fname, size_t len)
{
    if(fspec->len_effective > 0) {
        fspec->fname[fspec->len_effective++] = SLASH;
    }
    memcpy(fspec->fname + fspec->len_effective, fname, len);
    fspec->len_effective += len ; 
    if(isslash(fspec->fname[fspec->len_effective-1])) {
        fspec->len_effective--;
    }
    fspec->fname[fspec->len_effective] = 0; //terminate to make it usable as a string
}
#endif

const char *filespec_join(filespec_t *fspec, const char *fname)
{
    size_t len;
    size_t len_req;
    size_t need_slash = 0;

    if(fname == NULL) {
        return NULL; //should never ever happen: NULL stands for no memory
    }

    len = strlen(fname);
    if(len == 0) {
        //nothing to do
        return fspec->fname; //but this is probably an erroroneous call
    }

    if(fspec->len_effective != 0) {
        //check on slash consistency
        if(isslash(fname[0])) {
            return NULL; //should never happen
        }
        if(!isslash(fspec->fname[fspec->len_effective-1])) {
            need_slash = 1;
        }
    }

    len_req = fspec->len_effective + len + need_slash + 1; //1 for terminating 0
    if(fspec->len_available < len_req) {
        //need to grow the buffer
        char *p;
        size_t newlen;
        for(newlen = fspec->len_available+fspec->chunk_size; newlen < len_req; ) {
            newlen += fspec->chunk_size;
        }
        p = snob_realloc(fspec->fname, newlen);
        if(p == NULL) {
            return NULL; //not enough memory
        }
        fspec->fname = p;
        fspec->len_available = newlen;
    }
    if(need_slash) {
        fspec->fname[fspec->len_effective++] = SLASH;
    }
    memcpy(fspec->fname + fspec->len_effective, fname, len);
    fspec->len_effective += len ; 
    if(fspec->len_effective > 1 && isslash(fspec->fname[fspec->len_effective-1])) {
        fspec->len_effective--;
    }
    fspec->fname[fspec->len_effective] = 0; //terminate to make it usable as a string
    return fspec->fname;
}
    
void filespec_shrink(filespec_t *fspec)
{
    size_t pos = fspec->len_effective;
    while(pos > fspec->init_pos) {
        --pos;
        if(isslash(fspec->fname[pos])) {
            break;
        }
    }
    fspec->fname[pos] = 0; //terminate to make it usable as a string
    fspec->len_effective = pos;
}

filespec_t *filespec_init(const char *fname)
{
    filespec_t *fspec = snob_malloc(sizeof(*fspec));
    if(fspec != NULL) {
        fspec->init_chunk_size = FSPEC_INIT_SIZE;
        fspec->chunk_size = FSPEC_INCREMENT;
        fspec->len_effective = 0;
        fspec->len_available = fspec->init_chunk_size;
        fspec->fname = snob_malloc(fspec->init_chunk_size); //prime it
        if(fspec->fname != NULL) {
            const char *p = filespec_join(fspec, fname);
            if(p == NULL) {
                snob_free(fspec->fname); //couldn't set initial fspec
            }
            fspec->fname = (/*drop const*/ char *)p; 
            fspec->init_pos = fspec->len_effective;
        }
        
        if(fspec->fname == NULL) {
            filespec_delete(fspec);
            fspec = NULL;
        }
	}
    return fspec;
}

const char *filespec_str(const filespec_t *fspec)
{
    return fspec->fname;
}

/*
size_t filespec_pos(const filespec_t *fspec)
{
    return fspec->len_effective;
}
*/

filespec_t *filespec_copy(const filespec_t *fspec)
{
    filespec_t *copy = snob_malloc(sizeof(*copy));
    char *str = snob_malloc(fspec->len_available);
    if(copy == NULL || str == NULL) {
        if(copy != NULL) {
            snob_free(copy);
        }
        if(str != NULL) {
            snob_free(str);
        }
        return NULL;
    }
    *copy = *fspec;
    strcpy(str, fspec->fname);
    copy->fname = str;
    return copy;
}

//----------------------------------------------------------------------
//classify the spec and save the last slash position in brk (endpos if none)
spec_t snob_islocalspec(const char *fname, int *brk, char *wcard)
{
    size_t len = strlen(fname);
    size_t i;
    spec_t ret = spec_local;
    size_t brk1 = 0;

    *brk = len;
    for(i=len; i>0; i--) {
        if(isslash(fname[i-1])) {
            ret = spec_relative;
            *brk = i;
            brk1 = i;
            break;
        }
    }

    //Check to see if there is a wildcard in the path part
    for(i=0; i<brk1; i++) {
        if(iswildcard(fname[i])) {
            return spec_malformed;
        }
    }

    //Check to see if there is a wildcard in the filename part
    *wcard = 0;
    for(; i<len; i++) {
        if(iswildcard(fname[i])) {
            *wcard = 1;
            break;
        }
    }

    if(len == 0) {
        return spec_malformed;
    }
    //Windows-specific
    #if defined(_WIN32)
    if(len >= 3 && fname[1] == ':' && isslash(fname[2])) {
        return spec_global;
    }
#endif
    if(isslash(fname[0])) {
        return spec_global; //do not go further, whether root or UNC
    }
        
    return ret;
}


