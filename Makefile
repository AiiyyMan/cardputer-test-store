# Workshop: our own app store for the CardputerZero
#   make            build it
#   sudo make setup the first time: install it, and let it install apps
#                   (adds a root helper and a sudo rule for it)
#   sudo make install   install or update the Workshop itself in the launcher
#   sudo make uninstall take everything out again
#   make headless   build the scripted screenshot driver

CC      ?= cc
CFLAGS  ?= -O2
CFLAGS  += -std=c11 -Wall -Wextra
GAME    := src/main.c src/app.c src/gfx.c
HEADERS := $(wildcard src/*.h)
SCRIPTS := scripts/ws-common scripts/ws-sync scripts/ws-install scripts/ws-remove

all: workshop

workshop: $(GAME) src/plat_fb.c $(HEADERS)
	$(CC) $(CFLAGS) -o $@ $(GAME) src/plat_fb.c

headless: workshop-headless
workshop-headless: $(GAME) src/plat_headless.c $(HEADERS)
	$(CC) $(CFLAGS) -o $@ $(GAME) src/plat_headless.c

APPLAUNCH ?= /usr/share/APPLaunch

# Only the launcher's files, so the Workshop can update itself.
install: workshop
	install -d $(APPLAUNCH)/bin $(APPLAUNCH)/applications \
		$(APPLAUNCH)/share/images $(APPLAUNCH)/lib/workshop
	install -m 755 workshop $(APPLAUNCH)/bin/workshop
	install -m 644 workshop.desktop $(APPLAUNCH)/applications/workshop.desktop
	install -m 644 assets/workshop_100.png $(APPLAUNCH)/share/images/workshop_100.png
	install -m 755 $(SCRIPTS) $(APPLAUNCH)/lib/workshop/

# The one root part, and a sudo rule that lets the person running
# `sudo make setup` use it without a password. Nothing else gets root.
setup: install
	@test -n "$(SUDO_USER)" || { echo "run this as: sudo make setup"; exit 1; }
	install -m 755 -o root -g root scripts/workshop-helper /usr/local/sbin/workshop-helper
	echo '$(SUDO_USER) ALL=(root) NOPASSWD: /usr/local/sbin/workshop-helper' > workshop.sudoers
	visudo -cf workshop.sudoers
	install -m 440 -o root -g root workshop.sudoers /etc/sudoers.d/workshop
	$(RM) workshop.sudoers
	@echo "Workshop is in the launcher. Open it there."

uninstall:
	$(RM) $(APPLAUNCH)/bin/workshop $(APPLAUNCH)/applications/workshop.desktop \
		$(APPLAUNCH)/share/images/workshop_100.png
	$(RM) -r $(APPLAUNCH)/lib/workshop
	$(RM) /usr/local/sbin/workshop-helper /etc/sudoers.d/workshop

clean:
	$(RM) workshop workshop-headless workshop.sudoers

.PHONY: all headless install setup uninstall clean
