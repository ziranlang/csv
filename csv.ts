import {
  zx_csv_parse,
  zx_csv_parse_media,
  zx_csv_parse_tsv_media,
  zx_csv_format,
  zx_csv_parse_rfc4180,
  zx_csv_format_rfc4180,
  zx_csv_parse_tsv,
  zx_csv_format_tsv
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

// IANA TSV selected BNF: a header and records with equal widths of at least
// two nonempty literal fields. Quotes are ordinary text, never escapes.
// Parse requires LF or CRLF on every line; format emits LF on every line.
// Tabs and line breaks inside field values cannot be encoded and throw.
export const parseTsv = zx_csv_parse_tsv as (text: string) => string[][];
export const formatTsv = zx_csv_format_tsv as (rows: string[][]) => string;

// Decoded text and explicit MIME parameter values (case insensitive).
export const parseCsvMedia = zx_csv_parse_media as (
  text: string,
  charset: string,
  header: string
) => { header: string[]; records: string[][] };
export const parseTsvMedia = zx_csv_parse_tsv_media as (
  text: string,
  charset: string,
  encoding: string
) => string[][];
