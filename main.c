#define NOBDEF static
#define NOB_IMPLEMENTATION
#define NOB_STRIP_PREFIX
#include "nob.h/nob.h"

static void do_for_file(const char *dir, const char *prefix, void (*cb)(File_Type type, const char *file, const char *path));
static bool process_templated_file(String_Builder *templated, String_Builder *sb, bool start_ignored);

static struct Fragments {
	const char **items;
	int count;
	int capacity;
} fragments = {0};

static void process_fragment(File_Type type, const char *file, const char *path);
static void process_page(File_Type type, const char *file, const char *path);
static void process_static(File_Type type, const char *file, const char *path);

static bool clean() {
	Cmd cmd = {0};

	cmd_append(&cmd, "rm", "-rf", "build/");
	if (!cmd_run(&cmd)) return false;

	cmd_append(&cmd, "rm", "-rf", "site/");
	if (!cmd_run(&cmd)) return false;

	return true;
}

static bool build() {
	mkdir_if_not_exists("build/");
	mkdir_if_not_exists("site/");

	do_for_file("fragments/", NULL, process_fragment);
	do_for_file("pages/", NULL, process_page);
	do_for_file("static/", NULL, process_static);

	return true;
}

int main(int argc, char **argv) {
	GO_REBUILD_URSELF(argc, argv);

	for (int i = 1; i < argc; ++i) {
		if (strcmp(argv[i], "clean") == 0) {
			if (!clean()) return 1;
			return 0;
		}
	}

	if (!clean()) return 1;
	if (!build()) return 1;
}

static void do_for_file(const char *dir, const char *prefix, void (*cb)(File_Type type, const char *file, const char *path)) {
	File_Paths files = {0};
	const size_t mark = temp_save();

	read_entire_dir(dir, &files);
	da_foreach(const char *, it, &files) {
		const char *file = *it;
		if (strcmp(file, ".") == 0 || strcmp(file, "..") == 0) {
			continue;
		}
		const char *path = temp_sprintf("%s/%s", dir, file);
		if (prefix) {
			file = temp_sprintf("%s/%s", prefix, file);
		}

		cb(get_file_type(path), file, path);
	}

	temp_rewind(mark);
}

void escape_into(const char *str, size_t len, String_Builder *sb);
typedef struct TemplatedSection {
	enum Type {
		TST_PLAIN,
		TST_STMT,
		TST_EXPR,
		TST_DIRECTIVE,
		TST_STRING,
		TST_LITERAL_DOLLAR,
		TST_EOF,
		TST_INVALID = -1,
	} type;
	size_t begin;
	size_t end;
} TemplatedSection;
static TemplatedSection get_templated_section(String_Builder *from, size_t begin) {
	if (begin >= from->count) return (TemplatedSection) {
		.type = TST_EOF,
		.begin = begin,
		.end = begin,
	};

	TemplatedSection res = {
		.type = TST_PLAIN,
		.begin = begin,
		.end = begin,
	};

	if (strncmp(&from->items[begin], "${", 2) == 0) {
		res.type = TST_STMT;

		while (res.end < from->count && strncmp(&from->items[res.end], "}$", 2) != 0) {
			++res.end;
		}
		if (res.end >= from->count) {
			size_t line = 1;
			size_t line_start = 0;

			size_t idx = 0;
			while (idx < begin) {
				if (from->items[idx++] == '\n') {
					++line;
					line_start = idx;
				}
			}

			nob_log(ERROR, "In templated statement: Unterminated template section starting at %lu:%lu!", line, begin - line_start);
			res.type = TST_INVALID;
			return res;
		}
		res.end += 2;

		return res;
	} else if (strncmp(&from->items[begin], "$[", 2) == 0) {
		res.type = TST_DIRECTIVE;

		while (res.end < from->count && strncmp(&from->items[res.end], "]$", 2) != 0) {
			++res.end;
		}
		if (res.end >= from->count) {
			size_t line = 1;
			size_t line_start = 0;

			size_t idx = 0;
			while (idx < begin) {
				if (from->items[idx++] == '\n') {
					++line;
					line_start = idx;
				}
			}

			nob_log(ERROR, "In templated statement: Unterminated template section starting at %lu:%lu!", line, begin - line_start);
			res.type = TST_INVALID;
			return res;
		}
		res.end += 2;

		return res;
	} else if (strncmp(&from->items[begin], "$(", 2) == 0) {
		res.type = TST_EXPR;

		while (res.end < from->count && strncmp(&from->items[res.end], ")$", 2) != 0) {
			++res.end;
		}
		if (res.end >= from->count) {
			size_t line = 1;
			size_t line_start = 0;

			size_t idx = 0;
			while (idx < begin) {
				if (from->items[idx++] == '\n') {
					++line;
					line_start = idx;
				}
			}

			nob_log(ERROR, "In templated statement: Unterminated template section starting at %lu:%lu!", line, begin - line_start);
			res.type = TST_INVALID;
			return res;
		}
		res.end += 2;

		return res;
	} else if (strncmp(&from->items[begin], "$\"", 2) == 0) {
		res.type = TST_STRING;

		while (res.end < from->count && strncmp(&from->items[res.end], "\"$", 2) != 0) {
			++res.end;
		}
		if (res.end >= from->count) {
			size_t line = 1;
			size_t line_start = 0;

			size_t idx = 0;
			while (idx < begin) {
				if (from->items[idx++] == '\n') {
					++line;
					line_start = idx;
				}
			}

			nob_log(ERROR, "In templated statement: Unterminated template section starting at %lu:%lu!", line, begin - line_start);
			res.type = TST_INVALID;
			return res;
		}
		res.end += 2;

		return res;
	} else if (strncmp(&from->items[begin], "$$", 2) == 0) {
		res.type = TST_LITERAL_DOLLAR;
		res.end += 2;

		return res;
	} else {
		while (
			res.end < from->count
			&& strncmp(&from->items[res.end], "${", 2) != 0
			&& strncmp(&from->items[res.end], "$[", 2) != 0
			&& strncmp(&from->items[res.end], "$(", 2) != 0
			&& strncmp(&from->items[res.end], "$$", 2) != 0
		) {
			++res.end;
		}

		return res;
	}
}
static bool process_templated_file(String_Builder *templated, String_Builder *sb, bool start_ignored) {
	size_t idx = 0;

	bool ignore = start_ignored;

	while (idx < templated->count) {
		const TemplatedSection section = get_templated_section(templated, idx);
		idx = section.end;
		if (idx < templated->count && templated->items[idx] == '\n') ++idx;

		switch (section.type) {
			case TST_PLAIN: if (!ignore) {
				sb_append_cstr(sb, "fputs(\"");
				escape_into(
					&templated->items[section.begin],
					section.end - section.begin, sb
				);
				sb_append_cstr(sb, "\", stdout);\n");
			} break;
			case TST_STMT: {
				const size_t begin = section.begin + 2;
				const size_t end = section.end - 2;
				assert(begin <= end);
				sb_appendf(
					sb, "%.*s\n",
					(int)(end - begin),
					&templated->items[begin]
				);
			} break;
			case TST_EXPR: {
				const size_t begin = section.begin + 2;
				const size_t end = section.end - 2;
				assert(begin <= end);
				sb_appendf(
					sb, "printf(%.*s);\n",
					(int)(end - begin),
					&templated->items[begin]
				);
			} break;
			case TST_DIRECTIVE: {
				size_t begin = section.begin + 2;
				size_t end = section.end - 2;
				assert(begin <= end);

				while (begin <= end && templated->items[begin] <= ' ') ++begin;
				while (begin <= end && templated->items[end] <= ' ') --end;

				if (strncmp(&templated->items[begin], "toggle_ignore", end-begin) == 0) {
					ignore = !ignore;
				} else {
					nob_log(
						ERROR,
						"Unrecognised directive $[%.*s]$",
						(int)(end-begin),
						&templated->items[begin]
					);
				}
			} break;
			case TST_STRING: {
				const size_t begin = section.begin + 2;
				const size_t end = section.end - 2;
				assert(begin <= end);

				sb_append_cstr(sb, "\"");
				escape_into(
					&templated->items[begin],
					end - begin, sb
				);
				sb_append_cstr(sb, "\"");
			} break;
			case TST_LITERAL_DOLLAR: {
				sb_append_cstr(sb, "putchar('$');\n");
			} break;
			case TST_EOF: {
				idx = templated->count;
			} break;
			case TST_INVALID: {
				return false;
			} break;
		}
	}

	return true;
}

void escape_char_into(char ch, String_Builder *sb) {
	switch (ch) {
		case '\n': {
			sb_append_cstr(sb, "\\n");
		} break;
		case '\\': {
			sb_append_cstr(sb, "\\\\");
		} break;
		case '\r': {
			sb_append_cstr(sb, "\\r");
		} break;
		case '"': {
			sb_append_cstr(sb, "\\\"");
		} break;
		case '\'': {
			sb_append_cstr(sb, "\\'");
		} break;
		case '\a': {
			sb_append_cstr(sb, "\\a");
		} break;
		case '\b': {
			sb_append_cstr(sb, "\\b");
		} break;
		case '\f': {
			sb_append_cstr(sb, "\\f");
		} break;
		case '\t': {
			sb_append_cstr(sb, "\\t");
		} break;
		case '\v': {
			sb_append_cstr(sb, "\\v");
		} break;
		case '?': {
			sb_append_cstr(sb, "\\?");
		} break;
		case '\0': {
			sb_append_cstr(sb, "\\0");
		} break;
		default: {
			da_append(sb, ch);
		} break;
	}
}
void escape_into(const char *str, size_t len, String_Builder *sb) {
	for (size_t i = 0; i < len; ++i) {
		escape_char_into(str[i], sb);
	}
}

static void process_fragment(File_Type type, const char *file, const char *path) {
	const size_t mark = temp_save();

	switch (type) {
		case FILE_REGULAR: {
			nob_log(INFO, "FRAGMENT FILE: %s", file);

			String_Builder inp = {0};
			String_Builder out = {0};

			read_entire_file(path, &inp);

			sb_append_cstr(&out, "#pragma once\n");
			sb_append_cstr(&out, "#define NOB_STRIP_PREFIX\n");
			sb_append_cstr(&out, "#include \"../nob.h/nob.h\"\n");
			sb_append_cstr(&out, "#include \"../page_util.h\"\n");
			if (!process_templated_file(&inp, &out, true)) exit(1);

			write_entire_file(temp_sprintf("build/%s", file), out.items, out.count);

			da_append(&fragments, strdup(file));
		} break;
		case FILE_DIRECTORY: {
			nob_log(INFO, "FRAGMENT DIR:  %s", file);
		} break;
		case FILE_SYMLINK: {
			nob_log(INFO, "FRAGMENT LINK: %s", file);
		} break;
		case FILE_OTHER: {
			nob_log(INFO, "FRAGMENT ???:  %s", file);
		} break;
	}

	temp_rewind(mark);
}

static void process_page(File_Type type, const char *file, const char *path) {
	const size_t mark = temp_save();

	const char *outfile = temp_sprintf("site/%s", file);

	switch (type) {
		case FILE_REGULAR: {
			nob_log(INFO, "PAGE FILE: %s", file);

			String_Builder inp = {0};
			String_Builder out = {0};

			read_entire_file(path, &inp);

			sb_append_cstr(&out, "#define NOB_NO_ECHO\n");
			sb_append_cstr(&out, "#define NOBDEF static\n");

			nob_da_foreach(const char *, it, &fragments) {
				sb_append_cstr(&out, "#include \"");
				sb_append_cstr(&out, *it);
				sb_append_cstr(&out, "\"\n");
			}
			sb_append_cstr(&out, "int main(int argc, char **argv) {\n");
			if (!process_templated_file(&inp, &out, false)) exit(1);
			sb_append_cstr(&out, "}\n");

			char *cfile = temp_sprintf("build/page-%s.c", file);
			for (size_t i = 10; cfile[i] != 0; ++i) {
				if (cfile[i] == '/') cfile[i] = '-';
			}

			sb_append_cstr(&out, "#define NOB_IMPLEMENTATION\n");
			sb_append_cstr(&out, "#include \"../nob.h/nob.h\"");

			nob_write_entire_file(cfile, out.items, out.count);

			Cmd cmd = {0};
			cmd_append(&cmd, "tcc", "-run", "-Wall", "-Wextra", "-I.", "-Ibuild/", "-Inob.h/", cfile);
			if (!cmd_run(
				&cmd,
				.stdout_path = outfile
			)) exit(1);
		} break;
		case FILE_DIRECTORY: {
			nob_log(INFO, "PAGE DIR:  %s", file);

			if (!mkdir_if_not_exists(outfile)) exit(1);
			do_for_file(path, file, process_page);
		} break;
		case FILE_SYMLINK: {
			nob_log(INFO, "PAGE LINK: %s", file);
		} break;
		case FILE_OTHER: {
			nob_log(INFO, "PAGE ???:  %s", file);
		} break;
	}

	temp_rewind(mark);
}

static void process_static(File_Type type, const char *file, const char *path) {
	const size_t mark = temp_save();

	const char *outfile = temp_sprintf("site/%s", file);

	switch (type) {
		case FILE_REGULAR: {
			nob_log(INFO, "STATIC FILE: %s", file);

			if (!copy_file(path, outfile)) exit(1);
		} break;
		case FILE_DIRECTORY: {
			nob_log(INFO, "STATIC DIR : %s", file);

			if (!mkdir_if_not_exists(outfile)) exit(1);
			do_for_file(path, file, process_static);
		} break;
		case FILE_SYMLINK: {
			nob_log(INFO, "STATIC LINK: %s", file);
		} break;
		case FILE_OTHER: {
			nob_log(INFO, "STATIC ??? : %s", file);
		} break;
	}

	temp_rewind(mark);
}
