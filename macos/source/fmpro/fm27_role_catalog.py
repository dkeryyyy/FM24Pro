"""Read the frozen FM27 Demo roles by phase and position."""
from functools import lru_cache
import json
from pathlib import Path


CATALOG_PATH = Path(__file__).with_suffix(".json")
PHASES = ("in_possession", "out_of_possession")
POSITIONS = ("GK", "DL", "DC", "DR", "WBL", "WBR", "DM", "ML", "MC", "MR", "AML", "AMC", "AMR", "ST")


@lru_cache(maxsize=1)
def load_catalog(path=CATALOG_PATH):
    """Return the read-only-by-convention catalogue shared by accessors."""
    with Path(path).open(encoding="utf-8") as stream:
        catalog = json.load(stream)
    if catalog["schema_version"] != 1:
        raise ValueError("Unsupported FM27 role catalogue schema")
    return catalog


def roles_for(phase, position, *, centre_backs=2, defensive_midfielders=None):
    """Return the native menu rows for a pitch slot, with its PI and card depth.

    Use DCL/DCR for wide centre-back slots and DML/DMR, MCL/MCR, AMCL/AMCR
    or STL/STR when a central position is assigned to a side.
    Pass the phase's DM count for tactics; omit it for player position browsing.
    """
    catalog = load_catalog()
    slot = catalog["positions"][phase][position]
    context = "3" if centre_backs >= 3 and "3" in slot["eligible_roles"] else "2"
    excluded = {rule["role_key"] for rule in catalog["tactics_menu_exclusions"]
                if rule["phase"] == phase and rule["base_position"] == slot["base_position"]
                and rule["defensive_midfielders"] == defensive_midfielders}
    rows = []
    for key in slot["eligible_roles"][context]:
        if key not in excluded:
            role = catalog["roles"][phase][key]
            depth = role.get("pitch_offset_y_by_position", {}).get(position, role["pitch_offset_y"])
            rows.append(dict(role, instructions=slot["instructions"][key], pitch_offset_y=depth))
    return tuple(rows)


def highlight_indices(phase, role_key):
    """Return (key, preferable) tuples of FM24 attribute-table row indices."""
    catalog = load_catalog()
    role = catalog["roles"][phase][role_key]
    return tuple(
        tuple(catalog["attributes"][str(index)]["fm24_display_index"] for index in role[field])
        for field in ("key_attributes", "preferable_attributes")
    )
