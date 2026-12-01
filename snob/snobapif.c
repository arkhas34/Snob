/* Configuration retrieval for APIfiles */
#include <stdlib.h>
//#include <assert.h>
#include "snob.h"
#include "snobpriv.h"
//#include "snobiter.h"
#include "snobnames.h"

/* Filespecs without (back)slashes refer to the current directory;
   they are added to the exception list which is consulted before
   the obfuscation is applied.
*/

#define SNOB_APISPECFILE "APIfiles.snob"

static int snob_add_exception(const dirinfo_t *dirinfo, const procdata_t *procdata, const char *fname)
{
    int err;

    //fname doesn't have path info, so we can use snob_get_ext() as is
    const char *ext = snob_get_ext(fname);
    extinfolist_t *extinfo = check_conf(dirinfo, ext);
    if(extinfo == NULL) {
        err = SNOBERR_OK; //file with unknown extension was added for copying
    }
    else {
        //HERE: Add exception to list!
        err = extinfo_add_exception(extinfo, fname);
    }
    (void)procdata; //unused

    return err;
}


//handles a single file entry extracted from a filespec
static int snob_apifile(const dirinfo_t *dirinfo, procdata_t *procdata, const char *fname)
{
    int err;
    if(procdata->dst != NULL || (procdata->namedata->flags & SNOBNAM_PRESERVE) == 0) {
        err = SNOBERR_INTERNAL; //maybe, replace with assert?
    }
    else {
        err = snob_fileproc0(dirinfo, procdata, fname);
    }

    return err;

}

//handles a single filespec entry in APIfiles.snob
static int snob_apifilespec(const dirinfo_t *dirinfo, procdata_t *procdata, const char *fname)
{
    int err;
    fsearch_t *fsearch;
    int last_slash;
    char iswcard;
    filespec_t *temp;
    const char *base;
    
    spec_t spec = snob_islocalspec(fname, &last_slash, &iswcard); //without slashes or colons
    
    if(spec == spec_malformed) {
        return SNOBERR_BADCONF; //TODO: put more info
    }
    
    if(spec == spec_global) {
        base = "";
    }
    else {
        //local or relative
        base = filespec_str(procdata->fsrc);
    }
    temp = filespec_init(base);
    if(temp == NULL) {
        return SNOBERR_NOMEM;
    }
    base = filespec_join(temp, fname);
    if(base == NULL) {
        err = SNOBERR_NOMEM;
    }
    else {
        if(!iswcard) {
            //then the file that is referenced must exist
            err = snob_apifile(dirinfo, procdata, base);
            if(err == SNOBERR_OK && spec == spec_local) {
                //fname doesn't have path info!
                procdata->basename = fname;
                snob_log0(procdata, SNOBEVENT_APIFILE);
                err = snob_add_exception(dirinfo, procdata, fname);
            }
        }
        else {
            //wildcard search
            err = fsearch_init(&fsearch, filespec_str(temp), FSEARCH_FILE|FSEARCH_FOLLOW_FILE_LINK);
            filespec_shrink(temp);
            if(err == SNOBERR_OK) {
                const char *filename;
                while((filename = fsearch_getname(fsearch)) != NULL) {
                    base = filespec_join(temp, filename);
                    if(base == NULL) {
                        err = SNOBERR_NOMEM;
                    }
                    else {
                        err = snob_apifile(dirinfo, procdata, base);
                    }
                    filespec_shrink(temp);
                    if(err == SNOBERR_OK && spec == spec_local) {
                        procdata->basename = filename;
                        snob_log0(procdata, SNOBEVENT_APIFILE);
                        err = snob_add_exception(dirinfo, procdata, filename);
                    }
                    if(err != SNOBERR_OK) {
                        break;
                    }
                }
                fsearch_delete(fsearch);
            }
        }
    }
    filespec_delete(temp);

    return err;
}

//Processes APIfiles.snob
int snob_apifiles(dirinfo_t *dirinfo, procdata_t *procdata)
{
    const char *fname;
    int err = SNOBERR_OK;
    dict_t *dict = NULL;
    ulong i;
    
    fname = filespec_join(procdata->fsrc, SNOB_APISPECFILE);
    if(fname == NULL) {
        return SNOBERR_NOMEM;
    }
    if(snob_isfile(fname)) {
        err = file2dict(&dict, fname, 0);
    }
    filespec_shrink(procdata->fsrc);

    if(dict == NULL) {
        return err; //when config not present (OK) or could not be read (bad)
    }

    for(i=0; i<dict->wcount; i++) {
        if(dict->w[i].word[0] != 0) {
            //only non-empty lines count!
            err = snob_apifilespec(dirinfo, procdata, dict->w[i].word);
            if(err != SNOBERR_OK) {
                err = snob_seterr(err, procdata, fname, (int)i, 0);
                break;
            }
        }
    }

    dict_destroy(dict);
    return err;
}


