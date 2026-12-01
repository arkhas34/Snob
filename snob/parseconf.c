/* Configuration strings parser */

#include <stdlib.h>
#include <assert.h>
#include "snob.h"
#include "snobpriv.h"
#include "pcre.h"
#include "internal.h" //for ERR21



static int snob_conf_internal(const char *fname, procdata_t *procdata, proc_t *keyconf[]);
static int regexp_parse(dict_t *dict, ulong line, proc_t *keyconf[], int keynum, procdata_t *procdata);
static int stringdef_parse(dict_t *dict, ulong line, proc_t *keyconf[], int keynum, procdata_t *procdata);
static int include_parse(dict_t *dict, ulong line, proc_t *keyconf[], int keynum, procdata_t *procdata);
static int use_parse(dict_t *dict, ulong line, proc_t *keyconf[], int keynum, procdata_t *procdata);


/* Configuration parsers receive a mutable dictionary: stringdef_parse
   temporarily splits its line in place. Segment callbacks only read data. */
typedef struct conf_t {
    const char *keyname;
    size_t keylen;
    int (*proc)(procdata_t *pd, const void *data);
    int (*parse)(dict_t *dict, ulong line, proc_t *keyconf[], int keynum, procdata_t *procdata);
} conf_t;

#define NameAndLen(str) str, (sizeof(str)-1) //exclude terminating 0
#define CONF_RESERVEDENTRY 2
#define CONF_NAMEENTRY (CONF_RESERVEDENTRY+1)
static const conf_t confdata[] = {
    {NameAndLen("include="), NULL, include_parse},
    {NameAndLen("use="), NULL, use_parse},
    {NameAndLen("reserved="), snob_proc_copy, regexp_parse},
    {NameAndLen("name="), snob_proc_name, regexp_parse},
    {NameAndLen("comment="), snob_proc_comment, regexp_parse},
    {NameAndLen("string="), snob_proc_fancy_str, stringdef_parse},
    {NameAndLen("ignore="), snob_proc_copy, regexp_parse},
    {NameAndLen("keyword="), snob_proc_copy, regexp_parse}, //synonym to ignore=
};

//simple sanity checks
#if CONF_NAMEENTRY-CONF_RESERVEDENTRY!=1
# error Configuration error
#endif
/*
int conf_check()
{
    if(CONF_NAMEENTRY>=NELEM(confdata)) {
        return SNOBERR_INTERNAL;
    }
    if(memcmp("name=", confdata[CONF_NAMEENTRY].keyname, confdata[CONF_NAMEENTRY].keylen) != 0) {
        return SNOBERR_INTERNAL;
    }
    if(memcmp("reserved=", confdata[CONF_RESERVEDENTRY].keyname, confdata[CONF_RESERVEDENTRY].keylen) != 0) {
        return SNOBERR_INTERNAL;
    }
    return SNOBERR_OK;
}
*/

//add-on allowing for nested includes
static int safe_include(const char *fname, procdata_t *procdata, proc_t *keyconf[])
{
    int err = SNOBERR_OK;
    char iswcard;
    int last_slash;
    strlist_t *dirstack;
    const char *dirname;
    filespec_t *temp = NULL; //temp is needed to avoid heap fragmentation
    spec_t spec = snob_islocalspec(fname, &last_slash, &iswcard); //without slashes or colons
    if(spec == spec_malformed) {
        //Moved up level return snob_seterr(SNOBERR_BADCONF, procdata, 0, 0); //This is the offending text
        return SNOBERR_BADCONF;
    }

    if(spec == spec_global) {
        dirname = "";
    }
    else {
        //local or relative spec: clone
        dirname = strlist_str(procdata->dirstack);
    }
    temp = filespec_init(dirname); //make a working copy of dirname
    if(temp == NULL) {
        return SNOBERR_NOMEM;
    }
    
    fname = filespec_join(temp, fname); //attach the filename
    if(fname == NULL) {
        err = SNOBERR_NOMEM;
    }
    else {
        char *pathname = snob_strdup(fname);
        if(pathname == NULL) {
            err = SNOBERR_NOMEM;
        }
        else {
            filespec_shrink(temp); //remove base filename; keep any relative path part of the filename
            dirstack = strlist_init(filespec_str(temp), procdata->dirstack); //push new "cwd" for the nested rel includes
            if(dirstack == NULL) {
                err = SNOBERR_NOMEM;
            }
            else {
                procdata->dirstack = dirstack;
                err = snob_conf_internal(pathname, procdata, keyconf);
                procdata->dirstack = strlist_pop(procdata->dirstack); //restore directory stack
            }
            snob_free(pathname);
        }
    }

    filespec_delete(temp); //don't need it anymore
    return err;
}

//This function reads include file and causes recursion in snob_conf_internal()
static int include_parse(dict_t *dict, ulong line, proc_t *keyconf[], int keynum, procdata_t *procdata)
{
    int err;
    const char *fname = dict->w[line].word + confdata[keynum].keylen; //assumed filename starts here
    //TODO: strip fname from leading and trailing whitespaces
    
    err = safe_include(fname, procdata, keyconf);
    return snob_seterr(err, procdata, fname, line, 0);
}

//This function reads 'use' file (from startup directory) and causes recursion in snob_conf_internal()
static int use_parse(dict_t *dict, ulong line, proc_t *keyconf[], int keynum, procdata_t *procdata)
{
    const char *fname = dict->w[line].word + confdata[keynum].keylen; //assumed filename starts here
    int err;
    char *pathname = snob_get_default_conf(fname);
    //TODO: strip fname from leading and trailing whitespaces
    if(pathname == NULL) {
        err = SNOBERR_NOMEM;
    }
    else {
        err = safe_include(pathname, procdata, keyconf);
        snob_free(pathname);
    }
    return snob_seterr(err, procdata, fname, line, 0);
}

static proc_t *proc_add(proc_t *keyconf[], int conf_index, re_t *re, void *data)
{
    proc_t *proc = snob_malloc(sizeof(*proc));
    if(proc != NULL) {
        proc->proc = confdata[conf_index].proc; //procedure
        proc->data = data;
        proc->re = re;
        proc->conf_keyword = snob_strdup(confdata[conf_index].keyname);
        proc->next = keyconf[conf_index];
        keyconf[conf_index] = proc;
    }
    return proc;
}

//A crude hack around pcre API
static int re_err(const char *errtext)
{
    int err;
    if(strcmp(errtext, ERR21) == 0) {
        err = SNOBERR_NOMEM;
    }
    else {
        err = SNOBERR_REGEXP;
    }
    return err;
}

static int regexp_parse(dict_t *dict, ulong line, proc_t *keyconf[], int keynum, procdata_t *procdata)
{
    int erroffset;
    const char *errtext;
    const char *p = dict->w[line].word + confdata[keynum].keylen; //assumed regexp starts here
    re_t *re = pcre_compile(p, 0, &errtext, &erroffset, DEFAULT_TABLES);
    int err;
    if(re == NULL) {
        err = re_err(errtext);
        err = snob_seterr(err, procdata, errtext, line+1, erroffset + confdata[keynum].keylen+1);
    }
    else {
        //make a proc entry and put it on top
        if(NULL == proc_add(keyconf, keynum, re, NULL)) {
            pcre_free(re);
            err = snob_seterr(SNOBERR_NOMEM, procdata, "", 0, 0);
        }
        else {
            err = SNOBERR_OK;
        }
    }
    return err;
}


static int stringdef_parse(dict_t *dict, ulong line, proc_t *keyconf[], int keynum, procdata_t *procdata)
{
    char *base = dict->w[line].word;
    char *p = base + confdata[keynum].keylen;
    char *pn = strstr(p, " name=");
    re_t *names = NULL;
    const char *errtext;
    int erroffset;
    int err;

    if(pn != NULL) {
        // 'name=' clause present
        char *ps = pn + 1 + confdata[CONF_NAMEENTRY].keylen;
        *pn = 0; /* delimit string regexp */
        names = pcre_compile(ps, 0, &errtext, &erroffset, DEFAULT_TABLES);
        if(names == NULL) {
            err = re_err(errtext);
            *pn = ' ';
            return snob_seterr(err, procdata, errtext, line+1,
                               (int)(ps - base) + erroffset + 1);
        }
    }

    err = regexp_parse(dict, line, keyconf, keynum, procdata);
    if(pn != NULL) {
        *pn = ' ';
        if(err == SNOBERR_OK) {
            keyconf[keynum]->data = names;
        }
        else {
            pcre_free(names);
        }
    }
    return err;
}




/** \brief Finds the last element of the list
\param list - the list
\return a pointer to the last element or NULL if list is empty
*/
static proc_t *last_in_list(proc_t *list)
{
    proc_t *prev;
    for(prev = list; list != NULL; list = list->next) {
        prev = list;
    }
    return prev;
}

/**
\brief Adds the whole list2 in front of list1
\param target - list1
\param add - list2
\return a pointer to the beginning of the combined list
*/
proc_t *proc_merge(proc_t *target, proc_t *add)
{
    proc_t *end = last_in_list(add);
    if(end == NULL) {
        return target; //no change
    }
    else {
        assert(end->next == NULL);
        end->next = target;
        return add;
    }
}

static void link_keyconf(proc_t *keyconf[], confload_t *confload)
{
    int i;
    proc_t *prev = NULL;

    if(keyconf != NULL) {
        for(i=CONF_NAMEENTRY; i<NELEM(confdata); i++) { //from 1! we skip common proc!
            if(keyconf[i] != NULL) {
                //we've got something...
                prev = proc_merge(prev, keyconf[i]);
            }
        }
        confload->common = keyconf[CONF_RESERVEDENTRY];
    }
    else {
        confload->common = NULL;
    }

    confload->specific = prev;
    //confload->upcount = 0;
}


static int snob_conf_internal(const char *fname, procdata_t *procdata, proc_t *keyconf[])
{
    int err;
    dict_t *dict;
    int i;
    ulong l = 0;

    if(procdata->nested >= SNOB_MAXNESTED) {
        return snob_seterr(SNOBERR_MAXNESTED, procdata, fname, 0, 0);
    }

    procdata->nested++;

    err = file2dict(&dict, fname, 0); //lines as separate strings
    for(l=0; err == SNOBERR_OK && l<dict->wcount; l++) {
		size_t len =strlen(dict->w[l].word);
		for(i=0; i<NELEM(confdata) && err == SNOBERR_OK; i++) {
            if(confdata[i].keylen <= len && memcmp(confdata[i].keyname, dict->w[l].word, confdata[i].keylen) == 0) {
                if(err == SNOBERR_OK) {
                    err = confdata[i].parse(dict, l, keyconf, i, procdata);
                }
            }
        }
    }
    dict_destroy(dict);
    if(err != SNOBERR_OK) {
        err = snob_seterr(err, procdata, fname, 0, 0);
    }
    assert(procdata->nested > 0);
    procdata->nested--;
    return err;
}


//Reads and interprets a conf file
int snob_conf(const char *fname, procdata_t *procdata)
{
    proc_t *keyconf[NELEM(confdata)];
    int i;
    int err;

    for(i=0; i<NELEM(confdata); i++) {
        keyconf[i] = NULL;
    }

    err = snob_conf_internal(fname, procdata, keyconf);
    if(err == SNOBERR_OK) {
        /* link the returned keyconf without 0th element (common)
           so that the names come last to match
        */
        link_keyconf(keyconf, &procdata->conf);
    }
    else {
        link_keyconf(NULL, &procdata->conf); //just init
    }

    return err;
}


