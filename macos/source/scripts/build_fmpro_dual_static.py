#!/usr/bin/env python3
"""Build the dual tactics overview, optionally with one native editable pitch."""
import argparse
import shutil
import struct
import sys
import zlib
from copy import deepcopy
from pathlib import Path
from xml.etree import ElementTree as ET

REPO = Path(__file__).resolve().parents[1]
if str(REPO) not in sys.path:
    sys.path.insert(0, str(REPO))

from fmpro.resource_archive import read_members
from scripts import fmpro_prematch_briefing_skin as briefing_skin
from scripts import fmpro_profile_skin as profile_skin
from scripts import fmpro_single_tactic_skin as single_skin
from scripts import fmpro_team_instructions_skin as team_instructions_skin

PANELS = Path.home() / "Games/FootballManager24/data/game/panels.fmf"
SIDE = "panels/tactics/tactics overview side panel.xml"
MATCH_SIDE = "panels/match/tactics overview side panel.xml"
MATCH_OVERVIEW = "panels/match/match tactics overview panel.xml"
OVERVIEW_CARD = "panels/tactics/tactics icon info panel overview.xml"
MATCH_RIGHT_CARD = "tactics/fmpro match out of possession card"
MATCH_CARD = "panels/tactics/tactics icon info panel overview match.xml"
PITCH = "panels/tactics/pitch with tactics container.xml"
MINI = "panels/tactics/tactics overview side panel minimised.xml"
PHASES = (
    ("fmpI", "tactics/fmpro static in possession", "有球   4-3-3"),
    ("fmpO", "tactics/fmpro static out of possession", "无球   4-4-2"),
)
# Keep both pitches above the recent match analysis, which starts at y=610.
PANEL_LEFT, PANEL_RIGHT, PANEL_TOP, PANEL_GAP = 3, 17, 42, 12
PITCH_WIDTH, PITCH_HEIGHT, HEADER_HEIGHT = 298, 500, 36
FORMATION_WIDTH = PANEL_LEFT + 2 * PITCH_WIDTH + PANEL_GAP + PANEL_RIGHT
INSTRUCTIONS_WIDTH, INSTRUCTIONS_GAP = 190, 8
BENCH_WIDTH, BENCH_RIGHT_INSET, ROSTER_GAP = 130, 5, 1
CARD_WIDTH, CARD_HEIGHT = 66, 56
PHASE_ANCHORS = (
    ("upper", 1, 37, (69, 132, 79)),
    ("lower", 293, 531, (91, 148, 86)),
)

TEAM = [
    (31, "埃德森", "门将 · 防守", 50, 89, 50, 89),
    (2, "沃克", "边后卫 · 策应", 87, 74, 87, 74),
    (3, "迪亚西", "中后卫 · 防守", 62, 78, 62, 78),
    (6, "奥科", "出球后卫 · 防守", 38, 78, 38, 78),
    (24, "格瓦迪奥尔", "边后卫 · 策应", 13, 74, 13, 74),
    (16, "罗德里", "防守中场 · 防守", 50, 58, 38, 52),
    (47, "福登", "前组织 · 策应", 36, 43, 62, 52),
    (17, "德布劳内", "前组织 · 策应", 64, 43, 38, 24),
    (11, "多库", "内切边锋 · 进攻", 19, 26, 13, 52),
    (9, "哈兰德", "全能前锋 · 进攻", 50, 14, 62, 24),
    (20, "席尔瓦", "边锋 · 进攻", 81, 26, 87, 52),
]


def _place(element, x, y, width, height):
    element.set("width", str(width))
    element.set("height", str(height))
    for side, offset in (("top", y), ("left", x)):
        ET.SubElement(element, "layout", {
            "class": "stick_to_object_attachment",
            "id": f"align_{side}",
            "offset": str(offset),
            "get_side": side,
            "set_side": side,
            "move_side": "true",
            "target": "main",
        })
    return element


def _spacer(parent):
    spacer = ET.SubElement(parent, "widget", {"class": "spacer", "id": "main"})
    ET.SubElement(spacer, "boolean", id="exclude_from_find", value="true")
    ET.SubElement(spacer, "layout", {
        "class": "stick_to_sides_attachment", "alignment": "all", "inset": "0",
    })


def _text(parent, value, x, y, width, height, size, colour, style="regular"):
    label = ET.SubElement(parent, "widget", {
        "class": "text", "text": value, "font": "text", "size": str(size),
        "style": style, "colour": colour, "alignment": "centre,can_scale",
        "multiline": "false", "wants_mouse_events": "false",
    })
    _place(label, x, y, width, height)


def _player_card(parent, number, name, role, x, y):
    card = ET.SubElement(parent, "container", wants_mouse_events="false")
    _place(card, x - CARD_WIDTH // 2, y - CARD_HEIGHT // 2, CARD_WIDTH, CARD_HEIGHT)
    _spacer(card)
    kit = ET.SubElement(card, "widget", {
        "class": "picture",
        "file": "pitch/icons/kit/large/simple kit",
        "red_replacement": "green 300" if number == 31 else "light blue 300",
        "green_replacement": "white",
        "image_alignment": "centre",
        "scale_picture": "true",
        "keep_aspect_ratio": "true",
        "wants_mouse_events": "false",
    })
    kit_left = (CARD_WIDTH - 26) // 2
    _place(kit, kit_left, 0, 26, 24)
    _text(card, str(number), kit_left, 3, 26, 18, 9, "black", "bold")
    band = ET.SubElement(card, "container", {
        "class": "main_box",
        "appearance": "boxes/custom/darken/rounded/normal/paper",
        "wants_mouse_events": "false",
    })
    _place(band, 0, 23, CARD_WIDTH, 33)
    _text(card, name, 1, 23, CARD_WIDTH - 2, 17, 11, "white", "semi_bold")
    _text(card, role, 1, 40, CARD_WIDTH - 2, 15, 10, "faded white")


def _phase_panel(title, phase, phase_drag=False):
    root = ET.Element("panel")
    _spacer(root)
    _text(root, title, 0, 0, PITCH_WIDTH, HEADER_HEIGHT, 14, "white", "semi_bold")
    # This is the same read-only pitch class used behind native team instruction options.
    pitch = ET.SubElement(root, "widget", {"class": "pitch", "wants_mouse_events": "false"})
    _place(pitch, 0, HEADER_HEIGHT, PITCH_WIDTH, PITCH_HEIGHT)
    for kind, key, value in (
        ("boolean", "pitch_is_read_only", "true"),
        ("boolean", "pitch_dont_draw_indicators", "true"),
        ("boolean", "pitch_draw_grass", "true"),
        ("string", "vertical", "true"),
        ("string", "pitch_alignment", "centre,can_scale"),
        ("string", "pitch_line_colour", "white"),
        ("integer", "pitch_touchline_width_percentage", "0"),
        ("integer", "line_width", "1"),
    ):
        ET.SubElement(pitch, kind, id=key, value=value)

    if phase_drag:
        for side, x, y, _ in PHASE_ANCHORS:
            marker = ET.SubElement(root, "widget", {
                "class": "picture",
                "file": f"fmpro/phase/{side}",
                "scale_picture": "true",
                "keep_aspect_ratio": "false",
                "wants_mouse_events": "false",
            })
            _place(marker, x, y, 4, 4)
        return root

    for number, name, role, in_x, in_y, out_x, out_y in TEAM:
        x, y = (in_x, in_y) if phase == 0 else (out_x, out_y)
        _player_card(root, number, name, role.partition(" · ")[0],
                     round(PITCH_WIDTH * x / 100),
                     HEADER_HEIGHT + round(PITCH_HEIGHT * y / 100))
    return root


def _board_container(root, order):
    background = root.find("./container[@id='bakC']")
    background_entry = order.find("./record[@entity_layout_id='it15']")
    order.insert(list(order).index(background_entry) + 1,
                 ET.Element("record", entity_layout_id="fmBG"))
    # FM24 fixes the clipping rectangle of bakC to its stock width.
    # Keep that native lookup and give the visible board its own container.
    stock_background = ET.Element("container", {
        "id": "bakC", "entity_layout_id": "it15", "width": background.get("width"),
    })
    stock_background.extend(deepcopy(background.findall("layout")))
    root.insert(list(root).index(background), stock_background)
    background.set("id", "fmBG")
    background.set("entity_layout_id", "fmBG")
    return background


def _overview_panel(root, editable, team_instructions=False, *, match=False, native_titles=False):
    sidebar_width, spacing, gap = (170, 4, 6) if match else (INSTRUCTIONS_WIDTH, INSTRUCTIONS_GAP, PANEL_GAP)
    formation_width = FORMATION_WIDTH - PANEL_GAP + gap
    order = root.find("./list[@id='draw_order']")
    background = _board_container(root, order)
    lt00 = background.find("./container[@id='lt00']")
    if lt00 is None:
        raise ValueError("原生侧栏缺少 lt00")

    lt00.set("width", str(formation_width))
    if match:
        background.find("./container[@id='at02']").set("width", str(sidebar_width))
        lt00.find("./layout[@id='align_left']").set("offset", str(spacing))
    # The overview controller can reset width attributes. Anchor both sides so
    # the bench and the roster start after the widened formation area.
    green_width = sidebar_width + spacing + formation_width + BENCH_WIDTH
    background.set("width", str(green_width))
    background_left = background.find("./layout[@id='align_left']")
    background_left.attrib.pop("move_side", None)
    background.insert(3, ET.Element("layout", {
        "class": "stick_to_object_attachment",
        "id": "align_right",
        "offset": str(-ROSTER_GAP),
        "get_side": "left",
        "set_side": "right",
        "target": "at04",
    }))
    # The native overlay takes its backdrop bounds from conG.
    instructions = root.find("./container[@id='conG']")
    instructions.attrib.pop("width")
    instructions_left = instructions.find("./layout[@id='align_left']")
    instructions_left.attrib.pop("move_side", None)
    instructions.insert(3, ET.Element("layout", {
        "class": "stick_to_object_attachment",
        "id": "align_right",
        "get_side": "right",
        "set_side": "right",
        "target": background.get("entity_layout_id"),
    }))
    bench = background.find("./container[@id='Subs']")
    bench_right = bench.find("./layout[@id='align_right']")
    bench_right.set("offset", str(-BENCH_RIGHT_INSET))
    if team_instructions:
        # Mirror the visible stock sidebar frame. Keep the bench and match
        # analysis inside the dark surface, including at its rounded corners.
        sidebar = background.find("./container[@id='at02']")
        panel_right = sidebar.find("./container[@id='Tein']/layout[@id='align_right']")
        card_right = (int(sidebar.get("width")) + int(panel_right.get("offset", "0"))
                      - team_instructions_skin.MINI_FRAME_INSET
                      - team_instructions_skin.MINI_CARD_SIDE_INSET)
        board_id = background.get("entity_layout_id")
        instructions_left.attrib.update(target=board_id, offset=str(card_right))
        top_bar = background.find("./container[@id='at01']")
        frame = int(sidebar.find("./container[@id='Tein']/layout[@id='align_left']").get("offset", "0"))
        instructions.find("./layout[@id='align_top']").attrib.update(
            target=board_id, offset=str(int(top_bar.get("height")) + frame))
        for edge in ("right", "bottom"):
            anchor = f"./layout[@id='align_{edge}']"
            instructions.find(anchor).attrib.update(target=board_id, offset=str(-frame))
            bench.find(anchor).set("offset", str(-frame - 2))
        lt00.find("./layout[@id='align_bottom']").set("offset", str(-frame))
    roster_left = root.find("./container[@id='tesA']/layout[@id='align_left']")
    roster_left.set("target", "main")
    roster_left.set("get_side", "left")
    roster_left.set("offset", str(green_width + ROSTER_GAP))
    for formation_id in ("frm0", "frm1", "frm2", "it30"):
        formation = lt00.find(f"./*[@id='{formation_id}']")
        anchor = formation.find("./layout[@id='align_left']")
        anchor.set("offset", str((formation_width - int(formation.get("width"))) // 2))

    it02 = lt00.find("./container[@id='it02']")
    pitch_entry = order.find("./record[@entity_layout_id='it02']") if order is not None else None
    if it02 is None or pitch_entry is None:
        raise ValueError("原生侧栏缺少 it02 或对应的 draw_order 记录")

    if editable:
        # Retain the stock it02/pitc binding and let FM handle drops and selection.
        for layout in it02.findall("layout"):
            it02.remove(layout)
        _place(it02, PANEL_LEFT, PANEL_TOP, PITCH_WIDTH, HEADER_HEIGHT + PITCH_HEIGHT)
    else:
        it02.set("hidden", "true")
        ET.SubElement(it02, "boolean", {"id": "hidden", "value": "true"})

    for index, (entity_id, file, _) in enumerate(PHASES):
        if editable and index == 0:
            continue
        panel = ET.Element("container", {
            "id": entity_id, "entity_layout_id": entity_id, "file": file,
            "wants_mouse_events": "false",
        })
        left = PANEL_LEFT + index * (PITCH_WIDTH + gap)
        _place(panel, left, PANEL_TOP, PITCH_WIDTH, HEADER_HEIGHT + PITCH_HEIGHT)
        layer = index if editable else index + 1
        lt00.insert(list(lt00).index(it02) + layer, panel)
        order.insert(list(order).index(pitch_entry) + layer,
                     ET.Element("record", entity_layout_id=entity_id))
    if native_titles:
        # Both native frames start with a 35px spacer. Overlay it without
        # changing either frame's height or the pitch's internal coordinates.
        for frame_id, key, caption in (("it02", "fmHI", "有球"), ("fmpO", "fmHO", "无球")):
            frame = lt00.find(f"./container[@id='{frame_id}']")
            left = int(frame.find("./layout[@id='align_left']").get("offset"))
            title = ET.SubElement(lt00, "widget", {
                "class": "text", "id": key, "entity_layout_id": key, "text": caption,
                "font": "label", "size": "large", "colour": "white", "alignment": "centre",
                "multiline": "false", "wants_mouse_events": "false",
            })
            _place(title, left, PANEL_TOP + 5, PITCH_WIDTH, 24)
            ET.SubElement(order, "record", entity_layout_id=key)
    return root


def _native_pitch(stock, *, match=False):
    panel = ET.fromstring(stock)
    host = panel.find(".//container[@id='pitc']/..")
    pitch = host.find("./container[@id='pitc']")
    pitch.set("id", "fmP2")
    host.remove(host.find("./container[@id='flTM']"))
    ET.SubElement(host, "container", id="fmRv", hidden="true")
    if match:
        pitch.find("./string[@id='show_extra_details_buttons']").set("value", "false")
        ET.SubElement(pitch, "boolean", id="allow_y_score_adjustment_for_roles", value="false")
        # plIC overrides the CLIENT_TACTIC default at card creation.
        ET.SubElement(pitch, "string", id="player_icon_file", value=MATCH_RIGHT_CARD)
    return panel


def _match_cards(output, members):
    # Use one overview card for all four pitches, including inherited skins.
    base = output / OVERVIEW_CARD
    parser = ET.XMLParser(target=ET.TreeBuilder(insert_comments=True))
    card = ET.fromstring(base.read_bytes() if base.is_file() else members[OVERVIEW_CARD], parser)
    if not any((output / "fonts").glob("tadu.*")):
        for widget in card.findall(".//widget[@font='tadu']"):
            widget.attrib.pop("font")
    # Centre the ink between the top status icon and the foot indicators.
    # The number sprites include transparent padding within the square.
    card.find(".//widget[@id='kitp']").attrib.update(
        number_width="26", number_height="26", number_inset_top="7",
        number_inset_left="0", number_inset_right="0", number_inset_bottom="0")
    _write(base, card)

    stock = ET.fromstring(members[MATCH_CARD])
    card.insert(1, stock.find("./flags[@id='selected_appearance']"))
    for key in ("inji", "goal"):
        overlay = f"./container/container[@id='{key}']/.."
        existing = card.find(overlay)
        if existing is not None:
            card.remove(existing)
        card.append(stock.find(overlay))
    # The detached owner keeps the career picker. Only the match owner
    # can supply the roster consumed by the native substitution picker.
    _write(output / "panels" / (MATCH_RIGHT_CARD + ".xml"), card)
    card.find(".//widget[@id='plPB']").set(
        "widget_type", stock.find(".//widget[@id='plPB']").get("widget_type"))
    _write(output / MATCH_CARD, card)


def _match_panels(output, members, single_tactic):
    root = _overview_panel(ET.fromstring(members[MATCH_SIDE]), True, True, match=True, native_titles=True)
    root.find(".//container[@id='Tein']").set("file", team_instructions_skin.CAREER_MINI)
    if single_tactic:
        single_skin.overview(root)
    right = root.find(".//container[@id='fmpO']")
    del right.attrib["file"]
    # Keep the goal lines aligned. Both frames use PANEL_TOP and the same
    # height from _overview_panel, including the native header spacer.
    right.extend(_native_pitch(members[PITCH], match=True))
    for key in ("bAnA", "dobm"):
        root.find(f".//widget[@id='{key}']").attrib.update(hidden="true", wants_mouse_events="false")
    _write(output / MATCH_SIDE, root)
    # Full already routes via tactics/tactics overview panel match. Redirect
    # the compact match host only, leaving the TacO resource untouched.
    compact = ET.fromstring(members[MATCH_OVERVIEW])
    compact.find(".//container[@id='siPN']").set("file", "match/tactics overview side panel")
    _write(output / MATCH_OVERVIEW, compact)
    _match_cards(output, members)


def _write(path, root):
    path.parent.mkdir(parents=True, exist_ok=True)
    ET.indent(root)
    ET.ElementTree(root).write(path, encoding="utf-8", xml_declaration=True)


def _anchor_png(rgb):
    def chunk(kind, data):
        return (struct.pack(">I", len(data)) + kind + data
                + struct.pack(">I", zlib.crc32(kind + data)))

    pixels = (b"\0" + bytes(rgb) * 4) * 4
    return (b"\x89PNG\r\n\x1a\n"
            + chunk(b"IHDR", struct.pack(">IIBBBBB", 4, 4, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(pixels))
            + chunk(b"IEND", b""))


def build(base, output, panels=PANELS, *, editable=False, phase_drag=False, team_instructions=False,
          single_tactic=True, profiles=True):
    base, output, panels = map(Path, (base, output, panels))
    if output.exists():
        raise FileExistsError(output)
    shutil.copytree(base, output)
    editable = editable or phase_drag
    if phase_drag:
        assets = output / "graphics/fmpro/phase"
        assets.mkdir(parents=True, exist_ok=True)
        for side, _, _, rgb in PHASE_ANCHORS:
            (assets / f"{side}.png").write_bytes(_anchor_png(rgb))
    for index, (_, file, title) in enumerate(PHASES):
        if editable:
            if index == 0:
                continue
            title = "无球阵型" if phase_drag else "无球  4-4-2 · 静态示意"
        _write(output / "panels" / f"{file}.xml", _phase_panel(title, index, phase_drag))
    native = editable and team_instructions and not phase_drag
    extras = (MATCH_SIDE, MATCH_OVERVIEW, MATCH_CARD, OVERVIEW_CARD, PITCH) if native else ()
    members = read_members(panels, (SIDE, MINI, *extras))
    if native:
        _match_panels(output, members, single_tactic)
        _write(output / "panels" / f"{PHASES[1][1]}.xml", _native_pitch(members[PITCH]))
    for name in (SIDE, MINI):
        root = ET.fromstring(members[name], parser=ET.XMLParser(target=ET.TreeBuilder(insert_comments=True)))
        if name == SIDE:
            _overview_panel(root, editable, team_instructions, native_titles=native)
        else:
            _board_container(root, root.find("./list[@id='draw_order']"))
        if team_instructions:
            root.find(".//container[@id='Tein']").set("file", team_instructions_skin.CAREER_MINI)
        if single_tactic:
            single_skin.overview(root)
        _write(output / name, root)
    if single_tactic:
        for path, root in single_skin.navigation(panels.with_name("skins.fmf")).items():
            _write(output / path, root)
        for path, root in single_skin.panels(panels).items():
            _write(output / path, root)
    if team_instructions:
        sources = read_members(panels, team_instructions_skin.STOCK_PANELS)
        for resource, panel in team_instructions_skin.career_panels(sources).items():
            _write(output / "panels" / f"{resource}.xml", panel)
    if profiles:
        for path, root in profile_skin.panels(read_members(panels, profile_skin.SOURCES)).items():
            _write(output / path, root)
    briefing_skin.install(output, panels)
    config = (output / "skin_config.xml").read_text(encoding="utf-8")
    name = "FMPro 双球场（拖放）" if editable else "FMPro 双球场（静态）"
    skin_id = "fmpro_dual_drag" if editable else "fmpro_dual_static"
    if phase_drag:
        name = "FMPro 双球场（无球编辑）"
        skin_id = "fmpro_phase_drag"
    config = config.replace('value="FMPro Native"', f'value="{name}"')
    config = config.replace('value="fmpro_native"', f'value="{skin_id}"')
    config = config.replace('value="0.1.0"', 'value="0.4.0"')
    (output / "skin_config.xml").write_text(config, encoding="utf-8")
    return output


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--base", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--panels", type=Path, default=PANELS)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--editable", action="store_true", help="Use FM24's native pitch on the left")
    mode.add_argument("--phase-drag", action="store_true", help="Prepare the right pitch for the macOS phase editor")
    args = parser.parse_args()
    print(build(args.base, args.output, args.panels, editable=args.editable, phase_drag=args.phase_drag))


if __name__ == "__main__":
    main()
