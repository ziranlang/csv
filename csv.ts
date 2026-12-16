import {
  zx_csv_parse,
  zx_csv_format,
  zx_csv_parse_rfc4180,
  zx_csv_format_rfc4180
} from "./csv.c";

// Rows of fields from delimited text such as CSV or tab-separated clipboard
// cells. A field that starts with a quote may hold delimiters, line breaks and
// doubled quotes. LF, CRLF and CR end rows; a final line break adds no row.
export const parse = zx_csv_parse as (text: string, delimiter: string) => string[][];

// Delimited text with rows joined by LF. Fields holding the delimiter, a quote
// or a line break are quoted, with their quotes doubled.
export const format = zx_csv_format as (rows: string[][], delimiter: string) => string;

// Explicit RFC 4180 ASCII grammar with CRLF records and equal field counts.
export const parseRfc4180 = zx_csv_parse_rfc4180 as (text: string) => string[][];
export const formatRfc4180 = zx_csv_format_rfc4180 as (rows: string[][]) => string;
