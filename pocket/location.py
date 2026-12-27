"""Calgary International Airport (YYC) for Frond and the initial map before the first fix."""
LAT = "51.131393"
LON = "-114.01055"
GPS = f"manual {LAT},{LON}"


def centre(source):
    old = b'center="-114.0631 51.0443"'
    if source.count(old) != 1:
        raise ValueError("Expected the Calgary trial centre")
    return source.replace(old, f'center="{LON} {LAT}"'.encode())
