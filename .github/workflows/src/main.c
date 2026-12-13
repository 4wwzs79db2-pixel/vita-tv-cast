#include <psp2/kernel/modulemgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/io/fcntl.h>
#include <psp2/net/net.h>
#include <psp2/net/netctl.h>
#include <psp2/display.h>
#include <psp2/sysmodule.h>
#include <string.h>
#include <stdio.h>

PSP2_MODULE_INFO(0, 0, "tvcast");

#define SERVER_PORT 8080

static int g_running = 1;
static SceUID g_thread_id = -1;

static void append_status(const char *msg) {
    SceUID fd = sceIoOpen("ux0:tvcast_status.txt", SCE_O_WRONLY | SCE_O_CREAT | SCE_O_APPEND, 0777);
    if (fd >= 0) {
        sceIoWrite(fd, msg, strlen(msg));
        sceIoClose(fd);
    }
}

static void reset_status(const char *msg) {
    SceUID fd = sceIoOpen("ux0:tvcast_status.txt", SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
    if (fd >= 0) {
        sceIoWrite(fd, msg, strlen(msg));
        sceIoClose(fd);
    }
}

static int http_server_thread(SceSize args, void *argp) {
    append_status("1: traad startet, venter 5 sek\n");
    sceKernelDelayThread(5 * 1000 * 1000);

    append_status("2: loader net-modul\n");
    int mod_res = sceSysmoduleLoadModule(SCE_SYSMODULE_NET);

    static char net_mem[128 * 1024];
    SceNetInitParam net_init;
    net_init.memory = net_mem;
    net_init.size = sizeof(net_mem);
    net_init.flags = 0;
    int net_res = sceNetInit(&net_init);
    int ctl_res = sceNetCtlInit();

    char buf[256];
    snprintf(buf, sizeof(buf), "3: mod=%d net=%d ctl=%d\n", mod_res, net_res, ctl_res);
    append_status(buf);

    int srv = sceNetSocket("tvcast_srv", SCE_NET_AF_INET, SCE_NET_SOCK_STREAM, SCE_NET_IPPROTO_TCP);
    if (srv < 0) {
        snprintf(buf, sizeof(buf), "4: socket fejlede (%d)\n", srv);
        append_status(buf);
        return 0;
    }

    int opt = 1;
    sceNetSetsockopt(srv, SCE_NET_SOL_SOCKET, SCE_NET_SO_REUSEADDR, &opt, sizeof(opt));

    SceNetSockaddrIn addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_len = sizeof(addr);
    addr.sin_family = SCE_NET_AF_INET;
    addr.sin_port = sceNetHtons(SERVER_PORT);
    addr.sin_addr.s_addr = SCE_NET_INADDR_ANY;

    int bind_res = sceNetBind(srv, (const SceNetSockaddr *)&addr, sizeof(addr));
    if (bind_res < 0) {
        snprintf(buf, sizeof(buf), "5: bind fejlede (%d)\n", bind_res);
        append_status(buf);
        sceNetSocketClose(srv);
        return 0;
    }

    int listen_res = sceNetListen(srv, 4);
    if (listen_res < 0) {
        snprintf(buf, sizeof(buf), "6: listen fejlede (%d)\n", listen_res);
        append_status(buf);
        sceNetSocketClose(srv);
        return 0;
    }

    append_status("7: klar og lytter paa port 8080\n");

    while (g_running) {
        SceNetSockaddrIn client_addr;
        unsigned int addr_len = sizeof(client_addr);
        int client = sceNetAccept(srv, (SceNetSockaddr *)&client_addr, &addr_len);
        if (client < 0) {
            sceKernelDelayThread(100 * 1000);
            continue;
        }

        append_status("8: klient tilsluttet\n");

        char req[512];
        memset(req, 0, sizeof(req));
        sceNetRecv(client, req, sizeof(req) - 1, 0);

        const char *html =
            "<html><body style='background:#111;color:#fff;font-family:sans-serif;text-align:center;padding-top:40px;'>"
            "<h1>PS Vita TV Cast</h1>"
            "<p>Forbindelse til PS Vita oprettet!</p>"
            "</body></html>";

        char resp[1024];
        int resp_len = snprintf(resp, sizeof(resp),
            "HTTP/1.1 200 OK\r\n"
            "Content-Type: text/html; charset=utf-8\r\n"
            "Content-Length: %d\r\n"
            "Connection: close\r\n\r\n%s",
            (int)strlen(html), html);

        if (resp_len > 0) {
            sceNetSend(client, resp, resp_len, 0);
        }
        sceNetSocketClose(client);
    }

    sceNetSocketClose(srv);
    return 0;
}

int _start(SceSize argc, const void *args) __attribute__((weak, alias("module_start")));

int _free_vita_newlib(void) {
    return 0;
}

int module_start(SceSize argc, const void *args) {
    reset_status("0: module_start kaldt\n");
    g_running = 1;
    g_thread_id = sceKernelCreateThread("tvcast_thread", http_server_thread, 0x10000100, 0x10000, 0, 0, NULL);
    if (g_thread_id >= 0) {
        int start_res = sceKernelStartThread(g_thread_id, 0, NULL);
        if (start_res < 0) {
            char err_buf[128];
            snprintf(err_buf, sizeof(err_buf), "err: start_thread=%d\n", start_res);
            append_status(err_buf);
        }
    } else {
        char err_buf[128];
        snprintf(err_buf, sizeof(err_buf), "err: create_thread=%d\n", g_thread_id);
        append_status(err_buf);
    }
    return SCE_KERNEL_START_SUCCESS;
}

int module_stop(SceSize argc, const void *args) {
    g_running = 0;
    if (g_thread_id >= 0) {
        sceKernelWaitThreadEnd(g_thread_id, NULL, NULL);
        sceKernelDeleteThread(g_thread_id);
    }
    return SCE_KERNEL_STOP_SUCCESS;
}
