//! Vulkan draw state. One cache per recording thread, reset at each render pass.
use std::ffi::c_void;

#[repr(C)]
#[derive(Default)]
pub struct State {
    command: usize,
    pipeline: u64,
    viewport: [u32; 6],
    scissor: [u32; 4],
    dynamic: u32,
}

const PIPE: u32 = 1;
const VIEW: u32 = 2;
const CLIP: u32 = 4;

impl State {
    fn changes(&mut self, command: usize, pipeline: u64, dynamic: Option<([u32;6], [u32;4])>) -> u32 {
        let fresh = self.command != command || self.pipeline != pipeline;
        let mut flags = if fresh { PIPE } else { 0 };
        self.command = command;
        self.pipeline = pipeline;
        if let Some((view, clip)) = dynamic {
            if fresh || self.dynamic == 0 || self.viewport != view {
                self.viewport = view;
                flags |= VIEW;
            }
            if fresh || self.dynamic == 0 || self.scissor != clip {
                self.scissor = clip;
                flags |= CLIP;
            }
            self.dynamic = 1;
        } else {
            self.dynamic = 0;
        }
        flags
    }
}

/// # Safety
/// State is exclusive to a recording thread. Non-null viewport and clip point
/// to initialized VkViewport and VkRect2D objects for this draw.
#[no_mangle]
pub unsafe extern "C" fn fluffy_vk_state(state: *mut State, cmd: usize, pipeline: u64,
    viewport: *const c_void, clip: *const c_void) -> u32 {
    let dynamic = if viewport.is_null() || clip.is_null() { None } else {
        Some(unsafe { (viewport.cast::<[u32;6]>().read_unaligned(), clip.cast::<[u32;4]>().read_unaligned()) })
    };
    unsafe { &mut *state }.changes(cmd, pipeline, dynamic)
}

/// # Safety
/// Output contains space for count 32-bit indices.
#[no_mangle]
pub unsafe extern "C" fn fluffy_vk_indices(output: *mut u32, count: usize) {
    if count == 0 { return; }
    let indices = unsafe { std::slice::from_raw_parts_mut(output, count) };
    for (i, dst) in indices.chunks_mut(6).enumerate() {
        let n = (i as u32) * 4;
        dst.copy_from_slice(&[n,n+1,n+2,n,n+2,n+3][..dst.len()]);
    }
}

#[repr(C)]
#[derive(Default, Copy, Clone)]
struct Projection {
    bounds: [u32; 4],
    matrix: [f32; 8],
    valid: u32,
}

thread_local! {
    static PROJECTION: std::cell::Cell<Projection> = const {
        std::cell::Cell::new(Projection { bounds:[0;4], matrix:[0.0;8], valid:0 })
    };
}

/// # Safety
/// Output must hold eight floats in column-major order.
#[no_mangle]
pub unsafe extern "C" fn fluffy_vk_projection(x: f32, y: f32, right: f32, bottom: f32, out: *mut f32) {
    let bounds = [x.to_bits(), y.to_bits(), right.to_bits(), bottom.to_bits()];
    PROJECTION.with(|cell| {
        let mut cache = cell.get();
        if cache.valid == 0 || cache.bounds != bounds {
            let (w,h) = (right-x, bottom-y);
            cache.matrix = [2.0/w,0.0,0.0,2.0/h,0.0,0.0,-((x+right)/w),-((y+bottom)/h)];
            cache.bounds = bounds;
            cache.valid = 1;
            cell.set(cache);
        }
        unsafe { out.cast::<[f32;8]>().write_unaligned(cache.matrix) };
    });
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn rebind_after_changes_and_reset() {
        let mut state = State::default();
        let a = Some(([1;6], [2;4]));
        assert_eq!(state.changes(1,2,a), 7);
        assert_eq!(state.changes(1,2,a), 0);
        assert_eq!(state.changes(1,2,Some(([1;6],[3;4]))), CLIP);
        assert_eq!(state.changes(1,2,Some(([4;6],[3;4]))), VIEW);
        assert_eq!(state.changes(1,3,None), PIPE);
        assert_eq!(state.changes(1,3,a), VIEW|CLIP);
        assert_eq!(state.changes(2,3,a), 7);
        state = State::default();
        assert_eq!(state.changes(2,3,a), 7);
    }

    #[test]
    fn geometry() {
        let mut dst = [99; 14];
        unsafe { fluffy_vk_indices(dst.as_mut_ptr(), 12) };
        assert_eq!(dst, [0,1,2,0,2,3,4,5,6,4,6,7,99,99]);
        let mut matrix = [0.0;8];
        for w in [100.0,100.0,256.0] {
            unsafe { fluffy_vk_projection(0.0,-1.0,w,1.0,matrix.as_mut_ptr()) };
            assert_eq!(matrix, [2.0/w,0.0,0.0,1.0,0.0,0.0,-1.0,0.0]);
        }
    }
}

#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct Region {
    x: i32,
    y: i32,
    w: u32,
    h: u32,
}

#[repr(C)]
pub struct Raster {
    viewport: [f32; 6],
    scissor: Region,
}

/// Clip coordinates are bottom-up in the client and top-down in Vulkan.
/// Keep division before multiplication to preserve the original pixel rounding.
#[no_mangle]
pub extern "C" fn fluffy_vk_raster(width: u32, height: u32, target: Region, clip: Region, flags: u32) -> Raster {
    let full = Region { x: 0, y: 0, w: width, h: height };
    let scaled = flags & 1 != 0;
    let view = if scaled { target } else { full };
    let mut r = if flags & 2 != 0 {
        Region { y: (height as i32).wrapping_sub(clip.y).wrapping_sub(clip.h as i32), ..clip }
    } else { full };
    if scaled {
        if width == 0 || height == 0 {
            r = Region::default();
        } else {
            let sx = |v: f32| v / width as f32 * view.w as f32;
            let sy = |v: f32| v / height as f32 * view.h as f32;
            r.x = (sx(r.x as f32) as i32).saturating_add(view.x);
            r.y = (sy(r.y as f32) as i32).saturating_add(view.y);
            r.w = sx(r.w as f32) as u32;
            r.h = sy(r.h as f32) as u32;
        }
    }
    r.x = r.x.max(0);
    r.y = r.y.max(0);
    Raster {
        viewport: [view.x.max(0) as f32, view.y.max(0) as f32, view.w as f32, view.h as f32, 0.0, 1.0],
        scissor: r,
    }
}

type DrawIndexed = unsafe extern "system" fn(*mut c_void, u32, u32, u32, i32, u32);

fn tile_runs(ranges: impl Iterator<Item = (u32, u32)>, mut emit: impl FnMut(u32, u32)) {
    let (mut first, mut count) = (0u32, 0u32);
    for (offset, len) in ranges {
        if len == 0 { continue; }
        // Never join across an incomplete triangle, gap or index overflow.
        if count != 0 && count % 3 == 0 && first.checked_add(count) == Some(offset) {
            if let Some(total) = count.checked_add(len) {
                count = total;
                continue;
            }
        }
        if count != 0 { emit(first, count); }
        first = offset;
        count = len;
    }
    if count != 0 { emit(first, count); }
}

/// # Safety
/// Both arrays contain n entries. Offsets encode byte positions, not memory
/// to dereference. The caller has bound a single triangle-list tile layer.
#[no_mangle]
pub unsafe extern "C" fn fluffy_vk_tiles(cmd: *mut c_void, offsets: *const *const u8,
    counts: *const u32, n: usize, draw: DrawIndexed) {
    let ranges = (0..n).map(|i| unsafe {
        ((offsets.add(i).read_unaligned() as usize / 4) as u32, counts.add(i).read_unaligned())
    });
    tile_runs(ranges, |first, count| unsafe { draw(cmd, count, 1, first, 0, 0) });
}

#[cfg(test)]
mod tile_tests {
    use super::*;
    #[test]
    fn joins_contiguous_triangles_only() {
        let input = [(0,6),(6,6),(12,0),(12,12),(36,6),(30,6),(36,2),(38,6)];
        let mut out = Vec::new();
        tile_runs(input.iter().copied(), |a,b| out.push((a,b)));
        assert_eq!(out, [(0,24),(36,6),(30,8),(38,6)]);
        let mut overflow = Vec::new();
        tile_runs([(0,u32::MAX),(u32::MAX,6)].iter().copied(), |a,b| overflow.push((a,b)));
        assert_eq!(overflow.len(), 2);
    }
}
