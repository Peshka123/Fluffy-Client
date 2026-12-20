//! Numeric protocol, simulation clock and display operations for the C++ client.

#[repr(C)]
pub struct Tick { index: i32, intra: f32 }

#[no_mangle]
pub extern "C" fn fluffy_tick(game: i64, prediction: i64, mix: f32, hz: i32, freq: i64, lag: i32) -> Tick {
    let hz = i64::from(hz.max(1));
    let freq = freq.max(hz);
    let step = freq / hz;
    let mut low = game.min(prediction);
    if lag >= 0 {
        low = prediction.saturating_sub(step.saturating_mul(i64::from(lag))).max(low);
    }
    let span = prediction.saturating_sub(low);
    let time = low + ((mix * span as f32) as i64).clamp(0, span);
    let index = time.wrapping_mul(hz) / freq;
    let offset = time.wrapping_sub(index.wrapping_mul(freq) / hz);
    Tick { index: (index as i32).wrapping_add(1), intra: offset as f32 / step as f32 }
}

#[no_mangle]
pub extern "C" fn fluffy_ack(seq: i32, ack: i32, modulus: i32) -> i32 {
    let bottom = ack - modulus / 2;
    let inside = if bottom < 0 {
        seq <= ack || seq >= bottom + modulus
    } else {
        seq >= bottom && seq <= ack
    };
    i32::from(inside)
}

// Pack the bytes in increasing order of significance. The caller extracts them
// individually, keeping the wire format independent of CPU byte order.
#[no_mangle]
pub extern "C" fn fluffy_pack(flags: u32, size: u32, sequence: u32, split: u32) -> u32 {
    let mask = (1u32 << split) - 1;
    let first = ((flags & 3) << 6) | ((size >> split) & 63);
    let second = (size & mask) | ((sequence >> 2) & !mask & 255);
    first | (second << 8) | ((sequence & 255) << 16)
}

#[repr(C)]
pub struct Header { flags: i32, size: i32, sequence: i32 }

#[no_mangle]
pub extern "C" fn fluffy_unpack(a: u8, b: u8, c: u8, split: u32, vital: i32) -> Header {
    let flags = i32::from(a >> 6);
    let mask = (1i32 << split) - 1;
    let size = (i32::from(a & 63) << split) | (i32::from(b) & mask);
    let sequence = if flags & vital != 0 { ((i32::from(b) & !mask) << 2) | i32::from(c) } else { -1 };
    Header { flags, size, sequence }
}

#[repr(C)]
pub struct Pair { a: f32, b: f32 }

#[no_mangle]
pub extern "C" fn fluffy_view(aspect: f32, zoom: f32) -> Pair {
    let mut h = 1150000.0_f32.sqrt() / aspect.sqrt();
    let mut w = h * aspect;
    if w > 1500.0 { w = 1500.0; h = w / aspect; }
    if h > 1050.0 { h = 1050.0; w = h * aspect; }
    Pair { a: w * zoom, b: h * zoom }
}

#[no_mangle]
pub extern "C" fn fluffy_split(origin: f32, length: f32, gap: f32) -> Pair {
    Pair { a: length * 0.5 - gap * 0.5, b: origin + length * 0.5 + gap * 0.5 }
}
#[no_mangle]
pub extern "C" fn fluffy_packet(flags: u32, ack: u32, count: u32) -> u32 {
    ((flags & 63) << 2) | ((ack >> 8) & 3) | ((ack & 255) << 8) | ((count & 255) << 16)
}

#[repr(C)]
pub struct Packet { ack: i32, count: i32 }

#[no_mangle]
pub extern "C" fn fluffy_read_packet(a: u8, b: u8, c: u8) -> Packet {
    Packet { ack: (i32::from(a & 3) << 8) | i32::from(b), count: i32::from(c) }
}

/// # Safety
/// Each of count vertices must contain two writable consecutive floats at offset,
/// separated by stride bytes, in one exclusively borrowed vertex buffer.
#[no_mangle]
pub unsafe extern "C" fn fluffy_rotate(base: *mut u8, stride: usize, offset: usize, count: usize,
    cx: f32, cy: f32, c: f32, s: f32) {
    for i in 0..count {
        unsafe {
            let p = base.add(i*stride + offset).cast::<f32>();
            let x = p.read_unaligned() - cx;
            let y = p.add(1).read_unaligned() - cy;
            p.write_unaligned(x*c - y*s + cx);
            p.add(1).write_unaligned(x*s + y*c + cy);
        }
    }
}
