#!/usr/bin/env python3

import gzip
import io
import re


def gen(dat, fn):
    s = ','.join(f"0x{b:02x}" for b in dat)
    s = re.sub(r"((?:0x[0-9a-f]{2},){16})", r"\1\n", s)
    fn = re.sub(r"[^\w]", "_", fn)
    return f"const unsigned char {fn}[0x{len(dat):x}] = {{\n{s}}};\n"


def gz_gen(raw_bytes, fn):
    buf = io.BytesIO()
    with gzip.GzipFile(filename="", mode="wb", fileobj=buf, mtime=0) as f:
        f.write(raw_bytes)
    return gen(buf.getvalue(), fn)


if __name__ == "__main__":
    with open("web/index.html", "rb") as f:
        raw = f.read()
    out = gz_gen(raw, "web_index_html")
    with open("web_data.c", "w", encoding="utf-8") as f:
        f.write(out)
    print(f"Packed web/index.html: raw={len(raw)} bytes, gzip={out.count('0x')} bytes -> web_data.c")
