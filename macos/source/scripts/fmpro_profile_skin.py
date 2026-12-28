"""View-local overlays for Ptac, player comparison and the staff profile."""
from copy import deepcopy
from xml.etree import ElementTree as ET

TACTICS = "panels/person/person information panel tactics.xml"
INDICATOR = "panels/player/player positions indicator.xml"
PROFILE = "panels/non_player/non player profile.xml"
ROLES = "player/fmpro tactics positions"
COMPARISON = "panels/player/player attributes comparison panel.xml"
COMPARISON_OVERVIEW = "panels/player/player comparison overview.xml"
COMPARISON_POSITIONS = "panels/player/player positions comparison indicator.xml"
COMPARISON_PAGE = "panels/player/player comparison.xml"
PITCH_SOURCE = "panels/widgets/pitch with position and role indicator.xml"
COMPARISON_PITCH = "player/fmpro comparison pitch"
PLANNER = "panels/team/team squad planner panel.xml"
PLANNER_SOURCE = "widgets/squad planner position pitch container"
PLANNER_SIDEBAR = "widgets/fmpro squad planner sidebar"
SOURCES = (TACTICS, INDICATOR, PROFILE, COMPARISON, COMPARISON_OVERVIEW,
           COMPARISON_POSITIONS, COMPARISON_PAGE, PITCH_SOURCE, PLANNER, f"panels/{PLANNER_SOURCE}.xml")

# Only the report parents below opt in to these private position templates.
REPORT = "player/fmpro report positions"
SCOUT = "player/fmpro scout positions"
BEST = "player/fmpro report best role"
REPORT_TEMPLATES = {
    REPORT: "player/player positions indicator report overview",
    SCOUT: "player/player positions indicator scout card",
    BEST: "player/player positions indicator panel selector",
}
REPORT_VIEWS = {
    "panels/player/player coach reports.xml": (("ppos", BEST, "righ"), ("pPOS", REPORT, "rpCo")),
    "panels/player/player reports overview.xml": (("ppos", REPORT, "rpOv"),),
    "panels/player/player scout reports popup.xml": (("ppoS", REPORT, "rpPo"),),
    "panels/player/player scout reports analysis subpanel.xml": (("ppos", BEST, "riAP"),),
    "panels/widgets/scouting centre recommendation card.xml": (("Ppos", SCOUT, "psrl"),),
}
SCOUT_REPORTS = "panels/player/player scout reports.xml"
SOURCES += (*REPORT_VIEWS, SCOUT_REPORTS, *(f"panels/{name}.xml" for name in REPORT_TEMPLATES.values()))


def phase_buttons(tabs, scope=None):
    for widget_id, event, label, side in (
        ("fmiP", "fmIP", "有球", "left"),
        ("fmoP", "fmOP", "无球", "right"),
    ):
        ET.SubElement(tabs, "widget", {
            "id": widget_id, "class": "radio_button", "text": label, "icon": "",
            "appearance": f"switches/instruction toggle/large/{side}/button",
            "show_button_appearance": "true", "height": "26", "alignment": "centre",
            "click_event": f"fm{scope}{event[2]}" if scope else event,
            "group": tabs.get("id") if scope else "fmPh", "selected": "true" if side == "left" else "false",
        })


def role_cells(table, prefix):
    for number in range(1, 9):
        duty = table.find(f"widget[@id='{prefix}{number}']")
        duty.attrib.update({
            "id": f"fmD{number}", "class": "button", "colour": "text", "alignment": "left,centre_y",
            "show_button_appearance": "false", "click_event": f"fmr{number}",
        })
        table.find(f"widget[@id='hnt{number}']").set("id", f"fmH{number}")
        table.find(f"widget[@id='roS{number}']").set("id", f"fmS{number}")


def _vertical(parent, gap="4"):
    ET.SubElement(parent, "layout", {"class": "arrange_vertical_attachment", "alignment": "top",
                                    "offset": "0", "gap": gap})
    ET.SubElement(parent, "layout", {"class": "stick_to_sides_attachment", "alignment": "horizontal",
                                    "inset": "0", "apply_to_children": "true"})


def _positions(stock):
    panel = ET.fromstring(stock)
    body = panel.find(".//container[@id='posB']")
    table = body.find("./container/widget[@id='Rcon']")
    heading = ET.Element("container", height="32", id="ptRo")
    ET.SubElement(heading, "attachment_group", {
        "class": "horizontal_arrange_vertical_centre", "horizontal_alignment": "fill",
        "horizontal_layout": "-1,-1", "horizontal_gap": "0",
    })
    phase_buttons(heading)
    # The bottom,extend layout stretches the first child. Keep the pitch and
    # foot panels untouched and put the switch above the flexible role list.
    area = body.find("container")
    body.remove(area)
    stack = ET.Element("container")
    body.insert(list(body).index(body.find("widget")), stack)
    _vertical(stack, "0")
    stack.find("layout").set("alignment", "top,extend")
    stack.extend([heading, area])
    table.attrib.pop("auto_size_rows")
    table.attrib.update(id="fmRc", row_height="23", row_spacing="0")
    role_cells(table, "roL")
    return panel


def _tactics(stock):
    root = ET.fromstring(stock)
    root.find(".//widget[@id='ppov']").set("file", ROLES)
    return root


def _report_template(stock, resource):
    root = ET.fromstring(stock)
    if resource == BEST:
        # Share the first line (sltP) and the position picker. Only the second
        # line changes, so both variants fit the stock 70px panel.
        native = root.find(".//widget[@id='roL1']/..")
        native.set("id", "fmSt")
        row = ET.SubElement(root.find(".//widget[@id='sltP']/.."), "container",
                            id="fmBs", hidden="true", height="26")
        ET.SubElement(row, "attachment_group", {
            "class": "horizontal_arrange_vertical_centre", "horizontal_layout": "84,84,18,-1",
            "horizontal_alignment": "fill", "horizontal_gap": "0",
        })
        phase_buttons(row)
        for original, target in (("hnt1", "fmH1"), ("roL1", "fmD1")):
            widget = deepcopy(native.find(f"widget[@id='{original}']"))
            widget.set("id", target)
            row.append(widget)
        return root

    # Keep Rcon and all stock links alive. Native refresh owns the status
    # labels and fallback table even while our separate layer is displayed.
    area = root.find(".//widget[@id='Rcon']/..")
    original = area.find("widget[@id='Rcon']")
    area.remove(original)
    native = ET.SubElement(area, "container", id="fmSt")
    ET.SubElement(native, "layout", {"class": "stick_to_sides_attachment", "alignment": "all",
                                     "apply_to_children": "true", "inset": "0"})
    native.append(original)
    layer = ET.SubElement(area, "container", id="fmSc" if resource == SCOUT else "fmRp", hidden="true")
    _vertical(layer, "0")
    layer.find("layout").set("alignment", "top,extend")
    tabs = ET.SubElement(layer, "container", height="26")
    ET.SubElement(tabs, "attachment_group", {
        "class": "horizontal_arrange_vertical_centre", "horizontal_layout": "-1,-1",
        "horizontal_alignment": "fill", "horizontal_gap": "0",
    })
    phase_buttons(tabs)
    table = deepcopy(original)
    table.attrib.update(id="fmRc", layout="75,18,-1", auto_size_rows="false", row_height="21", row_spacing="0")
    if resource == REPORT:
        for i in range(1, 9):
            label = table.find(f"widget[@id='roL{i}']")
            label.set("col", "2")
            table.insert(list(table).index(label), ET.Element("widget", {
                "class": "info_icon_hint_text", "id": f"hnt{i}", "row": str(i - 1), "col": "1",
            }))
    role_cells(table, "roL")
    layer.append(table)
    return root


def _reports(members):
    result = {f"panels/{name}.xml": _report_template(members[f"panels/{source}.xml"], name)
              for name, source in REPORT_TEMPLATES.items()}
    for path, routes in REPORT_VIEWS.items():
        root = result[path] = ET.fromstring(members[path])
        for key, resource, owner in routes:
            query = f".//widget[@class='player_positions_indicator_panel'][@id='{key}']"
            panel = root.find(query)
            parent = root.find(query + "/..")
            if (panel is None or panel.get("file") != REPORT_TEMPLATES[resource]
                    or parent.get("id", owner) != owner):
                raise ValueError(f"Unexpected position panel in {path} ({key})")
            parent.set("id", owner)
            panel.set("file", resource)

    # Pssr has a summary but no position selector. Keep the new card inside
    # the report body, outside the native nsrc / Arbs / Pool alternatives.
    root = result[SCOUT_REPORTS] = ET.fromstring(members[SCOUT_REPORTS])
    body = root.find(".//container[@id='sTRS']")
    card = deepcopy(result["panels/player/player coach reports.xml"].find(".//widget[@id='ppos']"))
    body.insert(list(body).index(body.find("widget[@class='horizontal_subtle_divider']")), card)
    return result


def _switch(scope):
    tabs = ET.Element("container", id=f"fm{scope}T", width="168", height="26", hidden="true")
    ET.SubElement(tabs, "attachment_group", {
        "class": "horizontal_arrange_vertical_centre", "horizontal_layout": "-1,-1",
        "horizontal_alignment": "fill", "horizontal_gap": "0",
    })
    phase_buttons(tabs, scope)
    return tabs


def _native_layer(parent, widget, key, **geometry):
    # Keep native links alive and preserve child visibility on fallback.
    wrapper = ET.Element("container", id=key, **geometry)
    parent.insert(list(parent).index(widget), wrapper)
    parent.remove(widget)
    ET.SubElement(wrapper, "layout", {"class": "stick_to_sides_attachment", "alignment": "all",
                                      "apply_to_children": "true", "inset": "0"})
    wrapper.append(widget)


def _planner(members):
    page = ET.fromstring(members[PLANNER])
    sidebar = ET.fromstring(members[f"panels/{PLANNER_SOURCE}.xml"])
    # The same stock sidebar is also loaded by dialogs and national teams.
    page.find(f".//container[@id='maxc'][@file='{PLANNER_SOURCE}']").set("file", PLANNER_SIDEBAR)
    for root, key, scope in ((sidebar, "tsbn", "S"), (page, "tsbE", "B")):
        popup = root.find(f".//widget[@id='{key}']")
        parent = root.find(f".//widget[@id='{key}']/..")
        popup.attrib.update(hidden="true", disabled="true", value="0")
        _native_layer(parent, popup, f"fm{scope}N", hidden="true", height="0", width="0")
    row = sidebar.find(".//widget[@id='ptcR']/..")
    row.find("widget[@id='ptcD']").set("class", "radio_toggle_switch_right")
    role = row.find("widget[@id='ptcR']")
    role.attrib.update(hidden="true", disabled="true")
    role.attrib.pop("click_event")
    _native_layer(row, role, "fmNR", hidden="true", width="0")
    # FM27 roles already encode the duty. Keep the original Pbrc binding
    # and give its caption the space formerly used for a separate duty.
    report = page.find(".//widget[@id='pltb']//record[@id='reps']/record[@id='view']")
    report.remove(report.find("record[@id='Pbdc']"))
    report.find("record[@id='Pbrc']").set("width", "208")
    return {PLANNER: page, f"panels/{PLANNER_SIDEBAR}.xml": sidebar}


def _comparison(stock):
    root = ET.fromstring(stock)
    row = root.find(".//widget[@id='skpa']/..")
    # Native code may show skpa again after the tab event. Keep the typed
    # link intact but isolate it behind a parent that only FMPro switches.
    button = row.find("widget[@id='skpa']")
    _native_layer(row, button, "fmNA", width="252")
    row.append(_switch("A"))
    popup = ET.SubElement(row, "widget", {
        "class": "popup_button", "id": "fmCR", "select_event": "fmCS", "hidden": "true",
        "fixed": "true", "text": "高亮显示角色的关键属性", "alignment": "right,centre_y",
        "height": "26", "appearance": "buttons/subtle/normal/button", "auto_size": "horizontal",
    })
    items = ET.SubElement(popup, "list", id="items")
    ET.SubElement(items, "record", id="fmC0", text="清除高亮", event_id="fmCS")
    return root


def _pitch_switch(root, pitch_id, scope):
    # Keep the existing pitch's share of its parent layout. The switch
    # takes 26px from the pitch, never from the role caption or table.
    parent = root.find(f".//widget[@id='{pitch_id}']/..")
    pitch = parent.find(f"widget[@id='{pitch_id}']")
    stack = ET.Element("container")
    parent.insert(list(parent).index(pitch), stack)
    parent.remove(pitch)
    _vertical(stack, "0")
    stack.find("layout").set("alignment", "top,extend")
    stack.extend([_switch(scope), pitch])


def _comparison_views(members):
    result = {key: ET.fromstring(members[key]) for key in
              (COMPARISON_OVERVIEW, COMPARISON_POSITIONS, COMPARISON_PAGE)}
    for key in ("pwr1", "pwr2"):
        result[COMPARISON_OVERVIEW].find(f".//widget[@id='{key}']").set("file", COMPARISON_PITCH)
    pitch = result[f"panels/{COMPARISON_PITCH}.xml"] = ET.fromstring(members[PITCH_SOURCE])
    _pitch_switch(pitch, "ppop", "V")
    captions = pitch.find(".//widget[@id='rolT']/..")
    original = captions.find("widget[@id='rolT']")
    best = deepcopy(original)
    _native_layer(captions, original, "fmNV", width=original.get("width"), height="22")
    best.attrib.update(id="fmVB", hidden="true")
    captions.append(best)

    positions = result[COMPARISON_POSITIONS]
    _pitch_switch(positions, "ppip", "P")
    for side, key in (("L", "Rcon"), ("R", "Rcnc")):
        area = positions.find(f".//widget[@id='{key}']/..")
        original = area.find(f"widget[@id='{key}']")
        _native_layer(area, original, f"fmN{side}")
        table = deepcopy(original)
        table.attrib.update(id=f"fmT{side}", hidden="true", auto_size_rows="false", row_height="26")
        for cell in table.findall("widget"):
            kind = "S" if cell.get("class") == "stars_range_strip" else "D"
            cell.set("id", f"f{side}{kind}{int(cell.get('row')) + 1}")
        area.append(table)

    page = result[COMPARISON_PAGE]
    # Keep the native pitch and calL in repC. Reserve the middle row even
    # while hidden so a tab change cannot give its allocation to the table.
    centre = page.find(".//container[@id='repC']//widget[@id='pppR']/..")
    centre.find("layout[@class='arrange_vertical_attachment']").set("layout", "-3,26,-5")
    band = ET.Element("container", id="fmRB", height="26")
    centre.insert(list(centre).index(centre.find("widget[@id='pppR']")) + 1, band)
    ET.SubElement(band, "layout", {"class": "centre_in_parent_attachment", "alignment": "all",
                                   "apply_to_children": "true"})
    band.append(_switch("R"))
    centre.find(".//widget[@id='calL']").set("layout", "20,-4,126,82")
    return result


def panels(members):
    profile = ET.fromstring(members[PROFILE])
    # The role selector toggles nptt's visibility even after refresh.
    # Keep that ID on a container. The native table builder then skips
    # anonymous columns, including Npsf, without losing role filtering.
    wrapper = profile.find(".//widget[@id='nptt']/..")
    wrapper.clear()
    wrapper.attrib.update(id="nptt", height="74")
    ET.SubElement(wrapper, "layout", {"class": "stick_to_sides_attachment", "alignment": "all",
                                      "inset": "0", "apply_to_children": "true"})
    box = ET.SubElement(wrapper, "container", id="ptSF")
    ET.SubElement(box, "layout", {"class": "arrange_horizontal_attachment", "alignment": "left,extend",
                                  "offset": "0", "gap": "12"})
    ET.SubElement(box, "layout", {"class": "stick_to_sides_attachment", "alignment": "vertical",
                                  "inset": "0", "apply_to_children": "true"})
    for group, value, title, ltc in (("ptSC", "npTs", "Tactical Style", "466531"),
                                     ("ptFC", "Nppf", "Preferred Formation", "229988")):
        column = ET.SubElement(box, "container", id=group, width="180" if group == "ptSC" else "260")
        _vertical(column, "2")
        heading = ET.SubElement(column, "widget", {"class": "label", "font": "fonts/title",
                                                    "colour": "accent", "height": "26",
                                                    "alignment": "left,centre_y"})
        ET.SubElement(heading, "translation", id="text", translation_id=ltc, type="use", value=title)
        ET.SubElement(column, "widget", {"class": "label", "id": value, "height": "44",
                                          "alignment": "left,top", "multiline": "true"})
    return {
        **_reports(members),
        PROFILE: profile,
        COMPARISON: _comparison(members[COMPARISON]),
        **_comparison_views(members),
        **_planner(members),
        TACTICS: _tactics(members[TACTICS]),
        f"panels/{ROLES}.xml": _positions(members[INDICATOR]),
    }
