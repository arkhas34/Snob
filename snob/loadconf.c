/* Configuration retrieval per file extension */
#include <stdlib.h>
#include <assert.h>
#include "snob.h"
#include "snobpriv.h"

//a fread() helper (to avoid some old? MS bugs)
static int myfread(char *buf, size_t len, FILE *f)
{
	const size_t chunk = 3000;
	while(len > chunk) {
		if(1 != fread(buf, chunk, 1, f) || ferror(f)) {
			return SNOBERR_FILEREAD;
		}
		buf += chunk;
		len -= chunk;
	}
    if(len != 0 && (1 != fread(buf, len, 1, f) || ferror(f))) {
        return SNOBERR_FILEREAD;
    }
    return SNOBERR_OK;
}

//slurp the word file
static int fslurp(FILE *f, char **text, size_t *length)
{
	long len=0;
    int err;
	char *d = NULL;
	err = fseek(f, 0, SEEK_END);
    if(err == 0) {
	    len = ftell(f);
        if(len < 0) {
            //error
            err = (int)len;
        }
    }
    if(err == 0) {
    	err = fseek(f, 0, SEEK_SET);
    }

    if(err == 0) {
	    d = (char*)snob_malloc(len+1+2); //1 for replacement byte and 2 for terminating 0
        //(last string not terminated by EOL will have its terminating 0 replaced; need 1 more)
        if(d==NULL) {
            err = SNOBERR_NOMEM;
	    }
        else {
	        err = myfread(d, len, f);
            if(err == SNOBERR_OK) {
                d[len] = 0; //terminate
                d[len+1] = 0; //extra termination
            }
            else {
                snob_free(d);
                d = NULL;
            }
        }
    }
    else {
        err = SNOBERR_BADCONF;
    }

    *length = len;
    *text = d;
	return err;
}

//prepare a dictionary out of a text file slurped in
//provides line starts, normalizes the text to platform-independent form
//this function is odd-looking but is for being Windows/Unix/Mac-capable
//returns NULL if out of memory
//NB: cannot omit empty lines because of possible line continuation 
//stop at end of line
#define is_separator(c) ((c)=='\n' || (c)=='\r')
static const char *line2end(const char *str)
{
    while(!is_separator(*str) && *str != 0) {
        str++;
    }
    return str;
}
static const char *line2next(const char *str) //from a separator
{
    char c = *str; //skip last char
    if(c==0) {
        return str;
    }
    str++;
    assert(is_separator(c));
    while(is_separator(*str) && *str != c && *str != 0) {
        str++;
    }
    return str;
}
static dict_t *normalize(char *text, int replacement)
{
	//let's not mess with vector<> overhead
	//pass 1: count the number of words
	ulong nlines, i;
	size_t wlen, maxlen = 0;
	word_t *w;
	dict_t *dict;
    const char *start, *end;
    char *target;

    //Count the number of "lines"
    for(nlines = 0, start = text; *start != 0; nlines++) {
        //start = start + strcspn(start, separator); //skip all separators
        start = line2end(start); 
        //start = start + strspn(start, separator);
        start = line2next(start);
    }

    /*to handle pathological nlines=0*/
    if(nlines==0) {
        nlines=1;
    }

    //create the line info:
	dict = snob_malloc(sizeof(*dict) + sizeof(*w)*(nlines));
	if(dict==NULL) {
		return NULL;
	}
    w = (word_t *)(dict+1); //to get away with one allocation
    
    //for(i=0, start = target = text; *start != 0; i++) {
    //    assert(i<nlines);
    for(i=0, start = target = text; i<nlines; i++) {
        //start = start + strcspn(start, separator); //skip all separators
        end = line2end(start); 
        //if(*start == 0) {
        //    break; //reached the end of text
        //}
        wlen = end - start; //line length
        memmove(target, start, wlen);
        start = line2next(end);
        target[wlen] = replacement;
        w[i].word = target;
        target += wlen+1; //next block position
        if(maxlen < wlen) {
            maxlen = wlen; //keep track of max length
        }
    }

	dict->w = w;
	dict->wcount = nlines;
	dict->maxlen = maxlen+1;
    dict->text = text;
    dict->size = target - text;
    *target = 0; //terminate: we do have this extra byte; see fslurp()'s allocation
    return dict;
}


void dict_destroy(dict_t *dict)
{
    if(dict != NULL) {
        if(dict->text != NULL) {
            snob_free(dict->text);
        }
        snob_free(dict);
    }
}


int file2dict(dict_t **dict, const char *fname, int replacement)
{
    char *text;
    size_t len;
    int err;
    FILE *f = fopen(fname, "rb");

    *dict = NULL; //just in case

    if(f == NULL) {
        return SNOBERR_BADCONF;
    }

    err = fslurp(f, &text, &len); //slurp the file in

    fclose(f);

    if(err != SNOBERR_OK) {
        return err;
    }

    *dict = normalize(text, replacement); 
    if(*dict == NULL) {
        snob_free(text);
        return SNOBERR_NOMEM;
    }

    return SNOBERR_OK;
}

//--------------- END READ DICTIONARY ------------------

//----------------- PRINTING THE MAP FILE --------------
static int map_out(const char *obfname, const char *orgname, void *data)
{
    FILE *map = (FILE *)data;
    int err = fprintf(map, "%s : %s\n", obfname, orgname);
    return (err < 0)?SNOBERR_DSTFILE:SNOBERR_OK;
}


int snob_map(procdata_t *procdata)
{
    FILE *map;
    int err = SNOBERR_OK;
    const char *fname;

    assert(procdata->fdst);
    assert(procdata->namedata);

    fname = filespec_join(procdata->fdst, SNOB_MAPFILE);
    if(fname == NULL) {
        return SNOBERR_NOMEM;
    }

    snob_log0(procdata, SNOBEVENT_MAPFILE);
    map = fopen(fname, "w");
    if(map == NULL) {
        err = SNOBERR_DSTFILE;
    }
    else {
        fprintf(map, "#Snob Substitution Table for the project \"%s\"\n", filespec_str(procdata->fsrc));
        err = name_map(procdata->namedata, map_out, map);

        if(ferror(map)) {
            err = SNOBERR_DSTFILE;
        }
    
        if(0 != fclose(map)) {
            err = SNOBERR_DSTFILE;
        }
    }
    snob_log0(procdata, SNOBEVENT_OBFUSCATE_FINISH);
    return snob_seterr(err, procdata, fname, 0, 0);
}

