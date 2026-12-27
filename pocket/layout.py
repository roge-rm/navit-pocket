"""Generate the Pocket driving maps from Navit's 0.5.9 car layouts."""
import xml.etree.ElementTree as ET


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
        elif "poly_construction" in types:
            for fill in rule.findall("polygon"):
                fill.set("color", "#423c37" if dark else "#ded6c9")
        elif "poly_water" in types or "poly_water_tiled" in types:
            for fill in rule.findall("polygon"):
                fill.set("color", "#183e59" if dark else "#92cbe4")

    labels = layers["labels"]
    for rule in list(labels):
        if rule.get("item_types", "").startswith(("district_", "house_number", "town_label,")):
            labels.remove(rule)

    roads = layers["streets"]
    colours = ({"#1f1617": "#b08352", "#262b26": "#868888", "#2d3545": "#58626f"}
               if dark else {"#ff0000": "#e8aa58", "#ffff00": "#f5d38c"})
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
            order = rule.get("order")
            rule.set("order", {"11-18": "13-18", "12-18": "15-18"}.get(order, order))
        else:
            for line in rule.findall("polyline"):
                if line.get("color") in colours:
                    line.set("color", colours[line.get("color")])
    roads.extend(routes + names)
    return ET.tostring(root, encoding="utf-8", xml_declaration=True)
