// (c) Magnus Auvinen. See licence.txt in the root of the distribution.
//! Static Huffman alphabet for DDNet packets and demos.
const FREQ: [u32; 257] = [
	1 << 30, 4545, 2657, 431, 1950, 919, 444, 482, 2244, 617, 838, 542, 715, 1814, 304, 240, 754, 212, 647, 186,
	283, 131, 146, 166, 543, 164, 167, 136, 179, 859, 363, 113, 157, 154, 204, 108, 137, 180, 202, 176,
	872, 404, 168, 134, 151, 111, 113, 109, 120, 126, 129, 100, 41, 20, 16, 22, 18, 18, 17, 19,
	16, 37, 13, 21, 362, 166, 99, 78, 95, 88, 81, 70, 83, 284, 91, 187, 77, 68, 52, 68,
	59, 66, 61, 638, 71, 157, 50, 46, 69, 43, 11, 24, 13, 19, 10, 12, 12, 20, 14, 9,
	20, 20, 10, 10, 15, 15, 12, 12, 7, 19, 15, 14, 13, 18, 35, 19, 17, 14, 8, 5,
	15, 17, 9, 15, 14, 18, 8, 10, 2173, 134, 157, 68, 188, 60, 170, 60, 194, 62, 175, 71,
	148, 67, 167, 78, 211, 67, 156, 69, 1674, 90, 174, 53, 147, 89, 181, 51, 174, 63, 163, 80,
	167, 94, 128, 122, 223, 153, 218, 77, 200, 110, 190, 73, 174, 69, 145, 66, 277, 143, 141, 60,
	136, 53, 180, 57, 142, 57, 158, 61, 166, 112, 152, 92, 26, 22, 21, 28, 20, 26, 30, 21,
	32, 27, 20, 17, 23, 21, 30, 22, 22, 21, 27, 25, 17, 27, 23, 18, 39, 26, 15, 21,
	12, 18, 18, 27, 20, 18, 15, 19, 11, 17, 33, 12, 18, 15, 19, 18, 16, 26, 17, 18,
	9, 10, 25, 22, 22, 17, 20, 16, 6, 16, 15, 20, 14, 18, 24, 335, 1];

use std::{slice, sync::OnceLock};

const EOF: usize = 256;
const ROOT: usize = 512;
struct Codec {
    children: [[usize; 2]; 513],
    code: [(u32, u32); 257],
    lut: [usize; 1024],
}

impl Codec {
    fn build() -> Self {
        let mut tree = Self { children: [[0; 2]; 513], code: [(0, 0); 257], lut: [0; 1024] };
        let mut queue = [(0u32, 0usize); 257];
        for (i, slot) in queue.iter_mut().enumerate() {
            *slot = (FREQ[i], i);
        }
        // Keep equal frequencies in original order. After the first sort only
        // the newly merged final entry needs reinsertion.
        for n in 1..queue.len() {
            let at = queue[..n].partition_point(|p| p.0 >= queue[n].0);
            queue[at..=n].rotate_right(1);
        }
        for n in (2..=257).rev() {
            let id = 514 - n;
            tree.children[id] = [queue[n-1].1, queue[n-2].1];
            let weight = queue[n-1].0 + queue[n-2].0;
            let at = queue[..n-2].partition_point(|p| p.0 >= weight);
            queue[at..n-1].rotate_right(1);
            queue[at] = (weight, id);
        }
        tree.assign(ROOT, 0, 0);
        for prefix in 0..1024 {
            let mut node = ROOT;
            for shift in 0..10 {
                node = tree.children[node][(prefix >> shift) & 1];
                if node <= EOF { break; }
            }
            tree.lut[prefix] = node;
        }
        tree
    }

    fn assign(&mut self, node: usize, bits: u32, depth: u32) {
        if node <= EOF {
            self.code[node] = (bits, depth);
        } else {
            self.assign(self.children[node][0], bits, depth + 1);
            self.assign(self.children[node][1], bits | (1 << depth), depth + 1);
        }
    }

    fn pack(&self, src: &[u8], dst: &mut [u8]) -> Option<usize> {
        let (mut bits, mut count, mut pos) = (0u64, 0, 0);
        for symbol in src.iter().map(|&v| v as usize).chain(std::iter::once(EOF)) {
            let (code, len) = self.code[symbol];
            bits |= u64::from(code) << count;
            count += len;
            while count >= 8 {
                *dst.get_mut(pos)? = bits as u8;
                pos += 1;
                bits >>= 8;
                count -= 8;
            }
        }
        if count != 0 {
            *dst.get_mut(pos)? = bits as u8;
            pos += 1;
        }
        Some(pos)
    }

    fn unpack(&self, src: &[u8], dst: &mut [u8]) -> Option<usize> {
        let (mut bits, mut count, mut pos) = (0u32, 0u32, 0);
        let mut input = src.iter();
        loop {
            while count < 24 {
                let Some(&next) = input.next() else { break };
                bits |= u32::from(next) << count;
                count += 8;
            }
            let mut node = self.lut[(bits & 1023) as usize];
            let used = if node <= EOF { self.code[node].1 } else { 10 };
            count = count.checked_sub(used)?;
            bits >>= used;
            while node > EOF {
                count = count.checked_sub(1)?;
                node = self.children[node][(bits & 1) as usize];
                bits >>= 1;
            }
            if node == EOF { return Some(pos); }
            *dst.get_mut(pos)? = node as u8;
            pos += 1;
        }
    }
}

static TABLE: OnceLock<Codec> = OnceLock::new();

#[no_mangle]
pub extern "C" fn fluffy_huffman_init() {
    TABLE.get_or_init(Codec::build);
}

/// # Safety
/// Caller provides non-overlapping readable and writable buffers of the given lengths.
#[no_mangle]
pub unsafe extern "C" fn fluffy_huffman(src: *const u8, len: i32, dst: *mut u8, cap: i32, decode: i32) -> i32 {
    if len < 0 || cap < 0 || (len > 0 && src.is_null()) || (cap > 0 && dst.is_null()) { return -1; }
    let input = if len == 0 { &[] } else { unsafe { slice::from_raw_parts(src, len as usize) } };
    let output = if cap == 0 { &mut [] } else { unsafe { slice::from_raw_parts_mut(dst, cap as usize) } };
    let tree = TABLE.get_or_init(Codec::build);
    let result = if decode == 0 { tree.pack(input, output) } else { tree.unpack(input, output) };
    result.map_or(-1, |n| n as i32)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn wire_compatibility() {
        let codec = Codec::build();
        let mut encoded = [0; 1024];
        assert_eq!(codec.pack(&[], &mut encoded), Some(2));
        assert_eq!(&encoded[..2], &[0x8a, 0x1b]);
        let input: Vec<_> = (0..=255u8).collect();
        let n = codec.pack(&input, &mut encoded).unwrap();
        let mut decoded = [0; 256];
        assert_eq!(codec.unpack(&encoded[..n], &mut decoded), Some(256));
        assert_eq!(&decoded[..], &input[..]);
        assert_eq!(codec.unpack(&encoded[..n], &mut decoded[..255]), None);
        for end in 0..n {
            assert_eq!(codec.unpack(&encoded[..end], &mut decoded), None);
        }
        assert_eq!(codec.pack(&input, &mut encoded[..n-1]), None);
    }
}
