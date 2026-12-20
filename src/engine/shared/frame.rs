//! Main-thread frame scheduling. All engine callbacks run synchronously on the caller.
use std::ffi::c_void;

const SECOND: i64 = 1_000_000_000;
const UPDATE: i32 = 0;
const RENDER: i32 = 1;
const FINISH: i32 = 2;
const CLOCK: i32 = 3;
const WAIT: i32 = 4;
const ADVANCE: i32 = 5;

#[repr(C)]
#[derive(Default)]
pub struct Frame {
    now: i64,
    prediction: i64,
    timeout: i64,
    update_rate: i32,
    render_rate: i32,
    inactive: i32,
    visible: i32,
    ready: i32,
    recording: i32,
}

struct Schedule {
    update: i64,
    render: i64,
}

impl Schedule {
    fn due(&mut self, f: &mut Frame) -> bool {
        let update_due = f.update_rate <= 0 || f.now >= self.update;
        if update_due && f.update_rate > 0 {
            self.update = (self.update + SECOND / i64::from(f.update_rate)).max(f.now);
        }
        if f.recording != 0 || (f.update_rate > 0 && f.render_rate >= f.update_rate) {
            f.render_rate = 0;
        }
        let due = if f.render_rate > 0 { f.now >= self.render } else { update_due };
        if !due || f.visible == 0 || f.ready == 0 { return false; }
        if f.render_rate > 0 {
            self.render = (self.render + SECOND / i64::from(f.render_rate)).max(f.now);
        }
        true
    }

    fn deadline(&self, f: &Frame) -> Option<i64> {
        if f.update_rate <= 0 { return None; }
        let mut wake = self.update;
        if f.visible != 0 && f.render_rate > 0 && self.render > f.now {
            wake = wake.min(self.render);
        }
        if f.inactive == 0 { wake = wake.min(f.prediction); }
        Some(wake)
    }
}

type Callback = unsafe extern "C" fn(*mut c_void, i32, *mut Frame) -> i64;

/// # Safety
/// The callback and context must remain valid until shutdown. The callback
/// must neither unwind nor retain the borrowed frame beyond the call.
#[no_mangle]
pub unsafe extern "C" fn fluffy_run(context: *mut c_void, callback: Callback, update: i64, render: i64) {
    let mut schedule = Schedule { update, render };
    let call = |stage, frame: &mut Frame| unsafe { callback(context, stage, frame) };
    loop {
        let mut frame = Frame { prediction: i64::MAX, ..Frame::default() };
        if call(UPDATE, &mut frame) == 0 { break; }
        if schedule.due(&mut frame) { call(RENDER, &mut frame); }
        if call(FINISH, &mut frame) == 0 { break; }
        if let Some(deadline) = schedule.deadline(&frame) {
            loop {
                let left = deadline.saturating_sub(call(CLOCK, &mut frame));
                if left <= 0 { break; }
                frame.timeout = if frame.inactive != 0 { left }
                    else if left > 1_000_000 { left / 2 } else { 0 };
                if call(WAIT, &mut frame) != 0 || frame.inactive != 0 { break; }
            }
        }
        call(ADVANCE, &mut frame);
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn timing_and_prediction() {
        let mut schedule = Schedule { update: 10, render: 10 };
        let mut f = Frame { now: 10, update_rate: 100, render_rate: 50, visible: 1,
            ready: 1, prediction: 101, ..Frame::default() };
        assert!(schedule.due(&mut f));
        assert_eq!(schedule.deadline(&f), Some(101));
        f.inactive = 1;
        assert_eq!(schedule.deadline(&f), Some(10_000_010));
        f.now = 10_000_010;
        assert!(!schedule.due(&mut f));
        f.now += 10_000_000;
        f.ready = 0;
        assert!(!schedule.due(&mut f));
        f.ready = 1;
        assert!(schedule.due(&mut f));
        f.update_rate = 0;
        f.recording = 1;
        assert!(schedule.due(&mut f));
        assert_eq!(schedule.deadline(&f), None);
        f.visible = 0;
        assert!(!schedule.due(&mut f));
    }

    #[test]
    fn packet_ends_wait_and_quit_ends_loop() {
        unsafe extern "C" fn step(ctx: *mut c_void, phase: i32, frame: *mut Frame) -> i64 {
            let log = unsafe { &mut *ctx.cast::<Vec<i32>>() };
            let f = unsafe { &mut *frame };
            log.push(phase);
            match phase {
                UPDATE => {
                    f.visible = 1;
                    f.ready = 1;
                    f.update_rate = 100;
                    (log.len() == 1) as i64
                }
                CLOCK => 0,
                WAIT => { log.push(f.timeout as i32); 1 }
                _ => 1,
            }
        }
        let mut log: Vec<i32> = Vec::new();
        unsafe { fluffy_run((&mut log as *mut Vec<i32>).cast(), step, 0, 0) };
        assert_eq!(log, [UPDATE, RENDER, FINISH, CLOCK, WAIT, 5_000_000, ADVANCE, UPDATE]);
    }
}
