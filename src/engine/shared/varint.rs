//! DDNet signed integers. Six data bits in the first byte, then 7/7/7/4.
use std::slice;

fn encode(dst: &mut [u8], value: i32) -> Option<usize> {
    let sign = value < 0;
    let mut bits = if sign { !value } else { value } as u32;
    let mut byte = ((sign as u8) << 6) | (bits as u8 & 63);
    bits >>= 6;
    let capacity = dst.len();
    for (i, out) in dst.iter_mut().enumerate() {
        *out = byte;
        if bits == 0 { return Some(i + 1); }
        if i + 1 == capacity { return None; }
        *out |= 128;
        byte = bits as u8 & 127;
        bits >>= 7;
    }
    None
}

fn decode(src: &[u8]) -> Option<(i32, usize)> {
    let mut byte = *src.first()?;
    let sign = -i32::from((byte >> 6) & 1);
    let mut value = i32::from(byte & 63);
    let mut used = 1;
    for shift in [6, 13, 20, 27] {
        if byte & 128 == 0 { break; }
        byte = *src.get(used)?;
        used += 1;
        value |= i32::from(byte & if shift == 27 { 15 } else { 127 }) << shift;
    }
    Some((value ^ sign, used))
}

/// # Safety
/// The destination must be writable for min(size, 5) bytes when size is positive.
#[no_mangle]
pub unsafe extern "C" fn fluffy_encode(dst: *mut u8, value: i32, size: i32) -> i32 {
    if size <= 0 || dst.is_null() { return -1; }
    let bytes = unsafe { slice::from_raw_parts_mut(dst, size.min(5) as usize) };
    encode(bytes, value).map_or(-1, |n| n as i32)
}

/// # Safety
/// Source must be readable for min(size, 5) bytes and out writable for one integer.
#[no_mangle]
pub unsafe extern "C" fn fluffy_decode(src: *const u8, out: *mut i32, size: i32) -> i32 {
    if size <= 0 || src.is_null() || out.is_null() { return -1; }
    let bytes = unsafe { slice::from_raw_parts(src, size.min(5) as usize) };
    match decode(bytes) {
        Some((v,n)) => { unsafe { out.write_unaligned(v) }; n as i32 }
        None => -1,
    }
}

/// # Safety
/// The input and output buffers must be disjoint and valid for their byte lengths.
#[no_mangle]
pub unsafe extern "C" fn fluffy_codec(src: *const u8, size: i32, dst: *mut u8, cap: i32, unpack: i32) -> i32 {
    if size < 0 || cap < 0 || (if unpack == 0 { size } else { cap }) % 4 != 0 { return -1; }
    if size == 0 { return 0; }
    if src.is_null() || dst.is_null() || cap == 0 { return -1; }
    let mut input = unsafe { slice::from_raw_parts(src, size as usize) };
    let output = unsafe { slice::from_raw_parts_mut(dst, cap as usize) };
    let mut used = 0;
    if unpack != 0 {
        while !input.is_empty() {
            if output.len() - used < 4 { return -1; }
            let Some((value,n)) = decode(input) else { return -1 };
            output[used..used+4].copy_from_slice(&value.to_ne_bytes());
            used += 4;
            input = &input[n..];
        }
    } else {
        for word in input.chunks_exact(4) {
            let value = i32::from_ne_bytes([word[0],word[1],word[2],word[3]]);
            let Some(n) = encode(&mut output[used..], value) else { return -1 };
            used += n;
        }
    }
    used as i32
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn wire_boundaries() {
        for (value, bytes) in [
            (0, &[0][..]), (-1, &[64]), (63, &[63]), (-64, &[127]),
            (64, &[128, 1]), (-65, &[192, 1]),
            (i32::MAX, &[191, 255, 255, 255, 15]),
            (i32::MIN, &[255, 255, 255, 255, 15]),
        ] {
            let mut out = [0; 5];
            assert_eq!(encode(&mut out, value), Some(bytes.len()));
            assert_eq!(&out[..bytes.len()], bytes);
            assert_eq!(decode(bytes), Some((value, bytes.len())));
            for n in 0..bytes.len() {
                assert_eq!(decode(&bytes[..n]), None);
                assert_eq!(encode(&mut out[..n], value), None);
            }
        }
        assert_eq!(decode(&[255; 5]), Some((i32::MIN, 5)));
    }
}
