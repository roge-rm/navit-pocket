"""Generate the day and night travel layouts from the car layouts."""
import xml.etree.ElementTree as ET


# Road class, then day and night pairs of outline and fill.
ROAD_COLOURS = {
    "street_parking_lane": (("#c3cacb", "#e5e9e7"), ("#283848", "#475967")),
    "street_service": (("#b8c1c5", "#f6f7f3"), ("#253443", "#64798a")),
    "street_pedestrian": (("#bbc4c9", "#e4e9ea"), ("#253443", "#4c606e")),
    "street_0": (("#82949f", "#ffffff"), ("#192a39", "#8399a8")),
    "street_2_city": (("#988869", "#fff3bc"), ("#172737", "#afb5ad")),
    "street_3_city": (("#ac8c5c", "#ffd478"), ("#182737", "#d9ba78")),
    "street_4_city": (("#a87442", "#ffb361"), ("#192635", "#eaab61")),
    "highway_city": (("#9d5a38", "#f78654"), ("#192635", "#fa9060")),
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
            lines[1].set("color", "#89979f")
    if kind == "street_0" and rule.get("order") in ("12", "13"):
        lines[0].set("width", "7")
        lines[1].set("width", "5")
    for arrows in rule.findall("arrows"):
        arrows.set("color", "#384958" if not dark else "#192635")


def outdoor_map(root, roads, mode, dark):
    cycling = mode == "Cycling"
    root.set("name", mode + ("-dark" if dark else ""))
    root.set("daylayout" if dark else "nightlayout", mode if dark else mode + "-dark")
    for rule in root.findall("./layer/itemgra[@item_types='waypoint,route_end']"):
        rule.set("item_types", "waypoint")
        circle = rule.find("circle")
        if circle is not None:
            circle.set("radius", str(min(24, int(circle.get("radius")))))
            circle.set("text_size", "12")
            circle.set("width", "2")
    for rule in root.findall("./layer/itemgra[@item_types='poly_building']"):
        rule.set("order", "14-" if cycling else "13-")

    for rule in list(roads):
        kind = rule.get("item_types").split(",")[0]
        if kind.startswith(("track_", "footway")) or kind in ("cycleway", "steps"):
            roads.remove(rule)
        elif kind in ("street_3_city", "street_4_city", "highway_city"):
            for i, line in enumerate(rule.findall("polyline")):
                if i > 1:
                    rule.remove(line)
                else:
                    line.set("color", (("#aea69c", "#f1dec6"), ("#374553", "#927d68"))[dark][i])
                    line.set("width", str(max(1, int(line.get("width")) * 2 // 3)))

    # Solid cycleways and footways, dashed trails and short bars for stairs.
    trails = "path,track_unpaved,track_grass,track_ground,track_gravelled,hiking,hiking_mountain"
    primary = "#60ecc0" if dark else "#00805f"
    secondary = "#c2adb0" if dark else "#916975"
    for kinds, colour, dash, main in (
        (trails, "#e4bf83" if dark else "#8b6226", "6,3", False),
        ("track_paved,cycleway", primary if cycling else secondary, "", cycling),
        ("footway,footway_and_piste_nordic", secondary if cycling else primary, "", not cycling),
        ("steps", "#ff997c" if dark else "#b43519", "2,2", True),
    ):
        for order, width in (("11-12" if main else "12", 2), ("13-14", 4), ("15-", 6)):
            rule = ET.SubElement(roads, "itemgra", item_types=kinds, order=order)
            size = width if main else max(1, width - 1)
            if main and width >= 4:
                ET.SubElement(rule, "polyline", width=str(size + 2), color="#152632" if dark else "#ffffff")
            line = ET.SubElement(rule, "polyline", width=str(size), color=colour)
            if dash:
                line.set("dash", dash)
    for kind, colour, radius in (("poi_bridge", "#865adc", 12), ("poi_crossing", "#d86516", 9)):
        marker = ET.SubElement(roads, "itemgra", item_types=kind, order="14-")
        ET.SubElement(marker, "circle", color="#ffffff", radius=str(radius), width="5")
        ET.SubElement(marker, "circle", color=colour, radius=str(radius), width="3")


def transform(source: bytes, mode: str = "Car") -> bytes:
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
        elif rule.get("item_types", "").startswith("town_label"):
            # Leave room for street names at neighbourhood scales.
            if rule.get("order").endswith("-"):
                rule.set("order", rule.get("order") + "11")
            circle = rule.find("circle")
            circle.set("color", "#eff5fa" if dark else "#23374a")
            circle.set("background_color", "#142331" if dark else "#ffffff")
            circle.set("text_size", str(max(10, min(14, int(circle.get("text_size"))))))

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
                          color="#43dcff" if dark else "#0863df")
        elif rule.find("text") is not None:
            roads.remove(rule)
            names.append(rule)
            text = rule.find("text")
            text.set("color", "#f6fafc" if dark else "#102536")
            text.set("background_color", "#162331" if dark else "#ffffff")
            order = rule.get("order")
            text.set("text_size", {"10-18": "12", "11-18": "11", "12-18": "10"}[order])
            if order == "10-18":
                rule.set("item_types", rule.get("item_types").replace(",living_street", ""))
            if order == "12-18":
                kinds = "street_nopass,street_0,street_1_city,street_1_land,living_street,street_pedestrian"
                if mode != "Car":
                    kinds += ",cycleway,footway,path,track_paved"
                rule.set("item_types", kinds)
                rule.set("order", "13-18")
        else:
            kind = rule.get("item_types")
            if kind == "highway_exit_label":
                marker = rule.find("circle")
                marker.set("text_size", "10")
                marker.set("color", "#ffffff")
                marker.set("background_color", "#185641")
            elif kind == "street_parking_lane" and rule.get("order") == "12":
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
                lines[-1].set("color", "#596b7a" if dark else "#939d98")
            else:
                style_road(rule, dark)
    if mode in ("Walking", "Cycling"):
        outdoor_map(root, roads, mode, dark)
    elif mode != "Car":
        raise ValueError("Unknown travel mode")
    roads.extend(routes + names)
    # Keep the XML small on cards with slow reads.
    for element in root.iter():
        if element.text and not element.text.strip():
            element.text = None
        if element.tail and not element.tail.strip():
            element.tail = None
    return ET.tostring(root, encoding="utf-8", xml_declaration=True)
