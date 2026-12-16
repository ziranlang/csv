#ifndef ZIRAN_CSV_RFC4180_H
#define ZIRAN_CSV_RFC4180_H

#include <stddef.h>

/* RFC 4180 section 2 ABNF, including its ASCII TEXTDATA range. The caller
   supplies code units so native byte buffers and ZX strings share one scanner. */
typedef struct {
  const void *context;
  size_t length;
  unsigned int (*read)(const void *context, size_t offset);
} ZxCsvSource;

typedef enum {
  ZX_CSV_VALID,
  ZX_CSV_CHARACTER,
  ZX_CSV_QUOTE,
  ZX_CSV_QUOTE_END,
  ZX_CSV_LINE_ENDING,
  ZX_CSV_COLUMNS
} ZxCsvCode;

typedef struct {
  ZxCsvCode code;
  size_t offset;
} ZxCsvDiagnostic;

static inline ZxCsvDiagnostic zx_csv_rfc4180_scan(const ZxCsvSource *source) {
  enum { START, PLAIN, QUOTED, CLOSED } state = START;

  size_t fields = 1, columns = 0;
  for (size_t i = 0; i < source->length; i++) {
    unsigned int ch = source->read(source->context, i);
    if (state == QUOTED) {
      if (ch == '"') {
        state = CLOSED;
      } else if (ch != '\r' && ch != '\n' && (ch < 32 || ch > 126)) {
        return (ZxCsvDiagnostic){ZX_CSV_CHARACTER, i};
      }
      continue;
    }
    if (ch == '"') {
      if (state == START || state == CLOSED) {
        state = QUOTED;
        continue;
      }
      return (ZxCsvDiagnostic){ZX_CSV_QUOTE, i};
    }
    if (ch == ',') {
      fields++;
      state = START;
    } else if (ch == '\r' || ch == '\n') {
      if (ch != '\r' || i + 1 >= source->length ||
          source->read(source->context, i + 1) != '\n') {
        return (ZxCsvDiagnostic){ZX_CSV_LINE_ENDING, i};
      }
      if (columns && columns != fields) {
        return (ZxCsvDiagnostic){ZX_CSV_COLUMNS, i};
      }
      columns = fields;
      fields = 1;
      state = START;
      i++;
      if (i + 1 == source->length) {
        return (ZxCsvDiagnostic){ZX_CSV_VALID, source->length};
      }
    } else {
      if (state == CLOSED) {
        return (ZxCsvDiagnostic){ZX_CSV_QUOTE_END, i};
      }
      if (ch < 32 || ch > 126) {
        return (ZxCsvDiagnostic){ZX_CSV_CHARACTER, i};
      }
      state = PLAIN;
    }
  }
  if (state == QUOTED) {
    return (ZxCsvDiagnostic){ZX_CSV_QUOTE_END, source->length};
  }
  if (columns && columns != fields) {
    return (ZxCsvDiagnostic){ZX_CSV_COLUMNS, source->length};
  }
  return (ZxCsvDiagnostic){ZX_CSV_VALID, source->length};
}

#endif
