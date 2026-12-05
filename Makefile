CC ?= gcc
CFLAGS ?= -std=c11 -Wall -Wextra -Wpedantic -O2
CFLAGS += -pthread
CPPFLAGS ?= -D_POSIX_C_SOURCE=200809L -D_DEFAULT_SOURCE -Iinclude -Isrc

PKG_CONFIG ?= pkg-config
CURL_CFLAGS := $(shell $(PKG_CONFIG) --cflags libcurl 2>/dev/null)
CURL_LIBS := $(shell $(PKG_CONFIG) --libs libcurl 2>/dev/null)
CJSON_CFLAGS := $(shell $(PKG_CONFIG) --cflags libcjson 2>/dev/null)
CJSON_LIBS := $(shell $(PKG_CONFIG) --libs libcjson 2>/dev/null)
SQLITE_CFLAGS := $(shell $(PKG_CONFIG) --cflags sqlite3 2>/dev/null)
SQLITE_LIBS := $(shell $(PKG_CONFIG) --libs sqlite3 2>/dev/null)

ifeq ($(strip $(CURL_LIBS)),)
CURL_CFLAGS :=
CURL_LIBS := -lcurl
endif

ifeq ($(strip $(CJSON_LIBS)),)
ifneq ($(wildcard $(HOME)/.local/usr/include/cjson/cJSON.h),)
CJSON_CFLAGS := -I$(HOME)/.local/usr/include
CJSON_LIBS := -L$(HOME)/.local/usr/lib64 -lcjson
else
CJSON_CFLAGS :=
CJSON_LIBS := -lcjson
endif
endif

ifeq ($(strip $(SQLITE_LIBS)),)
ifneq ($(wildcard /usr/lib64/libsqlite3.so /usr/lib/libsqlite3.so /usr/local/lib/libsqlite3.so),)
SQLITE_LIBS := -lsqlite3
else
SQLITE_LIBS := -l:libsqlite3.so.0
endif
endif

CPPFLAGS += $(CURL_CFLAGS) $(CJSON_CFLAGS) $(SQLITE_CFLAGS)
LDFLAGS ?=
LDLIBS ?= $(CURL_LIBS) $(CJSON_LIBS) $(SQLITE_LIBS) -lm -pthread

TARGET = cryptex

SRCS = src/main.c \
       src/api/api_client.c \
       src/converter/converter.c \
       src/market/market.c \
       src/history/history.c \
       src/ui/menu.c \
       src/utils/config.c \
       src/utils/fixed.c \
       src/utils/json_parser.c \
       src/utils/logger.c \
       src/utils/time_utils.c \
       src/utils/validator.c

OBJS = $(patsubst src/%.c, build/%.o, $(SRCS))
CORE_TEST_SRCS = src/utils/fixed.c src/utils/logger.c src/utils/config.c

TEST_CONVERTER_BIN = tests/bin/test_converter
TEST_VALIDATOR_BIN = tests/bin/test_validator
TEST_JSON_PARSER_BIN = tests/bin/test_json_parser
TEST_HISTORY_BIN = tests/bin/test_history
TEST_TIME_UTILS_BIN = tests/bin/test_time_utils
TEST_API_CLIENT_BIN = tests/bin/test_api_client
TEST_FUZZ_BIN = tests/bin/test_fuzz_json_parser
TEST_UI_SCRIPT = tests/test_ui.sh

FUZZ_CFLAGS := $(shell printf 'int main(void){return 0;}\n' | $(CC) -x c -fsanitize=address,undefined -o /dev/null - 2>/dev/null && echo -fsanitize=address,undefined -fno-omit-frame-pointer)

.PHONY: all clean run debug test test-api test-ui test-fuzz

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) $(OBJS) $(LDFLAGS) $(LDLIBS) -o $@

build/%.o: src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(CPPFLAGS) -c $< -o $@

debug: CFLAGS = -std=c11 -Wall -Wextra -Wpedantic -g3 -O0 -DDEBUG -pthread
debug: clean $(TARGET)

test: $(TEST_CONVERTER_BIN) $(TEST_VALIDATOR_BIN) $(TEST_JSON_PARSER_BIN) $(TEST_HISTORY_BIN) $(TEST_TIME_UTILS_BIN) $(TEST_FUZZ_BIN)
	@echo "--- Running Unit Tests ---"
	@./$(TEST_CONVERTER_BIN)
	@./$(TEST_VALIDATOR_BIN)
	@./$(TEST_JSON_PARSER_BIN)
	@./$(TEST_HISTORY_BIN)
	@./$(TEST_TIME_UTILS_BIN)
	@echo "--- All Tests Passed Successfully ---"
	@$(MAKE) test-fuzz

$(TEST_CONVERTER_BIN): tests/test_converter.c src/converter/converter.c $(CORE_TEST_SRCS)
	@mkdir -p tests/bin
	$(CC) $(CFLAGS) $(CPPFLAGS) $^ $(LDFLAGS) -lm -o $@

$(TEST_VALIDATOR_BIN): tests/test_validator.c src/utils/validator.c
	@mkdir -p tests/bin
	$(CC) $(CFLAGS) $(CPPFLAGS) $^ $(LDFLAGS) -o $@

$(TEST_JSON_PARSER_BIN): tests/test_json_parser.c src/utils/json_parser.c $(CORE_TEST_SRCS)
	@mkdir -p tests/bin
	$(CC) $(CFLAGS) $(CPPFLAGS) $^ $(LDFLAGS) $(CJSON_LIBS) -lm -o $@

$(TEST_HISTORY_BIN): tests/test_history.c src/history/history.c $(CORE_TEST_SRCS)
	@mkdir -p tests/bin
	$(CC) $(CFLAGS) $(CPPFLAGS) $^ $(LDFLAGS) $(SQLITE_LIBS) -lm -o $@

$(TEST_TIME_UTILS_BIN): tests/test_time_utils.c src/utils/time_utils.c
	@mkdir -p tests/bin
	$(CC) $(CFLAGS) $(CPPFLAGS) $^ $(LDFLAGS) -o $@

$(TEST_API_CLIENT_BIN): tests/test_api_client.c src/api/api_client.c src/utils/json_parser.c src/market/market.c src/converter/converter.c src/utils/time_utils.c $(CORE_TEST_SRCS)
	@mkdir -p tests/bin
	$(CC) $(CFLAGS) $(CPPFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@

$(TEST_FUZZ_BIN): tests/fuzz_json_parser.c src/utils/json_parser.c $(CORE_TEST_SRCS)
	@mkdir -p tests/bin
	$(CC) $(CFLAGS) $(FUZZ_CFLAGS) $(CPPFLAGS) $^ $(LDFLAGS) $(CJSON_LIBS) -lm -o $@

test-api: $(TEST_API_CLIENT_BIN)
	@echo "--- Running API Integration Test ---"
	@./$(TEST_API_CLIENT_BIN)

test-fuzz: $(TEST_FUZZ_BIN)
	@echo "--- Running JSON Parser Fuzz Test ---"
	@./$(TEST_FUZZ_BIN)

test-ui: $(TARGET)
	@echo "--- Running UI Smoke Test ---"
	@sh $(TEST_UI_SCRIPT) $(TARGET)

run: $(TARGET)
	./$(TARGET)

clean:
	rm -rf build $(TARGET) tests/bin
