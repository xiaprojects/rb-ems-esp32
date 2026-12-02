/*
        This file is part of RB.

        Copyright (C) 2023 XIAPROJECTS SRL

        This program is free software: you can redistribute it and/or modify
        it under the terms of the GNU Affero General Public License as published
        by the Free Software Foundation, version 3.

        This program is distributed in the hope that it will be useful,
        but WITHOUT ANY WARRANTY; without even the implied warranty of
        MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
        GNU Affero General Public License for more details.

        You should have received a copy of the GNU Affero General Public License
        along with this program. If not, see <https://www.gnu.org/licenses/>.

        This source is part of the project RB:
        01 -> Display with Synthetic vision, Autopilot and ADSB
        02 -> Display with SixPack
        03 -> Display with Autopilot, ADSB, Radio, Flight Computer
        04 -> Display with EMS: Engine monitoring system
        05 -> Display with Stratux BLE Traffic
        06 -> Display with Android 6.25" 7" 8" 10" 10.2"
        07 -> Display with Stratux BLE Traffic composed by RB-05 + RB-03 in the same box

        Community edition will be free for all builders and personal use as defined by the licensing
   model Dual licensing for commercial agreement is available Please join Discord community
*/
#include <stdio.h>
#include <string.h>

#include "ems_link.h"
#include "ems_platform.h"
#include "ems_proto.h"
#include "ems_store.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "link_internal.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

static const char *TAG = "ble";

#define TICK_MS 250
#define UNNEEDED_DROP_MS 10000

/* 5242454d-000N-4000-8000-00805f9b34fb, little endian; N is byte 10 */
#define UUID_N(n)                                                                                  \
    BLE_UUID128_INIT(0xfb, 0x34, 0x9b, 0x5f, 0x80, 0x00, 0x00, 0x80, 0x00, 0x40, (n), 0x00, 0x4d,  \
                     0x45, 0x42, 0x52)
static const ble_uuid128_t u_svc = UUID_N(0x01);
static const ble_uuid128_t u_frames = UUID_N(0x02);
static const ble_uuid128_t u_hb = UUID_N(0x03);
static const ble_uuid128_t u_rbhb = UUID_N(0x04);

static const ems_config_t *s_cfg;
static uint16_t s_conn = BLE_HS_CONN_HANDLE_NONE;
static uint16_t s_h_frames, s_h_hb;
static volatile bool s_connected, s_sub_frames, s_sub_hb, s_advertising, s_synced;
static uint8_t s_own_addr_type;
static volatile uint32_t s_tx_drop;
static volatile uint32_t s_rb01_hb_ms;
static char s_name[16];
static ems_proto_item_t s_items[EMS_MAX_CH];

/* Heartbeat JSON without the CRC suffix "*XXXX\n" (REQ AC6) */
static int hb_json(char *buf, size_t n) {
    ems_hb_info_t hb;
    link_manager_fill_hb(&hb, ems_now_ms());
    int len = ems_proto_hb_line(buf, n, &hb);
    if (len < 6) {
        return -1;
    }
    len -= 6;
    buf[len] = '\0';
    return len;
}

static int chr_access(uint16_t conn, uint16_t attr, struct ble_gatt_access_ctxt *ctxt, void *arg) {
    (void)conn;
    (void)attr;
    (void)arg;
    if (ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR && ble_uuid_cmp(ctxt->chr->uuid, &u_hb.u) == 0) {
        char b[160];
        int n = hb_json(b, sizeof b);
        if (n < 0) {
            return BLE_ATT_ERR_UNLIKELY;
        }
        return os_mbuf_append(ctxt->om, b, (uint16_t)n) == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
    }
    if (ctxt->op == BLE_GATT_ACCESS_OP_WRITE_CHR && ble_uuid_cmp(ctxt->chr->uuid, &u_rbhb.u) == 0) {
        if (OS_MBUF_PKTLEN(ctxt->om) != 1) { /* AC7: exactly 1 byte */
            return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
        }
        uint8_t v = 0;
        os_mbuf_copydata(ctxt->om, 0, 1, &v);
        s_rb01_hb_ms = ems_now_ms();
        return 0;
    }
    return BLE_ATT_ERR_UNLIKELY;
}

static const struct ble_gatt_svc_def s_svcs[] = {
    {.type = BLE_GATT_SVC_TYPE_PRIMARY,
     .uuid = &u_svc.u,
     .characteristics =
         (struct ble_gatt_chr_def[]){
             {.uuid = &u_frames.u,
              .access_cb = chr_access,
              .val_handle = &s_h_frames,
              .flags = BLE_GATT_CHR_F_NOTIFY},
             {.uuid = &u_hb.u,
              .access_cb = chr_access,
              .val_handle = &s_h_hb,
              .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_NOTIFY},
             {.uuid = &u_rbhb.u, .access_cb = chr_access, .flags = BLE_GATT_CHR_F_WRITE_NO_RSP},
             {0}}},
    {0}};

static int gap_event(struct ble_gap_event *ev, void *arg);

static void adv_start(void) {
    struct ble_hs_adv_fields f = {0};
    f.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    f.name = (const uint8_t *)s_name;
    f.name_len = (uint8_t)strlen(s_name);
    f.name_is_complete = 1;
    struct ble_hs_adv_fields rsp = {0};
    rsp.uuids128 = (ble_uuid128_t *)&u_svc;
    rsp.num_uuids128 = 1;
    rsp.uuids128_is_complete = 1;
    struct ble_gap_adv_params ap = {.conn_mode = BLE_GAP_CONN_MODE_UND,
                                    .disc_mode = BLE_GAP_DISC_MODE_GEN};
    if (ble_gap_adv_set_fields(&f) != 0 || ble_gap_adv_rsp_set_fields(&rsp) != 0) {
        ESP_LOGE(TAG, "adv fields");
        return;
    }
    int rc = ble_gap_adv_start(s_own_addr_type, NULL, BLE_HS_FOREVER, &ap, gap_event, NULL);
    s_advertising = (rc == 0);
    if (rc != 0) {
        ESP_LOGW(TAG, "adv start rc=%d", rc);
    }
}

static void adv_stop(void) {
    if (s_advertising) {
        ble_gap_adv_stop();
        s_advertising = false;
    }
}

static int gap_event(struct ble_gap_event *ev, void *arg) {
    (void)arg;
    switch (ev->type) {
    case BLE_GAP_EVENT_CONNECT:
        s_advertising = false;
        if (ev->connect.status == 0) {
            s_conn = ev->connect.conn_handle;
            s_connected = true;
            ESP_LOGI(TAG, "central connected");
        }
        break;
    case BLE_GAP_EVENT_DISCONNECT:
        s_connected = false;
        s_sub_frames = false;
        s_sub_hb = false;
        s_conn = BLE_HS_CONN_HANDLE_NONE;
        ESP_LOGI(TAG, "central disconnected");
        break;
    case BLE_GAP_EVENT_SUBSCRIBE:
        if (ev->subscribe.attr_handle == s_h_frames) {
            s_sub_frames = ev->subscribe.cur_notify != 0;
        } else if (ev->subscribe.attr_handle == s_h_hb) {
            s_sub_hb = ev->subscribe.cur_notify != 0;
        }
        break;
    case BLE_GAP_EVENT_ADV_COMPLETE:
        s_advertising = false;
        break;
    default:
        break;
    }
    return 0;
}

static void on_sync(void) {
    if (ble_hs_id_infer_auto(0, &s_own_addr_type) == 0) {
        s_synced = true;
    }
}

/* REQ-BLE-004: a failed notification is dropped and counted, never waited on. */
static void notify(uint16_t handle, const uint8_t *buf, size_t len) {
    struct os_mbuf *om = ble_hs_mbuf_from_flat(buf, (uint16_t)len);
    if (om == NULL || ble_gatts_notify_custom(s_conn, handle, om) != 0) {
        s_tx_drop++;
    }
}

static void send_items(const ems_proto_item_t *it, size_t n) {
    uint16_t mtu = ble_att_mtu(s_conn);
    uint8_t out[256];
    size_t pos = 0;
    while (pos < n) {
        size_t used = 0;
        size_t bytes = ems_proto_ble_pack(it + pos, n - pos, (uint8_t)s_cfg->node_id, mtu, out,
                                          sizeof out, &used);
        if (used == 0) {
            break;
        }
        notify(s_h_frames, out, bytes);
        pos += used;
    }
}

static void host_task(void *arg) {
    (void)arg;
    nimble_port_run();
    nimble_port_freertos_deinit();
}

static void link_ble_task(void *arg) {
    (void)arg;
    int wdt = ems_wdt_register("link_ble");
    uint32_t tick = 0;
    uint32_t unneeded_since = 0;
    TickType_t last = xTaskGetTickCount();
    for (;;) {
        uint32_t now = ems_now_ms();
        bool want = s_synced && link_manager_should_send(EMS_LINK_BLE);
        bool healthy = s_connected && s_sub_frames;
        link_manager_set_health(EMS_LINK_BLE, healthy);
        link_manager_set_reported(EMS_LINK_BLE, healthy);
        if (want) {
            unneeded_since = 0;
            if (!s_connected && !s_advertising) {
                adv_start(); /* AC4 */
            }
        } else {
            adv_stop();
            if (s_connected) {
                if (unneeded_since == 0) {
                    unneeded_since = now ? now : 1;
                } else if ((uint32_t)(now - unneeded_since) >= UNNEEDED_DROP_MS) {
                    ble_gap_terminate(s_conn, BLE_ERR_REM_USER_CONN_TERM);
                    unneeded_since = 0;
                }
            }
        }
        if (want && healthy) {
            bool snap = (tick % 4u) == 3u;
            size_t n = snap ? ems_store_snapshot(EMS_CONS_BLE, s_items, EMS_MAX_CH)
                            : ems_store_take_dirty(EMS_CONS_BLE, s_items, EMS_MAX_CH);
            if (n > 0) {
                send_items(s_items, n);
            }
            if (snap && s_sub_hb) { /* AC6: 1 Hz */
                char b[160];
                int len = hb_json(b, sizeof b);
                if (len > 0) {
                    notify(s_h_hb, (const uint8_t *)b, (size_t)len);
                }
            }
        }
        tick++;
        ems_wdt_feed(wdt);
        vTaskDelayUntil(&last, pdMS_TO_TICKS(TICK_MS));
    }
}

void link_ble_start(const ems_config_t *cfg) {
    if (!cfg->ble.enabled) {
        return; /* REQ-GEN-012 */
    }
    s_cfg = cfg;
    uint8_t mac[6] = {0};
    esp_read_mac(mac, ESP_MAC_BT);
    (void)snprintf(s_name, sizeof s_name, "RB-EMS-%02X%02X", mac[4], mac[5]); /* REQ-BLE-001 */
    if (nimble_port_init() != ESP_OK) {
        ESP_LOGE(TAG, "nimble_port_init failed");
        return;
    }
    ble_hs_cfg.sync_cb = on_sync;
    ble_svc_gap_init();
    ble_svc_gatt_init();
    if (ble_gatts_count_cfg(s_svcs) != 0 || ble_gatts_add_svcs(s_svcs) != 0) {
        ESP_LOGE(TAG, "GATT table failed");
        return;
    }
    ble_svc_gap_device_name_set(s_name);
    nimble_port_freertos_init(host_task);
    xTaskCreatePinnedToCore(link_ble_task, "link_ble", 4096, NULL, 4, NULL, 0);
    ESP_LOGI(TAG, "%s", s_name);
}
