/**
 ******************************************************************************
 * @file    app_https.c
 * @author  QQ DING
 * @version V1.0.0
 * @date    1-September-2015
 * @brief   The main HTTPD server initialization and wsgi handle.
 ******************************************************************************
 *
 *  The MIT License
 *  Copyright (c) 2016 MXCHIP Inc.
 *
 *  Permission is hereby granted, free of charge, to any person obtaining a copy
 *  of this software and associated documentation files (the "Software"), to deal
 *  in the Software without restriction, including without limitation the rights
 *  to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 *  copies of the Software, and to permit persons to whom the Software is furnished
 *  to do so, subject to the following conditions:
 *
 *  The above copyright notice and this permission notice shall be included in
 *  all copies or substantial portions of the Software.
 *
 *  THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 *  IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 *  FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 *  AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY,
 *  WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR
 *  IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 *
 ******************************************************************************
 */

#include <time.h>
#include <httpd.h>
#include <http_parse.h>
#include <http-strings.h>

#include "mico.h"
#include "httpd_priv.h"
#include "app_httpd.h"
#include "user_gpio.h"
#include "user_wifi.h"
#include "user_power.h"
#include "main.h"
#include "web_data.c"
#include "web_log.h"
#include "timed_task/timed_task.h"
#include "time_server/user_rtc.h"
#include "ota_server/user_ota.h"
#include "mqtt_server/user_mqtt_client.h"

static bool is_http_init;
static bool is_handlers_registered;
const struct httpd_wsgi_call g_app_handlers[];
char power_info_json[1600] = { 0 };
char up_time[24] = "00:00:00";

static void SanitizeJsonField(char *s)
{
    if (!s) return;
    for (; *s; s++)
    {
        unsigned char c = (unsigned char)*s;
        if (c < 0x20 || c == '"' || c == '\\')
        {
            *s = ' ';
        }
    }
}

static void CopySafeJsonStr(char *dst, const char *src, size_t dst_size)
{
    if (!dst || dst_size == 0) return;
    if (!src) { dst[0] = 0; return; }
    strncpy(dst, src, dst_size - 1);
    dst[dst_size - 1] = 0;
    SanitizeJsonField(dst);
}

/*
void GetPraFromUrl(char* url, char* pra, char* val)
{
    char* sub = strstr(url, pra);
    if (sub == NULL)
    {
        val[0] = 0;
        return;
    }
    sub = strstr(sub, "=");
    if (sub == NULL)
    {
        val[0] = 0;
        return;
    }
    int len = strlen(sub);
    int n = 0;
    for (int i = 0; i < len; i++)
    {
        if (sub[i] == '&' || i == len - 1)
        {
            n = len;
            break;
        }
    }
    if (n > 0)
    {
        strncpy(val, sub + 1, n - 1);
        val[n - 1] = 0;
        return;
    }
    val[0] = 0;
}
*/

static int HttpGetIndexPage(httpd_request_t *req)
{
    OSStatus err = kNoErr;

    err = httpd_send_all_header(req, HTTP_RES_200, sizeof(web_index_html), HTTP_CONTENT_HTML_ZIP);
    require_noerr_action(err, exit, http_log("ERROR: Unable to send http index headers."));

    err = httpd_send_body(req->sock, web_index_html, sizeof(web_index_html));
    require_noerr_action(err, exit, http_log("ERROR: Unable to send http index body."));

exit:
    return err;
}

static int HttpGetDemoPage(httpd_request_t *req)
{
    OSStatus err = kNoErr;
    err = httpd_send_all_header(req, HTTP_RES_200, sizeof(web_index_html), HTTP_CONTENT_HTML_ZIP);
    require_noerr_action(err, exit, http_log("ERROR: Unable to send http demo headers."));

    err = httpd_send_body(req->sock, web_index_html, sizeof(web_index_html));
    require_noerr_action(err, exit, http_log("ERROR: Unable to send http demo body."));
exit:
    return err;
}

static int HttpGetAssets(httpd_request_t *req)
{
    OSStatus err = kNoErr;
    send_http("", 0, exit, &err);
exit:
    return err;
}

static int HttpGetTc1Status(httpd_request_t *req)
{
    char* sockets = GetSocketStatus();
    char* tc1_status = malloc(1280);
    char names_buf[SOCKET_NUM * (SOCKET_NAME_LENGTH + 4) + 8] = { 0 };
    char *p = names_buf;
    int i;
    for (i = 0; i < SOCKET_NUM; i++)
    {
        char tmp_name[SOCKET_NAME_LENGTH];
        if (user_config->socket_name[i][0] == 0)
            sprintf(tmp_name, "插座-%d", i + 1);
        else
            CopySafeJsonStr(tmp_name, user_config->socket_name[i], sizeof(tmp_name));
        p += sprintf(p, "%s\"%s\"", i == 0 ? "" : ",", tmp_name);
    }

    char s_ssid[33], s_pwd[65], s_ap[33], s_ap_pwd[33], s_mq_ip[33], s_mq_usr[33], s_mq_pwd[33], s_dev[33];
    CopySafeJsonStr(s_ssid, sys_config->micoSystemConfig.ssid, sizeof(s_ssid));
    CopySafeJsonStr(s_pwd, sys_config->micoSystemConfig.user_key, sizeof(s_pwd));
    CopySafeJsonStr(s_ap, user_config->ap_name, sizeof(s_ap));
    CopySafeJsonStr(s_ap_pwd, user_config->ap_key, sizeof(s_ap_pwd));
    CopySafeJsonStr(s_mq_ip, MQTT_SERVER, sizeof(s_mq_ip));
    CopySafeJsonStr(s_mq_usr, MQTT_SERVER_USR, sizeof(s_mq_usr));
    CopySafeJsonStr(s_mq_pwd, MQTT_SERVER_PWD, sizeof(s_mq_pwd));
    CopySafeJsonStr(s_dev, sys_config->micoSystemConfig.name, sizeof(s_dev));

    LinkStatusTypeDef link_status;
    memset(&link_status, 0, sizeof(link_status));
    micoWlanGetLinkStatus(&link_status);
    int cur_mode = link_status.is_connected ? 1 : ip_status.mode;

    sprintf(tc1_status, TC1_STATUS_JSON, sockets, names_buf, cur_mode,
        s_ssid, s_pwd, s_ap, s_ap_pwd, s_mq_ip, MQTT_SERVER_PORT, s_mq_usr, s_mq_pwd,
        UserMqttIsConnect() ? 1 : 0,
        VERSION, str_mac, s_dev,
        ip_status.ip, ip_status.mask, ip_status.gateway,
        user_config->led_enable ? 1 : 0,
        user_config->child_lock ? 1 : 0,
        (int)user_config->power_on_state,
        (int)user_config->btn_mask,
        (long)UserGetUtcTime(), 0L);

    OSStatus err = kNoErr;
    send_http(tc1_status, strlen(tc1_status), exit, &err);

exit:
    if (tc1_status) free(tc1_status);
    return err;
}

static int HttpSetSocketName(httpd_request_t *req)
{
    OSStatus err = kNoErr;
    char buf[64] = { 0 };
    err = httpd_get_data(req, buf, sizeof(buf) - 1);
    require_noerr(err, exit);

    int idx = -1;
    char *space = strchr(buf, ' ');
    if (space != NULL)
    {
        *space = 0;
        idx = atoi(buf);
        char *name = space + 1;
        SanitizeJsonField(name);
        if (idx >= 0 && idx < SOCKET_NUM && name[0] != 0)
        {
            strncpy(user_config->socket_name[idx], name, SOCKET_NAME_LENGTH - 1);
            user_config->socket_name[idx][SOCKET_NAME_LENGTH - 1] = 0;
            mico_system_context_update(sys_config);
            if (UserMqttIsConnect())
            {
                UserMqttHassAuto(idx + 1);
            }
            send_http("OK", 2, exit, &err);
            return err;
        }
    }
    send_http("NO", 2, exit, &err);
exit:
    return err;
}

static int HttpSetDeviceName(httpd_request_t *req)
{
    OSStatus err = kNoErr;
    char buf[40] = { 0 };
    err = httpd_get_data(req, buf, sizeof(buf) - 1);
    require_noerr(err, exit);
    SanitizeJsonField(buf);
    if (buf[0] != 0)
    {
        strncpy(sys_config->micoSystemConfig.name, buf, 31);
        sys_config->micoSystemConfig.name[31] = 0;
        mico_system_context_update(sys_config);
        send_http("OK", 2, exit, &err);
        return err;
    }
    send_http("NO", 2, exit, &err);
exit:
    return err;
}

static int HttpSetDeviceOpts(httpd_request_t *req)
{
    OSStatus err = kNoErr;
    char buf[48] = { 0 };
    err = httpd_get_data(req, buf, sizeof(buf) - 1);
    require_noerr(err, exit);

    int led = user_config->led_enable;
    int lock = user_config->child_lock;
    int pwr = user_config->power_on_state;
    int mask = user_config->btn_mask;
    if (sscanf(buf, "%d %d %d %d", &led, &lock, &pwr, &mask) == 4)
    {
        user_config->led_enable = led ? 1 : 0;
        user_config->child_lock = lock ? 1 : 0;
        user_config->power_on_state = (pwr >= 0 && pwr <= 2) ? (char)pwr : 0;
        user_config->btn_mask = (unsigned char)(mask & 0x3F);
        UserLedRefresh();
        mico_system_context_update(sys_config);
        if (UserMqttIsConnect())
        {
            UserMqttSendLedState();
            UserMqttSendLockState();
        }
        send_http("OK", 2, exit, &err);
        return err;
    }
    send_http("NO", 2, exit, &err);
exit:
    return err;
}

static int HttpSystemReboot(httpd_request_t *req)
{
    OSStatus err = kNoErr;
    send_http("OK", 2, exit, &err);
    mico_rtos_thread_msleep(300);
    MicoSystemReboot();
exit:
    return err;
}

static int HttpSystemReset(httpd_request_t *req)
{
    OSStatus err = kNoErr;
    appRestoreDefault_callback(user_config, sizeof(user_config_t));
    sys_config->micoSystemConfig.ssid[0] = 0;
    sys_config->micoSystemConfig.user_key[0] = 0;
    mico_system_context_update(sys_config);
    send_http("OK", 2, exit, &err);
    mico_rtos_thread_msleep(300);
    MicoSystemReboot();
exit:
    return err;
}

static int HttpSetSocketStatus(httpd_request_t *req)
{
    OSStatus err = kNoErr;

    int buf_size = 512;
    char *buf = malloc(buf_size);

    err = httpd_get_data(req, buf, buf_size);
    require_noerr(err, exit);

    SetSocketStatus(buf);

    send_http("OK", 2, exit, &err);

exit:
    if (buf) free(buf);
    return err;
}

static int HttpGetPowerInfo(httpd_request_t *req)
{
    OSStatus err = kNoErr;
    char buf[16];
    err = httpd_get_data(req, buf, 16);
    require_noerr(err, exit);

    int idx = 0;
    sscanf(buf, "%d", &idx);

    //计算系统运行时间
    mico_time_t past_ms = 0;
    mico_time_get_time(&past_ms);
    int past = past_ms / 1000;
    int d = past / 3600 / 24;
    int h = past / 3600 % 24;
    int m = past / 60 % 60;
    int s = past % 60;
    sprintf(up_time, "%d - %02d:%02d:%02d", d, h, m, s);

    char* powers = GetPowerRecord(idx);
    char* sockets = GetSocketStatus();
    sprintf(power_info_json, POWER_INFO_JSON, sockets, power_record.idx, PW_NUM, p_count, real_time_power / 10, powers, up_time,
        UserMqttIsConnect() ? 1 : 0, user_config->led_enable ? 1 : 0, user_config->child_lock ? 1 : 0);
    send_http(power_info_json, strlen(power_info_json), exit, &err);
exit:
    return err;
}

static int HttpGetWifiConfig(httpd_request_t *req)
{
    OSStatus err = kNoErr;
    char* status = "test";
    send_http(status, strlen(status), exit, &err);
exit:
    return err;
}

static int HttpSetWifiConfig(httpd_request_t *req)
{
    OSStatus err = kNoErr;

    int buf_size = 97;
    char *buf = calloc(1, buf_size);
    int mode = -1;
    char *wifi_ssid = calloc(1, 33);
    char *wifi_key = calloc(1, 33);

    err = httpd_get_data(req, buf, buf_size - 1);
    require_noerr(err, exit);

    sscanf(buf, "%d %32s %32s", &mode, wifi_ssid, wifi_key);
    if (mode == 1)
    {
        WifiConnect(wifi_ssid, wifi_key);
    }
    else
    {
        ApConfig(wifi_ssid, wifi_key);
    }

    send_http("OK", 2, exit, &err);

exit:
    if (buf) free(buf);
    if (wifi_ssid) free(wifi_ssid);
    if (wifi_key) free(wifi_key);
    return err;
}

static int HttpGetWifiScan(httpd_request_t *req)
{
    OSStatus err = kNoErr;
    if (scaned)
    {
        scaned = false;
        send_http(wifi_ret, strlen(wifi_ret), exit, &err);
        free(wifi_ret);
    }
    else
    {
        send_http("NO", 2, exit, &err);
    }

exit:
    return err;
}

static int HttpSetWifiScan(httpd_request_t *req)
{
    micoWlanStartScanAdv();
    OSStatus err = kNoErr;
    send_http("OK", 2, exit, &err);
exit:
    return err;
}

static int HttpSetMqttConfig(httpd_request_t *req)
{
    OSStatus err = kNoErr;

    int buf_size = 160;
    char *buf = calloc(1, buf_size);

    err = httpd_get_data(req, buf, buf_size - 1);
    require_noerr(err, exit);

    memset(MQTT_SERVER, 0, SETTING_MQTT_STRING_LENGTH_MAX);
    MQTT_SERVER_PORT = 0;
    memset(MQTT_SERVER_USR, 0, SETTING_MQTT_STRING_LENGTH_MAX);
    memset(MQTT_SERVER_PWD, 0, SETTING_MQTT_STRING_LENGTH_MAX);

    sscanf(buf, "%31s %d %31s %31s", MQTT_SERVER, &MQTT_SERVER_PORT, MQTT_SERVER_USR, MQTT_SERVER_PWD);
    mico_system_context_update(sys_config);

    send_http("OK", 2, exit, &err);

exit:
    if (buf) free(buf);
    return err;
}

static int HttpGetLog(httpd_request_t *req)
{
    OSStatus err = kNoErr;
    char* logs = GetLogRecord();
    send_http(logs, strlen(logs), exit, &err);

exit:
    return err;
}

static int HttpGetTasks(httpd_request_t *req)
{
    OSStatus err = kNoErr;
    char* tasks_str = GetTaskStr();
    send_http(tasks_str, strlen(tasks_str), exit, &err);

exit:
    if (tasks_str) free(tasks_str);
    return err;
}

static int HttpAddTask(httpd_request_t *req)
{
    OSStatus err = kNoErr;

    //1577369623 4 0 0
    char buf[32] = { 0 };
    err = httpd_get_data(req, buf, sizeof(buf) - 1);
    require_noerr(err, exit);

    pTimedTask task = NewTask();
    if (task == NULL)
    {
        http_log("NewTask() error, max task num = %d!", MAX_TASK_NUM);
        char* mess = "NO SPACE";
        send_http(mess, strlen(mess), exit, &err);
        return err;
    }
    int re = sscanf(buf, "%ld %d %d %d", &task->prs_time, &task->socket_idx, &task->on, &task->weekday);
    http_log("AddTask buf[%s] re[%d] (%ld %d %d %d)",
        buf, re, task->prs_time, task->socket_idx, task->on, task->weekday);
    task->socket_idx--;
    if (task->prs_time < 1577428136 || task->prs_time > 9577428136
        || task->socket_idx < 0 || task->socket_idx > 5
        || (task->on != 0 && task->on != 1))
    {
        http_log("AddTask Error!");
        re = 0;
    }

    char* mess = (re == 4 && AddTask(task)) ? "OK" : "NO";

    send_http(mess, strlen(mess), exit, &err);
exit:
    return err;
}

static int HttpDelTask(httpd_request_t *req)
{
    OSStatus err = kNoErr;

    char* time_str = strstr(req->filename, "/task/");
    if (!time_str)
    {
        http_log("HttpDelTask url[%s] err", req->filename);
        return err;
    }
    http_log("HttpDelTask url[%s] time_str[%s][%s]", req->filename, time_str, time_str + 6);

    int time1;
    sscanf(time_str + 6, "%d", &time1);

    char* mess = DelTask(time1) ? "OK" : "NO";

    send_http(mess, strlen(mess), exit, &err);
exit:
    return err;
}

static int Otastatus(httpd_request_t *req)
{
    OSStatus err = kNoErr;
    char buf[16] = { 0 };
    sprintf(buf, "%.2f", ota_progress);
    send_http(buf, strlen(buf), exit, &err);
exit:
    return err;
}

static int OtaStart(httpd_request_t *req)
{
    OSStatus err = kNoErr;
    char buf[256] = { 0 };
    err = httpd_get_data(req, buf, sizeof(buf) - 1);
    require_noerr(err, exit);

    http_log("OtaStart ota_url[%s]", buf);
    UserOtaStart(buf, NULL);

    send_http("OK", 2, exit, &err);
exit:
    return err;
}

static int HttpOtaUpload(httpd_request_t *req)
{
    OSStatus err = kNoErr;
    char *hdr_buf = NULL;
    uint8_t *chunk = NULL;

    if (!req->hdr_parsed)
    {
        hdr_buf = malloc(HTTPD_MAX_MESSAGE);
        if (!hdr_buf)
        {
            send_http("NO MEM", 6, exit, &err);
            return err;
        }
        if (httpd_parse_hdr_tags(req, req->sock, hdr_buf, HTTPD_MAX_MESSAGE) != kNoErr)
        {
            free(hdr_buf);
            send_http("HDR ERR", 7, exit, &err);
            return err;
        }
        free(hdr_buf);
        req->hdr_parsed = 1;
    }

    mico_logic_partition_t *ota_part = MicoFlashGetInfo(MICO_PARTITION_OTA_TEMP);
    if (!ota_part || req->body_nbytes <= 1024 || (uint32_t)req->body_nbytes > ota_part->partition_length)
    {
        ota_log("Local OTA invalid size: %d", req->body_nbytes);
        send_http("SIZE ERR", 8, exit, &err);
        return err;
    }

    uint32_t total = (uint32_t)req->body_nbytes;
    uint32_t offset = 0;
    uint32_t received = 0;
    CRC16_Context crc_ctx;
    uint16_t crc16 = 0;

    ota_progress = 0;
    ota_log("Local OTA start, len=%lu", (unsigned long)total);
    MicoFlashErase(MICO_PARTITION_OTA_TEMP, 0x0, total);
    CRC16_Init(&crc_ctx);

    chunk = malloc(1024);
    if (!chunk)
    {
        send_http("NO MEM", 6, exit, &err);
        return err;
    }

    int empty_retries = 0;
    while (received < total)
    {
        fd_set rfds;
        struct timeval tv;
        FD_ZERO(&rfds);
        FD_SET(req->sock, &rfds);
        tv.tv_sec = 5;
        tv.tv_usec = 0;
        int sel = select(req->sock + 1, &rfds, NULL, NULL, &tv);
        if (sel <= 0)
        {
            if (++empty_retries >= 3)
            {
                ota_log("Local OTA timeout at %lu/%lu", (unsigned long)received, (unsigned long)total);
                break;
            }
            continue;
        }
        empty_retries = 0;
        int want = (total - received) > 1024 ? 1024 : (int)(total - received);
        int r = recv(req->sock, (char *)chunk, want, 0);
        if (r <= 0)
        {
            ota_log("Local OTA recv error at %lu/%lu (r=%d)", (unsigned long)received, (unsigned long)total, r);
            break;
        }
        CRC16_Update(&crc_ctx, chunk, r);
        MicoFlashWrite(MICO_PARTITION_OTA_TEMP, &offset, chunk, r);
        received += (uint32_t)r;
        ota_progress = (float)received * 100.0f / (float)total;
    }
    free(chunk);

    if (received != total)
    {
        ota_progress = -1;
        send_http("RECV ERR", 8, exit, &err);
        return err;
    }

    CRC16_Final(&crc_ctx, &crc16);
    ota_progress = 100;
    ota_log("Local OTA success: len=%lu crc16=0x%04x", (unsigned long)total, crc16);
    mico_ota_switch_to_new_fw(total, crc16);
    send_http("OK", 2, exit, &err);
    mico_rtos_thread_msleep(300);
    mico_system_power_perform(mico_system_context_get(), eState_Software_Reset);
exit:
    return err;
}

const struct httpd_wsgi_call g_app_handlers[] = {
    { "/", HTTPD_HDR_DEFORT, 0, HttpGetIndexPage, NULL, NULL, NULL },
    { "/demo", HTTPD_HDR_DEFORT, 0, HttpGetDemoPage, NULL, NULL, NULL },
    { "/assets", HTTPD_HDR_ADD_SERVER|HTTPD_HDR_ADD_CONN_CLOSE, APP_HTTP_FLAGS_NO_EXACT_MATCH, HttpGetAssets, NULL, NULL, NULL },
    { "/socket/name", HTTPD_HDR_DEFORT, 0, NULL, HttpSetSocketName, NULL, NULL },
    { "/socket", HTTPD_HDR_DEFORT, 0, NULL, HttpSetSocketStatus, NULL, NULL },
    { "/device/name", HTTPD_HDR_DEFORT, 0, NULL, HttpSetDeviceName, NULL, NULL },
    { "/device/opts", HTTPD_HDR_DEFORT, 0, NULL, HttpSetDeviceOpts, NULL, NULL },
    { "/status", HTTPD_HDR_DEFORT, 0, HttpGetTc1Status, NULL, NULL, NULL },
    { "/power", HTTPD_HDR_DEFORT, 0, HttpGetPowerInfo, HttpGetPowerInfo, NULL, NULL },
    { "/wifi/config", HTTPD_HDR_DEFORT, 0, HttpGetWifiConfig, HttpSetWifiConfig, NULL, NULL },
    { "/wifi/scan", HTTPD_HDR_DEFORT, 0, HttpGetWifiScan, HttpSetWifiScan, NULL, NULL },
    { "/mqtt/config", HTTPD_HDR_DEFORT, 0, NULL, HttpSetMqttConfig, NULL, NULL },
    { "/log", HTTPD_HDR_DEFORT, 0, HttpGetLog, NULL, NULL, NULL },
    { "/task", HTTPD_HDR_DEFORT, APP_HTTP_FLAGS_NO_EXACT_MATCH, HttpGetTasks, HttpAddTask, NULL, HttpDelTask },
    { "/ota/upload", HTTPD_HDR_DEFORT, 0, NULL, HttpOtaUpload, NULL, NULL },
    { "/ota", HTTPD_HDR_DEFORT, 0, Otastatus, OtaStart, NULL, NULL },
    { "/system/reboot", HTTPD_HDR_DEFORT, 0, NULL, HttpSystemReboot, NULL, NULL },
    { "/system/reset", HTTPD_HDR_DEFORT, 0, NULL, HttpSystemReset, NULL, NULL },
};

static int g_app_handlers_no = sizeof(g_app_handlers)/sizeof(struct httpd_wsgi_call);

static void AppHttpRegisterHandlers()
{
    int rc;
    rc = httpd_register_wsgi_handlers((struct httpd_wsgi_call *)g_app_handlers, g_app_handlers_no);
    if (rc) {
        http_log("failed to register test web handler");
    }
}

static int _AppHttpdStart()
{
    OSStatus err = kNoErr;
    http_log("initializing web-services");

    /*Initialize HTTPD*/
    if(is_http_init == false) {
        err = httpd_init();
        require_noerr_action(err, exit, http_log("failed to initialize httpd"));
        is_http_init = true;
    }

    /*Start http thread*/
    err = httpd_start();
    if(err != kNoErr) {
        http_log("failed to start httpd thread");
        httpd_shutdown();
    }
exit:
    return err;
}

int AppHttpdStart(void)
{
    OSStatus err = kNoErr;

    err = _AppHttpdStart();
    require_noerr(err, exit);

    if (is_handlers_registered == false) {
        AppHttpRegisterHandlers();
        is_handlers_registered = true;
    }

exit:
    return err;
}

int AppHttpdStop()
{
    OSStatus err = kNoErr;

    /* HTTPD and services */
    http_log("stopping down httpd");
    err = httpd_stop();
    require_noerr_action(err, exit, http_log("failed to halt httpd"));

exit:
    return err;
}
