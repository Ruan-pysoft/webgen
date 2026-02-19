#pragma once

#include <stdio.h>
#include <unistd.h>
#define NOB_STRIP_PREFIX
#include "nob.h/nob.h"

FILE *OUTFILE;

/*void ping() {
	const size_t max_dir_len = 16 * 1024;
	char dir_buf[max_dir_len];
	const char *curr_dir = getcwd(dir_buf, max_dir_len);
	if (curr_dir == NULL) {
		nob_log(ERROR, "Failed fetching current working directory!");
		exit(1);
	}
	nob_log(INFO, "Currently at %s", curr_dir);
	nob_log(INFO, "Site dir: "SITE_DIR);
	nob_log(INFO, "Path to site dir: ../"SITE_DIR);
}*/
void create_site_dir(const char *dir) {
	const size_t mark = temp_save();

	dir = temp_sprintf(SITE_DIR"/%s", dir);
	mkdir_if_not_exists(dir);

	temp_rewind(mark);
}
FILE *create_site_file(const char *fname) {
	const size_t mark = temp_save();

	const char *fpath = temp_sprintf(SITE_DIR"/%s", fname);
	FILE *f = fopen(fpath, "w");

	temp_rewind(mark);

	return f;
}
FILE *open_working_file(const char *fname) {
	const size_t mark = temp_save();

	const char *fpath = temp_sprintf(WORKING_DIR"/%s", fname);
	FILE *f = fopen(fpath, "r");

	temp_rewind(mark);

	return f;
}
