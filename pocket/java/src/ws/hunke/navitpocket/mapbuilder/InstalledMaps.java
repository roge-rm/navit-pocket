package ws.hunke.navitpocket.mapbuilder;

import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.Path;
import java.time.LocalDate;
import java.time.format.DateTimeParseException;
import java.util.ArrayList;
import java.util.List;
import java.util.Map;
import java.util.concurrent.TimeUnit;

import static java.nio.file.LinkOption.NOFOLLOW_LINKS;

final class InstalledMaps {
    private InstalledMaps() {}

    record Entry(String location, String name, String id, LocalDate date) {
        String availability(List<MapDownloads.Region> catalogue) {
            if (date == null || id.isBlank() || catalogue.isEmpty()) return "Unknown";
            for (var pack : catalogue) {
                if (pack.id().equals(id)) {
                    LocalDate published = LocalDate.parse(pack.date());
                    if (date.isBefore(published)) return "Newer map available";
                    return date.isEqual(published) ? "Same date" : "Installed map newer";
                }
            }
            return "No matching download";
        }
    }

    static List<Path> cards() throws IOException, InterruptedException {
        List<Path> roots;
        if (FilesSupport.windows()) {
            // Java's listRoots includes fixed disks and network shares.
            Path shell = Path.of(System.getenv("SystemRoot"), "System32", "WindowsPowerShell", "v1.0", "powershell.exe");
            Process process = new ProcessBuilder(shell.toString(), "-NoProfile", "-NonInteractive", "-WindowStyle",
                    "Hidden", "-Command", "[IO.DriveInfo]::GetDrives() | Where-Object { $_.DriveType -eq 'Removable' -and $_.IsReady } | ForEach-Object { $_.Name }")
                    .redirectError(ProcessBuilder.Redirect.DISCARD).start();
            try (var input = process.inputReader()) {
                if (!process.waitFor(8, TimeUnit.SECONDS) || process.exitValue() != 0)
                    throw new IOException("Could not list removable drives");
                roots = input.lines().filter(s -> s.matches("[A-Za-z]:\\\\")).map(Path::of).toList();
            } finally {
                process.destroy();
            }
        } else {
            roots = mounts(Files.readAllLines(Path.of("/proc/self/mountinfo")));
        }
        return detect(roots);
    }

    static List<Path> mounts(List<String> lines) {
        List<Path> result = new ArrayList<>();
        for (String line : lines) {
            String[] fields = line.split(" ", 6);
            if (fields.length != 6 || !fields[5].contains(" /dev/")) continue;
            String mount = fields[4].replace("\\040", " ").replace("\\134", "\\");
            if (mount.matches("/(?:run/)?media/(?:[^/]+/)?[^/]+")) result.add(Path.of(mount));
        }
        return result;
    }

    static List<Path> detect(List<Path> roots) {
        return roots.stream().map(root -> root.resolve("navit")).filter(InstalledMaps::installed)
                .distinct().sorted().toList();
    }

    private static boolean installed(Path install) {
        return Files.isDirectory(install, NOFOLLOW_LINKS)
                && Files.isRegularFile(install.resolve("navit.exe"), NOFOLLOW_LINKS)
                && Files.isDirectory(install.resolve("maps"), NOFOLLOW_LINKS);
    }

    static List<Entry> read(Path install) throws IOException {
        if (!installed(install)) throw new IOException("Choose a navit folder");
        var maps = new ArrayList<Entry>();
        readMap(maps, install.resolve("maps"), true);
        Path regions = install.resolve("regions");
        if (Files.isDirectory(regions, NOFOLLOW_LINKS)) {
            try (var files = Files.list(regions)) {
                for (Path folder : files.filter(p -> p.getFileName().toString().matches("[A-Za-z0-9 _-]{1,48}"))
                        .filter(p -> Files.isDirectory(p, NOFOLLOW_LINKS)).sorted().toList()) {
                    readMap(maps, folder, false);
                }
            }
        }
        return maps;
    }

    private static void readMap(List<Entry> entries, Path folder, boolean main) {
        if (!Files.isRegularFile(folder.resolve("map.bin"), NOFOLLOW_LINKS)
                && !(main && Files.isRegularFile(folder.resolve("alberta.bin"), NOFOLLOW_LINKS))) return;
        String name = main ? "Unknown" : folder.getFileName().toString();
        String id = "";
        LocalDate date = null;
        Path manifest = folder.resolve("manifest.json");
        if (Files.isRegularFile(manifest, NOFOLLOW_LINKS)) {
            try {
                Map<String, Object> source = Json.object(Json.read(manifest).get("source"));
                if (source.get("region_id") instanceof String key) id = key;
                if (source.get("region") instanceof String label) {
                    String area = label.substring(label.lastIndexOf('/') + 1).strip();
                    if (area.matches("[^<>\\p{Cntrl}]{1,100}")) name = area;
                }
                if (source.get("date") instanceof String value) date = LocalDate.parse(value);
            } catch (IOException | DateTimeParseException invalid) {
                // A manually copied map can have missing or incomplete metadata.
            }
        }
        entries.add(new Entry(main ? "Main" : "Extra", name, id, date));
    }
}
