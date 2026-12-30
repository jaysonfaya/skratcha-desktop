#!/usr/bin/env python3
"""skin_2x.py - the SKRATCHA skin (plugin/skins/TUI.json, MPC 3.10 shape) in the older shape that the MPC 2.x
desktop software (2.15) draws on the MPC's touchscreen in controller mode. Same as STRUMMA's tools/skin_2x.py:
  tabs version 3 (named root)      -> version 1 (root inline)
  component definitions version 4  -> version 2 (no repeats / hideQLinkBounds; SKRATCHA uses neither)
  actions version 2                -> version 1 unless they carry a handle remapping
  bounds version 2                 -> version 1 unless they need IndexedEnabling (layout, era, language, deck)
  FilmStrip knobs version 5        -> version 3 (keeps invert and dragOrientation, also AbsoluteRotaryKnob)
Everything else (images, buttons, labels, IndexedEnabling) stays as it is. The pictures are the same files.
Then, for MPC 2 only: the platter (a FilmStrip knob with AbsoluteRotaryKnob, which MPC 2.15 does not turn) becomes an
XY pad on the same place: X = Parameter 287, Y = Parameter 288 (the desktop shell's "Touch X" / "Touch Y", added
when it runs in the MPC software); the shell turns the finger's position into the platter angle. The pad's puck is
a transparent picture (sk_touch_puck.png, written next to the output TUI.json).

usage: skin_2x.py IN_TUI.json OUT_TUI.json [--only TAB,TAB]
"""
import json
import sys


def action(a):
    rm = a.get("handle remapping", {"map": []})
    if a.get("version", 1) >= 2 and rm.get("map"):
        return a
    return {"version": 1, "onAction": a["onAction"], "handler": a["handler"],
            "handleName": a["handleName"], "additionalData": a.get("additionalData", "")}


def bounds(b):
    iih = b.get("additionalInvalidatingHandles", [])
    o = {"version": 2 if iih else 1, "acceptsHWFocus": b["acceptsHWFocus"],
         "showWhenDataModelInvalid": b["showWhenDataModelInvalid"],
         "whenVisible": b["whenVisible"], "boundsType": b["boundsType"]}
    if b["boundsType"] == "Relative":
        o["relativeBounds"] = b["relativeBounds"]
    else:
        o["bounds"] = b["bounds"]
    if iih:
        o["additionalInvalidatingHandles"] = iih
    return o


def data(t, d):
    if t == "Knob" and d.get("knobType") == "FilmStrip" and d.get("version", 1) > 3:
        return {"version": 3, "knobType": "FilmStrip", "filmStrip": d["filmStrip"],
                "numFrames": d["numFrames"], "invert": d.get("invert", False),
                "dragOrientation": d.get("dragOrientation", "Vertical"),
                "handleName": d["handleName"]}
    if t == "Knob" and d.get("knobType") == "ValueSlider" and d.get("version", 1) > 1:
        return {"version": 1, "knobType": "ValueSlider", "textStyle": d["textStyle"], "handleName": d["handleName"]}
    if t == "Slider" and d.get("version", 1) > 3 and d.get("revealType", "Normal") == "Normal":
        o = dict(d)
        o["version"] = 3
        o.pop("revealType", None)
        return o
    return d


def entry(e):
    cd = e["componentData"]
    cd = {"version": cd["version"], "name": cd["name"], "type": cd["type"], "data": data(cd["type"], cd["data"])}
    return {"version": 2, "componentData": cd,
            "handle remapping": e.get("handle remapping", {"version": 1, "map": []}),
            "bounds": bounds(e["bounds"])}


def comp_def(d):
    if d.get("repeats", 1) != 1:
        raise SystemExit("repeats != 1 cannot be written for MPC 2.x")
    return {"version": 2,
            "actions": [action(a) for a in d.get("actions", [])],
            "backgroundData": d["backgroundData"],
            "ignoreMousePresses": d.get("ignoreMousePresses", False),
            "disableCoarseDataWheel": d.get("disableCoarseDataWheel", False),
            "componentsData": [entry(e) for e in d.get("componentsData", [])]}


def layout(pd):
    """every drawn element per tab: type, place, handles, picture - must be the same before and after"""
    defs = {kv["key"]: kv["value"] for kv in pd["componentDefinitions"]["localComponentDefinitions"]}
    out = {}
    for t in pd["tabs"]:
        root = t["componentDefinition"] if "componentDefinition" in t else defs[t["componentName"]]
        items = []

        def rec(d):
            for e in d.get("componentsData", []):
                cd, b = e["componentData"], e["bounds"]
                dd = cd["data"]
                items.append((cd["type"], json.dumps(b.get("bounds", b.get("relativeBounds"))),
                              json.dumps(e.get("handle remapping", {}).get("map", [])),
                              json.dumps(b.get("additionalInvalidatingHandles", [])),
                              dd.get("handleName", ""), dd.get("filmStrip", ""), dd.get("image", ""),
                              dd.get("onImage", ""), dd.get("offImage", ""), dd.get("dragOrientation", "")))
                if cd["type"] in defs:
                    rec(defs[cd["type"]])
        rec(root)
        out[t["tabName"]] = items
    return out


XY_X, XY_Y, PUCK = "Parameter 287", "Parameter 288", "sk_touch_puck.png"


def platter_to_xy(node, keep=()):
    """every rotary platter knob -> XY pad (returns how many); the finger fields of the browser keep their own parameters"""
    n = 0
    if isinstance(node, dict):
        cd = node.get("componentData")
        if cd and (cd["type"] == "XYPad" or (cd["type"] == "Knob" and cd["data"].get("dragOrientation") == "AbsoluteRotaryKnob")):
            cd["type"] = "XYPad"
            cd["data"] = {"version": 1, "xPositionHandle": XY_X, "yPositionHandle": XY_Y, "image": PUCK}
            n += 1
        for v in node.values():
            n += platter_to_xy(v, keep)
    elif isinstance(node, list):
        for v in node:
            if isinstance(v, dict) and v.get("key") in keep:
                continue
            n += platter_to_xy(v, keep)
    return n


def write_puck(path):
    import struct, zlib
    def chunk(t, d):
        return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xffffffff)
    raw = b"".join(b"\x00" + b"\x00\x00\x00\x00" * 4 for _ in range(4))
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 4, 4, 8, 6, 0, 0, 0)) + \
        chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(png)


def main():
    src, dst = sys.argv[1], sys.argv[2]
    only = sys.argv[sys.argv.index("--only") + 1].split(",") if "--only" in sys.argv else None
    t = json.load(open(src, encoding="utf-8"))
    pd = t["pageData"]
    local = pd["componentDefinitions"]["localComponentDefinitions"]
    byname = {kv["key"]: kv["value"] for kv in local}
    roots = set()
    tabs = []
    for tab in pd["tabs"]:
        if only and tab["tabName"] not in only:
            continue
        name = tab.get("componentName")
        root = byname[name] if name else tab["componentDefinition"]
        if name:
            roots.add(name)
        tabs.append({"version": 1, "tabName": tab["tabName"], "fnKeyIndex": tab["fnKeyIndex"],
                     "fnKeySubIndex": tab["fnKeySubIndex"], "componentDefinition": comp_def(root),
                     "qlinkBoundsData": tab.get("qlinkBoundsData", [])})
    newlocal = [{"key": kv["key"], "value": comp_def(kv["value"])} for kv in local if kv["key"] not in roots]
    out = {"pageData": {"version": 1,
                        "componentDefinitions": {"version": 2, "importFiles": [], "localComponentDefinitions": newlocal},
                        "info": pd["info"], "tabs": tabs}}
    for k in pd:
        if k not in out["pageData"]:
            out["pageData"][k] = pd[k]
    a, b = layout(pd), layout(out["pageData"])
    for k in b:
        if a[k] != b[k]:
            raise SystemExit("layout changed on tab " + k)
    if "--no-xy" not in sys.argv:
        n = platter_to_xy(out, ("skBrField", "skEdField"))
        if n == 0:
            raise SystemExit("no rotary platter found")
        import os
        write_puck(os.path.join(os.path.dirname(os.path.abspath(dst)), PUCK))
        print("platter -> XY pad:", n)
    with open(dst, "w", encoding="utf-8") as f:
        json.dump(out, f, separators=(",", ":"))
    print("tabs:", [x["tabName"] for x in tabs], "components:", len(newlocal))


if __name__ == "__main__":
    main()
