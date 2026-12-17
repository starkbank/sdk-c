/*
 * The smallest program a tarball user writes: the public header, one call
 * into each layer the full bundle carries, libcrypto included. It builds a
 * P-384 project and sends one GET through a fake transport, which fails unless
 * the request carries a non-empty Access-Signature: only a signature proves
 * the shipped libcrypto and curve code run, where building the project only
 * proves they load. check-dist builds it against the unpacked dist tree alone,
 * so a header or an archive member the tarball forgot fails the release
 * instead of the first person who downloads it.
 */

#include <string.h>

#include "starkbank.h"
#include "p384key.h"

static int signedRequests;

static int STARKBANK_CALL fakeTransport(void *context, int method, const char *url,
                                        const starkbank_headers *headers, const char *body,
                                        size_t bodyLength, int timeoutSeconds,
                                        starkbank_response **out)
{
    int index;
    const char *value;

    (void)context;
    (void)method;
    (void)url;
    (void)body;
    (void)bodyLength;
    (void)timeoutSeconds;
    for (index = 0; index < starkbank_headers_count(headers); index++) {
        value = starkbank_headers_value_at(headers, index);
        if (strcmp(starkbank_headers_name_at(headers, index), "Access-Signature") == 0
            && value != NULL && value[0] != '\0') {
            signedRequests++;
        }
    }
    return starkbank_response_new(200, (const unsigned char *)"{}", 2, NULL, out);
}

int main(void)
{
    starkbank_user *user = NULL;
    starkbank_client *client = NULL;
    starkbank_entity *webhook = NULL;
    int code = starkbank_project_new("1", STARKBANK_ENVIRONMENT_SANDBOX, p384Pem, &user);

    if (code != STARKBANK_OK) {
        return 1;
    }
    if (starkbank_client_new(user, &client) != STARKBANK_OK) {
        return 1;
    }
    starkbank_client_set_transport(client, fakeTransport, NULL);
    /* The reply is not a webhook; the request was signed before the transport ran. */
    starkbank_webhook_get(client, "1", &webhook, NULL);
    starkbank_entity_free(webhook);
    starkbank_client_free(client);
    if (signedRequests != 1) {
        return 1;
    }
    return starkbank_strerror(STARKCORE_ERROR_TRANSPORT) == NULL;
}
