/*
 * テスト用の仮想キースキャンドライバー。
 *
 * 本物のスイッチの代わりに、接続している間だけ、
 * period-ms ごとに (row 0, column 0) のキーを press-ms だけ押して離す。
 * どのキーが送られるかはキーマップ側（&kp A など）で決まる。
 *
 * 「接続している」の意味は役割によって変わる:
 *   - 単体キーボード / split の central: PC（USB または BLE）とつながっている
 *   - split の peripheral: central（ドングルなど）と BLE でつながっている
 */

#define DT_DRV_COMPAT zmk_kscan_periodic_test

#include <zephyr/device.h>
#include <zephyr/drivers/kscan.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#if IS_ENABLED(CONFIG_ZMK_SPLIT) && !IS_ENABLED(CONFIG_ZMK_SPLIT_ROLE_CENTRAL)
// peripheral には PC との接続（endpoint）がないので、central との接続を見る
#include <zmk/split/bluetooth/peripheral.h>
static bool is_connected(void) { return zmk_split_bt_peripheral_is_connected(); }
#else
#include <zmk/endpoints.h>
static bool is_connected(void) { return zmk_endpoint_is_connected(); }
#endif

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

struct kscan_periodic_test_config {
    uint32_t period_ms;
    uint32_t press_ms;
};

struct kscan_periodic_test_data {
    const struct device *dev;
    kscan_callback_t callback;
    struct k_work_delayable work;
    bool pressed;
};

static void kscan_periodic_test_work_handler(struct k_work *work) {
    struct k_work_delayable *d_work = k_work_delayable_from_work(work);
    struct kscan_periodic_test_data *data =
        CONTAINER_OF(d_work, struct kscan_periodic_test_data, work);
    const struct kscan_periodic_test_config *cfg = data->dev->config;

    if (data->pressed) {
        // 押していたキーを離し、次に押すタイミングまで待つ
        data->callback(data->dev, 0, 0, false);
        data->pressed = false;
        k_work_schedule(&data->work, K_MSEC(cfg->period_ms - cfg->press_ms));
        return;
    }

    if (is_connected()) {
        // 接続中: キーを押し、press-ms 後に離す
        LOG_DBG("periodic test key: press");
        data->callback(data->dev, 0, 0, true);
        data->pressed = true;
        k_work_schedule(&data->work, K_MSEC(cfg->press_ms));
    } else {
        // 未接続: 何も送らず、次の周期でもう一度確認する
        k_work_schedule(&data->work, K_MSEC(cfg->period_ms));
    }
}

static int kscan_periodic_test_configure(const struct device *dev, kscan_callback_t callback) {
    struct kscan_periodic_test_data *data = dev->data;

    if (!callback) {
        return -EINVAL;
    }

    data->callback = callback;
    return 0;
}

static int kscan_periodic_test_enable(const struct device *dev) {
    struct kscan_periodic_test_data *data = dev->data;
    const struct kscan_periodic_test_config *cfg = dev->config;

    k_work_schedule(&data->work, K_MSEC(cfg->period_ms));
    return 0;
}

static int kscan_periodic_test_disable(const struct device *dev) {
    struct kscan_periodic_test_data *data = dev->data;

    k_work_cancel_delayable(&data->work);

    // 押しっぱなしで止まらないように、押していたら離しておく
    if (data->pressed && data->callback) {
        data->callback(dev, 0, 0, false);
        data->pressed = false;
    }
    return 0;
}

static int kscan_periodic_test_init(const struct device *dev) {
    struct kscan_periodic_test_data *data = dev->data;

    data->dev = dev;
    k_work_init_delayable(&data->work, kscan_periodic_test_work_handler);
    return 0;
}

static const struct kscan_driver_api kscan_periodic_test_api = {
    .config = kscan_periodic_test_configure,
    .enable_callback = kscan_periodic_test_enable,
    .disable_callback = kscan_periodic_test_disable,
};

#define KSCAN_PERIODIC_TEST_INST(n)                                                                \
    BUILD_ASSERT(DT_INST_PROP(n, press_ms) < DT_INST_PROP(n, period_ms),                           \
                 "press-ms must be shorter than period-ms");                                       \
    static struct kscan_periodic_test_data kscan_periodic_test_data_##n;                           \
    static const struct kscan_periodic_test_config kscan_periodic_test_config_##n = {              \
        .period_ms = DT_INST_PROP(n, period_ms),                                                   \
        .press_ms = DT_INST_PROP(n, press_ms),                                                     \
    };                                                                                             \
    DEVICE_DT_INST_DEFINE(n, kscan_periodic_test_init, NULL, &kscan_periodic_test_data_##n,        \
                          &kscan_periodic_test_config_##n, POST_KERNEL,                            \
                          CONFIG_KSCAN_INIT_PRIORITY, &kscan_periodic_test_api);

DT_INST_FOREACH_STATUS_OKAY(KSCAN_PERIODIC_TEST_INST)
