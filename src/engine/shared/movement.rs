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
