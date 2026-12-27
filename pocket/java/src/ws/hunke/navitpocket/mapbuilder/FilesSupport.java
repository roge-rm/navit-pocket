package ws.hunke.navitpocket.mapbuilder;

import java.io.IOException;
import java.io.InputStream;
import java.nio.file.Files;
import java.nio.file.Path;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.util.Comparator;
import java.util.HexFormat;
import java.util.Locale;

final class FilesSupport {
    private FilesSupport() {}

    static boolean windows() {
        return System.getProperty("os.name").toLowerCase(Locale.ROOT).startsWith("windows");
    }

    static MessageDigest digest(String algorithm) {
        try {
            return MessageDigest.getInstance(algorithm);
        } catch (NoSuchAlgorithmException error) {
            throw new IllegalStateException(error);
        }
    }

    static String hash(InputStream stream, String algorithm) throws IOException {
        MessageDigest digest = digest(algorithm);
        byte[] block = new byte[1024 * 1024];
        for (int count; (count = stream.read(block)) != -1; ) {
            digest.update(block, 0, count);
        }
        return HexFormat.of().formatHex(digest.digest());
    }

    static String sha256(Path path) throws IOException {
        try (InputStream stream = Files.newInputStream(path)) {
            return hash(stream, "SHA-256");
        }
    }

    static void deleteTree(Path path) throws IOException {
        if (!Files.exists(path, java.nio.file.LinkOption.NOFOLLOW_LINKS)) {
            return;
        }
        java.util.List<Path> entries;
        try (var tree = Files.walk(path)) {
            entries = tree.sorted(Comparator.reverseOrder()).toList();
        }
        for (Path entry : entries) {
            Files.deleteIfExists(entry);
        }
    }
}
