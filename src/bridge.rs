// SPDX-License-Identifier: Apache-2.0
#![no_std]
#![allow(dead_code)]
#[panic_handler]
fn panic(_: &core::panic::PanicInfo) -> ! {
    loop {
        core::hint::spin_loop()
    }
}

mod config;
mod logic;
use core::ptr;
use logic::{raw_point, Controller, Motion};
static mut CONTROLLER: Controller = Controller::new();
static mut PAGE: Option<u32> = None;
#[no_mangle]
pub unsafe extern "C" fn pointer_settings(data: *const u8, length: u32, result: *mut u16) -> i32 {
    if length > 14 || data.is_null() || result.is_null() {
        return -22;
    }
    let Some(c) = config::Config::decode(core::slice::from_raw_parts(data, length as usize)) else {
        return -22;
    };
    result.cast::<[u16; 5]>().write([
        c.enabled as u16,
        c.sensitivity as u16,
        c.confirm_ms as u16,
        c.tolerance_px as u16,
        c.page_pause_s as u16,
    ]);
    0
}
#[no_mangle]
pub unsafe extern "C" fn pointer_reset() {
    CONTROLLER = Controller::new();
    PAGE = None;
}
#[repr(C)]
pub struct Input {
    ms: u32,
    page: u32,
    dx: i32,
    dy: i32,
    contact: u32,
    valid: u32,
    lo: u32,
    hi: u32,
    gx: u32,
    gy: u32,
    gz: u32,
    flipped: u32,
}
#[repr(C)]
pub struct Output {
    x: i32,
    y: i32,
    progress: u32,
    gesture: u32,
    raw_x: i32,
    raw_y: i32,
    direct: u32,
    down: u32,
    reset: u32,
}
#[no_mangle]
pub unsafe extern "C" fn pointer_update(
    input: *const Input,
    out: *mut Output,
    values: *const [u16; 5],
) {
    let s = &*input;
    let c = &mut *ptr::addr_of_mut!(CONTROLLER);
    let v = &*values;
    let flipped = s.flipped == 1;
    let frame = if s.valid == 0 {
        c.suspend()
    } else {
        if PAGE.is_some_and(|old| old != s.page) {
            c.reset_page(s.ms);
        }
        PAGE = Some(s.page);
        let motion = Motion {
            timestamp_us: (s.hi as u64) << 32 | s.lo as u64,
            x: f32::from_bits(s.gx),
            y: f32::from_bits(s.gy),
            z: f32::from_bits(s.gz),
        };
        c.configure(v[1] as u32, v[2] as u32, v[3] as u32, v[4] as u32, s.ms)
            .unwrap_or_else(|| c.update(s.ms, Some(motion), s.contact != 0, flipped))
    };
    let raw = raw_point(frame.touch.point, flipped);
    out.write(Output {
        x: frame.cursor.x,
        y: frame.cursor.y,
        progress: frame.progress,
        gesture: 0,
        raw_x: raw.x,
        raw_y: raw.y,
        direct: 1,
        down: frame.touch.pressed as u32,
        reset: frame.reset_input as u32,
    });
}
