"""FM24 pre-match advice. Keep prLI's native prediction and the stock kit cards."""

from copy import deepcopy
from pathlib import Path
from xml.etree import ElementTree as ET

from fmpro.resource_archive import read_members

PANEL = "panels/match/pre match tactical advice.xml"
KITS = "tactics/tactics icon opposition predicted team kits"
REPORT = "team_opposition_report_predicted_tactic_panel"
SWITCHES = (
    ("pbIn", "pbSi", "left", "有球"),
    ("pbOu", "pbSo", "right", "无球"),
)


def panel(source):
    """Patch only the Expected Line-Up block in the inline opposition report."""
    parser = ET.XMLParser(target=ET.TreeBuilder(insert_comments=True))
    root = ET.fromstring(source, parser=parser)
    report = root.find(f".//container[@id='prLI'][@class='{REPORT}'][@file='none']")
    block = report.find("./container/widget[@id='otpc']/..") if report is not None else None
    if block is None or block.find("./widget/translation[@translation_id='542042']") is None:
        raise ValueError("Missing pre-match prLI Expected Line-Up block")
    pitch = block.find(f"./widget[@id='otpc'][@class='pitch_with_tactics'][@player_icon_file='{KITS}']")
    if pitch is None:
        raise ValueError("Unexpected pre-match otpc or kit template")

    # The stock top,extend layout gives the last child all remaining height
    # at each of the 420/450/500 breakpoints. Only the switch costs a row.
    block.remove(pitch)
    bar = ET.SubElement(block, "container", id="pbSw", height="28", hidden="true")
    ET.SubElement(bar, "layout", {
        "class": "arrange_horizontal_attachment", "layout": "-1,-1", "offset": "0", "gap": "-9",
    })
    ET.SubElement(bar, "layout", {
        "class": "stick_to_sides_attachment", "alignment": "vertical", "apply_to_children": "true",
        "inset": "0",
    })
    for key, event, side, label in SWITCHES:
        ET.SubElement(bar, "widget", {
            "class": f"radio_toggle_switch_{side}", "id": key, "click_event": event,
            "text": label, "selected": "true" if side == "left" else "false",
            "alignment": "centre,can_scale", "multiline": "false", "size": "small",
        })

    # Both native pitches fill the same rectangle. Without the native adapter
    # only otpc is visible and continues to receive FM's own tact property.
    stack = ET.SubElement(block, "container")
    ET.SubElement(stack, "layout", {
        "class": "stick_to_sides_attachment", "alignment": "all", "apply_to_children": "true",
        "inset": "0",
    })
    pitch.attrib.update(pitch_is_read_only="true", allow_y_score_adjustment_for_roles="false")
    other = deepcopy(pitch)
    other.attrib.update(id="pbOP", hidden="true")
    stack.extend((pitch, other))

    ids = [node.get("id") for node in root.iter() if node.tag in ("widget", "container") and node.get("id")]
    if len(ids) != len(set(ids)):
        raise ValueError("Duplicate pre-match widget ID")
    return root


def install(output, panels):
    root = panel(read_members(panels, (PANEL,))[PANEL])
    target = Path(output) / PANEL
    target.parent.mkdir(parents=True, exist_ok=True)
    ET.indent(root)
    ET.ElementTree(root).write(target, encoding="utf-8", xml_declaration=True)
    return target
