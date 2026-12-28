"""Adapt FM24's stock Team Instructions panels for the career tactics board."""

from copy import deepcopy
from xml.etree import ElementTree as ET


STOCK_MINI = "panels/team/team instructions mini overview.xml"
STOCK_CONTAINER = "panels/tactics/tactics team strategies container.xml"
STOCK_IP = "panels/tactics/tactics team strategies in possession.xml"
STOCK_OOP = "panels/tactics/tactics team strategies out of possession.xml"
STOCK_TRANSITION = "panels/tactics/tactics team strategies transition.xml"
STOCK_PANELS = (STOCK_MINI, STOCK_CONTAINER, STOCK_IP, STOCK_OOP, STOCK_TRANSITION)
CAREER_MINI = "team/fmpro team instructions mini overview"
CAREER_CONTAINER = "tactics/fmpro team strategies container"
CAREER_IP = "tactics/fmpro team strategies in possession"
CAREER_OOP = "tactics/fmpro team strategies out of possession"

OVERLAY_GUTTER = 16
PHASE_CONTENT_INSET = 4
MINI_FRAME = "boxes/main/contrast/paper"
# The native contrast paper's image_borders inset the sidebar's clickable cards.
MINI_FRAME_INSET = 8
MINI_CARD_SIDE_INSET = 5
SUMMARY_MIN_HEIGHT = 32
ROW_HEIGHT = 28
GROUP_TITLE_HEIGHT = 20
KEEPER_PITCH_HEIGHT = 216
INSTRUCTION_ENUM = "simatchshared::TEAM_INSTRUCTION::TI_"


def _parse(contents):
    return ET.fromstring(contents, parser=ET.XMLParser(target=ET.TreeBuilder(insert_comments=True)))


def _layout(parent, class_name, **attributes):
    return ET.SubElement(parent, "layout", {"class": class_name, **attributes})


def _frame(panel):
    frame = panel.find("./container")
    layout = panel.find("./layout[@alignment='all']")
    panel.remove(layout)
    layout.attrib.pop("apply_to_children")
    frame.insert(0, layout)
    return frame


def _vertical(parent, gap):
    return ET.SubElement(parent, "attachment_group", {
        "class": "vertical_arrange_autosize", "vertical_gap": str(gap),
    })


def _title(label):
    return ET.Element("widget", {
        "class": "text", "font": "title", "text": label, "colour": "white",
        "height": str(GROUP_TITLE_HEIGHT), "alignment": "centre",
        "wants_mouse_events": "false",
    })


def _options(identifier, label, *buttons):
    section = ET.Element("container", id=identifier)
    _vertical(section, 1)
    section.append(_title(label))
    section.extend(buttons)
    return section


def _stock_button(root, option):
    return root.find(f".//widget[@itID='{INSTRUCTION_ENUM}{option}']")


def _native_toggle(root, option, label):
    button = deepcopy(_stock_button(root, option))
    button.attrib.update(height=str(ROW_HEIGHT), multiline="true", size="small", text=label)
    button.attrib.pop("appearance", None)
    return button


def _sidebar(panel):
    box = _frame(panel)
    box.set("appearance", MINI_FRAME)
    box.find("attachment_group").set("horizontal_inset", str(MINI_CARD_SIDE_INSET))
    cards = panel.find(".//container[@id='TINS']/container")
    transition = cards.find("./container[@id='trAC']")
    cards.remove(transition)

    # The overview controller still looks up these IDs when refreshing the stock cards.
    # Keep the lookups outside the visible stack under a parent the controller never shows.
    hidden = {"hidden": "true", "height": "0", "width": "0", "wants_mouse_events": "false"}
    legacy = ET.SubElement(panel, "container", id="tiLg", **hidden)
    transition_card = ET.SubElement(legacy, "container", {
        "class": transition.get("class"), "id": "trAC", **hidden,
    })
    ET.SubElement(transition_card, "widget", {"class": "icon_button", "id": "trAb", **hidden})
    ET.SubElement(transition_card, "widget", {"class": "text", "id": "tinT", **hidden})

    for card_id, old_summary, summary_id, button_id, label in (
        ("inpC", "tinP", "tiIS", "inPb", "有球阶段"),
        ("ouPC", "tinO", "tiOS", "ouPb", "无球阶段"),
    ):
        card = cards.find(f"./container[@id='{card_id}']")
        # Keep the stock autosize chain from the mouse target through the
        # paper to TINS. Only TINS gets a viewport, even on a narrow sidebar.
        card.find("attachment_group").set("horizontal_inset", "4")
        body = card.find("./container")
        title = body.find("./container/widget[@class='text']")
        title.remove(title.find("translation"))
        title.set("text", label)
        body.find("./container").tail = None  # discard stray stock text
        # Let FM measure both explicit line breaks and width-dependent wraps.
        # Put the minimum on the text so the action always follows the last row.
        summary = body.find(f"./widget[@id='{old_summary}']")
        summary.clear()
        summary.attrib.update({
            "class": "text", "id": summary_id, "size": "xsmall", "colour": "faded white",
            "alignment": "centre", "multiline": "true", "auto_size": "vertical",
            "auto_size_minimum_height": str(SUMMARY_MIN_HEIGHT), "wants_mouse_events": "false",
        })
        body.find(f"./widget[@id='{button_id}']").set("height", str(ROW_HEIGHT))
        ET.SubElement(legacy, "widget", {"class": "text", "id": old_summary, **hidden})
    return panel


def _expanded_container(panel):
    backdrop = _frame(panel)
    backdrop.attrib.update({
        "class": "main_contrast_box_no_margin",
        "appearance": "boxes/main/contrast/no margin/paper",
        "inset": "0",
    })
    # Inset the painted surface itself on every edge. Keep the legend within
    # that surface so it does not add a second gap below the phase contents.
    bright = ET.Element("container", {
        "class": "main_contrast_box", "id": "tiBg", "red_replacement": "pitch_box_background",
    })
    _layout(bright, "stick_to_sides_attachment", alignment="all", inset=str(OVERLAY_GUTTER))
    for child in (backdrop.find("layout[@alignment='bottom,extend']"),
                  backdrop.find("layout[@alignment='horizontal']"), *backdrop.findall("container")):
        backdrop.remove(child)
        bright.append(child)
    backdrop.append(bright)
    phases = bright.find("./container[@id='tbls']/container")
    phases.set("class", "container")
    phases.attrib.pop("red_replacement")
    for identifier, resource in (("poSE", CAREER_IP), ("opSE", CAREER_OOP)):
        phases.find(f"./container[@id='{identifier}']/container").set("file", resource)
    # The controller resolves trSE by ID. Its placeholder must never participate in phase layout.
    transition = phases.find("./container[@id='trSE']")
    phases.remove(transition)
    hidden = {"hidden": "true", "width": "0", "height": "0", "wants_mouse_events": "false"}
    retired_phase = ET.SubElement(panel, "container", id="tiLg", **hidden)
    ET.SubElement(retired_phase, "container", id="trSE", **hidden)
    ET.SubElement(panel, "widget", {"class": "spacer", "id": "tiCr", "hidden": "true"})
    return panel


def _keeper_targets(transition):
    # Keep gkSp and both map modes together. The stock position pitch (dtps)
    # writes the chosen teammate slot in addition to the instruction bit.
    targets = ET.Element("container")
    _vertical(targets, 2)
    targets.append(deepcopy(transition.find(".//widget[@id='gkSp']")))
    targets.append(deepcopy(transition.find(".//container[@id='ArPl']/..")))
    for pitch in ("ArPl", "imgk", "posP"):
        targets.find(f".//container[@id='{pitch}']").set("height", str(KEEPER_PITCH_HEIGHT))
    targets.find(".//container[@id='imgk']/widget[@class='pitch']").set("height", str(KEEPER_PITCH_HEIGHT))
    return targets


def _in_possession(panel, transition):
    panel.find("./layout[@alignment='all']").set("inset", str(PHASE_CONTENT_INSET))
    columns = panel.findall("./container/container/container")
    left, middle, right = columns
    for column, gap in zip(columns, ("10", "14", "6")):
        column.find("attachment_group").set("vertical_gap", gap)

    left.append(_options(
        "tiAT", "进攻转换",
        _native_toggle(transition, "ATTACK_TRANSITION_COUNTER", "立即反击"),
        _native_toggle(transition, "ATTACK_TRANSITION_HOLD_SHAPE", "保持队形"),
    ))
    extras = right.findall("container")[-1]
    right.remove(extras)
    left.append(extras)

    reception = middle.find("./container")
    middle.remove(reception)
    pitch = middle.find("./container[@id='imbk']")
    middle.insert(list(middle).index(pitch), _options(
        "tiRC", "接球", _native_toggle(reception, "PASSING_STRATEGY_INTO_SPACE", "多传空当"),
    ))
    # FM24 gives both the right underlap and shoot-on-sight widgets the
    # same ID. Leave sosi on the shot button. All edits use native sele.
    _stock_button(pitch, "LOOK_FOR_UNDERLAP_RIGHT").set("id", "lfr1")
    for option, label in (
        ("LOOK_FOR_OVERLAP_LEFT", "左侧套边插上"), ("LOOK_FOR_OVERLAP_RIGHT", "右侧套边插上"),
        ("LOOK_FOR_UNDERLAP_LEFT", "左侧肋部插上"), ("LOOK_FOR_UNDERLAP_RIGHT", "右侧肋部插上"),
        ("FOCUS_PLAY_DOWN_THE_LEFT_FLANK", "多走左路"), ("FOCUS_PLAY_DOWN_THE_MIDDLE", "多走中路"),
        ("FOCUS_PLAY_DOWN_THE_RIGHT_FLANK", "多走右路"),
        ("PASSING_STRATEGY_PLAY_OUT_FROM_DEFENCE", "防守区域短传出球"),
    ):
        _stock_button(pitch, option).set("text", label)

    crossing = right.find("./container")
    title = crossing.find("widget[@class='text']")
    title.remove(title.find("translation"))
    title.set("text", "传中类型")
    final_third = right.find("./container[@id='imfk']")
    # Only shorten the empty lower band. Retain the top two button rows,
    # both early-cross targets and the stock pitch palette.
    final_third.set("height", "160")
    final_third.find("./container/layout[@class='arrange_vertical_attachment']").set("layout", "-2,-4,-2")
    for identifier, label in (("wbib", "尝试把球做入禁区"), ("sosi", "有机会就射门"),
                              ("hec1", "尽早传中"), ("hec2", "尽早传中")):
        final_third.find(f".//widget[@id='{identifier}']").set("text", label)

    speed = _options(
        "tiGP", "门将出球速度",
        _native_toggle(transition, "GK_DISTRIBUTION_PACE_QUICK", "快速出球"),
        _native_toggle(transition, "GK_DISTRIBUTION_PACE_SLOW", "节奏缓一缓"),
    )
    methods = _options(
        "tiGK", "门将出球方式",
        _native_toggle(transition, "GK_DISTRIBUTION_METHOD_ROLL_OUT", "地滚球出球"),
        _native_toggle(transition, "GK_DISTRIBUTION_METHOD_THROW_LONG", "长距离手抛球"),
        _native_toggle(transition, "GK_DISTRIBUTION_METHOD_KICK_SHORT", "尽量短传"),
        _native_toggle(transition, "GK_DISTRIBUTION_METHOD_LONG_KICK", "大脚开球"),
    )
    right.extend((speed, _keeper_targets(transition), methods))
    return panel


def _out_of_possession(panel, transition):
    panel.find("./layout[@alignment='all']").set("inset", str(PHASE_CONTENT_INSET))
    stack = panel.find("./container/container[@class='scrolling_box']/container")
    tackling = stack.findall("container")[1]
    section = ET.Element("container", id="tiDT")
    section.append(deepcopy(tackling.find("attachment_group")))
    title = _title("防守转换")
    title.set("height", tackling.find("widget").get("height"))
    section.append(title)
    for option, label in (("COUNTER_PRESS", "立刻反抢"), ("REGROUP", "重组队形")):
        button = deepcopy(_stock_button(transition, f"DEFENCE_TRANSITION_{option}"))
        button.set("text", label)
        section.append(button)
    stack.insert(list(stack).index(tackling), section)
    return panel


def career_panels(members):
    transition = _parse(members[STOCK_TRANSITION])
    return {
        CAREER_MINI: _sidebar(_parse(members[STOCK_MINI])),
        CAREER_CONTAINER: _expanded_container(_parse(members[STOCK_CONTAINER])),
        CAREER_IP: _in_possession(_parse(members[STOCK_IP]), transition),
        CAREER_OOP: _out_of_possession(_parse(members[STOCK_OOP]), transition),
    }
