"""Navit Pocket's six main menu buttons."""
import re


MAIN = b"""<a name='Main Menu' class='tiles'><text>Main menu</text>
                <img src='gui_search' onclick='town()'><text>Search</text></img>
                <img src='gui_nearby' onclick='nearby("named")'><text>Nearby</text></img>
                <img src='gui_bookmark' onclick='bookmarks()'><text>Favourites</text></img>
                <img src='gui_formerdests' onclick='formerdests()'><text>History</text></img>
                <img src='gui_satellite' onclick='gps_diagnostics()'><text>GPS</text></img>
                <a href='#Settings'><img src='gui_settings'><text>Settings</text></img></a>
            </a>
            <a name='Travel' class='tiles'><text>Travel</text>
                <img src='gui_driving' onclick='navit.pocket_mode("car");back_to_map()'><text>Driving</text></img>
                <img src='gui_cycling' onclick='navit.pocket_mode("bike");back_to_map()'><text>Cycling</text></img>
                <img src='gui_walking' onclick='navit.pocket_mode("pedestrian");back_to_map()'><text>Walking</text></img>
                <a href='#Route'><img src='gui_zoom_route'><text>Route</text></img></a>
                <img src='gui_compass' onclick='navit.pocket_compass();back_to_map()'><text>Compass</text></img>
                <img src='gui_tracks' onclick='tracks()'><text>Tracks</text></img>
            </a>
            <a name='Nearby' class='tiles'><text>Nearby</text>
                <img src='gui_fuel' onclick='nearby("fuel")'><text>Fuel</text></img>
                <img src='gui_charging' onclick='nearby("charging_station")'><text>Charging</text></img>
                <img src='gui_food' onclick='nearby("restaurant")'><text>Food</text></img>
                <img src='gui_shops' onclick='nearby("shopping")'><text>Shops</text></img>
                <img src='gui_lodging' onclick='nearby("hotel")'><text>Lodging</text></img>
                <img src='gui_services' onclick='nearby("hospital")'><text>Services</text></img>
            </a>
            """

ACTIONS = b"""
                <img src='gui_position' onclick='position(navit.center,_("Map Point"),8|16|32|64|256)'><text>Position</text></img>"""

SETTINGS = b"""
                <a href='#Actions'><img src='gui_actions'><text>Actions</text></img></a>
                <a href='#Tools'><img src='gui_tools'><text>Tools</text></img></a>"""

TOOLS = b"""
                <img cond='flags&amp;2' src='gui_map' onclick='back_to_map()'><text>Show
Map</text></img>
                <img src='gui_about' onclick='about()'><text>About</text></img>
                <a href='#Data licences'><img size='s' src='gui_licences'><text>Data licences</text></img></a>
                <img src='gui_quit' onclick='quit()'><text>Quit</text></img>"""


DATA_LICENCES = b"""
            <a name='Data licences' class='clist'><text>Data licences</text>
                <div orientation='vertical' gravity='left_top'>OpenStreetMap contributors
Open Database License 1.0
openstreetmap.org/copyright</div>
            </a>
            """


def transform(source: bytes) -> bytes:
    # The main grid has three columns in landscape and two in portrait.
    start = source.index(b"<a name='Main Menu'>")
    end = source.index(b"<a name='Actions'>", start)
    close = source.index(b"</html>", end)
    prefix = source[:start]
    sizes = b'icon_l="32" spacing="2"'
    if prefix.count(sizes) != 1:
        raise ValueError("Expected the rx5915 internal GUI sizes")
    # Destination, bookmark and map, plus streets or house numbers where available.
    prefix = prefix.replace(sizes, b'icon_l="40" spacing="1" background_color="#102d46" '
                                   b'background_color2="#006a70" text_color="#effdfd" '
                                   b'text_background="#102d46" flags_town="169" '
                                   b'on_map_click="menu(&quot;#Map Point&quot;)" '
                                   b'flags_street="170" flags_house_number="168"')
    secondary = source[end:close].replace(b"setting_maps()", b"pocket_maps()")
    secondary = secondary.replace(
        b"""<a href='#Settings Layouts'><img src='gui_display'><text>Layout</text></img></a>""",
        b"""<a href='#Lighting'><img src='gui_display'><text>Day/night</text></img></a>""")
    display = b"<a name='Settings Display'><text>Display</text>"
    if secondary.count(display) != 1:
        raise ValueError("Missing Display menu")
    language = b"<img src='gui_description' onclick='pocket_language()'><text>Language</text></img>"
    secondary = secondary.replace(display, display + language)
    secondary += b"""
            <a name='Lighting' class='tiles'><text>Day/night</text>
                <img src='gui_zoom_auto' onclick='navit.switch_layout_day_night("auto");back_to_map()'><text>Automatic</text></img>
                <img src='gui_display' onclick='navit.switch_layout_day_night("manual_day");back_to_map()'><text>Day</text></img>
                <img src='gui_map' onclick='navit.switch_layout_day_night("manual_night");back_to_map()'><text>Night</text></img>
            </a>"""
    places = b"""
                <img src='gui_search' onclick='town()'><text>Search</text></img>
                <img src='gui_nearby' onclick='nearby("named")'><text>Nearby</text></img>
                <img src='gui_bookmark' onclick='bookmarks()'><text>Favourites</text></img>
                <img src='gui_formerdests' onclick='formerdests()'><text>History</text></img>
                <img src='gui_coordinates' onclick='enter_coord()'><text>Coordinates</text></img>
                <img src='gui_map' onclick='back_to_map()'><text>Pick on map</text></img>
            </a>"""
    route = b"""
            <a name='Destination' class='tiles'><text>Destination</text>""" + places + b"""
            <a name='Add stop' class='tiles'><text>Add stop</text>""" + places + b"""
            <a name='Unmatched' class='tiles'><text>Route unavailable</text>
                <a href='#Destination'><img src='gui_search'><text>Destination</text></img></a>
                <img src='gui_stop' onclick='clear_route()'><text>Clear route</text></img>
            </a>
            <a name='Route' class='tiles'><text>Route</text>
                <a href='#Add stop'><img src='gui_nearby'><text>Add stop</text></img></a>
                <img src='gui_main' onclick='route_stops()'><text>Stops</text></img>
                <a href='#Travel'><img src='gui_travel'><text>Travel</text></img></a>
                <img src='gui_zoom_route' cond='navit.route.route_status&amp;48' onclick='preview_route()'><text>Preview</text></img>
                <img src='gui_satellite' onclick='gps_diagnostics()'><text>GPS</text></img>
                <img src='gui_stop' onclick='clear_route()'><text>Clear route</text></img>
            </a>"""
    secondary = re.sub(rb"<a name='Route'><text>Route</text>.*?</a>", route, secondary, flags=re.S)
    secondary = re.sub(rb"<img [^>]*onclick='abort_navigation[^>]*>.*?</img>", b"", secondary, flags=re.S)
    vehicle = b"<img src='gui_vehicle' onclick='setting_vehicle()'><text>Vehicle</text></img>"
    secondary = secondary.replace(vehicle, b"<img src='gui_position' onclick='gps_port()'><text>GPS settings</text></img>")
    rules = b"<img src='gui_rules' onclick='setting_rules()'><text>Rules</text></img>"
    if rules in secondary:
        secondary = secondary.replace(rules, b"<img src='gui_zoom_manual' onclick='zoom_controls()'><text>Zoom buttons</text></img>")
        secondary = secondary.replace(b"<img src='gui_town' onclick='town()'><text>Town</text></img>", rules)
    tools = TOOLS + vehicle if b"gps_port()" in secondary else TOOLS
    for page, links in [(b"Actions", ACTIONS), (b"Settings", SETTINGS), (b"Tools", tools)]:
        title = b"<a name='" + page + b"'><text>" + page + b"</text>"
        if secondary.count(title) != 1:
            raise ValueError("Missing menu " + page.decode())
        secondary = secondary.replace(title, title + links)
    for page in (b"Actions", b"Settings", b"Settings Display", b"Tools", b"Route"):
        anchor = b"<a name='" + page + b"'"
        secondary = secondary.replace(anchor + b">", anchor + b" class='tiles'>")
    secondary = secondary.replace(b"<text>Bookmarks</text>", b"<text>Favourites</text>")
    # Position already opens the tapped point. History is on the main page.
    secondary = re.sub(rb"<img [^>]*cond='click_coord_geo'[^>]*>.*?</img>", b"", secondary)
    secondary = secondary.replace(b"<img src='gui_formerdests' onclick='formerdests()'>"
                                  b"<text>Former\nDestinations</text></img>", b"")
    secondary = secondary.replace(b"<script>write(position_coord_geo)</script>",
                                  b"<text>Vehicle Position</text>")
    for command, icon in [(b"route_description", b"description"), (b"enter_coord", b"coordinates"),
                          (b"locale", b"coordinates"), (b"network_info", b"network"),
                          (b"waypoints", b"nearby")]:
        secondary = re.sub(rb"src='[^']+'(?= onclick='" + command + rb"\(\))",
                           b"src='gui_" + icon + b"'", secondary)
    # Keep 32 px icons on the denser secondary pages.
    secondary = re.sub(rb"<img (?![^>]*\bsize=)", b"<img size='s' ", secondary)
    return prefix + MAIN + secondary + DATA_LICENCES + source[close:]
