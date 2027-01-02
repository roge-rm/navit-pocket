package ws.hunke.navitpocket.mapbuilder;

import java.io.BufferedReader;
import java.io.IOException;
import java.io.InputStreamReader;
import java.net.URI;
import java.nio.charset.StandardCharsets;
import java.nio.file.FileAlreadyExistsException;
import java.nio.file.Files;
import java.nio.file.LinkOption;
import java.nio.file.Path;
import java.nio.file.attribute.BasicFileAttributes;
import java.time.LocalDate;
import java.time.format.DateTimeParseException;
import java.util.ArrayList;
import java.util.Collections;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.Objects;
import java.util.Set;
import java.util.function.Consumer;
import java.util.regex.Pattern;
import java.util.zip.ZipFile;

final class MapBuild {
    @FunctionalInterface
    interface Progress extends Consumer<String> {
        default void transfer(long received, long total) {
            if (received == 0) accept("Downloading extract");
        }
    }

    static final long MAX_MAP_BYTES = Integer.MAX_VALUE;
    private static final Set<String> CAR_DETAILS = Set.of("pois");
    private static final Set<String> MINOR_SERVICE_ROADS = Set.of(
            "highway=service,service=driveway", "highway=service,service=parking_aisle",
            "highway=service,service=drive-through");
    private static final Pattern PHASE = Pattern.compile("PROGRESS: Phase [0-9]+: (.+?) [0-9]+:[0-9]+(?: [0-9]+ MB)?");
    static final Map<String, String> PROFILES = labels(
            "car", "Car", "car-with-more-detail", "Car with more detail",
            "walking", "Walking", "cycling", "Cycling", "all-purpose", "All-purpose", "custom", "Custom");
    static final Map<String, String> DETAILS = labels(
            "buildings", "Buildings", "land-cover", "Extra land cover and small waterways",
            "paths", "Extra walking and cycling paths", "service-roads", "Minor service roads",
            "pois", "Points of interest (Nearby)");

    private final Path kit;
    private final Path scratch;
    private final Geofabrik geofabrik;

    record Region(String id, String label, URI url) {}
    record SourceInfo(long size, LocalDate date, String checksum, URI url) {}

    MapBuild(Path kit, Path cache, Path scratch) {
        this.kit = kit.toAbsolutePath();
        this.scratch = scratch.toAbsolutePath();
        geofabrik = new Geofabrik(cache.toAbsolutePath());
    }

    private static Map<String, String> labels(String... pairs) {
        Map<String, String> labels = new LinkedHashMap<>();
        for (int i = 0; i < pairs.length; i += 2) labels.put(pairs[i], pairs[i + 1]);
        return Collections.unmodifiableMap(labels);
    }

    List<Region> regions(boolean refresh) throws IOException {
        return geofabrik.regions(refresh);
    }

    SourceInfo inspect(Region region) throws IOException {
        return geofabrik.inspect(region);
    }

    Path buildRegion(Region region, Path output, String profile, Set<String> details, String country,
                     Progress progress) throws IOException, InterruptedException {
        checkNewOutput(output);
        progress.accept("Checking download");
        SourceInfo info = inspect(region);
        Path source = geofabrik.fetch(info, progress);
        return convert(source, info.date(), region, info.url(), output, profile, details, country, progress);
    }

    Path buildLocal(Path pbf, LocalDate date, Path output, String profile, Set<String> details, String country,
                    Consumer<String> progress) throws IOException, InterruptedException {
        return convert(pbf, date, null, null, output, profile, details, country, progress);
    }

    Path refresh(Path previous, Path output, Progress progress) throws IOException, InterruptedException {
        checkNewOutput(output);
        var saved = Json.read(previous.resolve("manifest.json"));
        var source = Json.object(saved.get("source"));
        if (!"Geofabrik".equals(source.get("provider"))) {
            throw new IOException("For a local extract, choose the new PBF and build a map");
        }
        if (!(source.get("region_id") instanceof String id) || !(source.get("date") instanceof String date)
                || !(saved.get("profile") instanceof String profile)) {
            throw new IOException("The saved map recipe is incomplete");
        }
        LocalDate published;
        try {
            published = LocalDate.parse(date);
        } catch (DateTimeParseException error) {
            throw new IOException("The saved map has an invalid date", error);
        }
        var converter = Json.object(saved.get("converter"));
        if (!(converter.get("options") instanceof List<?> options)) {
            throw new IOException("The saved map recipe is missing converter options");
        }
        int index = options.indexOf("--default-country");
        String country = null;
        if (index >= 0) {
            if (index + 1 >= options.size() || !(options.get(index + 1) instanceof String code)) {
                throw new IOException("The saved country is missing");
            }
            country = code;
        }
        Set<String> details = null;
        if ("custom".equals(profile)) {
            var detailFlags = Json.object(saved.get("details"));
            details = detailFlags.entrySet().stream().filter(item -> Boolean.TRUE.equals(item.getValue()))
                    .map(Map.Entry::getKey).collect(java.util.stream.Collectors.toUnmodifiableSet());
        }
        progress.accept("Loading saved region");
        Region region = findRegion(regions(false), id);
        if (region == null) region = findRegion(regions(true), id);
        if (region == null) throw new IOException("The saved region is unavailable in the catalogue");
        progress.accept("Checking for a newer extract");
        SourceInfo info = inspect(region);
        Object snapshot = source.get("snapshot_url");
        if (info.date().isBefore(published) || (info.date().equals(published)
                && (snapshot == null || info.url().toString().equals(snapshot)))) {
            throw new IOException("The saved map already uses the latest extract");
        }
        Path raw = geofabrik.fetch(info, progress);
        return convert(raw, info.date(), region, info.url(), output, profile, details, country, progress);
    }

    private static Region findRegion(List<Region> regions, String id) {
        return regions.stream().filter(region -> region.id().equals(id)).findFirst().orElse(null);
    }

    static final Map<String, Set<String>> PRESETS = Map.of(
            "car", CAR_DETAILS,
            "car-with-more-detail", DETAILS.keySet(),
            "walking", DETAILS.keySet(),
            "cycling", Set.of("paths", "service-roads", "pois", "land-cover"),
            "all-purpose", DETAILS.keySet());

    private static Set<String> selectedDetails(String profile, Set<String> details) throws IOException {
        if ("custom".equals(profile)) {
            if (details == null) return CAR_DETAILS;
            if (!DETAILS.keySet().containsAll(details)) throw new IOException("Unknown map detail option");
            return Set.copyOf(details);
        }
        var preset = PRESETS.get(profile);
        if (preset == null) throw new IOException("Unknown map profile");
        return preset;
    }

    private Path convert(Path input, LocalDate date, Region region, URI snapshot, Path output, String profile,
                         Set<String> details, String country, Consumer<String> progress)
            throws IOException, InterruptedException {
        Path source = input.toRealPath();
        if (!Files.isRegularFile(source) || !source.getFileName().toString().toLowerCase(Locale.ROOT).endsWith(".pbf")) {
            throw new IOException("Choose a local .osm.pbf file");
        }
        if (date.getYear() < 1980 || date.getYear() > 2107) {
            throw new IOException("Enter a map date from 1980 through 2107");
        }
        if (country != null && !country.isBlank() && !country.matches("[A-Z]{2}")) {
            throw new IOException("Use a two-letter uppercase country code");
        }
        Path target = output.toAbsolutePath().normalize();
        checkNewOutput(target);
        Path maptool = kit.resolve("tools").resolve(FilesSupport.windows() ? "maptool.exe" : "maptool");
        if (!Files.isRegularFile(maptool)) throw new IOException("The Map Builder package is missing maptool");
        Set<String> included = selectedDetails(profile, details);
        var options = new ArrayList<>(List.of("--protobuf", "--ignore-unknown", "--unknown-country", "--pocket-search",
                "--threads", "1", "--timestamp", date + "T00:00:00"));
        if (country != null && !country.isBlank()) options.addAll(List.of("--default-country", country));

        Files.createDirectories(scratch);
        Path work = Files.createTempDirectory(scratch, "navit-map-");
        try {
            Path rules = rulesFor(included, work);
            progress.accept("Checking source");
            var sourceStat = Files.readAttributes(source, BasicFileAttributes.class);
            String inputDigest = FilesSupport.sha256(source);
            var command = new ArrayList<>(List.of(maptool.toString()));
            command.addAll(options);
            command.addAll(List.of("--rule-file", rules.toString(), "--input-file", source.toString(), "map.bin"));
            progress.accept("Converting map");
            run(command, work, progress);
            var after = Files.readAttributes(source, BasicFileAttributes.class);
            if (sourceStat.size() != after.size() || !sourceStat.lastModifiedTime().equals(after.lastModifiedTime())
                    || !Objects.equals(sourceStat.fileKey(), after.fileKey())) {
                throw new IOException("The source changed during conversion");
            }
            Path generated = work.resolve("map.bin");
            long size = Files.size(generated);
            if (size > MAX_MAP_BYTES) throw new IOException("The map exceeds 2 GiB. Choose a smaller extract.");
            try (var archive = new ZipFile(generated.toFile())) {
                var entry = archive.getEntry("index");
                if (entry == null || entry.getSize() <= 0) {
                    throw new IOException("The converted map has an empty index");
                }
            }
            progress.accept("Saving map");
            Map<String, Object> inputMetadata = new LinkedHashMap<>(Map.of(
                    "filename", source.getFileName().toString(), "date", date.toString(),
                    "sha256", inputDigest, "bytes", sourceStat.size()));
            if (region != null) {
                inputMetadata.putAll(Map.of("provider", "Geofabrik", "region_id", region.id(),
                        "region", region.label(), "url", region.url().toString(), "date_basis", "publication",
                        "snapshot_url", snapshot.toString()));
            }
            Map<String, Boolean> flags = new LinkedHashMap<>();
            DETAILS.keySet().forEach(option -> flags.put(option, included.contains(option)));
            var manifest = Map.of(
                    "schema", 1, "profile", profile, "details", flags, "source", inputMetadata,
                    "converter", Map.of("maptool_sha256", FilesSupport.sha256(maptool),
                            "rules_sha256", FilesSupport.sha256(rules), "options", options),
                    "map", Map.of("filename", "map.bin", "sha256", FilesSupport.sha256(generated), "bytes", size),
                    "attribution", Map.of("text", "© OpenStreetMap contributors",
                            "url", "https://www.openstreetmap.org/copyright", "licence", "ODbL-1.0"));
            publish(generated, manifest, target);
            return target.resolve("map.bin");
        } finally {
            FilesSupport.deleteTree(work);
        }
    }

    private static void checkNewOutput(Path output) throws IOException {
        Path target = output.toAbsolutePath().normalize();
        if (Files.exists(target, LinkOption.NOFOLLOW_LINKS)) throw new FileAlreadyExistsException(target.toString());
        if (target.getParent() == null || !Files.isDirectory(target.getParent())) {
            throw new IOException("Choose an existing parent folder for the new map");
        }
    }

    private static void publish(Path generated, Map<String, Object> manifest, Path target) throws IOException {
        Path temporary = Files.createTempDirectory(target.getParent(), ".navit-map-result-");
        try {
            Files.move(generated, temporary.resolve("map.bin"));
            Json.write(temporary.resolve("manifest.json"), manifest);
            Files.move(temporary, target);
        } finally {
            FilesSupport.deleteTree(temporary);
        }
    }

    private static void run(List<String> command, Path work, Consumer<String> progress)
            throws IOException, InterruptedException {
        var builder = new ProcessBuilder(command).directory(work.toFile()).redirectErrorStream(true);
        builder.environment().put("LC_ALL", "C");
        builder.environment().put("TZ", "UTC");
        Process process = builder.start();
        String last = "";
        try (var output = new BufferedReader(new InputStreamReader(process.getInputStream(), StandardCharsets.UTF_8))) {
            for (String line; (line = output.readLine()) != null; ) {
                if (Thread.currentThread().isInterrupted()) throw new InterruptedException();
                if (!line.isBlank()) last = line;
                var match = PHASE.matcher(line);
                if (match.matches()) {
                    String phase = match.group(1);
                    progress.accept(Character.toUpperCase(phase.charAt(0)) + phase.substring(1));
                }
            }
            int status = process.waitFor();
            if (status != 0) throw new IOException("Maptool exited with status " + status + ". " + last);
        } finally {
            if (process.isAlive()) process.destroyForcibly();
        }
    }

    private Path rulesFor(Set<String> details, Path work) throws IOException {
        Path base = kit.resolve("map-rules-car.txt");
        if (details.equals(CAR_DETAILS)) return base;
        List<String> rules = new ArrayList<>();
        for (String line : Files.readAllLines(base, StandardCharsets.UTF_8)) {
            String[] fields = line.split("\\s+");
            if (fields.length != 3) throw new IOException("The bundled car rules are invalid");
            if (!details.contains("pois") && !fields[0].equals("w") && fields[2].startsWith("poi_")) continue;
            if (details.contains("service-roads") && MINOR_SERVICE_ROADS.contains(fields[1])) continue;
            rules.add(line);
        }
        EXTRA_RULES.forEach((option, extra) -> {
            if (details.contains(option)) rules.addAll(extra);
        });
        Path path = work.resolve("map-rules.txt");
        Files.writeString(path, String.join("\n", rules) + "\n", StandardCharsets.UTF_8);
        return path;
    }

    // Keep the fallback way rules in the same order as the Python builder.
    private static final Map<String, List<String>> EXTRA_RULES;

    static {
        var rules = new LinkedHashMap<String, List<String>>();
        rules.put("buildings", List.of(
                "v\tbuilding=*\tpoly_building",
                "v\tbuilding=0\tstreet_unkn",
                "v\tbuilding=no\tstreet_unkn"));
        rules.put("land-cover", List.of(
                "v\tlanduse=farm\tpoly_farm",
                "v\tlanduse=farmland\tpoly_farm",
                "v\tlanduse=forest\tpoly_wood",
                "v\tlanduse=grass\tpoly_meadow",
                "v\tlanduse=meadow\tpoly_meadow",
                "v\tlanduse=vineyard\tpoly_farm",
                "v\tnatural=grassland\tpoly_meadow",
                "v\tnatural=heath\tpoly_heath",
                "v\tnatural=scrub\tpoly_scrub",
                "v\tnatural=wetland\tpoly_mud",
                "v\tnatural=wood\tpoly_wood",
                "v\twaterway=drain\twater_drain",
                "v\twaterway=stream\twater_stream"));
        rules.put("paths", List.of(
                "v\thighway=footway\tfootway",
                "v\thighway=path\tpath",
                "v\thighway=path,foot=designated\tfootway",
                "v\thighway=path,foot=official\tfootway",
                "v\thighway=steps\tsteps",
                "n\thighway=crossing\tpoi_crossing",
                "?\tbridge=1,highway=*\tpoi_bridge",
                "?\tbridge=boardwalk,highway=*\tpoi_bridge",
                "?\tbridge=viaduct,highway=*\tpoi_bridge"));
        EXTRA_RULES = Collections.unmodifiableMap(rules);
    }
}
