/*
 * Windows only: a static libcrypto inside a DLL keeps per-thread state until
 * the DLL says the thread is gone (starkc/winthread.c). Each short-lived thread
 * here builds a P-384 project and signs one request through a fake transport,
 * then exits. If the thread-detach hook were missing, every thread would leak
 * its libcrypto state and PrivateUsage would climb with the thread count.
 *
 * The bound is a guard, not a measurement: a leaked thread keeps about 3.4 KB
 * of libcrypto state, so 5000 of them leak about 17 MB against a 2 MiB bound,
 * while a working hook leaves the growth near zero once the first threads have
 * warmed the allocator. make test-winthreads-control proves the test can fail:
 * it runs the same program against a DLL built without the hook.
 */

#include <windows.h>
#include <psapi.h>
#include <stdio.h>

#include "starkbank.h"
#include "p384key.h"

#define WARMUP_THREADS 20
#define MEASURED_THREADS 5000
#define GROWTH_BOUND (2 * 1024 * 1024)

static volatile LONG transportCalls;

static int STARKBANK_CALL fakeTransport(void *context, int method, const char *url,
                                        const starkbank_headers *headers, const char *body,
                                        size_t bodyLength, int timeoutSeconds,
                                        starkbank_response **out)
{
    (void)context;
    (void)method;
    (void)url;
    (void)headers;
    (void)body;
    (void)bodyLength;
    (void)timeoutSeconds;
    InterlockedIncrement(&transportCalls);
    return starkbank_response_new(200, (const unsigned char *)"{}", 2, NULL, out);
}

static DWORD WINAPI signOnce(LPVOID argument)
{
    starkbank_user *user = NULL;
    starkbank_client *client = NULL;
    starkbank_entity *balance = NULL;

    (void)argument;
    if (starkbank_project_new("1", STARKBANK_ENVIRONMENT_SANDBOX, p384Pem, &user) != STARKBANK_OK) {
        return 1;
    }
    if (starkbank_client_new(user, &client) != STARKBANK_OK) {
        return 1;
    }
    starkbank_client_set_transport(client, fakeTransport, NULL);
    /* The reply is not a balance; the request was signed before the transport ran. */
    starkbank_balance_get(client, &balance, NULL);
    starkbank_entity_free(balance);
    starkbank_client_free(client);
    return 0;
}

static int runThreads(int count)
{
    int index;
    DWORD code;
    HANDLE thread;

    for (index = 0; index < count; index++) {
        thread = CreateThread(NULL, 0, signOnce, NULL, 0, NULL);
        if (thread == NULL) {
            return 1;
        }
        WaitForSingleObject(thread, INFINITE);
        code = 1;
        GetExitCodeThread(thread, &code);
        CloseHandle(thread);
        if (code != 0) {
            return 1;
        }
    }
    return 0;
}

static SIZE_T privateUsage(void)
{
    PROCESS_MEMORY_COUNTERS_EX counters;

    ZeroMemory(&counters, sizeof(counters));
    counters.cb = sizeof(counters);
    GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS *)&counters,
                         sizeof(counters));
    return counters.PrivateUsage;
}

int main(void)
{
    SIZE_T before;
    SIZE_T after;

    if (runThreads(WARMUP_THREADS) != 0) {
        fprintf(stderr, "winthreads: a warm-up thread failed to sign\n");
        return 1;
    }
    before = privateUsage();
    if (runThreads(MEASURED_THREADS) != 0) {
        fprintf(stderr, "winthreads: a thread failed to sign\n");
        return 1;
    }
    after = privateUsage();
    if (transportCalls != WARMUP_THREADS + MEASURED_THREADS) {
        fprintf(stderr, "winthreads: %ld requests reached the transport, expected %d\n",
                (long)transportCalls, WARMUP_THREADS + MEASURED_THREADS);
        return 1;
    }
    printf("winthreads: %d threads, PrivateUsage %lu -> %lu bytes\n", MEASURED_THREADS,
           (unsigned long)before, (unsigned long)after);
    if (after > before && after - before > GROWTH_BOUND) {
        fprintf(stderr, "winthreads: grew by more than %d bytes; libcrypto thread state leaks\n",
                GROWTH_BOUND);
        return 1;
    }
    return 0;
}
