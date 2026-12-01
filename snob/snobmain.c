#include <stdlib.h>
#include <assert.h>
#include "snob.h"
#include "snobpriv.h"

unsigned snob_flags = 0;

	snob_t snob;
#define OPTION_PRESERVE_LINES "--preserve-lines"

int main(int argc, char *argv[])
{
    procdata_t *procdata = NULL;
    int err = SNOBERR_OK;

    printf("Snob 1.2 Copyright (c) 2004-2026 MacroExpressions\n");

    if(argc < 3 || argc > 4) {
		err = SNOBERR_BADCONF;
	}

    if(err == SNOBERR_OK) {
		if(argc == 4) {
			if(strcmp(argv[3], OPTION_PRESERVE_LINES) == 0) {
				snob_flags |= FLAG_PRESERVE_LINES;
			}
			else {
				err = SNOBERR_BADCONF;
			}
		}
	}

	if(err != SNOBERR_OK) {
		fprintf(stderr, "Usage: snob <src_dir> <dst_dir> [" OPTION_PRESERVE_LINES "]\n");
		exit(-1);
	}

    err = snob_init(&snob, argv[1]);
    
    if(err == SNOBERR_OK) {
        procdata = procdata_init(&snob);
        if(procdata == NULL) {
            err = SNOBERR_NOMEM;
        }
    }
    if(snob_isfile(argv[2])) {
        err = SNOBERR_BADDIR; //early check on the destination directory
    }

    if(err == SNOBERR_OK) {
        err = snob_learn(&snob.root, procdata);
    }

    if(err == SNOBERR_OK) {
        err = snob_APIlearn(&snob.root, procdata);
    }

    if(err == SNOBERR_OK) {
        procdata->fdst = filespec_init(argv[2]);
        if(procdata->fdst == NULL) {
            err = SNOBERR_NOMEM;
        }
    }

    if(err == SNOBERR_OK) {
        err = snob_obf(&snob.root, procdata);
    }

    if(err == SNOBERR_OK) {
        err = snob_map(procdata);
    }

    //report the error info (or success)
    snob_error(err, procdata);

	/* Cleaup omitted
	The operating system will reclaim the process's address space.
	And ChatGPT sez: Indeed, the current teardown is already incomplete:
	procdata_delete() doesn't free procdata itself,
	proclist_delete() doesn't free the proc_t nodes, 
	and extinfolist_delete() doesn't free the list nodes.
    procdata_delete(procdata);
    snob_delete(&snob);
	*/
	return err;
}
