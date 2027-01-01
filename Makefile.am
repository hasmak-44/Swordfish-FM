dist_man_MANS = swordfish.1 swordfish-open.1 swordfish-network.1 swordfish-preview.1

if XFEAUTOMOUNTER
SUBDIRS = po m4 src automount icons
else
SUBDIRS = po m4 src icons
endif

DIST_SUBDIRS = po m4 src automount icons

rcdir = $(prefix)/share/swordfish
rc_DATA = swordfishrc
manualdir = $(rcdir)/manual
dist_manual_DATA = docs/manual/index.html
manualimagesdir = $(manualdir)/images
dist_manualimages_DATA = docs/manual/images/workspace.png docs/manual/images/annotated-workspace.png \
                        docs/manual/images/welcome.png docs/manual/images/preferences.png \
                        docs/manual/images/context-menu.png docs/manual/images/mouse-and-keyboard.svg \
                        docs/manual/images/copy-vs-move.svg
appicondir = $(rcdir)/app-icon
dist_appicon_DATA = app-icon/swordfish-folder-256.png app-icon/swordfish-folder-512.png app-icon/swordfish-folder-512.jpg \
                    app-icon/swordfish-circle-256.png app-icon/swordfish-circle-512.png app-icon/swordfish-circle-512.jpg \
                    app-icon/swordfish-shield-256.jpg app-icon/swordfish-shield-512.jpg
texturedir = $(rcdir)/textures
dist_texture_DATA = textures/brick.png textures/brushed-metal.png textures/canvas.png textures/concrete.png \
                    textures/cork.png textures/linen.png textures/paper.png textures/pebbles.png \
                    textures/planks.png textures/slate.png textures/autumn-leaves.png textures/canyon-strata.png \
                    textures/carbon-fiber.png textures/marble.png
texturefabricdir = $(texturedir)/Fabric
dist_texturefabric_DATA = textures/Fabric/Brown-Leather.png textures/Fabric/Denim-Fabric-03.png \
                          textures/Fabric/Hessian-230.png textures/Fabric/Hessian-380.png \
                          textures/Fabric/Knitted-Fleece.png textures/Fabric/Ribbed-Corduroy.png
texturewooddir = $(texturedir)/Wood
dist_texturewood_DATA = textures/Wood/American-Walnut-Veneer.png textures/Wood/Bamboo-Veneer.png \
                        textures/Wood/Cherry-Veneer.png textures/Wood/Fine-Grained-Wood.png \
                        textures/Wood/Hinoki-Planks.png textures/Wood/Oak-Veneer-01.png \
                        textures/Wood/Olive-Veneer.png
texturenaturedir = $(texturedir)/Nature
dist_texturenature_DATA = textures/Nature/Clean-Pebbles.png textures/Nature/Coast-Sand-02.png \
                          textures/Nature/Dark-Rock.png textures/Nature/Dry-River-Pebbles.png \
                          textures/Nature/Granite-Tile-03.png textures/Nature/Pine-Bark.png
texturemetaldir = $(texturedir)/Metal
dist_texturemetal_DATA = textures/Metal/Corrugated-Iron-02.png textures/Metal/Rust-Coarse-01.png
patternfabricdir = $(rcdir)/patterns/Fabric
dist_patternfabric_DATA = patterns/Fabric/Curly-Teddy-Checkered.png patterns/Fabric/Fabric-Pattern-05.png \
                          patterns/Fabric/Fabric-Pattern-07.png patterns/Fabric/Faux-Fur-Geometric.png \
                          patterns/Fabric/Floral-Jacquard.png patterns/Fabric/Gingham-Check.png \
                          patterns/Fabric/Poly-Wool-Herringbone.png patterns/Fabric/Quatrefoil-Jacquard-Fabric.png \
                          patterns/Fabric/Waffle-Pique-Cotton.png
patternmasonrydir = $(rcdir)/patterns/Masonry
dist_patternmasonry_DATA = patterns/Masonry/Blue-Floor-Tiles-01.png patterns/Masonry/Brick-Crosswalk.png \
                           patterns/Masonry/Brick-Floor.png patterns/Masonry/Brown-Floor-Tiles.png \
                           patterns/Masonry/Checkered-Pavement-Tiles.png patterns/Masonry/Interior-Tiles.png \
                           patterns/Masonry/Patterned-Terracotta-Tiling.png patterns/Masonry/Rectangular-Facade-Tiles.png \
                           patterns/Masonry/Terracotta-Floor-Tiles.png patterns/Masonry/Terrazzo-Tiles.png
patternparquetdir = $(rcdir)/patterns/Parquet
dist_patternparquet_DATA = patterns/Parquet/Diagonal-Parquet.png patterns/Parquet/Herringbone-Parquet.png
themeassetlicensesdir = $(rcdir)
dist_themeassetlicenses_DATA = docs/cc0-theme-assets.md
themedir = $(rcdir)/themes
dist_theme_DATA = themes/arctic-aurora.swordfish-theme themes/autumn-leaves.swordfish-theme \
                  themes/carbon-fiber.swordfish-theme themes/desert-canyon.swordfish-theme \
                  themes/desert-dusk.swordfish-theme themes/forest-mist.swordfish-theme \
                  themes/graphite-copper.swordfish-theme themes/indigo-weave.swordfish-theme \
                  themes/linen-sage.swordfish-theme themes/midnight-tide.swordfish-theme \
                  themes/ocean-depth.swordfish-theme themes/porcelain-blue.swordfish-theme \
                  themes/red-green-accessible-dark.swordfish-theme \
                  themes/red-green-accessible-light.swordfish-theme themes/rose-quartz.swordfish-theme \
                  themes/warm-parchment.swordfish-theme
preferencesicondir = $(rcdir)/icons/preferences
dist_preferencesicon_DATA = icons/preferences/pref-general.svg icons/preferences/pref-panels.svg \
    icons/preferences/pref-filelist.svg icons/preferences/pref-fileops.svg \
    icons/preferences/pref-appearance.svg icons/preferences/pref-language.svg \
    icons/preferences/pref-programs.svg icons/preferences/pref-keybindings.svg \
    icons/preferences/pref-customactions.svg icons/preferences/pref-system.svg \
    icons/preferences/pref-general.png icons/preferences/pref-general-selected.png \
    icons/preferences/pref-panels.png icons/preferences/pref-panels-selected.png \
    icons/preferences/pref-filelist.png icons/preferences/pref-filelist-selected.png \
    icons/preferences/pref-fileops.png icons/preferences/pref-fileops-selected.png \
    icons/preferences/pref-appearance.png icons/preferences/pref-appearance-selected.png \
    icons/preferences/pref-language.png icons/preferences/pref-language-selected.png \
    icons/preferences/pref-programs.png icons/preferences/pref-programs-selected.png \
    icons/preferences/pref-keybindings.png icons/preferences/pref-keybindings-selected.png \
    icons/preferences/pref-customactions.png icons/preferences/pref-customactions-selected.png \
    icons/preferences/pref-system.png icons/preferences/pref-system-selected.png
pkdir = $(prefix)/share/polkit-1/actions

# Automake's dist tar uses -h, which turns the icon themes' alias symlinks
# into thousands of hardlinked copies; keep them as symlinks.
am__tar = $${TAR-tar} --format=posix -cf - "$$tardir"

EXTRA_DIST = autogen.sh swordfish-open README.md CHANGELOG.md install-swordfish-system.sh iconlinks.sh i18n.h org.swordfish.root.policy.in.in \
             portable/AppRun portable/Dockerfile portable/build-portable-in-container portable/build-portable.sh portable/README.md \
             portable/network-discovery-diagnostic.py \
             docs/testing/TEST-PROCEDURE.txt docs/testing/TEST-PROCEDURE-TEMPLATE.txt \
             tests/README.md tests/run-all.sh tests/ci-wait.sh tests/lib/runner.sh tests/lib/with-wm.sh \
             tests/lib/regression.mk tests/lib/Assertions.h tests/lib/TestDeadline.h tests/lib/FailureFixtures.h \
             tests/preview-regression.cpp tests/run-preview-regression.sh \
             tests/network-discovery-regression.cpp tests/run-network-discovery-regression.sh \
             tests/folder-expansion-regression.cpp tests/run-folder-expansion-regression.sh \
             tests/search-engine-regression.cpp tests/run-search-engine-regression.sh \
             tests/search-window-regression.cpp tests/run-search-window-regression.sh \
             tests/theme-workflow-regression.cpp tests/run-theme-workflow-regression.sh \
             tests/system-integration-regression.cpp tests/run-system-integration-regression.sh \
             tests/custom-actions-regression.cpp tests/run-custom-actions-regression.sh \
             tests/custom-actions-ui-regression.cpp tests/run-custom-actions-ui-regression.sh \
             tests/portable-profile-guard-regression.cpp tests/portable-profile-ui-regression.py \
             tests/run-portable-profile-regression.sh \
             tests/run-command-link-regression.sh \
             tests/archive-folder-regression.cpp tests/run-archive-folder-regression.sh \
             tests/launch-error-regression.cpp tests/run-launch-error-regression.sh \
             tests/file-copy-regression.cpp tests/run-file-copy-regression.sh \
             tests/clipboard-regression.cpp tests/run-clipboard-regression.sh \
             tests/filename-identity-regression.cpp tests/run-filename-identity-regression.sh \
             tests/properties-regression.cpp tests/run-properties-regression.sh \
             tests/buffer-safety-regression.cpp tests/run-buffer-safety-regression.sh \
             tests/file-containment-regression.cpp tests/run-file-containment-regression.sh \
             tests/owned-children-regression.cpp tests/run-owned-children-regression.sh \
             tests/lifetime-regression.cpp tests/run-lifetime-regression.sh \
             tests/run-portable-deb-regression.sh tests/icon-links-regression.py \
             tests/network-discovery-diagnostic-test.py \
             tests/fake-remote-directory.py tests/fake-swordfish-network.sh tests/native-directory-helper-regression.py \
             tests/portable-launcher-regression.py textures/generate-textures.py icons/preferences/render-icons.py \
             ABOUT-NLS TODO BUGS swordfishrc.in *.desktop.in.in \
             icons/system-icon-map.txt icons/apps/*/apps/*.png icons/apps-scalable/*.svg \
             icons/branding/masters icons/default-theme/*.png icons/desktop_menu_primary \
             icons/panel_tray_alternative icons/panel_tray_primary

desktopdir = $(prefix)/share/applications
desktop_in_files = swordfish.desktop.in
desktop_DATA = $(desktop_in_files:.desktop.in=.desktop)
bin_SCRIPTS = swordfish-open

polkit_action_in_in_FILES = org.swordfish.root.policy.in.in
polkit_action_in_FILES = org.swordfish.root.policy.in
polkit_action_FILES = $(polkit_action_in_FILES:.policy.in=.policy)
polkit_actiondir = $(datadir)/polkit-1/actions
if INSTALL_POLKIT_ACTIONS
  polkit_action_DATA = $(polkit_action_FILES)
endif

do_subst = sed -e 's,[@]bindir[@],$(bindir),g'

swordfish.desktop: swordfish.desktop.in Makefile
	$(AM_V_GEN)$(MSGFMT) --desktop -d $(top_srcdir)/po --template $< -o $@

org.swordfish.root.policy: org.swordfish.root.policy.in Makefile
	$(AM_V_GEN)$(MSGFMT) --xml -d $(top_srcdir)/po --template $< -o $@

org.swordfish.root.policy.in: org.swordfish.root.policy.in.in Makefile
	$(do_subst) < org.swordfish.root.policy.in.in > org.swordfish.root.policy.in

dist-hook:
	cd po && $(MAKE) update-po
	cp po/*.po* $(distdir)/po
	rm -rf $(distdir)/po/*~

install-data-hook:
	$(MKDIR_P) $(DESTDIR)$(rcdir)
	$(MKDIR_P) $(DESTDIR)$(rcdir)/icons/default-theme
	test -f $(DESTDIR)$(rcdir)/swordfishrc || touch $(DESTDIR)$(rcdir)/swordfishrc
	bash $(top_srcdir)/iconlinks.sh $(top_srcdir) $(DESTDIR)$(rcdir)
if INSTALL_POLKIT_ACTIONS
	$(MKDIR_P) $(DESTDIR)$(pkdir)
	cp org.swordfish.root.policy $(DESTDIR)$(pkdir)
endif

uninstall-hook:
	rm -rf $(DESTDIR)$(rcdir)
if INSTALL_POLKIT_ACTIONS
	rm -f $(DESTDIR)$(pkdir)/org.swordfish.root.policy
endif

ACLOCAL_AMFLAGS = -I m4
