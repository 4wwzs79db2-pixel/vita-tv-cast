#include <psp2/kernel/modulemgr.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/net/net.h>
#include <psp2/net/netctl.h>
#include <taihen.h>
#include <stdio.h>
#include <string.h>

#define HTTP_PORT 8080

static volatile int g_running = 1;
static SceUID g_thread_id = -1;
static uint8_t g_net_pool[512 * 1024];

static void get_vita_ip(char *out_ip, size_t len) {
    SceNetCtlInfo info;
    memset(&info, 0, sizeof(info));
    if (sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_IP_ADDRESS, &info) == 0 && info.ip_address[0] != '\0') {
        snprintf(out_ip, len, "%s", info.ip_address);
    } else {
        snprintf(out_ip, len, "ukendt");
    }
}

static int http_server_thread(SceSize args, void *argp) {
    (void)args;
    (void)argp;

    int net_inited = 0;
    if (sceNetShowNetstat() < 0) {
        SceNetInitParam param;
        param.memory = g_net_pool;
        param.size = sizeof(g_net_pool);
        param.flags = 0;
        if (sceNetInit(&param) >= 0 && sceNetCtlInit() >= 0) {
            net_inited = 1;
        }
    }

    int srv = sceNetInetSocket(SCE_NET_AF_INET, SCE_NET_SOCK_STREAM, SCE_NET_IPPROTO_TCP);
    if (srv < 0) {
        if (net_inited) {
            sceNetCtlTerm();
            sceNetTerm();
        }
        return sceKernelExitDeleteThread(0);
    }

    int opt = 1;
    sceNetInetSetsockopt(srv, SCE_NET_SOL_SOCKET, SCE_NET_SO_REUSEADDR, &opt, sizeof(opt));

    SceNetSockaddrIn addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = SCE_NET_AF_INET;
    addr.sin_port = sceNetHtons(HTTP_PORT);
    addr.sin_addr.s_addr = sceNetHtonl(SCE_NET_INADDR_ANY);

    if (sceNetInetBind(srv, (const SceNetSockaddr *)&addr, sizeof(addr)) < 0 ||
        sceNetInetListen(srv, 4) < 0) {
        sceNetInet closesocket(srv);
        if (net_inited) {
            sceNetCtlTerm();
            sceNetTerm();
        }
        return sceKernelExitDeleteThread(0);
    }

    char ip_buf[32];
    char body[512];
    char resp[1024];

    while (g_running) {
        SceNetSockaddrIn client_addr;
        unsigned int addr_len = sizeof(client_addr);
        int client = sceNetInetAccept(srv, (SceNetSockaddr *)&client_addr, &addr_len);
        if (client < 0) {
            sceKernelDelayThread(50000);
            continue;
        }

        char req[256];
        memset(req, 0, sizeof(req));
        sceNetInetRecv(client, req, sizeof(req) - 1, 0);

        get_vita_ip(ip_buf, sizeof(ip_buf));
        int body_len = snprintf(
            body,
            sizeof(body),
            "<!doctype html><html><head><meta charset=\"utf-8\"><title>Vita TV Cast</title></head>"
            "<body style=\"background:#111;color:#eee;font-family:sans-serif;text-align:center;padding-top:60px;\">"
            "<h1>Vita TV Cast kører!</h1>"
            "<p>Vita IP: <b>%s</b> på port <b>%d</b></p>"
            "<p>Næste trin: skærmbillede direkte på siden.</p>"
            "</body></html>",
            ip_buf,
            HTTP_PORT
        );

        int hdr_len = snprintf(
            resp,
            sizeof(resp),
            "HTTP/1.1 200 OK\r\n"
            "Content-Type: text/html; charset=utf-8\r\n"
            "Content-Length: %d\r\n"
            "Connection: close\r\n\r\n"
            "%s",
            body_len,
            body
        );

        sceNetInetSend(client, resp, hdr_len, 0);
        sceNetInetClosesocket(client);
    }

    sceNetInetClosesocket(srv);
    if (net_inited) {
        sceNetCtlTerm();
        sceNetTerm();
    }
    return sceKernelExitDeleteThread(0);
}

int _start(SceSize argc, const void *args) __attribute__((weak, alias("module_start")));

int module_start(SceSize argc, const void *args) {
    (void)argc;
    (void)args;

    g_thread_id = sceKernelCreateThread("vita_tv_cast_thr", http_server_thread, 0x10000100, 0x10000, 0, 0, NULL);
    if (g_thread_id >= 0) {
        sceKernelStartThread(g_thread_id, 0, NULL);
    }

    return SCE_KERNEL_START_SUCCESS;
}

int module_stop(SceSize argc, const void *args) {
    (void)argc;
    (void)args;

    g_running = 0;
    if (g_thread_id >= 0) {
        sceKernelWaitThreadEnd(g_thread_id, NULL, NULL);
        sceKernelDeleteThread(g_thread_id);
        g_thread_id = -1;
    }

    return SCE_KERNEL_STOP_SUCCESS;
}
