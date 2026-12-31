/*
 * fluxland - A Fluxbox-inspired Wayland compositor
 * Copyright (c) 2025 fluxland contributors
 * SPDX-License-Identifier: MIT
 * run_dialog.c - What fluxland-run (RunDialog, fbrun's place) needs of the
 * system: names to complete, and the commands run before
 */

#define _GNU_SOURCE
#include "run_dialog.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* --- Completion --- */

static int
compare_strings(const void *a, const void *b)
{
	return strcmp(*(char *const *)a, *(char *const *)b);
}

struct list {
	char **items;
	size_t count, capacity;
};

static void
list_add(struct list *list, const char *s)
{
	if (list->count == list->capacity) {
		size_t capacity = list->capacity ? list->capacity * 2 : 32;
		char **items = realloc(list->items, capacity * sizeof(char *));
		if (!items)
			return;
		list->items = items;
		list->capacity = capacity;
	}
	char *copy = strdup(s);
	if (copy)
		list->items[list->count++] = copy;
}

/* Sort, and drop the repeats (a program is on PATH more than once) */
static void
list_finish(struct list *list)
{
	if (list->count < 2)
		return;
	qsort(list->items, list->count, sizeof(char *), compare_strings);
	size_t out = 1;
	for (size_t i = 1; i < list->count; i++) {
		if (strcmp(list->items[i], list->items[out - 1]) == 0)
			free(list->items[i]);
		else
			list->items[out++] = list->items[i];
	}
	list->count = out;
}

static bool
is_executable_file(const char *path)
{
	struct stat st;
	return stat(path, &st) == 0 && S_ISREG(st.st_mode) &&
		access(path, X_OK) == 0;
}

static bool
is_directory(const char *path)
{
	struct stat st;
	return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

/* The programs on PATH that start with prefix */
static void
complete_program(const char *prefix, struct list *out)
{
	const char *path = getenv("PATH");
	if (!path)
		return;
	char *copy = strdup(path);
	if (!copy)
		return;
	size_t plen = strlen(prefix);
	char *save = NULL;
	for (char *dir = strtok_r(copy, ":", &save); dir;
	     dir = strtok_r(NULL, ":", &save)) {
		DIR *d = opendir(*dir ? dir : ".");
		if (!d)
			continue;
		struct dirent *e;
		while ((e = readdir(d))) {
			if (e->d_name[0] == '.' && prefix[0] != '.')
				continue;
			if (strncmp(e->d_name, prefix, plen) != 0)
				continue;
			char full[PATH_MAX];
			snprintf(full, sizeof(full), "%s/%s", dir, e->d_name);
			if (is_executable_file(full))
				list_add(out, e->d_name);
		}
		closedir(d);
	}
	free(copy);
}

/* Files and directories for a word with a path in it (or after the first
 * word): those that start with its last component */
static void
complete_path(const char *word, bool first_word, struct list *out)
{
	/* The directory as typed (kept in what is written), and as read */
	const char *slash = strrchr(word, '/');
	size_t dirlen = slash ? (size_t)(slash - word) + 1 : 0;
	const char *name = word + dirlen;

	char typed_dir[PATH_MAX], read_dir[PATH_MAX];
	snprintf(typed_dir, sizeof(typed_dir), "%.*s", (int)dirlen, word);
	if (typed_dir[0] == '~' && (typed_dir[1] == '/' || typed_dir[1] == 0)) {
		const char *home = getenv("HOME");
		if (!home)
			return;
		snprintf(read_dir, sizeof(read_dir), "%s%s", home,
			typed_dir + 1);
	} else {
		snprintf(read_dir, sizeof(read_dir), "%s",
			typed_dir[0] ? typed_dir : ".");
	}

	DIR *d = opendir(read_dir);
	if (!d)
		return;
	size_t nlen = strlen(name);
	struct dirent *e;
	while ((e = readdir(d))) {
		if (e->d_name[0] == '.' && name[0] != '.')
			continue;
		if (strncmp(e->d_name, name, nlen) != 0)
			continue;
		char full[PATH_MAX];
		if (snprintf(full, sizeof(full), "%s/%s", read_dir,
				e->d_name) >= (int)sizeof(full))
			continue;
		bool dir = is_directory(full);
		/* A program wants a program or a directory to look in */
		if (first_word && !dir && !is_executable_file(full))
			continue;
		char cand[PATH_MAX];
		if (snprintf(cand, sizeof(cand), "%s%s%s", typed_dir,
				e->d_name, dir ? "/" : "") >=
				(int)sizeof(cand))
			continue;
		list_add(out, cand);
	}
	closedir(d);
}

size_t
wm_run_candidates(const char *text, size_t cursor, char ***out,
	size_t *start)
{
	*out = NULL;
	size_t s = cursor;
	while (s > 0 && text[s - 1] != ' ' && text[s - 1] != '\t')
		s--;
	if (start)
		*start = s;
	char word[PATH_MAX];
	snprintf(word, sizeof(word), "%.*s", (int)(cursor - s), text + s);

	bool first = true;
	for (size_t i = 0; i < s; i++)
		if (text[i] != ' ' && text[i] != '\t')
			first = false;

	struct list list = { 0 };
	if (first && !strchr(word, '/') && word[0] != '~' && word[0])
		complete_program(word, &list);
	else if (word[0] || !first)
		complete_path(word, first, &list);
	list_finish(&list);
	*out = list.items;
	return list.count;
}

char *
wm_run_common_prefix(char **words, size_t n)
{
	if (n == 0)
		return strdup("");
	size_t len = strlen(words[0]);
	for (size_t i = 1; i < n; i++) {
		size_t k = 0;
		while (k < len && words[i][k] && words[i][k] == words[0][k])
			k++;
		len = k;
	}
	return strndup(words[0], len);
}

void
wm_run_free_list(char **list, size_t n)
{
	for (size_t i = 0; i < n; i++)
		free(list[i]);
	free(list);
}

/* --- History --- */

char *
wm_run_history_path(void)
{
	const char *state = getenv("XDG_STATE_HOME");
	const char *home = getenv("HOME");
	char *path = NULL;
	if (state && *state) {
		if (asprintf(&path, "%s/fluxland/run_history", state) < 0)
			path = NULL;
	} else if (home && *home) {
		if (asprintf(&path, "%s/.local/state/fluxland/run_history",
			     home) < 0)
			path = NULL;
	}
	return path;
}

void
wm_run_history_free(struct wm_run_history *history)
{
	wm_run_free_list(history->items, history->count);
	history->items = NULL;
	history->count = 0;
}

void
wm_run_history_add(struct wm_run_history *history, const char *command)
{
	if (!command || !*command)
		return;
	/* Where it was before, if it was, is no more */
	for (size_t i = 0; i < history->count; i++) {
		if (strcmp(history->items[i], command) == 0) {
			free(history->items[i]);
			memmove(&history->items[i], &history->items[i + 1],
				(history->count - i - 1) * sizeof(char *));
			history->count--;
			break;
		}
	}
	/* Room for one more at the end (and the oldest go) */
	if (history->count >= WM_RUN_HISTORY_MAX) {
		size_t drop = history->count - WM_RUN_HISTORY_MAX + 1;
		for (size_t i = 0; i < drop; i++)
			free(history->items[i]);
		memmove(history->items, history->items + drop,
			(history->count - drop) * sizeof(char *));
		history->count -= drop;
	}
	char **items = realloc(history->items,
		(history->count + 1) * sizeof(char *));
	if (!items)
		return;
	history->items = items;
	char *copy = strdup(command);
	if (copy)
		history->items[history->count++] = copy;
}

void
wm_run_history_load(struct wm_run_history *history, const char *path)
{
	if (!path)
		return;
	int fd = open(path, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
	if (fd < 0)
		return;
	FILE *f = fdopen(fd, "r");
	if (!f) {
		close(fd);
		return;
	}
	char *line = NULL;
	size_t cap = 0;
	ssize_t n;
	while ((n = getline(&line, &cap, f)) >= 0) {
		while (n > 0 && (line[n - 1] == '\n' || line[n - 1] == '\r'))
			line[--n] = '\0';
		wm_run_history_add(history, line);
	}
	free(line);
	fclose(f);
}

/* mkdir -p of the directory of path */
static void
make_parent_dirs(const char *path)
{
	char dir[PATH_MAX];
	snprintf(dir, sizeof(dir), "%s", path);
	char *slash = strrchr(dir, '/');
	if (!slash)
		return;
	*slash = '\0';
	for (char *p = dir + 1; *p; p++) {
		if (*p == '/') {
			*p = '\0';
			mkdir(dir, 0700);
			*p = '/';
		}
	}
	mkdir(dir, 0700);
}

bool
wm_run_history_save(const struct wm_run_history *history, const char *path)
{
	if (!path)
		return false;
	make_parent_dirs(path);
	char tmp[PATH_MAX];
	snprintf(tmp, sizeof(tmp), "%s.%d.tmp", path, (int)getpid());
	int fd = open(tmp, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW |
		O_CLOEXEC, 0600);
	if (fd < 0)
		return false;
	FILE *f = fdopen(fd, "w");
	if (!f) {
		close(fd);
		unlink(tmp);
		return false;
	}
	for (size_t i = 0; i < history->count; i++)
		fprintf(f, "%s\n", history->items[i]);
	bool ok = fflush(f) == 0 && !ferror(f);
	fclose(f);
	if (!ok || rename(tmp, path) != 0) {
		unlink(tmp);
		return false;
	}
	return true;
}

/* --- As it is typed --- */

char *
wm_run_suggest(const struct wm_run_history *history, const char *text)
{
	size_t len = strlen(text);
	if (len == 0)
		return NULL;
	for (size_t i = history->count; i-- > 0;) {
		const char *item = history->items[i];
		if (strncmp(item, text, len) == 0)
			return item[len] ? strdup(item) : NULL;
	}

	/* Of a path, only once its last name is begun: not whatever comes
	 * first in a directory */
	const char *blank = strrchr(text, ' ');
	const char *word = blank ? blank + 1 : text;
	const char *slash = strrchr(word, '/');
	if (slash ? !slash[1] : (blank != NULL || *word == '~'))
		return NULL;

	char **cands;
	size_t start;
	size_t n = wm_run_candidates(text, len, &cands, &start);
	char *line = NULL;
	/* Sorted: the word itself, if it is one, comes first */
	if (n > 0 && strcmp(cands[0], text + start) != 0 &&
	    asprintf(&line, "%.*s%s", (int)start, text, cands[0]) < 0)
		line = NULL;
	wm_run_free_list(cands, n);
	return line;
}

/* --- What a line runs --- */

static bool
is_blank(char c)
{
	return c == ' ' || c == '\t';
}

/*
 * The shell word at *p, without its quotes, in a new string; *p is left
 * after it.  *literal is false when the shell would make something else of
 * it.  NULL when there is none (the end, or an operator).
 */
static char *
shell_word(const char **p, bool *literal)
{
	const char *s = *p;
	while (is_blank(*s))
		s++;
	*literal = true;
	char *word = malloc(strlen(s) + 1);
	if (!word)
		return NULL;
	size_t n = 0;
	const char *begin = s;
	char quote = 0;
	for (; *s; s++) {
		if (quote == '\'') {
			if (*s == quote)
				quote = 0;
			else
				word[n++] = *s;
			continue;
		}
		if (*s == '\\' && s[1]) {
			word[n++] = *++s;
			continue;
		}
		if (*s == '$' || *s == '`')
			*literal = false;
		if (quote) {
			if (*s == quote)
				quote = 0;
			else
				word[n++] = *s;
			continue;
		}
		if (*s == '\'' || *s == '"') {
			quote = *s;
			continue;
		}
		if (is_blank(*s) || strchr("|&;<>()", *s))
			break;
		if (strchr("*?[{", *s))
			*literal = false;
		word[n++] = *s;
	}
	word[n] = '\0';
	*p = s;
	if (s == begin) {
		free(word);
		return NULL;
	}
	return word;
}

/* VAR=value before the program */
static bool
is_assignment(const char *s)
{
	size_t n = strspn(s, "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
		"abcdefghijklmnopqrstuvwxyz_0123456789");
	return n > 0 && !(s[0] >= '0' && s[0] <= '9') && s[n] == '=';
}

/* The line's program as shell_word(); *rest is what follows it */
static char *
program_word(const char *line, bool *literal, const char **rest)
{
	const char *p = line;
	for (;;) {
		while (is_blank(*p))
			p++;
		bool assignment = is_assignment(p);
		char *word = shell_word(&p, literal);
		if (!word || !assignment) {
			*rest = p;
			return word;
		}
		free(word);
	}
}

/* A path with ~/ as the shell reads it, in a new string */
static char *
expand_home(const char *path)
{
	const char *home = getenv("HOME");
	char *out = NULL;
	if (path[0] == '~' && (path[1] == '/' || !path[1]) && home) {
		if (asprintf(&out, "%s%s", home, path + 1) < 0)
			return NULL;
		return out;
	}
	return strdup(path);
}

static bool
exists(const char *path)
{
	char *full = expand_home(path);
	bool found = full && access(full, F_OK) == 0;
	free(full);
	return found;
}

static bool
on_path(const char *name)
{
	const char *path = getenv("PATH");
	size_t len;
	for (; path && *path; path += len + (path[len] == ':')) {
		len = strcspn(path, ":");
		char full[PATH_MAX];
		snprintf(full, sizeof(full), "%.*s/%s", (int)len, path, name);
		if (is_executable_file(full))
			return true;
	}
	return false;
}

static bool
in_list(const char *const *list, const char *name)
{
	for (; *list; list++)
		if (strcmp(*list, name) == 0)
			return true;
	return false;
}

/* Words the shell itself knows */
static bool
is_shell_word(const char *name)
{
	static const char *const words[] = {
		"!", ".", ":", "[", "case", "cd", "command", "eval", "exec",
		"exit", "export", "for", "if", "set", "test", "trap", "ulimit",
		"umask", "unset", "until", "wait", "while", "{", NULL,
	};
	return in_list(words, name);
}

bool
wm_run_is_known(const char *line)
{
	bool literal;
	const char *rest;
	char *word = program_word(line, &literal, &rest);
	bool known = !word || !literal || is_shell_word(word) ||
		(!strchr(word, '/') && on_path(word)) ||
		exists(word) || exists(line);
	free(word);
	return known;
}

/* --- Running it --- */

char *
wm_run_quote(const char *s)
{
	/* As it is when nothing in it is the shell's */
	if (*s && *s != '~' && s[strspn(s, "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
			"abcdefghijklmnopqrstuvwxyz0123456789"
			"_-+./:,@%=~")] == '\0' && !is_assignment(s))
		return strdup(s);
	char *out = malloc(strlen(s) * 4 + 3);
	if (!out)
		return NULL;
	char *p = out;
	*p++ = '\'';
	for (; *s; s++) {
		if (*s == '\'') {
			memcpy(p, "'\\''", 4);
			p += 4;
		} else {
			*p++ = *s;
		}
	}
	*p++ = '\'';
	*p = '\0';
	return out;
}

/* The user's consfile: 1 the program needs a terminal, 0 it doesn't, -1 it
 * isn't in it */
static int
consfile_says(const char *program)
{
	const char *dir = getenv("FLUXLAND_CONFIG_DIR");
	const char *xdg = getenv("XDG_CONFIG_HOME");
	const char *home = getenv("HOME");
	char path[PATH_MAX];
	if (dir && *dir)
		snprintf(path, sizeof(path), "%s/consfile", dir);
	else if (xdg && *xdg)
		snprintf(path, sizeof(path), "%s/fluxland/consfile", xdg);
	else if (home && *home)
		snprintf(path, sizeof(path), "%s/.config/fluxland/consfile",
			home);
	else
		return -1;
	FILE *f = fopen(path, "re");
	if (!f)
		return -1;
	int says = -1;
	char *line = NULL;
	size_t cap = 0;
	while (says < 0 && getline(&line, &cap, f) >= 0) {
		char *name = line + strspn(line, " \t");
		name[strcspn(name, " \t\r\n")] = '\0';
		bool no = *name == '!';
		if (strcmp(name + no, program) == 0)
			says = !no;
	}
	free(line);
	fclose(f);
	return says;
}

/* Is this the desktop entry of the program, and does it say Terminal=true? */
static bool
entry_needs_terminal(const char *path, const char *program)
{
	FILE *f = fopen(path, "re");
	if (!f)
		return false;
	bool entry = false, terminal = false, ours = false;
	char *line = NULL;
	size_t cap = 0;
	while (getline(&line, &cap, f) >= 0) {
		line[strcspn(line, "\r\n")] = '\0';
		if (line[0] == '[') {
			entry = strcmp(line, "[Desktop Entry]") == 0;
		} else if (entry && strcmp(line, "Terminal=true") == 0) {
			terminal = true;
		} else if (entry && strncmp(line, "Exec=", 5) == 0) {
			char *exec = line + 5;
			exec[strcspn(exec, " \t")] = '\0';
			char *slash = strrchr(exec, '/');
			ours = strcmp(slash ? slash + 1 : exec, program) == 0;
		}
	}
	free(line);
	fclose(f);
	return terminal && ours;
}

static bool
desktop_dir_says(const char *data_dir, int len, const char *program)
{
	char dir[PATH_MAX];
	snprintf(dir, sizeof(dir), "%.*s/applications", len, data_dir);
	DIR *d = opendir(dir);
	if (!d)
		return false;
	bool found = false;
	struct dirent *e;
	while (!found && (e = readdir(d))) {
		size_t n = strlen(e->d_name);
		char *path;
		if (n < 8 || strcmp(e->d_name + n - 8, ".desktop") != 0 ||
		    asprintf(&path, "%s/%s", dir, e->d_name) < 0)
			continue;
		found = entry_needs_terminal(path, program);
		free(path);
	}
	closedir(d);
	return found;
}

static bool
desktop_entries_say(const char *program)
{
	const char *data = getenv("XDG_DATA_HOME");
	const char *home = getenv("HOME");
	char path[PATH_MAX];
	if (data && *data)
		snprintf(path, sizeof(path), "%s", data);
	else
		snprintf(path, sizeof(path), "%s/.local/share",
			home ? home : "");
	if (desktop_dir_says(path, (int)strlen(path), program))
		return true;
	const char *dirs = getenv("XDG_DATA_DIRS");
	if (!dirs || !*dirs)
		dirs = "/usr/local/share:/usr/share";
	size_t len;
	for (; *dirs; dirs += len + (dirs[len] == ':')) {
		len = strcspn(dirs, ":");
		if (len > 0 && desktop_dir_says(dirs, (int)len, program))
			return true;
	}
	return false;
}

bool
wm_run_needs_terminal(const char *program, bool has_arguments)
{
	static const char *const interpreters[] = {
		"bash", "csh", "dash", "fish", "ipython", "irb", "ksh", "lua",
		"node", "psql", "python", "python2", "python3", "sh",
		"sqlite3", "tclsh", "tcsh", "zsh", NULL,
	};
	static const char *const programs[] = {
		"aerc", "alsamixer", "atop", "bc", "bmon", "bpytop", "btop",
		"calcurse", "cfdisk", "cgdisk", "cmus", "dc", "doas",
		"elinks", "ftp", "gdb", "glances", "hexedit", "htop",
		"iftop", "info", "iotop", "irssi", "jed", "joe", "journalctl",
		"kak", "lazygit", "less", "lf", "lftp", "links", "lynx",
		"man", "mc", "mcedit", "mcview", "micro", "minicom", "mocp",
		"more", "most", "mutt", "nano", "ncdu", "ncmpc", "ncmpcpp",
		"neomutt", "nethogs", "newsboat", "nload", "nmtui", "nnn",
		"nvi", "nvim", "nvtop", "passwd", "powertop", "pulsemixer",
		"radeontop", "ranger", "rtorrent", "screen", "sftp", "ssh",
		"su", "sudo", "sudoedit", "telnet", "tig", "tmux", "top",
		"vi", "vifm", "view", "vim", "vimdiff", "visudo", "w3m",
		"watch", "weechat", "yazi", NULL,
	};
	int says = consfile_says(program);
	if (says >= 0)
		return says;
	if (in_list(interpreters, program))
		return !has_arguments;
	return in_list(programs, program) || desktop_entries_say(program);
}

/* Several commands, or one sent to a file or pipe or behind: these don't
 * want a terminal of ours */
static bool
has_operator(const char *line)
{
	bool literal;
	char *word;
	while ((word = shell_word(&line, &literal)))
		free(word);
	return *line != '\0';
}

/* What to open when the line is a file or directory and no program */
static char *
file_to_open(const char *line)
{
	bool literal;
	const char *rest;
	char *word = program_word(line, &literal, &rest);
	bool by_name = word && !strchr(word, '/');
	if (!word || (by_name && (is_shell_word(word) || on_path(word)))) {
		free(word);
		return NULL;
	}
	/* As the shell reads it, or with blanks that aren't quoted */
	const char *tries[2] = {
		literal && !rest[strspn(rest, " \t")] ? word : NULL, line,
	};
	char *found = NULL;
	for (int i = 0; i < 2 && !found; i++) {
		struct stat st;
		char *path = tries[i] ? expand_home(tries[i]) : NULL;
		if (path && stat(path, &st) == 0 && !is_executable_file(path))
			found = path;
		else
			free(path);
	}
	free(word);
	return found;
}

static const char *
default_terminal(void)
{
	static const char *const terminals[] = {
		"foot", "alacritty", "kitty", "konsole", "urxvt", "xterm",
		"x-terminal-emulator", NULL,
	};
	const char *env = getenv("TERMINAL");
	if (env && *env)
		return env;
	for (const char *const *t = terminals; *t; t++)
		if (on_path(*t))
			return *t;
	return NULL;
}

char *
wm_run_command(const char *line, const char *terminal)
{
	char *command = NULL;
	char *file = file_to_open(line);
	if (file) {
		char *quoted = wm_run_quote(file);
		if (!quoted || asprintf(&command, "exec xdg-open %s%s",
				file[0] == '-' ? "./" : "", quoted) < 0)
			command = NULL;
		free(quoted);
		free(file);
		return command;
	}

	bool literal;
	const char *rest;
	char *word = program_word(line, &literal, &rest);
	bool needs = false;
	if (word && literal && !has_operator(line)) {
		char *slash = strrchr(word, '/');
		needs = wm_run_needs_terminal(slash ? slash + 1 : word,
			rest[strspn(rest, " \t")] != '\0');
	}
	free(word);
	if (needs && !terminal)
		terminal = default_terminal();
	if (!needs || !terminal)
		return strdup(line);
	char *quoted = wm_run_quote(line);
	if (!quoted || asprintf(&command, "exec %s -e sh -c %s", terminal,
			quoted) < 0)
		command = NULL;
	free(quoted);
	return command;
}

static int
hex_digit(char c)
{
	return c >= '0' && c <= '9' ? c - '0' :
		c >= 'a' && c <= 'f' ? c - 'a' + 10 :
		c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

char *
wm_run_uri_path(const char *uri)
{
	if (strncmp(uri, "file://", 7) != 0)
		return NULL;
	uri = strchr(uri + 7, '/');	/* after the host, if any */
	char *path = uri ? strdup(uri) : NULL;
	if (!path)
		return NULL;
	char *out = path;
	for (const char *p = path; *p; p++) {
		int high = *p == '%' ? hex_digit(p[1]) : -1;
		int low = high >= 0 ? hex_digit(p[2]) : -1;
		if (low >= 0) {
			*out++ = (char)(high * 16 + low);
			p += 2;
		} else {
			*out++ = *p;
		}
	}
	*out = '\0';
	return path;
}
