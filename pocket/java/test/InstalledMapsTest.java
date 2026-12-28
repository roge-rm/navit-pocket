package ws.hunke.navitpocket.mapbuilder;

import java.nio.file.Files;
import java.nio.file.Path;
import java.util.List;

public class InstalledMapsTest {
    public static void main(String[] args) throws Exception {
        var mounts = InstalledMaps.mounts(List.of(
                "20 1 8:3 / /run/media/dan/SD\\040Card rw - vfat /dev/sdb3 rw",
                "21 1 8:5 / /media/SD rw - vfat /dev/sdc5 rw",
                "22 1 8:5 / /media/dan/share rw - nfs server:/share rw",
                "23 1 8:6 / /home rw - ext4 /dev/sdc6 rw"));
        assert mounts.equals(List.of(Path.of("/run/media/dan/SD Card"), Path.of("/media/SD")));
        Path card = Files.createTempDirectory(Path.of(args[0]), "card");
        try {
            Path install = Files.createDirectory(card.resolve("navit"));
            Path main = Files.createDirectory(install.resolve("maps"));
            assert InstalledMaps.detect(List.of(card)).isEmpty();
            Files.createFile(install.resolve("navit.exe"));
            assert InstalledMaps.detect(List.of(card, main)).equals(List.of(install));
            Path extra = Files.createDirectories(install.resolve("regions/Yukon"));
            Files.createFile(main.resolve("map.bin"));
            Files.createFile(extra.resolve("map.bin"));
            Files.writeString(extra.resolve("manifest.json"), "{");
            Files.writeString(main.resolve("manifest.json"), """
                    {"source":{"region":"Canada / Alberta","region_id":"alberta","date":"2026-12-01"}}
                    """);
            if (!FilesSupport.windows()) Files.createSymbolicLink(extra.resolveSibling("link"), main);
            var maps = InstalledMaps.read(install);
            assert maps.size() == 2;
            assert maps.getFirst().name().equals("Alberta");
            assert maps.getLast().name().equals("Yukon") && maps.getLast().date() == null;
            var pack = new MapDownloads.Region("Alberta", "alberta", "", 1, 1, "2026-12-02", "CA", 0, 0, "", "");
            assert maps.getFirst().availability(List.of(pack)).equals("Newer map available");
            assert maps.getLast().availability(List.of(pack)).equals("Unknown");
            assert maps.getFirst().availability(List.of()).equals("Unknown");
            assert Files.readString(extra.resolve("manifest.json")).equals("{");
            System.out.println("Mounted cards, main and extra maps, dates and availability passed");
        } finally {
            FilesSupport.deleteTree(card);
        }
    }
}
