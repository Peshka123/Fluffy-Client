//! Deterministic horizontal movement and player-to-player hook drag.
//! Preserve f32 operation order and directional saturation from DDNet.

#[inline]
fn accelerate(v: f32, delta: f32, limit: f32) -> f32 {
    if delta < 0.0 {
        if v < -limit { return v; }
        let next = v + delta;
        if next < -limit { -limit } else { next }
    } else {
        if v > limit { return v; }
        let next = v + delta;
        if next > limit { limit } else { next }
    }
}

/// Apply the current tuning values, including air or ground friction on release.
#[no_mangle]
pub extern "C" fn fluffy_move_x(v: f32, direction: i32, limit: f32, accel: f32, friction: f32) -> f32 {
    match direction.signum() {
        -1 => accelerate(v, -accel, limit),
        1 => accelerate(v, accel, limit),
        _ => v * friction,
    }
}

/// A pair of velocity components returned by value across the C ABI.
#[repr(C)]
pub struct Velocity { x: f32, y: f32 }

/// Keep move-restriction clipping in the caller, after the drag impulse.
#[no_mangle]
pub extern "C" fn fluffy_hook_drag(x: f32, y: f32, dx: f32, dy: f32, accel: f32, limit: f32, target: i32) -> Velocity {
    let (a, weight) = if target != 0 { (accel, 1.5) } else { (-accel, 0.25) };
    Velocity {
        x: accelerate(x, a * dx * weight, limit),
        y: accelerate(y, a * dy * weight, limit),
    }
}

/// Jump flags, air jump count, vertical speed and the event for this tick.
#[repr(C)]
pub struct Jump { flags: i32, total: i32, speed: f32, event: i32 }

/// Bit 0 latches the key. Bit 1 tracks exhausted air jumps.
/// Respect tile overrides even when the configured jump count is zero.
#[no_mangle]
pub extern "C" fn fluffy_jump(flags: i32, total: i32, jumps: i32, grounded: i32,
    pressed: i32, speed: f32, ground_force: f32, air_force: f32) -> Jump {
    let mut next = Jump { flags, total, speed, event: 0 };
    if pressed == 0 {
        next.flags &= !1;
    } else if flags & 1 == 0 {
        if grounded != 0 && (flags & 2 == 0 || jumps != 0) {
            next.event = 1;
            next.speed = -ground_force;
            next.flags |= if jumps > 1 { 1 } else { 3 };
            next.total = 0;
        } else if flags & 2 == 0 {
            next.event = 2;
            next.speed = -air_force;
            next.flags |= 3;
            next.total = total.wrapping_add(1);
        }
    }
    next
}

/// Apply terrain hook drag. A pull above the cap is allowed only if it slows the tee.
#[no_mangle]
pub extern "C" fn fluffy_wall_drag(x: f32, y: f32, mut hx: f32, mut hy: f32,
    direction: i32, limit: f32) -> Velocity {
    if hy > 0.0 { hy *= 0.3; }
    hx *= if (hx < 0.0 && direction < 0) || (hx > 0.0 && direction > 0) { 0.95 } else { 0.75 };
    let (nx, ny) = (x + hx, y + hy);
    let speed = (nx * nx + ny * ny).sqrt();
    if speed < limit || speed < (x * x + y * y).sqrt() {
        Velocity { x: nx, y: ny }
    } else {
        Velocity { x, y }
    }
}

/// Number of transitions between two circular protocol counters.
#[repr(C)]
pub struct InputCount { presses: i32, releases: i32 }

#[no_mangle]
pub extern "C" fn fluffy_count_input(prev: i32, cur: i32, mask: i32) -> InputCount {
    let count = cur.wrapping_sub(prev) & mask;
    let presses = (count + 1 - (prev & 1)) / 2;
    InputCount { presses, releases: count - presses }
}

/// Borrowed, immutable map data. The C++ owner keeps the array alive for one call.
#[repr(C)]
pub struct Grid {
    tiles: *const u8, width: i32, height: i32, solid: u8, nohook: u8,
}

impl Grid {
    fn blocked(&self, x: f32, y: f32) -> bool {
        if self.tiles.is_null() || self.width <= 0 || self.height <= 0 { return false; }
        let cell = |v: f32, size: i32| {
            let pixel = if v > 0.0 { v + 0.5 } else { v - 0.5 };
            ((pixel as i32) / 32).clamp(0, size - 1) as usize
        };
        let idx = cell(y, self.height) * self.width as usize + cell(x, self.width);
        // SAFETY: CCollision owns width*height contiguous four-byte tiles.
        // Coordinates above are clipped before calculating the offset.
        let tile = unsafe { *self.tiles.add(idx * 4) };
        tile == self.solid || tile == self.nohook
    }

    fn overlaps(&self, x: f32, y: f32, w: f32, h: f32) -> bool {
        self.blocked(x-w, y-h) || self.blocked(x+w, y-h) ||
        self.blocked(x-w, y+h) || self.blocked(x+w, y+h)
    }
}

/// Movement result. The bounce flag only sets, never clears, the caller's flag.
#[repr(C)]
pub struct Motion { x: f32, y: f32, vx: f32, vy: f32, grounded: i32 }

/// Integrate one tick with the same substep order as DDNet, including diagonal corners.
/// # Safety
/// The grid must refer to a live, validated CTile array or be null.
#[no_mangle]
pub unsafe extern "C" fn fluffy_move_box(grid: Grid, mut x: f32, mut y: f32,
    mut vx: f32, mut vy: f32, width: f32, height: f32, ex: f32, ey: f32) -> Motion {
    let distance = (vx*vx + vy*vy).sqrt();
    let mut grounded = 0;
    if distance > 0.00001 && distance.is_finite() {
        let steps = (distance as u32).saturating_add(1);
        let fraction = 1.0 / steps as f32;
        let (ex, ey) = (ex.clamp(-1.0, 1.0), ey.clamp(-1.0, 1.0));
        let (w,h) = (width*0.5, height*0.5);
        for _ in 0..steps {
            let (mut nx, mut ny) = (x + vx*fraction, y + vy*fraction);
            if nx == x && ny == y { break; }
            if grid.overlaps(nx,ny,w,h) {
                let vertical = grid.overlaps(x,ny,w,h);
                let horizontal = grid.overlaps(nx,y,w,h);
                if vertical || !horizontal {
                    if ey > 0.0 && vy > 0.0 { grounded = 1; }
                    ny = y;
                    vy *= -ey;
                }
                if horizontal || !vertical {
                    nx = x;
                    vx *= -ex;
                }
            }
            x = nx;
            y = ny;
        }
    }
    Motion { x, y, vx, vy, grounded }
}
#[no_mangle]
pub extern "C" fn fluffy_contact(x: f32, y: f32, dx: f32, dy: f32, size: f32, distance: f32) -> Velocity {
    let speed = (x*x + y*y).sqrt();
    let weight = if speed > 0.0001 {
        let inv = 1.0 / speed;
        1.0 - (x*inv*dx + y*inv*dy + 1.0) / 2.0
    } else { 0.5 };
    let overlap = size * 1.45 - distance;
    let impulse = weight * 0.75;
    Velocity { x: (x + dx*overlap*impulse)*0.85, y: (y + dy*overlap*impulse)*0.85 }
}

#[repr(C)]
pub struct Bounce { x: f32, y: f32, vx: f32, vy: f32, hits: i32 }

/// # Safety
/// Grid must reference the live width by height tile array for the whole call.
#[no_mangle]
pub unsafe extern "C" fn fluffy_point(grid: Grid, x: f32, y: f32, vx: f32, vy: f32, elasticity: f32) -> Bounce {
    if !grid.blocked(x + vx, y + vy) {
        return Bounce { x: x + vx, y: y + vy, vx, vy, hits: 0 };
    }
    let horizontal = grid.blocked(x + vx, y);
    let vertical = grid.blocked(x, y + vy);
    // A diagonal-only contact reflects both components but counts no axis hits.
    Bounce {
        x, y,
        vx: if horizontal || !vertical { vx * -elasticity } else { vx },
        vy: if vertical || !horizontal { vy * -elasticity } else { vy },
        hits: horizontal as i32 + vertical as i32,
    }
}

/// # Safety
/// Grid must reference the live width by height tile array for the whole call.
#[no_mangle]
pub unsafe extern "C" fn fluffy_probe(grid: Grid, x: f32, y: f32, w: f32, h: f32, ground: i32) -> i32 {
    let (a, b) = (w * 0.5, h * 0.5);
    if ground != 0 {
        (grid.blocked(x + a, y + b + 5.0) || grid.blocked(x - a, y + b + 5.0)) as i32
    } else {
        grid.overlaps(x, y, a, b) as i32
    }
}
