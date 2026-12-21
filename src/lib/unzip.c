/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "unzip.h"
#include "uzlib.h"

static struct uzlib_uncomp st;
static uint8_t *out_start;
static const uint8_t *start; /* where this call's piece began */

int8_t unzip(const uint8_t *src, uint32_t *src_len, uint8_t **out, uint8_t *buf,
             uint32_t size, uint32_t *out_len, bool first)
{
	int header = 0;

	if (first) {
		uzlib_uncompress_init(&st, buf, size);
		out_start = buf;
		start = st.source = src;
		st.source_limit = src + *src_len;
		st.source_read_cb = 0;
		st.dest_start = st.dest = buf;
		st.dest_limit = buf + size;
		header = uzlib_zlib_parse_header(&st);
		if (header != TINF_DATA_ERROR)
			header = 0;
	}

	if (st.dest >= st.dest_limit)
		st.dest = st.dest_start;

	*out = out_start;
	int r = uzlib_uncompress(&st);
	*out_len = st.dest - st.dest_start;
	*src_len = st.source - start;
	start = st.source;

	return (int8_t)(r | header);
}
