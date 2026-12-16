#!/usr/bin/env python3
"""Compare the C99 scanner with the RFC ABNF and independent CSV generation."""
import csv
import ctypes
import io
import itertools
import os
from pathlib import Path
import random
import re
import shlex
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
TEXT = rb'[\x20-\x21\x23-\x2b\x2d-\x7e]'
FIELD = rb'(?:' + TEXT + rb'*|"(?:' + TEXT + rb'|,|\r|\n|"")*")'
RECORD = FIELD + rb'(?:,' + FIELD + rb')*'
FILE = re.compile(RECORD + rb'(?:\r\n' + RECORD + rb')*(?:\r\n)?')


def expected(data):
    if FILE.fullmatch(data) is None:
        return False
    rows = list(csv.reader(io.StringIO(data.decode('ascii'), newline=''), strict=True))
    widths = {len(row) if row else 1 for row in rows}
    return len(widths) <= 1


def main():
    with tempfile.TemporaryDirectory(prefix='ziran-csv-profile-') as directory:
        folder = Path(directory)
        source = folder / 'probe.c'
        source.write_text('''#include "csv_rfc4180.h"
static unsigned int read_unit(const void *p, size_t offset) {
  return ((const unsigned char *)p)[offset];
}
int valid(const unsigned char *data, size_t length) {
  ZxCsvSource source = {data, length, read_unit};
  return zx_csv_rfc4180_scan(&source).code == ZX_CSV_VALID;
}
''')
        library = folder / 'profile.so'
        subprocess.run([*shlex.split(os.environ.get('CC', 'cc')), '-std=c99',
                        '-Wall', '-Wextra', '-Werror', '-pedantic', '-shared',
                        '-fPIC', '-I', str(ROOT), str(source), '-o', str(library)], check=True)
        probe = ctypes.CDLL(str(library)).valid
        probe.argtypes = [ctypes.c_char_p, ctypes.c_size_t]
        probe.restype = ctypes.c_int
        count = 0

        def check(data, want=None):
            nonlocal count
            reference = expected(data) if want is None else want
            assert bool(probe(data, len(data))) == reference, repr(data)
            count += 1

        for length in range(6):
            for units in itertools.product(b'a,"\r\n\t ', repeat=length):
                check(bytes(units))
        generator = random.Random(0x4180)
        for _ in range(2000):
            width = generator.randrange(1, 6)
            rows = [[''.join(generator.choice('a ,"\r\n') for _ in range(generator.randrange(12)))
                     for _ in range(width)] for _ in range(generator.randrange(1, 6))]
            stream = io.StringIO(newline='')
            csv.writer(stream, lineterminator='\r\n').writerows(rows)
            data = stream.getvalue().encode('ascii')
            check(data, True)
            check(data[:-2], True)
        for data in [b'\x00', b'\x7f', b'"\x01"', 'café'.encode('utf-8')]:
            check(data, False)
        check(b'a' * 1_000_000, True)
        print(f'{count} independent RFC 4180 scanner comparisons passed')


if __name__ == '__main__':
    main()
