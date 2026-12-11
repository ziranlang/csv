#include <math.h>
#include <ziran_value.h>

/* The exported functions mirror the historical native bindings one to one:
   same validation, same quoting, same row and field splitting. */

/* Building output strings appends through a binary counter so repeated
   concatenation stays balanced on runners that store flat strings. */
#define ROPE_LEVELS 32

typedef struct {
  zx_value value;
  int set;
} RopeLevel;

typedef struct {
  RopeLevel levels[ROPE_LEVELS];
  int used;
} Rope;

static void rope_init(Rope *rope) {
  for (int level = 0; level < ROPE_LEVELS; level++) {
    rope->levels[level].value = __zxv_empty_string();
    rope->levels[level].set = 0;
  }
  rope->used = 0;
}

static void rope_append(Rope *rope, zx_value piece) {
  int level = 0;
  while (level < ROPE_LEVELS && rope->levels[level].set) {
    piece = zxv_concat(rope->levels[level].value, piece);
    rope->levels[level].value = __zxv_empty_string();
    rope->levels[level].set = 0;
    level++;
  }
  if (level == ROPE_LEVELS) {
    level = ROPE_LEVELS - 1;
    piece = zxv_concat(rope->levels[level].value, piece);
    rope->levels[level].value = __zxv_empty_string();
    rope->levels[level].set = 0;
  }
  rope->levels[level].value = piece;
  rope->levels[level].set = 1;
  if (level + 1 > rope->used) {
    rope->used = level + 1;
  }
}

static zx_value rope_build(Rope *rope) {
  zx_value result = __zxv_empty_string();
  for (int level = rope->used - 1; level >= 0; level--) {
    if (rope->levels[level].set) {
      result = zxv_concat(result, rope->levels[level].value);
      rope->levels[level].value = __zxv_empty_string();
      rope->levels[level].set = 0;
    }
  }
  rope->used = 0;
  return result;
}

static void rope_span(Rope *rope, zx_value text, double first, double end) {
  for (double at = first; at < end; at++) {
    rope_append(rope, zxv_char((unsigned int)zxv_char_code(text, at)));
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
  Rope rope;
  rope_init(&rope);
  rope_span(&rope, text, first, end);
  return rope_build(&rope);
}

static zx_value read_field(zx_value text, double length, double *position,
                           double delimiter) {
  double at = *position;
  if (unit(text, at, length) != 34) {
    *position = field_end(text, length, at, delimiter);
    return span_string(text, at, *position);
  }

  Rope field;
  rope_init(&field);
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
  return rope_build(&field);
}

zx_value zx_csv_parse(zx_value text, zx_value delimiter_value) {
  if (!zxv_is_string(text)) {
    zxv_throw(zxv_string("csv.parse requires text and a delimiter"));
  }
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

static void append_field(Rope *out, zx_value field, double delimiter) {
  if (!needs_quotes(field, delimiter)) {
    rope_append(out, field);
    return;
  }
  rope_append(out, zxv_char(34));
  double length = zxv_length(field);
  double start = 0;
  for (double at = 0; at < length; at++) {
    if (zxv_char_code(field, at) == 34) {
      rope_span(out, field, start, at + 1);
      rope_append(out, zxv_char(34));
      start = at + 1;
    }
  }
  rope_span(out, field, start, length);
  rope_append(out, zxv_char(34));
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

zx_value zx_csv_format(zx_value rows, zx_value delimiter_value) {
  if (!zxv_is_array(rows)) {
    zxv_throw(zxv_string("csv.format requires rows and a delimiter"));
  }
  require_delimiter(delimiter_value, "csv.format");
  double delimiter = zxv_char_code(delimiter_value, 0);
  check_rows(rows);
  Rope out;
  rope_init(&out);
  double count = zxv_length(rows);
  for (double row = 0; row < count; row++) {
    if (row > 0) {
      rope_append(&out, zxv_char(10));
    }
    zx_value fields = zxv_get(rows, zxv_number(row));
    double columns = zxv_length(fields);
    for (double column = 0; column < columns; column++) {
      if (column > 0) {
        rope_append(&out, zxv_char((unsigned int)delimiter));
      }
      zx_value field = zxv_get(fields, zxv_number(column));
      if (zxv_is_string(field)) {
        append_field(&out, field, delimiter);
      } else {
        append_field(&out, zxv_to_string(field), delimiter);
      }
    }
  }
  return rope_build(&out);
}
