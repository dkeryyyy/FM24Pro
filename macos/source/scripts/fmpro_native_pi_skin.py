"""Extend FM24's native Player Instructions dialog for the phase role editor."""

from copy import deepcopy
from xml.etree import ElementTree as ET

from fmpro.fm27_role_catalog import load_catalog


PLAYER_INSTRUCTIONS_PANEL = "panels/dialogs/tactics position instructions dialog.xml"
PITCH_AREA_APPEARANCE = "buttons/custom/tactics/pitch area/button"


def native_player_instructions_panel(stock):
    parser = ET.XMLParser(target=ET.TreeBuilder(insert_comments=True))
    panel = ET.fromstring(stock, parser=parser)
    role = panel.find(".//widget[@id='prol']")
    role_box = panel.find(".//widget[@id='prol']/..")
    header = panel.find(".//container[@id='menC']")
    fm_role_box = deepcopy(role_box)
    fm_role_box.attrib.update(id="fmMB", hidden="true")
    fm_role_box.remove(fm_role_box.find("widget[@id='prol']"))
    fm_role = ET.SubElement(fm_role_box, "widget", {
        "id": "fmMR", "class": "popup_button", "height": role.get("height"),
        "appearance": "buttons/standard/normal/button", "alignment": "left,centre_y",
        "fixed": "true", "select_event": "fmMS", "text": "角色",
    })
    # Use the standard inline menu structure until the dialog binds its draft.
    items = ET.SubElement(fm_role, "list", id="items")
    ET.SubElement(items, "record", id="fmM0", text="角色", event_id="fmMS")
    header.insert(list(header).index(role_box) + 1, fm_role_box)
    role_box.set("id", "fmML")
    panel.find(".//widget[@id='pdut']/..").set("id", "fmDu")
    panel.find(".//widget[@id='ment']/..").attrib.update(id="fmMe", hidden="true")

    panel.find(".//widget[@id='rolD']").attrib.update(alignment="left,top", multiline="true")

    for area, columns in (("outf", ("fmIO", "fmIT", "fmIB")), ("goal", ("fmGO", "fmGI"))):
        container = panel.find(f".//container[@id='{area}']")
        native_columns = container.findall("container")
        if len(native_columns) != len(columns):
            raise ValueError(f"Unexpected native Player Instructions columns in {area}")
        for column, key in zip(native_columns, columns):
            column.set("id", key)
        for option, group in (
            ("PI_DRIBBLE_MORE", "fmDR"), ("PI_TAKE_MORE_RISKS", "fmRR"),
            ("PI_SHOOT_MORE", "fmSH"), ("PI_HOLD_POSITION", "fmFR"),
            ("PI_GET_STUCK_IN", "fmTK"),
        ):
            item_group = container.find(f".//widget[@itID='{option}']/..")
            if item_group is not None:
                item_group.set("id", group)

    catalog = load_catalog()
    options = catalog["instruction_options"]
    positioning = panel.find(".//container[@id='fmIT']")
    _centre_positioning_pie(positioning)
    button_style = positioning.find(".//widget[@id='mvch']")
    freedom = positioning.find("./container[@id='fmFR']")
    forward_runs = ET.Element("container", {
        "class": "inner_box", "id": "fmFW", "title": "插上跑动", "hidden": "true",
    })
    forward_runs.append(deepcopy(freedom.find("attachment_group")))
    _instruction_button(forward_runs, 23, options, button_style)
    positioning.insert(list(positioning).index(freedom), forward_runs)

    opposition = panel.find(".//container[@id='fmIO']")
    opposition.find(".//widget[@id='cldn']/..").set("id", "fmPR")
    opposition.find(".//widget[@id='mkpp']/..").set("id", "fmMP")

    player_ball = panel.find(".//container[@id='fmIB']")
    player_ball.find(".//widget[@id='Osdr']/..").set("id", "fmDI")
    crossing = player_ball.find(".//container[@id='crai']")
    player_ball.find(".//container[@id='crai']/..").attrib.update(id="fmCR", height="141")
    player_ball.find(".//container[@id='crfo']/../..").set("id", "fmCF")
    keeper_ball = panel.find(".//container[@id='fmGI']")
    keeper_ball.find(".//widget[@id='Gsdr']/..").set("id", "fmDI")

    extra = ET.SubElement(positioning, "container", id="fmEX", hidden="true", height="25")
    _instruction_row(extra, (20, 21, 28), options, button_style)
    _align_crossing_targets(crossing)

    box = ET.SubElement(positioning, "container", id="fmBX", hidden="true")
    ET.SubElement(box, "attachment_group", {
        "class": "vertical_arrange_autosize", "vertical_gap": "6", "horizontal_inset": "0",
    })
    groups = catalog["instruction_groups"]
    for group_id, widget_id, zones in (
        ("15", "fmBL", (
            (40, 30, 3, 78, 37), (39, 110, 3, 78, 37),
            (37, 7, 42, 67, 51), (36, 76, 42, 67, 51), (38, 145, 42, 67, 51),
        )),
        ("16", "fmBD", (
            (41, 7, 3, 205, 44), (42, 7, 49, 205, 44),
        )),
    ):
        group = groups[group_id]
        if {zone[0] for zone in zones} != set(group["option_ids"]):
            raise ValueError(f"Unexpected FM27 box attack options in group {group_id}")
        section = ET.SubElement(box, "container", {
            "class": "inner_box", "id": widget_id, "title": group["name"]["chinese"], "hidden": "true",
            "height": "141",
        })
        pitch = ET.Element("widget", crossing.find(".//widget[@class='picture']").attrib)
        chart = _pitch_area(section, pitch)
        for number, x, y, width, height in zones:
            button = _instruction_button(chart, number, options, button_style)
            button.attrib.update(appearance=PITCH_AREA_APPEARANCE, alignment="centre,can_scale")
            _place_zone(button, x, y, width, height)

    outfield = panel.find(".//container[@id='outf']")
    divider, ip_divider = outfield.findall("./widget[@class='vertical_divider']")
    divider.set("id", "fmOD")
    outfield.find("layout[@class='arrange_horizontal_attachment']").set("layout", "-1,1,-3")
    in_possession = ET.SubElement(outfield, "container", id="fmIP")
    ET.SubElement(in_possession, "layout", {
        "class": "arrange_horizontal_attachment", "layout": "294,1,-1", "offset": "0", "gap": "10",
    })
    ET.SubElement(in_possession, "layout", {
        "class": "stick_to_sides_attachment", "alignment": "vertical",
        "apply_to_children": "true", "inset": "0",
    })
    for child in (positioning, ip_divider, player_ball):
        outfield.remove(child)
        in_possession.append(child)
    for column in (positioning, player_ball):
        _scroll_column(column)
    panel.find(".//container[@id='goal']/layout[@class='arrange_horizontal_attachment']").attrib.update(
        layout="-1,-1", offset="2", gap="10",
    )
    # The stock distribution map is commented out. Its spacer still reserved
    # two thirds of the in-possession goalkeeper column.
    keeper_ball.remove(keeper_ball.find("./widget[@class='spacer']"))
    for layout in keeper_ball.findall("./layout"):
        keeper_ball.remove(layout)
    ET.SubElement(keeper_ball, "layout", {
        "class": "stick_to_sides_attachment", "alignment": "all", "apply_to_children": "true", "inset": "0",
    })
    _instruction_footer(panel)

    return panel


def _centre_positioning_pie(column):
    pie = column.find(".//container[@id='pspi']/..")
    positioning = column.find(".//container[@id='pspi']/../..")
    # The native wheel is sized by its height. Keep its edge-anchored labels
    # in that same fixed frame while the button below fills the column.
    # Both autosize levels can omit the wheel row when FM27 defines no wedges.
    positioning.set("id", "fmPG")
    frame = ET.Element("container", id="fmPW", height=pie.get("height"))
    positioning.insert(list(positioning).index(pie), frame)
    positioning.remove(pie)
    pie.set("width", "222")
    ET.SubElement(pie, "layout", {"class": "centre_in_parent_attachment", "alignment": "horizontal"})
    ET.SubElement(pie, "layout", {
        "class": "stick_to_sides_attachment", "alignment": "vertical", "inset": "0",
    })
    frame.append(pie)


def _instruction_footer(panel):
    footer = panel.find("./container/widget[@id='porl']/..")
    actions = footer.find("./container")
    for layout in footer.findall("./layout"):
        footer.remove(layout)
    footer.set("height", "48")
    ET.SubElement(footer, "layout", {
        "class": "arrange_horizontal_attachment", "layout": "-1,340", "offset": "0", "gap": "8",
    })
    ET.SubElement(actions, "layout", {
        "class": "stick_to_sides_attachment", "alignment": "bottom", "inset": "0",
    })
    # The standard frame's visible content margins are 12 px right and
    # 18 px bottom. The Confirm artwork adds 2 px of shadow below its face.
    ET.SubElement(actions, "layout", {
        "class": "stick_to_sides_attachment", "alignment": "right", "inset": "8",
    })

    # Wrap pairs so the stock labels and colour bindings are shared by both
    # widths, with two rows at 520 px and one at 840 px.
    legend = ET.Element("container")
    ET.SubElement(legend, "attachment_group", {
        "class": "horizontal_arrange_wrapped", "horizontal_alignment": "left",
        "horizontal_offset": "0", "horizontal_gap": "4",
    })
    ET.SubElement(legend, "layout", {
        "class": "stick_to_sides_attachment", "alignment": "bottom", "inset": "0",
    })
    for keys in (("sele", "porl"), ("conf", "unav")):
        pair = ET.SubElement(legend, "container", width="136", height="22")
        ET.SubElement(pair, "layout", {
            "class": "arrange_horizontal_attachment", "alignment": "left", "offset": "0", "gap": "4",
        })
        ET.SubElement(pair, "layout", {
            "class": "centre_in_parent_attachment", "alignment": "vertical", "apply_to_children": "true",
        })
        for key in keys:
            widget = footer.find(f"./widget[@id='{key}']")
            footer.remove(widget)
            pair.append(widget)
    footer.insert(list(footer).index(actions), legend)


def _scroll_column(column):
    heading = column.find("./widget[@class='text']")
    column.find("layout[@class='arrange_vertical_attachment']").attrib.update(
        layout="20,-1", alignment="top",
    )
    heading.set("height", "20")
    heading.attrib.pop("auto_size", None)
    viewport = ET.Element("container", {"class": "scrolling_box"})
    contents = ET.SubElement(viewport, "container")
    ET.SubElement(contents, "attachment_group", {
        "class": "vertical_arrange_autosize", "vertical_gap": "4",
        "horizontal_alignment": "horizontal", "horizontal_inset": "0",
    })
    for child in list(column):
        if child.tag == "container" or (child.tag == "widget" and child is not heading):
            column.remove(child)
            contents.append(child)
    column.append(viewport)


def _place_zone(button, x, y, width, height):
    button.attrib.update(width=str(width), height=str(height))
    for side, inset in (("left", x), ("top", y)):
        ET.SubElement(button, "layout", {
            "class": "stick_to_sides_attachment", "alignment": side, "inset": str(inset),
        })


def _pitch_area(section, pitch):
    # The stock picture is 225 × 155. The centred 219px viewport crops three
    # pixels of margin per side, leaving its penalty area at x=7..212.
    chart = ET.SubElement(section, "container", width="219", height="118")
    ET.SubElement(chart, "layout", {"class": "centre_in_parent_attachment", "alignment": "horizontal"})
    ET.SubElement(chart, "layout", {
        "class": "stick_to_sides_attachment", "alignment": "top", "inset": "0",
    })
    pitch.attrib.update(id="fmPX", image_alignment="centre_x,top", wants_mouse_events="false")
    ET.SubElement(pitch, "layout", {
        "class": "stick_to_sides_attachment", "alignment": "all", "inset": "0",
    })
    chart.append(pitch)
    return chart


def _align_crossing_targets(section):
    picture = section.find("./widget[@class='picture']")
    buttons = section.find("./container")
    for child in [*section.findall("layout"), picture, buttons]:
        section.remove(child)
    chart = _pitch_area(section, picture)
    for widget_id, x, y, width, height in (
        ("left", 7, 3, 67, 44), ("crce", 76, 3, 67, 44), ("righ", 145, 3, 67, 44),
        ("crtm", 7, 49, 205, 44),
    ):
        button = buttons.find(f".//widget[@id='{widget_id}']")
        _place_zone(button, x, y, width, height)
        chart.append(button)


def _instruction_row(row, numbers, options, button_style):
    ET.SubElement(row, "layout", {
        "class": "arrange_horizontal_attachment", "alignment": "fill", "offset": "0", "gap": "2",
    })
    ET.SubElement(row, "layout", {
        "class": "stick_to_sides_attachment", "alignment": "vertical", "apply_to_children": "true", "inset": "0",
    })
    for number in numbers:
        _instruction_button(row, number, options, button_style)


def _instruction_button(parent, number, options, button_style):
    item = options[str(number)]
    label = item.get("full_context_chinese", item["chinese"])
    key = f"i{number:03d}"
    button = deepcopy(button_style)
    button.remove(button.find("record[@id='click_event']"))
    button.attrib.pop("itID")
    button.attrib.update(id=key, click_event=key, text=item["chinese"], hint=label, height="25", size="small")
    parent.append(button)
    return button
