/* SPDX-License-Identifier: Apache-2.0 */
#include "cube_development.h"
static const cube_development_host *api;
static const cube_host_v1 *host;
static int error, volatile_off;
#define config (api->base.input.terminal.settings)
static void status_row(const cube_ui_v1 *ui) {
  if (volatile_off)
    ui->row(ui->parent, "本次已关闭", "保存失败，重启后可能恢复", 0, CUBE_ROW_INFO);
  else if (error)
    ui->row(ui->parent, error == -22 ? "数值超出范围" : "设置未更改",
            error == -22 ? "请按标注的范围输入" : "请重试", 0, CUBE_ROW_INFO);
}
static const uint16_t low[] = {0, 25, 300, 1, 0},
                      high[] = {1, 300, 5000, 30, 10};
static uint16_t v[5];
extern int32_t pointer_settings(const uint8_t *, uint32_t, uint16_t *);
extern void pointer_reset(void);
extern void pointer_update(const cube_motion_sample *, cube_pointer_result *,
                           const uint16_t *);
static void sample(const cube_motion_sample *s, cube_pointer_result *r) {
  pointer_update(s, r, v);
}
static int32_t activate(const cube_host_v1 *h) {
  api = cube_dev(h);
  if (!api || h->size < sizeof(cube_model_host) || !api->motion ||
      !h->request_numeric || !h->read_input)
    return -71;
  static const uint16_t defaults[] = {0, 100, 900, 6, 2};
  int n = config.read_config(h->owner, (uint8_t *)v, sizeof v);
  if (n == -2) {
    for (int i = 0; i < 5; i++)
      v[i] = defaults[i];
    uint8_t raw[14];
    int length = cube_previous(h, raw, sizeof raw);
    if (length > 0)
      pointer_settings(raw, length, v);
  } else if (n != sizeof v)
    return -5;
  for (int i = 0; i < 5; i++)
    if (v[i] < low[i] || v[i] > high[i])
      return -22;
  pointer_reset();
  error = volatile_off = 0;
  host = h;
  if (v[0] && api->motion(h->owner, sample)) {
    host = NULL;
    return -5;
  }
  return 0;
}
static int32_t deactivate(void) {
  if (host && v[0] && api->motion(host->owner, NULL))
    return -16;
  pointer_reset();
  host = NULL;
  return 0;
}
static const char *title(uint32_t p) { return p ? NULL : "触控点"; }
static int32_t render(uint32_t p, const cube_ui_v1 *u) {
  if (!host || p || cube_layout(u, host->owner, 2, 2))
    return -22;
  u->row(u->parent, "启用", NULL, 1,
         CUBE_ROW_SWITCH | CUBE_ROW_AFTER(10) | (v[0] ? CUBE_ROW_CHECKED : 0));
  static const char *const titles[] = {"移动灵敏度", "点击确认时间",
                                       "点击位移灵敏度", "切页暂停时间"};
  static const char *const units[] = {"%(25-300)", "毫秒(300-5000)",
                                      "像素(1-30)", "秒(0-10)"};
  for (int i = 0; i < 4; i++) {
    uint8_t text[40];
    unsigned n = cube_format_u32(text, v[i + 1]);
    const char *s = units[i];
    while (*s)
      text[n++] = *s++;
    text[n] = 0;
    u->row(u->parent, titles[i], (char *)text, 2 + i,
           CUBE_ROW_LINK | CUBE_ROW_AFTER(10));
  }
  status_row(u);
  return 0;
}
static int32_t event(uint32_t p, uint32_t a) {
  if (!host || p)
    return -22;
  uint8_t text[16];
  uint32_t state = 0, value = !v[0], i = 0;
  error = 0;
  if (a >= 2 && a <= 5)
    return host->request_numeric(host->owner, text,
                                 cube_format_u32(text, v[a - 1]), a + 10);
  if (a >= 12 && a <= 15) {
    i = a - 11;
    int n = host->read_input(host->owner, text, sizeof text, &state);
    if (state == CUBE_INPUT_CANCELLED)
      return 0;
    if (state != CUBE_INPUT_ACCEPTED || n < 1 || n > 10 ||
        cube_input_u32(text, n, low[i], high[i], &value)) {
      error = -22;
      host->redraw(host->owner);
      return 0;
    }
  } else if (a != 1)
    return -22;
  uint16_t old = v[i];
  if (value == old)
    return 0;
  if (i == 0)
    error = api->motion(host->owner, value ? sample : NULL);
  if (!error) {
    v[i] = value;
    error = config.write_config(host->owner, (const uint8_t *)v, sizeof v);
    if (!error) {
      volatile_off = 0;
      pointer_reset();
    } else if (i == 0 && !value) {
      // A failed save must never resume a disabled input device.
      volatile_off = 1;
      pointer_reset();
    } else {
      if (i == 0)
        api->motion(host->owner, NULL);
      v[i] = old;
    }
  }
  host->redraw(host->owner);
  return 0;
}
const cube_plugin_v1 cube_plugin = {sizeof(cube_plugin_v1),
                                    CUBE_DESCRIPTOR_MAGIC,
                                    1,
                                    "gyro_pointer",
                                    1,
                                    activate,
                                    deactivate,
                                    title,
                                    render,
                                    event};
