/* Error printing */
#include <stdlib.h>
//#include <assert.h>
#include "snob.h"
#include "snobpriv.h"

//Push error info to the error stack
int snob_seterr(int err, procdata_t *procdata, const char *str, ulong line, int pos)
{
    errinfo_t *errinfo;
    if(err == SNOBERR_OK || err == SNOBERR_NOMEM || err == SNOBERR_INTERNAL) {
        return err;
    }
    errinfo = snob_malloc(sizeof(*errinfo)+strlen(str)+1);
    if(errinfo == NULL)  {
        return SNOBERR_NOMEM;
    }
    errinfo->errtext = (char *)(errinfo+1);
    strcpy((/*cast const*/char *) errinfo->errtext, str);
    errinfo->line = line;
    errinfo->pos = pos;
    errinfo->errcode = err;
    errinfo->next = procdata->errinfo;
    procdata->errinfo = errinfo;
    return err;
}

void errinfo_delete(errinfo_t *e)
{
    errinfo_t *temp;
    for(; e != NULL; e = temp) {
        temp = e->next;
        snob_free(e);
    }
}


static const struct code2text_t {
    int err;
    const char *text;
} code2text[] = {
    {SNOBERR_INTERNAL, "Internal error"},
    {SNOBERR_OK, "Finished"},
    {SNOBERR_NOMEM, "Out of memory"},
    {SNOBERR_FILEREAD, "Error reading file"},
    {SNOBERR_BADDIR, "Cannot create target directory"},
    {SNOBERR_BADCONF, "Bad configuration file"},
    {SNOBERR_DSTFILE, "Error writing file"},
    {SNOBERR_REGEXP, "Regular expression error in"},
    //{SNOBERR_BADSRCFILE },
    {SNOBERR_SEARCH, "Bad search filespec: file"},
    {SNOBERR_MAXNESTED, "Include/use nestedness limit exceeded"},
};

static const char *errcode2text(int err)
{
    size_t i;
    for(i=0; i<NELEM(code2text); i++) {
        if(code2text[i].err == err) {
            return code2text[i].text;
        }
    }
    return code2text[0].text; //default -- internal error
}

static void snob_error_item(FILE *log, const errinfo_t *errinfo)
{
    fprintf(log, "%s : %s", errcode2text(errinfo->errcode), errinfo->errtext);
    if(errinfo->line > 0) {
        fprintf(log, " line %ld", errinfo->line);
    }
    if(errinfo->pos > 0) {
        fprintf(log, " column %d", errinfo->pos);
    }
    fprintf(log, "\n");
}
    
void snob_error(int err, const procdata_t *procdata)
{
    const errinfo_t *errinfo;
	FILE *errfile = stderr;
	if(procdata == NULL) {
		//override err
		err = SNOBERR_NOMEM;
	}
	else {
		errfile = procdata->logf;
	}
    if(errfile == NULL) {
        return;
    }
    if(err == SNOBERR_OK || err == SNOBERR_NOMEM || err == SNOBERR_INTERNAL || procdata->errinfo == NULL) {
        //these three errors don't have extended information
        fprintf(errfile, "%s\n", errcode2text(err));
    }

    //If more errors stored:
	if(procdata != NULL) {
		for(errinfo = procdata->errinfo; errinfo != NULL; errinfo = errinfo->next) {
			snob_error_item(procdata->logf, errinfo);
		}
	}
}
