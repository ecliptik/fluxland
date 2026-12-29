/*
 * fluxland - A Fluxbox-inspired Wayland compositor
 * Copyright (c) 2025 fluxland contributors
 * SPDX-License-Identifier: MIT
 * test_run_dialog.c - Run dialog completion and history
 */

#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "run_dialog.h"

static char root[256];

static void
touch(const char *dir, const char *name, mode_t mode)
{
	char path[512];
	snprintf(path, sizeof(path), "%s/%s", dir, name);
	int fd = open(path, O_CREAT | O_WRONLY, mode);
	assert(fd >= 0);
	close(fd);
	chmod(path, mode);
}

static bool
has(char **list, size_t n, const char *word)
{
	for (size_t i = 0; i < n; i++)
		if (strcmp(list[i], word) == 0)
			return true;
	return false;
}

static void
test_programs_from_path(void)
{
	char bin[300];
	snprintf(bin, sizeof(bin), "%s/bin", root);
	mkdir(bin, 0700);
	touch(bin, "fooprog", 0700);
	touch(bin, "foodata", 0600);	/* not executable */
	touch(bin, "foobar", 0700);
	setenv("PATH", bin, 1);

	char **c;
	size_t start;
	size_t n = wm_run_candidates("foo", 3, &c, &start);
	assert(start == 0);
	assert(n == 2);
	assert(has(c, n, "fooprog") && has(c, n, "foobar"));
	char *common = wm_run_common_prefix(c, n);
	assert(strcmp(common, "foo") == 0);
	free(common);
	wm_run_free_list(c, n);

	n = wm_run_candidates("foop", 4, &c, &start);
	assert(n == 1 && strcmp(c[0], "fooprog") == 0);
	wm_run_free_list(c, n);
}

static void
test_files_after_first_word(void)
{
	char dir[300];
	snprintf(dir, sizeof(dir), "%s/files", root);
	mkdir(dir, 0700);
	touch(dir, "alpha.txt", 0600);
	char sub[400];
	snprintf(sub, sizeof(sub), "%s/alphadir", dir);
	mkdir(sub, 0700);

	char text[600];
	snprintf(text, sizeof(text), "cat %s/alp", dir);
	char **c;
	size_t start;
	size_t n = wm_run_candidates(text, strlen(text), &c, &start);
	assert(n == 2);
	assert(start == 4);
	char want[400];
	snprintf(want, sizeof(want), "%s/alphadir/", dir);
	assert(has(c, n, want));
	snprintf(want, sizeof(want), "%s/alpha.txt", dir);
	assert(has(c, n, want));
	wm_run_free_list(c, n);

	/* Nothing matches */
	snprintf(text, sizeof(text), "cat %s/zzz", dir);
	n = wm_run_candidates(text, strlen(text), &c, &start);
	assert(n == 0);
	wm_run_free_list(c, n);
}

static void
test_history(void)
{
	char path[300];
	snprintf(path, sizeof(path), "%s/state/sub/history", root);

	struct wm_run_history h = { 0 };
	wm_run_history_add(&h, "one");
	wm_run_history_add(&h, "two");
	wm_run_history_add(&h, "one");	/* moves to the end */
	assert(h.count == 2);
	assert(strcmp(h.items[0], "two") == 0);
	assert(strcmp(h.items[1], "one") == 0);
	assert(wm_run_history_save(&h, path));

	struct stat st;
	assert(stat(path, &st) == 0);
	assert((st.st_mode & 0777) == 0600);

	struct wm_run_history g = { 0 };
	wm_run_history_load(&g, path);
	assert(g.count == 2);
	assert(strcmp(g.items[1], "one") == 0);
	wm_run_history_free(&g);
	wm_run_history_free(&h);

	/* Only the newest are kept */
	struct wm_run_history m = { 0 };
	for (int i = 0; i < WM_RUN_HISTORY_MAX + 10; i++) {
		char cmd[32];
		snprintf(cmd, sizeof(cmd), "cmd%d", i);
		wm_run_history_add(&m, cmd);
	}
	assert(m.count == WM_RUN_HISTORY_MAX);
	assert(strcmp(m.items[0], "cmd10") == 0);
	wm_run_history_free(&m);

	/* A symlink in the way is replaced, not written through */
	char target[300], link[300];
	snprintf(target, sizeof(target), "%s/target", root);
	snprintf(link, sizeof(link), "%s/link", root);
	touch(root, "target", 0600);
	assert(symlink(target, link) == 0);
	struct wm_run_history s = { 0 };
	wm_run_history_add(&s, "evil");
	wm_run_history_save(&s, link);
	assert(stat(target, &st) == 0 && st.st_size == 0);
	wm_run_history_free(&s);
}

static bool
suggests(const struct wm_run_history *h, const char *text, const char *want)
{
	char *line = wm_run_suggest(h, text);
	bool ok = want ? line && strcmp(line, want) == 0 : !line;
	if (!ok)
		fprintf(stderr, "\"%s\" gave \"%s\"\n", text,
			line ? line : "(null)");
	free(line);
	return ok;
}

static void
test_suggest(void)
{
	char bin[300], text[700], want[700];
	snprintf(bin, sizeof(bin), "%s/bin", root);
	setenv("PATH", bin, 1);		/* foobar, fooprog */

	struct wm_run_history h = { 0 };
	assert(suggests(&h, "", NULL));
	assert(suggests(&h, "foo", "foobar"));
	assert(suggests(&h, "foop", "fooprog"));
	assert(suggests(&h, "foobar", NULL));	/* it is one */
	assert(suggests(&h, "none", NULL));

	/* The history comes first, the newest of it before */
	wm_run_history_add(&h, "fooprog -a");
	wm_run_history_add(&h, "fooprog -b");
	assert(suggests(&h, "foo", "fooprog -b"));
	assert(suggests(&h, "fooprog -a", NULL));

	/* Paths, once their last name is begun; words that aren't, never */
	snprintf(text, sizeof(text), "cat %s/files/alpha.", root);
	snprintf(want, sizeof(want), "cat %s/files/alpha.txt", root);
	assert(suggests(&h, text, want));
	snprintf(text, sizeof(text), "cat %s/files/", root);
	assert(suggests(&h, text, NULL));
	assert(suggests(&h, "cat foo", NULL));
	assert(suggests(&h, "cat ", NULL));
	assert(suggests(&h, "~", NULL));
	wm_run_history_free(&h);
}

static void
test_is_known(void)
{
	char bin[300], line[700];
	snprintf(bin, sizeof(bin), "%s/bin", root);
	setenv("PATH", bin, 1);
	assert(wm_run_is_known("fooprog"));
	assert(wm_run_is_known("  fooprog -x | nothing"));
	assert(wm_run_is_known("A=1 B='x y' fooprog"));
	assert(wm_run_is_known("'foo'prog"));
	assert(!wm_run_is_known("foopro"));
	assert(!wm_run_is_known("A=1 foopro"));
	assert(!wm_run_is_known("foodata"));	/* not executable */
	/* Only the shell can tell */
	assert(wm_run_is_known("$EDITOR x"));
	assert(wm_run_is_known("(foopro)"));
	assert(wm_run_is_known("exec foopro"));
	/* Files */
	snprintf(line, sizeof(line), "%s/files/alpha.txt", root);
	assert(wm_run_is_known(line));
	snprintf(line, sizeof(line), "%s/files/beta.txt", root);
	assert(!wm_run_is_known(line));
}

static bool
runs(const char *line, const char *want)
{
	char *command = wm_run_command(line, "term");
	bool ok = strcmp(command, want) == 0;
	if (!ok)
		fprintf(stderr, "%s ran as: %s\n", line, command);
	free(command);
	return ok;
}

static void
write_file(const char *path, const char *text)
{
	FILE *f = fopen(path, "w");
	assert(f);
	fputs(text, f);
	fclose(f);
}

static void
test_quote(void)
{
	char *q = wm_run_quote("/a/b-c.txt");
	assert(strcmp(q, "/a/b-c.txt") == 0);
	free(q);
	q = wm_run_quote("it's $x");
	assert(strcmp(q, "'it'\\''s $x'") == 0);
	free(q);
	q = wm_run_quote("");
	assert(strcmp(q, "''") == 0);
	free(q);
	q = wm_run_quote("A=b");
	assert(strcmp(q, "'A=b'") == 0);
	free(q);
}

static void
test_uri_path(void)
{
	char *p = wm_run_uri_path("file:///a/b%20c%C3%A9%2");
	assert(strcmp(p, "/a/b c\xc3\xa9%2") == 0);
	free(p);
	p = wm_run_uri_path("file://host/x");
	assert(strcmp(p, "/x") == 0);
	free(p);
	assert(!wm_run_uri_path("http://a/b"));
	assert(!wm_run_uri_path("file://"));
}

static void
test_command(void)
{
	char bin[300], config[300], data[300], path[800], want[1000];
	snprintf(bin, sizeof(bin), "%s/bin", root);
	setenv("PATH", bin, 1);
	snprintf(config, sizeof(config), "%s/config", root);
	mkdir(config, 0700);
	setenv("FLUXLAND_CONFIG_DIR", config, 1);
	snprintf(data, sizeof(data), "%s/data", root);
	mkdir(data, 0700);
	setenv("XDG_DATA_HOME", data, 1);
	setenv("XDG_DATA_DIRS", data, 1);
	snprintf(path, sizeof(path), "%s/applications", data);
	mkdir(path, 0700);

	/* As it is */
	assert(runs("fooprog -a 'b c'", "fooprog -a 'b c'"));

	/* A terminal for those that need one, not for a part of something */
	assert(runs("nano \"a b\"", "exec term -e sh -c 'nano \"a b\"'"));
	assert(runs("A=1 /usr/bin/htop",
		"exec term -e sh -c 'A=1 /usr/bin/htop'"));
	assert(runs("top > x", "top > x"));
	assert(runs("top; fooprog", "top; fooprog"));
	assert(runs("top &", "top &"));
	assert(runs("bash", "exec term -e sh -c bash"));
	assert(runs("bash -c fooprog", "bash -c fooprog"));

	/* Desktop entries */
	snprintf(path, sizeof(path), "%s/applications/a.desktop", data);
	write_file(path, "[Desktop Entry]\nExec=/opt/fooprog %U\n"
		"Terminal=true\n[Desktop Action x]\nExec=foobar\n");
	assert(wm_run_needs_terminal("fooprog", false));
	assert(!wm_run_needs_terminal("foobar", false));

	/* The user's own list has the last word */
	snprintf(path, sizeof(path), "%s/consfile", config);
	write_file(path, "# mine\nfoobar\n !nano\n!fooprog\n");
	assert(wm_run_needs_terminal("foobar", true));
	assert(!wm_run_needs_terminal("nano", true));
	assert(!wm_run_needs_terminal("fooprog", false));
	assert(wm_run_needs_terminal("htop", false));

	/* Files and directories are opened; programs are not files */
	snprintf(path, sizeof(path), "%s/files/alpha.txt", root);
	snprintf(want, sizeof(want), "exec xdg-open %s", path);
	assert(runs(path, want));
	snprintf(path, sizeof(path), "%s/files", root);
	snprintf(want, sizeof(want), "exec xdg-open %s", path);
	assert(runs(path, want));
	snprintf(path, sizeof(path), "%s/files", root);
	touch(path, "with blank.txt", 0600);
	snprintf(path, sizeof(path), "%s/files/with blank.txt", root);
	snprintf(want, sizeof(want), "exec xdg-open '%s'", path);
	assert(runs(path, want));
	snprintf(path, sizeof(path), "'%s/files/with blank.txt'", root);
	assert(runs(path, want));
	snprintf(path, sizeof(path), "%s/bin/fooprog", root);
	assert(runs(path, path));

	/* The terminal there is */
	touch(bin, "xterm", 0700);
	unsetenv("TERMINAL");
	char *c = wm_run_command("htop", NULL);
	assert(strcmp(c, "exec xterm -e sh -c htop") == 0);
	free(c);
	setenv("TERMINAL", "my term", 1);
	c = wm_run_command("htop", NULL);
	assert(strcmp(c, "exec my term -e sh -c htop") == 0);
	free(c);
}

int
main(void)
{
	snprintf(root, sizeof(root), "/tmp/fluxland-run-dialog-XXXXXX");
	if (!mkdtemp(root))
		return 1;
	char *old_path = strdup(getenv("PATH"));
	test_programs_from_path();
	test_files_after_first_word();
	test_history();
	test_suggest();
	test_is_known();
	test_quote();
	test_uri_path();
	test_command();
	setenv("PATH", old_path, 1);
	free(old_path);
	char cmd[400];
	snprintf(cmd, sizeof(cmd), "rm -rf '%s'", root);
	if (system(cmd) != 0)
		return 1;
	printf("test_run_dialog: all passed\n");
	return 0;
}
