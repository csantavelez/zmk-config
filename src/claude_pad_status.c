/*
 * Landscape now-playing screen for the macro pad.
 *
 * The nice!view sits above the keys with its long edge horizontal, so this
 * draws onto the native 160x68. ZMK's own nice_view widget rotates its
 * canvases 90 degrees for a Corne, where the display stands on end.
 *
 * tools/now_playing.js on the host writes the current track to the pad's USB
 * serial port: "<title>|<artist>\n".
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

#define SCREEN_W 160
#define SCREEN_H 68
#define SCREEN_PX (SCREEN_W * SCREEN_H)
#define ARTIST_Y 48

/* Matches nice!view's uninverted scheme. */
#define PAD_BACKGROUND lv_color_white()
#define PAD_FOREGROUND lv_color_black()

static const struct device *const host_uart = DEVICE_DT_GET(DT_NODELABEL(host_uart));

static lv_obj_t *canvas;
static lv_color_t canvas_buf[SCREEN_PX];

static char title_text[HOST_LINE_MAX] = "no host";
static char artist_text[HOST_LINE_MAX];

/* Handed from the UART ISR to the display work queue. */
static char host_line[HOST_LINE_MAX];
static struct k_spinlock host_line_lock;

static void redraw(void) {
    lv_draw_label_dsc_t title_dsc;
    lv_draw_label_dsc_init(&title_dsc);
    title_dsc.color = PAD_FOREGROUND;
    title_dsc.font = &lv_font_montserrat_18;

    lv_draw_label_dsc_t artist_dsc;
    lv_draw_label_dsc_init(&artist_dsc);
    artist_dsc.color = PAD_FOREGROUND;
    artist_dsc.font = &lv_font_montserrat_14;
    artist_dsc.flag = LV_TEXT_FLAG_EXPAND; /* one line, cut at the edge */

    lv_draw_rect_dsc_t artist_bg_dsc;
    lv_draw_rect_dsc_init(&artist_bg_dsc);
    artist_bg_dsc.bg_color = PAD_BACKGROUND;

    lv_canvas_fill_bg(canvas, PAD_BACKGROUND, LV_OPA_COVER);
    lv_canvas_draw_text(canvas, 4, 5, SCREEN_W - 8, &title_dsc, title_text);
    /* The title gets two lines; blank out a third before drawing the artist. */
    lv_canvas_draw_rect(canvas, 0, ARTIST_Y, SCREEN_W, SCREEN_H - ARTIST_Y, &artist_bg_dsc);
    lv_canvas_draw_text(canvas, 4, ARTIST_Y, SCREEN_W - 8, &artist_dsc, artist_text);

    /* The panel is mounted upside down. Turning the canvas is reliable where
     * asking LVGL to rotate the display was not -- this buffer is one
     * lv_color_t per pixel, so a 180 degree turn is simply its reverse. */
    for (size_t i = 0, j = SCREEN_PX - 1; i < j; i++, j--) {
        lv_color_t tmp = canvas_buf[i];
        canvas_buf[i] = canvas_buf[j];
        canvas_buf[j] = tmp;
    }

    lv_obj_invalidate(canvas);
}

static void apply_host_line(struct k_work *work) {
    static char shown[HOST_LINE_MAX];
    char line[HOST_LINE_MAX];

    k_spinlock_key_t key = k_spin_lock(&host_line_lock);
    memcpy(line, host_line, sizeof(line));
    k_spin_unlock(&host_line_lock, key);

    /* The host resends the track every few seconds, so most lines are repeats.
     * Redrawing each one would churn the display for nothing. */
    if (strcmp(line, shown) == 0) {
        return;
    }
    memcpy(shown, line, sizeof(shown));

    char *sep = strchr(line, '|');
    if (sep != NULL) {
        *sep = '\0';
        strncpy(artist_text, sep + 1, sizeof(artist_text) - 1);
        artist_text[sizeof(artist_text) - 1] = '\0';
    } else {
        artist_text[0] = '\0';
    }
    strncpy(title_text, line, sizeof(title_text) - 1);
    title_text[sizeof(title_text) - 1] = '\0';

    redraw();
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
    lv_obj_t *screen = lv_obj_create(NULL);

    canvas = lv_canvas_create(screen);
    lv_canvas_set_buffer(canvas, canvas_buf, SCREEN_W, SCREEN_H, LV_IMG_CF_TRUE_COLOR);
    lv_obj_align(canvas, LV_ALIGN_TOP_LEFT, 0, 0);

    redraw();

    return screen;
}
