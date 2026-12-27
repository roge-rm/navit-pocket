package ws.hunke.navitpocket.mapbuilder;

import java.io.IOException;
import java.io.InputStream;
import java.net.HttpURLConnection;
import java.net.URI;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.StandardCopyOption;
import java.time.Instant;
import java.time.LocalDate;
import java.time.ZoneOffset;
import java.util.ArrayList;
import java.util.Collections;
import java.util.Comparator;
import java.util.HashSet;
import java.util.HexFormat;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.function.Consumer;
import java.util.regex.Pattern;

final class Geofabrik {
    private static final String HOST = "download.geofabrik.de";
    private static final URI CATALOGUE = URI.create("https://" + HOST + "/index-v1-nogeom.json");
    private static final int CATALOGUE_LIMIT = 8 * 1024 * 1024;
    private static final Pattern CHECKSUM = Pattern.compile("^\\s*([0-9a-fA-F]{32})(?:\\s|$)");
    private final Path cache;

    Geofabrik(Path cache) {
        this.cache = cache;
    }

    List<MapBuild.Region> regions(boolean refresh) throws IOException {
        Path target = cache.resolve("geofabrik-catalogue.json");
        if (!refresh && Files.isRegularFile(target)) {
            try {
                return parseCatalogue(Json.read(target));
            } catch (IOException ignored) {
                // Fetch the catalogue again if the cache is incomplete.
            }
        }
        byte[] data = read(CATALOGUE, CATALOGUE_LIMIT);
        List<MapBuild.Region> regions = parseCatalogue(Json.read(data));
        Files.createDirectories(cache);
        Path pending = Files.createTempFile(cache, ".catalogue-", ".json");
        try {
            Files.write(pending, data);
            Files.move(pending, target, StandardCopyOption.REPLACE_EXISTING);
        } finally {
            Files.deleteIfExists(pending);
        }
        return regions;
    }

    private static List<MapBuild.Region> parseCatalogue(Map<String, Object> data) throws IOException {
        if (!(data.get("features") instanceof List<?> features)) {
            throw new IOException("Geofabrik catalogue has no region list");
        }
        record Entry(String name, String parent, URI uri) {}
        Map<String, Entry> entries = new LinkedHashMap<>();
        for (Object feature : features) {
            if (!(feature instanceof Map<?, ?> item) || !(item.get("properties") instanceof Map<?, ?> props)
                    || !(props.get("id") instanceof String id) || id.isBlank()
                    || !(props.get("name") instanceof String name) || name.isBlank()) {
                continue;
            }
            String parent = props.get("parent") instanceof String idOfParent ? idOfParent : null;
            URI uri = null;
            if (props.get("urls") instanceof Map<?, ?> urls
                    && urls.get("pbf") instanceof String link && link.endsWith(".osm.pbf")) {
                try {
                    uri = checked(URI.create(link));
                } catch (IllegalArgumentException | IOException ignored) {
                    // Skip links outside the public Geofabrik catalogue.
                }
            }
            entries.put(id, new Entry(name, parent, uri));
        }
        List<MapBuild.Region> regions = new ArrayList<>();
        for (var item : entries.entrySet()) {
            Entry entry = item.getValue();
            if (entry.uri() == null) continue;
            List<String> names = new ArrayList<>();
            var seen = new HashSet<String>();
            for (String id = item.getKey(); entries.containsKey(id) && seen.add(id); id = entries.get(id).parent()) {
                names.add(entries.get(id).name());
            }
            Collections.reverse(names);
            regions.add(new MapBuild.Region(item.getKey(), String.join(" / ", names), entry.uri()));
        }
        if (regions.isEmpty()) throw new IOException("Geofabrik catalogue has no downloadable regions");
        regions.sort(Comparator.comparing((MapBuild.Region region) -> region.label().toLowerCase(Locale.ROOT))
                .thenComparing(MapBuild.Region::id));
        return List.copyOf(regions);
    }

    MapBuild.SourceInfo inspect(MapBuild.Region region) throws IOException {
        HttpURLConnection response = open(region.url(), "HEAD");
        long size;
        LocalDate date;
        URI uri;
        try {
            size = length(response);
            long modified = response.getLastModified();
            if (modified <= 0) throw new IOException("Geofabrik did not provide a valid extract date");
            date = Instant.ofEpochMilli(modified).atOffset(ZoneOffset.UTC).toLocalDate();
            uri = URI.create(response.getURL().toExternalForm());
        } finally {
            response.disconnect();
        }
        var match = CHECKSUM.matcher(new String(read(URI.create(uri + ".md5"), 4096), StandardCharsets.US_ASCII));
        if (!match.find()) throw new IOException("Geofabrik did not provide a valid extract checksum");
        return new MapBuild.SourceInfo(size, date, match.group(1).toLowerCase(Locale.ROOT), uri);
    }

    Path fetch(MapBuild.SourceInfo info, Consumer<String> progress) throws IOException, InterruptedException {
        URI uri = checked(info.url());
        String name = uri.getPath().substring(uri.getPath().lastIndexOf('/') + 1);
        if (!name.matches("[A-Za-z0-9._-]+\\.osm\\.pbf") || !info.checksum().matches("[0-9a-f]{32}")) {
            throw new IOException("Invalid Geofabrik extract metadata");
        }
        Path directory = cache.resolve("extracts").resolve(info.checksum());
        Path target = directory.resolve(name);
        if (Files.isRegularFile(target) && validSize(Files.size(target), info.size())) {
            try (InputStream stream = Files.newInputStream(target)) {
                if (FilesSupport.hash(stream, "MD5").equals(info.checksum())) {
                    progress.accept("Using verified download");
                    return target;
                }
            }
        }
        Files.createDirectories(directory);
        Path pending = Files.createTempFile(directory, ".download-", ".part");
        try {
            download(info, uri, pending, progress);
            Files.move(pending, target, StandardCopyOption.REPLACE_EXISTING);
        } finally {
            Files.deleteIfExists(pending);
        }
        return target;
    }

    private static void download(MapBuild.SourceInfo info, URI uri, Path pending, Consumer<String> progress)
            throws IOException, InterruptedException {
        HttpURLConnection response = open(uri, "GET");
        try {
            long size = length(response);
            if (size > 0 && info.size() > 0 && size != info.size()) {
                throw new IOException("The Geofabrik extract changed. Refresh and try again.");
            }
            long expected = info.size() > 0 ? info.size() : size;
            if (expected > Files.getFileStore(pending).getUsableSpace()) {
                throw new IOException("There is not enough space in the extract cache");
            }
            var digest = FilesSupport.digest("MD5");
            long received = 0;
            long reported = -1;
            try (InputStream input = response.getInputStream(); var output = Files.newOutputStream(pending)) {
                byte[] block = new byte[1024 * 1024];
                for (int count; (count = input.read(block)) != -1; ) {
                    if (Thread.currentThread().isInterrupted()) throw new InterruptedException();
                    received += count;
                    if (expected > 0 && received > expected) {
                        throw new IOException("The download is larger than expected. Refresh and try again.");
                    }
                    output.write(block, 0, count);
                    digest.update(block, 0, count);
                    long megabytes = received / (1024 * 1024);
                    if (megabytes != reported) {
                        progress.accept(expected > 0
                                ? "Downloading " + Math.round(100.0 * received / expected) + "%"
                                : "Downloaded " + megabytes + " MiB");
                        reported = megabytes;
                    }
                }
            }
            if (!validSize(received, expected)) throw new IOException("The download is incomplete");
            if (!HexFormat.of().formatHex(digest.digest()).equals(info.checksum())) {
                throw new IOException("The download did not match Geofabrik's checksum. Refresh and try again.");
            }
        } finally {
            response.disconnect();
        }
    }

    private static boolean validSize(long received, long expected) {
        return received > 0 && (expected == -1 || received == expected);
    }

    private static long length(HttpURLConnection response) throws IOException {
        String value = response.getHeaderField("Content-Length");
        if (value == null) return -1;
        long length = response.getContentLengthLong();
        if (length <= 0) throw new IOException("Geofabrik returned an invalid extract size");
        return length;
    }

    private static byte[] read(URI uri, int limit) throws IOException {
        HttpURLConnection response = open(uri, "GET");
        try (InputStream input = response.getInputStream()) {
            byte[] bytes = input.readNBytes(limit + 1);
            if (bytes.length > limit) throw new IOException("Geofabrik returned more metadata than expected");
            return bytes;
        } finally {
            response.disconnect();
        }
    }

    private static URI checked(URI uri) throws IOException {
        if (!"https".equals(uri.getScheme()) || !HOST.equals(uri.getRawAuthority())
                || uri.getRawQuery() != null || uri.getRawFragment() != null || uri.getPath() == null) {
            throw new IOException("Expected a public HTTPS Geofabrik link");
        }
        return uri;
    }

    private static HttpURLConnection open(URI uri, String method) throws IOException {
        for (int redirects = 0; redirects <= 5; redirects++) {
            var connection = (HttpURLConnection) checked(uri).toURL().openConnection();
            connection.setInstanceFollowRedirects(false);
            connection.setConnectTimeout(30_000);
            connection.setReadTimeout(30_000);
            connection.setRequestMethod(method);
            connection.setRequestProperty("User-Agent", "Navit Pocket Map Builder");
            boolean ok = false;
            try {
                int status = connection.getResponseCode();
                if (status == HttpURLConnection.HTTP_OK) {
                    ok = true;
                    return connection;
                }
                String location = connection.getHeaderField("Location");
                if (status < 300 || status >= 400 || location == null) {
                    throw new IOException("Geofabrik returned HTTP " + status);
                }
                try {
                    uri = uri.resolve(location);
                } catch (IllegalArgumentException error) {
                    throw new IOException("Geofabrik redirected to an invalid link", error);
                }
            } finally {
                if (!ok) connection.disconnect();
            }
        }
        throw new IOException("Geofabrik redirected too many times");
    }
}
