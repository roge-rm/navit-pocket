package ws.hunke.navitpocket.mapbuilder;

import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.zip.ZipEntry;
import java.util.zip.ZipOutputStream;

public class QuickInstallTest {
    private interface Action { void run() throws IOException; }

    private static void reject(Action action) {
        try {
            action.run();
            throw new AssertionError("Unexpected success");
        } catch (IOException expected) {
            // Expected rejection.
        }
    }

    public static void main(String[] args) throws IOException {
        Path kit = Path.of(args[0]).toRealPath();
        Path work = Files.createTempDirectory(Path.of(args[1]), "install-");
        try {
            test(kit, work);
        } finally {
            FilesSupport.deleteTree(work);
        }
        System.out.println("Quick install, region, map and app updates passed");
    }

    private static void test(Path kit, Path work) throws IOException {
        var exporter = new InstallExport(kit);
        Path folder = Files.createDirectory(work.resolve("map"));
        Path map = folder.resolve("map.bin");
        try (var zip = new ZipOutputStream(Files.newOutputStream(map))) {
            zip.putNextEntry(new ZipEntry("index"));
            zip.write(42);
        }
        String recipe = """
                {"source":{"region_id":"example"},"map":{"filename":"map.bin","bytes":%d,"sha256":"%s"}}
                """.formatted(Files.size(map), FilesSupport.sha256(map));
        Path manifest = folder.resolve("manifest.json");
        Files.writeString(manifest, "{}");
        reject(() -> exporter.quickInstall(work, folder, 10, 60));
        assert Files.notExists(work.resolve("navit"));
        Files.writeString(manifest, recipe);
        Path licence = Files.writeString(folder.resolve("LICENCE.txt"), "First");
        Path install = exporter.quickInstall(work, folder, 10, 60);
        reject(() -> exporter.quickInstall(work, folder, 11, 61));
        assert Files.mismatch(licence, install.resolve("maps/LICENCE.txt")) == -1;
        Path config = install.resolve("navit.xml");
        String original = Files.readString(config);
        assert original.contains("center=\"10.0000000 60.0000000\"");
        Path extra = exporter.addRegion(install, folder, "New Region");
        assert Files.mismatch(map, extra.resolve("map.bin")) == -1;
        reject(() -> exporter.addRegion(install, folder, "new region"));
        reject(() -> exporter.addRegion(install, folder, "../outside"));
        Files.writeString(licence, "Second");
        exporter.updateSd(folder, install);
        assert Files.mismatch(licence, install.resolve("maps/LICENCE.txt")) == -1;
        assert Files.readString(extra.resolve("LICENCE.txt")).equals("First");

        Files.writeString(manifest, recipe.replace("example", "different"));
        reject(() -> exporter.addRegion(install, folder, "New Region"));
        Files.writeString(manifest, recipe);
        assert exporter.addRegion(install, folder, "New Region").equals(extra);
        assert Files.readString(extra.resolve("LICENCE.txt")).equals("Second");

        Path gps = Files.createDirectory(install.resolve("data")).resolve("gps-port.txt");
        Files.writeString(gps, "05");
        Path local = Files.writeString(install.resolve("navit.xml.local"), original + "\n");
        Path extraFile = Files.writeString(install.resolve("icons/custom.png"), "Custom");
        Path exe = Files.writeString(install.resolve("navit.exe"), "Old");
        Path core = install.resolve("navit-core.exe");
        Files.delete(core);
        if (!FilesSupport.windows()) {
            Files.createSymbolicLink(core, gps);
            reject(() -> exporter.updateApp(install));
            assert Files.readString(exe).equals("Old");
            Files.delete(core);
            Path notice = install.resolve("maps/LICENCE.txt");
            Files.delete(notice);
            Files.createSymbolicLink(notice, gps);
            reject(() -> exporter.updateSd(folder, install));
            Files.delete(notice);
        }
        exporter.updateApp(install);
        assert Files.mismatch(exe, kit.resolve("runtime/navit-sd.exe")) == -1;
        assert Files.mismatch(core, kit.resolve("runtime/navit.exe")) == -1;
        assert Files.readString(config).equals(original);
        assert Files.readString(gps).equals("05");
        assert Files.readString(local).equals(original + "\n");
        assert Files.readString(extraFile).equals("Custom");
        assert Files.mismatch(map, extra.resolve("map.bin")) == -1;
        assert Files.mismatch(map, install.resolve("maps/map.bin")) == -1;
    }
}
