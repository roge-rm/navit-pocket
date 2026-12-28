package ws.hunke.navitpocket.mapbuilder;

import java.io.IOException;
import java.io.RandomAccessFile;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.channels.FileChannel;
import java.nio.channels.FileLock;
import java.nio.channels.OverlappingFileLockException;
import java.nio.charset.StandardCharsets;
import java.nio.file.FileAlreadyExistsException;
import java.nio.file.Files;
import java.nio.file.LinkOption;
import java.nio.file.Path;
import java.nio.file.StandardCopyOption;
import java.nio.file.StandardOpenOption;
import java.util.ArrayList;
import java.util.HashSet;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.Set;
import java.util.regex.Pattern;
import java.util.zip.CRC32;
import java.util.zip.CheckedInputStream;
import java.util.zip.ZipFile;
import javax.xml.XMLConstants;
import javax.xml.parsers.DocumentBuilderFactory;
import javax.xml.parsers.ParserConfigurationException;
import org.w3c.dom.Element;
import org.xml.sax.SAXException;

final class InstallExport {
    static final int MIN_CARD_MIB = 192;
    static final int MAX_CARD_MIB = 2047;
    private static final long MIB = 1024 * 1024;
    private static final long CLUSTER = 32 * 1024;
    private static final int SECTOR = 512;
    private static final int PARTITION_START = 128;
    private static final String MAP = "map.bin";
    private static final String MANIFEST = "manifest.json";
    private static final String LICENCE = "LICENCE.txt";
    private static final Pattern CENTRE = Pattern.compile("center=\"(-?[0-9.]+ -?[0-9.]+)\"");
    private static final String UPDATER = "navit-update.exe";

    private final Path kit;
    private final Path tools;

    InstallExport(Path kit) {
        this.kit = kit.toAbsolutePath();
        tools = this.kit.resolve("tools");
    }

    Path exportInstall(Path mapFolder, Path output, boolean sd, boolean image, int cardMiB, int internalMiB)
            throws IOException, InterruptedException {
        checkCapacity(cardMiB);
        if (!sd && internalMiB <= 0) {
            throw new IOException("Enter the free space on the device in MiB");
        }
        Path runtime = kit.resolve("runtime").toRealPath();
        output = newOutput(output);
        if (output.getParent().toRealPath().resolve(output.getFileName()).startsWith(runtime)) {
            throw new IOException("Keep the output outside the runtime folder");
        }
        validateMap(mapFolder);
        if (Files.size(mapFolder.resolve(MAP)) >= cardMiB * MIB) {
            throw new IOException("The map alone does not fit a " + cardMiB + " MiB card");
        }
        Path work = Files.createTempDirectory(output.getParent(), ".navit-install-");
        try {
            Path stage = Files.createDirectory(work.resolve("install"));
            Path navit = Files.createDirectory(stage.resolve("navit"));
            copyRuntime(runtime, navit, sd);
            verifyConfiguration(navit.resolve("navit.xml"), false);
            Path maps = Files.createDirectory(navit.resolve("maps"));
            copyMap(mapFolder, maps);
            if (!sd) {
                checkDeviceSpace(navit, internalMiB);
            }
            instructions(stage, sd ? """
                    Navit Pocket on SD

                    In File Explorer, open the card, open navit, then tap navit.exe.
                    Allow about 2 MB of free temporary space on the device.
                    Quit Navit before removing the card. Favourites and History are saved on the card.
                    """ : """
                    Navit Pocket in internal storage

                    Quit Navit and check the free space on your device.
                    For a first installation, copy the navit folder from the card to internal storage.
                    Open the copied folder in File Explorer and tap navit.exe.
                    If you already have Navit installed, keep the original folder and its saved data.
                    """);
            return finish(stage, output, image, cardMiB, List.of("navit", "START.txt"));
        } finally {
            FilesSupport.deleteTree(work);
        }
    }

    Path exportUpdate(Path mapFolder, Path output, boolean image, int cardMiB)
            throws IOException, InterruptedException {
        checkCapacity(cardMiB);
        output = newOutput(output);
        Path updater = kit.resolve(UPDATER);
        if (!Files.isRegularFile(updater)) {
            throw new IOException("The package is missing the Windows Mobile map updater");
        }
        validateMap(mapFolder);
        Path work = Files.createTempDirectory(output.getParent(), ".navit-update-");
        try {
            Path stage = Files.createDirectory(work.resolve("update"));
            Path payload = Files.createDirectory(stage.resolve("navit-update"));
            copyMap(mapFolder, payload);
            Path manifest = payload.resolve(MANIFEST);
            // The Windows Mobile updater expects a space after the filename key.
            Json.write(manifest, Json.read(manifest));
            CRC32 checksum = new CRC32();
            try (var data = new CheckedInputStream(Files.newInputStream(payload.resolve(MAP)), checksum)) {
                data.transferTo(java.io.OutputStream.nullOutputStream());
            }
            Files.writeString(payload.resolve("map.crc"), "%08x\n".formatted(checksum.getValue()),
                    StandardCharsets.US_ASCII);
            Files.copy(updater, stage.resolve(UPDATER));
            instructions(stage, """
                    Navit Pocket map update

                    This updater requires Navit in the iPAQ File Store. Check the map region first.
                    Quit Navit, open the card in File Explorer and tap navit-update.exe.
                    If interrupted, run the updater again before opening Navit.
                    For Run from SD, use Map Builder on the computer and select the original card.
                    Only write this image onto a spare transfer card.
                    """);
            return finish(stage, output, image, cardMiB, List.of("navit-update", UPDATER, "START.txt"));
        } finally {
            FilesSupport.deleteTree(work);
        }
    }

    Path quickInstall(Path parent, Path mapFolder, double longitude, double latitude) throws IOException {
        if (!Double.isFinite(longitude) || !Double.isFinite(latitude)
                || Math.abs(longitude) > 180 || Math.abs(latitude) > 90) {
            throw new IOException("Invalid starting position");
        }
        Path runtime = kit.resolve("runtime").toRealPath();
        parent = localFolder(parent);
        if (parent.startsWith(runtime)) {
            throw new IOException("Keep the installation outside Map Builder");
        }
        Path output = newOutput(parent.resolve("navit"));
        Path work = Files.createTempDirectory(parent, ".navit-install-");
        try {
            Path stage = Files.createDirectory(work.resolve("navit"));
            copyRuntime(runtime, stage, true);
            setCentre(stage.resolve("navit.xml"), String.format(Locale.ROOT, "%.7f %.7f", longitude, latitude));
            verifyConfiguration(stage.resolve("navit.xml"), false);
            copyMap(mapFolder, Files.createDirectory(stage.resolve("maps")));
            return Files.move(stage, output);
        } finally {
            FilesSupport.deleteTree(work);
        }
    }

    private static void setCentre(Path xml, String centre) throws IOException {
        String text = Files.readString(xml);
        var position = CENTRE.matcher(text);
        if (!position.find()) {
            throw new IOException("Missing starting position in the bundled configuration");
        }
        Files.writeString(xml, position.replaceFirst("center=\"" + centre + "\""));
    }

    Path addRegion(Path install, Path mapFolder, String name) throws IOException {
        if (!name.matches("[A-Za-z0-9 _-]{1,48}") || !name.equals(name.trim())
                || name.matches("(?i)CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9]")) {
            throw new IOException("Choose a region name with up to 48 letters, numbers, spaces, _ or -");
        }
        Path regions = installation(install).resolve("regions");
        if (Files.notExists(regions, LinkOption.NOFOLLOW_LINKS)) {
            Files.createDirectory(regions);
        }
        regions = localFolder(regions);
        try (var entries = Files.list(regions)) {
            if (entries.anyMatch(entry -> !entry.getFileName().toString().equals(name)
                    && entry.getFileName().toString().equalsIgnoreCase(name))) {
                throw new IOException("A folder named " + name + " already exists in regions");
            }
        }
        Path destination = regions.resolve(name);
        if (Files.exists(destination, LinkOption.NOFOLLOW_LINKS)) {
            destination = localFolder(destination);
            Path current = destination.resolve(MANIFEST);
            if (!Files.isRegularFile(current, LinkOption.NOFOLLOW_LINKS)
                    || !(Json.object(Json.read(current).get("source")).get("region_id") instanceof String id)
                    || id.isBlank() || !id.equals(Json.object(Json.read(mapFolder.resolve(MANIFEST)).get("source")).get("region_id"))) {
                throw new IOException("A different map already uses " + name);
            }
            replaceMap(mapFolder, destination, destination.resolve(MAP));
            return destination;
        }
        Path work = Files.createTempDirectory(regions, ".navit-region-");
        try {
            Path stage = Files.createDirectory(work.resolve("maps"));
            copyMap(mapFolder, stage);
            return Files.move(stage, regions.resolve(name));
        } finally {
            FilesSupport.deleteTree(work);
        }
    }

    private static Path localFolder(Path folder) throws IOException {
        if (!Files.isDirectory(folder, LinkOption.NOFOLLOW_LINKS)) {
            throw new IOException("Choose a local folder without shortcuts");
        }
        return folder.toRealPath();
    }

    private static Path installation(Path folder) throws IOException {
        Path install = localFolder(folder);
        if (!Files.isRegularFile(install.resolve("navit.exe"), LinkOption.NOFOLLOW_LINKS)
                || !Files.isDirectory(install.resolve("maps"), LinkOption.NOFOLLOW_LINKS)) {
            throw new IOException("Choose the existing navit installation folder");
        }
        return install;
    }

    Path updateApp(Path install) throws IOException {
        install = installation(install);
        Path runtime = kit.resolve("runtime").toRealPath();
        if (install.startsWith(runtime) || runtime.startsWith(install)) {
            throw new IOException("Keep the installation outside Map Builder");
        }
        try (FileChannel channel = FileChannel.open(install.resolve("maps/.navit-update.lock"),
                StandardOpenOption.CREATE, StandardOpenOption.WRITE, LinkOption.NOFOLLOW_LINKS);
             FileLock lock = updateLock(channel)) {
            Path xml = install.resolve("navit.xml");
            if (!Files.isRegularFile(xml, LinkOption.NOFOLLOW_LINKS)) {
                throw new IOException("The installation has no local navit.xml");
            }
            verifyConfiguration(xml, false);
            Path stage = Files.createTempDirectory(install, ".navit-app-");
            try {
                copyRuntime(runtime, stage, true);
                var centre = CENTRE.matcher(Files.readString(xml));
                if (centre.find()) {
                    setCentre(stage.resolve("navit.xml"), centre.group(1));
                }
                verifyConfiguration(stage.resolve("navit.xml"), false);
                replaceRuntime(stage, install);
            } finally {
                FilesSupport.deleteTree(stage);
            }
        }
        return install;
    }

    private static void replaceRuntime(Path stage, Path install) throws IOException {
        // Walk parents before children so a link in the installation cannot redirect a write.
        List<Path> changes = new ArrayList<>();
        try (var paths = Files.walk(stage)) {
            for (Path source : paths.skip(1).toList()) {
                Path relative = stage.relativize(source);
                Path target = install.resolve(relative);
                if (Files.notExists(target, LinkOption.NOFOLLOW_LINKS)) {
                    changes.add(relative);
                } else if (Files.isDirectory(source)) {
                    localFolder(target);
                } else if (!Files.isRegularFile(target, LinkOption.NOFOLLOW_LINKS)) {
                    throw new IOException("Unexpected installation entry " + relative);
                } else if (Files.mismatch(source, target) != -1) {
                    changes.add(relative);
                }
            }
        }
        Path backup = Files.createDirectory(install.resolve(".navit-app-backup"));
        List<Path> applied = new ArrayList<>();
        Set<Path> saved = new HashSet<>();
        try {
            for (Path relative : changes) {
                Path source = stage.resolve(relative);
                Path target = install.resolve(relative);
                if (Files.isDirectory(source)) {
                    Files.createDirectory(target);
                    applied.add(relative);
                } else {
                    if (Files.exists(target, LinkOption.NOFOLLOW_LINKS)) {
                        Files.createDirectories(backup.resolve(relative).getParent());
                        Files.move(target, backup.resolve(relative));
                        saved.add(relative);
                        applied.add(relative);
                        Files.move(source, target);
                    } else {
                        Files.move(source, target);
                        applied.add(relative);
                    }
                }
            }
            syncDirectory(install);
        } catch (IOException failure) {
            for (int i = applied.size() - 1; i >= 0; i--) {
                Path relative = applied.get(i);
                Path original = backup.resolve(relative);
                Path target = install.resolve(relative);
                try {
                    if (saved.contains(relative)) {
                        Files.move(original, target, StandardCopyOption.REPLACE_EXISTING);
                    } else {
                        Files.delete(target);
                    }
                } catch (IOException restoreFailure) {
                    failure.addSuppressed(restoreFailure);
                }
            }
            if (failure.getSuppressed().length > 0) {
                throw new IOException("Could not restore all files. Keep the backup in " + backup, failure);
            }
            FilesSupport.deleteTree(backup);
            throw failure;
        }
        FilesSupport.deleteTree(backup);
    }

    Path updateSd(Path mapFolder, Path install) throws IOException {
        install = installation(install);
        Path config = List.of(install.resolve("data/navit.xml"), install.resolve("navit.xml.local"),
                        install.resolve("navit.xml")).stream()
                .filter(Files::isRegularFile)
                .findFirst()
                .orElseThrow(() -> new IOException("The installation has no Navit configuration"));
        Path maps = install.resolve("maps");
        Path active = maps.resolve(verifyConfiguration(config, true));
        return replaceMap(mapFolder, maps, active);
    }

    private static Path replaceMap(Path mapFolder, Path maps, Path active) throws IOException {
        Path previous = active.resolveSibling(active.getFileName() + ".previous");
        Path manifest = maps.resolve(MANIFEST);
        Path lockPath = maps.resolve(".navit-update.lock");
        for (Path path : List.of(maps, active, previous, manifest, maps.resolve(LICENCE), lockPath)) {
            if (!path.equals(maps) && Files.exists(path, LinkOption.NOFOLLOW_LINKS)
                    && !Files.isRegularFile(path, LinkOption.NOFOLLOW_LINKS)) {
                throw new IOException("Map update paths must be local files");
            }
        }
        try (FileChannel channel = FileChannel.open(lockPath, StandardOpenOption.CREATE,
                StandardOpenOption.WRITE, LinkOption.NOFOLLOW_LINKS);
             FileLock lock = updateLock(channel)) {
            validateMap(mapFolder);
            if (!validIndex(active)) {
                if (!validIndex(previous)) {
                    throw new IOException("The installation has no usable map or recovery copy");
                }
                Files.move(previous, active, StandardCopyOption.REPLACE_EXISTING);
                syncDirectory(maps);
            }
            Path stage = maps.resolve(".navit-map-stage");
            clearStage(stage);
            Files.createDirectory(stage);
            try {
                requireSpace(mapFolder, maps, active, previous);
                copyMap(mapFolder, stage);
                Path stagedMap = stage.resolve(MAP);
                Path stagedManifest = stage.resolve(MANIFEST);
                if (!active.getFileName().toString().equals(MAP)) {
                    Map<String, Object> recipe = Json.read(stagedManifest);
                    Json.object(recipe.get("map")).put("filename", active.getFileName().toString());
                    Json.write(stagedManifest, recipe);
                }
                sync(stagedMap);
                sync(stagedManifest);
                if (Files.exists(stage.resolve(LICENCE))) {
                    sync(stage.resolve(LICENCE));
                }
                switchMap(maps, active, previous, stagedMap, stagedManifest, manifest);
            } finally {
                clearStage(stage);
            }
        }
        return active;
    }

    private static FileLock updateLock(FileChannel channel) throws IOException {
        try {
            FileLock lock = channel.tryLock(0, 1, false);
            if (lock != null) {
                return lock;
            }
        } catch (OverlappingFileLockException ignored) {
            // Another window in this process holds the lock.
        }
        throw new IOException("Another update is in progress or the card is unavailable");
    }

    private static void requireSpace(Path mapFolder, Path maps, Path active, Path previous) throws IOException {
        long size = Files.size(mapFolder.resolve(MAP));
        long free = Files.getFileStore(maps).getUsableSpace();
        if (free < size && Files.isRegularFile(previous) && free + Files.size(previous) >= size) {
            try {
                validateManifest(maps, active.getFileName().toString());
            } catch (IOException invalid) {
                throw new IOException("Keep the previous map until the active map can be verified", invalid);
            }
            Files.delete(previous);
            syncDirectory(maps);
        }
        if (Files.getFileStore(maps).getUsableSpace() < size) {
            throw new IOException("The card has insufficient space to stage the updated map");
        }
    }

    private static void switchMap(Path maps, Path active, Path previous, Path stagedMap,
                                  Path stagedManifest, Path manifest) throws IOException {
        Files.move(active, previous, StandardCopyOption.REPLACE_EXISTING);
        try {
            syncDirectory(maps);
            Files.move(stagedMap, active);
        } catch (IOException failure) {
            if (!Files.exists(active, LinkOption.NOFOLLOW_LINKS)) {
                try {
                    Files.move(previous, active);
                    syncDirectory(maps);
                } catch (IOException restoreFailure) {
                    failure.addSuppressed(restoreFailure);
                }
            }
            throw failure;
        }
        try {
            syncDirectory(maps);
            Path licence = stagedManifest.resolveSibling(LICENCE);
            if (Files.exists(licence)) {
                Files.move(licence, maps.resolve(LICENCE), StandardCopyOption.REPLACE_EXISTING);
            }
            Files.move(stagedManifest, manifest, StandardCopyOption.REPLACE_EXISTING);
            syncDirectory(maps);
        } catch (IOException failure) {
            throw new IOException("The map switched, but its final metadata could not be saved", failure);
        }
    }

    private static void sync(Path path) throws IOException {
        try (FileChannel channel = FileChannel.open(path, StandardOpenOption.WRITE)) {
            channel.force(true);
        }
    }

    private static void syncDirectory(Path path) throws IOException {
        if (!FilesSupport.windows()) {
            try (FileChannel channel = FileChannel.open(path, StandardOpenOption.READ)) {
                channel.force(true);
            }
        }
    }

    private static void clearStage(Path stage) throws IOException {
        if (Files.notExists(stage, LinkOption.NOFOLLOW_LINKS)) {
            return;
        }
        if (!Files.isDirectory(stage, LinkOption.NOFOLLOW_LINKS)) {
            throw new IOException("The update staging path is not a local folder");
        }
        try (var paths = Files.list(stage)) {
            List<Path> entries = paths.toList();
            for (Path path : entries) {
                if (!Set.of(MAP, MANIFEST, LICENCE).contains(path.getFileName().toString())
                        || !Files.isRegularFile(path, LinkOption.NOFOLLOW_LINKS)) {
                    throw new IOException("Unexpected file in the update staging folder");
                }
            }
            for (Path path : entries) {
                Files.delete(path);
            }
        }
        Files.delete(stage);
    }

    private Path finish(Path stage, Path output, boolean image, int cardMiB, List<String> entries)
            throws IOException, InterruptedException {
        Path card = stage.resolve("card.img");
        createImage(stage, card, entries, cardMiB);
        if (image) {
            Files.move(card, output);
        } else {
            Files.delete(card);
            Files.move(stage, output);
        }
        return output;
    }

    private void createImage(Path stage, Path card, List<String> entries, int cardMiB)
            throws IOException, InterruptedException {
        int sectors = (int) (cardMiB * MIB / SECTOR);
        int partitionSectors = sectors - PARTITION_START;
        ByteBuffer mbr = ByteBuffer.allocate(SECTOR).order(ByteOrder.LITTLE_ENDIAN);
        byte[] endMarker = {(byte) 0xfe, (byte) 0xff, (byte) 0xff};
        mbr.position(446);
        mbr.put((byte) 0).put(endMarker).put((byte) 6).put(endMarker);
        mbr.putInt(PARTITION_START).putInt(partitionSectors);
        mbr.put(510, (byte) 0x55).put(511, (byte) 0xaa);
        try (RandomAccessFile file = new RandomAccessFile(Files.createFile(card).toFile(), "rw")) {
            file.write(mbr.array());
            file.setLength((long) sectors * SECTOR);
        }
        String partition = card.getFileName() + "@@" + PARTITION_START * SECTOR;
        runTool(stage, "mformat", List.of("-i", partition, "-T", Integer.toString(partitionSectors),
                "-h", "64", "-s", "32", "-H", Integer.toString(PARTITION_START), "-c", "64", "::"), cardMiB);
        List<String> copy = new ArrayList<>(List.of("-s", "-Q", "-m", "-i", partition));
        copy.addAll(entries);
        copy.add("::/");
        runTool(stage, "mcopy", copy, cardMiB);
        sync(card);
    }

    private void runTool(Path stage, String name, List<String> arguments, int cardMiB)
            throws IOException, InterruptedException {
        Path executable = tools.resolve(FilesSupport.windows() ? name + ".exe" : name);
        if (!Files.isRegularFile(executable)) {
            throw new IOException("The Map Builder package is missing " + name);
        }
        List<String> command = new ArrayList<>();
        command.add(executable.toString());
        command.addAll(arguments);
        ProcessBuilder builder = new ProcessBuilder(command).directory(stage.toFile()).redirectErrorStream(true);
        builder.environment().put("LC_ALL", "C");
        Process process = builder.start();
        try {
            process.getOutputStream().close();
            String message;
            try (var stream = process.getInputStream()) {
                message = new String(stream.readAllBytes(), StandardCharsets.UTF_8).strip();
            }
            if (process.waitFor() != 0) {
                String lower = message.toLowerCase(Locale.ROOT);
                if (lower.contains("disk full") || lower.contains("not enough")) {
                    throw new IOException("The install does not fit a " + cardMiB + " MiB card");
                }
                throw new IOException(name + " failed" + (message.isEmpty() ? "" : ". " + message));
            }
        } finally {
            process.destroyForcibly();
        }
    }

    private static void checkCapacity(int cardMiB) throws IOException {
        if (cardMiB < MIN_CARD_MIB || cardMiB > MAX_CARD_MIB) {
            throw new IOException("Use a card size from 192 to 2047 MiB");
        }
    }

    private static Path newOutput(Path path) throws IOException {
        Path output = path.toAbsolutePath().normalize();
        if (Files.exists(output, LinkOption.NOFOLLOW_LINKS)) {
            throw new FileAlreadyExistsException(output.toString());
        }
        if (output.getParent() == null || !Files.isDirectory(output.getParent())) {
            throw new IOException("Choose an output inside an existing folder");
        }
        return output;
    }

    private static void copyRuntime(Path runtime, Path navit, boolean sd) throws IOException {
        if (!Files.isRegularFile(runtime.resolve("navit.exe")) || Files.size(runtime.resolve("navit.exe")) == 0
                || !Files.isRegularFile(runtime.resolve("navit.xml"))
                || sd && (!Files.isRegularFile(runtime.resolve("navit-sd.exe"))
                          || Files.size(runtime.resolve("navit-sd.exe")) == 0)) {
            throw new IOException("The package is missing the Navit Pocket runtime");
        }
        Set<String> names = new HashSet<>();
        for (String file : List.of("locale/fr/LC_MESSAGES/navit.mo", "espeak-data/voices/en",
                "espeak-data/voices/fr", "espeak-data/en_dict", "espeak-data/fr_dict",
                "espeak-data/phondata", "espeak-data/phonindex", "espeak-data/phontab")) {
            Path asset = runtime.resolve(file);
            if (!Files.isRegularFile(asset) || Files.size(asset) == 0) {
                throw new IOException("Missing language file " + file);
            }
        }
        try (var files = Files.walk(runtime)) {
            for (Path source : files.skip(1).toList()) {
                Path relative = runtime.relativize(source);
                String path = relative.toString().replace('\\', '/');
                String key = path.toLowerCase(Locale.ROOT);
                String root = relative.getName(0).toString().toLowerCase(Locale.ROOT);
                String name = relative.getFileName().toString().toLowerCase(Locale.ROOT);
                boolean program = name.endsWith(".exe") || name.endsWith(".lnk") || name.endsWith(".cab");
                boolean runtimeProgram = path.equals("navit.exe") || path.equals("navit-sd.exe");
                if (!names.add(key) || Files.isSymbolicLink(source) || Set.of("maps", "data", "regions").contains(root)
                        || root.startsWith(".navit-")
                        || Set.of("navit.xml.local", "2577", "store.txt").contains(name)
                        || program && !runtimeProgram) {
                    throw new IOException("Unexpected runtime entry " + path);
                }
                if (runtimeProgram) {
                    continue;
                }
                Path destination = navit.resolve(relative);
                if (Files.isDirectory(source)) {
                    Files.createDirectory(destination);
                } else if (Files.isRegularFile(source)) {
                    Files.copy(source, destination);
                } else {
                    throw new IOException("Unexpected runtime entry " + path);
                }
            }
        }
        if (sd) {
            Files.copy(runtime.resolve("navit-sd.exe"), navit.resolve("navit.exe"));
            Files.copy(runtime.resolve("navit.exe"), navit.resolve("navit-core.exe"));
        } else {
            Files.copy(runtime.resolve("navit.exe"), navit.resolve("navit.exe"));
        }
    }

    private static void checkDeviceSpace(Path navit, int freeMiB) throws IOException {
        long bytes = MIB;
        try (var paths = Files.walk(navit)) {
            for (Path path : paths.toList()) {
                long size = Files.isDirectory(path) ? CLUSTER : Files.size(path);
                bytes += (size + CLUSTER - 1) / CLUSTER * CLUSTER;
            }
        }
        if (bytes > freeMiB * MIB) {
            throw new IOException("Allow at least " + ((bytes + MIB - 1) / MIB) + " MiB free on the device");
        }
    }

    private static void instructions(Path stage, String text) throws IOException {
        Files.writeString(stage.resolve("START.txt"), text.replace("\n", "\r\n"), StandardCharsets.US_ASCII);
    }

    private static void copyMap(Path from, Path to) throws IOException {
        from = localFolder(from);
        for (String name : List.of(MAP, MANIFEST, LICENCE)) {
            Path file = from.resolve(name);
            if (name.equals(LICENCE) && Files.notExists(file, LinkOption.NOFOLLOW_LINKS)) {
                continue;
            }
            if (!Files.isRegularFile(file, LinkOption.NOFOLLOW_LINKS)) {
                throw new IOException("Missing or invalid map file " + name);
            }
            Files.copy(file, to.resolve(name));
        }
        validateMap(to);
    }

    private static void validateMap(Path folder) throws IOException {
        validateManifest(folder, MAP);
        if (!validIndex(folder.resolve(MAP))) {
            throw new IOException("The converted map has no readable index");
        }
    }

    private static void validateManifest(Path folder, String name) throws IOException {
        Path file = folder.resolve(name);
        Map<String, Object> recipe = Json.object(Json.read(folder.resolve(MANIFEST)).get("map"));
        long size = Files.size(file);
        if (!name.equals(recipe.get("filename")) || size <= 0 || size > Integer.MAX_VALUE
                || !(recipe.get("bytes") instanceof Number recorded) || recorded.doubleValue() != size) {
            throw new IOException("The map size does not match the manifest or exceeds the Windows Mobile limit");
        }
        if (!FilesSupport.sha256(file).equals(recipe.get("sha256"))) {
            throw new IOException("The map checksum does not match the manifest");
        }
    }

    private static boolean validIndex(Path file) {
        try (ZipFile map = new ZipFile(file.toFile())) {
            var index = map.getEntry("index");
            if (index == null || index.getSize() <= 0) {
                return false;
            }
            try (var stream = map.getInputStream(index)) {
                CRC32 checksum = new CRC32();
                byte[] buffer = new byte[8192];
                for (int size; (size = stream.read(buffer)) != -1;) {
                    checksum.update(buffer, 0, size);
                }
                return checksum.getValue() == index.getCrc();
            }
        } catch (IOException invalid) {
            return false;
        }
    }

    private static String verifyConfiguration(Path config, boolean allowLegacy) throws IOException {
        List<String> maps = new ArrayList<>();
        try {
            var factory = DocumentBuilderFactory.newInstance();
            factory.setAttribute(XMLConstants.ACCESS_EXTERNAL_DTD, "");
            factory.setAttribute(XMLConstants.ACCESS_EXTERNAL_SCHEMA, "");
            factory.setFeature("http://apache.org/xml/features/nonvalidating/load-external-dtd", false);
            var nodes = factory.newDocumentBuilder().parse(config.toFile()).getElementsByTagName("mapset");
            for (int i = 0; i < nodes.getLength(); i++) {
                Element mapset = (Element) nodes.item(i);
                if (!enabled(mapset)) {
                    continue;
                }
                for (var node = mapset.getFirstChild(); node != null; node = node.getNextSibling()) {
                    if (node instanceof Element entry && entry.getTagName().equals("map")
                            && entry.getAttribute("type").equals("binfile") && enabled(entry)) {
                        maps.add(entry.getAttribute("data"));
                    }
                }
            }
        } catch (ParserConfigurationException | SAXException invalid) {
            throw new IOException("The runtime has an invalid navit.xml", invalid);
        }
        if (maps.equals(List.of("$NAVIT_SHAREDIR/maps/map.bin"))) {
            return MAP;
        }
        if (allowLegacy && maps.equals(List.of("$NAVIT_SHAREDIR/maps/alberta.bin"))) {
            return "alberta.bin";
        }
        throw new IOException("The Navit configuration must use one local map");
    }

    private static boolean enabled(Element element) {
        return !element.hasAttribute("enabled") || element.getAttribute("enabled").equals("yes");
    }
}
