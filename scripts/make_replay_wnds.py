"""make_replay_wnds.py [game folder]

Writes both replay menu layouts with the details panel and the Open Folder button:
  GenOnline/data/contra/Window/Menus/ReplayMenu.wnd   from GenOnline's Zero Hour layout, for the data pack
  resources/replay-menu/ReplayMenu.wnd                from the mod's layout, for the offline menu
  build/replay-menu/!!!!!!!ReplayMenu.big             the offline layout packed for the game folder

The offline layout ships in an archive, because GenOnline's data pack must win over it and a loose file would beat both.
"""
import os
import re
import struct
import sys

REPO = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
GAME = sys.argv[1] if len(sys.argv) > 1 else r"C:\Games\contra\contraprerelease"
MENU = os.path.join("Window", "Menus", "ReplayMenu.wnd")
OFFLINE = os.path.join(REPO, "resources", "replay-menu", "ReplayMenu.wnd")
STAGE = os.path.join(REPO, "build", "replay-menu")
BIG = "!!!!!!!ReplayMenu.big"

YELLOW, DIM, WHITE, AMBER = "240 215 34 255", "169 169 169 255", "255 255 255 255", "232 163 58 255"
LINE = "100 90 4 255"
BUTTONS = ("ButtonLoadReplay", "ButtonDeleteReplay", "ButtonCopyReplay", "ButtonOpenReplayFolder", "ButtonBack")

LAYOUTS = {
    "genonline": dict(
        title="GOTitle", name="GOMinorTitle", regular="GOLabelRegular", version="GOLabelSmall", small="GOLabelSmall",
        list=(33, 76, 480, 513), columns=(41, 33, 26), panel=(486, 76, 767, 513), top=80,
        buttons=(33, 767, 519, 556), gap=6, frame=None),
    "mod": dict(
        title="Title", name="Button", regular="LabelRegular", version="LabelSmall9", small="LabelSmall",
        list=(56, 144, 438, 505), columns=(39, 33, 28), panel=(444, 144, 744, 505), top=148,
        buttons=(56, 744, 511, 545), gap=6, frame=((52, 86, 748, 444), (52, 86, 748, 552))),
}


def read_big(path, name):
    with open(path, "rb") as f:
        if f.read(4) not in (b"BIGF", b"BIG4"):
            return None
        f.read(4)
        count, _ = struct.unpack(">II", f.read(8))
        for _ in range(count):
            offset, size = struct.unpack(">II", f.read(8))
            entry = bytearray()
            while (c := f.read(1)) not in (b"\0", b""):
                entry += c
            if entry.decode("latin-1").replace("/", "\\").lower() == name.lower():
                f.seek(offset)
                return f.read(size)
    return None


def mod_layout():
    """The layout the mod ships: the first archive in load order that holds one, this script's own left out."""
    for big in sorted((n for n in os.listdir(GAME) if n.lower().endswith(".big") and n != BIG), key=str.lower):
        data = read_big(os.path.join(GAME, big), MENU)
        if data is not None:
            print("mod layout from", big)
            return data
    sys.exit("no archive in %s holds %s" % (GAME, MENU))


def block(lines, name):
    """The lines of one window, its CHILD line included."""
    at = [i for i, l in enumerate(lines) if l.strip() == 'NAME = "ReplayMenu.wnd:%s";' % name]
    if name == "":
        at = [i for i in at if any("STATICTEXT;" in l for l in lines[i - 6:i])]
    if len(at) != 1:
        sys.exit("%d windows named %r" % (len(at), name))
    start = at[0]
    while lines[start].strip() != "WINDOW":
        start -= 1
    indent = lines[start][:len(lines[start]) - len(lines[start].lstrip())]
    end = at[0]
    while lines[end] != indent + "END":
        end += 1
    return start - 1, end + 1


def set_rect(lines, rect):
    i = next(i for i, l in enumerate(lines) if "SCREENRECT" in l)
    lines[i] = re.sub(r"UPPERLEFT: \d+ \d+", "UPPERLEFT: %d %d" % rect[:2], lines[i])
    lines[i + 1] = re.sub(r"BOTTOMRIGHT: \d+ \d+", "BOTTOMRIGHT: %d %d" % rect[2:], lines[i + 1])


def set_line(lines, key, value):
    i = next(i for i, l in enumerate(lines) if l.strip().startswith(key + " ="))
    lines[i] = re.sub(r"= .*", lambda m: "= " + value, lines[i])


def clone(source, name, rect, indent, template=None, code_text=False, color=None, fill=None):
    shift = len(indent) - (len(source[0]) - len(source[0].lstrip()))
    lines = [" " * shift + l if shift > 0 else l[-shift:] if shift < 0 else l for l in source]
    set_rect(lines, rect)
    set_line(lines, "NAME", '"ReplayMenu.wnd:%s";' % name)
    if template:
        set_line(lines, "HEADERTEMPLATE", '"%s";' % template)
    # the code sets the text; the engine crashes on an empty TEXT value
    if code_text:
        lines = [l for l in lines if not l.strip().startswith("TEXT =")]
    if color:
        i = next(i for i, l in enumerate(lines) if "TEXTCOLOR" in l)
        for k, state in ((i, "ENABLED"), (i + 2, "HILITE")):
            lines[k] = re.sub(state + r":( +)\d+ \d+ \d+ \d+", lambda m: state + ":" + m[1] + color, lines[k])
    lines = [l.replace("47 55 168 255", LINE) for l in lines]
    if fill:
        i = next(i for i, l in enumerate(lines) if "ENABLEDDRAWDATA" in l and "DISABLED" not in l)
        lines[i] = re.sub(r"COLOR: \d+ \d+ \d+ \d+, BORDER", "COLOR: %s, BORDER" % fill, lines[i])
    return lines


def make(data, spec):
    text = data.decode("latin-1")
    eol = "\r\n" if "\r\n" in text else "\n"
    lines = text.split(eol)

    a, b = block(lines, "Line")
    user, indent = lines[a:b], lines[a][:len(lines[a]) - len(lines[a].lstrip())]
    a, b = block(lines, "")
    label = lines[a:b]
    a, b = block(lines, "ButtonCopyReplay")
    button = lines[a:b]

    left, top, right, bottom = spec["panel"]
    y, tx, tr = spec["top"], left + 138, right - 3
    new = []
    new += clone(user, "WinReplayDetails", spec["panel"], indent, fill="0 0 0 126")
    new += clone(user, "WinReplayMap", (left + 6, y + 2, left + 131, y + 169), indent)
    new += clone(user, "WinReplayPlayers", (left + 6, y + 177, right - 4, bottom - 4), indent, template=spec["regular"], color=YELLOW)
    for name, y0, y1, template, color in (
            ("Map", 0, 32, "name", WHITE),
            ("LengthLabel", 33, 45, "small", DIM), ("Length", 45, 69, "title", YELLOW),
            ("PlayedLabel", 71, 83, "small", DIM), ("Played", 83, 98, "regular", WHITE),
            ("VersionLabel", 101, 113, "small", DIM), ("Version", 113, 128, "version", WHITE),
            ("Note", 131, 169, "small", AMBER)):
        new += clone(label, "StaticTextReplay" + name, (tx, y + y0, tr, y + y1), indent, template=spec[template], code_text=True, color=color)
    new += clone(button, "ButtonOpenReplayFolder", (0, 0, 1, 1), indent, code_text=True)

    a, b = block(lines, "Line")
    lines[b:b] = new

    x0, x1, y0, y1 = spec["buttons"]
    width = (x1 - x0 - spec["gap"] * (len(BUTTONS) - 1)) / len(BUTTONS)
    for i, name in enumerate(BUTTONS):
        a, b = block(lines, name)
        part = lines[a:b]
        x = x0 + i * (width + spec["gap"])
        set_rect(part, (round(x), y0, round(x + width), y1))
        lines[a:b] = part

    a, b = block(lines, "ListboxReplayFiles")
    part = lines[a:b]
    set_rect(part, spec["list"])
    i = next(i for i, l in enumerate(part) if "COLUMNS:" in l)
    part[i] = re.sub(r"COLUMNS: \d+", "COLUMNS: 3", part[i])
    widths = [k for k, l in enumerate(part) if "COLUMNSWIDTH" in l]
    row = part[widths[0]]
    part[widths[0]:widths[-1] + 1] = [re.sub(r"\d+", str(w), row) for w in spec["columns"]]
    lines[a:b] = part

    if spec["frame"]:
        old, grown = spec["frame"]
        at = [i for i, l in enumerate(lines) if "UPPERLEFT: %d %d," % old[:2] in l and "BOTTOMRIGHT: %d %d," % old[2:] in lines[i + 1]]
        if len(at) != 1:
            sys.exit("%d frames at %s" % (len(at), old))
        lines[at[0] + 1] = lines[at[0] + 1].replace("%d %d," % old[2:], "%d %d," % grown[2:])
    return eol.join(lines).encode("latin-1")


def write(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    open(path, "wb").write(data)
    print("written", path, len(data))


def main():
    source = open(os.path.join(REPO, "GenOnline", "data", "zerohour", MENU), "rb").read()
    write(os.path.join(REPO, "GenOnline", "data", "contra", MENU), make(source, LAYOUTS["genonline"]))

    data = make(mod_layout(), LAYOUTS["mod"])
    write(OFFLINE, data)
    name = MENU.encode("ascii") + b"\0"
    header = 16 + 8 + len(name)
    write(os.path.join(STAGE, BIG), struct.pack("<4sI", b"BIGF", header + len(data)) + struct.pack(">II", 1, header)
          + struct.pack(">II", header, len(data)) + name + data)


main()
