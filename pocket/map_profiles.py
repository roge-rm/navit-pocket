"""Map detail options shared by the converter and desktop picker."""

from collections.abc import Iterable
from pathlib import Path

RULES = Path(__file__).resolve().with_name("map-rules-car.txt")

PROFILES = {
    "car": "Car",
    "car-with-more-detail": "Car with more detail",
    "walking": "Walking",
    "cycling": "Cycling",
    "all-purpose": "All-purpose",
    "custom": "Custom",
}

DISPLAY_DETAILS = {
    "buildings": "Buildings",
    "land-cover": "Extra land cover and small waterways",
    "paths": "Extra walking and cycling paths",
}
ROUTING_SEARCH_DETAILS = {
    "service-roads": "Minor service roads",
    "pois": "Points of interest (Nearby)",
}
DETAILS = DISPLAY_DETAILS | ROUTING_SEARCH_DETAILS
CAR_DETAILS = frozenset({"pois"})
PATH_DETAILS = CAR_DETAILS | {"paths", "service-roads"}
PRESETS = {
    "car": CAR_DETAILS,
    "car-with-more-detail": frozenset(DETAILS),
    "walking": frozenset(DETAILS),
    "cycling": PATH_DETAILS | {"land-cover"},
    "all-purpose": frozenset(DETAILS),
}

# Fallback way rules let maptool keep a road, boundary or address
# interpolation when an optional detail rule also matches it.
EXTRA_RULES = {
    "buildings": (
        ("building=*", "poly_building"),
        ("building=0", "street_unkn"),
        ("building=no", "street_unkn"),
    ),
    "land-cover": (
        ("landuse=farm", "poly_farm"),
        ("landuse=farmland", "poly_farm"),
        ("landuse=forest", "poly_wood"),
        ("landuse=grass", "poly_meadow"),
        ("landuse=meadow", "poly_meadow"),
        ("landuse=vineyard", "poly_farm"),
        ("natural=grassland", "poly_meadow"),
        ("natural=heath", "poly_heath"),
        ("natural=scrub", "poly_scrub"),
        ("natural=wetland", "poly_mud"),
        ("natural=wood", "poly_wood"),
        ("waterway=drain", "water_drain"),
        ("waterway=stream", "water_stream"),
    ),
    "paths": (
        ("highway=footway", "footway"),
        ("highway=path", "path"),
        ("highway=path,foot=designated", "footway"),
        ("highway=path,foot=official", "footway"),
        ("highway=steps", "steps"),
    ),
}
MINOR_SERVICE_ROADS = frozenset({
    "highway=service,service=driveway",
    "highway=service,service=parking_aisle",
    "highway=service,service=drive-through",
})


def profile_details(profile: str, details: Iterable[str] | None = None) -> frozenset[str]:
    if profile not in PROFILES:
        raise ValueError(f"Unknown map profile: {profile}")
    if profile == "custom":
        if details is None:
            return CAR_DETAILS
        choices = frozenset(details)
        unknown = choices.difference(DETAILS)
        if unknown:
            raise ValueError(f"Unknown map details: {', '.join(sorted(unknown))}")
        return choices
    if details is not None:
        raise ValueError("Choose the Custom profile to select map details")
    return PRESETS[profile]


def rules_for(details: frozenset[str], work: Path) -> Path:
    if details == CAR_DETAILS:
        return RULES

    lines = []
    for line in RULES.read_text(encoding="utf-8").splitlines():
        kind, tags, item = line.split()
        if "pois" not in details and kind != "w" and item.startswith("poi_"):
            continue
        # Retain the more specific access=no/private rules and let the generic
        # service rule handle the minor road types that are now included.
        if "service-roads" in details and tags in MINOR_SERVICE_ROADS:
            continue
        lines.append(line)
    for option, rules in EXTRA_RULES.items():
        if option in details:
            lines.extend(f"v\t{tags}\t{item}" for tags, item in rules)

    if "paths" in details:
        # Independent markers preserve the routing type of the underlying way.
        lines.extend(("n\thighway=crossing\tpoi_crossing",
                      "?\tbridge=1,highway=*\tpoi_bridge",
                      "?\tbridge=boardwalk,highway=*\tpoi_bridge",
                      "?\tbridge=viaduct,highway=*\tpoi_bridge"))

    path = work / "map-rules.txt"
    path.write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")
    return path
