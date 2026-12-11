# csv

Delimited text: comma-separated files, tab-separated
clipboard cells and any other one-character delimiter. The logic is C
(`csv.c`) that compiles into ZX, so every runner executes the same code with
no host provider; `csv.ts` is the typed entry and `csv.c.d.ts` provides editor
declarations for the C imports.

```ts
import { format, parse } from "ziran/csv/csv";

parse('name,note\n"Smith, J","said ""hi"""\n', ",");
// [["name", "note"], ["Smith, J", 'said "hi"']]

format([["a", "b\tc"]], "\t");
// 'a\t"b\tc"'
```

- `parse(text, delimiter)` returns rows of string fields. A field that starts
  with `"` is quoted: it may hold delimiters, line breaks and `""` for a quote.
  LF, CRLF and CR end rows, and a final line break adds no empty row.
- `format(rows, delimiter)` joins fields with the delimiter and rows with LF.
  It quotes a field that holds the delimiter, a quote or a line break, and
  doubles its quotes. Numbers are written with the runtime's number text.

The delimiter must be one UTF-16 character other than a quote or a line break.
