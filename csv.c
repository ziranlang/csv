#include "../text/rope.h"
#include "csv_rfc4180.h"
#include <math.h>
#include <ziran_value.h>

/* The exported functions mirror the historical native bindings one to one:
   same validation, same quoting, same row and field splitting. */

static void rope_span(ZxRope *rope, zx_value text, double first, double end) {
  for (double at = first; at < end; at++) {
    zx_rope_append(rope, zxv_char((unsigned int)zxv_char_code(text, at)));
  }
}

static double unit(zx_value text, double at, double length) {
  return at < length ? zxv_char_code(text, at) : 0;
}

static void require_delimiter(zx_value delimiter, const char *name) {
  if (!zxv_is_string(delimiter) || zxv_length(delimiter) != 1) {
    zxv_throw(zxv_concat(zxv_string(name),
                         zxv_string(" requires a one-character delimiter")));
  }
  double code = zxv_char_code(delimiter, 0);
  if (code == 34 || code == 13 || code == 10) {
    zxv_throw(
        zxv_concat(zxv_string(name),
                   zxv_string(" cannot use a quote or line break as the delimiter")));
  }
}

static int line_break(double code) {
  return code == 10 || code == 13;
}

static double skip_line_break(zx_value text, double length, double at) {
  if (unit(text, at, length) == 13 && at + 1 < length &&
      unit(text, at + 1, length) == 10) {
    return at + 2;
  }
  return at + 1;
}

static double field_end(zx_value text, double length, double at, double delimiter) {
  while (at < length) {
    double code = unit(text, at, length);
    if (code == delimiter || line_break(code)) {
      break;
    }
    at++;
  }
  return at;
}

static zx_value span_string(zx_value text, double first, double end) {
  ZxRope rope;
  zx_rope_init(&rope);
  rope_span(&rope, text, first, end);
  return zx_rope_build(&rope);
}

static zx_value read_field(zx_value text, double length, double *position,
                           double delimiter) {
  double at = *position;
  if (unit(text, at, length) != 34) {
    *position = field_end(text, length, at, delimiter);
    return span_string(text, at, *position);
  }

  ZxRope field;
  zx_rope_init(&field);
  at++;
  double start = at;
  int doubled = 0;
  while (at < length) {
    double code = unit(text, at, length);
    if (code != 34) {
      at++;
      continue;
    }
    if (at + 1 < length && unit(text, at + 1, length) == 34) {
      rope_span(&field, text, start, at + 1);
      doubled = 1;
      at += 2;
      start = at;
      continue;
    }
    break;
  }
  double closing = at;
  double after_quote = at < length ? at + 1 : at;
  *position = field_end(text, length, after_quote, delimiter);
  if (!doubled && *position == after_quote) {
    return span_string(text, start, closing);
  }
  rope_span(&field, text, start, closing);
  rope_span(&field, text, after_quote, *position);
  return zx_rope_build(&field);
}

zx_value zx_csv_parse(zx_value text, zx_value delimiter_value) {
  if (!zxv_is_string(text)) {
    zxv_throw(zxv_string("csv.parse requires text and a delimiter"));
  }
  text = zxv_to_string(text);
  require_delimiter(delimiter_value, "csv.parse");
  double delimiter = zxv_char_code(delimiter_value, 0);
  double length = zxv_length(text);
  zx_value rows = zxv_array();
  zx_value row = zxv_array();
  double at = 0;
  while (at < length) {
    zx_value field = read_field(text, length, &at, delimiter);
    zxv_set(row, zxv_number(zxv_length(row)), field);
    if (at < length && unit(text, at, length) == delimiter) {
      at++;
      if (at == length) {
        zxv_set(row, zxv_number(zxv_length(row)), __zxv_empty_string());
      }
      continue;
    }
    zxv_set(rows, zxv_number(zxv_length(rows)), row);
    row = zxv_array();
    if (at < length) {
      at = skip_line_break(text, length, at);
    }
  }
  if (zxv_length(row)) {
    zxv_set(rows, zxv_number(zxv_length(rows)), row);
  }
  return rows;
}

static int needs_quotes(zx_value text, double delimiter) {
  double length = zxv_length(text);
  for (double at = 0; at < length; at++) {
    double code = zxv_char_code(text, at);
    if (code == delimiter || code == 34 || line_break(code)) {
      return 1;
    }
  }
  return 0;
}

static void append_field(ZxRope *out, zx_value field, double delimiter) {
  if (!needs_quotes(field, delimiter)) {
    zx_rope_append(out, field);
    return;
  }
  zx_rope_append(out, zxv_char(34));
  double length = zxv_length(field);
  double start = 0;
  for (double at = 0; at < length; at++) {
    if (zxv_char_code(field, at) == 34) {
      rope_span(out, field, start, at + 1);
      zx_rope_append(out, zxv_char(34));
      start = at + 1;
    }
  }
  rope_span(out, field, start, length);
  zx_rope_append(out, zxv_char(34));
}

static void check_rows(zx_value rows) {
  double count = zxv_length(rows);
  for (double row = 0; row < count; row++) {
    zx_value fields = zxv_get(rows, zxv_number(row));
    if (!zxv_is_array(fields)) {
      zxv_throw(zxv_string("csv.format rows must be arrays"));
    }
    double columns = zxv_length(fields);
    for (double column = 0; column < columns; column++) {
      zx_value field = zxv_get(fields, zxv_number(column));
      if (!zxv_is_string(field) && !zxv_is_number(field)) {
        zxv_throw(zxv_string("csv.format fields must be strings or numbers"));
      }
    }
  }
}

static zx_value format_rows(zx_value rows, zx_value delimiter_value, int rfc) {
  if (!zxv_is_array(rows)) {
    zxv_throw(zxv_string("csv.format requires rows and a delimiter"));
  }
  require_delimiter(delimiter_value, "csv.format");
  double delimiter = zxv_char_code(delimiter_value, 0);
  check_rows(rows);
  double expected =
      rfc && zxv_length(rows) ? zxv_length(zxv_get(rows, zxv_number(0))) : 0;
  ZxRope out;
  zx_rope_init(&out);
  double count = zxv_length(rows);
  for (double row = 0; row < count; row++) {
    if (row > 0) {
      if (rfc) {
        zx_rope_append(&out, zxv_char(13));
      }
      zx_rope_append(&out, zxv_char(10));
    }
    zx_value fields = zxv_get(rows, zxv_number(row));
    double columns = zxv_length(fields);
    if (rfc && (!columns || columns != expected)) {
      zxv_throw(zxv_string("csv.formatRfc4180 requires equal nonempty rows"));
    }
    for (double column = 0; column < columns; column++) {
      if (column > 0) {
        zx_rope_append(&out, zxv_char((unsigned int)delimiter));
      }
      zx_value field = zxv_get(fields, zxv_number(column));
      if (rfc && columns == 1 && zxv_is_string(field) && !zxv_length(field)) {
        zx_rope_append(&out, zxv_string("\"\""));
      } else if (zxv_is_string(field)) {
        append_field(&out, field, delimiter);
      } else {
        append_field(&out, zxv_to_string(field), delimiter);
      }
    }
  }
  return zx_rope_build(&out);
}

zx_value zx_csv_format(zx_value rows, zx_value delimiter_value) {
  return format_rows(rows, delimiter_value, 0);
}

static unsigned int csv_source_unit(const void *context, size_t offset) {
  return (unsigned int)zxv_char_code(*(const zx_value *)context, (double)offset);
}

static void require_rfc4180(zx_value text) {
  if (!zxv_is_string(text)) {
    zxv_throw(zxv_string("csv.parseRfc4180 requires a string"));
  }
  ZxCsvSource source = {&text, (size_t)zxv_length(text), csv_source_unit};
  ZxCsvDiagnostic result = zx_csv_rfc4180_scan(&source);
  if (result.code != ZX_CSV_VALID) {
    zxv_throw(zxv_string("Invalid RFC 4180 CSV"));
  }
}

zx_value zx_csv_parse_rfc4180(zx_value text) {
  require_rfc4180(text);
  return zx_csv_parse(text, zxv_string(","));
}

zx_value zx_csv_format_rfc4180(zx_value rows) {
  zx_value text = format_rows(rows, zxv_string(","), 1);
  require_rfc4180(text);
  return text;
}

/* IANA text/tab-separated-values, selected BNF profile: a name line and at
   least one record, equal widths, nonempty literal fields. LF and CRLF are
   accepted EOL encodings; generation uses LF. Quotes never escape separators.
   Reuse the existing C99 string/rope primitives, not the quoted CSV reader. */
static void invalid_tsv(void) {
  zxv_throw(zxv_string("Invalid IANA TSV"));
}

zx_value zx_csv_parse_tsv(zx_value text) {
  if (!zxv_is_string(text)) {
    invalid_tsv();
  }
  /* Lua supplies UTF-8 byte strings; normalize once before scalar iteration. */
  text = zxv_to_string(text);
  double length = zxv_length(text);
  double at = 0;
  double width = 0;
  zx_value rows = zxv_array();
  while (at < length) {
    zx_value row = zxv_array();
    for (;;) {
      double end = field_end(text, length, at, 9);
      if (end == at || end == length) {
        invalid_tsv();
      }
      zxv_set(row, zxv_number(zxv_length(row)), span_string(text, at, end));
      at = end;
      if (unit(text, at, length) == 9) {
        at++;
        continue;
      }
      if (unit(text, at, length) == 13 && unit(text, at + 1, length) != 10) {
        invalid_tsv();
      }
      at = skip_line_break(text, length, at);
      break;
    }
    double columns = zxv_length(row);
    if (columns < 2 || (width && width != columns)) {
      invalid_tsv();
    }
    width = columns;
    zxv_set(rows, zxv_number(zxv_length(rows)), row);
  }
  if (zxv_length(rows) < 2) {
    invalid_tsv();
  }
  return rows;
}

zx_value zx_csv_format_tsv(zx_value rows) {
  if (!zxv_is_array(rows) || zxv_length(rows) < 2) {
    invalid_tsv();
  }
  zx_value header = zxv_get(rows, zxv_number(0));
  if (!zxv_is_array(header)) {
    invalid_tsv();
  }
  double width = zxv_length(header);
  if (width < 2) {
    invalid_tsv();
  }
  ZxRope out;
  zx_rope_init(&out);
  double count = zxv_length(rows);
  for (double row = 0; row < count; row++) {
    zx_value fields = zxv_get(rows, zxv_number(row));
    if (!zxv_is_array(fields) || zxv_length(fields) != width) {
      invalid_tsv();
    }
    for (double column = 0; column < width; column++) {
      zx_value value = zxv_get(fields, zxv_number(column));
      if (!zxv_is_string(value) && !zxv_is_number(value)) {
        invalid_tsv();
      }
      zx_value field = zxv_to_string(value);
      double length = zxv_length(field);
      if (!length || field_end(field, length, 0, 9) != length) {
        invalid_tsv();
      }
      if (column) {
        zx_rope_append(&out, zxv_char(9));
      }
      zx_rope_append(&out, field);
    }
    zx_rope_append(&out, zxv_char(10));
  }
  return zx_rope_build(&out);
}

/* Media parameters apply to decoded strings. Compare ASCII tokens without
   changing the payload, including the case of column names. */
static int token_is(zx_value value, const char *lower) {
  if (!zxv_is_string(value)) {
    return 0;
  }
  double length = zxv_length(value);
  int i = 0;
  for (; lower[i]; i++) {
    double code = unit(value, i, length);
    if (code >= 'A' && code <= 'Z') {
      code += 32;
    }
    if (code != lower[i]) {
      return 0;
    }
  }
  return length == i;
}

/* Classify Unicode scalars as TEXTDATA only in the UTF-8 media profile.
   The strict ABNF scanner and the parser's original input remain unchanged. */
static unsigned int unicode_unit(const void *context, size_t offset) {
  unsigned int code = csv_source_unit(context, offset);
  return code > 127 ? 'x' : code;
}

zx_value zx_csv_parse_media(zx_value text, zx_value charset, zx_value header) {
  int present = token_is(header, "present");
  int unicode = token_is(charset, "utf-8");
  if (!zxv_is_string(text) || (!unicode && !token_is(charset, "us-ascii")) ||
      (!present && !token_is(header, "absent"))) {
    zxv_throw(zxv_string("Invalid CSV media parameters"));
  }
  text = zxv_to_string(text);
  ZxCsvSource source = {&text, (size_t)zxv_length(text), csv_source_unit};
  if (unicode) {
    source.read = unicode_unit;
  }
  if (zx_csv_rfc4180_scan(&source).code != ZX_CSV_VALID) {
    zxv_throw(zxv_string("Invalid RFC 4180 CSV"));
  }
  zx_value rows = zx_csv_parse(text, zxv_string(","));
  zx_value records = zxv_array();
  if (present && zxv_length(rows) < 2) {
    zxv_throw(zxv_string("Missing CSV records"));
  }
  for (double i = present; i < zxv_length(rows); i++) {
    zxv_set(records, zxv_number(i - present), zxv_get(rows, zxv_number(i)));
  }
  zx_value result = zxv_object();
  zxv_set(result, zxv_string("header"),
          present ? zxv_get(rows, zxv_number(0)) : zxv_array());
  zxv_set(result, zxv_string("records"), records);
  return result;
}

zx_value zx_csv_parse_tsv_media(zx_value text, zx_value charset, zx_value encoding) {
  int ascii = token_is(charset, "us-ascii");
  int seven = token_is(encoding, "7bit");
  if (!zxv_is_string(text) || (!ascii && !token_is(charset, "utf-8")) ||
      (!seven && !token_is(encoding, "8bit"))) {
    invalid_tsv();
  }
  text = zxv_to_string(text);
  for (double i = 0; i < zxv_length(text); i++) {
    double code = zxv_char_code(text, i);
    if (!code || ((ascii || seven) && code > 127)) {
      invalid_tsv();
    }
  }
  return zx_csv_parse_tsv(text);
}
