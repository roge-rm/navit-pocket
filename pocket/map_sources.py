"""Browse public Geofabrik extracts and reuse verified downloads."""

from dataclasses import dataclass
from datetime import date, timezone
from email.utils import parsedate_to_datetime
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
from tempfile import TemporaryDirectory
from typing import Callable
from urllib.parse import urlsplit
from urllib.request import HTTPRedirectHandler, Request, build_opener


HOST = "download.geofabrik.de"
CATALOGUE_URL = f"https://{HOST}/index-v1-nogeom.json"
CATALOGUE_LIMIT = 8 * 1024 * 1024
BLOCK_SIZE = 1024 * 1024


@dataclass(frozen=True)
class Region:
    id: str
    name: str
    label: str
    url: str


@dataclass(frozen=True)
class SourceInfo:
    size: int | None
    date: date
    checksum: str
    url: str | None = None


def _check_url(url: str) -> None:
    parsed = urlsplit(url)
    if parsed.scheme != "https" or parsed.netloc != HOST or parsed.query or parsed.fragment:
        raise ValueError("Expected a public HTTPS Geofabrik link")


class _GeofabrikRedirect(HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        _check_url(newurl)
        redirected = super().redirect_request(req, fp, code, msg, headers, newurl)
        if redirected and req.get_method() == "HEAD":
            redirected.method = "HEAD"
        return redirected


def _open(url: str, method: str = "GET"):
    _check_url(url)
    request = Request(url, method=method, headers={"User-Agent": "Navit Pocket Map Builder"})
    return build_opener(_GeofabrikRedirect()).open(request, timeout=30)


def _read_metadata(response, limit: int) -> bytes:
    data = response.read(limit + 1)
    if len(data) > limit:
        raise ValueError("Geofabrik returned more metadata than expected")
    return data


def _catalogue(data: bytes) -> list[Region]:
    index = json.loads(data)
    if not isinstance(index, dict) or not isinstance(index.get("features"), list):
        raise ValueError("Geofabrik catalogue has no region list")
    names = {}
    links = {}
    for feature in index["features"]:
        if not isinstance(feature, dict) or not isinstance(feature.get("properties"), dict):
            continue
        props = feature["properties"]
        region_id, name, parent = props.get("id"), props.get("name"), props.get("parent")
        if not isinstance(region_id, str) or not region_id or not isinstance(name, str) or not name:
            continue
        names[region_id] = name, parent if isinstance(parent, str) else None
        urls = props.get("urls")
        url = urls.get("pbf") if isinstance(urls, dict) else None
        if isinstance(url, str) and url.endswith(".osm.pbf"):
            try:
                _check_url(url)
            except ValueError:
                continue
            links[region_id] = url

    results = []
    for region_id, url in links.items():
        name, parent = names[region_id]
        parts = [name]
        seen = {region_id}
        while parent in names and parent not in seen:
            seen.add(parent)
            title, parent = names[parent]
            parts.append(title)
        results.append(Region(region_id, name, " / ".join(reversed(parts)), url))
    if not results:
        raise ValueError("Geofabrik catalogue has no downloadable regions")
    return sorted(results, key=lambda region: (region.label.casefold(), region.id))


def load_catalogue(cache_dir: Path, refresh: bool = False) -> list[Region]:
    """Load the cached catalogue or replace it after validating a fresh copy."""
    target = cache_dir / "geofabrik-catalogue.json"
    if not refresh:
        try:
            with target.open("rb") as response:
                return _catalogue(_read_metadata(response, CATALOGUE_LIMIT))
        except (FileNotFoundError, ValueError):
            pass

    with _open(CATALOGUE_URL) as response:
        data = _read_metadata(response, CATALOGUE_LIMIT)
    regions = _catalogue(data)
    cache_dir.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(prefix=".catalogue-", dir=cache_dir) as pending:
        incoming = Path(pending) / target.name
        incoming.write_bytes(data)
        incoming.replace(target)
    return regions


def _length(headers) -> int | None:
    size = headers.get("Content-Length")
    if size is None:
        return None
    if not re.fullmatch(r"[0-9]+", size) or int(size) <= 0:
        raise ValueError("Geofabrik returned an invalid extract size")
    return int(size)


def inspect_source(region: Region) -> SourceInfo:
    """Read the publisher's date, download size and consistency checksum."""
    with _open(region.url, "HEAD") as response:
        url = response.geturl()
        size = _length(response.headers)
        try:
            modified = parsedate_to_datetime(response.headers.get("Last-Modified", ""))
            if modified.tzinfo is not None:
                modified = modified.astimezone(timezone.utc)
        except (ValueError, TypeError, OverflowError) as exc:
            raise ValueError("Geofabrik did not provide a valid extract date. Try refreshing.") from exc

    with _open(url + ".md5") as response:
        match = re.match(rb"\s*([0-9a-fA-F]{32})(?:\s|$)", _read_metadata(response, 4096))
    if not match:
        raise ValueError("Geofabrik did not provide a valid extract checksum")
    return SourceInfo(size, modified.date(), match[1].decode("ascii").lower(), url)


def _checksum(path: Path) -> str:
    digest = hashlib.md5(usedforsecurity=False)
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(BLOCK_SIZE), b""):
            digest.update(block)
    return digest.hexdigest()


def _cached_size(target: Path, info: SourceInfo) -> int | None:
    try:
        size = target.stat().st_size
        if size and (info.size is None or size == info.size) and _checksum(target) == info.checksum:
            return size
    except FileNotFoundError:
        pass
    return None


def fetch_source(region: Region, info: SourceInfo, cache_dir: Path,
                 progress: Callable[[int, int | None], None] | None = None) -> Path:
    """Reuse a matching extract or download and publish a verified copy."""
    url = info.url or region.url
    _check_url(url)
    name = Path(urlsplit(url).path).name
    if not name.endswith(".osm.pbf") or not re.fullmatch("[0-9a-f]{32}", info.checksum):
        raise ValueError("Invalid Geofabrik extract metadata")
    target = cache_dir / "extracts" / info.checksum / name
    size = _cached_size(target, info)
    if size is not None:
        if progress:
            progress(size, size)
        return target

    target.parent.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(prefix=".download-", dir=target.parent) as pending:
        incoming = Path(pending) / target.name
        with _open(url) as response, incoming.open("xb") as stream:
            length = _length(response.headers)
            if length is not None and info.size is not None and length != info.size:
                raise ValueError("The Geofabrik extract changed. Refresh and try again.")
            expected = info.size if info.size is not None else length
            if expected is not None and expected > shutil.disk_usage(target.parent).free:
                raise ValueError("There is not enough space in the extract cache")
            received = 0
            digest = hashlib.md5(usedforsecurity=False)
            for block in iter(lambda: response.read(BLOCK_SIZE), b""):
                received += len(block)
                if expected is not None and received > expected:
                    raise ValueError("The download is larger than expected. Refresh and try again.")
                stream.write(block)
                digest.update(block)
                if progress:
                    progress(received, expected)
        if not received or (expected is not None and received != expected):
            raise ValueError("The download is incomplete. Try downloading again.")
        if digest.hexdigest() != info.checksum:
            raise ValueError("The download did not match Geofabrik's checksum. Refresh and try again.")
        try:
            os.link(incoming, target)
        except OSError:
            # Another builder may already be converting this exact cache entry.
            if _cached_size(target, info) is None:
                incoming.replace(target)
    return target
