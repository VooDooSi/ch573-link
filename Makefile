# Builds the firmware; does not flash.
all :
	$(MAKE) -C stub
	$(MAKE) -C firmware

# The finished firmware of the repository.
dist : all
	cp firmware/main.bin dist/ch573-link.bin

clean :
	$(MAKE) -C stub clean
	$(MAKE) -C firmware clean

# On the computer, without a module. Needs gcc and Node.js.
test :
	gcc -Wall -Itests/host -Icommon tests/test_settings.c common/secure.c -o tests/test_settings.exe
	tests/test_settings.exe
	gcc -O2 -Wall -Icommon tests/test_x25519.c common/x25519.c -o tests/test_x25519.exe
	tests/test_x25519.exe
	node tests/test_web.mjs

.PHONY : all dist clean test
