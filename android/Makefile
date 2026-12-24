# Testes do nucleo do app (nao precisam do SDK do Android). O APK sai de ../tools/apk.sh.
BUILD ?= build
JAVAC ?= javac
SRC := $(wildcard core/src/org/fossstudio/emulator/core/*.java)

test: $(SRC) core/test/CoreTest.java core/test/Cli.java
	rm -rf "$(BUILD)/classes"
	$(JAVAC) -encoding UTF-8 --release 11 -Xlint:all -Werror -d "$(BUILD)/classes" $^
	java -cp "$(BUILD)/classes" CoreTest
	python3 -B core/test/test_cross.py "$(BUILD)/classes"

clean:
	rm -rf "$(BUILD)/classes"
.PHONY: test clean
