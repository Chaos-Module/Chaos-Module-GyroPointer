// SPDX-License-Identifier: Apache-2.0
//! Wrist input in display coordinates. Only the outgoing raw touch is rotated.
//! Sensor time drives integration; the UI monotonic clock drives gestures.
use super::{Input, Output};

type Pixel = [i32; 2];
type Position = [f32; 2];
const SIZE: Pixel = if cfg!(feature = "display-432x514") {
    [432, 514]
} else {
    [336, 480]
};
const CENTER: Pixel = [SIZE[0] / 2, SIZE[1] / 2];
const START: Position = [CENTER[0] as f32, CENTER[1] as f32];
const EXTENT: Pixel = [SIZE[0] - 1, SIZE[1] - 1];
const WAITING: u32 = 1 << 31;

#[derive(Clone, Copy)]
struct Rest {
    start: u32,
    first: [f32; 3],
    total: [f32; 3],
    n: u32,
}
enum Phase {
    Preparing {
        start: Option<u32>,
        quiet: Option<Rest>,
    },
    Page(u32),
    Active,
}
impl Phase {
    const COLD: Self = Self::Preparing {
        start: None,
        quiet: None,
    };

    fn learn(&mut self, now: u32, axes: [f32; 3], offset: &mut [f32; 2]) {
        let Self::Preparing { start, quiet } = self else {
            return;
        };
        let elapsed = now.wrapping_sub(*start.get_or_insert(now));
        if axes.iter().any(|a| a.abs() > 0.25) {
            *quiet = None;
        } else {
            if quiet.is_none_or(|window| {
                axes.iter()
                    .zip(window.first)
                    .any(|(a, b)| (*a - b).abs() > 0.035)
            }) {
                *quiet = Some(Rest {
                    start: now,
                    first: axes,
                    total: [0.; 3],
                    n: 0,
                });
            }
            if let Some(window) = quiet {
                window.n += 1;
                for (sum, a) in window.total.iter_mut().zip(axes) {
                    *sum += a;
                }
                if window.n >= 20 && now.wrapping_sub(window.start) >= 450 {
                    *offset = [
                        window.total[1] / window.n as f32,
                        window.total[0] / window.n as f32,
                    ];
                    *self = Self::Active;
                    return;
                }
            }
        }
        // A moving wrist cannot provide a quiet baseline. Keep any previous
        // good estimate rather than subtracting the wearer's turn.
        if elapsed >= 2000 {
            *self = Self::Active;
        }
    }
}

#[derive(Clone, Copy)]
struct Stroke {
    at: u32,
    origin: Pixel,
    travel: Pixel,
}
impl Stroke {
    fn new(now: u32, p: Pixel, edge: Option<(usize, i32)>) -> Self {
        let mut s = Self {
            at: now,
            origin: p,
            travel: [0, 0],
        };
        if let Some((axis, sign)) = edge {
            s.travel[axis] = sign * CENTER[axis];
            s.origin[axis] = CENTER[axis] - s.travel[axis] / 2;
        }
        s
    }
    fn position(self, now: u32) -> (Pixel, bool, u32) {
        let tap = self.travel == [0, 0];
        let length = if tap { 60 } else { 300 };
        let t = now.wrapping_sub(self.at).min(length);
        let xy =
            core::array::from_fn(|i| self.origin[i] + self.travel[i] * t as i32 / length as i32);
        (xy, t < length, if tap && t < length { 100 } else { 0 })
    }
}
fn edge(p: Pixel) -> Option<(usize, i32)> {
    // Vertical sides win equal-distance corner contacts.
    for i in [1, 0] {
        if p[i] <= 24 {
            return Some((i, -1));
        }
        if p[i] >= EXTENT[i] - 24 {
            return Some((i, 1));
        }
    }
    None
}
#[derive(Clone, Copy)]
struct Aim {
    from: Position,
    at: u32,
}
struct Gestures {
    hold: Option<Aim>,
    stroke: Option<Stroke>,
    release: Option<u32>,
    last_tap: Option<Pixel>,
    side: Option<(usize, i32)>,
}
impl Gestures {
    const EMPTY: Self = Self {
        hold: None,
        stroke: None,
        release: None,
        last_tap: None,
        side: None,
    };
    fn stop(&mut self, now: u32) -> bool {
        let pressed = self.stroke.take().is_some();
        self.hold = None;
        self.side = None;
        self.release = Some(now);
        pressed
    }
    fn step(
        &mut self,
        now: u32,
        pos: Position,
        p: Pixel,
        settings: &[u16; 5],
    ) -> (Pixel, bool, u32) {
        if let Some(path) = self.stroke {
            let frame = path.position(now);
            if !frame.1 {
                self.stroke = None;
                self.release = Some(now);
            }
            return frame;
        }
        let side = edge(p);
        let entering = self.side != side;
        self.side = side;
        if self.release.is_some_and(|at| now.wrapping_sub(at) < 700)
            && !(entering && side.is_some())
        {
            self.hold = None;
            return (p, false, 0);
        }
        if side.is_none() {
            let tolerance = i32::from(settings[3]);
            if let Some([x, y]) = self.last_tap {
                let (a, b) = (x - p[0], y - p[1]);
                if a * a + b * b < tolerance.max(14).pow(2) {
                    return (p, false, 0);
                }
                self.last_tap = None;
            }
            let aim = self.hold.get_or_insert(Aim { from: pos, at: now });
            let (x, y) = (aim.from[0] - pos[0], aim.from[1] - pos[1]);
            if x * x + y * y > (tolerance * tolerance) as f32 {
                *aim = Aim { from: pos, at: now };
            }
            let elapsed = now.wrapping_sub(aim.at);
            let delay = u32::from(settings[2]).clamp(300, 5000);
            if elapsed < delay {
                return (p, false, elapsed * 100 / delay);
            }
            self.last_tap = Some(p);
        }
        self.hold = None;
        let path = Stroke::new(now, p, side);
        self.stroke = Some(path);
        path.position(now)
    }
}

pub struct Tracker {
    pos: Position,
    velocity: Position,
    bias: Position,
    packet: Option<(u64, u32)>,
    route: Option<(u32, u32)>,
    phase: Phase,
    actions: Gestures,
}
impl Tracker {
    pub const fn new() -> Self {
        Self {
            pos: START,
            velocity: [0.; 2],
            bias: [0.; 2],
            packet: None,
            route: None,
            phase: Phase::COLD,
            actions: Gestures::EMPTY,
        }
    }
    fn reset(&mut self) -> bool {
        let pressed = self.actions.stroke.is_some();
        *self = Self {
            bias: self.bias,
            ..Self::new()
        };
        pressed
    }
    fn integrate(&mut self, s: &Input, axes: [f32; 3], sensitivity: u16) {
        let stamp = (u64::from(s.hi) << 32) | u64::from(s.lo);
        if self.packet.is_some_and(|(last, _)| stamp <= last) {
            return;
        }
        let old = self.packet.replace((stamp, s.ms));
        if !matches!(self.phase, Phase::Active) {
            self.phase.learn(s.ms, axes, &mut self.bias);
            return;
        }
        let dt = old.map_or(0, |(last, _)| stamp - last);
        if !(1..=100_000).contains(&dt) {
            self.actions.hold = None;
            self.velocity = [0.; 2];
            return;
        }
        let scale = 420.0 * sensitivity.clamp(25, 300) as f32 / 100.0;
        let sign = if s.flipped == 1 { -1.0 } else { 1.0 };
        for (i, component) in [axes[1], axes[0]].into_iter().enumerate() {
            let v = component - self.bias[i];
            let target = if v.abs() < 0.025 { 0. } else { v };
            let speed = &mut self.velocity[i];
            *speed += (target - *speed) * 0.35;
            let distance = *speed * sign * scale * dt as f32 / 1_000_000.;
            self.pos[i] = (self.pos[i] + distance).clamp(24., (EXTENT[i] - 24) as f32);
        }
    }
    pub fn frame(&mut self, s: &Input, settings: &[u16; 5]) -> Output {
        let axes = [s.gx, s.gy, s.gz].map(f32::from_bits);
        let invalid =
            s.valid != 1 || s.flipped > 1 || axes.iter().any(|v| !v.is_finite() || v.abs() > 40.);
        let mut reset = false;
        if invalid
            || self
                .packet
                .is_some_and(|(_, at)| s.ms.wrapping_sub(at) > 160)
        {
            reset = self.reset();
        }
        if !invalid {
            let route = (s.page, s.flipped);
            if self.route.replace(route).is_some_and(|old| old != route) {
                self.pos = START;
                self.velocity = [0.; 2];
                self.actions = Gestures::EMPTY;
                self.phase = Phase::Page(s.ms);
                reset = true;
            }
            self.integrate(s, axes, settings[1]);
        }
        if s.contact != 0 {
            reset |= self.actions.stop(s.ms);
            self.velocity = [0.; 2];
        } else if let Phase::Page(start) = self.phase {
            if s.ms.wrapping_sub(start) >= u32::from(settings[4]).min(10) * 1000 {
                self.phase = Phase::Active;
                self.actions = Gestures::EMPTY;
            }
        }
        let ready = matches!(self.phase, Phase::Active);
        let p = self.pos.map(|v| (v + 0.5) as i32);
        let (mut raw, down, progress) = if ready && s.contact == 0 {
            self.actions.step(s.ms, self.pos, p, settings)
        } else {
            (p, false, 0)
        };
        if s.flipped == 1 {
            raw = [EXTENT[0] - raw[0], EXTENT[1] - raw[1]];
        }
        Output {
            x: p[0],
            y: p[1],
            progress,
            gesture: if ready { 0 } else { WAITING },
            raw_x: raw[0],
            raw_y: raw[1],
            direct: 1,
            down: down as u32,
            reset: reset as u32,
        }
    }
}
