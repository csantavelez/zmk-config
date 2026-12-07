/*
 * Landscape status screen for the Claude pad.
 *
 * The nice!view sits above the keys with its long edge horizontal, so this
 * draws straight onto the native 160x68. ZMK's own nice_view widget rotates
 * its canvases 90 degrees for a Corne, where the display stands on end.
 *
 * The host's statusline hook writes one line per update to the pad's USB
 * serial port: "<model>|<effort>\n". Anything else on that port is ignored.
 *
 * SPDX-License-Identifier: MIT
 */

#include <string.h>

#include <zephyr/device.h>
#include <zephyr/drivers/uart.h>
#include <zephyr/init.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include <lvgl.h>
#include <zmk/display.h>

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

#define HOST_LINE_MAX 64

static const struct device *const host_uart = DEVICE_DT_GET(DT_NODELABEL(host_uart));

static lv_obj_t *model_label;
static lv_obj_t *effort_label;

/* Handed from the UART ISR to the display work queue. */
static char host_line[HOST_LINE_MAX];
static struct k_spinlock host_line_lock;

static void apply_host_line(struct k_work *work) {
    static char shown[HOST_LINE_MAX];
    char line[HOST_LINE_MAX];

    k_spinlock_key_t key = k_spin_lock(&host_line_lock);
    memcpy(line, host_line, sizeof(line));
    k_spin_unlock(&host_line_lock, key);

    /* The statusline hook fires on every render, so most lines are repeats.
     * Redrawing each one would churn the display for nothing. */
    if (strcmp(line, shown) == 0) {
        return;
    }
    memcpy(shown, line, sizeof(shown));

    char *sep = strchr(line, '|');
    if (sep != NULL) {
        *sep = '\0';
        lv_label_set_text(effort_label, sep + 1);
    } else {
        lv_label_set_text(effort_label, "");
    }
    lv_label_set_text(model_label, line);
}

static K_WORK_DEFINE(host_line_work, apply_host_line);

static void host_uart_cb(const struct device *dev, void *user_data) {
    static char rx_buf[HOST_LINE_MAX];
    static size_t rx_len;
    static bool overlong;
    uint8_t c;

    if (!uart_irq_update(dev)) {
        return;
    }

    while (uart_irq_rx_ready(dev)) {
        if (uart_fifo_read(dev, &c, 1) != 1) {
            break;
        }

        if (c == '\n' || c == '\r') {
            if (overlong) {
                /* Drop the whole line rather than render its tail. */
                overlong = false;
                rx_len = 0;
                continue;
            }
            if (rx_len == 0) {
                continue;
            }
            rx_buf[rx_len] = '\0';

            k_spinlock_key_t key = k_spin_lock(&host_line_lock);
            memcpy(host_line, rx_buf, rx_len + 1);
            k_spin_unlock(&host_line_lock, key);

            rx_len = 0;
            if (zmk_display_is_initialized()) {
                k_work_submit_to_queue(zmk_display_work_q(), &host_line_work);
            }
        } else if (rx_len < sizeof(rx_buf) - 1) {
            rx_buf[rx_len++] = c;
        } else {
            overlong = true;
        }
    }
}

static int host_uart_init(void) {
    if (!device_is_ready(host_uart)) {
        LOG_ERR("claude_pad: host UART not ready");
        return -ENODEV;
    }

    uart_irq_callback_user_data_set(host_uart, host_uart_cb, NULL);
    uart_irq_rx_enable(host_uart);
    return 0;
}

SYS_INIT(host_uart_init, APPLICATION, CONFIG_APPLICATION_INIT_PRIORITY);

lv_obj_t *zmk_display_status_screen(void) {
    /* The panel is mounted the other way up in the case. LVGL can flip 180
     * degrees during flush, which it only refuses on a full-refresh display
     * -- and ZMK leaves LV_Z_FULL_REFRESH off. */
    lv_disp_t *disp = lv_disp_get_default();
    if (disp != NULL) {
        disp->driver->sw_rotate = 1;
        lv_disp_set_rotation(disp, LV_DISP_ROT_180);
    }

    lv_obj_t *screen = lv_obj_create(NULL);

    model_label = lv_label_create(screen);
    lv_obj_set_style_text_font(model_label, &lv_font_montserrat_18, LV_PART_MAIN);
    lv_label_set_long_mode(model_label, LV_LABEL_LONG_DOT);
    lv_obj_set_width(model_label, 156);
    lv_obj_align(model_label, LV_ALIGN_TOP_LEFT, 2, 8);
    lv_label_set_text(model_label, "no host");

    effort_label = lv_label_create(screen);
    lv_obj_set_style_text_font(effort_label, &lv_font_montserrat_14, LV_PART_MAIN);
    lv_label_set_long_mode(effort_label, LV_LABEL_LONG_DOT);
    lv_obj_set_width(effort_label, 156);
    lv_obj_align(effort_label, LV_ALIGN_TOP_LEFT, 2, 38);
    lv_label_set_text(effort_label, "");

    return screen;
}
