"""Generate the Pocket driving maps from Navit's 0.5.9 car layouts."""
import xml.etree.ElementTree as ET


# Road class, then day and night pairs of outline and fill.
ROAD_COLOURS = {
    "street_parking_lane": (("#c3cacb", "#e5e9e7"), ("#283848", "#475967")),
    "street_service": (("#b8c1c5", "#f6f7f3"), ("#253443", "#586c7c")),
    "street_pedestrian": (("#bbc4c9", "#e4e9ea"), ("#253443", "#4c606e")),
    "street_0": (("#9eabb3", "#ffffff"), ("#192a39", "#8195a4")),
    "street_2_city": (("#a3957e", "#fff2cd"), ("#172737", "#b2ada0")),
    "street_3_city": (("#ac8c5c", "#ffdb93"), ("#182737", "#d2b47d")),
    "street_4_city": (("#a87442", "#ffbb68"), ("#192635", "#eaab61")),
    "highway_city": (("#9d5a38", "#ff9858"), ("#192635", "#fa9060")),
}


def style_road(rule, dark):
    # The upstream layouts group related roads under the same first item type.
    kind = rule.get("item_types").split(",")[0]
    if kind not in ROAD_COLOURS:
        return
    edge, fill = ROAD_COLOURS[kind][dark]
    lines = rule.findall("polyline")
    if len(lines) == 1:
        lines[0].set("color", fill if dark else edge)
        return
    lines[0].set("color", edge)
    lines[1].set("color", fill)
    if len(lines) == 3:
        # A centre stripe on narrow motorways competes with the route.
        if int(lines[1].get("width")) < 10:
            rule.remove(lines[2])
        else:
            lines[2].set("color", "#a85739" if dark else "#d47644")
    if kind in ("street_service", "street_parking_lane") and int(rule.get("order")) <= 13:
        rule.remove(lines[0])
        lines[1].set("width", "1" if kind == "street_parking_lane" else "2")
        if not dark:
            lines[1].set("color", "#b0babf")
    if kind == "street_0" and rule.get("order") in ("12", "13"):
        lines[0].set("width", "7")
        lines[1].set("width", "5")
    for arrows in rule.findall("arrows"):
        arrows.set("color", "#384958" if not dark else "#192635")


def transform(source: bytes) -> bytes:
    root = ET.fromstring(source)
    if root.get("name") not in ("Car", "Car-dark"):
        raise ValueError("Expected a Navit car layout")
    dark = root.get("name") == "Car-dark"
    root.set("color", "#202832" if dark else "#edeae1")
    # Keep the marker distinct from the blue route in both layouts.
    still = root.find("./cursor/itemgra[@speed_range='-2']")
    moving = root.find("./cursor/itemgra[@speed_range='3-']")
    for shape, colour in zip(still, ("#fff2c2", "#ffbd42", "#ffbd42", "#102537"), strict=True):
        shape.set("color", colour)
    for face, colour in zip(moving.findall("polygon"), ("#ffb537", "#ffe49b", "#ec8521", "#bd5b18"), strict=True):
        face.set("color", colour)
    for edge in moving.findall("polyline"):
        edge.set("color", "#102537")

    layers = {layer.attrib["name"]: layer for layer in root.findall("layer")}
    for name in ("POI Symbols", "POI Labels", "heightlines"):
        root.remove(layers[name])

    areas = {}
    for day, night, kinds in (
        ("#edeae1", "#202832", "land town"),
        ("#dce2e4", "#283543", "industry commercial retail airport airfield apron car_parking railway"),
        ("#ded6c9", "#423c37", "construction"),
        ("#c7cfd4", "#344352", "terminal garages"),
        ("#c7dfc1", "#233e39", "park meadow recreation_ground village_green grass garden golf_course"),
        ("#b3d3b3", "#1d3634", "wood forest"),
        ("#92cbe4", "#183e59", "water water_tiled swimming_pool"),
    ):
        areas.update({"poly_" + kind: night if dark else day for kind in kinds.split()})

    polygons = layers["polygons"]
    for rule in list(polygons):
        types = rule.get("item_types", "").split(",")
        for text in rule.findall("text"):
            rule.remove(text)
        if not len(rule):
            polygons.remove(rule)
        elif "poly_building" in types:
            rule.set("order", "16-")
            for fill in rule.findall("polygon"):
                fill.set("color", "#3a4149" if dark else "#d8d2c5")
            for outline in rule.findall("polyline"):
                outline.set("color", "#48515a" if dark else "#bfb7a6")
        elif types[0] in areas:
            for fill in rule.findall("polygon"):
                fill.set("color", areas[types[0]])
            for outline in rule.findall("polyline"):
                rule.remove(outline)

    labels = layers["labels"]
    for rule in list(labels):
        if rule.get("item_types", "").startswith(("district_", "house_number", "town_label,")):
            labels.remove(rule)

    roads = layers["streets"]
    # Draw the route over roads and under street names at every zoom.
    routes = []
    names = []
    for rule in list(roads):
        if rule.get("item_types") == "street_route":
            roads.remove(rule)
            routes.append(rule)
            line = rule.find("polyline")
            width = min(10, max(4, int(line.attrib["width"]) // 4))
            line.set("width", str(width + 2))
            line.set("color", "#06172e" if dark else "#132e65")
            ET.SubElement(rule, "polyline", width=str(width),
                          color="#43dcff" if dark else "#177aff")
        elif rule.find("text") is not None:
            roads.remove(rule)
            names.append(rule)
            text = rule.find("text")
            text.set("color", "#f6fafc" if dark else "#1a3041")
            text.set("background_color", "#162331" if dark else "#ffffff")
            text.set("text_size", "11" if rule.get("order") == "10-18" else "10")
            order = rule.get("order")
            rule.set("order", {"11-18": "12-18", "12-18": "15-18"}.get(order, order))
        else:
            kind = rule.get("item_types")
            if kind == "street_parking_lane" and rule.get("order") == "12":
                roads.remove(rule)
            elif kind.startswith(("track_gravelled,", "forest_way_")):
                for line in rule.findall("polyline"):
                    line.set("color", "#6b7982" if dark else "#918775")
            elif kind in ("footway", "cycleway", "steps", "footway_and_piste_nordic"):
                if rule.get("order") == "10-12":
                    roads.remove(rule)
                    continue
                if rule.get("order") == "10-":
                    rule.set("order", "13-")
                lines = rule.findall("polyline")
                for line in lines[:-1]:
                    rule.remove(line)
                lines[-1].set("width", "1")
                lines[-1].set("color", "#475665" if dark else "#b2b8b2")
            else:
                style_road(rule, dark)
    roads.extend(routes + names)
    return ET.tostring(root, encoding="utf-8", xml_declaration=True)
