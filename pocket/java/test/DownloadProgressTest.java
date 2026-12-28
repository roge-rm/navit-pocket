package ws.hunke.navitpocket.mapbuilder;

import java.nio.file.Path;
import javax.swing.JFrame;
import javax.swing.JLabel;
import javax.swing.JProgressBar;
import javax.swing.SwingUtilities;
import javax.swing.UIManager;

public class DownloadProgressTest {
    public static void main(String[] args) throws Exception {
        UIManager.setLookAndFeel(UIManager.getSystemLookAndFeelClassName());
        SwingUtilities.invokeAndWait(() -> {
            try {
                var constructor = MapBuilder.class.getDeclaredConstructor(Path.class, Path.class, Path.class);
                constructor.setAccessible(true);
                var app = constructor.newInstance(Path.of("."), Path.of("."), Path.of("."));
                var frame = (JFrame) field(app, "window");
                try {
                    frame.setVisible(true);
                    var label = (JLabel) field(app, "status");
                    var bar = (JProgressBar) field(app, "progressBar");
                    bar.setVisible(true);
                    check(frame, label, bar);
                } finally {
                    frame.dispose();
                }
            } catch (Exception ex) {
                throw new AssertionError(ex);
            }
        });
    }

    private static Object field(MapBuilder app, String name) throws Exception {
        var field = MapBuilder.class.getDeclaredField(name);
        field.setAccessible(true);
        return field.get(app);
    }

    private static void check(JFrame frame, JLabel label, JProgressBar bar) {
        var progress = new DownloadProgress();
        long tick = 500_000_000L;
        long total = 16L << 30;
        long start = 12L << 30;
        progress.transfer(start, total, tick);
        progress.display(label, bar, tick);
        String first = label.getText();
        progress.transfer(start + 16384, total, 2 * tick);
        progress.display(label, bar, 2 * tick);
        frame.validate();
        System.out.println(label.getText() + "  " + bar.getString());
        assert bar.isStringPainted() && bar.getValue() == 75;
        assert !first.equals(label.getText()) && label.getText().contains("32.0 KiB/s");
        assert label.getText().contains("left");
        assert label.getPreferredSize().width <= label.getWidth() : label.getPreferredSize() + " / " + label.getWidth();
        progress.display(label, bar, 10 * tick);
        assert label.getText().contains("Waiting for data 4 s") && !label.getText().contains("left");
        progress.transfer(start + 32768, total, 11 * tick);
        progress.display(label, bar, 11 * tick);
        assert label.getText().contains("32.0 KiB/s");
        progress.transfer(total - 1, total, 12 * tick);
        progress.display(label, bar, 12 * tick);
        assert bar.getValue() == 99;
        progress.accept("Converting map");
        progress.display(label, bar, 13 * tick);
        assert bar.isIndeterminate() && !bar.isStringPainted() && label.getText().equals("Converting map");

        progress = new DownloadProgress();
        progress.transfer(20, -1, tick);
        progress.display(label, bar, tick);
        progress.transfer(42, -1, 2 * tick);
        progress.display(label, bar, 2 * tick);
        assert bar.isIndeterminate() && label.getText().contains("42 B") && label.getText().contains("44 B/s");
        assert !label.getText().contains("left");
        bar.setIndeterminate(false);
        System.out.println("Download progress passed");
    }
}
