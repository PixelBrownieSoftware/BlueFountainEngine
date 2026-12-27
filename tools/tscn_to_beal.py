#!/usr/bin/env python3
"""Convert a Godot text scene (.tscn) into a BEAL data file.

The converter parses Godot's TSCN text format (sections, resources, nodes,
connections, editables and Godot variant values) and emits one BEAL data
expression using the ``bfe-tscn-v1`` format:

    ("bfe-tscn-v1"
      ("source" "res://path/to/scene.tscn")
      ("gd_scene" (("format" 3) ("uid" "uid://...")))
      ("ext_resources" (("id" "1_x") ("type" "Script") ...))
      ("sub_resources" (("id" "Resource_x") ("type" "Resource")
                        ("properties" (("script" ("ext-resource" "6_y"))))))
      ("nodes" (("name" "Root") ("type" "Node3D") ("parent" nil)
                ("properties" ...)))
      ("connections" ...)
      ("editables" ...))

Godot variant constructors become tagged BEAL lists, e.g. Vector3(1, 2, 3)
becomes ("vector3" 1 2 3), ExtResource("id") becomes
("ext-resource" "id"), SubResource("id") becomes ("sub-resource" "id"),
NodePath("x") becomes ("node-path" "x"), PackedStringArray(...) becomes
("packed-string-array" ...), plain arrays become ("array" ...), typed arrays
become ("typed-array" "Type" ...), dictionaries become
("dict" (key value) ...) and &"Name" becomes ("string-name" "Name").
Strings longer than the BEAL reader's 4095-byte string limit are emitted as
("long-string" "chunk" ...) and joined by tscn-value-string in
examples/lib/tscn.beal.

The output is a single passive data form readable with BEAL's read-data-file
and the helper library examples/lib/tscn.beal. Numbers are written without
scientific notation because the BEAL data reader does not parse exponents.

Pass --project DIR to create a complete BFE world project instead of only a
data file. The project contains manifest.beal, main.beal (an interactive 3D
viewer using examples/lib/tscn-viewer.beal), scenes/<name>.beal and
tests/smoke.beal.
"""
from collections import OrderedDict
import math
import os
import re
import sys
from decimal import Decimal


SCHEMA = "bfe-tscn-v1"


class TscnError(Exception):
    """Raised when a TSCN file cannot be parsed or converted."""


class Number:
    def __init__(self, value, raw):
        self.value = value
        self.raw = raw


class Symbol:
    def __init__(self, name):
        self.name = name


class StringName:
    def __init__(self, value):
        self.value = value


class NodePathLiteral:
    def __init__(self, value):
        self.value = value


class Call:
    def __init__(self, name, args, type_args=None):
        self.name = name
        self.args = args
        self.type_args = type_args or []


class KwArg:
    def __init__(self, name, value):
        self.name = name
        self.value = value


class Array:
    def __init__(self, elements, type_args=None):
        self.elements = elements
        self.type_args = type_args or []


class Dict:
    def __init__(self, entries):
        self.entries = entries


class Section:
    def __init__(self, tag, attrs, properties, line):
        self.tag = tag
        self.attrs = attrs
        self.properties = properties
        self.line = line


NUMBER_RE = re.compile(
    r"[+-]?(?:(?:inf|infinity|nan)(?![A-Za-z0-9_])|"
    r"(?:\d+\.\d*|\.\d+|\d+)(?:[eE][+-]?\d+)?)"
)
IDENT_RE = re.compile(r"[A-Za-z_][A-Za-z0-9_]*")
SECTION_RE = re.compile(
    r"^\[(gd_scene|ext_resource|sub_resource|node|connection|editable)"
    r"(?=\s|\])(.*)\]\s*$"
)


class TscnReader:
    """Recursive-descent reader for the Godot TSCN text format."""

    def __init__(self, text, path="<input>"):
        self.text = text
        self.path = path
        self.pos = 0
        self.length = len(text)

    def error(self, message):
        line = self.text.count("\n", 0, self.pos) + 1
        column = self.pos - self.text.rfind("\n", 0, self.pos)
        raise TscnError(f"{self.path}:{line}:{column}: {message}")

    def skip_ws(self):
        while self.pos < self.length:
            ch = self.text[self.pos]
            if ch in " \t\r\n":
                self.pos += 1
            elif ch == ";":
                while self.pos < self.length and self.text[self.pos] != "\n":
                    self.pos += 1
            else:
                break

    def at_end(self):
        self.skip_ws()
        return self.pos >= self.length

    def peek(self):
        if self.pos >= self.length:
            return ""
        return self.text[self.pos]

    def consume(self, expected=None):
        ch = self.peek()
        if expected is not None and ch != expected:
            self.error(f"expected {expected!r}, got {ch!r}")
        if ch:
            self.pos += 1
        return ch

    def parse_string(self, triple=False):
        if triple:
            if self.text.startswith('"""', self.pos):
                self.pos += 3
            else:
                self.error("expected triple-quoted string")
            end = self.text.find('"""', self.pos)
            if end < 0:
                self.error("unterminated triple-quoted string")
            value = self.text[self.pos:end]
            self.pos = end + 3
            return value
        self.consume('"')
        out = []
        while self.pos < self.length:
            ch = self.text[self.pos]
            if ch == '"':
                self.pos += 1
                return "".join(out)
            if ch == "\\":
                self.pos += 1
                if self.pos >= self.length:
                    self.error("unterminated escape in string")
                esc = self.text[self.pos]
                self.pos += 1
                escapes = {
                    "n": "\n",
                    "r": "\r",
                    "t": "\t",
                    "b": "\b",
                    "f": "\f",
                    "\\": "\\",
                    '"': '"',
                    "'": "'",
                }
                if esc in escapes:
                    out.append(escapes[esc])
                elif esc == "u":
                    hex_text = self.text[self.pos:self.pos + 4]
                    if len(hex_text) != 4:
                        self.error("short \\u escape in string")
                    try:
                        out.append(chr(int(hex_text, 16)))
                    except ValueError:
                        self.error("invalid \\u escape in string")
                    self.pos += 4
                elif esc == "U":
                    hex_text = self.text[self.pos:self.pos + 8]
                    if len(hex_text) != 8:
                        self.error("short \\U escape in string")
                    try:
                        out.append(chr(int(hex_text, 16)))
                    except ValueError:
                        self.error("invalid \\U escape in string")
                    self.pos += 8
                elif esc == "\n":
                    # Escaped line continuation in a Godot string.
                    pass
                else:
                    # Godot keeps unknown escapes as the escaped character.
                    out.append(esc)
            else:
                out.append(ch)
                self.pos += 1
        self.error("unterminated string")

    def parse_identifier(self):
        match = IDENT_RE.match(self.text, self.pos)
        if not match:
            self.error("expected identifier")
        self.pos = match.end()
        return match.group(0)

    def parse_type_args(self):
        self.consume("[")
        start = self.pos
        depth = 1
        while self.pos < self.length and depth > 0:
            ch = self.text[self.pos]
            if ch == "[":
                depth += 1
            elif ch == "]":
                depth -= 1
                if depth == 0:
                    inner = self.text[start:self.pos]
                    self.pos += 1
                    return [part.strip() for part in inner.split(",") if part.strip()]
            self.pos += 1
        self.error("unterminated type arguments")

    def parse_number(self):
        match = NUMBER_RE.match(self.text, self.pos)
        if not match:
            self.error("expected number")
        raw = match.group(0)
        self.pos = match.end()
        lowered = raw.lower()
        if lowered in ("inf", "+inf", "infinity", "+infinity"):
            return Number(float("inf"), raw)
        if lowered in ("-inf", "-infinity"):
            return Number(float("-inf"), raw)
        if lowered in ("nan", "+nan", "-nan"):
            return Number(float("nan"), raw)
        if any(ch in raw for ch in ".eE"):
            return Number(float(raw), raw)
        return Number(int(raw), raw)

    def parse_call(self, name, type_args):
        self.skip_ws()
        self.consume("(")
        args = []
        self.skip_ws()
        if self.peek() == ")":
            self.pos += 1
            return Call(name, args, type_args)
        while True:
            self.skip_ws()
            save = self.pos
            kw_name = None
            match = IDENT_RE.match(self.text, self.pos)
            if match:
                self.pos = match.end()
                self.skip_ws()
                if self.peek() == "=":
                    self.pos += 1
                    kw_name = match.group(0)
                else:
                    self.pos = save
            if kw_name is not None:
                args.append(KwArg(kw_name, self.parse_value()))
            else:
                args.append(self.parse_value())
            self.skip_ws()
            ch = self.peek()
            if ch == ",":
                self.pos += 1
                self.skip_ws()
                if self.peek() == ")":
                    self.pos += 1
                    break
                continue
            if ch == ")":
                self.pos += 1
                break
            self.error(f"expected ',' or ')' in {name}(...)")

        if name == "Array" and type_args:
            if len(args) == 1 and isinstance(args[0], Array):
                return Array(args[0].elements, type_args)
            return Call(name, args, type_args)
        return Call(name, args, type_args)

    def parse_array(self):
        self.consume("[")
        elements = []
        self.skip_ws()
        if self.peek() == "]":
            self.pos += 1
            return Array(elements)
        while True:
            self.skip_ws()
            elements.append(self.parse_value())
            self.skip_ws()
            ch = self.peek()
            if ch == ",":
                self.pos += 1
                self.skip_ws()
                if self.peek() == "]":
                    self.pos += 1
                    break
                continue
            if ch == "]":
                self.pos += 1
                break
            self.error("expected ',' or ']' in array")
        return Array(elements)

    def parse_dict(self):
        self.consume("{")
        entries = []
        self.skip_ws()
        if self.peek() == "}":
            self.pos += 1
            return Dict(entries)
        while True:
            self.skip_ws()
            key = self.parse_value()
            self.skip_ws()
            self.consume(":")
            value = self.parse_value()
            entries.append((key, value))
            self.skip_ws()
            ch = self.peek()
            if ch == ",":
                self.pos += 1
                self.skip_ws()
                if self.peek() == "}":
                    self.pos += 1
                    break
                continue
            if ch == "}":
                self.pos += 1
                break
            self.error("expected ',' or '}' in dictionary")
        return Dict(entries)

    def parse_value(self):
        self.skip_ws()
        if self.pos >= self.length:
            self.error("unexpected end of file while reading value")
        ch = self.peek()
        if ch == '"':
            if self.text.startswith('"""', self.pos):
                return self.parse_string(triple=True)
            return self.parse_string()
        if ch == "&" and self.text.startswith('&"', self.pos):
            self.pos += 1
            return StringName(self.parse_string())
        if ch == "^" and self.text.startswith('^"', self.pos):
            self.pos += 1
            return NodePathLiteral(self.parse_string())
        if ch == "[":
            return self.parse_array()
        if ch == "{":
            return self.parse_dict()
        if ch == "(":
            self.pos += 1
            value = self.parse_value()
            self.skip_ws()
            self.consume(")")
            return value
        match = NUMBER_RE.match(self.text, self.pos)
        if match and (ch.isdigit() or ch in "+-."):
            # Treat a bare leading '.' carefully: .5 is a number, .foo is not.
            return self.parse_number()
        match = IDENT_RE.match(self.text, self.pos)
        if match:
            name = match.group(0)
            self.pos = match.end()
            if name == "true":
                return True
            if name == "false":
                return False
            if name == "null":
                return None
            self.skip_ws()
            type_args = []
            if self.peek() == "[":
                type_args = self.parse_type_args()
                self.skip_ws()
            if self.peek() == "(":
                return self.parse_call(name, type_args)
            if type_args:
                self.error(f"expected '(' after {name}[...]")
            return Symbol(name)
        self.error(f"unexpected character {ch!r} in value")

    def parse_key(self):
        self.skip_ws()
        start = self.pos
        while self.pos < self.length and self.text[self.pos] not in "= \t\r\n":
            self.pos += 1
        key = self.text[start:self.pos]
        if not key:
            self.error("expected property or attribute name")
        self.skip_ws()
        return key

    def parse_attrs(self):
        attrs = []
        while True:
            self.skip_ws()
            if self.pos >= self.length or self.peek() == "]":
                break
            key = self.parse_key()
            self.consume("=")
            value = self.parse_value()
            attrs.append((key, value))
        return attrs

    def parse_properties(self):
        props = []
        while True:
            self.skip_ws()
            if self.pos >= self.length:
                break
            key = self.parse_key()
            self.consume("=")
            value = self.parse_value()
            props.append((key, value))
        return props


def read_sections(text, path):
    """Split a TSCN file into line-oriented sections and parse each one."""
    sections = []
    current = None
    current_lines = []
    current_start_line = 1

    def finish():
        nonlocal current, current_lines
        if current is None:
            return
        tag = current.group(1)
        rest = current.group(2)
        attrs_reader = TscnReader(rest, path)
        attrs = attrs_reader.parse_attrs()
        attrs_reader.skip_ws()
        if not attrs_reader.at_end():
            attrs_reader.error("unexpected text in section header")
        content = "\n".join(current_lines)
        props = []
        if tag not in ("gd_scene",):
            props_reader = TscnReader(content, path)
            props = props_reader.parse_properties()
        sections.append(Section(tag, attrs, props, current_start_line))
        current = None
        current_lines = []

    lines = text.splitlines()
    for line_number, line in enumerate(lines, 1):
        match = SECTION_RE.match(line)
        if match:
            finish()
            current = match
            current_start_line = line_number
        elif current is not None:
            current_lines.append(line)
    finish()
    if not sections:
        raise TscnError(f"{path}: no Godot scene sections found")
    return sections


# --------------------------------------------------------------- conversion

def kebab_case(name):
    out = []
    for index, ch in enumerate(name):
        if ch == "_":
            out.append("-")
        elif ch.isupper() and index > 0 and (
            name[index - 1].islower() or
            (name[index - 1].isupper() and index + 1 < len(name) and name[index + 1].islower())
        ):
            out.append("-" + ch.lower())
        else:
            out.append(ch.lower())
    return "".join(out)


def format_number(number):
    if isinstance(number, bool):
        return "#t" if number else "#f"
    if isinstance(number, int):
        return str(number)
    if not math.isfinite(number):
        raise TscnError("cannot serialize non-finite number into BEAL data")
    if number == 0:
        return "-0.0" if math.copysign(1.0, number) < 0 else "0.0"
    text = repr(float(number))
    if "e" in text or "E" in text:
        text = format(Decimal(text), "f")
    if "." not in text:
        text += ".0"
    return text


def convert_number(number):
    if not math.isfinite(number.value):
        raise TscnError(f"non-finite number in TSCN: {number.raw}")
    if isinstance(number.value, int):
        return number.value
    return float(number.value)


BEAL_STRING_CHUNK_BYTES = 3000


def split_string_chunks(text, limit=BEAL_STRING_CHUNK_BYTES):
    """Split text into UTF-8 chunks small enough for the BEAL string reader."""
    chunks = []
    current = []
    current_bytes = 0
    for ch in text:
        width = len(ch.encode("utf-8"))
        if current and current_bytes + width > limit:
            chunks.append("".join(current))
            current = []
            current_bytes = 0
        current.append(ch)
        current_bytes += width
    if current or not chunks:
        chunks.append("".join(current))
    return chunks


def convert_string(text):
    chunks = split_string_chunks(text)
    if len(chunks) == 1:
        return text
    return ["long-string", *chunks]


def convert_value(value):
    if value is None:
        return None
    if isinstance(value, bool):
        return value
    if isinstance(value, Number):
        return convert_number(value)
    if isinstance(value, str):
        return convert_string(value)
    if isinstance(value, StringName):
        return ["string-name", value.value]
    if isinstance(value, NodePathLiteral):
        return ["node-path", value.value]
    if isinstance(value, Symbol):
        return Symbol(value.name)
    if isinstance(value, Array):
        if value.type_args:
            type_name = ", ".join(value.type_args)
            return ["typed-array", type_name, *[convert_value(item) for item in value.elements]]
        return ["array", *[convert_value(item) for item in value.elements]]
    if isinstance(value, Dict):
        entries = [["pair", convert_value(key), convert_value(val)]
                   for key, val in value.entries]
        return ["dict", *entries]
    if isinstance(value, KwArg):
        return ["kwarg", value.name, convert_value(value.value)]
    if isinstance(value, Call):
        name = kebab_case(value.name)
        if value.name == "ExtResource" and len(value.args) == 1:
            return ["ext-resource", convert_value(value.args[0])]
        if value.name == "SubResource" and len(value.args) == 1:
            return ["sub-resource", convert_value(value.args[0])]
        if value.name == "NodePath" and len(value.args) == 1:
            return ["node-path", convert_value(value.args[0])]
        items = [name]
        if value.type_args:
            items.append(["type-args", *value.type_args])
        items.extend(convert_value(arg) for arg in value.args)
        return items
    raise TscnError(f"unsupported TSCN value: {value!r}")


def convert_fields(pairs):
    return [[key, convert_value(value)] for key, value in pairs]


def convert_scene(sections, source):
    gd_scene = []
    ext_resources = []
    sub_resources = []
    nodes = []
    connections = []
    editables = []
    for section in sections:
        if section.tag == "gd_scene":
            gd_scene = convert_fields(section.attrs)
        elif section.tag == "ext_resource":
            ext_resources.append(convert_fields(section.attrs))
        elif section.tag == "sub_resource":
            fields = convert_fields(section.attrs)
            fields.append(["properties", convert_fields(section.properties)])
            sub_resources.append(fields)
        elif section.tag == "node":
            fields = convert_fields(section.attrs)
            fields.append(["properties", convert_fields(section.properties)])
            nodes.append(fields)
        elif section.tag == "connection":
            connections.append(convert_fields(section.attrs))
        elif section.tag == "editable":
            editables.append(convert_fields(section.attrs))
        else:
            raise TscnError(f"unsupported section [{section.tag}]")
    return [
        SCHEMA,
        ["source", source],
        ["gd_scene", gd_scene],
        ["ext_resources", ext_resources],
        ["sub_resources", sub_resources],
        ["nodes", nodes],
        ["connections", connections],
        ["editables", editables],
    ]


# ---------------------------------------------------------------- BEAL output

def escape_beal_string(text):
    out = ['"']
    for ch in text:
        if ch == '"':
            out.append('\\"')
        elif ch == "\\":
            out.append("\\\\")
        elif ch == "\n":
            out.append("\\n")
        elif ch == "\r":
            out.append("\\r")
        elif ch == "\t":
            out.append("\\t")
        elif ord(ch) < 0x20:
            # BEAL's reader has no \u escape, so skip unsupported control
            # bytes rather than corrupting the surrounding data expression.
            out.append(" ")
        else:
            out.append(ch)
    out.append('"')
    return "".join(out)


def beal_atom(value):
    if value is None:
        return "nil"
    if value is True:
        return "#t"
    if value is False:
        return "#f"
    if isinstance(value, (int, float)):
        return format_number(value)
    if isinstance(value, str):
        return escape_beal_string(value)
    if isinstance(value, Symbol):
        return value.name
    return None


def try_inline(value, limit):
    used = 0

    def walk(item):
        nonlocal used
        atom = beal_atom(item)
        if atom is not None:
            used += len(atom)
            return atom if used <= limit else None
        if not isinstance(item, list):
            raise TscnError(f"cannot serialize value: {item!r}")
        used += 2
        if used > limit:
            return None
        parts = ["("]
        for index, child in enumerate(item):
            if index:
                used += 1
                if used > limit:
                    return None
                parts.append(" ")
            rendered = walk(child)
            if rendered is None:
                return None
            parts.append(rendered)
        parts.append(")")
        return "".join(parts)

    rendered = walk(value)
    if rendered is None or used > limit:
        return None
    return rendered


def format_beal(value, indent=0, width=96):
    if beal_atom(value) is not None:
        return beal_atom(value)
    if not isinstance(value, list):
        raise TscnError(f"cannot serialize value: {value!r}")
    if not value:
        return "()"
    inline = try_inline(value, width - indent)
    if inline is not None:
        return inline
    child_indent = indent + 2
    parts = ["("]
    for index, child in enumerate(value):
        if index:
            parts.append("\n" + " " * child_indent)
        parts.append(format_beal(child, child_indent, width))
    parts.append(")")
    return "".join(parts)


def render_beal(document, source):
    # Keep the data expression first so passive-data discovery recognizes the
    # file (world workbench data editor expects a leading "(").
    return format_beal(document) + "\n"


def sanitize_project_id(text, fallback="tscn-project"):
    value = re.sub(r"[^A-Za-z0-9_-]+", "-", text).strip("-_")
    return value if value else fallback


def default_project_title(input_path):
    stem = os.path.splitext(os.path.basename(input_path))[0]
    words = stem.replace("_", " ").replace("-", " ").strip()
    title = " ".join(part.capitalize() for part in words.split())
    return f"{title or 'Godot Scene'} - TSCN Scene"


def project_files(scene_rel, source, project_id, project_title, project_version,
                  res_root=None):
    quoted_scene = escape_beal_string(scene_rel)
    quoted_source = escape_beal_string(source)
    quoted_title = escape_beal_string(project_title)
    quoted_id = escape_beal_string(project_id)
    quoted_version = escape_beal_string(project_version)
    res_line = ""
    if isinstance(res_root, str) and res_root:
        res_line = f"(tscn-viewer-set-res-root {escape_beal_string(res_root)})\n"

    manifest = (
        '; Generated by tools/tscn_to_beal.py\n'
        '(project\n'
        f'  (id {quoted_id})\n'
        f'  (title {quoted_title})\n'
        f'  (version {quoted_version})\n'
        '  (entry "main.beal")\n'
        '  (files ("main.beal"))\n'
        '  (save (schema 1)))\n'
    )

    main = (
        '; Generated TSCN scene project entry (tools/tscn_to_beal.py).\n'
        f'; Converted scene: {source.replace(chr(10), " ")}\n'
        '(load-file "examples/lib/tscn-viewer.beal")\n'
        + res_line +
        '; Project-local asset resolvers/overrides can live in project_objects.beal.\n'
        '(if (file-exists? (project-file "project_objects.beal"))\n'
        '    (load-file (project-file "project_objects.beal"))\n'
        '    #t)\n\n'
        '(define tscn-project-opened #f)\n'
        '(define (tscn-project-ensure-open)\n'
        '  (if (not tscn-project-opened)\n'
        '      (begin\n'
        '        (set! tscn-project-opened\n'
        f'          (tscn-viewer-open (project-file {quoted_scene}) {quoted_title}))\n'
        '        #t)\n'
        '      #t))\n\n'
        '(define (update dt)\n'
        '  (tscn-project-ensure-open)\n'
        '  (tscn-viewer-update dt))\n'
        '(define (render) (tscn-viewer-render))\n'
        '(define (on-mouse-button-pressed button mx my)\n'
        '  (tscn-viewer-on-mouse-button-pressed button mx my))\n'
        '(define (on-mouse-button-released button mx my)\n'
        '  (tscn-viewer-on-mouse-button-released button mx my))\n'
        '(define (on-mouse-move mx my)\n'
        '  (tscn-viewer-on-mouse-move mx my))\n'
        '(define (on-mouse-wheel dx dy)\n'
        '  (tscn-viewer-on-mouse-wheel dx dy))\n'
        '(define (on-key-pressed key)\n'
        '  (tscn-viewer-on-key-pressed key))\n'
    )

    smoke_res = (
        (f'(tscn-viewer-set-res-root {escape_beal_string(res_root)})\n'
         if isinstance(res_root, str) and res_root else '')
        + '(if (file-exists? (project-file "project_objects.beal"))\n'
          '    (load-file (project-file "project_objects.beal"))\n'
          '    #t)\n'
    )
    smoke = (
        '; Generated smoke test for the converted TSCN project.\n'
        '(load-file "examples/lib/tscn.beal")\n'
        '(load-file "examples/lib/tscn-viewer.beal")\n'
        + smoke_res + '\n'
        '(define (check condition message)\n'
        '  (if condition #t (error message)))\n\n'
        '(define (update dt)\n'
        f'  (let ((scene (tscn-read-safe (project-file {quoted_scene}))))\n'
        '    (check scene "converted scene missing or invalid")\n'
        f'    (check (equal? (tscn-source scene) {quoted_source})\n'
        '           "converted scene source mismatch")\n'
        '    (check (> (length (tscn-nodes scene)) 0)\n'
        '           "converted scene has no nodes")\n'
        f'    (check (tscn-viewer-open (project-file {quoted_scene}) {quoted_title})\n'
        '           "scene viewer could not open converted scene")\n'
        '    (check (equal? (entity-get tscn-viewer-state "source")\n'
        f'                   {quoted_source})\n'
        '           "viewer scene source mismatch")\n'
        '    (check (number? (entity-get tscn-viewer-state "item-count"))\n'
        '           "viewer item count missing"))\n'
        '  (print "TSCN project smoke test passed"))\n\n'
        '(define (render) nil)\n'
    )
    return manifest, main, smoke


def write_text_file(path, text):
    parent = os.path.dirname(os.path.abspath(path))
    if parent:
        os.makedirs(parent, exist_ok=True)
    with open(path, "w", encoding="utf-8") as handle:
        handle.write(text)


def write_project(project_dir, input_path, source, document, project_id=None,
                  project_title=None, project_version="0.1.0", res_root=None):
    stem = sanitize_project_id(os.path.splitext(os.path.basename(input_path))[0], "scene")
    scene_rel = f"scenes/{stem}.beal"
    if project_id is None:
        project_id = sanitize_project_id(os.path.basename(os.path.normpath(project_dir)))
    else:
        project_id = sanitize_project_id(project_id)
    if project_title is None:
        project_title = default_project_title(input_path)
    project_version = project_version or "0.1.0"
    manifest, main, smoke = project_files(
        scene_rel, source, project_id, project_title, project_version,
        res_root=res_root)
    write_text_file(os.path.join(project_dir, "manifest.beal"), manifest)
    write_text_file(os.path.join(project_dir, "main.beal"), main)
    write_text_file(os.path.join(project_dir, "tests", "smoke.beal"), smoke)
    write_text_file(os.path.join(project_dir, scene_rel),
                    render_beal(document, source))
    return {
        "manifest": os.path.join(project_dir, "manifest.beal"),
        "main": os.path.join(project_dir, "main.beal"),
        "scene": os.path.join(project_dir, scene_rel),
        "scene_rel": scene_rel,
        "smoke": os.path.join(project_dir, "tests", "smoke.beal"),
        "id": project_id,
        "title": project_title,
    }


def convert_file(input_path, source_path=None):
    with open(input_path, "r", encoding="utf-8-sig") as handle:
        text = handle.read()
    source = source_path if source_path is not None else input_path
    sections = read_sections(text, input_path)
    return convert_scene(sections, source)


def main(argv=None):
    argv = list(sys.argv[1:] if argv is None else argv)
    usage = (
        "usage: tscn_to_beal.py INPUT.tscn [OUTPUT.beal] [--source-path PATH]\n"
        "       tscn_to_beal.py INPUT.tscn --project DIR [--project-id ID]\n"
        "           [--project-title TITLE] [--project-version VERSION]\n"
        "           [--res-root GODOT_PROJECT_ROOT]"
    )
    if not argv or argv[0] in ("-h", "--help"):
        print(__doc__.strip())
        print()
        print(usage)
        return 0 if argv else 1
    input_path = argv.pop(0)
    source_path = None
    output_path = None
    project_dir = None
    project_id = None
    project_title = None
    project_version = "0.1.0"
    res_root = None
    quiet = False
    index = 0
    while index < len(argv):
        arg = argv[index]
        if arg in ("-o", "--output"):
            if index + 1 >= len(argv):
                print("missing argument for --output", file=sys.stderr)
                return 2
            output_path = argv[index + 1]
            index += 2
        elif arg in ("--source-path", "--project", "--project-id",
                     "--project-title", "--project-version", "--res-root"):
            if index + 1 >= len(argv):
                print(f"missing argument for {arg}", file=sys.stderr)
                return 2
            value = argv[index + 1]
            if arg == "--source-path":
                source_path = value
            elif arg == "--project":
                project_dir = value
            elif arg == "--project-id":
                project_id = value
            elif arg == "--project-title":
                project_title = value
            elif arg == "--res-root":
                res_root = value
            else:
                project_version = value
            index += 2
        elif arg in ("-q", "--quiet"):
            quiet = True
            index += 1
        elif output_path is None and not arg.startswith("-"):
            output_path = arg
            index += 1
        else:
            print(f"unknown argument: {arg}", file=sys.stderr)
            print(usage, file=sys.stderr)
            return 2

    if project_dir is not None and output_path is not None:
        print("tscn_to_beal: cannot combine an output path with --project",
              file=sys.stderr)
        return 2
    if project_dir is not None and not project_dir:
        print("tscn_to_beal: --project directory is empty", file=sys.stderr)
        return 2
    if output_path is None and project_dir is None:
        root, _ext = os.path.splitext(input_path)
        output_path = root + ".beal"

    created_project = None
    try:
        source = source_path if source_path is not None else input_path
        document = convert_file(input_path, source_path)
        if project_dir is not None:
            created_project = write_project(
                project_dir, input_path, source, document,
                project_id=project_id, project_title=project_title,
                project_version=project_version, res_root=res_root)
        else:
            output = render_beal(document, source)
            if output_path == "-":
                sys.stdout.write(output)
            else:
                write_text_file(output_path, output)
    except (OSError, TscnError) as error:
        print(f"tscn_to_beal: {error}", file=sys.stderr)
        return 1

    if not quiet:
        nodes = len(next((field[1] for field in document
                          if isinstance(field, list) and len(field) == 2 and field[0] == "nodes"), []))
        ext = len(next((field[1] for field in document
                        if isinstance(field, list) and len(field) == 2 and field[0] == "ext_resources"), []))
        subs = len(next((field[1] for field in document
                         if isinstance(field, list) and len(field) == 2 and field[0] == "sub_resources"), []))
        if created_project is not None:
            print(f"Created BFE project {project_dir} "
                  f"({nodes} nodes, {subs} sub-resources, {ext} ext-resources)")
            print(f"  manifest: {created_project['manifest']}")
            print(f"  main:     {created_project['main']}")
            print(f"  scene:    {created_project['scene']}")
            print(f"  smoke:    {created_project['smoke']}")
        else:
            target = "stdout" if output_path == "-" else output_path
            print(f"Converted {input_path} -> {target} "
                  f"({nodes} nodes, {subs} sub-resources, {ext} ext-resources)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
