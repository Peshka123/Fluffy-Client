//! Snapshot offsets are byte offsets relative to the end of the offset table.
//! Each item starts with a key, which is excluded from the checksum.
use std::slice;

fn inspect(bytes: &[u8], max_items: usize, checksum: bool) -> Option<u32> {
    let word = |i: usize| {
        let b = bytes.get(i..i + 4)?;
        Some(u32::from_ne_bytes([b[0], b[1], b[2], b[3]]) as usize)
    };
    let size = word(0)?;
    let count = word(4)?;
    if count > max_items || count > bytes.len() / 4 { return None; }
    let start = 8 + count * 4;
    if bytes.len().checked_sub(start)? != size { return None; }
    let mut sum = 0u32;
    let mut end = size;
    for i in (0..count).rev() {
        let offset = word(8 + i * 4)?;
        if offset % 4 != 0 || end % 4 != 0 || end.checked_sub(offset)? < 4 {
            return None;
        }
        if checksum {
            for j in (start + offset + 4..start + end).step_by(4) {
                sum = sum.wrapping_add(word(j)? as u32);
            }
        }
        end = offset;
    }
    Some(sum)
}

/// # Safety
/// data must span len readable bytes. A non-null crc must point to a writable u32.
#[no_mangle]
pub unsafe extern "C" fn fluffy_snapshot(data: *const u8, len: usize, max_items: usize, crc: *mut u32) -> i32 {
    if data.is_null() || len < 8 { return 0; }
    let bytes = unsafe { slice::from_raw_parts(data, len) };
    match inspect(bytes, max_items, !crc.is_null()) {
        Some(sum) => {
            if !crc.is_null() { unsafe { crc.write(sum) }; }
            1
        }
        None => 0,
    }
}

fn wire_bits(delta: i32) -> u64 {
    if delta == 0 { return 1; }
    let magnitude = (delta ^ (delta >> 31)) as u32;
    match magnitude {
        0..=63 => 8,
        64..=8191 => 16,
        8192..=1048575 => 24,
        1048576..=134217727 => 32,
        _ => 40,
    }
}

/// # Safety
/// past and input contain count readable words, out contains count writable words.
/// A non-null rate selects reconstruction and points to an initialized u64 counter.
#[no_mangle]
pub unsafe extern "C" fn fluffy_delta(past: *const i32, input: *const i32, out: *mut i32,
    count: i32, rate: *mut u64) -> i32 {
    let mut changed = 0;
    let mut bits = 0;
    for i in 0..count.max(0) as usize {
        let old = unsafe { past.add(i).read_unaligned() };
        let value = unsafe { input.add(i).read_unaligned() };
        let result = if rate.is_null() {
            let delta = value.wrapping_sub(old);
            changed |= delta;
            delta
        } else {
            bits += wire_bits(value);
            old.wrapping_add(value)
        };
        unsafe { out.add(i).write_unaligned(result) };
    }
    if !rate.is_null() {
        unsafe { rate.write(rate.read().wrapping_add(bits)) };
    }
    changed
}
