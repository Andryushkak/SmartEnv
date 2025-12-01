#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pico/stdlib.h"
#include "pico/cyw43_arch.h"

// ===== lwIP RAW =====
#include "lwip/dns.h"
#include "lwip/tcp.h"
#include "lwip/dhcp.h"
#include "lwip/ip_addr.h"

// ===== OLED =====
#include "DEV_Config.h"
#include "OLED_1in5.h"
#include "GUI_Paint.h"

// ===== Sensors =====
#include "SHTC3.h"
#include "SGP40.h"
#include "QMI8658.h"

// ===== Wi-Fi =====
#define WIFI_SSID "test12345"
#define WIFI_PASS "12345678"

// ===== Cloudflare Worker =====
#define WORKER_HOST "bitter-shape-c941.kozunaandrey.workers.dev"
#define WORKER_PATH "/"


// STRUCT for POST context

struct post_ctx {
    char request[600];
    uint16_t len;
};


// TCP RECEIVE CALLBACK

static err_t tcp_recv_cb(void *arg, struct tcp_pcb *tpcb, struct pbuf *p, err_t err)
{
    if (!p) {
        return tcp_close(tpcb);
    }

    printf("[WORKER RESP]: %.*s\n", p->len, (char *)p->payload);

    tcp_recved(tpcb, p->len);
    pbuf_free(p);
    return ERR_OK;
}


// TCP CONNECTED CALLBACK — SEND DATA ONLY AFTER CONNECT!

static err_t post_connected_cb(void *arg, struct tcp_pcb *pcb, err_t err)
{
    struct post_ctx *ctx = (struct post_ctx *)arg;

    if (err != ERR_OK) {
        printf("[WORKER] CONNECT CB ERROR %d\n", err);
        tcp_abort(pcb);
        return err;
    }

    printf("[WORKER] CONNECTED — sending POST...\n");

    err = tcp_write(pcb, ctx->request, ctx->len, TCP_WRITE_FLAG_COPY);
    if (err != ERR_OK) {
        printf("[WORKER] WRITE FAIL %d\n", err);
        tcp_abort(pcb);
        return err;
    }

    tcp_output(pcb);

    return ERR_OK;
}


// SEND JSON → CLOUDLFARE WORKER

void firebase_send(float t, float h, uint32_t voc, float accx, float gyrox)
{
    printf("\n[WORKER] PREP JSON...\n");

    char body[256];
    sprintf(body,
        "{\"temp\": %.2f, \"hum\": %.2f, \"voc\": %lu, \"accX\": %.2f, \"gyroX\": %.2f}",
        t, h, voc, accx, gyrox
    );

    struct post_ctx *ctx = malloc(sizeof(struct post_ctx));

    ctx->len = sprintf(ctx->request,
        "POST %s HTTP/1.1\r\n"
        "Host: %s\r\n"
        "Content-Type: application/json\r\n"
        "Content-Length: %u\r\n"
        "Connection: close\r\n"
        "\r\n"
        "%s",
        WORKER_PATH,
        WORKER_HOST,
        (unsigned)strlen(body),
        body
    );

    printf("[WORKER] HTTP request:\n%s\n", ctx->request);

    // DNS 
    ip_addr_t ip;
    err_t err = dns_gethostbyname(WORKER_HOST, &ip, NULL, NULL);

    while (err == ERR_INPROGRESS) {
        sleep_ms(50);
        err = dns_gethostbyname(WORKER_HOST, &ip, NULL, NULL);
    }

    if (err != ERR_OK) {
        printf("[WORKER] DNS FAIL %d\n", err);
        free(ctx);
        return;
    }

    printf("[WORKER] IP: %s\n", ipaddr_ntoa(&ip));

    // TCP OPEN 
    struct tcp_pcb *pcb = tcp_new_ip_type(IPADDR_TYPE_V4);
    if (!pcb) {
        printf("[WORKER] tcp_new FAIL\n");
        free(ctx);
        return;
    }

    tcp_arg(pcb, ctx);
    tcp_recv(pcb, tcp_recv_cb);

    printf("[WORKER] CONNECTING...\n");

    err = tcp_connect(pcb, &ip, 80, post_connected_cb);
    if (err != ERR_OK) {
        printf("[WORKER] CONNECT FAIL %d\n", err);
        tcp_abort(pcb);
        free(ctx);
        return;
    }
}


// MAIN PROGRAM

int main()
{
    stdio_init_all();
    sleep_ms(1500);
    printf("=== SmartEnv START ===\n");

    // WiFi 
    if (cyw43_arch_init()) {
        printf("WiFi init FAILED\n");
        return -1;
    }
    cyw43_arch_enable_sta_mode();

    printf("Connecting WiFi...\n");
    int status = cyw43_arch_wifi_connect_timeout_ms(
        WIFI_SSID, WIFI_PASS,
        CYW43_AUTH_WPA2_AES_PSK,
        20000
    );

    if (status != 0) printf("WiFi FAIL %d\n", status);
    else printf("WiFi OK!\n");

    struct netif *n = netif_default;
    uint32_t start = time_us_32();

    while (!dhcp_supplied_address(n)) {
        if (time_us_32() - start > 8000000) {
            printf("DHCP TIMEOUT\n");
            break;
        }
        sleep_ms(200);
    }

    if (dhcp_supplied_address(n)) {
        printf("IP: %s\n", ipaddr_ntoa(netif_ip4_addr(n)));
    }

    // OLED
    if (DEV_Module_Init() != 0) {
        printf("OLED INIT FAIL\n");
        return -1;
    }

    OLED_1in5_Init();
    OLED_1in5_Clear(0);

    uint16_t bufsize =
        ((OLED_1in5_WIDTH % 2 ? (OLED_1in5_WIDTH / 2 + 1) : (OLED_1in5_WIDTH / 2)) *
         OLED_1in5_HEIGHT);

    uint8_t *BlackImage = malloc(bufsize);
    Paint_NewImage(BlackImage, OLED_1in5_WIDTH, OLED_1in5_HEIGHT, 0, WHITE);
    Paint_SetScale(16);
    Paint_SelectImage(BlackImage);

    // Sensors 
    SHTC3_Init();
    SGP40_init();
    QMI8658_init();

    float temp, hum;
    uint32_t voc;
    float acc[3], gyro[3];
    unsigned int tim;

    // LOOP 
    while (1)
    {
        Paint_Clear(BLACK);

        SHTC3_Measurement(&temp, &hum);
        voc = SGP40_MeasureVOC(25, 50);
        QMI8658_read_xyz(acc, gyro, &tim);

        char s[32];

        Paint_DrawString_EN(5, 5, "SmartEnv v1.0", &Font12, WHITE, BLACK);
        sprintf(s, "T: %.2f", temp); Paint_DrawString_EN(5, 20, s, &Font12, WHITE, BLACK);
        sprintf(s, "H: %.2f", hum); Paint_DrawString_EN(5, 35, s, &Font12, WHITE, BLACK);
        sprintf(s, "VOC: %lu", voc); Paint_DrawString_EN(5, 50, s, &Font12, WHITE, BLACK);
        sprintf(s, "AX: %.2f", acc[0]); Paint_DrawString_EN(5, 70, s, &Font12, WHITE, BLACK);
        sprintf(s, "GX: %.2f", gyro[0]); Paint_DrawString_EN(5, 85, s, &Font12, WHITE, BLACK);

        OLED_1in5_Display(BlackImage);

        firebase_send(temp, hum, voc, acc[0], gyro[0]);

        sleep_ms(400);
    }

    return 0;
}
