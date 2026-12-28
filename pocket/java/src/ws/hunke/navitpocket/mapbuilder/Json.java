package ws.hunke.navitpocket.mapbuilder;

import java.io.IOException;
import java.math.BigDecimal;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.Collection;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

final class Json {
    private static final int MAX_BYTES = 8 * 1024 * 1024;
    private static final Pattern NUMBER = Pattern.compile("-?(?:0|[1-9][0-9]*)(?:\\.[0-9]+)?(?:[eE][+-]?[0-9]+)?");

    private Json() {}

    static Map<String, Object> read(Path path) throws IOException {
        try (var input = Files.newInputStream(path)) {
            return read(input.readNBytes(MAX_BYTES + 1));
        }
    }

    static Map<String, Object> read(byte[] bytes) throws IOException {
        return object(parse(bytes));
    }

    static Object parse(byte[] bytes) throws IOException {
        if (bytes.length > MAX_BYTES) {
            throw new IOException("JSON file is too large");
        }
        var parser = new Parser(new String(bytes, StandardCharsets.UTF_8));
        Object result = parser.value(0);
        parser.whitespace();
        if (parser.offset != parser.text.length()) {
            throw parser.invalid();
        }
        return result;
    }

    // Map keys are checked before casting.
    @SuppressWarnings("unchecked")
    static Map<String, Object> object(Object value) throws IOException {
        if (value instanceof Map<?, ?> map && map.keySet().stream().allMatch(String.class::isInstance)) {
            return (Map<String, Object>) map;
        }
        throw new IOException("Expected a JSON object");
    }

    static void write(Path path, Object value) throws IOException {
        StringBuilder text = new StringBuilder();
        append(text, value);
        Files.writeString(path, text.append('\n'), StandardCharsets.UTF_8);
    }

    private static void append(StringBuilder text, Object value) {
        if (value instanceof Map<?, ?> map) {
            text.append('{');
            for (var entry : map.entrySet()) {
                quote(text, (String) entry.getKey());
                text.append(": ");
                append(text, entry.getValue());
                text.append(',');
            }
            if (!map.isEmpty()) text.setLength(text.length() - 1);
            text.append('}');
        } else if (value instanceof Collection<?> items) {
            text.append('[');
            for (Object item : items) {
                append(text, item);
                text.append(',');
            }
            if (!items.isEmpty()) text.setLength(text.length() - 1);
            text.append(']');
        } else if (value instanceof String string) {
            quote(text, string);
        } else if (value == null || value instanceof Number || value instanceof Boolean) {
            text.append(value);
        } else {
            throw new IllegalArgumentException("Unsupported JSON value");
        }
    }

    private static void quote(StringBuilder text, String value) {
        text.append('"');
        for (int i = 0; i < value.length(); i++) {
            char character = value.charAt(i);
            switch (character) {
                case '"', '\\' -> text.append('\\').append(character);
                case '\n' -> text.append("\\n");
                case '\r' -> text.append("\\r");
                case '\t' -> text.append("\\t");
                default -> {
                    if (character < 32) {
                        text.append(String.format(Locale.ROOT, "\\u%04x", (int) character));
                    } else {
                        text.append(character);
                    }
                }
            }
        }
        text.append('"');
    }

    private static final class Parser {
        private final String text;
        private int offset;

        Parser(String text) {
            this.text = text;
        }

        IOException invalid() {
            return new IOException("Invalid JSON at character " + (offset + 1));
        }

        void whitespace() {
            while (offset < text.length() && " \r\t\n".indexOf(text.charAt(offset)) >= 0) {
                offset++;
            }
        }

        boolean take(char character) {
            whitespace();
            if (offset < text.length() && text.charAt(offset) == character) {
                offset++;
                return true;
            }
            return false;
        }

        Object value(int depth) throws IOException {
            whitespace();
            if (offset >= text.length() || depth > 32) throw invalid();
            return switch (text.charAt(offset)) {
                case '"' -> string();
                case '{' -> objectValue(depth + 1);
                case '[' -> array(depth + 1);
                case 't' -> literal("true", true);
                case 'f' -> literal("false", false);
                case 'n' -> literal("null", null);
                default -> number();
            };
        }

        Object literal(String token, Object value) throws IOException {
            if (!text.startsWith(token, offset)) throw invalid();
            offset += token.length();
            return value;
        }

        Number number() throws IOException {
            Matcher match = NUMBER.matcher(text).region(offset, text.length());
            if (!match.lookingAt() || match.group().length() > 128) throw invalid();
            offset = match.end();
            try {
                return new BigDecimal(match.group());
            } catch (NumberFormatException error) {
                throw invalid();
            }
        }

        Map<String, Object> objectValue(int depth) throws IOException {
            offset++;
            Map<String, Object> result = new LinkedHashMap<>();
            if (take('}')) return result;
            do {
                whitespace();
                String key = string();
                if (result.containsKey(key) || !take(':')) throw invalid();
                result.put(key, value(depth));
            } while (take(','));
            if (!take('}')) throw invalid();
            return result;
        }

        List<Object> array(int depth) throws IOException {
            offset++;
            List<Object> result = new ArrayList<>();
            if (take(']')) return result;
            do {
                result.add(value(depth));
            } while (take(','));
            if (!take(']')) throw invalid();
            return result;
        }

        String string() throws IOException {
            if (!take('"')) throw invalid();
            StringBuilder result = new StringBuilder();
            while (offset < text.length()) {
                char character = text.charAt(offset++);
                if (character == '"') return result.toString();
                if (character < 32) throw invalid();
                if (character == '\\') {
                    if (offset >= text.length()) throw invalid();
                    character = switch (text.charAt(offset++)) {
                        case '"' -> '"';
                        case '\\' -> '\\';
                        case '/' -> '/';
                        case 'b' -> '\b';
                        case 'f' -> '\f';
                        case 'n' -> '\n';
                        case 'r' -> '\r';
                        case 't' -> '\t';
                        case 'u' -> unicode();
                        default -> throw invalid();
                    };
                }
                result.append(character);
            }
            throw invalid();
        }

        char unicode() throws IOException {
            if (offset + 4 > text.length()) throw invalid();
            int code = 0;
            for (int i = 0; i < 4; i++) {
                int digit = Character.digit(text.charAt(offset++), 16);
                if (digit < 0) throw invalid();
                code = 16 * code + digit;
            }
            return (char) code;
        }
    }
}
