/*
 * Windows shared builds only. A libcrypto linked statically into a DLL has no
 * loader hook of its own, so the per-thread state it allocates for every thread
 * that signed is freed only if this DLL tells it the thread is gone. That is
 * the whole job: DllMain runs under the loader lock, so it does nothing else.
 */

#include <windows.h>

void OPENSSL_thread_stop(void);
BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID reserved);

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID reserved)
{
    (void)instance;
    (void)reserved;
    if (reason == DLL_THREAD_DETACH) {
        OPENSSL_thread_stop();
    }
    return TRUE;
}
