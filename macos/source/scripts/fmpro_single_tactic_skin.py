"""FM24 career navigation, slot picker and read-only training summary."""
from xml.etree import ElementTree as ET

from fmpro.resource_archive import read_members

SIDEBARS = ("sections/sidebar sections.xml", "sections/sidebar team sections.xml")
META = "sections/section meta data.xml"
PICKER = "panels/tactics/tactic slot tab container picker.xml"
BUTTON = "panels/tactics/tactic slot button picker.xml"
TRAINING = "panels/team/training overview panel.xml"
SUMMARY = "panels/tactics/tactic slot tab container training overview.xml"


def navigation(skins):
    paths = (*SIDEBARS, META)
    members = read_members(skins, ["skins/fm/" + path for path in paths])
    roots = {path: ET.fromstring(members["skins/fm/" + path]) for path in paths}
    for path in SIDEBARS:
        items = roots[path].find("./list[@id='items']/record[@id='tact']/list[@id='items']")
        items.remove(items.find("./record[@id='tacP']"))
    # Preserve history and GPLI destinations via FM's retired section map.
    meta = roots[META]
    items = meta.find("./list[@id='items']")
    items.remove(items.find("./record[@id='tacP']"))
    ET.SubElement(meta.find("./record[@id='map ']"), "integer", id="tacP", value="tacO")
    return roots


def overview(root):
    order = root.find("./list[@id='draw_order']")
    for key in ("frm1", "frm2"):
        parent = root.find(f".//container[@id='{key}']/..")
        button = parent.find(f"./container[@id='{key}']")
        layer = button.get("entity_layout_id")
        order.remove(order.find(f"./record[@entity_layout_id='{layer}']"))
        parent.remove(button)


def panels(archive):
    members = read_members(archive, (PICKER, BUTTON, TRAINING, SUMMARY))
    roots = {path: ET.fromstring(data) for path, data in members.items()}
    picker = roots[PICKER]
    for key in ("tsb1", "tsb2", "AddT", "AdTS"):
        picker.remove(picker.find(f"./widget[@id='{key}']"))
    button = roots[BUTTON]
    button.find("./boolean[@id='add_create_tactic']").set("value", "false")
    button.find("./string[@id='pbma']").set("value", button.find("./string[@id='pbea']").get("value"))

    # Do not instantiate prep. TPTI/Ttea would otherwise rebuild the popup
    # and the list of other tactics when this panel is shown again.
    prep = roots[TRAINING].find(".//widget[@id='prep']")
    prep.tag = "container"
    prep.attrib.pop("class")
    prep.attrib.update(id="fmTr", wants_mouse_events="false", navigation_focus_target="false")
    stock = roots[SUMMARY]
    title = stock.find(".//translation[@translation_id='466567']")
    icon = stock.find(".//widget[@file='icons/48px/primary tactic']")
    summary = roots[SUMMARY] = ET.Element("panel")
    ET.SubElement(summary, "attachment_group", {
        "class": "horizontal_arrange", "horizontal_layout": "50,-1", "horizontal_gap": "10",
        "vertical_alignment": "vertical", "vertical_inset": "4",
    })
    summary.append(icon)
    box = ET.SubElement(summary, "container")
    ET.SubElement(box, "attachment_group", {
        "class": "vertical_arrange", "vertical_layout": "22,-1", "vertical_gap": "2",
        "horizontal_alignment": "horizontal",
    })
    label = {"class": "text", "alignment": "left,centre_y", "wants_mouse_events": "false",
             "navigation_focus_target": "false", "multiline": "false"}
    ET.SubElement(box, "widget", label, font="title").append(title)
    ET.SubElement(box, "widget", label, id="fmPh", style="bold", text="有球：—    |    无球：—")
    return roots
