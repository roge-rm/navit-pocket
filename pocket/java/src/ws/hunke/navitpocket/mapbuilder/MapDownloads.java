package ws.hunke.navitpocket.mapbuilder;

import java.io.IOException;
import java.io.InputStream;
import java.math.BigDecimal;
import java.net.HttpURLConnection;
import java.net.URI;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.StandardOpenOption;
import java.time.LocalDate;
import java.time.format.DateTimeParseException;
import java.util.ArrayList;
import java.util.Comparator;
import java.util.HashSet;
import java.util.HexFormat;
import java.util.List;
import java.util.Map;
import java.util.zip.ZipFile;

final class MapDownloads {
    private static final String BASE = "https://github.com/roge-rm/navit-pocket-maps/releases/latest/download/";
    private static final int MIB = 1024 * 1024;
    private static final List<String> FILES = List.of("map.bin", "manifest.json", "LICENCE.txt");

    record Region(String name, String id, String filename, long bytes, int installedMiB,
                  String date, String country, double latitude, double longitude, String sha256, String mapHash) {
        @Override public String toString() { return name; }
    }

    private MapDownloads() {}

    private static InputStream open(String filename) throws IOException {
        var connection = (HttpURLConnection) URI.create(BASE + filename).toURL().openConnection();
        connection.setConnectTimeout(15000);
        connection.setReadTimeout(30000);
        connection.setRequestProperty("User-Agent", "Navit Pocket Map Builder");
        if (connection.getResponseCode() != 200) {
            int status = connection.getResponseCode();
            connection.disconnect();
            throw new IOException("Could not download " + filename + " (HTTP " + status + ")");
        }
        return connection.getInputStream();
    }

    static List<Region> catalogue() throws IOException {
        try (var stream = open("catalogue.json")) {
            return parse(stream.readNBytes(MIB + 1));
        }
    }

    static List<Region> parse(byte[] data) throws IOException {
        if (data.length > MIB || !(Json.parse(data) instanceof List<?> rows) || rows.isEmpty())
            throw new IOException("Invalid map catalogue");
        var regions = new ArrayList<Region>();
        var names = new HashSet<String>();
        var ids = new HashSet<String>();
        for (Object item : rows) {
            var row = Json.object(item);
            String name = text(row, "name", "[^<>\\p{Cntrl}]{1,100}");
            String id = text(row, "region", "[a-z0-9-]+(/[a-z0-9-]+)*");
            String date = text(row, "date", "[0-9]{4}-[0-9]{2}-[0-9]{2}");
            String file = "navit-map-" + id.substring(id.lastIndexOf('/') + 1) + "-" + date + ".zip";
            try {
                LocalDate.parse(date);
                int bytes = number(row, "bytes").intValueExact();
                int size = number(row, "installed_mib").intValueExact();
                double lat = number(row, "latitude").doubleValue();
                double lon = number(row, "longitude").doubleValue();
                if (!file.equals(row.get("filename")) || !names.add(file) || !ids.add(id)
                        || !"navit-binfile".equals(row.get("format")) || bytes <= 0 || size < 1 || size > 2048
                        || Math.abs(lat) > 90 || Math.abs(lon) > 180)
                    throw new IOException("Invalid map entry for " + name);
                regions.add(new Region(name, id, file, bytes, size, date, text(row, "country", "[A-Z]{2}"),
                        lat, lon, text(row, "sha256", "[0-9a-f]{64}"), text(row, "map_sha256", "[0-9a-f]{64}")));
            } catch (ArithmeticException | DateTimeParseException e) {
                throw new IOException("Invalid map size or date for " + name, e);
            }
        }
        regions.sort(Comparator.comparing(Region::name));
        return List.copyOf(regions);
    }

    private static String text(Map<String, Object> row, String key, String pattern) throws IOException {
        if (row.get(key) instanceof String s && !s.isBlank() && s.length() <= 128 && s.matches(pattern)) return s;
        throw new IOException("Invalid map catalogue field " + key);
    }

    private static BigDecimal number(Map<String, Object> row, String key) throws IOException {
        if (row.get(key) instanceof BigDecimal n) return n;
        throw new IOException("Missing map number " + key);
    }

    static Path download(Region region, Path work, MapBuild.Progress progress) throws IOException, InterruptedException {
        if (region.bytes + (long) region.installedMiB * MIB > Files.getFileStore(work).getUsableSpace())
            throw new IOException("There is not enough space to download and unpack " + region.name);
        try (var stream = open(region.filename)) {
            return unpack(region, work, progress, stream);
        }
    }

    static Path unpack(Region region, Path work, MapBuild.Progress progress, InputStream stream)
            throws IOException, InterruptedException {
        Path archive = work.resolve("download.zip");
        progress.transfer(0, region.bytes);
        copy(stream, archive, region.bytes, region.sha256, progress);
        progress.accept("Checking and unpacking " + region.name);
        Path maps = Files.createDirectory(work.resolve("maps"));
        try (var zip = new ZipFile(archive.toFile())) {
            if (zip.size() != FILES.size()) throw new IOException("Unexpected map ZIP contents");
            long remaining = (long) region.installedMiB * MIB;
            for (String name : FILES) {
                var entry = zip.getEntry("maps/" + name);
                boolean map = name.equals("map.bin");
                if (entry == null || entry.isDirectory() || entry.getSize() <= 0 || entry.getSize() > remaining
                        || entry.getSize() > (map ? MapBuild.MAX_MAP_BYTES : MIB))
                    throw new IOException("Missing or invalid map ZIP entry " + name);
                remaining -= entry.getSize();
                try (var input = zip.getInputStream(entry)) {
                    copy(input, maps.resolve(name), entry.getSize(), map ? region.mapHash : null, null);
                }
            }
        }
        Files.delete(archive);
        var info = Json.object(Json.read(maps.resolve("manifest.json")).get("map"));
        if (!region.mapHash.equals(info.get("sha256")) || !"map.bin".equals(info.get("filename"))
                || number(info, "bytes").compareTo(BigDecimal.valueOf(Files.size(maps.resolve("map.bin")))) != 0)
            throw new IOException("The map does not match its manifest");
        return maps;
    }

    private static void copy(InputStream input, Path output, long size, String hash, MapBuild.Progress progress)
            throws IOException, InterruptedException {
        var digest = FilesSupport.digest("SHA-256");
        long total = 0;
        try (var out = Files.newOutputStream(output, StandardOpenOption.CREATE_NEW)) {
            byte[] block = new byte[MIB];
            while (true) {
                if (Thread.currentThread().isInterrupted()) throw new InterruptedException();
                int count = input.read(block);
                if (count < 0) break;
                total += count;
                if (total > size) throw new IOException("The map download is larger than expected");
                out.write(block, 0, count);
                digest.update(block, 0, count);
                if (progress != null) progress.transfer(total, size);
            }
        }
        if (total != size || hash != null && !hash.equals(HexFormat.of().formatHex(digest.digest())))
            throw new IOException("The map download is incomplete or damaged");
    }
}
