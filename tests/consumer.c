/*
 * The smallest program a tarball user writes: the public header, one call
 * into each layer the full bundle carries, libcrypto included. check-dist
 * builds it against the unpacked dist tree alone, so a header or an archive
 * member the tarball forgot fails the release instead of the first person who
 * downloads it.
 */

#include "starkbank.h"
#include "p384key.h"

int main(void)
{
    starkbank_user *user = NULL;
    int code = starkbank_project_new("1", STARKBANK_ENVIRONMENT_SANDBOX, p384Pem, &user);

    if (code != STARKBANK_OK) {
        return 1;
    }
    starkbank_user_free(user);
    return starkbank_strerror(STARKCORE_ERROR_TRANSPORT) == NULL;
}
