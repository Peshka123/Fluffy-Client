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
