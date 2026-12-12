/* SPDX-License-Identifier: Apache-2.0 */
#include "cube_development.h"
static const cube_development_host *api;
static const cube_host_v1 *host;
static int error;
#define config (api->base.input.terminal.settings)
static void status_row(const cube_ui_v1 *ui) {
  if (error)
    ui->row(ui->parent, "操作失败", "请检查设置后重试", 0, CUBE_ROW_INFO);
}
static const uint16_t low[] = {0, 25, 300, 1, 0},
                      high[] = {1, 300, 5000, 30, 10};
static uint16_t v[5];
static struct {
  uint32_t page, start, edge, last;
  int x, y, ax, ay, held, ready, waiting;
} cursor;
static void reset_point(uint32_t now) {
  cursor.ax = cursor.x / 100;
  cursor.ay = cursor.y / 100;
  cursor.start = now;
  cursor.edge = 0;
  cursor.held = 0;
}
static int move(int pos, int delta, int max) {
  if (delta > 100000)
    delta = 100000;
  if (delta < -100000)
    delta = -100000;
  pos += delta * v[1] / 100;
  return pos < 2400 ? 2400 : pos > max ? max : pos;
}
static void sample(const cube_motion_sample *s, cube_pointer_result *r) {
  r->progress = r->gesture = 0;
  if (!cursor.ready || cursor.page != s->page) {
    cursor.ready = 1;
    cursor.page = s->page;
    cursor.x = 16800;
    cursor.y = 24000;
    reset_point(s->ms);
    cursor.waiting = 1;
  }
  r->x = cursor.x / 100;
  r->y = cursor.y / 100;
  if (!s->valid || s->contact) {
    reset_point(s->ms);
    cursor.ready = 0;
    return;
  }
  if (cursor.waiting && s->ms - cursor.start < 1000u * v[4])
    return;
  if (cursor.waiting) {
    cursor.waiting = 0;
    reset_point(s->ms);
  }
  cursor.x = move(cursor.x, s->dx, 31200);
  cursor.y = move(cursor.y, s->dy, 45600);
  r->x = cursor.x / 100;
  r->y = cursor.y / 100;
  uint32_t edge = r->y <= 24    ? 4
                  : r->y >= 456 ? 5
                  : r->x <= 24  ? 2
                  : r->x >= 312 ? 3
                                : 0;
  if (edge) {
    if (cursor.edge != edge || s->ms - cursor.last >= 1000) {
      r->gesture = edge;
      cursor.last = s->ms;
    }
    cursor.edge = edge;
    return;
  }
  int dx = r->x - cursor.ax, dy = r->y - cursor.ay, d = dx * dx + dy * dy;
  if (cursor.held && (d < 196 || d <= v[3] * v[3]))
    return;
  if (cursor.edge || cursor.held || d > v[3] * v[3])
    reset_point(s->ms);
  uint32_t age = s->ms - cursor.start;
  if (age >= v[2]) {
    r->gesture = 1;
    cursor.held = 1;
    cursor.ax = r->x;
    cursor.ay = r->y;
  } else
    r->progress = age * 100 / v[2];
}
static int32_t activate(const cube_host_v1 *h) {
  api = cube_dev(h);
  if (!api || !api->motion || !h->request_numeric || !h->read_input)
    return -71;
  static const uint16_t defaults[] = {0, 100, 900, 6, 2};
  int n = config.read_config(h->owner, (uint8_t *)v, sizeof v);
  if (n == -2) {
    for (int i = 0; i < 5; i++)
      v[i] = defaults[i];
  } else if (n != sizeof v)
    return -5;
  for (int i = 0; i < 5; i++)
    if (v[i] < low[i] || v[i] > high[i])
      return -22;
  cursor.ready = 0;
  error = 0;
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
  v[i] = value;
  cursor.ready = 0;
  if (!i)
    error = api->motion(host->owner, value ? sample : NULL);
  if (!error) {
    error = config.write_config(host->owner, (const uint8_t *)v, sizeof v);
    if (error && !i)
      api->motion(host->owner, old ? sample : NULL);
  }
  if (error)
    v[i] = old;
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
