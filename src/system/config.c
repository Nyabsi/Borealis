/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "board_def.h"
#include "device.h"
#include "config.h"
#include "fault.h"
#include "listener.h"
#include "FreeRTOS.h"
#include "task.h"
#include "debug.h"
#include <string.h>
#include "unzip.h"
#include "utils.h"
#define JSON_IMPLEMENTATION
#include "json.h"
#include "config_types.h"

#define STORE_SIZE 0xC00u
#define STORE_MARK 0x0C1A55EDu

/* the store holds mark, version, then for each setting a struct entry, the name, the value;
 * INT8 to UNSIGNED are kept as NUMBER */
enum {
	FLAG = 1,
	CHAR = 2,
	INT8 = 3,
	UINT8 = 4,
	INT16 = 5,
	UINT16 = 6,
	NUMBER = 7,
	UNSIGNED = 8,
	FLOAT = 9,
	STRING = 10
};

/* a header read at the end may reach past STORE_SIZE */
static uint8_t store[STORE_SIZE + sizeof(struct entry)]
	__attribute__((aligned(4)));

static struct {
	uint32_t *head;
	struct entry *first;
} where = { (uint32_t *)(void *)store, (struct entry *)(void *)(store + 8) };

static uint32_t hash(const char *s)
{
	uint32_t h = 0;

	for (; *s; s++) {
		char c = *s >= 'A' && *s <= 'Z' ? *s + 32 : *s;

		h += (uint8_t)c;
		h += h << 10;
		h ^= h >> 6;
	}

	h += h << 3;
	h ^= h >> 11;
	h += h << 15;
	return h;
}

static uint32_t entry_size(const struct entry *e)
{
	return e ? e->name_len + e->size + 12u : 0;
}

static uint8_t *value_of(struct entry *e)
{
	return (uint8_t *)e + 12 + e->name_len;
}

static struct entry *next(struct entry *e)
{
	struct entry *n =
		e ? (struct entry *)(void *)((uint8_t *)e + entry_size(e)) :
		    where.first;
	if ((uint32_t)((uint8_t *)n - store) > STORE_SIZE || n->size == 0)
		return 0;
	return n;
}

static uint8_t *end(void) /* where the next one goes */
{
	struct entry *last = where.first;

	for (struct entry *e = next(0); e; e = next(e))
		last = e;
	return last->size == 0 ? (uint8_t *)last :
	                         (uint8_t *)last + entry_size(last);
}

static uint32_t room(void)
{
	int32_t used = (int32_t)(end() - store);
	return used > (int32_t)STORE_SIZE ? 0 : STORE_SIZE - (uint32_t)used;
}

static void store_ready(void)
{
	if (where.head[0] == STORE_MARK)
		return;

	memset(store, 0, STORE_SIZE);
	where.head[0] = STORE_MARK;
	where.head[1] = 1;
}

static struct entry *find(const char *name) /* by the hash only */
{
	uint32_t h = hash(name);
	struct entry *e = next(0);
	while (e && e->hash != h)
		e = next(e);
	return e;
}

static void take_out(const char *name)
{
	struct entry *e = find(name);
	if (!e)
		return;

	struct entry *n = next(e);
	uint32_t size = entry_size(e),
		 keep = n ? STORE_SIZE - (uint32_t)((uint8_t *)n - store) : 0;
	memmove(e, n ? (void *)n : (void *)e, keep);
	memset((uint8_t *)e + keep, 0, size);
}

__attribute__((noinline, used)) static uint32_t
add(const char *name, const void *value, uint16_t type)
{
	uint32_t v;

	FAIL_IF(!name);
	FAIL_IF(!value);
	store_ready();
	take_out(name);

	if (type >= INT8 && type <= UNSIGNED) {
		const uint8_t *p = value;

		switch (type) {
		case INT8:
			v = (uint32_t)(int32_t)(int8_t)p[0];
			break;
		case UINT8:
			v = p[0];
			break;
		case INT16: {
			int16_t x;

			memcpy(&x, p, 2);
			v = (uint32_t)(int32_t)x;
			break;
		}
		case UINT16: {
			uint16_t x;

			memcpy(&x, p, 2);
			v = x;
			break;
		}
		default:
			memcpy(&v, p, 4);
			break;
		}

		type = NUMBER;
		value = &v;
	}

	uint8_t *at = end();
	struct entry h = { hash(name), (uint16_t)(strlen(name) + 1), type, 0 };
	h.size = type >= FLAG && type <= UINT8   ? 1 :
	         type <= UINT16 && type >= INT16 ? 2 :
	         type >= NUMBER && type <= FLOAT ? 4 :
	         type == STRING                  ? strlen(value) + 1 :
	                                           0;

	if (entry_size(&h) > room()) {
		debug_log("Config: no room\n");
		return 1;
	}

	memcpy(at, &h, 12);
	strcpy((char *)at + 12, name);
	memcpy(at + 12 + h.name_len, value, h.size);

	return 0;
}

__attribute__((noinline, used)) static uint32_t text_number(const char *s,
                                                            uint32_t base)
{
	uint32_t v = 0;
	int32_t sign = 1;

	if (!s)
		return 0;

	uint8_t c = (uint8_t)*s++;
	while (c == ' ' || (c >= 9 && c <= 13))
		c = (uint8_t)*s++;
	if (c == '-') {
		sign = -1;
		c = (uint8_t)*s++;
	} else if (c == '+')
		c = (uint8_t)*s++;
	if (base == 2 || base == 8 || base == 10) {
		while (c >= '0' && c <= '9') {
			v = v * base + (c - '0');
			c = (uint8_t)*s++;
		}
	} else if (base == 16) {
		if (c == '0' && (*s == 'x' || *s == 'X')) {
			c = (uint8_t)s[1];
			s += 2;
		}

		while (!(c == ' ' || (c >= 9 && c <= 13))) {
			uint32_t d;

			if (c >= '0' && c <= '9')
				d = c - '0';
			else if (c >= 'A' && c <= 'Z')
				d = c - 0x37u;
			else if (c >= 'a' && c <= 'z')
				d = c - 0x57u;
			else
				break;

			v = v * base + d;
			c = (uint8_t)*s++;
		}
	}

	return v * (uint32_t)sign;
}

uint32_t config_int(const char *name, uint32_t otherwise)
{
	struct entry *e = find(name);
	if (!e)
		return otherwise;

	uint8_t *p = value_of(e);
	switch (e->type) {
	case FLAG:
	case CHAR:
	case INT8:
	case UINT8:
		return (uint32_t)(int32_t)(int8_t)p[0];
	case INT16:
	case UINT16: {
		int16_t x;

		memcpy(&x, p, 2);
		return (uint32_t)(int32_t)x;
	}
	case NUMBER:
	case UNSIGNED: {
		uint32_t x;

		memcpy(&x, p, 4);
		return x;
	}
	case FLOAT: {
		float f;

		memcpy(&f, p, 4);
		return (uint32_t)(f != f             ? 0 :
		                  f >= 2147483648.0f ? INT32_MAX :
		                  f < -2147483648.0f ? INT32_MIN :
		                                       (int32_t)f);
	}
	case STRING: {
		const char *t = (const char *)p;
		return text_number(t, !strncmp(t, "0x", 2) ? 16 :
		                      !strncmp(t, "0b", 2) ? 2 :
		                                             10);
	}
	default:
		return otherwise;
	}
}

bool config_has(const char *name)
{
	return find(name) != 0;
}

__attribute__((used, retain, noinline)) uint32_t
config_get_text(const char *name, char *to, uint32_t n)
{
	struct entry *e = find(name);
	if (!e)
		return 3;
	if (e->type != STRING) {
		to[0] = 0;
		return 5;
	}

	strncpy(to, (const char *)value_of(e), n);
	return 0;
}

const char *config_text(const char *name)
{
	struct entry *e = find(name);
	return e && e->type == STRING ? (const char *)value_of(e) : "";
}

float config_float(const char *name, float otherwise)
{
	struct entry *e = find(name);
	if (!e || e->type == 0 || e->type > 10)
		return otherwise;
	if (e->type == FLOAT) {
		float f;

		memcpy(&f, value_of(e), 4);
		return f;
	}

	return (float)(int32_t)config_int(name, 0);
}

void config_set(const char *name, uint32_t v)
{
	add(name, &v, NUMBER);
}

void config_set_float(const char *name, float v)
{
	add(name, &v, FLOAT);
}

void config_remove(const char *name)
{
	take_out(name);
}

void config_board_defaults(void)
{
	static const struct {
		const char *name;
		uint8_t type;
		uint32_t v;
		const char *text;
	} d[] = { BOARD_DEFAULTS };

	for (unsigned i = 0; i < sizeof d / sizeof *d; i++)
		add(d[i].name,
		    d[i].type == STRING ? (const void *)d[i].text : &d[i].v,
		    d[i].type);
}

static uint32_t json_int(const char *t, uint32_t len)
{
	uint32_t v = 0;

	if (!t || !len)
		return 0;
	for (uint8_t i = t[0] == '-' || t[0] == '+'; i < len; i++)
		if ((uint8_t)(t[i] - '0') <= 9)
			v = v * 10 + (uint8_t)(t[i] - '0');
	return v;
}

static bool json_minus(const char *t, uint32_t len)
{
	return t && len && t[0] == '-';
}

__attribute__((noinline, used)) static uint32_t
json_float(float *out, const char *str, uint32_t len)
{
/* no fused multiply-add, it rounds differently */
#pragma clang fp contract(off)

	struct {
		const char *str;
		uint32_t len;
	} n[3] = { { 0, 0 } }, *w = &n[0];

	const char *c = str;
	if (!out || !str || !len)
		return 0;

	n[0].str = str;
	for (; len; c++, len--) {
		if ((uint8_t)(*c - '0') <= 9 || *c == '-' || *c == '+')
			continue;
		if (*c == '.') {
			if (n[1].str || n[2].str)
				return 0;

			w->len = (uint32_t)(c - w->str);
			n[1].str = c + 1;
			w = &n[1];
		} else if (*c == 'e' || *c == 'E') {
			if (n[2].str)
				return 0;

			w->len = (uint32_t)(c - w->str);
			n[2].str = c + 1;
			w = &n[2];
		} else if (*c == ' ' || *c == '\t' || *c == '\r' || *c == '\n')
			len = 1;
		else
			return 0;
	}

	w->len = (uint32_t)(c - w->str);
	float whole = (float)(int32_t)json_int(n[0].str, n[0].len), frac = 0.0f,
	      m = 0.1f;

	if (n[1].str && n[1].len)
		for (uint32_t k = 0; k < n[1].len; k++) {
			uint8_t d = (uint8_t)(n[1].str[k] - '0');
			if (d <= 9) {
				frac += (float)(int32_t)d * m;
				m *= 0.1f;
			}
		}
	float e = (float)(int32_t)json_int(n[2].str, n[2].len);
	bool eneg = json_minus(n[2].str, n[2].len),
	     neg = json_minus(n[0].str, n[0].len);
	float scale = 1.0f, b = 10.0f;

	for (uint32_t k = (uint32_t)e; k; k >>= 1, b *= b)
		if (k & 1)
			scale *= b;
	if (eneg)
		scale = 1.0f / scale;

	*out = (float)(neg ? -1 : 1) * (whole + frac) * scale;
	return 3;
}

static uint32_t from_json(const struct json_pair *p)
{
	char name[32], text[32];
	float f;

	json_cpy(name, sizeof name, &p->name);
	const char *v = p->value.str;
	uint32_t len = (uint32_t)p->value.len;

	switch (p->value.type) {
	case JSON_STRING:
		json_cpy(text, sizeof text, &p->value);
		return add(name, text, STRING);
	case JSON_NUMBER:
		return json_float(&f, v, len) == 3 ? add(name, &f, FLOAT) : 5;
	case JSON_TRUE:
	case JSON_FALSE: {
		uint8_t yes;

		if (!strncmp(v, "true", 4) || !strncmp(v, "TRUE", 4))
			yes = 1;
		else if (!strncmp(v, "false", 5) || !strncmp(v, "FALSE", 5))
			yes = 0;
		else
			return 5;
		return add(name, &yes, FLAG);
	}
	default:
		return 0;
	}
}

#define STORED ((const uint8_t *)0x0047C000)
#define MAP_USED (*(const volatile uint32_t *)(0x0047E000 + 4 * 0x28 + 0x20))

/* shared, see work_area_take() */
uint8_t work_area[WORK_AREA] __attribute__((aligned(4)));

static __attribute__((noinline)) uint32_t read_json(const char *text)
{
	struct json_pair p, q;
	uint32_t err = 0;

	for (struct json_iter i = json_begin(text, strlen(text) + 1);;) {
		i = json_parse(&p, &i);
		if (i.err)
			break;

		char name[16];
		if (p.value.type != JSON_OBJECT)
			continue;

		json_cpy(name, sizeof name, &p.name);
		if (strncmp(name, "firmware_config", 15))
			continue;

		debug_log("Config: load JSON\n");
		struct json_iter j = json_begin(p.value.str, p.value.len);
		for (j = json_parse(&q, &j); !j.err; j = json_parse(&q, &j))
			err |= from_json(&q);
	}

	if (err)
		debug_log("Config: JSON err\n");
	return err;
}

static __attribute__((noinline)) uint32_t load(void)
{
	uint32_t used = MAP_USED;

	if (used == 0 || used == 0xFFFFFFFF)
		return 10;

	/* neither used nor closed */
	device_open("flash_mcu");
	uint8_t *buf = work_area_take(WORK_AREA), *text;
	uint32_t n;
	/* 1 when unpacked in one go */
	if (unzip(STORED + 2, &used, &text, buf, WORK_AREA, &n, true) != 1) {
		debug_log("JSON: unzip err\n");
		work_area_give(buf);
		return 1;
	}

	uint32_t r = read_json((const char *)text);
	work_area_give(buf);

	return r;
}

/* never read */
static volatile bool load_failed;

void config_load(void)
{
	if (load()) {
		debug_log("JSON: load err\n");
		config_tell_load_failed();
		load_failed = true;
	}
}

void config_print(void)
{
	int i = 0;

	store_ready();
	struct entry *e = next(0);
	debug_log("Config: %i of %i bytes\n", (int)(STORE_SIZE - room()),
	          (int)STORE_SIZE);

	for (; e; e = next(e), i++) {
		const char *name = (const char *)e + 12;

		debug_log("%-3i: %-32s\t(0x%08X) = ", i,
		          strlen(name) ? name : "-REMOVED-", (unsigned)e->hash);
		uint8_t *p = value_of(e);
		int8_t c8 = (int8_t)p[0];
		int16_t s16;
		uint16_t u16;
		uint32_t u32;
		float f;
		memcpy(&s16, p, 2);
		memcpy(&u16, p, 2);
		memcpy(&u32, p, 4);
		memcpy(&f, p, 4);

		switch (e->type) {
		case FLAG:
			debug_log("%s\n", p[0] ? "TRUE" : "FALSE");
			break;
		case CHAR:
			debug_log("'%c'\n", p[0]);
			break;
		case INT8:
			debug_log("%i (0x%02X)\n", c8, c8);
			break;
		case UINT8:
			debug_log("%i (0x%02X)\n", p[0], p[0]);
			break;
		case INT16:
			debug_log("%i (0x%04X)\n", s16, s16);
			break;
		case UINT16:
			debug_log("%i (0x%04X)\n", u16, u16);
			break;
		case NUMBER:
			debug_log("%i (0x%08X)\n", (int)u32, (unsigned)u32);
			break;
		case UNSIGNED:
			debug_log("%u (0x%08X)\n", (unsigned)u32,
			          (unsigned)u32);
			break;
		case FLOAT:
			debug_log("%f\n", (double)f);
			break;
		case STRING:
			debug_log("\"%s\"\n", (const char *)p);
			break;
		default:
			debug_log("?? (Unknown)\n");
			break;
		}
	}
}

static int32_t settings_list = -1;

bool config_listen(void (*f)(uint32_t), uint32_t events)
{
	vTaskSuspendAll();
	if (settings_list == -1)
		settings_list = listener_new();

	xTaskResumeAll();
	return listener_add(settings_list, f, events);
}

void config_tell_load_failed(void)
{
	listener_post(settings_list, CONFIG_LOAD_FAILED);
}
