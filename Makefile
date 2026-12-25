# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      Makefile
#       Purpose :   Top level makefile : builds or cleans every application
#       Date :      11th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#		make / make build 	compile every app for the board
#		make clean 			remove every app's build directory
#		make list 			show the apps that will be processed
#		make emulators		build every app for the PC (SDL3), into build/<app>
#		make carts 			rebuild carts/*.cvc from carts/raw and carts/*.json
#		make tools 			build cvasm, cvdis and cvrun (into bin/)
#		make test 			the CPU's unit tests, and every cart through cvdis and cvasm
#
# *******************************************************************************************

APPS := $(patsubst %/Makefile,%,$(wildcard source/apps/*/Makefile))

.PHONY: build compile clean list emulators carts tools test

build compile clean:
	@for app in $(APPS); do \
		echo "==== $$app : $@ ====" ; \
		$(MAKE) -C $$app $(if $(filter build,$@),compile,$@) || exit 1; \
	done

emulators:
	@for app in $(APPS); do \
		echo "==== $$app : emulator ====" ; \
		$(MAKE) -C $$app emulator || exit 1; \
	done

list:
	@for app in $(APPS); do echo $$app; done

carts:
	python3 -I source/scripts/cvcart.py all carts

tools:
	$(MAKE) -C source/tools

test: tools
	$(MAKE) -C source/library/upd777/test
	$(MAKE) -C source/tools test
