/* File obfuscator - does the real job */

#include <stddef.h>
#include <assert.h>
#include "snob.h"
#include "snobpriv.h"
#include "pcre.h"
#include "snobnames.h"

/* Data pointers we need
   Ext-specific pointers:
    - comment1
    - comment
    - string
    - name
    - fancy string (list)
    - ignore
    - keyword
   Ext-independent
    - reserved 

*/

//------------- known segment processing ----------------
//good for comment1 and comment
int snob_proc_comment(procdata_t *pd, const void *data)
{
    (void)data; //unused
    //copy newlines to the output file if so configured
    if(pd->dst != NULL && (snob_flags & FLAG_PRESERVE_LINES) != 0U) {
		const char *p;
		for(p=pd->text+pd->start; p<pd->text+pd->end; p++) {
			if(*p=='\n') {
				if(1 != fwrite(p, 1, 1, pd->dst)) {
					return SNOBERR_DSTFILE;
				}
			}
        }
    }

    //throw the segment away by doing nothing
    return SNOBERR_OK;
}

//good for simple string and 'ignore' areas
int snob_proc_copy(procdata_t *pd, const void *data)
{
    (void)data; //unused
    //copy it as is to the output file
    if(pd->dst != NULL) {
        if(1 != fwrite(pd->text+pd->start, pd->end-pd->start, 1, pd->dst)) {
            return SNOBERR_DSTFILE;
        }
    }
    return SNOBERR_OK;
}




int snob_proc_name(procdata_t *pd, const void *data)
{
    const char *substname;
    name_t *name;
    char save;
    char *end = pd->text + pd->end;
    (void)data; //unused

    //temporarily put the terminator in
    save = *end;
    *end = 0;
    name = snob_add_name(pd->namedata, pd->text+pd->start);
    *end = save;

    if(name == NULL) {
        return SNOBERR_NOMEM;
    }

    //Now we can do what's required with the name:
    name_setattr(name, pd->namedata->flags);

    if(pd->namedata->obf != NULL && !name_preserve(name)) {
        //obfuscation action requested
        substname = pd->namedata->obf(pd->namedata, name);
    }
    else {
        substname = name_orgname(name);
    }

    if(substname == NULL) {
        return SNOBERR_NOMEM;
    }

    if(pd->dst != NULL) {
        if(1 != fwrite(substname, strlen(substname), 1, pd->dst)) {
            return SNOBERR_DSTFILE;
        }
    }
    return SNOBERR_OK;
}


int snob_proc_fancy_str(procdata_t *pd, const void *data)
{
    int rc;
    int err;
    int start = pd->start;
    int ovector[30];
    procdata_t newpd = *pd;

    const re_t *name = data;

    if(name == NULL) {
        return snob_proc_copy(pd, NULL);
    }

    while(start < pd->end) {
        rc = pcre_exec(
			name,  /* result of pcre_compile() */
			NULL, /* we didn't study the pattern */
			pd->text, /* the subject string */
			pd->end,  /* the length of the subject string */
			start,  /* start at offset 0 in the subject */
			0,  /* default options */
			ovector, /* vector for substring information */
			30); /* number of elements in the vector */
        if(rc == PCRE_ERROR_NOMATCH) {
            break;
        }
        if(rc < 0) {
            return rc == PCRE_ERROR_NOMEMORY ? SNOBERR_NOMEM : SNOBERR_INTERNAL;
        }
        if(ovector[0] < start || ovector[1] <= ovector[0] ||
           ovector[1] > pd->end) {
            return SNOBERR_BADCONF; /* reject empty / invalid name matches */
        }

        /* Copy the literal portion preceding this embedded name. */
        newpd.start = start;
        newpd.end = ovector[0];
        if(newpd.end > newpd.start) {
            err = snob_proc_copy(&newpd, NULL);
            if(err != SNOBERR_OK) return err;
        }

        newpd.start = ovector[0];
        newpd.end = ovector[1];
        err = snob_proc_name(&newpd, NULL);

        if(err != SNOBERR_OK) return err;
        start = ovector[1];
    }

    /* Copy everything after the last embedded name, including the quote. */
    newpd.start = start;
    newpd.end = pd->end;
    if(newpd.end > newpd.start) {
        return snob_proc_copy(&newpd, NULL);
    }
    return SNOBERR_OK;
}


//------------- end of known segment processing ----------------


typedef struct se_t {
    long start;
    long end;
    proc_t *proc;
} se_t;


//smaller indices must be strictly better to win.
//This is important since name should be our last-chance match!
static int argmin(const se_t *se, int size)
{
    int i;
    long best = se[0].start;
    long best_i = 0;
    for(i=1; i<size; i++) {
        if(best > se[i].start) { // >, not >=, is important for order of matches
            best_i = i;
            best = se[i].start;
        }
    }
    return best_i;
}


static int snob_proc(const dict_t *dict, procdata_t *procdata)
{
    //Find out where we are and do appropriate procedure.
    //We start with 'normal' state.

    //To find out what's 'non-normal' is next, keep track of 
    //the minimum offset
    char *text = dict->w[0].word;
    int i, nproc;
    int err = SNOBERR_OK;
    int rc;
    int ovector[30];
    size_t tlen = dict->size;
    //procdata_t procd;
    proc_t *p;
    proc_t *specific = procdata->extinfolist->dir_specific_proc;
    proc_t *common = procdata->conf.common;
    se_t *se;
    int curr_pos;

    procdata->text = text;

    //rediscover # of procs
    for(nproc = 0, p = specific; p != NULL; p = p->next) {
        nproc++;
    }

    if(nproc == 0) {
        //File has no conf for its extension, so we do nothing for it.
        //It may have been added as an APIfile just to be copied to the target dir tree.
        //But there is no method to learn names from it.
        return SNOBERR_OK;
    }

    //count in common procs
    for(p = common; p != NULL; p = p->next) {
        nproc++;
    }

    //create an array of start/end info
    se = snob_malloc(nproc * sizeof(*se));
    if(se == NULL) {
        return SNOBERR_NOMEM;
    }

    //initialize se to "all finished"
    for(i=0, p = common; i<nproc; i++, p = p->next) {
        if(p == NULL) {
            p = specific; //switch from common to specific
        }
        se[i].start = -1;
        se[i].end = 0;
        se[i].proc = p;
    }


    //initialize proc data which we can at this point

    //pcre *re = pcre_compile(pattern, /*PCRE_MULTILINE*/0|PCRE_DOTALL, &errptr, &erroffset, NULL);
    curr_pos = 0;
    while(err == SNOBERR_OK) {
        //run matches that are out of sync
        for(i=0; i<nproc; i++) {
            if(se[i].start < curr_pos) {
                rc = pcre_exec(
                    se[i].proc->re,             /* result of pcre_compile() */
                    NULL,           /* we didn't study the pattern */
                    text,  /* the subject string */
                    tlen,             /* the length of the subject string */
                    curr_pos,              /* start offset in the subject */
                    0,              /* default options */
                    ovector,        /* vector for substring information */
                    30);            /* number of elements in the vector */
                if(rc >= 0) {
                    //a match found
                    se[i].start = ovector[0];
                    se[i].end = ovector[1];
                }
                else if(rc == PCRE_ERROR_NOMATCH || rc == PCRE_ERROR_NULL) {
                    //no match or the pattern not in the config
                    se[i].start = tlen; //will never be run again
                    se[i].end = tlen;
                }
                else {
                    err = (rc == PCRE_ERROR_NOMEMORY)?SNOBERR_NOMEM:SNOBERR_INTERNAL;
                    break; //from the for() loop
                }
            }
        }

        if(err == SNOBERR_OK) {
            // get the earliest start
            i = argmin(se, nproc);
            if(se[i].start == se[i].end && (size_t)se[i].start != tlen) {
                //A zero-length match cannot advance the processing position.
                err = snob_seterr(SNOBERR_BADCONF, procdata,
                                  "zero-length regular expression match", 0, 0);
                break;
            }
            if(curr_pos < se[i].start) {
                //no match in this segment: dump it to the output file
                procdata->start = curr_pos;
                procdata->end = se[i].start;
                err = snob_proc_copy(procdata, NULL);
            }
            curr_pos = se[i].end;
        }
        
        if(err == SNOBERR_OK && (size_t)se[i].start == tlen && (size_t)se[i].end == tlen) {
            break; //synthetic end-of-file entry, not a matched segment
        }
        if(err == SNOBERR_OK) {
            //process the segment per match
            procdata->start = se[i].start;
            procdata->end = se[i].end;
            procdata->text = text;
            err = se[i].proc->proc(procdata, se[i].proc->data);
        }
        if(text[curr_pos] == 0) {
            break; //from the while() loop
        }

    }

    snob_free(se);
    return err;
}


static int snob_dump(const dict_t *dict, procdata_t *procdata)
{
    procdata->text = dict->w[0].word;
    procdata->start = 0;
    procdata->end = dict->size;
    return snob_proc_copy(procdata, NULL);
}

int snob_fileproc(const dirinfo_t *dirinfo, procdata_t *procdata)
{
    int err;
    dict_t *dict;
    const char *fname = filespec_str(procdata->fsrc);
    const char *ext = snob_get_ext(fname);
    //errinfo_t *errinfo = data;
    int need2copy;

    procdata->extinfolist = check_conf(dirinfo, ext);
    procdata->conf.common = *dirinfo->common_proc;
    if(procdata->extinfolist == NULL) {
        //this extension doesn't have configuration, or else
        //we must have seen it already in the config search phase
        snob_log0(procdata, SNOBEVENT_SKIPFILE);
        return SNOBERR_OK; //skip it
    }


    //check if this file is an exception (API) to be copied verbatim
    need2copy = extinfo_is_exception(procdata->extinfolist, procdata->basename);
    if(!need2copy && procdata->extinfolist->dir_specific_proc == NULL) {
        //we don't need to do anything with this file
        snob_log0(procdata, SNOBEVENT_SKIPFILE);
        return SNOBERR_OK;
    }

    //Otherwise, copy or process
    err = file2dict(&dict, fname, '\n'); //lines neatly separated
    if(err == SNOBERR_OK) {
        assert(procdata->fdst != NULL);
        procdata->dst = fopen(filespec_str(procdata->fdst), "w");
        if(procdata->dst == NULL) {
            err = SNOBERR_DSTFILE;
        }
        else {
            if(need2copy) {
                snob_log0(procdata, SNOBEVENT_COPYFILE);
                err = snob_dump(dict, procdata);
            }
            else {
                snob_log0(procdata, SNOBEVENT_PROCESSFILE);
                err = snob_proc(dict, procdata);
            }
            if(fclose(procdata->dst) != 0) {
                err = SNOBERR_DSTFILE; //superseding error
            }
        }
        dict_destroy(dict); //whether or not there was a file error
        
    }

    return snob_seterr(err, procdata, filespec_str(procdata->fdst), 0, 0);
}

/* This is a very similar function but doesn't write and
   is needed only for learning names from API files
*/
int snob_fileproc0(const dirinfo_t *dirinfo, procdata_t *procdata, const char *api_fname)
{
    int err;
    dict_t *dict;
    const char *ext = snob_get_ext(api_fname);

    procdata->extinfolist = check_conf(dirinfo, ext);
    //we should have seen it already in the config search phase
    //but if spurious files from an outside directory are 
    //designated as API, we may not have seen this extension.
    //In this case, there is nothin to do.
    if(procdata->extinfolist == NULL) {
        return SNOBERR_OK;
    }

    procdata->conf.common = *dirinfo->common_proc;

    //process the file
    err = file2dict(&dict, api_fname, '\n'); //lines neatly separated
    if(err == SNOBERR_OK) {
        assert(procdata->dst == NULL);
        err = snob_proc(dict, procdata);
        dict_destroy(dict); //whether or not there was a file error
    }

    return snob_seterr(err, procdata, api_fname, 0, 0);
    //return err;
}


//--------------- deletion stuff ---------------
static void proc_delete(const proc_t *proc)
{
    if(proc != NULL) {
        if(proc->data != NULL) {
            snob_free(proc->data); //TODO: maybe, a data deletion function is due here
        }
        if(proc->re != NULL) {
            pcre_free(proc->re);
        }
        if(proc->conf_keyword != NULL) {
            snob_free(proc->conf_keyword);
        }
    }
}

void proclist_delete(proc_t *proc)
{
    while(proc != NULL) {
        proc_t *temp = proc->next;
        proc_delete(proc);
        proc = temp;
    }
}

//-------------------- procdata -----------------
// is a collection of various parameters that are handy to pass around.
// the pieces of information that need deletion are filespecs and errinfo
procdata_t *procdata_init(const snob_t *snob)
{
    procdata_t *procdata = snob_malloc(sizeof(*procdata));
    if(procdata != NULL) {
        procdata->conf.common = NULL;
        procdata->conf.specific = NULL;
        //procdata->conf.upcount = 0;
        procdata->dst = NULL;
        procdata->text = NULL;
        procdata->start = 0;
        procdata->end = 0;
        procdata->fdst = NULL;
        procdata->fsrc = NULL;

        procdata->namedata = snob->namedata;
        procdata->errinfo = NULL;
        procdata->extinfolist = NULL;
        
        procdata->nested = 0;
        procdata->dirstack = NULL;
        procdata->logf = stdout; //default;
    }
    return procdata;
}

void procdata_delete(procdata_t *procdata)
{
    if(procdata != NULL) {
        if(procdata->fdst != NULL) {
            filespec_delete(procdata->fdst);
        }
        if(procdata->fsrc != NULL) {
            filespec_delete(procdata->fsrc);
        }
        errinfo_delete(procdata->errinfo);
    }
}
