#include "zx/runtime.h"

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
  uint16_t *text;
  size_t length, capacity;
} Text;

typedef struct {
  ZxValue *items;
  size_t length, capacity;
} Values;

static void *grow(void *items, size_t *capacity, size_t needed, size_t size) {
  if (needed <= *capacity) {
    return items;
  }
  size_t next = *capacity ? *capacity : 16;
  while (next < needed) {
    next *= 2;
  }
  void *grown = realloc(items, next * size);
  if (!grown) {
    free(items);
    zx_error("csv: out of memory");
  }
  *capacity = next;
  return grown;
}

static void text_append(Text *text, const uint16_t *codes, size_t count) {
  text->text =
      grow(text->text, &text->capacity, text->length + count, sizeof *text->text);
  if (count) {
    memcpy(text->text + text->length, codes, count * sizeof *codes);
  }
  text->length += count;
}

static void values_push(Values *values, ZxValue value) {
  values->items =
      grow(values->items, &values->capacity, values->length + 1, sizeof *values->items);
  values->items[values->length++] = value;
}

static uint16_t delimiter_argument(const ZxValue *args, size_t count, size_t index,
                                   const char *name) {
  if (count <= index || args[index].type != ZX_STRING ||
      args[index].heap->length != 1) {
    zx_error("%s requires a one-character delimiter", name);
  }
  uint16_t delimiter = args[index].heap->text[0];
  if (delimiter == '"' || delimiter == '\r' || delimiter == '\n') {
    zx_error("%s cannot use a quote or line break as the delimiter", name);
  }
  return delimiter;
}

static bool line_break(uint16_t code) {
  return code == '\n' || code == '\r';
}

static size_t skip_line_break(const uint16_t *text, size_t length, size_t at) {
  if (text[at] == '\r' && at + 1 < length && text[at + 1] == '\n') {
    return at + 2;
  }
  return at + 1;
}

static size_t field_end(const uint16_t *text, size_t length, size_t at,
                        uint16_t delimiter) {
  while (at < length && text[at] != delimiter && !line_break(text[at])) {
    at++;
  }
  return at;
}

static ZxValue read_field(ZxRuntime *r, const uint16_t *text, size_t length,
                          size_t *position, uint16_t delimiter, Text *field) {
  size_t at = *position;
  if (text[at] != '"') {
    *position = field_end(text, length, at, delimiter);
    return zx_string(r, text + at, *position - at);
  }

  size_t start = ++at;
  field->length = 0;
  while (at < length) {
    if (text[at] != '"') {
      at++;
    } else if (at + 1 < length && text[at + 1] == '"') {
      text_append(field, text + start, at - start + 1);
      at += 2;
      start = at;
    } else {
      break;
    }
  }
  size_t after_quote = at < length ? at + 1 : at;
  *position = field_end(text, length, after_quote, delimiter);
  if (!field->length && *position == after_quote) {
    return zx_string(r, text + start, at - start);
  }
  text_append(field, text + start, at - start);
  text_append(field, text + after_quote, *position - after_quote);
  return zx_string(r, field->text, field->length);
}

static ZxValue parse(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t count) {
  (void)self;
  if (count < 1 || args[0].type != ZX_STRING) {
    zx_error("csv.parse requires text and a delimiter");
  }
  uint16_t delimiter = delimiter_argument(args, count, 1, "csv.parse");
  const uint16_t *text = args[0].heap->text;
  size_t length = args[0].heap->length;
  Values rows = {0}, row = {0};
  Text field = {0};
  size_t at = 0;
  while (at < length) {
    values_push(&row, read_field(r, text, length, &at, delimiter, &field));
    if (at < length && text[at] == delimiter) {
      at++;
      if (at == length) {
        values_push(&row, zx_string(r, NULL, 0));
      }
      continue;
    }
    values_push(&rows, zx_array(r, row.items, row.length));
    row.length = 0;
    if (at < length) {
      at = skip_line_break(text, length, at);
    }
  }
  if (row.length) {
    values_push(&rows, zx_array(r, row.items, row.length));
  }
  ZxValue result = zx_array(r, rows.items, rows.length);
  free(rows.items);
  free(row.items);
  free(field.text);
  return result;
}

static bool needs_quotes(const uint16_t *text, size_t length, uint16_t delimiter) {
  for (size_t at = 0; at < length; at++) {
    uint16_t code = text[at];
    if (code == delimiter || code == '"' || line_break(code)) {
      return true;
    }
  }
  return false;
}

static void check_rows(ZxValue rows) {
  for (size_t row = 0; row < rows.heap->length; row++) {
    ZxValue fields = rows.heap->items[row];
    if (fields.type != ZX_ARRAY) {
      zx_error("csv.format rows must be arrays");
    }
    for (size_t column = 0; column < fields.heap->length; column++) {
      int type = fields.heap->items[column].type;
      if (type != ZX_STRING && type != ZX_NUMBER) {
        zx_error("csv.format fields must be strings or numbers");
      }
    }
  }
}

static void append_field(Text *out, const uint16_t *text, size_t length,
                         uint16_t delimiter) {
  if (!needs_quotes(text, length, delimiter)) {
    text_append(out, text, length);
    return;
  }
  const uint16_t quote = '"';
  text_append(out, &quote, 1);
  size_t start = 0;
  for (size_t at = 0; at < length; at++) {
    if (text[at] == '"') {
      text_append(out, text + start, at - start + 1);
      text_append(out, &quote, 1);
      start = at + 1;
    }
  }
  text_append(out, text + start, length - start);
  text_append(out, &quote, 1);
}

static void append_number(Text *out, double value, uint16_t delimiter) {
  char number[128];
  uint16_t text[sizeof number];
  zx_format_number(value, number, sizeof number);
  size_t length = 0;
  while (number[length]) {
    text[length] = (unsigned char)number[length];
    length++;
  }
  append_field(out, text, length, delimiter);
}

static ZxValue format(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t count) {
  (void)self;
  if (count < 1 || args[0].type != ZX_ARRAY) {
    zx_error("csv.format requires rows and a delimiter");
  }
  uint16_t delimiter = delimiter_argument(args, count, 1, "csv.format");
  check_rows(args[0]);
  const uint16_t line_end = '\n';
  ZxHeap *rows = args[0].heap;
  Text out = {0};
  for (size_t row = 0; row < rows->length; row++) {
    if (row > 0) {
      text_append(&out, &line_end, 1);
    }
    ZxHeap *fields = rows->items[row].heap;
    for (size_t column = 0; column < fields->length; column++) {
      if (column > 0) {
        text_append(&out, &delimiter, 1);
      }
      ZxValue field = fields->items[column];
      if (field.type == ZX_STRING) {
        append_field(&out, field.heap->text, field.heap->length, delimiter);
      } else {
        append_number(&out, field.number, delimiter);
      }
    }
  }
  ZxValue result = zx_string(r, out.text, out.length);
  free(out.text);
  return result;
}

void zx_csv_register(ZxRuntime *r, void *platform) {
  (void)platform;
  zx_register_native(r, "csv.parse", parse);
  zx_register_native(r, "csv.format", format);
}
