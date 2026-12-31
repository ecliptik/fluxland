/*
 * fluxland - A Fluxbox-inspired Wayland compositor
 * Copyright (c) 2025 fluxland contributors
 * SPDX-License-Identifier: MIT
 * ipc_json.c - Minimal JSON helpers for the IPC protocol
 *
 * Kept separate from ipc_commands.c so the fuzz target exercises the
 * same code the compositor runs on untrusted socket input.
 */

#define _POSIX_C_SOURCE 200809L
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ipc_json.h"

char *
wm_ipc_json_quote(const char *s)
{
	if (!s) {
		return strdup("null");
	}
	/* Worst case: every char needs escaping (\uXXXX = 6 chars) */
	size_t len = strlen(s);
	if (len > SIZE_MAX / 6 - 1)
		return NULL;
	size_t cap = len * 6 + 3; /* quotes + null */
	char *out = malloc(cap);
	if (!out) return NULL;

	char *p = out;
	*p++ = '"';
	for (size_t i = 0; i < len; i++) {
		unsigned char c = (unsigned char)s[i];
		switch (c) {
		case '"':  *p++ = '\\'; *p++ = '"';  break;
		case '\\': *p++ = '\\'; *p++ = '\\'; break;
		case '\n': *p++ = '\\'; *p++ = 'n';  break;
		case '\r': *p++ = '\\'; *p++ = 'r';  break;
		case '\t': *p++ = '\\'; *p++ = 't';  break;
		default:
			if (c < 0x20) {
				p += snprintf(p, cap - (size_t)(p - out), "\\u%04x", c);
			} else {
				*p++ = (char)c;
			}
			break;
		}
	}
	*p++ = '"';
	*p = '\0';
	return out;
}

/* The 4 hex digits at s, or -1 */
static int
hex4(const char *s, const char *end)
{
	if (end - s < 4)
		return -1;
	int v = 0;
	for (int i = 0; i < 4; i++) {
		char c = s[i];
		int d = c >= '0' && c <= '9' ? c - '0' :
			c >= 'a' && c <= 'f' ? c - 'a' + 10 :
			c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
		if (d < 0)
			return -1;
		v = v * 16 + d;
	}
	return v;
}

/*
 * Decode a \u escape: *s is at its 'u', and is left at its last character.
 * Writes UTF-8 to out, never longer than the escape was, and returns its
 * length. What is no character (half a surrogate pair, NUL) becomes U+FFFD.
 */
static size_t
unescape_unicode(const char **s, const char *end, char *out)
{
	int cp = hex4(*s + 1, end);
	if (cp < 0) {
		*out = 'u';
		return 1;
	}
	*s += 4;
	if (cp >= 0xD800 && cp < 0xDC00 && end - *s > 2 &&
	    (*s)[1] == '\\' && (*s)[2] == 'u') {
		int low = hex4(*s + 3, end);
		if (low >= 0xDC00 && low < 0xE000) {
			cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
			*s += 6;
		}
	}
	if (cp == 0 || (cp >= 0xD800 && cp < 0xE000))
		cp = 0xFFFD;

	if (cp < 0x80) {
		out[0] = (char)cp;
		return 1;
	}
	if (cp < 0x800) {
		out[0] = (char)(0xC0 | cp >> 6);
		out[1] = (char)(0x80 | (cp & 0x3F));
		return 2;
	}
	if (cp < 0x10000) {
		out[0] = (char)(0xE0 | cp >> 12);
		out[1] = (char)(0x80 | (cp >> 6 & 0x3F));
		out[2] = (char)(0x80 | (cp & 0x3F));
		return 3;
	}
	out[0] = (char)(0xF0 | cp >> 18);
	out[1] = (char)(0x80 | (cp >> 12 & 0x3F));
	out[2] = (char)(0x80 | (cp >> 6 & 0x3F));
	out[3] = (char)(0x80 | (cp & 0x3F));
	return 4;
}

char *
wm_ipc_json_get_string(const char *json, const char *key)
{
	/* Find "key" : (an empty key would match at every position) */
	size_t klen = strlen(key);
	if (klen == 0)
		return NULL;
	const char *p = json;
	while ((p = strstr(p, key)) != NULL) {
		/* Check that it's preceded by a quote */
		if (p > json && *(p - 1) == '"') {
			const char *after = p + klen;
			if (*after == '"') {
				after++;
				/* Skip whitespace and colon */
				while (*after && (*after == ' ' || *after == '\t'))
					after++;
				if (*after == ':') {
					after++;
					while (*after && (*after == ' ' || *after == '\t'))
						after++;
					if (*after == '"') {
						/* Quoted string value — unescape */
						after++;
						const char *end = after;
						while (*end && *end != '"') {
							if (*end == '\\') {
								if (*(end + 1) == '\0')
									break;
								end++;
							}
							end++;
						}
						/* Unterminated string — no closing quote */
						if (*end != '"') {
							return NULL;
						}
						size_t vlen = (size_t)(end - after);
						char *val = malloc(vlen + 1);
						if (!val) return NULL;
						size_t j = 0;
						for (const char *s = after; s < end; s++) {
							if (*s == '\\' && s + 1 < end) {
								s++;
								switch (*s) {
								case '"':  val[j++] = '"';  break;
								case '\\': val[j++] = '\\'; break;
								case '/':  val[j++] = '/';  break;
								case 'n':  val[j++] = '\n'; break;
								case 't':  val[j++] = '\t'; break;
								case 'r':  val[j++] = '\r'; break;
								case 'b':  val[j++] = '\b'; break;
								case 'f':  val[j++] = '\f'; break;
								case 'u':
									j += unescape_unicode(&s, end, val + j);
									break;
								default:   val[j++] = *s;   break;
								}
							} else {
								val[j++] = *s;
							}
						}
						val[j] = '\0';
						return val;
					}
					/* Unquoted value (number, bool, null) */
					const char *end = after;
					while (*end && *end != ',' && *end != '}'
						&& *end != ' ' && *end != '\n')
						end++;
					size_t vlen = (size_t)(end - after);
					char *val = malloc(vlen + 1);
					if (val) {
						memcpy(val, after, vlen);
						val[vlen] = '\0';
					}
					return val;
				}
			}
		}
		p++;
	}
	return NULL;
}
