#!/usr/bin/env python3
"""
Generate the measurement-log schema table from DataPackage_t.

Reads:   components/DataManager/include/DataPackage.h
Writes:  components/DataManager/LogFields.inc  (included by LogSchema.c, committed)

Every member of DataPackage_t ends with one standard comment, on its own line:
    /*!< @log name=<column> unit=<unit> mul=<number> offset=<number>  Description. */
    /*!< @nolog  Description. */
See the comment above DataPackage_t for the rules. Anything the generator does
not understand stops the build with the line number and the reason.

Runs automatically before every `pio run` / `pio test` (extra_scripts = pre:...
in platformio.ini). Can also be run by hand:
    python components/DataManager/helpers/gen_log_schema.py
    python components/DataManager/helpers/gen_log_schema.py --check   (exit 1 if stale)
The output file is rewritten only when its content changes.
"""

import os
import re
import sys

# Loaded by PlatformIO as an extra_script? (SCons provides Import, but no __file__)
try:
    Import("env")  # noqa: F821
    IN_PLATFORMIO = True
except NameError:
    IN_PLATFORMIO = False

if IN_PLATFORMIO:
    COMPONENT_DIR = os.path.join(env.subst("$PROJECT_DIR"), "components", "DataManager")  # noqa: F821
else:
    COMPONENT_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

SRC_PATH = os.path.join(COMPONENT_DIR, "include", "DataPackage.h")
DST_PATH = os.path.join(COMPONENT_DIR, "LogFields.inc")

STRUCT_NAME = "DataPackage_t"
NAME_MAX = 19   # LOG_SCHEMA_NAME_MAX in LogSchema.h

# C type -> log_type_t suffix
TYPES = {"int8_t": "I8", "uint8_t": "U8", "int16_t": "I16", "uint16_t": "U16",
         "int32_t": "I32", "uint32_t": "U32", "float": "F32", "double": "F64"}
BITFIELD_TYPES = ("int8_t", "uint8_t", "int16_t", "uint16_t", "int32_t", "uint32_t")
# unit in the comment -> log_unit_t suffix
UNITS = {"none": "NONE", "raw": "RAW", "bool": "BOOL", "count": "COUNT", "0.1ms": "TICK_0_1MS",
         "g": "G", "dps": "DPS", "deg": "DEG", "m": "M", "m/s": "MPS", "Pa": "PA",
         "degC": "DEGC", "mV": "MV", "%": "PERCENT"}

LOG_RE = re.compile(r"^!<\s*@log\s+name=(\S+)\s+unit=(\S+)\s+mul=(\S+)\s+offset=(\S+)\s+(\S.*?)\s*$", re.S)
NOLOG_RE = re.compile(r"^!<\s*@nolog\s+(\S.*?)\s*$", re.S)


class GenError(Exception):
    pass


def tokenize(text, first_line):
    """Split the struct text into (token, line) pairs. Comments are kept as tokens."""
    text = re.sub(r"__attribute__\s*\(\(.*?\)\)", "", text)
    pat = re.compile(r"\s+|/\*.*?\*/|//[^\n]*|#[^\n]*|[A-Za-z_]\w*|\d+|[{};:,\[\]]", re.S)
    pos, toks, line = 0, [], first_line
    while pos < len(text):
        m = pat.match(text, pos)
        if not m:
            raise GenError(f"line {line}: cannot parse near {text[pos:pos + 30]!r}")
        tok = m.group(0)
        if tok.startswith("#"):
            raise GenError(f"line {line}: preprocessor lines are not allowed inside {STRUCT_NAME}")
        if not tok.isspace():
            toks.append((tok, line))
        line += tok.count("\n")
        pos = m.end()
    return toks


def parse(text):
    """Return the members of DataPackage_t in declaration order."""
    text = text.replace("\r\n", "\n")
    m = re.search(r"typedef\s+struct\b[^{]*\{", text)
    end = text.find("} " + STRUCT_NAME)
    if not m or end < 0:
        raise GenError(f"typedef struct ... {STRUCT_NAME} not found")
    first_line = text.count("\n", 0, m.start()) + 1
    toks = tokenize(text[m.start():end + 1], first_line)
    fields = []

    def is_comment(tok):
        return tok.startswith(("/*", "//"))

    def walk(i, path):
        i += 1  # past '{'
        while toks[i][0] != "}":
            tok, line = toks[i]
            if is_comment(tok):
                i += 1
                continue
            if tok == "struct":
                depth, j = 0, i + 1
                while True:
                    if toks[j][0] == "{":
                        depth += 1
                    elif toks[j][0] == "}":
                        depth -= 1
                        if depth == 0:
                            break
                    j += 1
                if toks[i + 1][0] != "{":
                    raise GenError(f"line {line}: only anonymous nested structs are supported")
                group = toks[j + 1][0]
                if j + 2 >= len(toks) or toks[j + 2][0] != ";":
                    raise GenError(f"line {toks[j][1]}: expected 'name;' after the nested struct")
                walk(i + 1, path + [group])
                i = j + 3
                continue

            where = f"line {line}"
            if tok not in TYPES:
                raise GenError(f"{where}: unsupported type '{tok}' (allowed: {', '.join(TYPES)})")
            ctype = tok
            name = toks[i + 1][0]
            i += 2
            bits = arr = 0
            if toks[i][0] == ":":
                bits = int(toks[i + 1][0])
                i += 2
            if toks[i][0] == "[":
                arr = int(toks[i + 1][0])
                i += 3
            if toks[i][0] == ",":
                raise GenError(f"{where}: declare one member per line ({name}, ...)")
            if toks[i][0] != ";":
                raise GenError(f"{where}: unexpected '{toks[i][0]}' after {name}")
            i += 1

            member = ".".join(path + [name])
            if i >= len(toks) or not toks[i][0].startswith("/*") or toks[i][1] != line:
                raise GenError(f"{where}: {member} has no standard comment on its line")
            body = toks[i][0][2:-2]
            i += 1

            if NOLOG_RE.match(body):
                fields.append({"member": member, "nolog": True, "line": line})
                continue
            m = LOG_RE.match(body)
            if not m:
                raise GenError(f"{where}: {member}: the comment must be "
                               "'@log name=.. unit=.. mul=.. offset=..  Description.' "
                               "or '@nolog  Description.'")
            col, unit, mul, offset, _desc = m.groups()
            if arr:
                raise GenError(f"{where}: {member}: arrays can only be @nolog")
            if bits and ctype not in BITFIELD_TYPES:
                raise GenError(f"{where}: {member}: bit-fields must have an integer type")
            if not re.fullmatch(r"[A-Za-z_]\w*", col) or len(col) > NAME_MAX:
                raise GenError(f"{where}: {member}: name '{col}' must be an identifier "
                               f"of at most {NAME_MAX} characters")
            if unit not in UNITS:
                raise GenError(f"{where}: {member}: unknown unit '{unit}' "
                               f"(allowed: {' '.join(UNITS)})")
            try:
                mul_f, offset_f = float(mul), float(offset)
            except ValueError:
                raise GenError(f"{where}: {member}: mul and offset must be numbers")
            fields.append({"member": member, "nolog": False, "line": line, "ctype": ctype,
                           "bits": bits, "col": col, "unit": unit, "mul": mul_f, "offset": offset_f})
        return i

    walk(next(k for k, (tok, _) in enumerate(toks) if tok == "{"), [])

    seen = {}
    for f in fields:
        if f["nolog"]:
            continue
        if f["col"] in seen:
            raise GenError(f"line {f['line']}: column name '{f['col']}' is already used "
                           f"on line {seen[f['col']]}")
        seen[f["col"]] = f["line"]
    if not seen:
        raise GenError(f"{STRUCT_NAME} has no @log members")
    return fields


def c_float(value):
    text = repr(float(value))
    return text + "f"


def emit(fields):
    setters, asserts, rows = [], [], []
    for f in fields:
        if f["nolog"]:
            continue
        member, ctype = f["member"], f["ctype"]
        ltype = "LOG_TYPE_" + TYPES[ctype]
        unit = "LOG_UNIT_" + UNITS[f["unit"]]
        mul, offset = c_float(f["mul"]), c_float(f["offset"])
        if f["bits"]:
            fn = "LogFields_set_" + member.replace(".", "_")
            ones = "-1" if ctype.startswith("int") else f"({ctype})((1u << {f['bits']}) - 1u)"
            setters.append(f"static void {fn}(DataPackage_t *pkg){{ pkg->{member} = {ones}; }}")
            rows.append(f'\t{{ "{f["col"]}", {ltype}, {unit}, 0, {f["bits"]}, {fn}, {mul}, {offset} }},')
        else:
            asserts.append(f"_Static_assert(sizeof((({STRUCT_NAME} *)0)->{member}) == sizeof({ctype}), "
                           f'"{member} changed: re-run gen_log_schema.py");')
            rows.append(f'\t{{ "{f["col"]}", {ltype}, {unit}, offsetof({STRUCT_NAME}, {member}), 0, NULL, '
                        f'{mul}, {offset} }},')

    out = [
        "/* GENERATED FILE - do not edit.",
        " * Source:    components/DataManager/include/DataPackage.h (DataPackage_t and its @log comments)",
        " * Generator: components/DataManager/helpers/gen_log_schema.py (runs before every PlatformIO build)",
        " * Included by LogSchema.c only. */",
        "",
        "/* Bit-field setters: LogSchema_build() sets each bit-field to all ones in a zeroed",
        " * DataPackage_t to find its byte and bit (C has no offsetof for bit-fields). */",
    ]
    out += setters + ["", "/* Whole-value members still have the type that was generated from. */"]
    out += asserts + ["", "static const log_field_gen_t log_fields_gen[] = {"] + rows + ["};", ""]
    return "\n".join(out)


def generate():
    with open(SRC_PATH, encoding="utf-8") as f:
        return emit(parse(f.read()))


def current():
    try:
        with open(DST_PATH, encoding="utf-8", newline="") as f:
            return f.read()
    except OSError:
        return None


def same(existing, content):
    """Equal apart from line endings (Windows checkouts use CRLF, CI uses LF)."""
    return existing is not None and existing.replace("\r\n", "\n") == content


def main(argv):
    content = generate()
    existing = current()
    if "--check" in argv:
        if not same(existing, content):
            print(f"gen_log_schema: {DST_PATH} is stale, run gen_log_schema.py and commit it")
            return 1
        print("gen_log_schema: LogFields.inc is up to date")
        return 0
    if same(existing, content):
        print("gen_log_schema: LogFields.inc is up to date")
        return 0
    # Keep the line endings of the existing file (LF for a new one).
    if existing is not None and "\r\n" in existing:
        content = content.replace("\n", "\r\n")
    with open(DST_PATH, "w", encoding="utf-8", newline="") as f:
        f.write(content)
    print(f"gen_log_schema: wrote {DST_PATH}")
    return 0


if IN_PLATFORMIO:
    try:
        main([])
    except GenError as exc:
        sys.stderr.write(f"gen_log_schema: {exc}\n")
        env.Exit(1)  # noqa: F821
elif __name__ == "__main__":
    try:
        sys.exit(main(sys.argv[1:]))
    except GenError as exc:
        sys.exit(f"gen_log_schema: {exc}")
