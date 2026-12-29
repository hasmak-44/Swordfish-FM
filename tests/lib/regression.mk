# Read after the selected build's src/Makefile. Keep application objects in
# that build, and put the renamed entry point and test objects in private OUT.
ifneq ($(realpath $(top_srcdir)/tests),$(TESTS))
  $(error Run the tests from the selected build's source tree: $(abs_top_srcdir))
endif

native_objects = $(swordfish_OBJECTS) $(swordfish_preview_OBJECTS) $(swordfish_network_OBJECTS)
$(native_objects): Makefile $(top_builddir)/config.h
# Also protect builds configured without automatic header dependencies.
ifneq ($(filter depmode=none,$(CCDEPMODE) $(CXXDEPMODE)),)
  $(native_objects): $(addprefix $(srcdir)/,$(filter %.h %.cpp,$(EXTRA_DIST))) $(top_srcdir)/i18n.h
endif

test_source = $(TESTS)/$(TEST)-regression.cpp
test_flags = -UNDEBUG -include "$(TESTS)/lib/Assertions.h"
test_ldflags =
test_libs =

ifeq ($(TEST),preview)
  test_objects = Preview.$(OBJEXT) AppLogger.$(OBJEXT)
  test_targets = $(test_objects) swordfish-preview$(EXEEXT)
  test_flags += $(PREVIEW_WORKER_CFLAGS)
  test_libs = $(swordfish_preview_LDADD)
else ifeq ($(TEST),search-engine)
  test_objects = SearchEngine.$(OBJEXT)
  test_targets = $(test_objects)
  test_flags += -Wextra
else ifeq ($(TEST),custom-actions)
  test_objects = CustomActions.$(OBJEXT)
  test_targets = $(test_objects)
  test_flags += -Wextra
else ifeq ($(TEST),system-integration)
  test_flags += -Wextra
  test_objects = "$(OUT)/integration.o"
else ifeq ($(TEST),network-discovery)
  # This fixture includes NetworkDiscovery.cpp to exercise its internal helpers.
  test_targets = swordfish-network$(EXEEXT)
else
  test_targets = swordfish$(EXEEXT)
  test_objects = "$(OUT)/main.o" $(filter-out main.$(OBJEXT),$(swordfish_OBJECTS))
  test_libs = $(swordfish_LDADD) -ldl
  ifeq ($(TEST),archive-folder)
    test_ldflags = -Wl,--wrap=fstatvfs -Wl,--wrap=archive_read_data_block \
                   -Wl,--wrap=archive_read_next_header -Wl,--wrap=utimensat \
                   -Wl,--wrap=syscall -Wl,--wrap=renameat -Wl,--wrap=linkat
  else ifeq ($(TEST),portable-profile)
    test_source = $(TESTS)/portable-profile-guard-regression.cpp
    test_targets += swordfish-network$(EXEEXT)
    test_ldflags = -Wl,--wrap=syscall -Wl,--wrap=rename -Wl,--wrap=link -Wl,--wrap=open
  else ifeq ($(TEST),search-window)
    test_ldflags = -Wl,--wrap=_ZN2FX5FXApp15beginWaitCursorEv -Wl,--wrap=_ZN2FX5FXApp13endWaitCursorEv \
                   -Wl,--wrap=readdir -Wl,--wrap=closedir -Wl,--wrap=setmntent
  else ifeq ($(TEST),file-containment)
    test_ldflags = -Wl,--wrap=openat -Wl,--wrap=statx -Wl,--wrap=readlink -Wl,--wrap=symlink
  else ifeq ($(TEST),filename-identity)
    test_ldflags = -Wl,--wrap=open -Wl,--wrap=fopen
  else ifeq ($(TEST),file-copy)
    test_ldflags = -Wl,--wrap=open -Wl,--wrap=fstat -Wl,--wrap=ftruncate \
                   -Wl,--wrap=fdatasync -Wl,--wrap=close -Wl,--wrap=lstat -Wl,--wrap=openat \
                   -Wl,--wrap=opendir -Wl,--wrap=readdir -Wl,--wrap=closedir -Wl,--wrap=chmod
  endif
endif

.PHONY: regression-compilers regression
regression-compilers:
	@printf '%s %s\n' '$(firstword $(CC))' '$(firstword $(CXX))' >"$(OUT)/compilers"

regression: $(test_targets)
ifneq ($(filter swordfish$(EXEEXT),$(test_targets)),)
	objcopy --redefine-sym main=swordfish_main main.$(OBJEXT) "$(OUT)/main.o"
endif
ifeq ($(TEST),system-integration)
	$(CXXCOMPILE) -Wall -Wextra -Werror -fsyntax-only "$(srcdir)/swordfish-command-link.cpp"
	$(CXXCOMPILE) -Wall -Wextra -USWORDFISH_COMMAND_LINK_HELPER \
	  '-DSWORDFISH_COMMAND_LINK_HELPER="/nonexistent/swordfish-command-link"' \
	  -c "$(srcdir)/SystemIntegration.cpp" -o "$(OUT)/integration.o"
endif
	$(CXXCOMPILE) $(test_flags) -c "$(test_source)" -o "$(OUT)/regression.o"
	$(CXXLD) $(AM_CXXFLAGS) $(CXXFLAGS) $(AM_LDFLAGS) $(LDFLAGS) $(test_ldflags) \
	  -o "$(OUT)/regression" "$(OUT)/regression.o" $(test_objects) $(test_libs) $(LIBS)
