import { parseTsv, formatTsv, parse, format } from "../csv.ts";

function rejected(run: () => unknown) {
  try {
    run();
  } catch (error) {
    if (error === "Invalid IANA TSV") {
      return;
    }
    throw error;
  }
  throw new Error("Expected Invalid IANA TSV");
}

const rows = parseTsv('Name\tText\r\ncafé\t"é😀"\r\n');
if (rows[1][1] !== '"é😀"') {
  throw new Error("TSV fields must remain literal Unicode text");
}
if (formatTsv(rows) !== 'Name\tText\ncafé\t"é😀"\n') {
  throw new Error("TSV generation must preserve fields and terminate lines");
}
rejected(() => parseTsv("A\tB\nx\ty"));
rejected(() => parseTsv("A\tB\nx\ty\tz\n"));
rejected(() =>
  formatTsv([
    ["A", "B"],
    ["x\ty", "z"]
  ])
);
rejected(() => formatTsv(null as any));
rejected(() => formatTsv([["A", "B"], null] as any));
rejected(() =>
  formatTsv([
    ["A", "B"],
    [null, "x"]
  ] as any)
);
const dialect = [["a\tb", 'c"d']];
if (JSON.stringify(parse(format(dialect, "\t"), "\t")) !== JSON.stringify(dialect)) {
  throw new Error("Quoted tab-delimited roundtrip changed");
}
print("PASS IANA TSV and quoted dialect core contracts");
