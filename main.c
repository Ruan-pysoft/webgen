#define NOBDEF static
#define NOB_IMPLEMENTATION
#define NOB_STRIP_PREFIX
#include "nob.h/nob.h"

static void do_for_file(const char *dir, const char *prefix, void (*cb)(File_Type type, const char *file, const char *path));
static bool process_templated_file(const char *filename, String_Builder *templated, String_Builder *sb, bool start_ignored);

static struct Fragments {
	const char **items;
	int count;
	int capacity;
} fragments = {0};

static void process_fragment(File_Type type, const char *file, const char *path);
static void process_page(File_Type type, const char *file, const char *path);
static void process_static(File_Type type, const char *file, const char *path);

const char *working_dir = ".";
const char *working_dir_def;
const char *build_dir = "build/";
const char *site_dir;
const char *fragments_dir;
const char *pages_dir;
const char *static_dir;
const char *site_dir_def;

static bool clean() {
	Cmd cmd = {0};

	cmd_append(&cmd, "rm", "-rf", build_dir);
	if (!cmd_run(&cmd)) return false;

	cmd_append(&cmd, "rm", "-rf", site_dir);
	if (!cmd_run(&cmd)) return false;

	return true;
}

static bool build() {
	mkdir_if_not_exists(build_dir);
	mkdir_if_not_exists(site_dir);

	do_for_file(fragments_dir, NULL, process_fragment);
	do_for_file(pages_dir, NULL, process_page);
	do_for_file(static_dir, NULL, process_static);

	return true;
}

int main(int argc, char **argv) {
	GO_REBUILD_URSELF(argc, argv);

	for (int i = 1; i < argc; ++i) {
		if (strcmp(argv[i], "clean") == 0) {
			if (!clean()) return 1;
			return 0;
		}

		if (strcmp(argv[i], "--dir") == 0 || strcmp(argv[i], "-d") == 0) {
			assert(i != argc-1);
			working_dir = argv[i+1];
			++i;
		}
	}

	working_dir_def = temp_sprintf("-DWORKING_DIR=\"../%s\"", working_dir);
	site_dir = temp_sprintf("%s/site/", working_dir);
	site_dir_def = temp_sprintf("-DSITE_DIR=\"../%s\"", site_dir);
	fragments_dir = temp_sprintf("%s/fragments/", working_dir);
	pages_dir = temp_sprintf("%s/pages/", working_dir);
	static_dir = temp_sprintf("%s/static/", working_dir);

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

typedef struct FilePos {
	size_t idx;
	size_t line;
	size_t col;
} FilePos;
#define sb_atend(sb, pos) ((pos).idx >= (sb).count)
#define sb_at(sb, pos) (sb).items[(pos).idx]
#define sb_matches(sb, pos, what) (strcmp(&sb_at(sb, pos), what) == 0)
#define sb_nmatches(sb, pos, what, len) (strncmp(&sb_at(sb, pos), what, len) == 0)
#define sb_adv(sb, pos) do { \
		if (sb_at(sb, *(pos)) == '\n') { \
			++(pos)->line; \
			(pos)->col = 1; \
		} \
		++(pos)->idx; \
	} while (0)
#define sb_advn(sb, pos, n) do { \
		for (int i = 0; i < n; ++i) sb_adv(sb, pos); \
	} while (0)
#define sb_seek_to(sb, pos, str) do { \
		while (!sb_atend(sb, *(pos)) && !sb_nmatches(sb, *(pos), str, strlen(str))) { \
			sb_adv(sb, pos); \
		} \
	} while (0)
#define sb_nseek_to(sb, pos, str, len) do { \
		while (!sb_atend(sb, *(pos)) && !sb_nmatches(sb, *(pos), str, len)) { \
			sb_adv(sb, pos); \
		} \
	} while (0)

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
	FilePos begin;
	FilePos end;
} TemplatedSection;
#define template_error(pos, msg) do { \
		nob_log(ERROR, "@ %lu:%lu: " msg, (pos).line, (pos).col); \
	} while (0)
#define template_errorf(pos, msg, ...) do { \
		nob_log(ERROR, "@ %lu:%lu: " msg, (pos).line, (pos).col, __VA_ARGS__); \
	} while (0)
static TemplatedSection get_templated_section(String_Builder *from, FilePos begin) {
	if (sb_atend(*from, begin)) return (TemplatedSection) {
		.type = TST_EOF,
		.begin = begin,
		.end = begin,
	};

	TemplatedSection res = {
		.type = TST_PLAIN,
		.begin = begin,
		.end = begin,
	};

	if (sb_nmatches(*from, begin, "${", 2)) {
		res.type = TST_STMT;

		sb_nseek_to(*from, &res.end, "}$", 2);
		if (sb_atend(*from, res.end)) {
			template_error(begin, "In templated ${statement}$: Unterminated template section");
			res.type = TST_INVALID;
			return res;
		}
		sb_advn(*from, &res.end, 2);

		return res;
	} else if (sb_nmatches(*from, begin, "$[", 2)) {
		res.type = TST_DIRECTIVE;

		sb_nseek_to(*from, &res.end, "]$", 2);
		if (sb_atend(*from, res.end)) {
			template_error(begin, "In templated $[directive]$: Unterminated template section");
			res.type = TST_INVALID;
			return res;
		}
		sb_advn(*from, &res.end, 2);

		return res;
	} else if (sb_nmatches(*from, begin, "$(", 2)) {
		res.type = TST_EXPR;

		sb_nseek_to(*from, &res.end, ")$", 2);
		if (sb_atend(*from, res.end)) {
			template_error(begin, "In templated $(expression)$: Unterminated template section");
			res.type = TST_INVALID;
			return res;
		}
		sb_advn(*from, &res.end, 2);

		return res;
	} else if (sb_nmatches(*from, begin, "$\"", 2)) {
		res.type = TST_STRING;

		sb_seek_to(*from, &res.end, "\"$");
		if (sb_atend(*from, res.end)) {
			template_error(begin, "In templated $\"string\"$: Unterminated template section");
			res.type = TST_INVALID;
			return res;
		}
		sb_advn(*from, &res.end, 2);

		return res;
	} else if (sb_nmatches(*from, begin, "$$", 2)) {
		res.type = TST_LITERAL_DOLLAR;
		sb_advn(*from, &res.end, 2);

		return res;
	} else {
		while (
			!sb_atend(*from, res.end)
			&& !sb_nmatches(*from, res.end, "${", 2)
			&& !sb_nmatches(*from, res.end, "$[", 2)
			&& !sb_nmatches(*from, res.end, "$(", 2)
			&& !sb_nmatches(*from, res.end, "$$", 2)
		) {
			sb_adv(*from, &res.end);
		}

		return res;
	}
}
static bool process_templated_file(const char *filename, String_Builder *templated, String_Builder *sb, bool start_ignored) {
	FilePos at = {
		.line = 1,
		.col = 1,
		.idx = 0,
	};
	size_t prev_start = 0;

	String_Builder sfile = {0};
	sb_append_cstr(&sfile, "\"");
	escape_into(filename, strlen(filename), &sfile);
	sb_append_cstr(&sfile, "\"");

	bool ignore = start_ignored;

	while (!sb_atend(*templated, at)) {
		const TemplatedSection section = get_templated_section(templated, at);
		at = section.end;
		if (section.type != TST_LITERAL_DOLLAR && !sb_atend(*templated, at) && sb_at(*templated, at) == '\n') {
			sb_adv(*templated, &at);
		}

		if (
			(sb->count < 2
			|| sb->items[sb->count-2] == ';'
			|| sb->items[sb->count-2] == '{'
			|| sb->items[sb->count-2] == '}'
			|| sb->count == 0 || sb->items[prev_start] == '#')
			&& section.type != TST_DIRECTIVE
			&& section.type != TST_EOF
			&& section.type != TST_INVALID
			&& !(section.type == TST_PLAIN && ignore)
		) {
			// only insert line directives after a completed statement,
			// not in the middle of statements
			sb_appendf(
				sb, "#line %lu %.*s\n",
				section.begin.line,
				(int)sfile.count, sfile.items
			);
		}
		if (section.type != TST_PLAIN || !ignore) prev_start = section.begin.idx;
		switch (section.type) {
			case TST_PLAIN: if (!ignore) {
				sb_append_cstr(sb, "fputs(\"");
				escape_into(
					&sb_at(*templated, section.begin),
					section.end.idx - section.begin.idx, sb
				);
				sb_append_cstr(sb, "\", OUTFILE);\n");
			} break;
			case TST_STMT: {
				const size_t begin = section.begin.idx + 2;
				const size_t end = section.end.idx - 2;
				assert(begin <= end);
				sb_appendf(
					sb, "%.*s\n",
					(int)(end - begin),
					&templated->items[begin]
				);
			} break;
			case TST_EXPR: {
				const size_t begin = section.begin.idx + 2;
				const size_t end = section.end.idx - 2;
				assert(begin <= end);
				sb_appendf(
					sb, "fprintf(OUTFILE, %.*s);\n",
					(int)(end - begin),
					&templated->items[begin]
				);
			} break;
			case TST_DIRECTIVE: {
				size_t begin = section.begin.idx + 2;
				size_t end = section.end.idx - 2;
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
				const size_t begin = section.begin.idx + 2;
				const size_t end = section.end.idx - 2;
				assert(begin <= end);

				sb_append_cstr(sb, "\"");
				escape_into(
					&templated->items[begin],
					end - begin, sb
				);
				sb_append_cstr(sb, "\"");
			} break;
			case TST_LITERAL_DOLLAR: {
				sb_append_cstr(sb, "fputc('$', OUTFILE);\n");
			} break;
			case TST_EOF: {
				at.idx = templated->count;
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
			if (!process_templated_file(path, &inp, &out, true)) exit(1);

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

	const char *outfile = temp_sprintf("%s%s", site_dir, file);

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
			sb_append_cstr(&out, "    OUTFILE = stdout;\n");
			if (!process_templated_file(path, &inp, &out, false)) exit(1);
			sb_append_cstr(&out, "}\n");

			char *cfile = temp_sprintf("build/page-%s.c", file);
			for (size_t i = strlen("build/"); cfile[i] != 0; ++i) {
				if (cfile[i] == '/') cfile[i] = '-';
			}

			sb_append_cstr(&out, "#define NOB_IMPLEMENTATION\n");
			sb_append_cstr(&out, "#include \"../nob.h/nob.h\"");

			nob_write_entire_file(cfile, out.items, out.count);

			nob_log(INFO, "CHANGING DIRECTORY");
			if (chdir("build/") != 0) exit(1);
			nob_log(INFO, "CHANGED DIRECTORY");

			cfile = &cfile[strlen("build/")];
			outfile = temp_sprintf("../%s", outfile);

			nob_log(INFO, "cfile: %s ; outfile: %s", cfile, outfile);

			Cmd cmd = {0};
			cmd_append(&cmd, "tcc", site_dir_def, working_dir_def, "-run", "-Wall", "-Wextra", cfile);
			if (!cmd_run(
				&cmd,
				.stdout_path = outfile
			)) exit(1);

			if (chdir("../") != 0) exit(1);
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

	const char *outfile = temp_sprintf("%s%s", site_dir, file);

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
