/*
 * This is a really stupid C tokenizer. It doesn't do any include
 * files or anything complex at all. That's the preprocessor.
 *
 * Copyright (C) 2003 Transmeta Corp.
 *               2003 Linus Torvalds
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <stddef.h>
#include <string.h>
#include <ctype.h>
#include <unistd.h>
#include <limits.h>
#include <stdint.h>
#include <errno.h>
#include <sys/stat.h>

#include "lib.h"
#include "allocate.h"
#include "token.h"
#include "symbol.h"

#define EOF (-1)

int input_stream_nr = 0;
unsigned int input_stream_tu_gen = 0;
struct stream *input_streams;
static int input_streams_allocated;
unsigned int tabstop = 8;

#define BUFSIZE (32768)

typedef struct {
	int fd, offset, size, cap;
	int pos, line, nr;
	int newline, whitespace;
	bool alloc;
	struct token **tokenlist;
	struct token *token;
	unsigned char *buffer;
} stream_t;

typedef struct {
	stream_t *stream;
	int delta;
} lookahead_t;

const char *stream_name(int stream)
{
	if (stream < 0 || stream >= input_stream_nr)
		return "<bad stream>";
	return input_streams[stream].name;
}

int stream_prev(int stream)
{
	if (stream < 0 || stream >= input_stream_nr)
		return -1;
	stream = input_streams[stream].pos.stream;
	if (stream >= input_stream_nr)
		return -1;
	return stream;
}

static struct position stream_pos(stream_t *stream)
{
	struct position pos;
	pos.type = 0;
	pos.stream = stream->nr;
	pos.newline = stream->newline;
	pos.whitespace = stream->whitespace;
	pos.pos = stream->pos;
	pos.line = stream->line;
	pos.noexpand = 0;
	return pos;
}

const char *show_special(int val)
{
	static char buffer[4];

	buffer[0] = val;
	buffer[1] = 0;
	if (val >= SPECIAL_BASE)
		strcpy(buffer, (char *) combinations[val - SPECIAL_BASE]);
	return buffer;
}

const char *show_ident(const struct ident *ident)
{
	static char buff[4][4097];
	static int n;
	char *buffer;

	if (!ident)
		return "<noident>";
	buffer = buff[3 & ++n];
	snprintf(buffer, sizeof(buff[0]), "%.*s", ident->len, ident->name);
	return buffer;
}

static char *grow_buffer(char **buf, size_t *cap, size_t needed)
{
	if (needed > *cap) {
		size_t new_cap = *cap ? *cap : 4096;
		while (new_cap < needed) {
			if (new_cap > SIZE_MAX / 2) {
				new_cap = needed;
				break;
			}
			new_cap *= 2;
		}
		*buf = realloc(*buf, new_cap);
		if (!*buf)
			die("out of memory");
		*cap = new_cap;
	}
	return *buf;
}

static char *charstr(char *ptr, unsigned char c, unsigned char escape, unsigned char next)
{
	if (isprint(c)) {
		if (c == escape || c == '\\')
			*ptr++ = '\\';
		*ptr++ = c;
		return ptr;
	}
	*ptr++ = '\\';
	switch (c) {
	case '\n':
		*ptr++ = 'n';
		return ptr;
	case '\t':
		*ptr++ = 't';
		return ptr;
	}
	if (!isdigit(next))
		return ptr + sprintf(ptr, "%o", c);
		
	return ptr + sprintf(ptr, "%03o", c);
}

const char *show_string(const struct string *string)
{
	static char *buffer;
	static size_t buf_size;
	size_t len;
	char *ptr;
	int i;

	if (!string || !string->length)
		return "<bad_string>";
	len = string->length;
	if (len > (SIZE_MAX - 3) / 4)
		die("out of memory");
	ptr = grow_buffer(&buffer, &buf_size, 4 * len + 3);
	*ptr++ = '"';
	for (i = 0; i < string->length-1; i++) {
		const char *p = string->data + i;
		ptr = charstr(ptr, p[0], '"', p[1]);
	}
	*ptr++ = '"';
	*ptr = '\0';
	return buffer;
}

static const char *show_char(const char *s, size_t len, const char *prefix,
			     char delim)
{
	static char *buffer;
	static size_t buf_size;
	size_t plen = prefix ? strlen(prefix) : 0;
	char *p;

	if (len > SIZE_MAX - plen - 3)
		die("out of memory");
	p = grow_buffer(&buffer, &buf_size, plen + len + 3);
	if (plen) {
		memcpy(p, prefix, plen);
		p += plen;
	}
	*p++ = delim;
	memcpy(p, s, len);
	p += len;
	*p++ = delim;
	*p++ = '\0';
	return buffer;
}

static const char *quote_char(const char *s, size_t len, const char *prefix,
			      char delim)
{
	static char *buffer;
	static size_t buf_size;
	size_t plen = prefix ? strlen(prefix) : 0;
	size_t i;
	char *p;

	if (len > (SIZE_MAX - plen - 6) / 2)
		die("out of memory");
	p = grow_buffer(&buffer, &buf_size, plen + 2 * len + 6);
	if (plen) {
		memcpy(p, prefix, plen);
		p += plen;
	}
	if (delim == '"')
		*p++ = '\\';
	*p++ = delim;
	for (i = 0; i < len; i++) {
		if (s[i] == '"' || s[i] == '\\')
			*p++ = '\\';
		*p++ = s[i];
	}
	if (delim == '"')
		*p++ = '\\';
	*p++ = delim;
	*p++ = '\0';
	return buffer;
}

const char *show_token(const struct token *token)
{
	static char buffer[256];

	if (!token)
		return "<no token>";
	switch (token_type(token)) {
	case TOKEN_ERROR:
		return "syntax error";

	case TOKEN_EOF:
		return "end-of-input";

	case TOKEN_IDENT:
	case TOKEN_ZERO_IDENT:
		return show_ident(token->ident);

	case TOKEN_NUMBER:
		return token->number;

	case TOKEN_SPECIAL:
		return show_special(token->special);

	case TOKEN_CHAR:
		return show_char(token->string->data, token->string->length - 1,
				 NULL, '\'');
	case TOKEN_CHAR_EMBEDDED_0 ... TOKEN_CHAR_EMBEDDED_3:
		return show_char(token->embedded,
				 token_type(token) - TOKEN_CHAR, NULL, '\'');
	case TOKEN_WIDE_CHAR:
		return show_char(token->string->data, token->string->length - 1,
				 "L", '\'');
	case TOKEN_WIDE_CHAR_EMBEDDED_0 ... TOKEN_WIDE_CHAR_EMBEDDED_3:
		return show_char(token->embedded,
				 token_type(token) - TOKEN_WIDE_CHAR, "L",
				 '\'');
	case TOKEN_UTF8_CHAR:
		return show_char(token->string->data, token->string->length - 1,
				 "u8", '\'');
	case TOKEN_UTF8_CHAR_EMBEDDED_0 ... TOKEN_UTF8_CHAR_EMBEDDED_3:
		return show_char(token->embedded,
				 token_type(token) - TOKEN_UTF8_CHAR, "u8",
				 '\'');
	case TOKEN_STRING:
		return show_char(token->string->data, token->string->length - 1,
				 NULL, '"');
	case TOKEN_WIDE_STRING:
		return show_char(token->string->data, token->string->length - 1,
				 "L", '"');
	case TOKEN_UTF8_STRING:
		return show_char(token->string->data, token->string->length - 1,
				 "u8", '"');

	case TOKEN_STREAMBEGIN:
		snprintf(buffer, sizeof(buffer), "<beginning of '%s'>", stream_name(token->pos.stream));
		return buffer;

	case TOKEN_STREAMEND:
		snprintf(buffer, sizeof(buffer), "<end of '%s'>", stream_name(token->pos.stream));
		return buffer;

	case TOKEN_UNTAINT:
		sprintf(buffer, "<untaint>");
		return buffer;

	case TOKEN_ARG_COUNT:
		sprintf(buffer, "<argcnt>");
		return buffer;

	case TOKEN_VA_OPT:
		return "__VA_OPT__(...)";

	case TOKEN_STR_VA_OPT:
		return "#__VA_OPT__(...)";

	case TOKEN_GNU_KLUDGE:
		return ",";

	default:
		sprintf(buffer, "unhandled token type '%d' ", token_type(token));
		return buffer;
	}
}

const char *quote_token(const struct token *token)
{
	static char buffer[256];

	switch (token_type(token)) {
	case TOKEN_ERROR:
		return "syntax error";

	case TOKEN_IDENT:
	case TOKEN_ZERO_IDENT:
		return show_ident(token->ident);

	case TOKEN_NUMBER:
		return token->number;

	case TOKEN_SPECIAL:
		return show_special(token->special);

	case TOKEN_CHAR:
		return quote_char(token->string->data,
				  token->string->length - 1, NULL, '\'');
	case TOKEN_CHAR_EMBEDDED_0 ... TOKEN_CHAR_EMBEDDED_3:
		return quote_char(token->embedded,
				  token_type(token) - TOKEN_CHAR, NULL, '\'');
	case TOKEN_WIDE_CHAR:
		return quote_char(token->string->data,
				  token->string->length - 1, "L", '\'');
	case TOKEN_WIDE_CHAR_EMBEDDED_0 ... TOKEN_WIDE_CHAR_EMBEDDED_3:
		return quote_char(token->embedded,
				  token_type(token) - TOKEN_WIDE_CHAR, "L",
				  '\'');
	case TOKEN_UTF8_CHAR:
		return quote_char(token->string->data,
				  token->string->length - 1, "u8", '\'');
	case TOKEN_UTF8_CHAR_EMBEDDED_0 ... TOKEN_UTF8_CHAR_EMBEDDED_3:
		return quote_char(token->embedded,
				  token_type(token) - TOKEN_UTF8_CHAR, "u8",
				  '\'');
	case TOKEN_STRING:
		return quote_char(token->string->data,
				  token->string->length - 1, NULL, '"');
	case TOKEN_WIDE_STRING:
		return quote_char(token->string->data,
				  token->string->length - 1, "L", '"');
	case TOKEN_UTF8_STRING:
		return quote_char(token->string->data,
				  token->string->length - 1, "u8", '"');
	case TOKEN_VA_OPT:
		return "__VA_OPT__(...)";
	case TOKEN_STR_VA_OPT:
		return "#__VA_OPT__(...)";
	case TOKEN_GNU_KLUDGE:
		return ",";
	default:
		sprintf(buffer, "unhandled token type '%d' ", token_type(token));
		return buffer;
	}
}

#define HASHED_INPUT_BITS (10)
#define HASHED_INPUT (1 << HASHED_INPUT_BITS)
#define HASH_PRIME 0x9e370001UL

static int input_stream_hashes[HASHED_INPUT] = { [0 ... HASHED_INPUT-1] = -1 };
static int input_stream_ino_hashes[HASHED_INPUT] = { [0 ... HASHED_INPUT-1] = -1 };

int *hash_stream(const char *name)
{
	uint32_t hash = 0;
	unsigned char c;

	while ((c = *name++) != 0)
		hash = (hash + (c << 4) + (c >> 4)) * 11;

	hash *= HASH_PRIME;
	hash >>= 32 - HASHED_INPUT_BITS;
	return input_stream_hashes + hash;
}

int *hash_stream_ino(dev_t dev, ino_t ino)
{
	uint64_t d = (uint64_t)dev;
	uint64_t i = (uint64_t)ino;
	uint32_t hash = (uint32_t)(d ^ (d >> 32) ^ i ^ (i >> 32));

	hash *= HASH_PRIME;
	hash >>= 32 - HASHED_INPUT_BITS;
	return input_stream_ino_hashes + hash;
}

void reset_tu_stream_hashes(void)
{
	int i;

	for (i = 0; i < HASHED_INPUT; i++) {
		int *pp = &input_stream_hashes[i];

		while (*pp >= 0) {
			struct stream *s = input_streams + *pp;

			if (s->tu_gen) {
				*pp = s->next_stream;
				s->next_stream = -1;
			} else {
				pp = &s->next_stream;
			}
		}

		pp = &input_stream_ino_hashes[i];
		while (*pp >= 0) {
			struct stream *s = input_streams + *pp;

			if (s->tu_gen) {
				*pp = s->next_ino_stream;
				s->next_ino_stream = -1;
			} else {
				pp = &s->next_ino_stream;
			}
		}
	}
}

static int init_stream_stat(const struct position *pos, const char *name, int fd,
			    const struct stat *st_in, const char **next_path)
{
	int stream = input_stream_nr, *hash;
	struct stream *current;
	struct stat st_buf;
	const struct stat *st = st_in;

	if ((unsigned int)stream >= POS_STREAM_MAX)
		die("Too many input streams (limit %u)", POS_STREAM_MAX);

	if (stream >= input_streams_allocated) {
		int newalloc = stream * 4 / 3 + 10;
		input_streams = realloc(input_streams, newalloc * sizeof(struct stream));
		if (!input_streams)
			die("Unable to allocate more streams space");
		input_streams_allocated = newalloc;
	}
	current = input_streams + stream;
	memset(current, 0, sizeof(*current));
	current->name = name;
	current->fd = fd;
	current->next_path = next_path;
	current->path = NULL;
	current->tu_gen = input_stream_tu_gen;
	current->constant = CONSTANT_FILE_MAYBE;
	current->next_ino_stream = -1;
	if (pos)
		current->pos = *pos;
	else
		current->pos.stream = -1;
	input_stream_nr = stream+1;
	hash = hash_stream(name);
	current->next_stream = *hash;
	*hash = stream;
	if (!st && fd >= 0 && fstat(fd, &st_buf) == 0)
		st = &st_buf;
	if (st && S_ISREG(st->st_mode) && st->st_ino != 0) {
		current->dev = st->st_dev;
		current->ino = st->st_ino;
		current->has_stat = 1;
		hash = hash_stream_ino(st->st_dev, st->st_ino);
		current->next_ino_stream = *hash;
		*hash = stream;
	}
	return stream;
}

int init_stream(const struct position *pos, const char *name, int fd, const char **next_path)
{
	return init_stream_stat(pos, name, fd, NULL, next_path);
}

static struct token * alloc_token(stream_t *stream)
{
	struct token *token = __alloc_token_fast();
	token->pos = stream_pos(stream);
	return token;
}

static bool stream_refill(stream_t *stream)
{
	ssize_t n;

	if (stream->fd < 0)
		return false;
	if (stream->offset > 0) {
		int rem = stream->size - stream->offset;

		if (rem > 0)
			memmove(stream->buffer, stream->buffer + stream->offset,
				rem);
		else
			rem = 0;
		stream->offset = 0;
		stream->size = rem;
	}
	if (stream->size == stream->cap) {
		int new_cap;
		unsigned char *buf;

		if (stream->cap > INT_MAX / 2)
			die("out of memory");
		new_cap = stream->cap ? stream->cap * 2 : BUFSIZE;
		if (stream->alloc) {
			buf = realloc(stream->buffer, new_cap);
		} else {
			buf = malloc(new_cap);
			if (buf && stream->size > 0)
				memcpy(buf, stream->buffer, stream->size);
		}
		if (!buf)
			die("out of memory");
		stream->buffer = buf;
		stream->cap = new_cap;
		stream->alloc = true;
	}
	do {
		n = read(stream->fd, stream->buffer + stream->size,
			 stream->cap - stream->size);
	} while (n < 0 && errno == EINTR);
	if (n <= 0)
		return false;
	stream->size += n;
	return true;
}

/*
 *  Argh...  That was surprisingly messy - handling '\r' complicates the
 *  things a _lot_.
 */
static int nextchar_slow(stream_t *stream)
{
	int offset = stream->offset;
	int size = stream->size;
	int c;
	int spliced = 0, had_cr, had_backslash;

restart:
	had_cr = had_backslash = 0;

repeat:
	if (offset >= size) {
		stream->offset = offset;
		if (!stream_refill(stream)) {
			offset = stream->offset;
			size = stream->size;
			goto got_eof;
		}
		offset = stream->offset;
		size = stream->size;
	}

	c = stream->buffer[offset++];
	if (had_cr)
		goto check_lf;

	if (c == '\r') {
		had_cr = 1;
		goto repeat;
	}

norm:
	if (!had_backslash) {
		switch (c) {
		case '\t':
			stream->pos += tabstop - stream->pos % tabstop;
			break;
		case '\n':
			stream->line++;
			stream->pos = 0;
			stream->newline = 1;
			break;
		case '\\':
			had_backslash = 1;
			stream->pos++;
			goto repeat;
		default:
			stream->pos++;
		}
	} else {
		if (c == '\n') {
			stream->line++;
			stream->pos = 0;
			spliced = 1;
			goto restart;
		}
		offset--;
		c = '\\';
	}
out:
	stream->offset = offset;

	return c;

check_lf:
	if (c != '\n')
		offset--;
	c = '\n';
	goto norm;

got_eof:
	if (had_cr) {
		stream->line++;
		stream->pos = 0;
		if (had_backslash) {
			spliced = 1;
		} else {
			stream->newline = 1;
			c = '\n';
			goto out;
		}
	} else if (had_backslash) {
		c = '\\';
		goto out;
	}
	if (stream->pos && Wnewline_eof)
		warning(stream_pos(stream), "no newline at end of file");
	else if (spliced)
		warning(stream_pos(stream), "backslash-newline at end of file");
	return EOF;
}

static int look_next_raw(lookahead_t *look)
{
	stream_t *stream = look->stream;

	while (stream->offset + look->delta >= stream->size) {
		if (!stream_refill(stream))
			return EOF;
	}
	return stream->buffer[stream->offset + look->delta++];
}

static int look_nextchar(lookahead_t *look)
{
	for (;;) {
		int c = look_next_raw(look);

		if (c == EOF)
			return EOF;
		if (c == '\r') {
			int next = look_next_raw(look);

			if (next != '\n' && next != EOF)
				look->delta--;
			return '\n';
		}
		if (c == '\\') {
			int next = look_next_raw(look);

			if (next == '\r') {
				int lf = look_next_raw(look);

				if (lf != '\n' && lf != EOF)
					look->delta--;
				continue;
			}
			if (next == '\n')
				continue;
			if (next != EOF)
				look->delta--;
			return '\\';
		}
		return c;
	}
}

/*
 *  We want that as light as possible while covering all normal cases.
 *  Slow path (including the logics with line-splicing and EOF sanity
 *  checks) is in nextchar_slow().
 */
static inline int nextchar(stream_t *stream)
{
	int offset = stream->offset;

	if (offset < stream->size) {
		int c = stream->buffer[offset++];
		static const char special[256] = {
			['\t'] = 1, ['\r'] = 1, ['\n'] = 1, ['\\'] = 1
		};
		if (!special[c]) {
			stream->offset = offset;
			stream->pos++;
			return c;
		}
	}
	return nextchar_slow(stream);
}

static int peekchar(stream_t *stream)
{
	lookahead_t look = { stream, 0 };

	return look_nextchar(&look);
}

struct token eof_token_entry;

static struct token *mark_eof(stream_t *stream)
{
	struct token *end;

	end = alloc_token(stream);
	eof_token_entry.pos = end->pos;
	token_type(end) = TOKEN_STREAMEND;
	end->pos.newline = 1;

	eof_token_entry.next = &eof_token_entry;
	eof_token_entry.pos.newline = 1;

	end->next =  &eof_token_entry;
	*stream->tokenlist = end;
	stream->tokenlist = NULL;
	return end;
}

static void add_token(stream_t *stream)
{
	struct token *token = stream->token;

	stream->token = NULL;
	token->next = NULL;
	*stream->tokenlist = token;
	stream->tokenlist = &token->next;
}

static void drop_token(stream_t *stream)
{
	stream->newline |= stream->token->pos.newline;
	stream->whitespace |= stream->token->pos.whitespace;
	stream->token = NULL;
}

enum {
	Letter = 1,
	Digit = 2,
	Hex = 4,
	Exp = 8,
	Dot = 16,
	ValidSecond = 32,
	Quote = 64,
};

static const char cclass[257] = {
	['0' + 1 ... '9' + 1] = Digit | Hex,
	['A' + 1 ... 'D' + 1] = Letter | Hex,
	['E' + 1] = Letter | Hex | Exp,	/* E<exp> */
	['F' + 1] = Letter | Hex,
	['G' + 1 ... 'O' + 1] = Letter,
	['P' + 1] = Letter | Exp,	/* P<exp> */
	['Q' + 1 ... 'Z' + 1] = Letter,
	['a' + 1 ... 'd' + 1] = Letter | Hex,
	['e' + 1] = Letter | Hex | Exp,	/* e<exp> */
	['f' + 1] = Letter | Hex,
	['g' + 1 ... 'o' + 1] = Letter,
	['p' + 1] = Letter | Exp,	/* p<exp> */
	['q' + 1 ... 'z' + 1] = Letter,
	['_' + 1] = Letter,
	['.' + 1] = Dot | ValidSecond,
	['=' + 1] = ValidSecond,
	['+' + 1] = ValidSecond,
	['-' + 1] = ValidSecond,
	['>' + 1] = ValidSecond,
	['<' + 1] = ValidSecond,
	['&' + 1] = ValidSecond,
	['|' + 1] = ValidSecond,
	['#' + 1] = ValidSecond,
	['\'' + 1] = Quote,
	['"' + 1] = Quote,
};

static bool pre_c23_line_has_unmatched_quote(lookahead_t look, int c)
{
	bool in_char = false;
	bool in_str = false;

	while (c != EOF && c != '\n') {
		if (in_char || in_str) {
			if (c == '\\') {
				c = look_nextchar(&look);
				if (c == EOF || c == '\n')
					break;
				c = look_nextchar(&look);
				continue;
			}
			if (in_char && c == '\'')
				in_char = false;
			else if (in_str && c == '"')
				in_str = false;
			c = look_nextchar(&look);
			continue;
		}
		if (c == '"') {
			in_str = true;
			c = look_nextchar(&look);
			continue;
		}
		if (c == '\'') {
			in_char = true;
			c = look_nextchar(&look);
			continue;
		}
		if (c == '/') {
			int next = look_nextchar(&look);

			if (next == '/')
				break;
			if (next == '*') {
				int prev = 0;

				c = look_nextchar(&look);
				while (c != EOF && c != '\n') {
					if (prev == '*' && c == '/') {
						c = look_nextchar(&look);
						break;
					}
					prev = c;
					c = look_nextchar(&look);
				}
				continue;
			}
			c = next;
			continue;
		}
		if (cclass[c + 1] & Digit) {
			bool hex = false;
			int prev = c;

			c = look_nextchar(&look);
			if (prev == '0' && (c == 'x' || c == 'X')) {
				hex = true;
				prev = c;
				c = look_nextchar(&look);
			}
			while (c != EOF) {
				if (cclass[c + 1] & (Dot | Digit | Letter)) {
					prev = c;
					if (c == 'p' || c == 'P')
						hex = false;
					if (cclass[c + 1] & Exp) {
						lookahead_t save = look;
						int sign = look_nextchar(&look);

						if (sign == '+' || sign == '-')
							prev = sign;
						else
							look = save;
					}
					c = look_nextchar(&look);
					continue;
				}
				if (c == '\'' &&
				    (cclass[prev + 1] & (hex ? Hex : Digit))) {
					lookahead_t save = look;
					int after = look_nextchar(&look);

					if (after != EOF &&
					    (cclass[after + 1] &
					     (hex ? Hex : Digit))) {
						prev = after;
						c = look_nextchar(&look);
						continue;
					}
					look = save;
				}
				break;
			}
			continue;
		}
		if (cclass[c + 1] & Letter) {
			do {
				c = look_nextchar(&look);
			} while (c != EOF && (cclass[c + 1] & (Letter | Digit)));
			continue;
		}
		c = look_nextchar(&look);
	}
	return in_char || in_str;
}

static bool pre_c23_digit_sep_ok(stream_t *stream, bool is_hex)
{
	lookahead_t look = { stream, 0 };
	int c = look_nextchar(&look);

	for (;;) {
		int prev;

		if (c == EOF || !(cclass[c + 1] & (is_hex ? Hex : Digit)))
			return false;
		do {
			prev = c;
			if (c == 'p' || c == 'P')
				is_hex = false;
			if (cclass[c + 1] & Exp) {
				lookahead_t save = look;
				int sign = look_nextchar(&look);

				if (sign == '+' || sign == '-')
					prev = sign;
				else
					look = save;
			}
			c = look_nextchar(&look);
		} while (c != EOF && (cclass[c + 1] & (Dot | Digit | Letter)));
		if (c != '\'')
			return !pre_c23_line_has_unmatched_quote(look, c);
		if (!(cclass[prev + 1] & (is_hex ? Hex : Digit)))
			return false;
		c = look_nextchar(&look);
	}
}

/*
 * pp-number:
 *	digit
 *	. digit
 *	pp-number digit
 *	pp-number identifier-nodigit
 *	pp-number e sign
 *	pp-number E sign
 *	pp-number p sign
 *	pp-number P sign
 *	pp-number .
 */
static int get_one_number(int c, int next, stream_t *stream)
{
	struct token *token;
	static char buffer[4095];
	char *p = buffer, *buffer_end = buffer + sizeof (buffer);
	bool seen_hex_exp = false;

	*p++ = c;
	for (;;) {
		long class =  cclass[next + 1];
		if (!(class & (Dot | Digit | Letter))) {
			if (next == '\'') {
				bool is_hex = !seen_hex_exp &&
					      p - buffer >= 2 &&
					      buffer[0] == '0' &&
					      (buffer[1] == 'x' ||
					       buffer[1] == 'X');
				bool allow;

				if (standard >= STANDARD_C23) {
					int after = peekchar(stream);

					allow = (cclass[after + 1] &
						 (Digit | Letter)) != 0;
				} else {
					allow = p > buffer &&
						(cclass[(unsigned char)p[-1] + 1] &
						 (is_hex ? Hex : Digit)) &&
						pre_c23_digit_sep_ok(stream,
								     is_hex);
				}

				if (allow) {
					if (p != buffer_end)
						*p++ = next;
					next = nextchar(stream);
					continue;
				}
			}
			break;
		}
		/* Hex float exponents after p/P have decimal digits only. */
		if (next == 'p' || next == 'P')
			seen_hex_exp = true;
		if (p != buffer_end)
			*p++ = next;
		next = nextchar(stream);
		if (class & Exp) {
			if (next == '-' || next == '+') {
				if (p != buffer_end)
					*p++ = next;
				next = nextchar(stream);
			}
		}
	}

	if (p == buffer_end) {
		sparse_error(stream_pos(stream), "number token exceeds %td characters",
		      buffer_end - buffer);
		// Pretend we saw just "1".
		buffer[0] = '1';
		p = buffer + 1;
	}

	*p++ = 0;
	token = stream->token;
	token_type(token) = TOKEN_NUMBER;
	token->number = xmemdup(buffer, p - buffer);
	add_token(stream);

	return next;
}

static int eat_string(int next, stream_t *stream, enum token_type type)
{
	static char *buffer;
	static size_t buf_size;
	struct string *string;
	struct token *token = stream->token;
	size_t len = 0;
	int escape;
	int want_hex = 0;
	char delim = type < TOKEN_STRING ? '\'' : '"';

	for (escape = 0; escape || next != delim; next = nextchar(stream)) {
		if (len >= INT_MAX - sizeof(struct string))
			die("string too large");
		grow_buffer(&buffer, &buf_size, len + 4 < 64 ? 64 : len + 4);
		buffer[len++] = next;
		if (next == '\n') {
			warning(stream_pos(stream),
				"missing terminating %c character", delim);
			/* assume delimiter is lost */
			break;
		}
		if (next == EOF) {
			warning(stream_pos(stream),
				"End of file in middle of string");
			return next;
		}
		if (!escape) {
			if (want_hex && !(cclass[next + 1] & Hex))
				warning(stream_pos(stream),
					"\\x used with no following hex digits");
			want_hex = 0;
			escape = next == '\\';
		} else {
			escape = 0;
			want_hex = next == 'x';
		}
	}
	if (want_hex)
		warning(stream_pos(stream),
			"\\x used with no following hex digits");
	if (delim == '\'' && len && len <= 4) {
		token_type(token) = type + len;
		memset(buffer + len, '\0', 4 - len);
		memcpy(token->embedded, buffer, 4);
	} else {
		token_type(token) = type;
		string = __alloc_string(len + 1);
		if (len)
			memcpy(string->data, buffer, len);
		string->data[len] = '\0';
		string->length = len + 1;
		token->string = string;
	}

	/* Pass it on.. */
	token = stream->token;
	add_token(stream);
	return nextchar(stream);
}

static int drop_stream_eoln(stream_t *stream)
{
	drop_token(stream);
	for (;;) {
		switch (nextchar(stream)) {
		case EOF:
			return EOF;
		case '\n':
			return nextchar(stream);
		}
	}
}

static int drop_stream_comment(stream_t *stream)
{
	int newline;
	int next;
	drop_token(stream);
	newline = stream->newline;

	next = nextchar(stream);
	for (;;) {
		int curr = next;
		if (curr == EOF) {
			warning(stream_pos(stream), "End of file in the middle of a comment");
			return curr;
		}
		next = nextchar(stream);
		if (curr == '*' && next == '/')
			break;
	}
	stream->newline = newline;
	return nextchar(stream);
}

unsigned char combinations[][4] = COMBINATION_STRINGS;

#define NR_COMBINATIONS (SPECIAL_ARG_SEPARATOR - SPECIAL_BASE)

/* hash function for two-character punctuators - all give unique values */
#define special_hash(c0, c1) (((c0*8+c1*2)+((c0*8+c1*2)>>5))&31)

/*
 * note that we won't get false positives - special_hash(0,0) is 0 and
 * entry 0 is filled (by +=), so all the missing ones are OK.
 */
static unsigned char hash_results[32][2] = {
#define RES(c0, c1) [special_hash(c0, c1)] = {c0, c1}
	RES('+', '='), /* 00 */
	RES('/', '='), /* 01 */
	RES('^', '='), /* 05 */
	RES('&', '&'), /* 07 */
	RES('#', '#'), /* 08 */
	RES('<', '<'), /* 0a */
	RES('<', '='), /* 0c */
	RES('!', '='), /* 0e */
	RES('%', '='), /* 0f */
	RES('-', '-'), /* 10 */
	RES('-', '='), /* 11 */
	RES('-', '>'), /* 13 */
	RES('=', '='), /* 15 */
	RES('&', '='), /* 17 */
	RES('*', '='), /* 18 */
	RES('.', '.'), /* 1a */
	RES('+', '+'), /* 1b */
	RES('|', '='), /* 1c */
	RES('>', '='), /* 1d */
	RES('|', '|'), /* 1e */
	RES('>', '>')  /* 1f */
#undef RES
};
static int code[32] = {
#define CODE(c0, c1, value) [special_hash(c0, c1)] = value
	CODE('+', '=', SPECIAL_ADD_ASSIGN), /* 00 */
	CODE('/', '=', SPECIAL_DIV_ASSIGN), /* 01 */
	CODE('^', '=', SPECIAL_XOR_ASSIGN), /* 05 */
	CODE('&', '&', SPECIAL_LOGICAL_AND), /* 07 */
	CODE('#', '#', SPECIAL_HASHHASH), /* 08 */
	CODE('<', '<', SPECIAL_LEFTSHIFT), /* 0a */
	CODE('<', '=', SPECIAL_LTE), /* 0c */
	CODE('!', '=', SPECIAL_NOTEQUAL), /* 0e */
	CODE('%', '=', SPECIAL_MOD_ASSIGN), /* 0f */
	CODE('-', '-', SPECIAL_DECREMENT), /* 10 */
	CODE('-', '=', SPECIAL_SUB_ASSIGN), /* 11 */
	CODE('-', '>', SPECIAL_DEREFERENCE), /* 13 */
	CODE('=', '=', SPECIAL_EQUAL), /* 15 */
	CODE('&', '=', SPECIAL_AND_ASSIGN), /* 17 */
	CODE('*', '=', SPECIAL_MUL_ASSIGN), /* 18 */
	CODE('.', '.', SPECIAL_DOTDOT), /* 1a */
	CODE('+', '+', SPECIAL_INCREMENT), /* 1b */
	CODE('|', '=', SPECIAL_OR_ASSIGN), /* 1c */
	CODE('>', '=', SPECIAL_GTE), /* 1d */
	CODE('|', '|', SPECIAL_LOGICAL_OR), /* 1e */
	CODE('>', '>', SPECIAL_RIGHTSHIFT)  /* 1f */
#undef CODE
};

static int get_one_special(int c, stream_t *stream)
{
	struct token *token;
	int next, value, i;

	next = nextchar(stream);

	/*
	 * Check for numbers, strings, character constants, and comments
	 */
	switch (c) {
	case '.':
		if (next >= '0' && next <= '9')
			return get_one_number(c, next, stream);
		break;
	case '"':
		return eat_string(next, stream, TOKEN_STRING);
	case '\'':
		return eat_string(next, stream, TOKEN_CHAR);
	case '/':
		if (next == '/')
			return drop_stream_eoln(stream);
		if (next == '*')
			return drop_stream_comment(stream);
	}

	/*
	 * Check for combinations
	 */
	value = c;
	if (cclass[next + 1] & ValidSecond) {
		i = special_hash(c, next);
		if (hash_results[i][0] == c && hash_results[i][1] == next) {
			value = code[i];
			next = nextchar(stream);
			if (value >= SPECIAL_LEFTSHIFT &&
			    next == "==."[value - SPECIAL_LEFTSHIFT]) {
				value += 3;
				next = nextchar(stream);
			}
		}
	}

	/* Pass it on.. */
	token = stream->token;
	token_type(token) = TOKEN_SPECIAL;
	token->special = value;
	add_token(stream);
	return next;
}

#define IDENT_HASH_BITS (16)
#define IDENT_HASH_SIZE (1<<IDENT_HASH_BITS)
#define IDENT_HASH_MASK (IDENT_HASH_SIZE-1)

#define ident_hash_init(c)		(c)
#define ident_hash_add(oldhash,c)	((oldhash)*11 + (c))
#define ident_hash_end(hash)		((((hash) >> IDENT_HASH_BITS) + (hash)) & IDENT_HASH_MASK)

static struct ident *hash_table[IDENT_HASH_SIZE];
static int ident_hit, ident_miss;

void show_identifier_stats(void)
{
	int i;
	int distribution[100];

	fprintf(stderr, "identifiers: %d hits, %d misses\n",
		ident_hit, ident_miss);

	for (i = 0; i < 100; i++)
		distribution[i] = 0;

	for (i = 0; i < IDENT_HASH_SIZE; i++) {
		struct ident * ident = hash_table[i];
		int count = 0;

		while (ident) {
			count++;
			ident = ident->next;
		}
		if (count > 99)
			count = 99;
		distribution[count]++;
	}

	for (i = 0; i < 100; i++) {
		if (distribution[i])
			fprintf(stderr, "%2d: %d buckets\n", i, distribution[i]);
	}
}

static struct ident *alloc_ident(const char *name, int len)
{
	struct ident *ident = __alloc_ident(len);
	ident->symbols = NULL;
	ident->len = len;
	ident->tainted = 0;
	memcpy(ident->name, name, len);
	return ident;
}

static struct ident * insert_hash(struct ident *ident, unsigned long hash)
{
	ident->next = hash_table[hash];
	hash_table[hash] = ident;
	ident_miss++;
	return ident;
}

static struct ident *create_hashed_ident(const char *name, int len, unsigned long hash)
{
	struct ident *ident;
	struct ident **p;

	p = &hash_table[hash];
	while ((ident = *p) != NULL) {
		if (ident->len == (unsigned short) len) {
			if (memcmp(name, ident->name, len) != 0)
				goto next;

			ident_hit++;
			return ident;
		}
next:
		//misses++;
		p = &ident->next;
	}
	ident = alloc_ident(name, len);
	*p = ident;
	ident->next = NULL;
	ident_miss++;
	return ident;
}

static unsigned long hash_name(const char *name, int len)
{
	unsigned long hash;
	const unsigned char *p = (const unsigned char *)name;

	hash = ident_hash_init(*p++);
	while (--len) {
		unsigned int i = *p++;
		hash = ident_hash_add(hash, i);
	}
	return ident_hash_end(hash);
}

struct ident *hash_ident(struct ident *ident)
{
	return insert_hash(ident, hash_name(ident->name, ident->len));
}

struct ident *built_in_ident(const char *name)
{
	int len = strlen(name);
	return create_hashed_ident(name, len, hash_name(name, len));
}

struct token *built_in_token(int stream, struct ident *ident)
{
	struct token *token;

	token = __alloc_token_fast();
	token->pos.stream = stream;
	token_type(token) = TOKEN_IDENT;
	token->ident = ident;
	return token;
}

static int get_one_identifier(int c, stream_t *stream)
{
	struct token *token;
	struct ident *ident;
	unsigned long hash;
	char buf[4096];
	const char *name = buf;
	int len = 1;
	int next;
	int offset = stream->offset;
	int size = stream->size;

	hash = ident_hash_init(c);
	if (offset > 0 && offset < size &&
	    stream->buffer[offset - 1] == (unsigned char)c) {
		const unsigned char *start = stream->buffer + offset - 1;
		int limit = size;
		int i = offset;

		if (limit - (offset - 1) > (int)sizeof(buf))
			limit = offset - 1 + (int)sizeof(buf);
		while (i < limit) {
			unsigned char ch = stream->buffer[i];

			if (!(cclass[ch + 1] & (Letter | Digit)))
				break;
			hash = ident_hash_add(hash, ch);
			i++;
		}
		len = i - (offset - 1);
		if (i < size && len < (int)sizeof(buf)) {
			unsigned char ch = stream->buffer[i];

			if (ch != '\\' && ch != '\r' &&
			    ch != '\n' && ch != '\t') {
				name = (const char *)start;
				stream->offset = i + 1;
				stream->pos += len;
				next = ch;
				goto done_scan;
			}
			if (ch == '\n' || ch == '\t') {
				name = (const char *)start;
				stream->offset = i;
				stream->pos += len - 1;
				next = nextchar_slow(stream);
				goto done_scan;
			}
		}
		memcpy(buf, start, len);
		stream->offset = i;
		stream->pos += len - 1;
	} else {
		buf[0] = c;
	}
	for (;;) {
		next = nextchar(stream);
		if (!(cclass[next + 1] & (Letter | Digit)))
			break;
		if (len < (int)sizeof(buf)) {
			hash = ident_hash_add(hash, next);
			buf[len] = next;
			len++;
		}
	}
done_scan:
	if (cclass[next + 1] & Quote) {
		if (len == 1 && name[0] == 'L') {
			if (next == '\'')
				return eat_string(nextchar(stream), stream,
							TOKEN_WIDE_CHAR);
			else
				return eat_string(nextchar(stream), stream,
							TOKEN_WIDE_STRING);
		}
		if (len == 2 && name[0] == 'u' && name[1] == '8') {
			if (next == '\'')
				return eat_string(nextchar(stream), stream,
						  TOKEN_UTF8_CHAR);
			else
				return eat_string(nextchar(stream), stream,
						  TOKEN_UTF8_STRING);
		}
	}
	hash = ident_hash_end(hash);
	ident = create_hashed_ident(name, len, hash);

	/* Pass it on.. */
	token = stream->token;
	token_type(token) = TOKEN_IDENT;
	token->ident = ident;
	add_token(stream);
	return next;
}		

static int get_one_token(int c, stream_t *stream)
{
	long class = cclass[c + 1];
	if (class & Digit)
		return get_one_number(c, nextchar(stream), stream);
	if (class & Letter)
		return get_one_identifier(c, stream);
	return get_one_special(c, stream);
}

static struct token *setup_stream(stream_t *stream, int idx, int fd,
	unsigned char *buf, unsigned int buf_size)
{
	struct token *begin;

	stream->nr = idx;
	stream->line = 1;
	stream->newline = 1;
	stream->whitespace = 0;
	stream->pos = 0;

	stream->token = NULL;
	stream->fd = fd;
	stream->offset = 0;
	stream->size = buf_size;
	stream->cap = fd >= 0 ? BUFSIZE : buf_size;
	stream->alloc = false;
	stream->buffer = buf;

	begin = alloc_token(stream);
	token_type(begin) = TOKEN_STREAMBEGIN;
	stream->tokenlist = &begin->next;
	return begin;
}

static struct token *tokenize_stream(stream_t *stream)
{
	int c = nextchar(stream);
	while (c != EOF) {
		if (!isspace(c)) {
			struct token *token = alloc_token(stream);
			stream->token = token;
			stream->newline = 0;
			stream->whitespace = 0;
			c = get_one_token(c, stream);
			continue;
		}
		stream->whitespace = 1;
		c = nextchar(stream);
	}
	return mark_eof(stream);
}

struct token * tokenize_buffer(void *buffer, unsigned long size, struct token **endtoken)
{
	stream_t stream;
	struct token *begin;

	begin = setup_stream(&stream, 0, -1, buffer, size);
	*endtoken = tokenize_stream(&stream);
	return begin;
}

struct token * tokenize_stat(const struct position *pos, const char *name, int fd,
			     const struct stat *st, struct token *endtoken,
			     const char **next_path)
{
	struct token *begin, *end;
	stream_t stream;
	unsigned char buffer[BUFSIZE];
	int idx;

	idx = init_stream_stat(pos, name, fd, st, next_path);
	if (idx < 0) {
		// info(endtoken->pos, "File %s is const", name);
		return endtoken;
	}

	begin = setup_stream(&stream, idx, fd, buffer, 0);
	end = tokenize_stream(&stream);
	if (stream.alloc)
		free(stream.buffer);
	if (endtoken)
		end->next = endtoken;
	return begin;
}

struct token * tokenize(const struct position *pos, const char *name, int fd, struct token *endtoken, const char **next_path)
{
	return tokenize_stat(pos, name, fd, NULL, endtoken, next_path);
}
