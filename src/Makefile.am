AUTOMAKE_OPTIONS = subdir-objects

bin_PROGRAMS = swordfish swfa swfi swfp swfw swordfish-preview swordfish-network
libexec_PROGRAMS = swordfish-command-link

swordfish_command_link_SOURCES = swordfish-command-link.cpp
swordfish_command_link_LDFLAGS = -Wl,--as-needed
swordfish_command_link_LDADD =

swordfish_network_SOURCES = NetworkDiscovery.cpp
swordfish_network_LDADD = $(PREVIEW_LIBS)
swordfish_network_LDFLAGS = -Wl,--as-needed

swordfish_preview_SOURCES = PreviewWorker.cpp
swordfish_preview_CPPFLAGS = $(AM_CPPFLAGS) $(PREVIEW_WORKER_CFLAGS)
swordfish_preview_LDADD = $(PREVIEW_WORKER_LIBS)

swordfish_SOURCES = ../st/x.c \
              ../st/st.c \
              AppLogger.cpp \
              BackgroundImage.cpp \
              CustomActions.cpp \
              CustomActionsUI.cpp \
              Preview.cpp \
              RemoteDirectory.cpp \
              icons.cpp \
			  startupnotification.cpp \
			  xfeutils.cpp \
			  ArchInputDialog.cpp \
			  BookmarkDialog.cpp \
			  BrowseInputDialog.cpp \
			  ColorSelector.cpp \
              ColorTools.cpp \
			  ComboBox.cpp \
			  CommandWindow.cpp \
			  ConnectDialog.cpp \
			  DialogBox.cpp \
			  DirHistBox.cpp \
			  DirList.cpp \
			  DirPanel.cpp \
			  ExecuteBox.cpp \
			  Execution.cpp \
			  ExtractProgress.cpp \
              File.cpp \
			  FileDialog.cpp \
			  FileDict.cpp \
			  FileList.cpp \
			  FilePanel.cpp \
			  FontDialog.cpp \
			  HistInputDialog.cpp \
			  IconList.cpp \
			  InputDialog.cpp \
			  KeyBindings.cpp \
			  KeyBindingsDialog.cpp \
			  MessageBox.cpp \
			  OverwriteBox.cpp \
			  PathLinker.cpp \
			  Places.cpp \
			  Preferences.cpp \
			  ProfileBackup.cpp \
              Theme.cpp \
              ThemeEditor.cpp \
              Transfer.cpp \
			  SystemIcons.cpp \
              SystemIntegration.cpp \
              Properties.cpp \
			  RenameDialog.cpp \
			  FileSearch.cpp \
			  SearchEngine.cpp \
			  StringList.cpp \
			  TabButtons.cpp \
			  TextLabel.cpp \
			  TextWindow.cpp \
			  XFileExplorer.cpp \
              main.cpp

if STARTUPNOTIFY
swordfish_SOURCES += ../libsn/sn-common.c  \
              ../libsn/sn-launchee.c \
              ../libsn/sn-launcher.c \
              ../libsn/sn-list.c \
              ../libsn/sn-monitor.c \
              ../libsn/sn-util.c \
              ../libsn/sn-xmessages.c \
              ../libsn/sn-xutils.c
endif

swordfish_LDADD = @LIBINTL@ -lutil


swfa_SOURCES = ../st/x.c \
              BackgroundImage.cpp \
              Theme.cpp \
              ../st/st.c \
              AppLogger.cpp \
              Preview.cpp \
              RemoteDirectory.cpp \
			  SystemIcons.cpp \
              icons.cpp \
			  startupnotification.cpp \
			  xfeutils.cpp \
			  ComboBox.cpp \
              CommandWindow.cpp \
			  DialogBox.cpp \
 			  DirHistBox.cpp \
			  DirList.cpp \
			  ExtractProgress.cpp \
			  File.cpp \
              FileDialog.cpp \
              FileDict.cpp \
              FileList.cpp \
			  HistInputDialog.cpp \
			  IconList.cpp \
              InputDialog.cpp \
              MessageBox.cpp \
              OverwriteBox.cpp \
			  PathLinker.cpp \
			  StringList.cpp \
			  TextLabel.cpp \
              XFileArchive.cpp

if STARTUPNOTIFY
swfa_SOURCES += ../libsn/sn-common.c  \
              ../libsn/sn-launchee.c \
              ../libsn/sn-launcher.c \
              ../libsn/sn-list.c \
              ../libsn/sn-monitor.c \
              ../libsn/sn-util.c \
              ../libsn/sn-xmessages.c \
              ../libsn/sn-xutils.c
endif

swfa_LDADD = @LIBINTL@ -lutil


swfi_SOURCES = ../st/x.c \
              BackgroundImage.cpp \
              Theme.cpp \
              ../st/st.c \
              AppLogger.cpp \
              Preview.cpp \
              RemoteDirectory.cpp \
			  SystemIcons.cpp \
              icons.cpp \
			  startupnotification.cpp \
			  xfeutils.cpp \
			  ComboBox.cpp \
              CommandWindow.cpp \
			  DialogBox.cpp \
			  DirList.cpp \
 			  DirHistBox.cpp \
			  ExtractProgress.cpp \
			  File.cpp \
              FileDialog.cpp \
              FileDict.cpp \
              FileList.cpp \
			  HistInputDialog.cpp \
			  IconList.cpp \
              InputDialog.cpp \
              MessageBox.cpp \
              OverwriteBox.cpp \
 			  PathLinker.cpp \
 			  StringList.cpp \
 			  TextLabel.cpp \
              XFileImage.cpp

if STARTUPNOTIFY
swfi_SOURCES += ../libsn/sn-common.c  \
              ../libsn/sn-launchee.c \
              ../libsn/sn-launcher.c \
              ../libsn/sn-list.c \
              ../libsn/sn-monitor.c \
              ../libsn/sn-util.c \
              ../libsn/sn-xmessages.c \
              ../libsn/sn-xutils.c
endif

swfi_LDADD = @LIBINTL@ -lutil


swfp_SOURCES = ../st/x.c \
              BackgroundImage.cpp \
              Theme.cpp \
              ../st/st.c \
              AppLogger.cpp \
              Preview.cpp \
              RemoteDirectory.cpp \
			  SystemIcons.cpp \
              icons.cpp \
			  startupnotification.cpp \
			  xfeutils.cpp \
			  ComboBox.cpp \
              CommandWindow.cpp \
			  DialogBox.cpp \
 			  DirHistBox.cpp \
			  DirList.cpp \
			  ExtractProgress.cpp \
			  File.cpp \
              FileDialog.cpp \
              FileDict.cpp \
              FileList.cpp \
			  HistInputDialog.cpp \
			  IconList.cpp \
              InputDialog.cpp \
              MessageBox.cpp \
              OverwriteBox.cpp \
			  PathLinker.cpp \
			  StringList.cpp \
			  TextLabel.cpp \
              XFilePackage.cpp

if STARTUPNOTIFY
swfp_SOURCES += ../libsn/sn-common.c  \
              ../libsn/sn-launchee.c \
              ../libsn/sn-launcher.c \
              ../libsn/sn-list.c \
              ../libsn/sn-monitor.c \
              ../libsn/sn-util.c \
              ../libsn/sn-xmessages.c \
              ../libsn/sn-xutils.c
endif

swfp_LDADD = @LIBINTL@ -lutil
	  

swfw_SOURCES = ../st/x.c \
              BackgroundImage.cpp \
              Theme.cpp \
              ../st/st.c \
              AppLogger.cpp \
              Preview.cpp \
              RemoteDirectory.cpp \
			  SystemIcons.cpp \
              icons.cpp \
			  startupnotification.cpp \
			  xfeutils.cpp \
			  ComboBox.cpp \
			  ColorSelector.cpp \
              ColorTools.cpp \
			  CommandWindow.cpp \
			  DialogBox.cpp \
 			  DirHistBox.cpp \
			  DirList.cpp \
			  ExtractProgress.cpp \
			  File.cpp \
              FileDialog.cpp \
			  FileDict.cpp \
              FileList.cpp \
			  FontDialog.cpp \
			  HistInputDialog.cpp \
			  IconList.cpp \
              InputDialog.cpp \
			  MessageBox.cpp \
              OverwriteBox.cpp \
			  PathLinker.cpp \
			  StringList.cpp \
			  TextLabel.cpp \
              WriteWindow.cpp \
              XFileWrite.cpp

if STARTUPNOTIFY
swfw_SOURCES += ../libsn/sn-common.c  \
              ../libsn/sn-launchee.c \
              ../libsn/sn-launcher.c \
              ../libsn/sn-list.c \
              ../libsn/sn-monitor.c \
              ../libsn/sn-util.c \
              ../libsn/sn-xmessages.c \
              ../libsn/sn-xutils.c
endif

swfw_LDADD = @LIBINTL@ -lutil

				


localedir = $(datadir)/locale

AM_CPPFLAGS = -I. -I$(top_srcdir) -I$(top_srcdir)/intl \
             -DSWORDFISH_COMMAND_LINK_HELPER=\"$(libexecdir)/swordfish-command-link\"
DEFS = -DLOCALEDIR=\"$(localedir)\" @DEFS@

EXTRA_DIST =  ../libsn/sn-common.h	\
	          ../libsn/sn-internals.h \
	          ../libsn/sn-launchee.h \
			  ../libsn/sn-launcher.h \
	          ../libsn/sn-list.h \
	          ../libsn/sn-monitor.h \
	          ../libsn/sn-util.h \
	          ../libsn/sn-xmessages.h \
			  ../libsn/sn-xutils.h \
			  ../libsn/sn.h \
			  ../st/arg.h \
			  ../st/config.h \
              ../st/st.c \
              ../st/st.h \
			  ../st/win.h \
              ../st/x.c \
			  ../st/x.h \
			  xfedefs.h \
              AppLogger.h \
              CustomActions.h \
              CustomActionsUI.h \
              BackgroundEffect.h \
              BackgroundImage.h \
              Theme.h \
              ThemeEditor.h \
              DragPreview.h \
              Preview.h \
              RemoteDirectory.h \
              SystemIcons.h \
              help.h \
              icons.h \
			  startupnotification.h \
			  xfeutils.h \
			  foxhacks.cpp \
			  moderncontrols.cpp \
			  ArchInputDialog.h \
			  BookmarkDialog.h \
			  BrowseInputDialog.h \
			  ColorSelector.h \
              ColorTools.h \
			  ComboBox.h \
			  CommandWindow.h \
			  ConnectDialog.h \
			  DialogBox.h \
			  DirHistBox.h \
			  DirList.h \
			  DirPanel.h \
			  ExecuteBox.h \
			  Execution.h \
              File.h \
			  FileDialog.h \
			  FileDict.h \
			  FileList.h \
			  FilePanel.h \
			  FontDialog.h \
			  HistInputDialog.h \
			  IconList.h \
			  InputDialog.h \
			  KeyBindings.h \
			  KeyBindingsDialog.h \
			  MessageBox.h \
			  OverwriteBox.h \
			  PathLinker.h \
			  Places.h \
			  Properties.h \
			  Preferences.h \
              SystemIntegration.h \
			  RenameDialog.h \
			  FileSearch.h \
			  SearchEngine.h \
			  StringList.h \
			  TabButtons.h \
			  TextLabel.h \
			  TextWindow.h \
              Transfer.h \
			  WriteWindow.h \
			  XFileExplorer.h \
			  XFileArchive.h \
			  XFileImage.h \
			  XFilePackage.h \
			  XFileWrite.h
