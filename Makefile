# Project-specific configuration
PROJECT := zehnder-comfoair-q
# Default board
BOARD := m5stack-atoms3

include Makefile.common

.PHONY: test
test: check-uv ## Run host C++ startup/feedback regression tests (no device needed).
	uv run --with esphome==$(ESPHOME_VERSION) python tests/test_startup.py

.PHONY: test-co2
test-co2: ## Run standalone CO2, installer settings and error tests.
	@set -e; dir=$$(mktemp -d); trap 'rm -rf "$$dir"' EXIT; \
	for test in co2_control installer_settings active_errors; do \
	  $${CXX:-c++} -std=c++17 -Wall -Wextra -Werror -pedantic tests/$${test}_test.cpp -o "$$dir/$$test"; \
	  "$$dir/$$test"; \
	done

test: test-co2
