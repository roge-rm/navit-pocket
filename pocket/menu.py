"""Navit Pocket's six main menu buttons."""
import re


MAIN = b"""<a name='Main Menu' class='tiles'><text>Main menu</text>
                <img src='gui_town' onclick='town()'><text>Search</text></img>
                <img src='gui_bookmark' onclick='bookmarks()'><text>Bookmarks</text></img>
                <img src='gui_formerdests' onclick='formerdests()'><text>History</text></img>
                <a href='#Nearby'><img src='gui_search'><text>Nearby</text></img></a>
                <a href='#Route'><img src='gui_zoom_route'><text>Route</text></img></a>
                <a href='#Settings'><img src='gui_settings'><text>Settings</text></img></a>
            </a>
            <a name='Nearby' class='tiles'><text>Nearby</text>
                <img src='fuel' onclick='nearby("fuel")'><text>Fuel</text></img>
                <img src='charging_station' onclick='nearby("charging_station")'><text>Charging</text></img>
                <img src='restaurant' onclick='nearby("restaurant")'><text>Food</text></img>
                <img src='shopping' onclick='nearby("shopping")'><text>Shops</text></img>
                <img src='hotel' onclick='nearby("hotel")'><text>Lodging</text></img>
                <img src='hospital' onclick='nearby("hospital")'><text>Services</text></img>
            </a>
            """

ACTIONS = b"""
                <img src='gui_map' onclick='position(click_coord_geo?click_coord_geo:navit.center,_("Map Point"),8|16|32|64|256)'><text>Position</text></img>"""

SETTINGS = b"""
                <a href='#Actions'><img src='gui_actions'><text>Actions</text></img></a>
                <a href='#Tools'><img src='gui_tools'><text>Tools</text></img></a>"""

TOOLS = b"""
                <img cond='flags&amp;2' src='gui_map' onclick='back_to_map()'><text>Show
Map</text></img>
                <img src='gui_about' onclick='about()'><text>About</text></img>
                <a href='#Data licences'><img size='s' src='gui_about'><text>Data licences</text></img></a>
                <img src='gui_quit' onclick='quit()'><text>Quit</text></img>"""


DATA_LICENCES = b"""
            <a name='Data licences'><text>Data licences</text>
                <div orientation='vertical' gravity='center'>
                    <div>OpenStreetMap contributors</div>
                    <div>Open Database License 1.0</div>
                    <div>openstreetmap.org/copyright</div>
                </div>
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
    prefix = prefix.replace(sizes, b'icon_l="40" spacing="1" flags_town="169" '
                                   b'flags_street="170" flags_house_number="168"')
    secondary = source[end:close]
    for page, links in [(b"Actions", ACTIONS), (b"Settings", SETTINGS), (b"Tools", TOOLS)]:
        title = b"<a name='" + page + b"'><text>" + page + b"</text>"
        if secondary.count(title) != 1:
            raise ValueError("Missing menu " + page.decode())
        secondary = secondary.replace(title, title + links)
    # Keep 32 px icons on the denser secondary pages.
    secondary = re.sub(rb"<img (?![^>]*\bsize=)", b"<img size='s' ", secondary)
    return prefix + MAIN + secondary + DATA_LICENCES + source[close:]
