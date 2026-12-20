//! Streaming geometry for lines, quads and freeform primitives.
type Point = [f32; 2];
type Color = [u8; 4];

#[repr(C)]
struct Vertex { pos: Point, uv: Point, color: Color }

#[repr(C)]
struct LayerVertex { pos: Point, color: Color, uv: Point, layer: f32 }

#[repr(C)]
pub struct Batch {
    items: *const f32,
    output: *mut u8,
    texture: *const Point,
    colors: *const Color,
    count: usize,
    kind: i32,
    triangles: i32,
    layered: i32,
    rotate: i32,
    cosine: f32,
    sine: f32,
    layer: f32,
}

/// # Safety
/// Caller provides count complete items and storage for the corresponding vertices.
/// Texture and color arrays contain at least two entries for lines, four otherwise.
/// Output must not overlap any inputs.
#[no_mangle]
pub unsafe extern "C" fn fluffy_vertices(batch: *const Batch) {
    let b = unsafe { &*batch };
    let order: &[usize] = match (b.kind, b.triangles) {
        (0, _) => &[0, 1],
        (1, 0) => &[0, 1, 2, 3],
        (1, _) => &[0, 1, 2, 0, 2, 3],
        (_, 0) => &[0, 1, 3, 2],
        _ => &[0, 1, 3, 0, 3, 2],
    };
    let mut index = 0;
    for item in 0..b.count {
        let step = if b.kind == 2 { 8 } else { 4 };
        let src = unsafe { b.items.add(item * step) };
        let [x, y, w, h] = unsafe { src.cast::<[f32; 4]>().read_unaligned() };
        let mut points = [[x, y], [w, h], [0.0; 2], [0.0; 2]];
        if b.kind == 1 {
            points = [[x, y], [x+w, y], [x+w, y+h], [x, y+h]];
            if b.rotate != 0 {
                let (cx, cy) = (x + w / 2.0, y + h / 2.0);
                for point in &mut points {
                    let (dx, dy) = (point[0] - cx, point[1] - cy);
                    *point = [dx*b.cosine - dy*b.sine + cx, dx*b.sine + dy*b.cosine + cy];
                }
            }
        } else if b.kind == 2 {
            points[2] = unsafe { src.add(4).cast::<Point>().read_unaligned() };
            points[3] = unsafe { src.add(6).cast::<Point>().read_unaligned() };
        }
        for &corner in order {
            let pos = points[corner];
            let uv = unsafe { b.texture.add(corner).read_unaligned() };
            let color = unsafe { b.colors.add(corner).read_unaligned() };
            if b.layered != 0 {
                let value = LayerVertex { pos, color, uv, layer: b.layer };
                unsafe { b.output.cast::<LayerVertex>().add(index).write_unaligned(value) };
            } else {
                let value = Vertex { pos, uv, color };
                unsafe { b.output.cast::<Vertex>().add(index).write_unaligned(value) };
            }
            index += 1;
        }
    }
}

#[repr(C)]
pub struct Command {
    id: u32,
    next: *const Command,
}

type Execute = unsafe extern "C" fn(*mut std::ffi::c_void, *const Command, i32) -> i32;

/// # Safety
/// The linked list must remain live and acyclic until this call returns.
/// The synchronous backend callback must not unwind or retain command pointers.
#[no_mangle]
pub unsafe extern "C" fn fluffy_commands(context: *mut std::ffi::c_void, mut cmd: *const Command, execute: Execute) -> i32 {
    while !cmd.is_null() {
        // Only an unhandled command falls through to SDL and general processing.
        let mut status = unsafe { execute(context, cmd, 0) };
        if status == 1 { status = unsafe { execute(context, cmd, 1) }; }
        if status == 1 { status = unsafe { execute(context, cmd, 2) }; }
        if status != 0 { return status; }
        cmd = unsafe { std::ptr::addr_of!((*cmd).next).read_unaligned() };
    }
    0
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn backend_fallback_and_early_exit() {
        unsafe extern "C" fn run(ctx: *mut std::ffi::c_void, cmd: *const Command, stage: i32) -> i32 {
            let trace = unsafe { &mut *ctx.cast::<Vec<i32>>() };
            let id = unsafe { (*cmd).id } as i32;
            trace.push(id*10 + stage);
            if id == 3 { 3 } else { (stage < id) as i32 }
        }
        let mut trace: Vec<i32> = Vec::new();
        let mut cmds = [0,1,2,3,4].map(|id| Command { id, next: std::ptr::null() });
        for i in 0..4 { cmds[i].next = &cmds[i+1]; }
        let result = unsafe { fluffy_commands((&mut trace as *mut Vec<i32>).cast(), cmds.as_ptr(), run) };
        assert_eq!(trace, [0,10,11,20,21,22,30]);
        assert_eq!(result, 3);
    }
}

#[cfg(test)]
mod geometry_tests {
    use super::*;
    #[test]
    fn stream_layout_and_winding() {
        let src = [1.0f32, 2.0, 4.0, 6.0, 7.0, 8.0, 9.0, 10.0];
        let colors = [[1u8;4], [2;4], [3;4], [4;4]];
        let uv = [[0.0,0.0],[1.0,0.0],[1.0,1.0],[0.0,1.0]];
        let mut out = [0u8; 6*24+1];
        for kind in 0..3 {
            for triangles in 0..2 {
                for layered in 0..2 {
                    out.fill(0xff);
                    let batch = Batch { items: src.as_ptr(), output: out.as_mut_ptr(), texture: uv.as_ptr(),
                        colors: colors.as_ptr(), count: 1, kind, triangles, layered, rotate: 1,
                        cosine: 0.0, sine: 1.0, layer: 0.25 };
                    unsafe { fluffy_vertices(&batch) };
                    let corners = match kind {
                        1 => [[6.0,3.0],[6.0,7.0],[0.0,7.0],[0.0,3.0]],
                        _ => [[1.0,2.0],[4.0,6.0],[7.0,8.0],[9.0,10.0]],
                    };
                    let last = if kind == 2 { 2 } else { 3 };
                    let order = if kind == 0 { vec![0,1] } else if triangles != 0 {
                        vec![0,1,5-last,0,5-last,last]
                    } else { vec![0,1,5-last,last] };
                    let stride = if layered == 1 { 24 } else { 20 };
                    for (i,&j) in order.iter().enumerate() {
                        let p = unsafe { out.as_ptr().add(i*stride) };
                        let (pos, tex, color) = if layered == 1 {
                            let v = unsafe { p.cast::<LayerVertex>().read_unaligned() };
                            assert_eq!(v.layer, 0.25);
                            (v.pos, v.uv, v.color)
                        } else {
                            let v = unsafe { p.cast::<Vertex>().read_unaligned() };
                            (v.pos, v.uv, v.color)
                        };
                        assert_eq!((pos, tex, color), (corners[j], uv[j], colors[j]));
                    }
                    assert_eq!(out[order.len()*stride], 0xff);
                }
            }
        }
    }
}
