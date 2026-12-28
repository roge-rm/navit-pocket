package ws.hunke.navitpocket.mapbuilder;

import java.awt.BorderLayout;
import java.awt.CardLayout;
import java.awt.Component;
import java.awt.Container;
import java.awt.Dimension;
import java.awt.FlowLayout;
import java.awt.GridBagConstraints;
import java.awt.GridBagLayout;
import java.awt.Insets;
import java.awt.event.WindowAdapter;
import java.awt.event.WindowEvent;
import java.nio.file.Files;
import java.nio.file.Path;
import java.time.LocalDate;
import java.time.ZoneId;
import java.util.HashSet;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.Set;
import java.util.concurrent.ExecutionException;
import java.util.function.Consumer;
import javax.swing.BorderFactory;
import javax.swing.DefaultListCellRenderer;
import javax.swing.DefaultListModel;
import javax.swing.JButton;
import javax.swing.JCheckBox;
import javax.swing.JComboBox;
import javax.swing.JComponent;
import javax.swing.JFileChooser;
import javax.swing.JFrame;
import javax.swing.JLabel;
import javax.swing.JList;
import javax.swing.JOptionPane;
import javax.swing.JPanel;
import javax.swing.JProgressBar;
import javax.swing.JScrollPane;
import javax.swing.JSpinner;
import javax.swing.JTabbedPane;
import javax.swing.JTable;
import javax.swing.table.DefaultTableModel;
import javax.swing.JTextField;
import javax.swing.ListSelectionModel;
import javax.swing.SpinnerNumberModel;
import javax.swing.SwingUtilities;
import javax.swing.SwingWorker;
import javax.swing.Timer;
import javax.swing.UIManager;
import javax.swing.WindowConstants;
import javax.swing.event.DocumentEvent;
import javax.swing.event.DocumentListener;
import javax.swing.filechooser.FileNameExtensionFilter;

public final class MapBuilder {
    private final JFrame window = new JFrame("Navit Pocket Map Builder");
    private final JTabbedPane tabs = new JTabbedPane();
    private final JLabel status = new JLabel("Ready");
    private final JProgressBar progressBar = new JProgressBar();
    private final JComboBox<String> sourceMode = new JComboBox<>(new String[]{"Geofabrik region", "Local PBF file"});
    private final JTextField search = new JTextField();
    private final DefaultListModel<MapBuild.Region> regionModel = new DefaultListModel<>();
    private final JList<MapBuild.Region> listing = new JList<>(regionModel);
    private final JLabel downloadInfo = new JLabel(" ");
    private final JLabel estimatedSize = new JLabel(" ");
    private final JButton checkDownload = new JButton("Check download");
    private final JButton buildMap = new JButton("Build map");
    private final JComboBox<String> profile = new JComboBox<>(MapBuild.PROFILES.keySet().toArray(String[]::new));
    private final Map<String, JCheckBox> details = new LinkedHashMap<>();
    private final Set<String> customDetails = new HashSet<>(Set.of("pois"));
    private final PathField local = new PathField("Choose an OpenStreetMap extract", false, false,
            new FileNameExtensionFilter("OpenStreetMap PBF", "pbf"));
    private final JTextField sourceDate = new JTextField();
    private final JTextField country = new JTextField(3);
    private final PathField buildOutput = new PathField("Name a new map folder", false, true);
    private final PathField installMap = new PathField("Choose a built map folder", true, false);
    private final PathField updateMap = new PathField("Choose a built map folder", true, false);
    private final CardLayout sourceCards = new CardLayout();
    private final JPanel sources = new JPanel(sourceCards);
    private final MapBuild builder;
    private final InstallExport exporter;

    private List<MapBuild.Region> regions = List.of();
    private MapBuild.SourceInfo sourceInfo;
    private boolean busy;
    private final DefaultTableModel downloads = new DefaultTableModel(
            new String[]{"Region", "Map date", "Download", "Installed"}, 0) {
        @Override public boolean isCellEditable(int row, int column) { return false; }
    };
    private final JTable packs = new JTable(downloads);
    private final JButton refreshPacks = new JButton("Refresh list");
    private final JLabel packStatus = new JLabel("Ready-made maps");
    private boolean loadingPacks;
    private List<MapDownloads.Region> catalogue = List.of();
    private final JComboBox<Path> cards = new JComboBox<>();
    private final JButton scan = new JButton("Rescan");
    private boolean scanning;
    private final PathField existing = new PathField("Choose your navit folder", true, false);
    private final JLabel inventoryHeading = new JLabel("Installed maps");
    private final DefaultTableModel inventory = new DefaultTableModel(
            new String[]{"Map", "Region", "Map date", "Download status"}, 0) {
        @Override public boolean isCellEditable(int row, int column) { return false; }
    };
    private List<InstalledMaps.Entry> installed = List.of();
    private long inventoryRequest;

    private MapBuilder(Path kit, Path cache, Path scratch) throws Exception {
        builder = new MapBuild(kit, cache, scratch);
        exporter = new InstallExport(kit);
        window.setDefaultCloseOperation(WindowConstants.DO_NOTHING_ON_CLOSE);
        window.addWindowListener(new WindowAdapter() {
            @Override
            public void windowClosing(WindowEvent event) {
                if (busy) {
                    JOptionPane.showMessageDialog(window, "Wait for the current job to finish.");
                } else {
                    window.dispose();
                }
            }
        });
        tabs.addTab("Install or update", quickTab(scratch));
        JComponent build = buildTab();
        JTabbedPane advanced = new JTabbedPane();
        advanced.addTab("Build map", build);
        advanced.addTab("Custom install", installTab());
        advanced.addTab("Custom map updates", updatesTab());
        tabs.addTab("Advanced", advanced);
        javax.swing.event.ChangeListener openBuild = event -> {
            if (tabs.getSelectedComponent() == advanced && advanced.getSelectedComponent() == build
                    && regions.isEmpty()) loadRegions(false);
        };
        tabs.addChangeListener(openBuild);
        advanced.addChangeListener(openBuild);
        window.add(tabs, BorderLayout.CENTER);

        JPanel footer = new JPanel(new BorderLayout(12, 0));
        footer.setBorder(BorderFactory.createEmptyBorder(7, 12, 9, 12));
        progressBar.setPreferredSize(new Dimension(110, progressBar.getPreferredSize().height));
        progressBar.setVisible(false);
        footer.add(status, BorderLayout.CENTER);
        footer.add(progressBar, BorderLayout.EAST);
        window.add(footer, BorderLayout.SOUTH);
        syncSource();
        window.pack();
        window.setMinimumSize(window.getSize());
        window.setLocationByPlatform(true);
    }

    public static void main(String[] args) throws Exception {
        if (args.length == 2 && args[0].equals("--smoke")) {
            Smoke.main(new String[]{kitHome().toString(), args[1]});
            return;
        }
        if (args.length > 1 || (args.length == 1 && !args[0].equals("--check-launch"))) {
            System.err.println("Usage: MapBuilder [--check-launch | --smoke work-folder]");
            System.exit(2);
        }
        SwingUtilities.invokeLater(() -> {
            try {
                UIManager.setLookAndFeel(UIManager.getSystemLookAndFeelClassName());
                Path cache = defaultCache();
                MapBuilder app = new MapBuilder(kitHome(), cache, cache.resolve("work"));
                app.window.setVisible(true);
                if (args.length == 1) {
                    app.window.dispose();
                } else {
                    app.loadPacks();
                    app.scanCards();
                }
            } catch (Exception ex) {
                if (args.length == 0) {
                    JOptionPane.showMessageDialog(null, errorMessage(ex), "Map Builder", JOptionPane.ERROR_MESSAGE);
                } else {
                    ex.printStackTrace();
                }
                System.exit(1);
            }
        });
    }

    private static Path kitHome() throws Exception {
        String override = System.getProperty("navit.pocket.home");
        if (override != null && !override.isBlank()) {
            return Path.of(override).toAbsolutePath();
        }
        Path code = Path.of(MapBuilder.class.getProtectionDomain().getCodeSource().getLocation().toURI());
        Path folder = Files.isDirectory(code) ? code : code.getParent();
        Path nested = folder.resolve("kit");
        return Files.isDirectory(nested.resolve("runtime")) ? nested : folder;
    }

    private static Path defaultCache() {
        Path home = Path.of(System.getProperty("user.home"));
        String os = System.getProperty("os.name").toLowerCase(Locale.ROOT);
        if (os.startsWith("windows")) {
            return envPath("LOCALAPPDATA", home.resolve("AppData/Local")).resolve("Navit Pocket");
        }
        if (os.startsWith("mac")) {
            return home.resolve("Library/Caches/Navit Pocket");
        }
        return envPath("XDG_CACHE_HOME", home.resolve(".cache")).resolve("navit-pocket");
    }

    private static Path envPath(String key, Path fallback) {
        String value = System.getenv(key);
        return value == null || value.isBlank() ? fallback : Path.of(value);
    }

    private JComponent buildTab() {
        Form form = new Form();
        form.row("Source", sourceMode);
        sourceMode.addActionListener(event -> syncSource());
        sources.add(regionPicker(), "region");

        Form localForm = new Form();
        localForm.row("Extract", local);
        localForm.row("Source date (YYYY-MM-DD)", sourceDate);
        sources.add(localForm, "local");
        form.fill(sources);

        profile.setRenderer(new DefaultListCellRenderer() {
            @Override
            public Component getListCellRendererComponent(JList<?> list, Object value, int index,
                                                          boolean selected, boolean focused) {
                return super.getListCellRendererComponent(list, MapBuild.PROFILES.get(value), index, selected, focused);
            }
        });
        profile.setSelectedItem("car");
        profile.addActionListener(event -> syncSource());
        form.row("Map profile", profile);
        JPanel options = new JPanel(new java.awt.GridLayout(0, 2, 8, 2));
        options.setBorder(BorderFactory.createTitledBorder("Map detail"));
        MapBuild.DETAILS.forEach((key, label) -> {
            JCheckBox option = new JCheckBox(label);
            option.addActionListener(event -> {
                if (option.isSelected()) {
                    customDetails.add(key);
                } else {
                    customDetails.remove(key);
                }
            });
            details.put(key, option);
            options.add(option);
        });
        form.fill(options);
        form.row("Default country (optional)", country);
        form.row("New map folder", buildOutput);
        buildMap.addActionListener(event -> build());
        form.actions(buildMap);
        return padTab(form);
    }

    private JPanel regionPicker() {
        JPanel panel = new JPanel(new BorderLayout(0, 5));
        JPanel filter = new JPanel(new BorderLayout(8, 0));
        JLabel label = new JLabel("Search regions");
        label.setLabelFor(search);
        filter.add(label, BorderLayout.WEST);
        filter.add(search, BorderLayout.CENTER);
        JButton reload = new JButton("Refresh list");
        reload.addActionListener(event -> loadRegions(true));
        filter.add(reload, BorderLayout.EAST);
        panel.add(filter, BorderLayout.NORTH);

        listing.setSelectionMode(ListSelectionModel.SINGLE_SELECTION);
        listing.setVisibleRowCount(5);
        listing.setCellRenderer(new DefaultListCellRenderer() {
            @Override
            public Component getListCellRendererComponent(JList<?> list, Object value, int index,
                                                          boolean selected, boolean focused) {
                String caption = value instanceof MapBuild.Region region ? region.label() : "";
                return super.getListCellRendererComponent(list, caption, index, selected, focused);
            }
        });
        listing.addListSelectionListener(event -> {
            if (!event.getValueIsAdjusting()) {
                sourceInfo = null;
                syncSource();
            }
        });
        search.getDocument().addDocumentListener(new DocumentListener() {
            public void insertUpdate(DocumentEvent event) { filterRegions(); }
            public void removeUpdate(DocumentEvent event) { filterRegions(); }
            public void changedUpdate(DocumentEvent event) { filterRegions(); }
        });
        panel.add(new JScrollPane(listing), BorderLayout.CENTER);
        JPanel summary = new JPanel(new BorderLayout(10, 0));
        checkDownload.addActionListener(event -> checkSource());
        summary.add(checkDownload, BorderLayout.WEST);
        JPanel sizes = new JPanel(new java.awt.GridLayout(0, 1));
        sizes.add(downloadInfo);
        sizes.add(estimatedSize);
        summary.add(sizes, BorderLayout.CENTER);
        panel.add(summary, BorderLayout.SOUTH);
        return panel;
    }

    private void loadPacks() {
        if (loadingPacks) return;
        loadingPacks = true;
        refreshPacks.setEnabled(false);
        packStatus.setText("Loading maps…");
        new SwingWorker<List<MapDownloads.Region>, Void>() {
            @Override protected List<MapDownloads.Region> doInBackground() throws Exception {
                return MapDownloads.catalogue();
            }

            @Override protected void done() {
                loadingPacks = false;
                refreshPacks.setEnabled(!busy);
                try {
                    List<MapDownloads.Region> result = get();
                    catalogue = result;
                    showInventory();
                    downloads.setRowCount(0);
                    for (var map : result) {
                        downloads.addRow(new Object[]{map, map.date(),
                                "%.1f MiB".formatted(map.bytes() / 1048576.0), map.installedMiB() + " MiB"});
                    }
                    packStatus.setToolTipText(null);
                    packStatus.setText(result.size() + " ready-made maps");
                } catch (InterruptedException ex) {
                    Thread.currentThread().interrupt();
                } catch (ExecutionException ex) {
                    packStatus.setText("Could not load maps. Try refreshing the list.");
                    packStatus.setToolTipText(errorMessage(ex.getCause()));
                }
            }
        }.execute();
    }

    private void scanCards() {
        if (scanning) return;
        scanning = true;
        scan.setEnabled(false);
        scan.setText("Scanning…");
        new SwingWorker<List<Path>, Void>() {
            @Override protected List<Path> doInBackground() throws Exception {
                return InstalledMaps.cards();
            }

            @Override protected void done() {
                cards.removeAllItems();
                try {
                    for (Path folder : get()) cards.addItem(folder);
                } catch (InterruptedException ex) {
                    Thread.currentThread().interrupt();
                } catch (ExecutionException ex) {
                    status.setText("Could not scan cards. Choose the navit folder with Browse.");
                }
                cards.setSelectedIndex(-1);
                cards.setToolTipText(cards.getItemCount() == 0 ? "No installations detected" : null);
                scanning = false;
                scan.setText("Rescan");
                scan.setEnabled(!busy);
                readInventory();
            }
        }.execute();
    }

    private void showInventory() {
        inventory.setRowCount(0);
        for (var map : installed)
            inventory.addRow(new Object[]{map.location(), map.name(), map.date() == null ? "Unknown" : map.date(),
                    map.availability(catalogue)});
    }

    private void readInventory() {
        long request = ++inventoryRequest;
        String path = existing.text.getText().strip();
        installed = List.of();
        showInventory();
        inventoryHeading.setText("Installed maps");
        if (path.isEmpty()) return;
        new SwingWorker<List<InstalledMaps.Entry>, Void>() {
            @Override protected List<InstalledMaps.Entry> doInBackground() throws Exception {
                return InstalledMaps.read(Path.of(path).toAbsolutePath().normalize());
            }

            @Override protected void done() {
                if (inventoryRequest != request) return;
                try {
                    installed = get();
                    showInventory();
                    inventoryHeading.setText(installed.isEmpty() ? "No maps found" : "Installed maps");
                } catch (InterruptedException ex) {
                    Thread.currentThread().interrupt();
                } catch (ExecutionException ex) {
                    inventoryHeading.setText("Could not read this Navit folder");
                }
            }
        }.execute();
    }

    private JComponent quickTab(Path scratch) {
        Form form = new Form();
        JComboBox<String> action = new JComboBox<>(new String[]{
                "Install Navit with a map", "Update Navit", "Replace main map", "Add or update a region"});
        JPanel devices = new JPanel(new BorderLayout(6, 0));
        cards.setPrototypeDisplayValue(Path.of("Navit Pocket"));
        cards.setRenderer(new DefaultListCellRenderer() {
            @Override public Component getListCellRendererComponent(JList<?> list, Object value, int index,
                                                                      boolean selected, boolean focused) {
                if (value == null) value = cards.getItemCount() == 0 ? "No installations detected" : "Choose a card";
                return super.getListCellRendererComponent(list, value, index, selected, focused);
            }
        });
        cards.addActionListener(event -> {
            if (scanning || cards.getSelectedIndex() < 0) return;
            existing.text.setText(cards.getSelectedItem().toString());
            if (action.getSelectedIndex() == 0) action.setSelectedIndex(1);
        });
        scan.addActionListener(event -> scanCards());
        devices.add(cards, BorderLayout.CENTER);
        devices.add(scan, BorderLayout.EAST);
        form.row("Cards", devices);
        form.row("Action", action);
        PathField parent = new PathField("Choose a folder or card for Navit", true, false);
        JLabel create = form.row("Install in", parent);
        JLabel edit = form.row("Navit folder", existing);
        Timer debounce = new Timer(300, event -> readInventory());
        debounce.setRepeats(false);
        existing.text.getDocument().addDocumentListener(new DocumentListener() {
            private void changed() {
                if (cards.getSelectedIndex() >= 0)
                    SwingUtilities.invokeLater(() -> {
                        if (cards.getSelectedItem() != null && !cards.getSelectedItem().toString().equals(existing.text.getText()))
                            cards.setSelectedIndex(-1);
                    });
                inventoryRequest++;
                inventory.setRowCount(0);
                debounce.restart();
            }
            public void insertUpdate(DocumentEvent event) { changed(); }
            public void removeUpdate(DocumentEvent event) { changed(); }
            public void changedUpdate(DocumentEvent event) { changed(); }
        });
        JTable current = new JTable(inventory);
        current.getTableHeader().setReorderingAllowed(false);
        current.getColumnModel().getColumn(0).setPreferredWidth(45);
        current.getColumnModel().getColumn(1).setPreferredWidth(208);
        current.getColumnModel().getColumn(3).setPreferredWidth(165);
        current.setRowHeight(current.getRowHeight() + 5);
        current.setPreferredScrollableViewportSize(new Dimension(480, current.getRowHeight() * 3));
        JPanel summary = new JPanel(new BorderLayout(0, 5));
        summary.add(inventoryHeading, BorderLayout.NORTH);
        summary.add(new JScrollPane(current), BorderLayout.CENTER);
        form.fill(summary);
        JPanel maps = new JPanel(new BorderLayout(0, 6));
        JPanel heading = new JPanel(new BorderLayout());
        heading.add(packStatus, BorderLayout.WEST);
        refreshPacks.addActionListener(event -> loadPacks());
        heading.add(refreshPacks, BorderLayout.EAST);
        maps.add(heading, BorderLayout.NORTH);
        packs.setSelectionMode(ListSelectionModel.SINGLE_SELECTION);
        packs.getTableHeader().setReorderingAllowed(false);
        packs.getColumnModel().getColumn(0).setPreferredWidth(230);
        packs.setRowHeight(packs.getRowHeight() + 6);
        packs.setPreferredScrollableViewportSize(new Dimension(480, packs.getRowHeight() * 10));
        JScrollPane list = new JScrollPane(packs);
        maps.add(list, BorderLayout.CENTER);
        form.fill(maps);
        JButton apply = new JButton();
        form.actions(apply);
        Runnable sync = () -> {
            int mode = action.getSelectedIndex();
            create.setVisible(mode == 0);
            parent.setVisible(mode == 0);
            edit.setVisible(mode != 0);
            existing.setVisible(mode != 0);
            summary.setVisible(mode != 0);
            maps.setVisible(mode != 1);
            if (mode == 0) cards.setSelectedIndex(-1);
            list.getViewport().setPreferredSize(new Dimension(480, packs.getRowHeight() * (mode == 0 ? 10 : 5)));
            list.revalidate();
            apply.setText(mode == 0 ? "Install" : (String) action.getSelectedItem());
            form.revalidate();
            form.repaint();
        };
        action.addActionListener(event -> sync.run());
        sync.run();
        apply.addActionListener(event -> validateAction(() -> {
            int mode = action.getSelectedIndex();
            Path target = (mode == 0 ? parent : existing).value();
            if (mode != 1 && packs.getSelectedRow() < 0)
                throw new IllegalArgumentException("Choose a map");
            MapDownloads.Region region = mode == 1 ? null
                    : (MapDownloads.Region) packs.getValueAt(packs.getSelectedRow(), 0);
            if (mode != 0) {
                String change = switch (mode) {
                    case 1 -> "Replace the app and its default configuration with this copy of Navit?";
                    case 2 -> "Replace the main map with " + region.name() + "?";
                    default -> "Install " + region.name() + " as an extra map, replacing any earlier copy?";
                };
                if (JOptionPane.showConfirmDialog(window, "Quit Navit before continuing.\n" + change + "\n" + target,
                        apply.getText(), JOptionPane.OK_CANCEL_OPTION) != JOptionPane.OK_OPTION) return;
            }
            runJob(apply.getText(), progress -> {
                if (!Files.isDirectory(target) || mode != 0 && !Files.isRegularFile(target.resolve("navit.exe")))
                    throw new IllegalArgumentException(mode == 0 ? parent.title : existing.title);
                if (mode == 0 && Files.exists(target.resolve("navit")))
                    throw new IllegalArgumentException("Navit already exists here. Choose an update or another folder.");
                if (mode == 1) return exporter.updateApp(target);
                Files.createDirectories(scratch);
                Path work = Files.createTempDirectory(scratch, "download-");
                try {
                    Path map = MapDownloads.download(region, work, progress);
                    progress.accept("Installing " + region.name() + "…");
                    return switch (mode) {
                        case 0 -> exporter.quickInstall(target, map, region.longitude(), region.latitude());
                        case 2 -> exporter.updateSd(map, target);
                        default -> exporter.addRegion(target, map, region.name());
                    };
                } finally {
                    FilesSupport.deleteTree(work);
                }
            }, result -> {
                if (mode == 0) existing.text.setText(result.toString());
                else readInventory();
                status.setText(switch (mode) {
                    case 0 -> "Open " + result.resolve("navit.exe");
                    case 1 -> "Updated Navit in " + target;
                    case 2 -> "Installed main map for " + region.name();
                    default -> "Choose " + region.name() + " in Settings > Maps";
                });
            });
        }));
        return padTab(form);
    }

    private JComponent installTab() {
        Form form = new Form();
        JComboBox<String> device = new JComboBox<>(new String[]{"Run from SD", "Copy to internal storage"});
        JComboBox<String> format = new JComboBox<>(new String[]{"Copyable folder", "SD card image"});
        PathField output = new PathField("Name the exported install", false, true);
        JSpinner card = new JSpinner(new SpinnerNumberModel(512, 192, 2047, 1));
        JSpinner internal = new JSpinner(new SpinnerNumberModel(1800, 1, 2047, 1));
        form.row("Map folder", installMap);
        form.row("Install mode", device);
        form.row("Export format", format);
        form.row("Card capacity (MiB)", card);
        JLabel internalLabel = form.row("Free space on device (MiB)", internal);
        internal.setVisible(false);
        internalLabel.setVisible(false);
        device.addActionListener(event -> {
            boolean show = device.getSelectedIndex() == 1;
            internal.setVisible(show);
            internalLabel.setVisible(show);
        });
        form.row("Export to", output);
        JButton export = new JButton("Export install");
        export.addActionListener(event -> validateAction(() -> {
            Path map = installMap.value();
            Path target = output.value();
            boolean sd = device.getSelectedIndex() == 0;
            boolean image = format.getSelectedIndex() == 1;
            int cardMiB = capacity(card);
            int internalMiB = capacity(internal);
            runJob("Exporting install", progress -> exporter.exportInstall(map, target, sd, image, cardMiB, internalMiB),
                    result -> status.setText("Exported " + result));
        }));
        form.actions(export);
        return padTab(form);
    }

    private JComponent updatesTab() {
        Form form = new Form();
        JComboBox<String> action = new JComboBox<>(new String[]{
            "Refresh saved map", "Export update card", "Update Run from SD"
        });
        JComboBox<String> format = new JComboBox<>(new String[]{"Copyable folder", "SD card image"});
        JSpinner card = new JSpinner(new SpinnerNumberModel(512, 192, 2047, 1));
        PathField newOutput = new PathField("Name the update output", false, true);
        PathField existing = new PathField("Choose the existing navit folder", true, false);
        form.row("Update action", action);
        form.row("Map folder", updateMap);
        JLabel formatLabel = form.row("Export format", format);
        JLabel cardLabel = form.row("Card capacity (MiB)", card);
        JLabel outputLabel = form.row("Save to", newOutput);
        JLabel existingLabel = form.row("Existing navit folder", existing);
        JLabel warning = new JLabel("Quit Navit before updating a card.");
        form.fill(warning);
        JButton start = new JButton();
        Runnable sync = () -> {
            int choice = action.getSelectedIndex();
            formatLabel.setVisible(choice == 1);
            format.setVisible(choice == 1);
            cardLabel.setVisible(choice == 1);
            card.setVisible(choice == 1);
            outputLabel.setVisible(choice != 2);
            newOutput.setVisible(choice != 2);
            existingLabel.setVisible(choice == 2);
            existing.setVisible(choice == 2);
            warning.setVisible(choice == 2);
            start.setText((String) action.getSelectedItem());
        };
        action.addActionListener(event -> sync.run());
        sync.run();
        start.addActionListener(event -> validateAction(() -> {
            Path map = updateMap.value();
            switch (action.getSelectedIndex()) {
                case 0 -> {
                    Path target = newOutput.value();
                    runJob("Refreshing saved map", progress -> builder.refresh(map, target, progress), this::mapBuilt);
                }
                case 1 -> {
                    Path target = newOutput.value();
                    boolean image = format.getSelectedIndex() == 1;
                    int cardMiB = capacity(card);
                    runJob("Exporting update card", progress -> exporter.exportUpdate(map, target, image, cardMiB),
                            result -> status.setText("Exported " + result));
                }
                case 2 -> {
                    Path install = existing.value();
                    runJob("Updating SD install", progress -> exporter.updateSd(map, install),
                            result -> status.setText("Updated " + result));
                }
                default -> throw new IllegalStateException("Choose an update action");
            }
        }));
        form.actions(start);
        return padTab(form);
    }

    private static int capacity(JSpinner spinner) throws java.text.ParseException {
        spinner.commitEdit();
        return (Integer) spinner.getValue();
    }

    private static JPanel padTab(JComponent content) {
        JPanel panel = new JPanel(new BorderLayout());
        panel.add(content, BorderLayout.NORTH);
        return panel;
    }

    private void useLocalDate() {
        if (!local.text.getText().isBlank()) {
            validateAction(() -> sourceDate.setText(Files.getLastModifiedTime(local.value()).toInstant()
                    .atZone(ZoneId.systemDefault()).toLocalDate().toString()));
        }
    }

    private void build() {
        validateAction(() -> {
            Path output = buildOutput.value();
            String selectedProfile = (String) profile.getSelectedItem();
            Set<String> selectedDetails = selectedProfile.equals("custom") ? Set.copyOf(customDetails) : null;
            String countryCode = country.getText().strip().toUpperCase(Locale.ROOT);
            final String explicitCountry = countryCode.isEmpty() ? null : countryCode;
            if (sourceMode.getSelectedIndex() == 0) {
                MapBuild.Region region = listing.getSelectedValue();
                if (region == null) {
                    throw new IllegalArgumentException("Choose a region");
                }
                runJob("Preparing extract", progress -> builder.buildRegion(region, output, selectedProfile,
                        selectedDetails, explicitCountry, progress), this::mapBuilt);
            } else {
                Path extract = local.value();
                LocalDate date = LocalDate.parse(sourceDate.getText().strip());
                runJob("Preparing local extract", progress -> builder.buildLocal(extract, date, output, selectedProfile,
                        selectedDetails, explicitCountry, progress), this::mapBuilt);
            }
        });
    }

    private void mapBuilt(Path map) {
        String parent = map.toAbsolutePath().getParent().toString();
        installMap.text.setText(parent);
        updateMap.text.setText(parent);
        status.setText("Built " + map);
    }

    private void syncSource() {
        boolean remote = sourceMode.getSelectedIndex() == 0;
        sourceCards.show(sources, remote ? "region" : "local");
        checkDownload.setEnabled(!busy && remote && listing.getSelectedValue() != null);
        buildMap.setEnabled(!busy && (!remote || listing.getSelectedValue() != null));
        String selectedProfile = (String) profile.getSelectedItem();
        boolean custom = "custom".equals(selectedProfile);
        var included = custom ? customDetails : MapBuild.PRESETS.get(selectedProfile);
        details.forEach((key, option) -> {
            option.setEnabled(!busy && custom);
            option.setSelected(included.contains(key));
        });
        downloadInfo.setText(sourceInfo == null ? " " : "Published " + sourceInfo.date() + "  ·  " + size(sourceInfo.size()));
        if (sourceInfo != null && sourceInfo.size() > 0) {
            long bytes = sourceInfo.size();
            double ratio = "car".equals(selectedProfile) ? 0.20 : 0.70;
            estimatedSize.setText("Estimated map " + size(Math.round(bytes * ratio)) + "  ·  Work space " + size(bytes * 10));
        } else {
            estimatedSize.setText(" ");
        }
    }

    private static String size(long bytes) {
        if (bytes < 0) {
            return "Size unavailable";
        }
        if (bytes < 1024 * 1024) {
            return String.format(Locale.ROOT, "%.1f KiB", bytes / 1024.0);
        }
        if (bytes < 1024L * 1024 * 1024) {
            return String.format(Locale.ROOT, "%.1f MiB", bytes / (1024.0 * 1024));
        }
        return String.format(Locale.ROOT, "%.1f GiB", bytes / (1024.0 * 1024 * 1024));
    }

    private void loadRegions(boolean refresh) {
        runJob("Loading regions", progress -> builder.regions(refresh), result -> {
            regions = result;
            filterRegions();
            status.setText(regions.size() + " regions available");
        });
    }

    private void filterRegions() {
        String query = search.getText().strip().toLowerCase(Locale.ROOT);
        MapBuild.Region previous = listing.getSelectedValue();
        regionModel.clear();
        for (MapBuild.Region region : regions) {
            if (region.label().toLowerCase(Locale.ROOT).contains(query)) {
                regionModel.addElement(region);
            }
        }
        if (previous != null) {
            listing.setSelectedValue(previous, true);
        }
    }

    private void checkSource() {
        MapBuild.Region region = listing.getSelectedValue();
        if (region != null) {
            runJob("Checking download", progress -> builder.inspect(region), info -> {
                sourceInfo = info;
                syncSource();
                status.setText(region.label());
            });
        }
    }

    private void setBusy(boolean working) {
        busy = working;
        setEnabled(tabs, !working);
        scan.setEnabled(!working && !scanning);
        refreshPacks.setEnabled(!working && !loadingPacks);
        progressBar.setVisible(working);
        progressBar.setIndeterminate(working);
        syncSource();
    }

    private static void setEnabled(Component component, boolean enabled) {
        component.setEnabled(enabled);
        if (component instanceof Container container && !(component instanceof JComboBox)
                && !(component instanceof JSpinner) && !(component instanceof JList)) {
            for (Component child : container.getComponents()) {
                setEnabled(child, enabled);
            }
        }
    }

    private <T> void runJob(String label, Job<T> action, Consumer<T> completed) {
        if (busy) {
            return;
        }
        setBusy(true);
        status.setText(label + "…");
        var progress = new DownloadProgress();
        Timer timer = new Timer(500, event -> progress.display(status, progressBar, System.nanoTime()));
        timer.start();
        new SwingWorker<T, Void>() {
            @Override
            protected T doInBackground() throws Exception {
                return action.run(progress);
            }

            @Override
            protected void done() {
                timer.stop();
                progressBar.setStringPainted(false);
                progressBar.setValue(0);
                setBusy(false);
                try {
                    completed.accept(get());
                } catch (InterruptedException ex) {
                    Thread.currentThread().interrupt();
                    status.setText("Job interrupted");
                } catch (ExecutionException ex) {
                    showError(ex.getCause());
                }
            }
        }.execute();
    }

    private void validateAction(Action action) {
        try {
            action.run();
        } catch (Exception ex) {
            showError(ex);
        }
    }

    private void showError(Throwable ex) {
        status.setText("Job could not finish");
        JOptionPane.showMessageDialog(window, errorMessage(ex), "Map Builder", JOptionPane.ERROR_MESSAGE);
    }

    private static String errorMessage(Throwable ex) {
        return ex.getMessage() == null ? ex.toString() : ex.getMessage();
    }

    @FunctionalInterface
    private interface Job<T> {
        T run(MapBuild.Progress progress) throws Exception;
    }

    @FunctionalInterface
    private interface Action {
        void run() throws Exception;
    }

    private final class PathField extends JPanel {
        private static final long serialVersionUID = 1L;
        private final JTextField text = new JTextField(30);
        private final JButton pick = new JButton("Browse…");
        private final String title;
        private JFileChooser chooser;

        private PathField(String title, boolean directory, boolean save) {
            this(title, directory, save, null);
        }

        private PathField(String title, boolean directory, boolean save, FileNameExtensionFilter filter) {
            super(new BorderLayout(5, 0));
            this.title = title;
            add(text, BorderLayout.CENTER);
            add(pick, BorderLayout.EAST);
            pick.addActionListener(event -> {
                if (chooser == null) {
                    chooser = new JFileChooser();
                    chooser.setDialogTitle(title);
                    if (directory) {
                        chooser.setFileSelectionMode(JFileChooser.DIRECTORIES_ONLY);
                    }
                    if (filter != null) {
                        chooser.setFileFilter(filter);
                    }
                }
                if (!text.getText().isBlank()) {
                    validateAction(() -> chooser.setSelectedFile(value().toFile()));
                }
                int result = save ? chooser.showSaveDialog(window) : chooser.showOpenDialog(window);
                if (result == JFileChooser.APPROVE_OPTION) {
                    text.setText(chooser.getSelectedFile().getAbsolutePath());
                    if (this == local) {
                        useLocalDate();
                    }
                }
            });
        }

        private Path value() {
            String path = text.getText().strip();
            if (path.isEmpty()) {
                throw new IllegalArgumentException(title);
            }
            return Path.of(path).toAbsolutePath().normalize();
        }
    }

    private static final class Form extends JPanel {
        private static final long serialVersionUID = 1L;
        private int row;

        private Form() {
            super(new GridBagLayout());
            setBorder(BorderFactory.createEmptyBorder(9, 12, 9, 12));
        }

        private JLabel row(String title, JComponent input) {
            JLabel label = new JLabel(title);
            label.setLabelFor(input instanceof MapBuilder.PathField field ? field.text : input);
            GridBagConstraints position = position(0, row);
            add(label, position);
            position = position(1, row++);
            position.fill = GridBagConstraints.HORIZONTAL;
            position.weightx = 1;
            add(input, position);
            return label;
        }

        private void fill(JComponent component) {
            GridBagConstraints position = position(0, row++);
            position.gridwidth = 2;
            position.fill = GridBagConstraints.HORIZONTAL;
            position.weightx = 1;
            add(component, position);
        }

        private void actions(JButton button) {
            JPanel panel = new JPanel(new FlowLayout(FlowLayout.TRAILING, 0, 0));
            panel.add(button);
            fill(panel);
        }

        private static GridBagConstraints position(int column, int row) {
            GridBagConstraints position = new GridBagConstraints();
            position.gridx = column;
            position.gridy = row;
            position.anchor = GridBagConstraints.LINE_START;
            position.insets = new Insets(3, 0, 3, 9);
            return position;
        }
    }
}
