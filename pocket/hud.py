"""Travel controls for Windows Mobile screens in logical pixels."""
import re
from xml.etree import ElementTree as ET

ROUTING = "navigation.guidance_status==4"
BROWSING = "navigation.guidance_status<4"


def transform(source: bytes) -> bytes:
    # Keep Navit's embedded menu, comments and XInclude directives byte for byte.
    # Leave room below the 57 px vehicle marker for the footer.
    if source.count(b"<navit ") == 1 and b'radius=' not in source.split(b"<navit ", 1)[1].split(b">", 1)[0]:
        source = source.replace(b"<navit ", b'<navit radius="15" ', 1)
    block = re.compile(rb'(?:^\t\t<osd [^\n]+?/>\r?\n)+', re.MULTILINE)
    matches = list(block.finditer(source))
    if len(matches) != 1:
        raise ValueError("Expected one block of rx5915 controls")
    controls = []

    def add(kind, x, y, w, h, when=None, colour="#102d46ff", **attrs):
        item = ET.Element("osd", type=kind, x=str(x), y=str(y), w=str(w), h=str(h),
                          background_color=colour, **attrs)
        if when:
            item.set("enable_expression", when + " && osd_configuration!=8")
            if when.startswith("navigation.guidance_status"):
                item.set("redraw_on_enable", "yes")
        elif kind != "pocket_compass":
            item.set("osd_configuration", "7")
        controls.append(b"\t\t" + ET.tostring(item, encoding="utf-8") + b"\n")

    lost = "navigation.guidance_status==5"
    add("text", 0, 0, "100%", 44, lost, colour="#993a22ff", font_size="265", label="GPS lost")
    add("text", "20%", -44, "60%", 44, lost, font_size="245", label="GPS", command='gui.menu(1,"#GPS")')

    arrow = dict(icon_w="40", icon_h="40", icon_src="%s_wh")
    add("navigation_next_turn", 0, 0, "20%", 56, ROUTING, **arrow)
    add("text", "20%", 0, "80%", 30, ROUTING, align="4", font_size="400",
        text_color="#88ebde", label="${navigation.item[1].length[spaced]}")
    add("text", "20%", 30, "80%", 26, ROUTING, align="4", font_size="290",
        label="${navigation.item[1].street_name[guidance]}")

    for status, icon, label in ((-1, "no_route", "No route found"),
                                (1, "position_wait", "Waiting for GPS"),
                                (2, "calculating", "Calculating route"),
                                (3, "recalculating", "Recalculating route")):
        when = f"navigation.guidance_status=={status}"
        add("navigation_status", 0, 0, "20%", 44, when,
            icon_w="32", icon_h="32", icon_src=f"status_{icon}_wh")
        add("text", "20%", 0, "80%", 44, when, align="4", font_size="235" if status in (2, 3) else "260", label=label)

    add("text", 2, 58, 190, 17, colour="#102d46b0", align="4", font_size="175",
        label="© OpenStreetMap contributors", timeout="5")

    for x, title, value, when in (
        ("20%", "Remaining", "${navigation.item.destination_length[spaced]}", ROUTING),
        ("50%", "Arrival", "${navigation.item.destination_time[arrival]}", ROUTING + " && osd_configuration==1"),
        ("50%", "Speed", "${vehicle.position_speed[named]}", "osd_configuration==2 && navigation.guidance_status!=5"),
        ("50%", "Course", "${vehicle.position_direction[course]}", "osd_configuration==4 && navigation.guidance_status!=5"),
    ):
        add("text", x, -44, "30%", 18, when, font_size="200",
            text_color="#9dd3d8", label=title)
        add("text", x, -26, "30%", 26, when, font_size="285", label=value)
    for width, mode in (("60%", "==1"), ("30%", "!=1")):
        add("text", "20%", -44, width, 44, BROWSING + " && osd_configuration" + mode,
            font_size="230", align="4", label="${tracking.item.street_name} ${tracking.item.street_name_systematic}")

    def button(name, command, x, y, when=None):
        add("button", x, y, 44, 44, when, colour="#00000000", use_overlay="1",
            src="pocket_" + name, command=command)

    # Pass the release back to the control when it opens the menu on press.
    add("text", 0, -44, "20%", 44, colour="#006a70ff", font_size="245",
        label="Route", icon_src="gui_zoom_route", command="gui.menu(1,\"#Route\")")
    add("text", "80%", -44, "20%", 44, colour="#006a70ff", font_size="265",
        label="Menu", icon_src="gui_main", command="gui.menu(1)")
    button("zoom_in", "zoom_in()", -44, -132)
    button("zoom_out", "zoom_out()", -44, -88)
    add("text", 2, -112, 84, 44, "follow>1", colour="#00747aff", font_size="220",
        label="Follow GPS", command="follow=1;set_center_cursor()", redraw_on_enable="yes")
    add("pocket_compass", 2, -66, 76, 20, colour="#102d46d0", osd_configuration="0", font_size="195")
    add("pocket_compass", 0, 0, "100%", "100%", osd_configuration="8", font_size="275")
    match = matches[0]
    return source[:match.start()] + b"".join(controls) + source[match.end():]
