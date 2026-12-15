// SPDX-License-Identifier: Apache-2.0
//! Read-only import of the historical GTP envelope. Cube settings use five
//! little-endian u16s in the same order as the page's five controls.
pub const DEFAULTS: [u16; 5] = [0, 100, 900, 6, 2];
const BOUNDS: [(u16, u16); 5] = [(0, 1), (25, 300), (300, 5000), (1, 30), (0, 10)];

pub fn decode(data: &[u8]) -> Option<[u16; 5]> {
    let (version, body) = data.split_at_checked(4)?;
    let count = match version {
        b"GTP1" if body.len() == 1 => 0,
        b"GTP2" if body.len() == 6 => 2,
        b"GTP3" if body.len() == 8 => 3,
        b"GTP4" if body.len() == 10 => 4,
        _ => return None,
    };
    if count != 0 && data.iter().copied().reduce(|a, b| a ^ b) != Some(0xa5) {
        return None;
    }
    let mut settings = DEFAULTS;
    settings[0] = body[0].into();
    for (dst, pair) in settings[1..].iter_mut().zip(body[1..].chunks_exact(2)) {
        *dst = u16::from_le_bytes([pair[0], pair[1]]);
    }
    settings
        .iter()
        .zip(BOUNDS)
        .all(|(&v, (min, max))| (min..=max).contains(&v))
        .then_some(settings)
}
