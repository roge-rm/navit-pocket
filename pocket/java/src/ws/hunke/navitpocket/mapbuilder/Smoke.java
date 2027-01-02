package ws.hunke.navitpocket.mapbuilder;

import java.io.IOException;
import java.io.RandomAccessFile;
import java.nio.file.Files;
import java.nio.file.Path;

final class Smoke {
    private Smoke() {}

    static void main(String[] args) throws Exception {
        if (args.length != 2) throw new IllegalArgumentException("Specify kit and work directories");
        Path kit = Path.of(args[0]).toAbsolutePath();
        Path work = Files.createDirectories(Path.of(args[1])).toAbsolutePath();
        var builder = new MapBuild(kit, work.resolve("cache"), work.resolve("scratch"));
        var region = builder.regions(true).stream().filter(entry -> entry.id().equals("monaco"))
                .findFirst().orElseThrow(() -> new IOException("Monaco is missing from the catalogue"));
        Path mapFolder = work.resolve("Map output");
        Path map = builder.buildRegion(region, mapFolder, "car-with-more-detail", null, null, System.out::println);
        checkSearchIndex(map);
        var exporter = new InstallExport(kit);
        Path install = exporter.exportInstall(mapFolder, work.resolve("SD folder"), true, false, 192, 0)
                .resolve("navit");
        same(map, install.resolve("maps/map.bin"));
        same(kit.resolve("runtime/navit-sd.exe"), install.resolve("navit.exe"));
        same(kit.resolve("runtime/navit.exe"), install.resolve("navit-core.exe"));

        exporter.exportInstall(mapFolder, work.resolve("SD card.img"), true, true, 192, 0);
        readImage(kit, work, "SD card.img", "::/navit/maps/map.bin", "readback.bin");
        same(map, work.resolve("readback.bin"));

        Path internal = exporter.exportInstall(mapFolder, work.resolve("File Store"), false, false, 192, 192);
        same(map, internal.resolve("navit/maps/map.bin"));
        same(kit.resolve("runtime/navit.exe"), internal.resolve("navit/navit.exe"));

        Path manifest = mapFolder.resolve("manifest.json");
        String updaterFilename = "\"filename\": \"map.bin\"";
        String mapManifest = Files.readString(manifest);
        Files.writeString(manifest, mapManifest.replace(updaterFilename, "\"filename\":\"map.bin\""));
        exporter.exportUpdate(mapFolder, work.resolve("Update card.img"), true, 192);
        readImage(kit, work, "Update card.img", "::/navit-update/map.bin", "update-readback.bin");
        same(map, work.resolve("update-readback.bin"));
        readImage(kit, work, "Update card.img", "::/navit-update/manifest.json", "update-manifest.json");
        Path updateManifest = work.resolve("update-manifest.json");
        if (!Files.readString(updateManifest).contains(updaterFilename)
                || !Json.read(manifest).equals(Json.read(updateManifest))) {
            throw new IOException("Update card manifest does not match the map or the Windows Mobile format");
        }

        Path saved = Files.createDirectory(install.resolve("data")).resolve("destination.txt");
        Files.writeString(saved, "Saved destination\n");
        same(map, exporter.updateSd(mapFolder, install));
        same(map, install.resolve("maps/map.bin.previous"));
        if (!Files.readString(saved).equals("Saved destination\n")) {
            throw new IOException("The map update changed saved destinations");
        }
        System.out.println("Monaco conversion, folder exports, FAT16 readback and map updates passed");
    }

    private static void checkSearchIndex(Path map) throws IOException {
        try (var file = new RandomAccessFile(map.toFile(), "r")) {
            long end = file.length();
            file.seek(end - 22);
            if (file.readInt() != 0x504b0506) throw new IOException("Missing map directory");
            file.seek(end - 98);
            long directory;
            if (file.readInt() == 0x504b0606) {
                file.seek(end - 50);
                directory = Long.reverseBytes(file.readLong());
            } else {
                file.seek(end - 6);
                directory = Integer.toUnsignedLong(Integer.reverseBytes(file.readInt()));
            }
            file.seek(directory - 16);
            if (file.readInt() != 0x4e505331) throw new IOException("Missing NPS1 search index");
            long size = Integer.toUnsignedLong(Integer.reverseBytes(file.readInt()));
            long records = Integer.toUnsignedLong(Integer.reverseBytes(file.readInt()));
            long pages = Integer.toUnsignedLong(Integer.reverseBytes(file.readInt()));
            if (pages == 0 || records == 0 || size > directory || size != records + 16 * (pages + 1))
                throw new IOException("Invalid search index size");
            System.out.println("Verified search index with " + pages + " pages");
        }
    }

    private static void same(Path first, Path second) throws IOException {
        if (Files.mismatch(first, second) != -1) throw new IOException("Readback differs: " + second);
    }

    private static void readImage(Path kit, Path work, String image, String source, String destination)
            throws IOException, InterruptedException {
        Path mcopy = kit.resolve("tools").resolve(FilesSupport.windows() ? "mcopy.exe" : "mcopy");
        Process process = new ProcessBuilder(mcopy.toString(), "-i", image + "@@65536", source, destination)
                .directory(work.toFile()).inheritIO().start();
        if (process.waitFor() != 0) throw new IOException("Could not read " + source + " from " + image);
    }
}
