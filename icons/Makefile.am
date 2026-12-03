icondir=$(datadir)/swordfish/icons
icon_DATA = system-icon-map.txt

# Freedesktop themes are copied as whole trees so their alias symlinks stay
# links; listing the files as DATA would install every alias as a full copy.
ICON_THEMES = GNOME-Human GNOME-Brave GNOME-Wise GNOME-Wine GNOME-Dust \
              gnome-colors-common gnome elementary-xfce

EXTRA_DIST = $(ICON_THEMES)

install-data-local:
	$(MKDIR_P) $(DESTDIR)$(icondir)
	for theme in $(ICON_THEMES); do \
	    rm -rf "$(DESTDIR)$(icondir)/$$theme" || exit 1; \
	    (cd $(srcdir) && tar -cf - "$$theme") | \
	        (cd "$(DESTDIR)$(icondir)" && tar -xf - --no-same-owner --no-same-permissions) || exit 1; \
	    chmod -R u+rwX,go+rX,go-w "$(DESTDIR)$(icondir)/$$theme" || exit 1; \
	done

uninstall-local:
	for theme in $(ICON_THEMES); do rm -rf "$(DESTDIR)$(icondir)/$$theme"; done

SUBDIRS=branding apps apps-scalable default-theme
