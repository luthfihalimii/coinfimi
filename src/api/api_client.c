#include "api_client.h"
#include "utils/config.h"
#include "utils/logger.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <curl/curl.h>

#define API_CONNECT_TIMEOUT_SECONDS 10L
#define API_TOTAL_TIMEOUT_SECONDS 15L
#define API_MAX_RESPONSE_BYTES (1024 * 1024)
#define API_RETRY_BASE_MILLIS 200L
#define API_RETRY_MAX_MILLIS 2000L

typedef struct {
    char *data;
    size_t size;
} ResponseBuffer;

typedef struct {
    CURL *curl;
    char *url;
    ResponseBuffer buffer;
    char error[CURL_ERROR_SIZE];
    CryptexStatus status;
} Request;

static size_t write_callback(char *ptr, size_t size, size_t nmemb, void *userdata) {
    ResponseBuffer *buffer = userdata;

    if (size != 0 && nmemb > SIZE_MAX / size) {
        return 0;
    }
    size_t chunk = size * nmemb;
    if (chunk > API_MAX_RESPONSE_BYTES - buffer->size) {
        return 0;
    }

    char *data = realloc(buffer->data, buffer->size + chunk + 1);
    if (!data) {
        return 0;
    }
    buffer->data = data;
    memcpy(buffer->data + buffer->size, ptr, chunk);
    buffer->size += chunk;
    buffer->data[buffer->size] = '\0';
    return chunk;
}

static char *build_url(const char *endpoint) {
    const char *separator = (endpoint[0] == '/') ? "" : "/";
    size_t length = strlen(COINPAPRIKA_BASE_URL) + strlen(separator) +
                    strlen(endpoint) + 1;
    char *url = malloc(length);
    if (!url) {
        return NULL;
    }
    snprintf(url, length, "%s%s%s", COINPAPRIKA_BASE_URL, separator, endpoint);
    return url;
}

static const char *status_message(CryptexStatus status) {
    switch (status) {
        case CRYPTEX_ERR_HTTP_TIMEOUT:
            return "connection timed out";
        case CRYPTEX_ERR_HTTP_404:
            return "cryptocurrency data not found (HTTP 404)";
        case CRYPTEX_ERR_HTTP_429:
            return "API rate limit reached (HTTP 429)";
        case CRYPTEX_ERR_HTTP_5XX:
            return "CoinPaprika server error (HTTP 5xx)";
        case CRYPTEX_ERR_HTTP:
            return "network or HTTP error";
        case CRYPTEX_ERR_INVALID_PARAM:
            return "invalid API endpoint";
        default:
            return "API request failed";
    }
}

static CryptexStatus classify(CURLcode result, long http_code) {
    if (result == CURLE_OPERATION_TIMEDOUT) {
        return CRYPTEX_ERR_HTTP_TIMEOUT;
    }
    if (result != CURLE_OK) {
        return CRYPTEX_ERR_HTTP;
    }
    if (http_code == 404) {
        return CRYPTEX_ERR_HTTP_404;
    }
    if (http_code == 429) {
        return CRYPTEX_ERR_HTTP_429;
    }
    if (http_code >= 500 && http_code <= 599) {
        return CRYPTEX_ERR_HTTP_5XX;
    }
    if (http_code != 200) {
        return CRYPTEX_ERR_HTTP;
    }
    return CRYPTEX_OK;
}

static int retryable(CryptexStatus status) {
    return status == CRYPTEX_ERR_HTTP_TIMEOUT || status == CRYPTEX_ERR_HTTP_429 ||
           status == CRYPTEX_ERR_HTTP_5XX || status == CRYPTEX_ERR_HTTP;
}

static void backoff(int attempt) {
    long millis = API_RETRY_BASE_MILLIS;
    for (int i = 0; i < attempt && millis < API_RETRY_MAX_MILLIS; i++) {
        millis *= 2;
    }
    if (millis > API_RETRY_MAX_MILLIS) {
        millis = API_RETRY_MAX_MILLIS;
    }
    struct timespec delay = { millis / 1000, (millis % 1000) * 1000000L };
    while (nanosleep(&delay, &delay) == -1) {
        /* Interrupted by a signal: finish the remaining delay. */
    }
}

static int request_init(Request *request, const char *endpoint) {
    memset(request, 0, sizeof(*request));
    request->status = CRYPTEX_ERR_HTTP;
    request->url = build_url(endpoint);
    if (!request->url) {
        return -1;
    }
    request->curl = curl_easy_init();
    if (!request->curl) {
        free(request->url);
        request->url = NULL;
        return -1;
    }

    curl_easy_setopt(request->curl, CURLOPT_URL, request->url);
    curl_easy_setopt(request->curl, CURLOPT_CONNECTTIMEOUT, API_CONNECT_TIMEOUT_SECONDS);
    curl_easy_setopt(request->curl, CURLOPT_TIMEOUT, API_TOTAL_TIMEOUT_SECONDS);
    curl_easy_setopt(request->curl, CURLOPT_USERAGENT, "cryptex/" CRYPTEX_VERSION);
    curl_easy_setopt(request->curl, CURLOPT_WRITEFUNCTION, write_callback);
    curl_easy_setopt(request->curl, CURLOPT_WRITEDATA, &request->buffer);
    curl_easy_setopt(request->curl, CURLOPT_ERRORBUFFER, request->error);
    return 0;
}

static void request_run(Request *request) {
    CURLcode result = curl_easy_perform(request->curl);
    long http_code = 0;
    if (result == CURLE_OK) {
        curl_easy_getinfo(request->curl, CURLINFO_RESPONSE_CODE, &http_code);
    }
    request->status = classify(result, http_code);
}

static void request_cleanup(Request *request) {
    if (request->curl) {
        curl_easy_cleanup(request->curl);
    }
    free(request->url);
    free(request->buffer.data);
    memset(request, 0, sizeof(*request));
}

static char *request_take_body(Request *request) {
    char *body = request->buffer.data;
    if (!body) {
        body = malloc(1);
        if (body) {
            body[0] = '\0';
        }
    }
    request->buffer.data = NULL;
    return body;
}

CryptexStatus api_client_init(void) {
    CURLcode code = curl_global_init(CURL_GLOBAL_DEFAULT);
    if (code != CURLE_OK) {
        log_error("failed to initialize libcurl");
        return CRYPTEX_ERR_HTTP;
    }
    log_debug("HTTP client initialized");
    return CRYPTEX_OK;
}

void api_client_cleanup(void) {
    curl_global_cleanup();
}

char *api_get(const char *endpoint) {
    if (!endpoint || endpoint[0] == '\0') {
        log_error("API error: %s", status_message(CRYPTEX_ERR_INVALID_PARAM));
        return NULL;
    }

    int attempts = config_get()->retry_attempts + 1;
    for (int attempt = 0; attempt < attempts; attempt++) {
        Request request;
        if (request_init(&request, endpoint) != 0) {
            log_error("API error: failed to initialize HTTP client");
            return NULL;
        }

        request_run(&request);
        if (retryable(request.status) && attempt + 1 < attempts) {
            log_warn("API error: %s for %s, retrying (%d/%d)",
                     status_message(request.status), endpoint, attempt + 1, attempts - 1);
            request_cleanup(&request);
            backoff(attempt);
            continue;
        }

        if (request.status != CRYPTEX_OK) {
            if (request.error[0] != '\0') {
                log_error("API error: %s (%s)", status_message(request.status), request.error);
            } else {
                log_error("API error: %s", status_message(request.status));
            }
            request_cleanup(&request);
            return NULL;
        }

        char *body = request_take_body(&request);
        request_cleanup(&request);
        if (!body) {
            log_error("API error: out of memory");
            return NULL;
        }
        log_debug("GET %s succeeded (%zu bytes)", endpoint, strlen(body));
        return body;
    }
    return NULL;
}

CryptexStatus api_get_many(const char *const *endpoints, size_t count, char **out_bodies) {
    if (!endpoints || !out_bodies || count == 0) {
        return CRYPTEX_ERR_INVALID_PARAM;
    }
    for (size_t i = 0; i < count; i++) {
        out_bodies[i] = NULL;
    }

    CURLM *multi = curl_multi_init();
    if (!multi) {
        return CRYPTEX_ERR_HTTP;
    }

    Request *requests = calloc(count, sizeof(*requests));
    if (!requests) {
        curl_multi_cleanup(multi);
        return CRYPTEX_ERR_HTTP;
    }

    size_t added = 0;
    for (size_t i = 0; i < count; i++) {
        if (request_init(&requests[i], endpoints[i]) != 0) {
            break;
        }
        if (curl_multi_add_handle(multi, requests[i].curl) != CURLM_OK) {
            request_cleanup(&requests[i]);
            break;
        }
        added++;
    }

    int running = 0;
    if (curl_multi_perform(multi, &running) == CURLM_OK) {
        while (running > 0) {
            int descriptors = 0;
            if (curl_multi_wait(multi, NULL, 0, 100, &descriptors) != CURLM_OK) {
                break;
            }
            if (curl_multi_perform(multi, &running) != CURLM_OK) {
                break;
            }
        }
    }

    CURLMsg *message = NULL;
    int remaining = 0;
    while ((message = curl_multi_info_read(multi, &remaining)) != NULL) {
        if (message->msg != CURLMSG_DONE) {
            continue;
        }
        for (size_t i = 0; i < added; i++) {
            if (requests[i].curl != message->easy_handle) {
                continue;
            }
            long http_code = 0;
            if (message->data.result == CURLE_OK) {
                curl_easy_getinfo(requests[i].curl, CURLINFO_RESPONSE_CODE, &http_code);
            }
            requests[i].status = classify(message->data.result, http_code);
            break;
        }
    }

    size_t successes = 0;
    for (size_t i = 0; i < added; i++) {
        curl_multi_remove_handle(multi, requests[i].curl);
        if (requests[i].status == CRYPTEX_OK) {
            out_bodies[i] = request_take_body(&requests[i]);
            if (out_bodies[i]) {
                successes++;
            }
        } else {
            log_debug("parallel GET %s failed: %s", endpoints[i],
                      status_message(requests[i].status));
        }
    }

    /* Retry failed endpoints sequentially so each gets exponential backoff. */
    for (size_t i = added; i < count; i++) {
        out_bodies[i] = api_get(endpoints[i]);
        if (out_bodies[i]) {
            successes++;
        }
    }
    for (size_t i = 0; i < added; i++) {
        if (!out_bodies[i]) {
            out_bodies[i] = api_get(endpoints[i]);
            if (out_bodies[i]) {
                successes++;
            }
        }
    }

    curl_multi_cleanup(multi);
    for (size_t i = 0; i < count; i++) {
        request_cleanup(&requests[i]);
    }
    free(requests);
    log_info("parallel fetch: %zu/%zu endpoints succeeded", successes, count);
    return (successes == count) ? CRYPTEX_OK : CRYPTEX_ERR_HTTP;
}
