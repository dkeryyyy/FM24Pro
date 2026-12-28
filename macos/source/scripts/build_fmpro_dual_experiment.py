#!/usr/bin/env python3
"""Build the FMPro skin with FM27 roles and individual training controls."""

import argparse
import sys
from copy import deepcopy
from pathlib import Path
from tempfile import TemporaryDirectory
from xml.etree import ElementTree as ET

if not __package__:
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from scripts import build_fmpro_dual_static as dual
from scripts.fmpro_native_pi_skin import (
    PLAYER_INSTRUCTIONS_PANEL,
    native_player_instructions_panel,
)


POSITIONS_PANEL = "panels/player/player positions indicator small horizontal.xml"
ROLES_PANEL = "panels/tactics/role duty selector panel.xml"
ROLE_ROW_PANEL = "panels/tactics/fmpro role row.xml"
GRAPHICS_CONFIG = "graphics/config.xml"
TRAINING_INFO_PANEL = "panels/player/player training information.xml"
TRAINING_INBOX_PANEL = "panels/news_item_panels/inbox mini profile training and tactics options.xml"
TRAINING_PANEL = "panels/player/player training.xml"
TRAINING_CALENDAR_MATCH_WIDGET = "panels/widgets/training schedule session calendar match widget.xml"


def overview_roles_panel(stock):
    parser = ET.XMLParser(target=ET.TreeBuilder(insert_comments=True))
    panel = ET.fromstring(stock, parser=parser)
    title = panel.find(".//widget[@id='r+dl']")
    column = panel.find(".//widget[@id='r+dl']/..")
    column.set("id", "fmOv")
    column.find("./widget[@id='ppip']").set("height", "110")

    heading = ET.Element("container", height="28")
    column.insert(list(column).index(title), heading)
    column.remove(title)
    tab_width = 64
    ET.SubElement(heading, "attachment_group", {
        "class": "horizontal_arrange_vertical_centre", "horizontal_alignment": "fill",
        "horizontal_layout": f"-1,{2 * tab_width}", "horizontal_gap": "0",
    })
    # Keep the flexible layout slot present even when the stock panel hides its title.
    title_box = ET.SubElement(heading, "container", height="26")
    title.set("alignment", "left,centre_y")
    ET.SubElement(title, "layout", {
        "class": "stick_to_sides_attachment", "alignment": "horizontal", "inset": "0",
    })
    ET.SubElement(title, "layout", {"class": "centre_in_parent_attachment", "alignment": "vertical"})
    title_box.append(title)
    tabs = ET.SubElement(heading, "container", width=str(2 * tab_width), height="26")
    ET.SubElement(tabs, "attachment_group", {
        "class": "horizontal_arrange_vertical_centre", "horizontal_alignment": "fill",
        "horizontal_layout": f"{tab_width},{tab_width}", "horizontal_gap": "0",
    })
    dual.profile_skin.phase_buttons(tabs)

    table = column.find("./container/widget[@id='Rcon']")
    # ppi1 resolves the stock table and each cell independently when writing PPPC.
    table.set("id", "fmRc")
    # The native scrollbar counts spacing even for hidden rows. Keep the
    # visible row pitch while making hidden slots take up no scroll space.
    table.set("row_height", str(int(table.get("row_height")) + int(table.get("row_spacing"))))
    table.set("row_spacing", "0")
    dual.profile_skin.role_cells(table, "dut")
    return panel


def tactics_roles_panel(stock):
    parser = ET.XMLParser(target=ET.TreeBuilder(insert_comments=True))
    panel = ET.fromstring(stock, parser=parser)
    popup = panel.find("./container[@class='standard_popup_box']")
    left_width, right_width, column_gap = 704, 268, 16
    inset = int(popup.find("./layout[@class='stick_to_sides_attachment']").get("inset"))
    panel.set("width", str(left_width + column_gap + right_width + 2 * inset))
    roles = panel.find(".//container[@id='RlCn']")
    roles.find("./container[@id='dutC']").set("hidden", "true")
    roles.remove(roles.find("./layout[@class='arrange_horizontal_attachment']"))
    table = roles.find("./widget[@id='rltb']")
    table.attrib.pop("width")
    ET.SubElement(table, "layout", {
        "class": "stick_to_sides_attachment", "alignment": "horizontal", "inset": "0",
    })

    # The stock art insets the left caption by 26+8 px and the right by 8+24 px.
    tabs = (("deWI", "位置", 66), ("peWI", "个人", 64))
    width = str(sum(tab[2] for tab in tabs))
    mode = panel.find(".//widget[@id='pITG']")
    mode.set("width", width)
    mode.remove(mode.find("layout[@class='fit_children_attachment']"))
    segments = mode.find("container[@id='pita']")
    segments.set("width", width)
    segments.remove(segments.find("layout[@class='fit_children_attachment']"))
    for tab_id, label, tab_width in tabs:
        tab = segments.find(f"widget[@id='{tab_id}']")
        tab.attrib.pop("auto_size")
        tab.attrib.update(width=str(tab_width), text=label)

    # Stock refresh replaces every child of PIco. Keep the FM27 summary in a
    # sibling viewport so FM24 can still build its summary for stock callers.
    stock_summary = panel.find(".//container[@id='PIco']/..")
    instruction_box = panel.find(".//container[@id='PIco']/../..")
    summary_viewport = deepcopy(stock_summary)
    summary_viewport.attrib.update(id="fmPB", hidden="true")
    summary = summary_viewport.find("container[@id='PIco']")
    summary.attrib.pop("id")
    ET.SubElement(summary, "widget", {
        "class": "text", "id": "fmPS", "multiline": "true",
        "auto_size": "vertical", "width": str(left_width - 24), "size": "small", "colour": "text",
    })
    instruction_box.set("height", "62")
    instruction_box.insert(list(instruction_box).index(stock_summary) + 1, summary_viewport)
    instruction_heading = panel.find(".//widget[@id='shPI']/..")
    ET.SubElement(instruction_heading, "widget", {
        "class": "button", "id": "fmPD", "click_event": "fmPD", "text": "恢复位置默认",
        "appearance": "buttons/subtle/normal/button", "auto_size": "horizontal",
        "height": "22", "hidden": "true",
    })
    description = panel.find(".//widget[@id='dude']")
    description.set("multiline", "true")
    description.set("alignment", "left,top")
    description_box = panel.find(".//container[@id='clBX']")
    description_box.attrib.update(collapsed="false", height="104")
    description_box.remove(description_box.find("attachment_group"))
    description_box.insert(1, ET.Element("attachment_group", {
        "class": "vertical_arrange_autosize", "horizontal_inset": "4",
    }))
    animation = description_box.find("./container[@id='rPAN']")
    description_viewport = description_box.find("./container[@class='scrolling_box']")
    description_box.remove(animation)
    description_viewport.remove(description_viewport.find("attachment"))
    description_viewport.set("height", "84")

    # Keep the pitch aligned with the top of even the shortest role lists.
    # 420 px also leaves room for eight 30 px rows and both text sections.
    body_height = "420"
    body = ET.Element("container", id="fmRA", height=body_height)
    ET.SubElement(body, "attachment_group", {
        "class": "horizontal_arrange_vertical_centre", "horizontal_alignment": "fill",
        "horizontal_layout": f"-1,{right_width}", "horizontal_gap": str(column_gap),
    })
    details = ET.SubElement(body, "container", id="fmRL", height=body_height)
    ET.SubElement(details, "layout", {
        "class": "arrange_vertical_attachment", "alignment": "top", "offset": "0", "gap": "2",
    })
    ET.SubElement(details, "layout", {
        "class": "stick_to_sides_attachment", "alignment": "horizontal", "inset": "0",
        "apply_to_children": "true",
    })
    popup.insert(list(popup).index(roles), body)
    for child in list(popup)[list(popup).index(body) + 1:]:
        popup.remove(child)
        if child.get("class") == "horizontal_divider":
            child.set("height", "1")
        details.append(child)

    pitch = ET.SubElement(body, "container", id="fmRP", height=body_height, wants_mouse_events="false")
    ET.SubElement(pitch, "layout", {
        "class": "arrange_vertical_attachment", "alignment": "top", "offset": "0", "gap": "4",
    })
    ET.SubElement(pitch, "layout", {
        "class": "centre_in_parent_attachment", "alignment": "horizontal", "apply_to_children": "true",
    })
    ET.SubElement(pitch, "widget", {
        "class": "text", "id": "fmRN", "height": "24", "width": str(right_width),
        "style": "semi_bold", "colour": "text", "alignment": "centre",
        "wants_mouse_events": "false",
    })
    animation[:] = []
    # All current FM27 role animations use a 37:57 canvas.
    animation.attrib.update(width="252", height="388", wants_mouse_events="false")
    pitch.append(animation)
    return panel


def tactics_role_row():
    panel = ET.Element("panel", height="30")
    highlight = ET.SubElement(panel, "container", {
        "class": "main_box", "id": "fmRH", "hidden": "true", "wants_mouse_events": "false",
        "appearance": "switches/role toggle/no normal state/button_selected",
    })
    ET.SubElement(highlight, "layout", {
        "class": "stick_to_sides_attachment", "alignment": "all", "inset": "0",
    })
    button = ET.SubElement(panel, "widget", {
        "class": "button", "id": "fmRB", "text": "", "show_button_appearance": "false",
    })
    click = ET.SubElement(button, "event", id="click_event")
    ET.SubElement(click, "flags", id="event_id", value="fmRS")
    ET.SubElement(button, "layout", {
        "class": "stick_to_sides_attachment", "alignment": "all", "inset": "0",
    })
    contents = ET.SubElement(panel, "container", wants_mouse_events="false")
    ET.SubElement(contents, "layout", {
        "class": "stick_to_sides_attachment", "alignment": "horizontal", "inset": "10",
    })
    ET.SubElement(contents, "layout", {
        "class": "stick_to_sides_attachment", "alignment": "vertical", "inset": "0",
    })
    ET.SubElement(contents, "attachment_group", {
        "class": "horizontal_arrange_vertical_centre", "horizontal_alignment": "fill",
        # The longest OOP trait is in the first trait column. Give it more of the
        # remaining width after the stars and the eight-character role name.
        "horizontal_layout": "72,136,-5,-3",
        "horizontal_gap": "8",
    })
    ET.SubElement(contents, "widget", {
        "class": "stars_range_strip", "id": "fmSR", "width": "70", "height": "26",
        "image_alignment": "centre", "wants_mouse_events": "false",
    })
    ET.SubElement(contents, "widget", {
        "class": "text", "id": "fmRT", "height": "26", "colour": "white",
        "alignment": "left,centre_y", "wants_mouse_events": "false",
    })
    for index in range(2):
        trait = ET.SubElement(contents, "container", id=f"fRB{index}", height="26",
                              hidden="true", wants_mouse_events="false")
        ET.SubElement(trait, "attachment_group", {
            "class": "horizontal_arrange_vertical_centre", "horizontal_alignment": "fill",
            "horizontal_layout": "16,-1", "horizontal_gap": "6",
        })
        ET.SubElement(trait, "widget", {
            "class": "picture", "id": f"fRI{index}", "height": "16",
            "image_alignment": "centre", "scale_picture": "true", "keep_aspect_ratio": "true",
            "wants_mouse_events": "false",
        })
        ET.SubElement(trait, "widget", {
            "class": "text", "id": f"fRT{index}", "height": "24", "size": "small",
            "colour": "text", "alignment": "left,centre_y", "wants_mouse_events": "false",
        })
    return panel


def training_role_controls(position_row):
    position = position_row.find("widget[@id='itpu']")
    heading = position_row.find("widget[@class='label']")
    heading.remove(heading.find("translation"))
    heading.attrib.update(id="fmTR", text="有球位置／角色")

    oop_heading = deepcopy(heading)
    oop_heading.attrib.pop("id")
    oop_heading.set("text", "无球角色")
    oop = ET.Element("widget", {
        "id": "fmOT", "class": "popup_button", "select_event": "fmOc",
        "text": "无", "disabled": "true", "fixed": position.get("fixed"),
        "appearance": position.get("appearance"),
        "alignment": position.get("alignment"), "auto_size": position.get("auto_size"),
    })
    # This is the same native inline item list as the stock analysis panel's popup.
    items = ET.SubElement(oop, "list", id="items")
    ET.SubElement(items, "record", id="fmOn", text="无（不安排无球角色）", event_id="fmOc")
    return oop_heading, oop


def training_inbox_panel(stock):
    panel = ET.fromstring(stock, parser=ET.XMLParser(target=ET.TreeBuilder(insert_comments=True)))
    columns = panel.find(".//widget[@id='itpu']/../..")
    columns.set("id", "fmTJ")
    left, right = columns.findall("container")
    # Keep the native player bindings. Put both phases on the first line,
    # intensity and focus below them, and the traits action on its own line.
    traits = right.find("widget[@id='nPPM']")
    for item in (right[list(right).index(traits) - 1], traits):
        right.remove(item)
        panel.append(item)
    index = list(right).index(right.find("widget[@class='label']"))
    for offset, item in enumerate(training_role_controls(left)):
        right.insert(index + offset, item)
    return panel


def training_information_panel(stock):
    parser = ET.XMLParser(target=ET.TreeBuilder(insert_comments=True))
    panel = ET.fromstring(stock, parser=parser)
    position_row = panel.find(".//widget[@id='itpu']/..")
    column = panel.find(".//widget[@id='itpu']/../..")
    oop_row = ET.Element("container")
    oop_row.append(deepcopy(position_row.find("attachment_group")))
    oop_row.extend(training_role_controls(position_row))
    column.insert(list(column).index(position_row) + 1, oop_row)

    # Reserve room for labels, controls and intensity guidance in both hosts.
    # The pitch takes the height left over after the other rows are arranged.
    column.find("attachment_group").set("vertical_layout", "35,-1,35,44,44,44,72,44,45")
    return panel


def training_panel(source):
    parser = ET.XMLParser(target=ET.TreeBuilder(insert_comments=True))
    panel = ET.fromstring(source, parser=parser)
    # PLAYER_TRAINING_PANEL resolves aptt before applying role and focus attributes.
    if panel.find(".//*[@id='aptt']") is None:
        attributes = panel.find(".//*[@class='player_attributes_panel'][@id='patt']")
        if attributes is not None:
            attributes.set("id", "aptt")
    return panel


def repair_training_calendar_appearance(path):
    if not path.is_file():
        return
    parser = ET.XMLParser(target=ET.TreeBuilder(insert_comments=True))
    panel = ET.parse(path, parser=parser).getroot()
    # Use the shipped bordered-box appearance for the inherited calendar overlay.
    overlay = panel.find(".//container[@appearance='boxes/bordered/standard/paper201']")
    if overlay is not None:
        overlay.set("appearance", "boxes/bordered/standard/paper")
        dual._write(path, panel)


def repair_inherited_match_rows(output):
    # Some transparent skins inherit these old aliases from the match XML.
    # Use the same row assets as the native squad panel.
    for name, keys, old, new in (
        ("match team squad quick sub", ("nisq",), "tables/custom/squad/row/outside squad/row",
         "tables/custom/squad/outside squad/row"),
        ("match team squad quick sub subs", ("nisq",), "tables/custom/squad/row/outside squad/row",
         "tables/custom/squad/outside squad/row"),
        ("match league stage cutscene", ("splt", "nrml"), "tables/standard/normal",
         "tables/standard/row/normal/row"),
    ):
        path = output / "panels/match" / f"{name}.xml"
        if not path.is_file() or any((output / "graphics").glob(f"{old}.*")):
            continue
        parser = ET.XMLParser(target=ET.TreeBuilder(insert_comments=True))
        panel = ET.parse(path, parser=parser).getroot()
        rows = [row for row in panel.findall("flags") if row.get("id") in keys and row.get("value") == old]
        for row in rows:
            row.set("value", new)
        if rows:
            dual._write(path, panel)


def repair_missing_match_logo(output):
    # The transparent base reserves a 26px slot even when it omits the logo.
    # Leave the adjacent warning and its layout untouched.
    path = output / "panels/match/match confirmation panel.xml"
    if not path.is_file() or any((output / "graphics").glob("Wannachup-Logo*")):
        return
    parser = ET.XMLParser(target=ET.TreeBuilder(insert_comments=True))
    panel = ET.parse(path, parser=parser).getroot()
    logo = panel.find(".//widget[@class='picture'][@file='Wannachup-Logo']")
    if logo is not None:
        logo.attrib = {"class": "spacer"}
        dual._write(path, panel)


def repair_inherited_fonts(output):
    fonts = output / "fonts"
    pitch_card = output / "panels/tactics/tactics icon info panel overview.xml"
    if pitch_card.is_file() and not any(fonts.glob("tadu.*")):
        parser = ET.XMLParser(target=ET.TreeBuilder(insert_comments=True))
        card = ET.parse(pitch_card, parser=parser).getroot()
        missing_font = card.findall(".//widget[@font='tadu']")
        for widget in missing_font:
            # The stock pitch card uses each widget's default font.
            widget.attrib.pop("font")
        if missing_font:
            dual._write(pitch_card, card)

    match_font = fonts / "matchr.fontxml"
    if match_font.is_file() and not (fonts / "matchr.ttf").is_file() and (fonts / "tcsr.ttf").is_file():
        font = ET.parse(match_font).getroot()
        file_name = font.find("./string[@id='file_name'][@value='matchr.ttf']")
        if file_name is not None:
            file_name.set("value", "tcsr.ttf")
            dual._write(match_font, font)


def enable_role_animation_resources(path):
    if path.is_file():
        parser = ET.XMLParser(target=ET.TreeBuilder(insert_comments=True))
        config = ET.parse(path, parser=parser).getroot()
        supported = config.find("./list[@id='supported_types']")
        if supported is None:
            return
    else:
        config = ET.Element("record")
        ET.SubElement(config, "boolean", id="cache", value="true")
        ET.SubElement(config, "boolean", id="preload", value="false")
        preload = ET.SubElement(config, "list", id="preload_types")
        ET.SubElement(preload, "record", type="XML", value="true")
        supported = ET.SubElement(config, "list", id="supported_types")
        for resource_type in ("Image", "XML"):
            ET.SubElement(supported, "record", type=resource_type, value="true")
    # rPAN requests FM24's `json` resource type for both .json and .jsb.
    # The stock FM skin and skins based on it whitelist only Image and XML.
    resource = supported.find("./record[@type='json']")
    if resource is None:
        resource = ET.SubElement(supported, "record", type="json")
    resource.set("value", "true")
    dual._write(path, config)


def build_native_panels(base, output, panels):
    dual.build(base, output, panels, editable=True, team_instructions=True, single_tactic=True, profiles=True)
    members = dual.read_members(panels, (
        POSITIONS_PANEL, ROLES_PANEL, PLAYER_INSTRUCTIONS_PANEL, TRAINING_INFO_PANEL, TRAINING_PANEL,
        TRAINING_INBOX_PANEL,
    ))
    _, right_file, _ = dual.PHASES[1]
    # A minimised page opened directly has no prior right-pitch binding. Use
    # the same owner/slot lifecycle without drawing another pitch in 220 units.
    mini = ET.parse(output / dual.MINI, parser=ET.XMLParser(target=ET.TreeBuilder(insert_comments=True))).getroot()
    ET.SubElement(mini, "container", id="fmpO", file=right_file, hidden="true",
                  wants_mouse_events="false", width=str(dual.PITCH_WIDTH), height=str(dual.PITCH_HEIGHT))
    dual._write(output / dual.MINI, mini)
    dual._write(output / POSITIONS_PANEL, overview_roles_panel(members[POSITIONS_PANEL]))

    dual._write(output / ROLES_PANEL, tactics_roles_panel(members[ROLES_PANEL]))
    dual._write(output / ROLE_ROW_PANEL, tactics_role_row())
    dual._write(output / PLAYER_INSTRUCTIONS_PANEL,
                native_player_instructions_panel(members[PLAYER_INSTRUCTIONS_PANEL]))
    dual._write(output / TRAINING_INFO_PANEL, training_information_panel(members[TRAINING_INFO_PANEL]))
    dual._write(output / TRAINING_INBOX_PANEL, training_inbox_panel(members[TRAINING_INBOX_PANEL]))
    training = output / TRAINING_PANEL
    training_source = training.read_bytes() if training.is_file() else members[TRAINING_PANEL]
    dual._write(training, training_panel(training_source))
    repair_training_calendar_appearance(output / TRAINING_CALENDAR_MATCH_WIDGET)
    repair_inherited_match_rows(output)
    repair_missing_match_logo(output)
    repair_inherited_fonts(output)
    enable_role_animation_resources(output / GRAPHICS_CONFIG)

    config_path = output / "skin_config.xml"
    config = ET.parse(config_path).getroot()
    config.find("./string[@id='name']").set("value", "FMPro 原生无球球场")
    config.find("./string[@id='skin_name']").set("value", "fmpro_native_second_pitch")
    dual._write(config_path, config)
