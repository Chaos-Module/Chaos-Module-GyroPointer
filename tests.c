/* SPDX-License-Identifier: Apache-2.0 */
#include "src/main.c"
#include <assert.h>
#include <string.h>
static uint8_t saved[512];
static uint32_t length, rows;
static int fail;
static int32_t load(uint32_t o, uint8_t *out, uint32_t n) {
  assert(o == 7);
  if (!length)
    return -2;
  if (length > n)
    return -28;
  memcpy(out, saved, length);
  return length;
}
static int32_t save(uint32_t o, const uint8_t *in, uint32_t n) {
  assert(o == 7 && n <= 512);
  if (fail)
    return -5;
  memcpy(saved, in, n);
  length = n;
  return 0;
}
static void redraw(uint32_t o) { assert(o == 7); }
static int32_t layout(uint32_t o, int32_t x, uint32_t y) {
  assert(o == 7 && x >= -24 && x <= 24 && y <= 64);
  return 0;
}
static uint32_t row(uint32_t p, const char *t, const char *v, uint32_t a,
                    uint32_t f) {
  (void)p;
  (void)t;
  (void)v;
  (void)a;
  (void)f;
  return ++rows;
}
static cube_model_host model;
#define h model.base.overlay.surface.base
static cube_preference_ui_v1 ui;
static cube_ui_v1 *view;
static cube_host_v1 *setup(void) {
  cube_settings_host_v1 *s = &h.base.input.terminal.settings;
  s->read_config = load;
  s->write_config = save;
  cube_host_v1 *b = &s->display.calendar.host;
  b->owner = 7;
  b->abi = 1;
  b->redraw = redraw;
  assert(cube_plugin.activate(b) < 0);
  b->size = sizeof(model);
  cube_page_layout_ui_v1 *l =
      &ui.candidates.navigation.list.controls.input.chinese.keyboard.layout;
  l->configure_page = layout;
  view = &l->file.file.directory.ui;
  view->size = sizeof(ui);
  view->owner = 7;
  view->abi = 1;
  view->row = row;
  return b;
}
static cube_motion_handler handler;
static int32_t motion(uint32_t o, cube_motion_handler f) {
  assert(o == 7);
  handler = f;
  return 0;
}
static int32_t input(uint32_t o, uint8_t *b, uint32_t n, uint32_t *s) {
  assert(o == 7 && n >= 3);
  *s = 2;
  memcpy(b, "301", 3);
  return 3;
}
static int32_t numeric(uint32_t o, const uint8_t *b, uint32_t n, uint32_t a) {
  assert(o == 7 && n == 3 && b[0] == '1' && a == 12);
  return 0;
}
int main(void) {
  cube_host_v1 *b = setup();
  b->request_numeric = numeric;
  b->read_input = input;
  h.motion = motion;
  assert(!activate(b) && !render(0, view) && rows == 5);
  assert(!event(0, 2) && !event(0, 12) && error && v[1] == 100);
  assert(!event(0, 1) && handler);
  cube_pointer_result r = {0};
  cube_motion_sample s = {.ms = 0xffffff00, .valid = 1, .lo = 1000000};
  unsigned pressed = 0;
  for (int tick = 0; tick < 118; tick++) {
    handler(&s, &r);
    assert(r.direct && r.x == 168 && r.y == 240);
    pressed += r.down;
    s.ms += 20;
    s.lo += 20000;
  }
  assert(pressed > 0 && !r.down);
  s.page++;
  for (int tick = 0; tick < 95; tick++) {
    handler(&s, &r);
    assert(!r.down && !r.progress);
    s.ms += 20;
    s.lo += 20000;
  }
  s.contact = 1;
  handler(&s, &r);
  assert(!r.down);
  s.valid = 0;
  handler(&s, &r);
  assert(!r.down);
  uint16_t prefs[5];
  assert(!pointer_settings((const uint8_t *)"GTP1\1", 5, prefs));
  assert(prefs[0] == 1 && prefs[1] == 100 && prefs[2] == 900 && prefs[3] == 6 &&
         prefs[4] == 2);
  assert(pointer_settings((const uint8_t *)"GTP1\2", 5, prefs) < 0);
  assert(!event(0, 1) && !handler);
  fail = 1;
  assert(!event(0, 1) && error && !handler && !v[0]);
  fail = 0;
  assert(!event(0, 1) && !error && handler && v[0]);
  fail = 1;
  assert(!event(0, 1) && volatile_off && error && !handler && !v[0]);
  assert(!deactivate() && !handler);
}
