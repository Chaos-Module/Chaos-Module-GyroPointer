/* SPDX-License-Identifier: Apache-2.0 */
#include "src/main.c"
#include <assert.h>
#include <string.h>
#ifndef CHAOS_DISPLAY_WIDTH
#define CHAOS_DISPLAY_WIDTH 336
#define CHAOS_DISPLAY_HEIGHT 480
#endif
#define MID_X (CHAOS_DISPLAY_WIDTH / 2)
#define MID_Y (CHAOS_DISPLAY_HEIGHT / 2)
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
static uint32_t bits(float f) {
  uint32_t out;
  memcpy(&out, &f, 4);
  return out;
}
static cube_pointer_result step(cube_motion_sample *s) {
  cube_pointer_result r = {0};
  handler(s, &r);
  s->ms += 20;
  s->lo += 20000;
  return r;
}
static void trajectories(void) {
  for (int i = 0; i < 8; ++i) {
    pointer_reset();
    int axis = i & 1, flip = (i >> 2), sign = (i & 2) ? 1 : -1;
    cube_motion_sample s = {.ms = 0xffffff00, .valid = 1, .flipped = flip};
    cube_pointer_result r = {0};
    for (int n = 0; n <= 23; ++n) {
      r = step(&s);
      assert(r.gesture == (n < 23 ? CUBE_POINTER_WAITING : 0));
    }
    uint32_t *input = axis ? &s.gx : &s.gy;
    *input = bits((float)(sign * 4));
    for (int n = 0; n < 20 && !r.down; n++)
      r = step(&s);
    int start = axis ? r.raw_y : r.raw_x;
    for (int n = 0; n < 15; n++) {
      assert(r.down && r.progress == 0);
      r = step(&s);
    }
    assert(!r.down && (axis ? r.raw_y : r.raw_x) - start ==
                          sign * (axis ? MID_Y : MID_X));
    for (int n = 0; n < 34; ++n)
      assert(!step(&s).down);
    assert(step(&s).down);
    s.contact = 1;
    r = step(&s);
    assert(!r.down && r.reset);
  }
  pointer_reset();
  cube_motion_sample s = {.valid = 1, .gx = bits(2)};
  for (int t = 0; t < 100; ++t)
    assert(step(&s).gesture == CUBE_POINTER_WAITING);
  assert(!step(&s).gesture);
  s.page++;
  for (int t = 0; t < 100; t++) {
    cube_pointer_result r = step(&s);
    assert(!r.down && !r.progress && r.x == MID_X && r.y == MID_Y &&
           r.gesture == CUBE_POINTER_WAITING);
  }
  s.gx = 0;
  for (int t = 0; t < 45; ++t)
    assert(!step(&s).down);
  assert(step(&s).down);
  s.gy = 0x7fc00000;
  cube_pointer_result bad = step(&s);
  assert(!bad.down && bad.reset && bad.gesture == CUBE_POINTER_WAITING);
  s.gy = 0;
  for (int t = 0; t < 68; t++)
    assert(!step(&s).down);
  assert(step(&s).down);
  pointer_reset();
  assert(step(&s).reset);
  for (int t = 0; t < 35; t++)
    step(&s);
  s.ms += 200;
  assert(step(&s).gesture == CUBE_POINTER_WAITING);
}
static void envelopes(void) {
  uint8_t raw[] = {'G','T','P','4',1,44,1,136,19,30,0,10,0,0};
  uint16_t p[5] = {0};
  for (int version = 4; version >= 2; --version) {
    int n = 6 + 2 * version;
    raw[3] = '0' + version;
    raw[n - 1] = 0xa5;
    for (int i = 0; i < n - 1; i++)
      raw[n - 1] ^= raw[i];
    assert(!pointer_settings(raw, n, p));
    assert(p[1] == 300 && p[2] == 5000 && p[3] == (version >= 3 ? 30 : 6)
           && p[4] == (version >= 4 ? 10 : 2));
    raw[n - 1] ^= 1;
    assert(pointer_settings(raw, n, p) < 0);
  }
}
int main(void) {
  cube_host_v1 *b = setup();
  b->request_numeric = numeric;
  b->read_input = input;
  h.motion = motion;
  assert(!activate(b) && !render(0, view) && rows == 5);
  assert(!event(0, 2) && !event(0, 12) && error && v[1] == 100);
  assert(!event(0, 1) && handler);
  envelopes();
  trajectories();
  pointer_reset();
  cube_pointer_result r = {0};
  cube_motion_sample s = {.ms = 0xffffff00, .valid = 1, .lo = 1000000};
  unsigned pressed = 0;
  for (int tick = 0; tick < 118; tick++) {
    handler(&s, &r);
    assert(r.direct && r.x == MID_X && r.y == MID_Y);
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
