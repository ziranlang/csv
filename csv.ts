import { native } from "ziran/host";

// Rows of fields from delimited text such as CSV or tab-separated clipboard
// cells. A field that starts with a quote may hold delimiters, line breaks and
// doubled quotes. LF, CRLF and CR end rows; a final line break adds no row.
export const parse: (text: string, delimiter: string) => string[][] =
  native("csv.parse");

// Delimited text with rows joined by LF. Fields holding the delimiter, a quote
// or a line break are quoted, with their quotes doubled.
export const format: (rows: string[][], delimiter: string) => string =
  native("csv.format");
