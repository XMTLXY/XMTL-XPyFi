/* xmtlnet.exe - XMTL-XPyFi download speed test for Windows XP.
 * Usage: xmtlnet <http-url> [seconds] [connections]
 * Runs N parallel downloads (default 1) for up to S seconds (default 30),
 * prints total KB/s every second, then average and peak. Nothing is saved. */
#include <windows.h>
#include <wininet.h>
#include <stdio.h>
#include <stdlib.h>

static const char *g_url;
static volatile LONG g_secBytes, g_stop, g_errors, g_finished;
static CRITICAL_SECTION g_cs;
static double g_total;

static DWORD WINAPI Worker(LPVOID arg)
{
    static char bufs[8][65536];
    char *buf = bufs[(int)(INT_PTR)arg & 7];
    HINTERNET net, url;
    DWORD got;
    net = InternetOpenA("xmtlnet/1.1", INTERNET_OPEN_TYPE_PRECONFIG, NULL, NULL, 0);
    if (!net) { InterlockedIncrement(&g_errors); return 0; }
    url = InternetOpenUrlA(net, g_url, NULL, 0,
                           INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE | INTERNET_FLAG_PRAGMA_NOCACHE, 0);
    if (!url) { InterlockedIncrement(&g_errors); InternetCloseHandle(net); return 0; }
    while (!g_stop) {
        if (!InternetReadFile(url, buf, 65536, &got)) { InterlockedIncrement(&g_errors); break; }
        if (got == 0) { InterlockedIncrement(&g_finished); break; }
        InterlockedExchangeAdd(&g_secBytes, (LONG)got);
        EnterCriticalSection(&g_cs); g_total += got; LeaveCriticalSection(&g_cs);
    }
    InternetCloseHandle(url);
    InternetCloseHandle(net);
    return 0;
}

int main(int argc, char **argv)
{
    HANDLE th[8];
    DWORD start, last, now, limit;
    int n, i, alive;
    double peak = 0, avg, total;

    g_url = argc > 1 ? argv[1] : "http://ipv4.download.thinkbroadband.com/100MB.zip";
    limit = (argc > 2 ? (DWORD)atoi(argv[2]) : 30) * 1000;
    n = argc > 3 ? atoi(argv[3]) : 1;
    if (n < 1) n = 1;
    if (n > 8) n = 8;
    InitializeCriticalSection(&g_cs);
    {   /* XP WinINet allows only 2 connections per server by default */
        DWORD maxc = 16;
        InternetSetOptionA(NULL, INTERNET_OPTION_MAX_CONNS_PER_SERVER, &maxc, sizeof(maxc));
        InternetSetOptionA(NULL, INTERNET_OPTION_MAX_CONNS_PER_1_0_SERVER, &maxc, sizeof(maxc));
    }
    printf("XMTL-XPyFi speed test\nURL: %s\nTime limit: %lu s, connections: %d\n\n", g_url, limit / 1000, n);

    for (i = 0; i < n; i++) th[i] = CreateThread(NULL, 0, Worker, (LPVOID)(INT_PTR)i, 0, NULL);
    start = last = GetTickCount();
    for (;;) {
        Sleep(250);
        now = GetTickCount();
        if (now - last >= 1000) {
            LONG b = InterlockedExchange(&g_secBytes, 0);
            double kbs = b / 1024.0 / ((now - last) / 1000.0);
            if (kbs > peak) peak = kbs;
            EnterCriticalSection(&g_cs); total = g_total; LeaveCriticalSection(&g_cs);
            printf("  %3lus  %8.1f KB/s  (%.2f Mbps)  total %6.1f MB\n",
                   (now - start) / 1000, kbs, kbs * 8.0 / 1024.0, total / 1048576.0);
            last = now;
        }
        alive = 0;
        for (i = 0; i < n; i++) if (th[i] && WaitForSingleObject(th[i], 0) == WAIT_TIMEOUT) alive++;
        if (!alive) { printf("\n(all downloads ended)\n"); break; }
        if (now - start >= limit) { printf("\n(time limit reached)\n"); break; }
    }
    g_stop = 1;
    for (i = 0; i < n; i++) if (th[i]) { WaitForSingleObject(th[i], 5000); CloseHandle(th[i]); }
    now = GetTickCount();
    EnterCriticalSection(&g_cs); total = g_total; LeaveCriticalSection(&g_cs);
    avg = (now > start) ? total / 1024.0 / ((now - start) / 1000.0) : 0;
    printf("\nRESULT (%d conn): %.1f MB in %.1f s, errors %ld\n", n, total / 1048576.0, (now - start) / 1000.0, g_errors);
    printf("RESULT (%d conn): average %.1f KB/s (%.2f Mbps), peak %.1f KB/s (%.2f Mbps)\n",
           n, avg, avg * 8.0 / 1024.0, peak, peak * 8.0 / 1024.0);
    return 0;
}
