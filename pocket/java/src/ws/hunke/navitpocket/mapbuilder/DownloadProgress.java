package ws.hunke.navitpocket.mapbuilder;

import java.util.Locale;
import javax.swing.JLabel;
import javax.swing.JProgressBar;

final class DownloadProgress implements MapBuild.Progress {
    private record Update(String message, long received, long total, long time) {}

    // The worker replaces the snapshot. Only the Swing timer samples the speed.
    private volatile Update latest;
    private long previousTime;
    private long previousBytes;
    private double speed;

    @Override
    public void accept(String message) {
        latest = new Update(message, 0, 0, 0);
    }

    @Override
    public void transfer(long received, long total) {
        transfer(received, total, System.nanoTime());
    }

    void transfer(long received, long total, long time) {
        latest = new Update(null, received, total, time);
    }

    void display(JLabel status, JProgressBar bar, long now) {
        Update update = latest;
        if (update == null) return;
        boolean known = update.total > 0;
        bar.setIndeterminate(!known);
        bar.setStringPainted(known);
        if (update.message != null) {
            status.setText(update.message);
            return;
        }
        long bytes = update.received;
        String text = "Downloaded " + amount(bytes);
        if (known) {
            bar.setValue((int) (100.0 * bytes / update.total));
            text += " of " + amount(update.total);
        }
        long idle = (now - update.time) / 1_000_000_000L;
        if (idle >= 3) {
            speed = 0;
            text += "  ·  Waiting for data " + idle + " s";
        } else if (previousBytes > 0 && now > previousTime) {
            double rate = (bytes - previousBytes) * 1e9 / (now - previousTime);
            speed = speed == 0 ? rate : 0.8 * speed + 0.2 * rate;
            if (speed >= 1) {
                text += "  ·  " + rateLabel(speed);
                if (known && bytes < update.total) {
                    text += "  ·  " + duration((long) Math.ceil((update.total - bytes) / speed)) + " left";
                }
            }
        }
        previousBytes = bytes;
        previousTime = now;
        status.setText(text);
    }

    private static String amount(long bytes) {
        if (bytes < 1024) return bytes + " B";
        if (bytes < 1048576) return String.format(Locale.ROOT, "%.1f KiB", bytes / 1024.0);
        return String.format(Locale.ROOT, "%.3f MiB", bytes / 1048576.0);
    }

    private static String rateLabel(double speed) {
        if (speed < 1024) return Math.round(speed) + " B/s";
        if (speed < 1048576) return String.format(Locale.ROOT, "%.1f KiB/s", speed / 1024);
        return String.format(Locale.ROOT, "%.1f MiB/s", speed / 1048576);
    }

    private static String duration(long seconds) {
        if (seconds < 60) return seconds + " s";
        if (seconds < 3600) return seconds / 60 + " min " + seconds % 60 + " s";
        return seconds / 3600 + " h " + seconds / 60 % 60 + " min";
    }
}
