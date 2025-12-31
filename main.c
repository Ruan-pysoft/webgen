#define NOBDEF static
#define NOB_IMPLEMENTATION
#define NOB_STRIP_PREFIX
#include "nob.h/nob.h"

static void do_for_file(const char *dir, void (*cb)(File_Type type, const char *file, const char *path));
static bool process_templated_file(String_Builder *templated, String_Builder *sb, bool start_ignored);

static struct Fragments {
	const char **items;
	int count;
	int capacity;
} fragments = {0};

static void process_fragment(File_Type type, const char *file, const char *path);
static void process_page(File_Type type, const char *file, const char *path);

int main(int argc, char **argv) {
	GO_REBUILD_URSELF(argc, argv);

	Cmd cmd = {0};

	cmd_append(&cmd, "rm", "-rf", "build/");
	if (!cmd_run(&cmd)) return 1;
	mkdir_if_not_exists("build/");

	cmd_append(&cmd, "rm", "-rf", "site/");
	if (!cmd_run(&cmd)) return 1;
	mkdir_if_not_exists("site/");

	do_for_file("fragments/", process_fragment);
	do_for_file("pages/", process_page);
}

static void do_for_file(const char *dir, void (*cb)(File_Type type, const char *file, const char *path)) {
	File_Paths files = {0};
	const size_t mark = temp_save();

	read_entire_dir(dir, &files);
	da_foreach(const char *, it, &files) {
		const char *file = *it;
		if (strcmp(file, ".") == 0 || strcmp(file, "..") == 0) {
			continue;
		}
		const char *path = temp_sprintf("%s/%s", dir, file);

		cb(get_file_type(path), file, path);
	}

	temp_rewind(mark);
}

void escape_into(const char *str, size_t len, String_Builder *sb);
static bool process_templated_file(String_Builder *templated, String_Builder *sb, bool start_ignored) {
	size_t begin = 0;

	bool ignore = start_ignored;

	while (begin < templated->count) {
		size_t end = begin;
		while (end < templated->count && strncmp(&templated->items[end], "${", 2) != 0) {
			if (strncmp(&templated->items[end], "%[toggle_ignore]%", 17) == 0) {
				break;
			}

			++end;
		}
		if (!ignore) {
			sb_append_cstr(sb, "fputs(\"");
			escape_into(&templated->items[begin], end - begin, sb);
			sb_append_cstr(sb, "\", stdout);\n");
		}
		if (strncmp(&templated->items[end], "%[toggle_ignore]%", 17) == 0) {
			ignore = !ignore;
			begin = end + 17;
			if (begin < templated->count && templated->items[begin] == '\n') ++begin;
			continue;
		} else {
			begin = end + 2;
		}

		if (begin >= templated->count) break;

		end = begin;
		while (end < templated->count && strncmp(&templated->items[end], "}$", 2) != 0) {
			++end;
		}
		if (end >= templated->count) {
			nob_log(ERROR, "Unterminated template section starting at position %lu!", begin);
			return false;
		}
		sb_appendf(sb, "%.*s\n", (int)(end - begin), &templated->items[begin]);
		begin = end + 2;
		if (begin < templated->count && templated->items[begin] == '\n') ++begin;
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

			const char *cfile = temp_sprintf("build/page-%s.c", file);

			sb_append_cstr(&out, "#define NOB_IMPLEMENTATION\n");
			sb_append_cstr(&out, "#include \"../nob.h/nob.h\"");

			nob_write_entire_file(cfile, out.items, out.count);

			Cmd cmd = {0};
			cmd_append(&cmd, "tcc", "-run", "-Wall", "-Wextra", "-I.", "-Ibuild/", "-Inob.h/", cfile);
			if (!cmd_run(
				&cmd,
				.stdout_path = temp_sprintf("site/%s", file)
			)) exit(1);
		} break;
		case FILE_DIRECTORY: {
			nob_log(INFO, "PAGE DIR:  %s", file);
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
