/* Configuration retrieval per file extension */
#include <stdlib.h>
#include <stdarg.h>
#include <assert.h>
#include "snob.h"
#include "snobpriv.h"

struct log0_t {
    int event;
    const char *format;
    const char *(*func)(const procdata_t *procdata);
};
struct log1_t {
    int event;
    const char *format;
    const char *(*func0)(const procdata_t *procdata);
    const char *(*func1)(const procdata_t *procdata);
};

static const char *srcdir(const procdata_t *procdata)
{
    return filespec_str(procdata->fsrc);
}
static const char *dstdir(const procdata_t *procdata)
{
    return filespec_str(procdata->fdst);
}
static const char *basename(const procdata_t *procdata)
{
    return procdata->basename;
}
static const char *stackdir(const procdata_t *procdata)
{
    return strlist_str(procdata->dirstack);
}
static const char *dummy(const procdata_t *procdata)
{
	(void)procdata;
    return "";
}

static const struct log0_t logdata0[] = {
    {SNOBEVENT_CONFLEARN_START, "Looking for configuration files under \"%s\"\n", srcdir},
    {SNOBEVENT_CONFLEARN_FINISH, "Done looking for configuration files%s\n", dummy},
    {SNOBEVENT_APILEARN_START, "Looking for API specs under \"%s\"\n", srcdir},
    {SNOBEVENT_APILEARN_FINISH, "Done looking for API specs%s\n", dummy},
    {SNOBEVENT_DIR_ENTER, "Entering directory \"%s\"\n", srcdir},
    {SNOBEVENT_DIR_LEAVE, "Leaving directory \"%s\"\n", srcdir},
    {SNOBEVENT_OBFUSCATE_FINISH, "End processing the project%s\n", dummy},
    {SNOBEVENT_SKIPFILE, "    %s -- skipping\n", basename},
    {SNOBEVENT_CONF_NOTFOUND, " No configuration file %s found\n", basename},
    {SNOBEVENT_FINDCONF, "Searching configuration for the extension %s\n", basename},
    {SNOBEVENT_APIFILE, " Marking %s copy-only\n", basename},
    {SNOBEVENT_MAPFILE, "Writing obfuscation map to %s\n", dstdir},
    {SNOBEVENT_RESERVED_WORDS, " Found reserved words list %s\n", basename},
};

static const struct log1_t logdata1[] = {
    {SNOBEVENT_OBFUSCATE_START, "Processing project \"%s\" to \"%s\"\n", srcdir, dstdir},
    {SNOBEVENT_COPYFILE, "    %s --> %s (copy)\n", basename, dstdir},
    {SNOBEVENT_PROCESSFILE, "    %s --> %s (process)\n", basename, dstdir},
    {SNOBEVENT_CONF_FOUND, " Found configuration %s in %s\n", basename, stackdir},
};

void snob_log0(const procdata_t *procdata, int event)
{
    int i;
    for(i = 0; i < NELEM(logdata0); i++) {
        if(event == logdata0[i].event) {
            break;
        }
    }
    if(i < NELEM(logdata0)) {
        //event found
        fprintf(procdata->logf, logdata0[i].format, logdata0[i].func(procdata));
        return;
    }
    
    for(i = 0; i < NELEM(logdata1); i++) {
        if(event == logdata1[i].event) {
            break;
        }
    }
    if(i < NELEM(logdata1)) {
        //event found
        fprintf(procdata->logf, logdata1[i].format, logdata1[i].func0(procdata), logdata1[i].func1(procdata));
        return;
    }
}
