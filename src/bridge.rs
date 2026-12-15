// SPDX-License-Identifier: Apache-2.0
#![no_std]
#[panic_handler]
fn panic(_: &core::panic::PanicInfo) -> ! {
    loop {
        core::hint::spin_loop()
    }
}

mod config;
mod logic;
use core::ptr;
use logic::Tracker;
static mut TRACKER: Tracker = Tracker::new();
static mut RESET_PENDING: bool = false;
#[no_mangle]
pub unsafe extern "C" fn pointer_settings(data: *const u8, length: u32, result: *mut u16) -> i32 {
    if length > 14 || data.is_null() || result.is_null() {
        return -22;
    }
    let Some(c) = config::decode(core::slice::from_raw_parts(data, length as usize)) else {
        return -22;
    };
    result.cast::<[u16; 5]>().write(c);
    0
}
#[no_mangle]
pub unsafe extern "C" fn pointer_reset() {
    TRACKER = Tracker::new();
    RESET_PENDING = true;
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
    if input.is_null() || out.is_null() || values.is_null() {
        return;
    }
    let mut result = (&mut *ptr::addr_of_mut!(TRACKER)).frame(&*input, &*values);
    // Settings are changed between ticks. Cancel any native press which
    // predates the replacement tracker before emitting its first release.
    result.reset |= ptr::replace(ptr::addr_of_mut!(RESET_PENDING), false) as u32;
    out.write(result);
}
const _: () = assert!(core::mem::size_of::<Input>() == 48 && core::mem::size_of::<Output>() == 36);
