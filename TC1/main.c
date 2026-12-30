#include "main.h"

#include "user_gpio.h"
#include "user_wifi.h"
#include "time_server/user_rtc.h"
#include "user_power.h"
#include "mqtt_server/user_mqtt_client.h"
#include "http_server/app_httpd.h"
#include "timed_task/timed_task.h"

char rtc_init = 0; //sntp校时成功标志位
uint32_t total_time = 0;
char str_mac[16] = { 0 };

system_config_t* sys_config;
user_config_t* user_config;

mico_gpio_t Relay[Relay_NUM] = { Relay_0, Relay_1, Relay_2, Relay_3, Relay_4, Relay_5 };

/* MICO system callback: Restore default configuration provided by application */
void appRestoreDefault_callback(void * const user_config_data, uint32_t size)
{
    UNUSED_PARAMETER(size);

    user_config_t* userConfigDefault = user_config_data;
    memset(userConfigDefault, 0, sizeof(user_config_t));
    userConfigDefault->version = USER_CONFIG_VERSION;

    int i;
    for (i = 0; i < SOCKET_NUM; i++)
    {
        userConfigDefault->socket_status[i] = 1;
        sprintf(userConfigDefault->socket_name[i], "插座-%d", i + 1);
    }
    for (i = 0; i < MAX_TASK_NUM; i++)
    {
        userConfigDefault->timed_tasks[i].on_use = false;
    }
    userConfigDefault->led_enable = 1;
    userConfigDefault->child_lock = 0;
    userConfigDefault->power_on_state = 0;
    userConfigDefault->btn_mask = 0x3F;
    //mico_system_context_update(sys_config);
}

int application_start(void)
{
    int i;
    tc1_log("start version[%s]", VERSION);

    //char main_num=0;
    OSStatus err = kNoErr;

    // Create mico system context and read application's config data from flash
    sys_config = mico_system_context_init(sizeof(user_config_t));
    user_config = ((system_context_t*)sys_config)->user_config_data;
    require_action(user_config, exit, err = kNoMemoryErr);

    err = mico_system_init(sys_config);
    require_noerr(err, exit);

    uint8_t mac[8];
    mico_wlan_get_mac_address(mac);
    sprintf(str_mac, "%02X%02X%02X%02X%02X%02X",
        mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    tc1_log("str_mac[%s]", str_mac);

    bool open_ap = false;
    MicoGpioInitialize((mico_gpio_t)Button, INPUT_PULL_UP);
    if (!MicoGpioInputGet(Button))
    {   //开机时按钮状态
        tc1_log("press ap_init");
        ApInit(false);
        open_ap = true;
    }

    if (user_config->version == 0x22)
    {
        // In-place migration from v2.2.1 -> v2.2.2: preserve all existing settings
        user_config->led_enable = 1;
        user_config->child_lock = 0;
        user_config->power_on_state = 0;
        user_config->btn_mask = 0x3F;
        user_config->version = USER_CONFIG_VERSION;
        mico_system_context_update(sys_config);
        tc1_log("Migrated user_config 0x22 -> 0x23");
    }
    else if (user_config->version != USER_CONFIG_VERSION)
    {
        tc1_log("WARNING: user_config version mismatch (%d != %d), resetting user params only (Wi-Fi kept)!",
            user_config->version, USER_CONFIG_VERSION);
        appRestoreDefault_callback(user_config, sizeof(user_config_t));
        mico_system_context_update(sys_config);
    }

    MicoGpioInitialize((mico_gpio_t) Led, OUTPUT_PUSH_PULL);
    for (i = 0; i < Relay_NUM; i++)
    {
        MicoGpioInitialize(Relay[i], OUTPUT_PUSH_PULL);
        unsigned char init_on = user_config->socket_status[i];
        if (user_config->power_on_state == 1) init_on = 0;
        else if (user_config->power_on_state == 2) init_on = 1;
        UserRelaySet(i, init_on);
    }
    MicoSysLed(0);

    if (sys_config->micoSystemConfig.name[0] == 1 || (unsigned char)sys_config->micoSystemConfig.name[0] < 0x20)
    {
        sprintf(sys_config->micoSystemConfig.name, ZTC1_NAME, str_mac+8);
    }

    // Clean up any uninitialized AP name/key bytes from previous firmware layouts
    bool ap_dirty = false;
    for (i = 0; i < 32 && user_config->ap_name[i]; i++)
    {
        if ((unsigned char)user_config->ap_name[i] < 0x20 || (unsigned char)user_config->ap_name[i] > 0x7e)
        {
            ap_dirty = true;
            break;
        }
    }
    if (ap_dirty || user_config->ap_name[0] == 0)
    {
        sprintf(user_config->ap_name, ZZ_AP_NAME, str_mac + 6);
        sprintf(user_config->ap_key, "%s", ZZ_AP_KEY);
        mico_system_context_update(sys_config);
    }

    tc1_log("user:%s",user_config->user);
    tc1_log("device name:%s",sys_config->micoSystemConfig.name);
    tc1_log("mqtt_ip:%s",user_config->mqtt_ip);
    tc1_log("mqtt_port:%d",user_config->mqtt_port);
    tc1_log("mqtt_user:%s",user_config->mqtt_user);
    //tc1_log("mqtt_password:%s",user_config->mqtt_password);
    tc1_log("version:%d",user_config->version);

    WifiInit();
    if (!open_ap)
    {
        if (sys_config->micoSystemConfig.ssid[0] == 0)
        {
            ApInit(true);
        }
        else
        {
            WifiConnect(sys_config->micoSystemConfig.ssid,
                sys_config->micoSystemConfig.user_key);
        }
    }
    KeyInit();
    err = UserMqttInit();
    require_noerr(err, exit);
    err = UserRtcInit();
    require_noerr(err, exit);
    PowerInit();
    AppHttpdStart(); // start http server thread

    while (1)
    {
        UserMqttHassPower();

        time_t now = UserGetUtcTime();
        if (user_config->task_top && now >= user_config->task_top->prs_time)
        {
            ProcessTask();
        }
        mico_thread_msleep(1000);
    }

exit:
    tc1_log("application_start ERROR!");
    return 0;
}

