PYTHON ?= python3
.DEFAULT_GOAL := build
.PHONY: build prepare check test verify legacy clean help test-idf

build prepare check verify legacy clean test-idf:
	$(PYTHON) scripts/build.py $@

test: check
	node integration/tests/diag.cjs
	node integration/tests/health.cjs
	node integration/tests/token-test.mjs
	node integration/tests/web.cjs
	node integration/tests/wifi.cjs

help:
	@echo "make build    Build and verify the signed HW678 app in dist/firmware/"
	@echo "make prepare  Fetch the pinned SDK and prepare dependencies"
	@echo "make check    Check the SDK patch and local sources"
	@echo "make test     Check sources and run USB/Web tests with Node.js"
	@echo "make test-idf Run native C tests in Docker after building"
	@echo "make verify   Recheck local firmware hashes and OTA signature"
	@echo "make legacy   Build the older Alexa-only app into dist/legacy/"
	@echo "make clean    Remove generated build directories, keeping dependencies"
