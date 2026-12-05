#ifndef CRYPTEX_API_CLIENT_H
#define CRYPTEX_API_CLIENT_H

#include "cryptex.h"

CryptexStatus api_client_init(void);
void api_client_cleanup(void);

/**
 * Perform HTTP GET request to CoinPaprika API endpoint.
 * Caller takes ownership of the returned string and MUST call free() on it.
 * Returns NULL on network failure or HTTP error.
 */
char *api_get(const char *endpoint);

/**
 * Fetch several endpoints concurrently with libcurl multi.
 * out_bodies must have room for count pointers; each entry is NULL on failure
 * and owned by the caller. Returns CRYPTEX_OK only if all requests succeeded.
 */
CryptexStatus api_get_many(const char *const *endpoints, size_t count, char **out_bodies);

#endif /* CRYPTEX_API_CLIENT_H */
