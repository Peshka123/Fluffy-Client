//! Reverse time field used by the local trajectory planner.
use std::cmp::Reverse;
use std::collections::{BinaryHeap, HashMap};

#[derive(Clone, Copy, Default)]
#[repr(C)]
pub struct Cell {
    blocked: u8,
    goal: u8,
    boost_x: i8,
    boost_y: i8,
    exit: i32,
    delay: u32,
}

fn solve(cells: &[Cell], w: usize, out: &mut [u64]) -> Result<(), std::collections::TryReserveError> {
    let mut queue = BinaryHeap::new();
    let mut portals: HashMap<usize, Vec<usize>> = HashMap::new();
    out.fill(u64::MAX);
    for (i,c) in cells.iter().enumerate() {
        if c.blocked != 0 { continue; }
        if c.goal != 0 {
            out[i] = 0;
            queue.try_reserve(1)?;
            queue.push(Reverse((0u64, i)));
        }
        if c.exit > 0 && (c.exit as usize) <= cells.len() {
            portals.try_reserve(1)?;
            let entries = portals.entry(c.exit as usize - 1).or_default();
            entries.try_reserve(1)?;
            entries.push(i);
        }
    }
    let h = cells.len()/w;
    while let Some(Reverse((cost,i))) = queue.pop() {
        if cost != out[i] { continue; }
        if let Some(entries) = portals.get(&i) {
            for &j in entries {
                if cost + 10 < out[j] {
                    out[j] = cost + 10;
                    queue.try_reserve(1)?;
                    queue.push(Reverse((out[j],j)));
                }
            }
        }
        let (x,y) = ((i%w) as i32,(i/w) as i32);
        for dy in -1..=1 {
            for dx in -1..=1 {
                let (px,py) = (x-dx,y-dy);
                if (dx==0 && dy==0) || px<0 || py<0 || px>=w as i32 || py>=h as i32 {continue;}
                let j = py as usize*w + px as usize;
                let c = cells[j];
                if c.blocked!=0 || c.exit!=0 {continue;}
                if dx != 0 && dy != 0 {
                    // Match the local planner: touching a pair of freeze corners
                    // is not a safe diagonal shortcut between open rooms.
                    let corner = |c: Cell| c.blocked != 0 || c.delay >= 10_000_000;
                    if corner(cells[py as usize*w+x as usize]) ||
                        corner(cells[y as usize*w+px as usize]) { continue; }
                }
                let thrust = (dx*i32::from(c.boost_x)+dy*i32::from(c.boost_y)).clamp(-40,55);
                let base = if dx!=0 && dy!=0 {141} else {100};
                let next = cost + (base - dy*14 - thrust) as u64 + u64::from(cells[i].delay);
                if next < out[j] {
                    out[j] = next;
                    queue.try_reserve(1)?;
                    queue.push(Reverse((next,j)));
                }
            }
        }
    }
    Ok(())
}

/// # Safety
/// Caller owns separate arrays of width * height cells and scores.
/// DDNet collision and teleport indices are signed 32-bit integers.
#[no_mangle]
pub unsafe extern "C" fn fluffy_route(cells: *const Cell, width: i32, height: i32, out: *mut u64) -> bool {
    if width <= 0 || height <= 0 || cells.is_null() || out.is_null() {
        return false;
    }
    let Some(count) = width.checked_mul(height) else { return false };
    let n = count as usize;
    if n > isize::MAX as usize / std::mem::size_of::<Cell>() ||
        n > isize::MAX as usize / std::mem::size_of::<u64>() {
        return false;
    }
    unsafe {
        solve(std::slice::from_raw_parts(cells, n), width as usize,
            std::slice::from_raw_parts_mut(out, n)).is_ok()
    }
}

#[cfg(windows)]
mod access {
    use std::{fs, path::PathBuf, ptr};
    #[repr(C)]
    struct Blob { size:u32, data:*mut u8 }
    #[link(name="crypt32")]
    extern "system" {
        fn CryptUnprotectData(src:*const Blob, description:usize, entropy:usize, reserved:usize,
            prompt:usize, flags:u32, dest:*mut Blob)->i32;
    }
    #[link(name="kernel32")]
    extern "system" { fn LocalFree(handle:*mut u8)->*mut u8; }

    /// # Safety
    /// The caller passes a 64-byte hex digest. No plaintext is persisted.
    #[no_mangle]
    pub unsafe extern "C" fn fluffy_tab_verify(digest:*const u8)->i32 {
        let Some(root)=std::env::var_os("LOCALAPPDATA") else {return -1};
        let path=PathBuf::from(root).join("FluffyClient/tabs-v1.bin");
        if !matches!(fs::metadata(&path), Ok(m) if m.len()<=4096) {return -1;}
        let Ok(mut enc)=fs::read(path) else {return -1};
        let input=Blob{size:enc.len() as u32,data:enc.as_mut_ptr()};
        let mut output=Blob{size:0,data:ptr::null_mut()};
        if unsafe { CryptUnprotectData(&input,0,0,0,0,1,&mut output) }==0 {return -1;}
        let mut diff=0u8;
        unsafe {
            for i in 0..output.size as usize {
                let p=output.data.add(i);
                if i<64 {diff |= p.read() ^ digest.add(i).read();}
                p.write_volatile(0);
            }
            LocalFree(output.data);
        }
        if output.size!=64 {-1} else {i32::from(diff==0)}
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn longer_accelerated_path_can_win() {
        let mut map=[Cell::default();21];
        let mut d=[0;21];
        map[13].goal=1;
        solve(&map,7,&mut d).unwrap();
        assert_eq!(d[7],600);
        for c in &mut map[0..7] { c.boost_x=55; }
        solve(&map,7,&mut d).unwrap();
        assert!(d[7]<600);
        for c in &mut map[0..7] { c.delay=1800; }
        solve(&map,7,&mut d).unwrap();
        assert_eq!(d[7],600);
    }

    #[test]
    fn routes() {
        let mut c=[Cell::default();15];
        let mut d=[0;15];
        c[9].goal=1;
        c[7].blocked=1;
        solve(&c,5,&mut d).unwrap();
        assert!(d[5]>400 && d[5]<700);
        for i in [2,12] {c[i].blocked=1;}
        solve(&c,5,&mut d).unwrap();
        assert_eq!(d[5],u64::MAX);
        c[6].exit=9;
        solve(&c,5,&mut d).unwrap();
        assert_eq!(d[5],210);
        c[5].boost_x=40;
        solve(&c,5,&mut d).unwrap();
        assert_eq!(d[5],170);
    }

    #[test]
    fn long_corridor_exceeds_old_area_and_distance_limits() {
        let n = 3_200_001;
        let mut cells = vec![Cell::default(); n];
        let mut out = vec![u64::MAX; n];
        cells[n-1].goal = 1;
        assert!(unsafe { fluffy_route(cells.as_ptr(), n as i32, 1, out.as_mut_ptr()) });
        assert_eq!(out[0], 320_000_000);
        assert!(out.windows(2).all(|p| p[0] == p[1] + 100));
    }

    #[test]
    fn costs_do_not_wrap_at_u32_max() {
        let mut cells = [Cell::default(); 3];
        let mut out = [0; 3];
        cells[2].goal = 1;
        cells[1].delay = u32::MAX;
        solve(&cells, 3, &mut out).unwrap();
        assert_eq!(out[0], u64::from(u32::MAX) + 200);
    }

    #[test]
    fn invalid_dimensions_are_rejected_before_access() {
        let cell = Cell::default();
        let mut out = 42;
        for (w, h) in [(0, 1), (-1, 1), (1, 0), (i32::MAX, 2)] {
            assert!(!unsafe { fluffy_route(&cell, w, h, &mut out) });
        }
        assert_eq!(out, 42);
    }

    #[test]
    fn freeze_strip_does_not_disconnect_unfreeze_room() {
        let mut cells = [Cell::default(); 15];
        cells[9].goal = 1;
        cells[7].delay = 10_000_000;
        let mut out = [0; 15];
        solve(&cells, 5, &mut out).unwrap();
        assert!(out[5] < 10_000_000, "prefer dry detour");
        cells[2].blocked = 1;
        cells[12].blocked = 1;
        solve(&cells, 5, &mut out).unwrap();
        assert_eq!(out[5], 10_000_400);
        cells[7].blocked = 1;
        solve(&cells, 5, &mut out).unwrap();
        assert_eq!(out[5], u64::MAX, "solid wall must remain impassable");
    }
}
