package ws.hunke.navitpocket.mapbuilder;

import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.Comparator;
import java.util.zip.ZipEntry;
import java.util.zip.ZipOutputStream;

import static java.nio.charset.StandardCharsets.UTF_8;

public class MapDownloadsTest {
    private static String hash(byte[] data) throws IOException {
        return FilesSupport.hash(new ByteArrayInputStream(data), "SHA-256");
    }

    private static byte[] pack(boolean extra) throws IOException {
        var data = new ByteArrayOutputStream();
        try (var zip = new ZipOutputStream(data)) {
            zip.putNextEntry(new ZipEntry("maps/map.bin"));
            zip.write(42);
            zip.putNextEntry(new ZipEntry("maps/LICENCE.txt"));
            zip.write(65);
            zip.putNextEntry(new ZipEntry("maps/manifest.json"));
            zip.write(("""
                {"map":{"filename":"map.bin","bytes":1,"sha256":"%s"}}
                """).formatted(hash(new byte[]{42})).getBytes(UTF_8));
            if (extra) zip.putNextEntry(new ZipEntry("../navit.exe"));
        }
        return data.toByteArray();
    }

    private static String catalogue(byte[] archive) throws IOException {
        return """
            [{"format":"navit-binfile","region":"us/example","filename":"navit-map-example-2026-01-01.zip",
            "country":"US","name":"Example","latitude":42,"longitude":-120,"date":"2026-01-01",
            "bytes":%d,"installed_mib":1,"sha256":"%s","map_sha256":"%s"}]
            """.formatted(archive.length, hash(archive), hash(new byte[]{42}));
    }

    private static void check(Path root, String json, byte[] data, boolean valid) throws Exception {
        Path work = Files.createTempDirectory(root, "pack");
        try {
            var region = MapDownloads.parse(json.getBytes(UTF_8)).getFirst();
            var maps = MapDownloads.unpack(region, work, message -> {}, new ByteArrayInputStream(data));
            if (!valid || Files.size(maps.resolve("map.bin")) != 1 || !Files.exists(maps.resolve("LICENCE.txt")))
                throw new AssertionError();
        } catch (IOException e) {
            if (valid) throw e;
        } finally {
            FilesSupport.deleteTree(work);
        }
    }

    public static void main(String[] args) throws Exception {
        Path root = Path.of(args[0]);
        byte[] archive = pack(false);
        String json = catalogue(archive);
        check(root, json, archive, true);
        check(root, json.replace("navit-map-", "../"), archive, false);
        check(root, json.replace(hash(new byte[]{42}), "1".repeat(64)), archive, false);
        check(root, json, new byte[archive.length], false);
        check(root, json, new byte[archive.length + 1], false);
        byte[] extra = pack(true);
        check(root, catalogue(extra), extra, false);
        Thread.currentThread().interrupt();
        try {
            check(root, json, archive, true);
            throw new AssertionError();
        } catch (InterruptedException expected) {
            Thread.interrupted();
        }
        System.out.println("Map download checks passed");
        if (args.length > 1 && args[1].equals("--live")) {
            var regions = MapDownloads.catalogue();
            var small = regions.stream().min(Comparator.comparingLong(MapDownloads.Region::bytes)).orElseThrow();
            if (small.bytes() > 20000000) throw new IOException("No small sample available");
            System.out.println(regions.size() + " regions, testing " + small);
            MapDownloads.download(small, root, System.out::println);
        }
    }
}
