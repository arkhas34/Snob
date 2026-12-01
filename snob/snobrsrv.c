/* Configuration retrieval per file extension */
#include <stdlib.h>
//#include <assert.h>
#include "snob.h"
#include "snobpriv.h"
//#include "snobiter.h"
#include "snobnames.h"

#define SNOB_RESERVED "reserved.snob"


static int snob_save_names(namedata_t *namedata, const char *fname)
{
    dict_t *dict;
    int err = file2dict(&dict, fname, 0); //lines as separate strings
    if(err == SNOBERR_OK) {
        size_t i;
        namedata->flags |= SNOBNAM_PRESERVE;
        for(i=0; i<dict->wcount; i++) {
            if(dict->w[i].word[0] != 0) {
                //only non-empty lines count
                name_t *n = snob_add_name(namedata, dict->w[i].word);
                if(n == NULL) {
                    err = SNOBERR_NOMEM;
                    break;
                }
            }
        }
    }
    dict_destroy(dict);
    return err;
}

//saves language-independent reserved words
int snob_conf_reserved(const dirinfo_t *dirinfo, procdata_t *procdata)
{
    int err = SNOBERR_OK;
    const char *fname = filespec_join(procdata->fsrc, SNOB_RESERVED);
    if(fname == NULL) {
        return SNOBERR_NOMEM;
    }
    if(snob_isfile(fname)) {
        procdata->basename = SNOB_RESERVED;
        snob_log0(procdata, SNOBEVENT_RESERVED_WORDS);
        procdata->namedata->flags |= SNOBNAM_PRESERVE;
        err = snob_save_names(procdata->namedata, fname);
        procdata->namedata->flags &= ~SNOBNAM_PRESERVE;
    }

    (void)dirinfo; //unused

    filespec_shrink(procdata->fsrc);
    return snob_seterr(err, procdata, fname, 0, 0);
}

