#!/usr/bin/env python3
"""gdsub: a small subset of GDScript, turned into C++ for the builds that have no Godot.

    gdsub.py script.gd out.h --namespace story [--check] [--forward]

The script stays the one copy: Godot runs it as it is, and the C++ this writes runs it on the
GBA, the calculator, a server. It must extend a host script by path (extends "host.gd"): the
host's functions are what the script can call, the C++ host is a class with the same functions,
and the script becomes a class template over it:

    enum Step : uint8_t { ... };                  // the script's enums and plain constants
    template <typename Host> struct Story : Host { // the script, named after its file
        using real = typename Host::real;
        Step step = Step::TITLE_SCREEN;           // its variables
        void run() { ... this->say(...); ... }    // its functions; the host's through this->
    };

The subset, and its C++:

    enum Name { A, B = 4 }        an enum Name, its values Name::A (they share the namespace,
                                  so two enums can't have a value of the same name); Name.size()
                                  is Name_size, and Name_names[] holds the values' names
    const X := 3 / Y: float = ..  constexpr; a float constant is the host's real, a static member
    var x: T = e, var x := e      a member, or a local in a function
    func f(a: T, ...) -> T:       a member function
    if/elif/else, while, pass, break, continue, return
    for i in range(n), range(a, b), range(a, b, step)
    match e: with constant patterns (A, B:) and _:   a switch
    a if c else b, and or not, == != < <= > >=, + - * / %, unary -, ( )

    int is int32_t, bool is bool, an enum is itself, and float is Host::real: the host chooses
    what a real is (a float, a fixed point, integer millimetres), and writes a float literal
    in the script as a real with Host::lit(4.0), at compile time. A real times or over an int is
    in the subset; a real times or over a real isn't yet, because a host's real may be a plain
    integer with no idea where its point is.

    Vector3 is Host::vec, a type the host gives, as it gives real: Vector3(x, y, z) of
    floats, ZERO, UP, DOWN, LEFT, RIGHT, FORWARD and BACK, + and - and unary -, times a float,
    a.distance_to(b), a.length(), and reading a.x, a.y and a.z (writing one isn't in the subset).
    They are in Godot's axes, y up, in every host, though a host may hold them in a scale of its
    own. Host::vec needs those operators (vec * real) and functions, to start at zero, and
    make(real, real, real), get_x(), get_y() and get_z().

Anything outside the subset is an error, with the script's file and line: arrays,
dictionaries, strings, signals, await, nodes. A host may take or give them later, as types of
its own; the subset grows when a script needs it to.

--check writes nothing, and fails if out.h isn't what the script makes now (for tests and CI).

--forward also writes the C++ host, for a host whose every function just hands on to a body by
the same name (`func f(x: float) -> bool: return body.f(x)`), as a game object's brain's does:

    template <typename Body> struct host { Body * body; bool f(real x) { return body->f(x); } ... };
    template <typename Body> using brain = Script<host<Body>>;

Its reals are thousandths (Host::lit(1.5) is 1500), so the brain is integer on every target, and
the body is any type with the host's functions; a host function the script defines itself is
left to the script. Where there are Vector3s, the build says what they are too:

    template <typename Body, typename Vec> using brain = Script<host<Body, Vec>>;
"""
import argparse
import os
import re
import sys

CPP_KEYWORDS = set("""alignas alignof asm auto bool break case catch char class const constexpr
const_cast continue decltype default delete do double dynamic_cast else enum explicit export
extern false float for friend goto if inline int long mutable namespace new noexcept nullptr
operator private protected public register reinterpret_cast return short signed sizeof static
static_assert static_cast struct switch template this throw true try typedef typeid typename union
unsigned using virtual void volatile wchar_t while real Host""".split())


class Error(Exception):
    pass


# --- lines and tokens -------------------------------------------------------------------------

TOKEN = re.compile(r"""
    (?P<space>[ \t]+)
  | (?P<comment>\#.*)
  | (?P<number>\d+\.\d*(?:[eE][-+]?\d+)?|\d*\.\d+(?:[eE][-+]?\d+)?|\d+[eE][-+]?\d+|0x[0-9a-fA-F_]+|\d[\d_]*)
  | (?P<string>"(?:[^"\\]|\\.)*"|'(?:[^'\\]|\\.)*')
  | (?P<name>[A-Za-z_]\w*)
  | (?P<op>:=|->|==|!=|<=|>=|&&|\|\||\+=|-=|\*=|/=|%=|<<|>>|[-+*/%<>=!(){}\[\],.:&|^~@\\])
""", re.X)


class Tok:
    def __init__(self, kind, text, line):
        self.kind, self.text, self.line = kind, text, line

    def __repr__(self):
        return f"{self.kind}:{self.text}"


class Line:
    def __init__(self, indent, toks, comment, number, doc):
        self.indent, self.toks, self.comment, self.number, self.doc = indent, toks, comment, number, doc


def read_lines(text, path):
    """The script's logical lines: their indent (tabs), tokens and trailing comment. A line
    goes on while a bracket is open or it ends in a backslash."""
    out = []
    raw = text.split("\n")
    i = 0
    while i < len(raw):
        first = i
        s = raw[i]
        indent_text = s[:len(s) - len(s.lstrip(" \t"))]
        if " " in indent_text and s.strip():
            raise Error(f"{path}:{i + 1}: indent with tabs")
        indent = len(indent_text)
        toks, comment, depth = [], None, 0
        while True:
            pos = 0
            line = raw[i]
            while pos < len(line):
                m = TOKEN.match(line, pos)
                if not m:
                    raise Error(f"{path}:{i + 1}: can't read {line[pos:]!r}")
                pos = m.end()
                kind = m.lastgroup
                if kind == "space":
                    continue
                if kind == "comment":
                    comment = (comment + " " if comment else "") + m.group()
                    continue
                t = Tok(kind, m.group(), i + 1)
                if t.text in "([{" and kind == "op":
                    depth += 1
                elif t.text in ")]}" and kind == "op":
                    depth -= 1
                toks.append(t)
            cont = toks and toks[-1].text == "\\" and toks[-1].kind == "op"
            if cont:
                toks.pop()
            if (depth > 0 or cont) and i + 1 < len(raw):
                i += 1
                continue
            break
        i += 1
        if not toks and comment is None:
            if out and out[-1].toks is not None:
                out.append(Line(indent, None, None, first + 1, False))  # a blank line
            continue
        doc = comment is not None and comment.startswith("##") and not toks
        out.append(Line(indent, toks, comment, first + 1, doc))
    return out


# --- the tree ---------------------------------------------------------------------------------

class Node:
    def __init__(self, kind, line, **kw):
        self.kind, self.line = kind, line
        self.__dict__.update(kw)


class Cursor:
    """Tokens of one line, read left to right."""

    def __init__(self, toks, path, number):
        self.toks, self.i, self.path, self.number = toks, 0, path, number

    def fail(self, msg):
        raise Error(f"{self.path}:{self.number}: {msg}")

    def peek(self, k=0):
        j = self.i + k
        return self.toks[j] if j < len(self.toks) else None

    def at(self, *texts):
        t = self.peek()
        return t is not None and t.text in texts and t.kind in ("op", "name")

    def take(self, *texts):
        if self.at(*texts):
            t = self.toks[self.i]
            self.i += 1
            return t
        return None

    def expect(self, text):
        t = self.take(text)
        if not t:
            got = self.peek()
            self.fail(f"expected {text!r}, found {got.text if got else 'the end of the line'!r}")
        return t

    def name(self):
        t = self.peek()
        if t is None or t.kind != "name":
            self.fail(f"expected a name, found {t.text if t else 'the end of the line'!r}")
        self.i += 1
        return t.text

    def done(self):
        return self.i >= len(self.toks)

    def end(self):
        if not self.done():
            self.fail(f"not in the subset here: {' '.join(t.text for t in self.toks[self.i:])}")

    # Expressions, by GDScript's precedence, loosest first.
    def expr(self):
        e = self.or_()
        if self.at("if"):
            line = self.number
            self.take("if")
            c = self.or_()
            self.expect("else")
            return Node("ternary", line, cond=c, yes=e, no=self.expr())
        return e

    def or_(self):
        e = self.and_()
        while self.take("or", "||"):
            e = Node("bin", self.number, op="||", a=e, b=self.and_())
        return e

    def and_(self):
        e = self.not_()
        while self.take("and", "&&"):
            e = Node("bin", self.number, op="&&", a=e, b=self.not_())
        return e

    def not_(self):
        if self.take("not", "!"):
            return Node("not", self.number, a=self.not_())
        return self.compare()

    def compare(self):
        e = self.sum()
        while self.at("==", "!=", "<", "<=", ">", ">="):
            op = self.take("==", "!=", "<", "<=", ">", ">=").text
            e = Node("bin", self.number, op=op, a=e, b=self.sum())
        if self.at("in", "is", "as"):
            self.fail(f"{self.peek().text!r} is not in the subset")
        return e

    def sum(self):
        e = self.product()
        while self.at("+", "-"):
            op = self.take("+", "-").text
            e = Node("bin", self.number, op=op, a=e, b=self.product())
        return e

    def product(self):
        e = self.unary()
        while self.at("*", "/", "%"):
            op = self.take("*", "/", "%").text
            e = Node("bin", self.number, op=op, a=e, b=self.unary())
        return e

    def unary(self):
        if self.take("-"):
            return Node("neg", self.number, a=self.unary())
        if self.take("+"):
            return self.unary()
        return self.postfix()

    def postfix(self):
        e = self.atom()
        while True:
            if self.take("."):
                e = Node("attr", self.number, obj=e, name=self.name())
            elif self.at("("):
                self.take("(")
                args = []
                while not self.take(")"):
                    args.append(self.expr())
                    if not self.at(")"):
                        self.expect(",")
                e = Node("call", self.number, fn=e, args=args)
            elif self.at("["):
                self.fail("indexing is not in the subset")
            else:
                return e

    def atom(self):
        t = self.peek()
        if t is None:
            self.fail("expected a value")
        self.i += 1
        if t.kind == "number":
            text = t.text.replace("_", "")
            if text.startswith("0x"):
                return Node("int", self.number, value=int(text, 16))
            if re.search(r"[.eE]", text):
                return Node("float", self.number, value=float(text), text=text)
            return Node("int", self.number, value=int(text))
        if t.kind == "string":
            self.fail("strings are not in the subset")
        if t.kind == "name":
            if t.text in ("true", "false"):
                return Node("bool", self.number, value=t.text == "true")
            if t.text in ("null", "self", "super", "await", "preload", "load", "func"):
                self.fail(f"{t.text!r} is not in the subset")
            return Node("name", self.number, name=t.text)
        if t.text == "(":
            e = self.expr()
            self.expect(")")
            return e
        self.fail(f"{t.text!r} is not in the subset")


def parse_type(c, host=False):
    name = c.name()
    if c.at("["):
        if not host:
            c.fail("typed arrays are not in the subset")
        depth = 0
        while True:  # a host's Array[Dictionary]: its own business
            t = c.toks[c.i]
            c.i += 1
            depth += t.text == "["
            depth -= t.text == "]"
            if depth == 0:
                break
        return name + "[]"
    return name


class Script:
    def __init__(self):
        self.extends = None
        self.class_name = None
        self.enums = []  # Node(enum)
        self.consts = []  # Node(const)
        self.vars = []  # Node(var)
        self.funcs = []  # Node(func)
        self.order = []  # the declarations, in the file's order
        self.doc = []  # the doc comment after extends


def parse(text, path, host=False):
    """A script: its top-level declarations and, unless it is a host, its functions' bodies.
    A host's bodies are its own business, and may be any GDScript."""
    lines = read_lines(text, path)
    s = Script()
    doc = []
    i = 0
    while i < len(lines):
        ln = lines[i]
        if ln.toks is None:  # a blank line: a doc comment before it is the script's own
            if doc and not s.order and not s.doc:
                s.doc = doc[:]
            doc = []
            i += 1
            continue
        if ln.indent != 0:
            if host:
                i += 1
                continue
            raise Error(f"{path}:{ln.number}: unexpected indent")
        if not ln.toks:
            doc.append(ln.comment) if ln.doc else doc.clear()
            i += 1
            continue
        c = Cursor(ln.toks, path, ln.number)
        word = c.peek().text
        if word == "extends":
            c.take("extends")
            t = c.peek()
            if t is None or t.kind != "string":
                if host:
                    i += 1
                    continue
                c.fail('extend the host by its path: extends "host.gd"')
            s.extends = t.text[1:-1]
            i += 1
        elif word == "class_name":
            c.take("class_name")
            s.class_name = c.name()
            i += 1
        elif word == "enum":
            c.take("enum")
            name = c.name()
            c.expect("{")
            values, at = [], 0
            while not c.take("}"):
                v = c.name()
                if c.take("="):
                    neg = bool(c.take("-"))
                    t = c.peek()
                    if t is None or t.kind != "number" or not re.fullmatch(r"\d+", t.text):
                        c.fail("an enum's value must be a whole number")
                    c.i += 1
                    at = -int(t.text) if neg else int(t.text)
                values.append((v, at))
                at += 1
                if not c.at("}"):
                    c.expect(",")
            c.end()
            n = Node("enum", ln.number, name=name, values=values, doc=doc[:], comment=ln.comment)
            s.enums.append(n)
            s.order.append(n)
            i += 1
        elif word in ("const", "var", "static", "@onready", "@export"):
            if word != "const" and word != "var":
                if host:
                    i += 1
                    continue
                c.fail(f"{word!r} is not in the subset")
            c.take(word)
            name = c.name()
            typ = None
            value = None
            if host:  # a host's variable: its name and type, if it says
                if c.take(":") and c.peek() is not None and c.peek().kind == "name":
                    typ = parse_type(c, True)
                n = Node(word, ln.number, name=name, type=typ, value=None, doc=[], comment=None)
                (s.consts if word == "const" else s.vars).append(n)
                i += 1
                doc = []
                continue
            if c.take(":="):
                value = c.expr()
            else:
                if c.take(":"):
                    typ = parse_type(c)
                if c.take("="):
                    value = c.expr()
            if c.at(":"):
                c.fail("setters and getters are not in the subset")
            c.end()
            if word == "const" and value is None:
                c.fail("a constant needs a value")
            n = Node(word, ln.number, name=name, type=typ, value=value, doc=doc[:], comment=ln.comment)
            (s.consts if word == "const" else s.vars).append(n)
            s.order.append(n)
            i += 1
        elif word == "func":
            c.take("func")
            name = c.name()
            c.expect("(")
            params = []
            while not c.take(")"):
                pname = c.name()
                ptype = None
                if c.take(":"):
                    ptype = parse_type(c, host)
                if c.take("="):
                    if not host:
                        c.fail("default values are not in the subset")
                    depth = 0
                    while not (depth == 0 and c.at(",", ")")):
                        t = c.toks[c.i]
                        depth += t.text in "([{"
                        depth -= t.text in ")]}"
                        c.i += 1
                    ptype = ptype or "Variant"
                if ptype is None and not host:
                    c.fail(f"give {pname} a type")
                params.append((pname, ptype))
                if not c.at(")"):
                    c.expect(",")
            ret = "void"
            if c.take("->"):
                ret = parse_type(c, host)
            elif not host:
                c.fail(f"give {name} a return type (-> void)")
            c.expect(":")
            body = []
            j = i + 1
            if not c.done():
                if host:
                    j = i + 1
                else:
                    body = [statement_of(c, path, ln.number, lines)]
            else:
                block_lines, j = block(lines, i + 1, 0)
                if not host:
                    body = statements(block_lines, path)
            n = Node("func", ln.number, name=name, params=params, ret=ret, body=body, doc=doc[:])
            s.funcs.append(n)
            s.order.append(n)
            i = j
        elif word.startswith("@") or word in ("signal", "class", "static"):
            if host:
                i += 1
                continue
            c.fail(f"{word!r} is not in the subset")
        else:
            if host:
                i += 1
                continue
            c.fail(f"not in the subset at the top of a script: {word!r}")
        doc = []
    return s


def block(lines, i, indent):
    """The lines indented past indent, from i: the block, and where it ends."""
    out = []
    while i < len(lines) and (lines[i].indent > indent or not lines[i].toks):
        out.append(lines[i])
        i += 1
    while out and not out[-1].toks:  # comments after a block belong to what follows
        out.pop()
        i -= 1
    return out, i


def statements(lines, path):
    out = []
    i = 0
    if not lines:
        return out
    base = min(ln.indent for ln in lines if ln.toks)
    while i < len(lines):
        ln = lines[i]
        if ln.toks is None:
            i += 1
            continue
        if not ln.toks:
            out.append(Node("comment", ln.number, text=ln.comment))
            i += 1
            continue
        if ln.indent != base:
            raise Error(f"{path}:{ln.number}: unexpected indent")
        st, i = statement(lines, i, path, base)
        out.append(st)
    return out


def sub_block(c, lines, i, path, indent):
    """What follows a colon: the rest of the line, or the block under it."""
    if not c.done():
        return [statement_of(c, path, c.number, lines)], i + 1
    body, j = block(lines, i + 1, indent)
    if not any(ln.toks for ln in body):
        raise Error(f"{path}:{c.number}: an empty block: write pass")
    return statements(body, path), j


def statement(lines, i, path, indent):
    ln = lines[i]
    c = Cursor(ln.toks, path, ln.number)
    w = c.peek().text
    if w == "if":
        c.take("if")
        cond = c.expr()
        c.expect(":")
        body, j = sub_block(c, lines, i, path, indent)
        node = Node("if", ln.number, arms=[(cond, body)], orelse=None, comment=ln.comment)
        while j < len(lines) and lines[j].indent == indent and lines[j].toks and lines[j].toks[0].text in ("elif", "else"):
            c2 = Cursor(lines[j].toks, path, lines[j].number)
            if c2.take("elif"):
                cond = c2.expr()
                c2.expect(":")
                body, j = sub_block(c2, lines, j, path, indent)
                node.arms.append((cond, body))
            else:
                c2.take("else")
                c2.expect(":")
                node.orelse, j = sub_block(c2, lines, j, path, indent)
                break
        return node, j
    if w == "while":
        c.take("while")
        cond = c.expr()
        c.expect(":")
        body, j = sub_block(c, lines, i, path, indent)
        return Node("while", ln.number, cond=cond, body=body, comment=ln.comment), j
    if w == "for":
        c.take("for")
        var = c.name()
        if c.take(":"):
            if parse_type(c) != "int":
                c.fail("a for's variable is an int")
        c.expect("in")
        fn = c.peek()
        if fn is None or fn.text != "range":
            c.fail("for goes over a range() only")
        call = c.postfix()
        c.expect(":")
        if not 1 <= len(call.args) <= 3:
            c.fail("range() takes one to three numbers")
        body, j = sub_block(c, lines, i, path, indent)
        return Node("for", ln.number, var=var, args=call.args, body=body, comment=ln.comment), j
    if w == "match":
        c.take("match")
        subject = c.expr()
        c.expect(":")
        c.end()
        arm_lines, j = block(lines, i + 1, indent)
        arms = []
        k = 0
        pending = []
        arm_indent = min((x.indent for x in arm_lines if x.toks), default=indent + 1)
        while k < len(arm_lines):
            al = arm_lines[k]
            if al.toks is None:
                k += 1
                continue
            if not al.toks:
                pending.append(Node("comment", al.number, text=al.comment))
                k += 1
                continue
            if al.indent != arm_indent:
                raise Error(f"{path}:{al.number}: unexpected indent")
            ac = Cursor(al.toks, path, al.number)
            patterns = []
            if ac.take("_"):
                patterns = None
            else:
                while True:
                    if ac.at("var"):
                        ac.fail("binding patterns are not in the subset")
                    patterns.append(ac.expr())
                    if not ac.take(","):
                        break
            ac.expect(":")
            body, k2 = sub_block(ac, arm_lines, k, path, arm_indent)
            arms.append(Node("arm", al.number, patterns=patterns, body=body, before=pending, comment=al.comment))
            pending = []
            k = k2
        return Node("match", ln.number, subject=subject, arms=arms, comment=ln.comment), j
    return statement_of(c, path, ln.number, lines), i + 1


def statement_of(c, path, number, lines):
    """A one-line statement."""
    comment = None
    for ln in lines:
        if ln.number == number:
            comment = ln.comment
    w = c.peek().text
    if w in ("if", "while", "for", "match"):
        c.fail(f"{w} on the same line as another's colon: give it its own line")
    if c.take("pass"):
        c.end()
        return Node("pass", number, comment=comment)
    if c.take("break"):
        c.end()
        return Node("break", number, comment=comment)
    if c.take("continue"):
        c.end()
        return Node("continue", number, comment=comment)
    if c.take("return"):
        value = None if c.done() else c.expr()
        c.end()
        return Node("return", number, value=value, comment=comment)
    if c.take("var"):
        name = c.name()
        typ = None
        if c.take(":="):
            value = c.expr()
        else:
            if c.take(":"):
                typ = parse_type(c)
            c.expect("=")
            value = c.expr()
        c.end()
        return Node("local", number, name=name, type=typ, value=value, comment=comment)
    if c.at("const"):
        c.fail("local constants are not in the subset: put it at the top of the script")
    e = c.expr()
    if c.at("=", "+=", "-=", "*=", "/=", "%="):
        op = c.take("=", "+=", "-=", "*=", "/=", "%=").text
        if e.kind != "name":
            c.fail("assign to a variable only")
        value = c.expr()
        c.end()
        return Node("assign", number, target=e.name, op=op, value=value, comment=comment)
    c.end()
    if e.kind != "call":
        c.fail("a statement that does nothing")
    return Node("expr", number, value=e, comment=comment)


# --- types and C++ ----------------------------------------------------------------------------

INT, BOOL, REAL, VOID, VEC = "int", "bool", "float", "void", "Vector3"
# What a Vector3 can be asked: its parameters' types and its result's.
VEC_PARTS = ("x", "y", "z")
VEC_NAMED = {"ZERO": (0, 0, 0), "UP": (0, 1, 0), "DOWN": (0, -1, 0), "LEFT": (-1, 0, 0), "RIGHT": (1, 0, 0),
             "FORWARD": (0, 0, -1), "BACK": (0, 0, 1)}
VEC_FUNCS = {"distance_to": ([VEC], REAL), "length": ([], REAL)}


class Writer:
    def __init__(self, script, host, path, namespace, forward=False):
        self.s, self.host, self.path, self.ns = script, host, path, namespace
        self.forward = forward
        self.enums = {e.name: e for e in script.enums}
        self.values = {}  # C++ enumerator -> enum, for clashes
        for e in script.enums:
            for v, _ in e.values:
                if v in self.values:
                    self.fail(e, f"{e.name}.{v} and {self.values[v]}.{v} would be the same name in C++")
                self.values[v] = e.name
        self.host_funcs = {f.name: f for f in host.funcs if not f.name.startswith("_")}
        self.host_vars = {v.name: v for v in host.vars if not v.name.startswith("_")}
        self.funcs = {f.name: f for f in script.funcs}
        self.consts = {}  # name -> type
        self.members = {}  # name -> type
        self.scopes = []
        self.ret = None
        self.cls = class_name(script, path)
        # Whether the C++ names Host::vec: the script does (ctype), or the host --forward writes.
        self.vecs = forward and any(VEC in [f.ret] + [p for _, p in f.params] for f in self.host_funcs.values())

    def fail(self, node, msg):
        raise Error(f"{self.path}:{node.line}: {msg}")

    def cname(self, name):
        return name + "_" if name in CPP_KEYWORDS else name

    def ctype(self, t, node):
        if t == INT:
            return "int32_t"
        if t == BOOL:
            return "bool"
        if t == REAL:
            return "real"
        if t == VOID:
            return "void"
        if t == VEC:
            self.vecs = True
            return "vec"
        if t in self.enums:
            return t
        self.fail(node, f"{t} is not a type in the subset")

    def type_of_name(self, t, node):
        if t in (INT, BOOL, REAL, VOID, VEC) or t in self.enums:
            return t
        if t == "Variant" or t is None:
            return None
        self.fail(node, f"{t} is not a type in the subset")

    # An expression's C++ and its type.
    def expr(self, e):
        k = e.kind
        if k == "int":
            return str(e.value), INT
        if k == "float":
            return f"Host::lit({e.text if '.' in e.text or 'e' in e.text.lower() else e.text + '.0'})", REAL
        if k == "bool":
            return ("true" if e.value else "false"), BOOL
        if k == "name":
            n = e.name
            for scope in reversed(self.scopes):
                if n in scope:
                    return self.cname(n), scope[n]
            if n in self.members:
                return self.cname(n), self.members[n]
            if n in self.consts:
                return self.cname(n), self.consts[n]
            if n in self.host_vars:
                return f"this->{n}", self.type_of_name(self.host_vars[n].type, e)
            if n in self.funcs or n in self.host_funcs:
                self.fail(e, f"call {n}()")
            if n in self.enums:
                self.fail(e, f"use one of {n}'s values")
            self.fail(e, f"{n} isn't declared in the script or its host")
        if k == "attr":
            if e.obj.kind == "name" and e.obj.name in self.enums:
                en = self.enums[e.obj.name]
                if e.name not in [v for v, _ in en.values]:
                    self.fail(e, f"{en.name} has no {e.name}")
                return f"{en.name}::{e.name}", en.name
            if e.obj.kind == "name" and e.obj.name == VEC:
                self.vecs = True
                if e.name not in VEC_NAMED:
                    self.fail(e, f"Vector3.{e.name} is not in the subset")
                return "vec::make(" + ", ".join(f"Host::lit({c}.0)" for c in VEC_NAMED[e.name]) + ")", VEC
            if e.obj.kind != "name" or e.obj.name not in self.enums:
                obj, t = self.expr(e.obj)  # not declared: says so
                if t == VEC:
                    if e.name in VEC_PARTS:
                        return f"{self.receiver(e.obj, obj)}.get_{e.name}()", REAL
                    if e.name in VEC_FUNCS:
                        self.fail(e, f"call {e.name}()")
                    self.fail(e, f"a Vector3's {e.name} is not in the subset")
            self.fail(e, "only an enum's values are reached with a dot")
        if k == "call":
            return self.call(e)
        if k == "neg":
            a, t = self.expr(e.a)
            if t not in (INT, REAL, VEC):
                self.fail(e, "minus what?")
            return f"-{self.paren(e.a, a)}", t
        if k == "not":
            a, t = self.expr(e.a)
            self.need_bool(e, t)
            return f"!{self.paren(e.a, a)}", BOOL
        if k == "ternary":
            c, ct = self.expr(e.cond)
            self.need_bool(e, ct)
            y, yt = self.expr(e.yes)
            n, nt = self.expr(e.no)
            if yt != nt:
                self.fail(e, f"both sides of an if-else value must be the same type ({yt}, {nt})")
            return f"({c} ? {y} : {n})", yt
        if k == "bin":
            return self.binary(e)
        self.fail(e, f"not in the subset: {k}")

    PREC = {"||": 1, "&&": 2, "==": 3, "!=": 3, "<": 3, "<=": 3, ">": 3, ">=": 3, "+": 4, "-": 4,
            "*": 5, "/": 5, "%": 5}

    def receiver(self, node, text):
        """node's C++, to take a . after it (a ternary's has its parentheses already)."""
        return f"({text})" if node.kind in ("bin", "neg") else text

    def paren(self, node, text, parent=None, right=False):
        """node's C++, in parentheses where C++ would read it otherwise (or warn that it might)."""
        if node.kind == "ternary":
            return f"({text})"
        if node.kind != "bin":
            return text
        if parent is None:
            return f"({text})"
        mine, theirs = self.PREC[node.op], self.PREC[parent]
        if mine < theirs or (mine == theirs and (right or mine == 3)) or (node.op == "&&" and parent == "||"):
            return f"({text})"
        return text

    def need_bool(self, e, t):
        if t != BOOL:
            self.fail(e, f"a condition must be a bool, not {t}")

    def binary(self, e):
        a, at = self.expr(e.a)
        b, bt = self.expr(e.b)
        op = e.op
        pa, pb = self.paren(e.a, a, op), self.paren(e.b, b, op, right=True)
        if op in ("&&", "||"):
            self.need_bool(e, at)
            self.need_bool(e, bt)
            return f"{pa} {op} {pb}", BOOL
        if op in ("==", "!=", "<", "<=", ">", ">="):
            ok = at == bt or {at, bt} <= {INT, REAL} or (at in self.enums and bt == INT) or (bt in self.enums and at == INT)
            if not ok or at == VEC:
                self.fail(e, f"can't compare {at} with {bt}")
            if {at, bt} == {INT, REAL}:
                self.fail(e, "compare a float with a float: write the int as a float")
            return f"{pa} {op} {pb}", BOOL
        if VEC in (at, bt):
            if op in ("+", "-") and at == bt:
                return f"{pa} {op} {pb}", VEC
            if op == "*" and REAL in (at, bt):  # the vector first, for Host::vec's one operator
                if at == VEC:
                    return f"{pa} * {pb}", VEC
                return f"{self.paren(e.b, b, op)} * {self.paren(e.a, a, op, right=True)}", VEC
            if op == "*" and INT in (at, bt):
                self.fail(e, "a Vector3 times a float: write the int as a float")
            self.fail(e, f"no {op} for {at} and {bt} in the subset")
        if at in self.enums or bt in self.enums or BOOL in (at, bt):
            self.fail(e, f"no {op} for {at} and {bt}")
        if at == INT and bt == INT:
            return f"{pa} {op} {pb}", INT
        if op in ("+", "-"):
            if at != bt:
                self.fail(e, "add a float to a float: write the int as a float")
            return f"{pa} {op} {pb}", REAL
        if op == "%":
            self.fail(e, "% of a float is not in the subset")
        if at == REAL and bt == REAL:
            self.fail(e, f"a float {op} a float is not in the subset yet (the host's real may be an integer)")
        if op == "/" and at == INT:
            self.fail(e, "an int over a float is not in the subset yet")
        return f"{pa} {op} {pb}", REAL

    def call(self, e):
        if e.fn.kind == "attr" and e.fn.obj.kind == "name" and e.fn.obj.name in self.enums and e.fn.name == "size":
            if e.args:
                self.fail(e, "size() takes nothing")
            return f"{e.fn.obj.name}_size", INT
        if e.fn.kind == "attr" and not (e.fn.obj.kind == "name" and (e.fn.obj.name in self.enums or e.fn.obj.name == VEC)):
            return self.vec_call(e)
        if e.fn.kind == "name" and e.fn.name == VEC:
            args = [self.expr(a) for a in e.args]
            if [t for _, t in args] != [REAL] * 3:
                self.fail(e, "Vector3() takes three floats: write an int as a float")
            self.vecs = True
            return f"vec::make({', '.join(a for a, _ in args)})", VEC
        if e.fn.kind != "name":
            self.fail(e, "call a function of the script or its host")
        n = e.fn.name
        if n in self.funcs:
            f, prefix = self.funcs[n], ""
        elif n in self.host_funcs:
            f, prefix = self.host_funcs[n], "this->"
        else:
            self.fail(e, f"{n}() isn't a function of the script or its host")
        if len(e.args) != len(f.params):
            self.fail(e, f"{n}() takes {len(f.params)} argument(s)")
        args = []
        for arg, (pname, ptype) in zip(e.args, f.params):
            text, t = self.expr(arg)
            want = self.type_of_name(ptype, e) if prefix == "" else host_type(ptype)
            if want is not None and not compatible(want, t, self.enums):
                self.fail(e, f"{n}()'s {pname} is {want}, not {t}")
            args.append(text)
        ret = self.type_of_name(f.ret, e) if prefix == "" else host_type(f.ret)
        if ret is None:
            self.fail(e, f"{n}() gives a {f.ret}, which is not in the subset")
        return f"{prefix}{self.cname(n)}({', '.join(args)})", ret

    def vec_call(self, e):
        """a.distance_to(b): a function of a Vector3's."""
        n = e.fn.name
        obj, t = self.expr(e.fn.obj)
        if t != VEC or n not in VEC_FUNCS:
            self.fail(e, f"a {t}'s {n}() is not in the subset")
        want, ret = VEC_FUNCS[n]
        if len(e.args) != len(want):
            self.fail(e, f"{n}() takes {len(want)} argument(s)")
        args = []
        for arg, w in zip(e.args, want):
            text, at = self.expr(arg)
            if at != w:
                self.fail(e, f"{n}() takes a {w}, not {at}")
            args.append(text)
        return f"{self.receiver(e.fn.obj, obj)}.{n}({', '.join(args)})", ret

    # Statements, as lines of C++.
    def block(self, body, depth, out, locals_=None):
        self.scopes.append(locals_ or {})
        for st in body:
            self.stmt(st, depth, out)
        self.scopes.pop()

    def tail(self, st):
        return f" // {st.comment.lstrip('#').strip()}" if getattr(st, "comment", None) else ""

    def stmt(self, st, d, out):
        pad = "\t" * d
        k = st.kind
        if k == "comment":
            out.append(f"{pad}// {st.text.lstrip('#').strip()}")
        elif k == "pass":
            if st.comment:
                out.append(f"{pad}{self.tail(st).strip()}")
        elif k in ("break", "continue"):
            out.append(f"{pad}{k};{self.tail(st)}")
        elif k == "return":
            if st.value is None:
                if self.ret != VOID:
                    self.fail(st, "return a value")
                out.append(f"{pad}return;{self.tail(st)}")
            else:
                v, t = self.expr(st.value)
                if not compatible(self.ret, t, self.enums):
                    self.fail(st, f"return a {self.ret}, not a {t}")
                out.append(f"{pad}return {v};{self.tail(st)}")
        elif k == "local":
            v, t = self.expr(st.value)
            want = self.type_of_name(st.type, st) if st.type else t
            if want == VOID:
                self.fail(st, "nothing to keep")
            if not compatible(want, t, self.enums):
                self.fail(st, f"{st.name} is {want}, not {t}")
            if any(st.name in s for s in self.scopes) or st.name in self.members:
                self.fail(st, f"{st.name} is already declared")
            self.scopes[-1][st.name] = want
            out.append(f"{pad}{self.ctype(want, st)} {self.cname(st.name)} = {v};{self.tail(st)}")
        elif k == "assign":
            n = st.target
            t = None
            for scope in reversed(self.scopes):
                if n in scope:
                    t = scope[n]
                    break
            else:
                if n in self.members:
                    t = self.members[n]
                elif n in self.consts:
                    self.fail(st, f"{n} is a constant")
                else:
                    self.fail(st, f"{n} isn't a variable of the script")
            v, vt = self.expr(st.value)
            if st.op == "=":
                if not compatible(t, vt, self.enums):
                    self.fail(st, f"{n} is {t}, not {vt}")
            else:
                fake = Node("bin", st.line, op=st.op[0], a=Node("name", st.line, name=n), b=st.value)
                whole, rt = self.binary(fake)
                if rt != t:
                    self.fail(st, f"{n} {st.op} gives a {rt}")
                if t == VEC:  # Host::vec needs no operators of its own for these
                    out.append(f"{pad}{self.cname(n)} = {whole};{self.tail(st)}")
                    return
            out.append(f"{pad}{self.cname(n)} {st.op} {v};{self.tail(st)}")
        elif k == "expr":
            v, _ = self.expr(st.value)
            out.append(f"{pad}{v};{self.tail(st)}")
        elif k == "if":
            for idx, (cond, body) in enumerate(st.arms):
                c, ct = self.expr(cond)
                self.need_bool(st, ct)
                lead = "if" if idx == 0 else "} else if"
                out.append(f"{pad}{lead} ({c}) {{{self.tail(st) if idx == 0 else ''}")
                self.block(body, d + 1, out)
            if st.orelse is not None:
                out.append(f"{pad}}} else {{")
                self.block(st.orelse, d + 1, out)
            out.append(f"{pad}}}")
        elif k == "while":
            c, ct = self.expr(st.cond)
            self.need_bool(st, ct)
            out.append(f"{pad}while ({c}) {{{self.tail(st)}")
            self.block(st.body, d + 1, out)
            out.append(f"{pad}}}")
        elif k == "for":
            parts = [self.expr(a) for a in st.args]
            if any(t != INT for _, t in parts):
                self.fail(st, "range() counts in ints")
            if len(parts) == 1:
                lo, hi, step = "0", parts[0][0], "1"
            else:
                lo, hi = parts[0][0], parts[1][0]
                step = parts[2][0] if len(parts) == 3 else "1"
            if len(parts) == 3 and not re.fullmatch(r"-?\d+", step.replace(" ", "")):
                self.fail(st, "range()'s step must be a number written out")
            down = step.startswith("-")
            v = self.cname(st.var)
            cmp = ">" if down else "<"
            inc = f"++{v}" if step == "1" else f"{v} += {step}"
            out.append(f"{pad}for (int32_t {v} = {lo}; {v} {cmp} {hi}; {inc}) {{{self.tail(st)}")
            self.block(st.body, d + 1, out, {st.var: INT})
            out.append(f"{pad}}}")
        elif k == "match":
            subj, t = self.expr(st.subject)
            if t != INT and t not in self.enums:
                self.fail(st, "match an int or an enum")
            out.append(f"{pad}switch ({subj}) {{{self.tail(st)}")
            seen = set()
            has_default = False
            for arm in st.arms:
                for c in arm.before:
                    self.stmt(c, d, out)
                if arm.patterns is None:
                    has_default = True
                    out.append(f"{pad}default: {{{self.tail(arm)}")
                else:
                    for p in arm.patterns:
                        pv, pt = self.expr(p)
                        if p.kind not in ("int", "attr", "name", "neg"):
                            self.fail(p, "a pattern must be a constant")
                        if not compatible(t, pt, self.enums):
                            self.fail(p, f"a {pt} pattern for a {t}")
                        if pv in seen:
                            self.fail(p, f"{pv} is matched twice")
                        seen.add(pv)
                    labels = [f"case {self.expr(p)[0]}:" for p in arm.patterns]
                    for lab in labels[:-1]:
                        out.append(f"{pad}{lab}")
                    out.append(f"{pad}{labels[-1]} {{{self.tail(arm)}")
                self.block(arm.body, d + 1, out)
                out.append(f"{pad}\tbreak;")
                out.append(f"{pad}}}")
            if not has_default:
                out.append(f"{pad}default:")
                out.append(f"{pad}\tbreak;")
            out.append(f"{pad}}}")
        else:
            self.fail(st, f"not in the subset: {k}")

    def write(self, script_rel, host_rel):
        s = self.s
        top, members = [], []

        def doc_lines(node, pad=""):
            return [f"{pad}// {d[2:].strip()}" if d[2:].strip() else f"{pad}//" for d in node.doc]

        # Enums and the constants that don't need the host: the namespace's.
        for e in s.enums:
            top += doc_lines(e)
            hi = max(v for _, v in e.values)
            lo = min(v for _, v in e.values)
            under = "uint8_t" if lo >= 0 and hi < 256 else "int32_t"
            top.append(f"enum {e.name} : {under} {{")
            for v, n in e.values:
                top.append(f"\t{v} = {n},")
            top.append("};")
            top.append(f"constexpr int {e.name}_size = {len(e.values)};")
            if [n for _, n in e.values] == list(range(len(e.values))):
                names = ", ".join(f'"{v}"' for v, _ in e.values)
                top.append(f"constexpr const char * {e.name}_names[] = {{ {names} }};")
            top.append("")
        for c in s.consts:
            self.consts[c.name] = None
        for c in s.consts:
            del self.consts[c.name]
            v, t = self.expr(c.value)
            want = self.type_of_name(c.type, c) if c.type else t
            if not compatible(want, t, self.enums):
                self.fail(c, f"{c.name} is {want}, not {t}")
            if c.name in self.values:
                self.fail(c, f"{c.name} is also an enum's value: in C++ they'd be the same name")
            self.consts[c.name] = want
            tail = self.tail(c)
            if want in (REAL, VEC) or "Host::" in v:
                members += doc_lines(c, "\t")
                members.append(f"\tstatic constexpr {self.ctype(want, c)} {self.cname(c.name)} = {v};{tail}")
            else:
                top += doc_lines(c)
                top.append(f"constexpr {self.ctype(want, c)} {self.cname(c.name)} = {v};{tail}")
        if top and top[-1] != "":
            top.append("")
        if members:
            members.append("")
        for vdecl in s.vars:
            if vdecl.value is None:
                if vdecl.type is None:
                    self.fail(vdecl, f"give {vdecl.name} a type or a value")
                t = self.type_of_name(vdecl.type, vdecl)
                v = {INT: "0", BOOL: "false", REAL: "Host::lit(0.0)", VEC: "vec {}"}.get(t, f"static_cast<{t}>(0)")
            else:
                v, t = self.expr(vdecl.value)
                if vdecl.type:
                    want = self.type_of_name(vdecl.type, vdecl)
                    if not compatible(want, t, self.enums):
                        self.fail(vdecl, f"{vdecl.name} is {want}, not {t}")
                    t = want
            if vdecl.name in self.host_funcs or vdecl.name in self.host_vars:
                self.fail(vdecl, f"the host has a {vdecl.name} already")
            self.members[vdecl.name] = t
            members += doc_lines(vdecl, "\t")
            members.append(f"\t{self.ctype(t, vdecl)} {self.cname(vdecl.name)} = {v};{self.tail(vdecl)}")
        if s.vars:
            members.append("")
        for f in s.funcs:
            if f.name in self.host_funcs and f.name != "run":
                h = self.host_funcs[f.name]
                if len(h.params) != len(f.params):
                    self.fail(f, f"{f.name} overrides the host's, which takes {len(h.params)} argument(s)")
            params = {}
            plist = []
            for pname, ptype in f.params:
                t = self.type_of_name(ptype, f)
                params[pname] = t
                plist.append(f"{self.ctype(t, f)} {self.cname(pname)}")
            self.ret = self.type_of_name(f.ret, f)
            members += doc_lines(f, "\t")
            members.append(f"\t{self.ctype(self.ret, f)} {self.cname(f.name)}({', '.join(plist)}) {{")
            body = []
            self.block(f.body, 2, body, params)
            members += body
            members.append("\t}")
            members.append("")
        while members and members[-1] == "":
            members.pop()

        head = [
            f"// Made by native/tools/gdsub.py from {script_rel}, whose host is {host_rel}: edit",
            "// those, not this. ./native/tests/run.sh checks that it is up to date.",
            "//",
        ] + [f"//{d[2:]}".rstrip() for d in s.doc] + [
            "#pragma once",
            "#include <stdint.h>",
            "",
            f"namespace {self.ns} {{",
            "",
        ]
        body = top + [f"template <typename Host> struct {self.cls} : Host {{",
                      "\tusing real = typename Host::real;"] + (
                          ["\tusing vec = typename Host::vec;"] if self.vecs else []) + [
                      "\tusing Host::Host;",
                      ""] + members + ["};", ""] + (self.forwarder(host_rel) if self.forward else []) + [
                          f"}} // namespace {self.ns}", ""]
        return "\n".join(head + body)

    def forwarder(self, host_rel):
        """--forward: the C++ host, for a host whose every function hands on to its body by the
        same name. Its floats are thousandths (metres as millimetres, seconds as milliseconds)."""
        out = [f"// The host, as {host_rel}: each function hands on to the body",
               "// by the same name. The script's floats are thousandths here: metres as millimetres,",
               "// seconds as milliseconds."]
        if self.vecs:
            out += ["// Its Vector3s are Vec, whose real is this one."]
        out += [f"template <typename Body{', typename Vec' if self.vecs else ''}> struct host {{",
               "\tusing real = int32_t;"] + (["\tusing vec = Vec;"] if self.vecs else []) + [
               "\tstatic constexpr real lit(double v) { return static_cast<real>(v * 1000 + (v < 0 ? -0.5 : 0.5)); }",
               "",
               "\tBody * body = nullptr;",
               "",
               "protected:"]
        for f in self.host.funcs:
            if f.name.startswith("_") or f.name in self.funcs:
                continue
            params, args = [], []
            for pname, ptype in f.params:
                t = host_type(ptype)
                if t is None:
                    self.fail(f, f"the host's {f.name}()'s {pname} needs a type of the subset")
                params.append(f"{self.ctype(t, f)} {self.cname(pname)}")
                args.append(self.cname(pname))
            ret = host_type(f.ret)
            if ret is None:
                self.fail(f, f"the host's {f.name}() needs a return type of the subset")
            call = f"body->{self.cname(f.name)}({', '.join(args)})"
            out.append(f"\t{self.ctype(ret, f)} {self.cname(f.name)}({', '.join(params)}) {{ "
                       f"{'return ' if ret != VOID else ''}{call}; }}")
        of = "Body, Vec" if self.vecs else "Body"
        out += ["};", "", f"// The script on a body: {self.cls}<host<{of}>>.",
                f"template <{', '.join('typename ' + t for t in of.split(', '))}> using brain = {self.cls}<host<{of}>>;", ""]
        return out


def host_type(t):
    """A host function's parameter or result, as the subset sees it: the host may take an int
    where the script passes an enum."""
    return {"int": INT, "bool": BOOL, "float": REAL, "void": VOID, "Vector3": VEC}.get(t)


def compatible(want, got, enums):
    if want == got:
        return True
    if want == INT and got in enums:
        return True
    return False


def class_name(script, path):
    if script.class_name:
        return script.class_name
    stem = os.path.splitext(os.path.basename(path))[0]
    return "".join(p.capitalize() for p in stem.split("_"))


def project_root(path):
    d = os.path.dirname(os.path.abspath(path))
    while True:
        if os.path.exists(os.path.join(d, "project.godot")):
            return d
        up = os.path.dirname(d)
        if up == d:
            return os.getcwd()
        d = up


def main():
    ap = argparse.ArgumentParser(description="A subset of GDScript, turned into C++.")
    ap.add_argument("script")
    ap.add_argument("out")
    ap.add_argument("--namespace", required=True)
    ap.add_argument("--check", action="store_true", help="fail if out is not up to date")
    ap.add_argument("--forward", action="store_true", help="also write the C++ host, for a host "
                    "whose every function hands on to its body by the same name (`body.f(...)`)")
    ap.add_argument("--root", help="paths in the header are written from here (by default the "
                    "Godot project's folder, the nearest above the script with a project.godot)")
    a = ap.parse_args()
    try:
        text = open(a.script).read()
        script = parse(text, a.script)
        if not script.extends:
            raise Error(f'{a.script}: extend a host script by its path: extends "host.gd"')
        host_path = os.path.join(os.path.dirname(a.script), script.extends)
        host = parse(open(host_path).read(), host_path, host=True)
        root = a.root or project_root(a.script)
        rel = lambda p: os.path.relpath(p, root).replace(os.sep, "/")
        out = Writer(script, host, a.script, a.namespace, a.forward).write(rel(a.script), rel(host_path))
    except Error as e:
        sys.exit(f"gdsub: {e}")
    if a.check:
        old = open(a.out).read() if os.path.exists(a.out) else ""
        if old != out:
            sys.exit(f"gdsub: {a.out} is not what {a.script} makes now: run native/tools/gdsub.py")
        return
    with open(a.out, "w") as f:
        f.write(out)


if __name__ == "__main__":
    main()
