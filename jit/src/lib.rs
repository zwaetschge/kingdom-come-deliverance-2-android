//! Clean-room `libkcd2jit.a` entrypoint: on-device x86-64 -> ARM64 Register-Pinned Dynarec
//! with Cranelift ARM64/x86-64 fallback for multi-module Win64 PE images (zero copyrighted game bytes).

pub mod arena;
pub mod arm64_asm;
pub mod arm64_dynarec;
pub mod cache;
pub mod cpu;
pub mod decoder;
pub mod lower;
pub mod lower_ext;
pub mod memory;
pub mod sha256;

use crate::arena::{CodeTable, WxArena, TAG_C_ABI, TAG_EH};
use crate::cache::{DiskCache, FLAG_DYNAREC, FLAG_EH};
use crate::cpu::*;
use crate::decoder::MappedPe;
use core::ffi::{c_char, c_void, CStr};
use std::sync::atomic::{AtomicU64, Ordering};
use std::sync::{Mutex, OnceLock, RwLock};

#[allow(dead_code)]
fn dynarec_disabled() -> bool {
    static OFF: OnceLock<bool> = OnceLock::new();
    *OFF.get_or_init(|| {
        std::env::var("SE64_JIT_NO_DYNAREC")
            .map(|v| v == "1")
            .unwrap_or(false)
    })
}

#[cfg(target_os = "android")]
extern "C" {
    fn __android_log_write(prio: i32, tag: *const c_char, text: *const c_char) -> i32;
}

struct JitEngine {
    images: RwLock<Vec<MappedPe>>,
    nt_table: CodeTable,
    arena: WxArena,
    compile_lock: Mutex<()>,
    cache: RwLock<Option<DiskCache>>,
    cache_dir: RwLock<String>,
    compiled_count: AtomicU64,
    dynarec_count: AtomicU64,
    cranelift_count: AtomicU64,
    cache_loaded_count: AtomicU64,
}

impl JitEngine {
    fn new() -> Self {
        let nt_table = CodeTable::new();
        let arena = WxArena::new();
        #[cfg(target_arch = "aarch64")]
        {
            if lower::aarch64_has_lse() && !dynarec_disabled() {
                arm64_dynarec::init_trampolines(&arena, nt_table.slots_ptr() as u64);
            }
        }
        Self {
            images: RwLock::new(Vec::new()),
            nt_table,
            arena,
            compile_lock: Mutex::new(()),
            cache: RwLock::new(None),
            cache_dir: RwLock::new(String::new()),
            compiled_count: AtomicU64::new(0),
            dynarec_count: AtomicU64::new(0),
            cranelift_count: AtomicU64::new(0),
            cache_loaded_count: AtomicU64::new(0),
        }
    }

    #[inline(always)]
    pub(crate) fn nt_fast_lookup(&self, target: u64) -> Option<(SeNtFn64, usize)> {
        if let Some(hit) = self.nt_table.get_tagged(target) {
            return Some(hit);
        }
        self.find_or_compile(target)
    }

    fn find_or_compile(&self, target: u64) -> Option<(SeNtFn64, usize)> {
        if let Some(hit) = self.nt_table.get_tagged(target) {
            return Some(hit);
        }

        let _guard = self.compile_lock.lock().unwrap();
        if let Some(hit) = self.nt_table.get_tagged(target) {
            return Some(hit);
        }

        let imgs = self.images.read().unwrap();
        let pe = imgs.iter().find(|p| p.contains_code(target))?;
        let has_eh = pe.is_eh_entry(target);

        let decoded = match decoder::decode_function(pe, target, 0) {
            Ok(d) => d,
            Err(e) => {
                eprintln!("[jit] decode_err target=0x{target:x} err={e}");
                return None;
            }
        };

        #[allow(unused_mut)]
        let mut is_dynarec = false;
        #[allow(unused_mut)]
        let mut compiled_opt: Option<lower::CompiledCode> = None;

        #[cfg(target_arch = "aarch64")]
        if lower::aarch64_has_lse()
            && !dynarec_disabled()
            && arm64_dynarec::dynarec_enter_fn().is_some()
        {
            let needs_tso = lower::function_needs_arm_tso(&decoded);
            match arm64_dynarec::try_compile_dynarec(Some(pe), &decoded, needs_tso) {
                Ok(Some(c)) => {
                    is_dynarec = true;
                    compiled_opt = Some(c);
                }
                Ok(None) => {}
                Err(e) => {
                    eprintln!("[jit] dynarec_err target=0x{target:x} err={e}");
                }
            }
        }

        let compiled = match compiled_opt {
            Some(c) => c,
            None => match lower::compile_function(&decoded, 0, true) {
                Ok(c) => c,
                Err(e) => {
                    eprintln!("[jit] compile_err target=0x{target:x} err={e}");
                    return None;
                }
            },
        };

        // Persist unpatched template bytes + relocs + direct_branches to on-device cache before patching.
        if let Ok(cache_guard) = self.cache.read() {
            if let Some(ref dc) = *cache_guard {
                let mut flags = if has_eh { FLAG_EH } else { 0 };
                if is_dynarec {
                    flags |= FLAG_DYNAREC;
                }
                dc.append(target, flags, &compiled);
            }
        }

        let direct_branches = compiled.direct_branches;
        let mut body_patched = compiled.bytes;
        if let Err(e) = lower::patch_relocs(&mut body_patched, &compiled.relocs) {
            eprintln!("[jit] reloc_err target=0x{target:x} err={e}");
            return None;
        }

        // For EH-wrapped Dynarec functions, prepend a 32-byte C-ABI adapter that tail-calls
        // `dynarec_enter(sc, body)` so `w64_jit_eh_call` (`TAG_EH`) executes the body in Dynarec!
        let eh_dyn_hdr = is_dynarec && has_eh;
        #[cfg(target_arch = "aarch64")]
        let body_off = if eh_dyn_hdr {
            arm64_dynarec::EH_DYNAREC_HEADER_LEN
        } else {
            0
        };
        let patched = if eh_dyn_hdr {
            #[cfg(target_arch = "aarch64")]
            {
                let enter_addr = arm64_dynarec::dynarec_enter_fn().unwrap() as usize;
                let hdr = arm64_dynarec::emit_eh_dynarec_header(enter_addr);
                let mut v = Vec::with_capacity(hdr.len() + body_patched.len());
                v.extend_from_slice(&hdr);
                v.extend_from_slice(&body_patched);
                v
            }
            #[cfg(not(target_arch = "aarch64"))]
            {
                body_patched
            }
        } else {
            body_patched
        };

        // Concurrent-safe W^X emit: never toggles PROT_EXEC off any page with live code,
        // and patches direct ARM64 `BL`/`B` branches to already-compiled Dynarec callees before sealing RX!
        let ptr = match self.arena.emit_live_with_patch(&patched, |host_base, buf| {
            #[cfg(target_arch = "aarch64")]
            if is_dynarec && !direct_branches.is_empty() {
                for &(off, tva, is_tail) in &direct_branches {
                    if let Some((callee_fn, 0)) = self.nt_table.get_tagged(tva) {
                        let patch_off = body_off + (off as usize);
                        lower::patch_arm64_direct_branch(
                            buf,
                            patch_off,
                            host_base + patch_off,
                            callee_fn as usize,
                            is_tail,
                        );
                    }
                }
            }
            #[cfg(not(target_arch = "aarch64"))]
            {
                let _ = (host_base, buf, &direct_branches);
            }
        }) {
            Ok(p) => p,
            Err(e) => {
                eprintln!("[jit] arena_err target=0x{target:x} err={e}");
                return None;
            }
        };

        let func: SeNtFn64 = unsafe { core::mem::transmute(ptr) };
        let tags = if has_eh {
            TAG_EH
        } else if is_dynarec {
            0
        } else {
            TAG_C_ABI
        };
        self.nt_table.insert_tagged(target, func, tags);
        let dc = if is_dynarec {
            self.dynarec_count.fetch_add(1, Ordering::Relaxed) + 1
        } else {
            self.dynarec_count.load(Ordering::Relaxed)
        };
        let cc = if !is_dynarec {
            self.cranelift_count.fetch_add(1, Ordering::Relaxed) + 1
        } else {
            self.cranelift_count.load(Ordering::Relaxed)
        };
        let n = self.compiled_count.fetch_add(1, Ordering::Relaxed) + 1;
        if n <= 8 || (n & (n - 1)) == 0 {
            let msg = format!(
                "[jit] compiled count={n} dynarec={dc} cranelift={cc} target=0x{target:x} insns={} bytes={} eh={} fb=[{}]",
                decoded.instructions.len(),
                patched.len(),
                has_eh as u8,
                arm64_dynarec::format_top_fallbacks()
            );
            eprintln!("{msg}");
            #[cfg(target_os = "android")]
            unsafe {
                let tag = b"KCD2JIT\0".as_ptr() as *const c_char;
                if let Ok(cmsg) = std::ffi::CString::new(msg.as_str()) {
                    __android_log_write(4 /* ANDROID_LOG_INFO */, tag, cmsg.as_ptr());
                }
            }
        }
        Some((func, tags))
    }
}

static ENGINE: OnceLock<JitEngine> = OnceLock::new();
static CODE_MIN_VA: AtomicU64 = AtomicU64::new(u64::MAX);
static CODE_MAX_VA: AtomicU64 = AtomicU64::new(0);

fn record_code_bounds(lo: u64, hi: u64) {
    let mut cur = CODE_MIN_VA.load(Ordering::Relaxed);
    while lo < cur {
        match CODE_MIN_VA.compare_exchange_weak(cur, lo, Ordering::Release, Ordering::Relaxed) {
            Ok(_) => break,
            Err(v) => cur = v,
        }
    }
    let mut cur_hi = CODE_MAX_VA.load(Ordering::Relaxed);
    while hi > cur_hi {
        match CODE_MAX_VA.compare_exchange_weak(cur_hi, hi, Ordering::Release, Ordering::Relaxed) {
            Ok(_) => break,
            Err(v) => cur_hi = v,
        }
    }
}

#[inline(always)]
pub(crate) fn is_guest_code_va(va: u64) -> bool {
    let lo = CODE_MIN_VA.load(Ordering::Acquire);
    let hi = CODE_MAX_VA.load(Ordering::Acquire);
    va >= lo && va < hi
}

fn engine() -> &'static JitEngine {
    ENGINE.get_or_init(JitEngine::new)
}

#[inline(always)]
pub(crate) fn nt_fast_lookup_global(entry: u64) -> Option<(SeNtFn64, usize)> {
    engine().nt_fast_lookup(entry)
}

#[inline(always)]
pub(crate) fn nt_table_hit_global(entry: u64) -> Option<(SeNtFn64, usize)> {
    engine().nt_table.get_tagged(entry)
}

#[inline(always)]
pub(crate) fn code_table_slots_ptr() -> u64 {
    engine().nt_table.slots_ptr() as u64
}

fn hash_pe_text(pe_slice: &[u8]) -> String {
    let mut hash_slice = pe_slice;
    if pe_slice.len() >= 0x40 {
        let pe_off =
            u32::from_le_bytes([pe_slice[0x3c], pe_slice[0x3d], pe_slice[0x3e], pe_slice[0x3f]])
                as usize;
        if pe_off + 24 <= pe_slice.len() {
            let nsecs = u16::from_le_bytes([pe_slice[pe_off + 6], pe_slice[pe_off + 7]]) as usize;
            let opt_sz =
                u16::from_le_bytes([pe_slice[pe_off + 20], pe_slice[pe_off + 21]]) as usize;
            let sec_base = pe_off + 24 + opt_sz;
            for i in 0..nsecs {
                let so = sec_base + i * 40;
                if so + 40 > pe_slice.len() {
                    break;
                }
                let ch = u32::from_le_bytes([
                    pe_slice[so + 36],
                    pe_slice[so + 37],
                    pe_slice[so + 38],
                    pe_slice[so + 39],
                ]);
                if (ch & 0x2000_0000) != 0 {
                    let vs = u32::from_le_bytes([
                        pe_slice[so + 8],
                        pe_slice[so + 9],
                        pe_slice[so + 10],
                        pe_slice[so + 11],
                    ]) as usize;
                    let va = u32::from_le_bytes([
                        pe_slice[so + 12],
                        pe_slice[so + 13],
                        pe_slice[so + 14],
                        pe_slice[so + 15],
                    ]) as usize;
                    let end = va.saturating_add(vs).min(pe_slice.len());
                    if end > va {
                        hash_slice = &pe_slice[va..end];
                        break;
                    }
                }
            }
        }
    }
    sha256::sha256_hex_prefix(hash_slice, 8)
}

// ============================================================================
// Clean-room C ABI (`runtime/src/w64_jit.c`)
// ============================================================================

#[no_mangle]
pub unsafe extern "C" fn w64_jit_lookup_host_pc(host_pc: usize, off_out: *mut usize) -> u64 {
    if let Some(eng) = ENGINE.get() {
        let (va, off) = eng.nt_table.lookup_host_pc(host_pc);
        if !off_out.is_null() {
            *off_out = off;
        }
        return va;
    }
    0
}

#[no_mangle]
pub unsafe extern "C" fn w64_jit_set_eh_hook(eh_call_fn: *mut c_void) {
    memory::EH_CALL_HOOK.store(eh_call_fn, Ordering::Release);
}

#[no_mangle]
pub unsafe extern "C" fn w64_jit_init(
    image_base: u64,
    image_bytes: *const u8,
    image_size: usize,
    cache_dir: *const c_char,
) -> i32 {
    if image_bytes.is_null() || image_size == 0 {
        return -1;
    }
    let eng = engine();
    let pe = MappedPe::from_memory(image_base, image_bytes, image_size);
    let pe_slice = core::slice::from_raw_parts(image_bytes, image_size);
    let pe_sha16 = hash_pe_text(pe_slice);

    eng.nt_table.clear();
    CODE_MIN_VA.store(pe.code_lo, Ordering::Release);
    CODE_MAX_VA.store(pe.code_hi, Ordering::Release);

    let cache_dir_str = if !cache_dir.is_null() {
        CStr::from_ptr(cache_dir).to_str().unwrap_or("")
    } else {
        ""
    };
    let (dc, loaded) = DiskCache::open_and_load(
        cache_dir_str,
        &pe_sha16,
        image_size as u64,
        &eng.arena,
        &eng.nt_table,
    );
    eng.cache_loaded_count.store(loaded as u64, Ordering::Relaxed);
    *eng.cache.write().unwrap() = dc;
    *eng.cache_dir.write().unwrap() = cache_dir_str.to_string();

    eprintln!(
        "[jit] init base=0x{:x} size=0x{:x} code=0x{:x}..0x{:x} pdata={} eh={} cached={} sha16={} dynarec={}",
        pe.base,
        pe.size,
        pe.code_lo,
        pe.code_hi,
        pe.pdata.len(),
        pe.eh_funcs.len(),
        loaded,
        pe_sha16,
        (cfg!(target_arch = "aarch64") && lower::aarch64_has_lse() && !dynarec_disabled()) as u8
    );
    let mut imgs = eng.images.write().unwrap();
    imgs.clear();
    imgs.push(pe);
    0
}

#[no_mangle]
pub unsafe extern "C" fn w64_jit_add_image(
    image_base: u64,
    image_bytes: *const u8,
    image_size: usize,
) -> i32 {
    if image_bytes.is_null() || image_size == 0 {
        return -1;
    }
    let eng = engine();
    let pe = MappedPe::from_memory(image_base, image_bytes, image_size);
    record_code_bounds(pe.code_lo, pe.code_hi);
    let pe_slice = core::slice::from_raw_parts(image_bytes, image_size);
    let dll_sha16 = hash_pe_text(pe_slice);
    let cdir = eng.cache_dir.read().unwrap().clone();
    let aot_n = cache::try_load_aot_for_image(
        &cdir,
        &dll_sha16,
        image_size as u64,
        &eng.arena,
        &eng.nt_table,
    );
    if aot_n > 0 {
        eng.cache_loaded_count.fetch_add(aot_n as u64, Ordering::Relaxed);
    }
    eprintln!(
        "[jit] add_image base=0x{:x} size=0x{:x} code=0x{:x}..0x{:x} pdata={} eh={} sha16={} aot_loaded={}",
        pe.base,
        pe.size,
        pe.code_lo,
        pe.code_hi,
        pe.pdata.len(),
        pe.eh_funcs.len(),
        dll_sha16,
        aot_n
    );
    eng.images.write().unwrap().push(pe);
    0
}

#[no_mangle]
pub unsafe extern "C" fn w64_jit_call(c: *mut SeCpu, mut target: u64) -> i32 {
    if c.is_null() {
        return SE_TARGET;
    }
    let eng = engine();
    loop {
        let Some((func, tags)) = eng.nt_fast_lookup(target) else {
            if let Some(disp) = (*c).dispatch {
                return disp(c, target);
            }
            (*c).rip = target;
            (*c).error = SE_TARGET;
            return SE_TARGET;
        };
        let rc = memory::invoke_jit(c, target, func, tags);
        if rc == SE_TAIL_PENDING && (*c).error == SE_OK {
            target = (*c).rip;
            continue;
        }
        return rc;
    }
}

/// Direct continuation entry (skips EH push since caller's landing pad is already active).
#[no_mangle]
pub unsafe extern "C" fn w64_jit_call_raw(c: *mut SeCpu, mut target: u64) -> i32 {
    if c.is_null() {
        return SE_TARGET;
    }
    let eng = engine();
    let Some((func, tags)) = eng.nt_fast_lookup(target) else {
        (*c).rip = target;
        (*c).error = SE_TARGET;
        return SE_TARGET;
    };
    let raw_tags = if tags == TAG_EH { TAG_C_ABI } else { tags };
    let mut rc = memory::invoke_jit(c, target, func, raw_tags);
    while rc == SE_TAIL_PENDING && (*c).error == SE_OK {
        target = (*c).rip;
        let Some((f2, tags2)) = eng.nt_fast_lookup(target) else {
            if let Some(disp) = (*c).dispatch {
                return disp(c, target);
            }
            (*c).rip = target;
            (*c).error = SE_TARGET;
            return SE_TARGET;
        };
        rc = memory::invoke_jit(c, target, f2, tags2);
    }
    rc
}

#[no_mangle]
pub unsafe extern "C" fn w64_jit_register_fast_win64(
    guest_va: u64,
    host_fn: usize,
    with_stack_args: i32,
) -> i32 {
    if guest_va == 0 || host_fn == 0 {
        return 0;
    }
    #[cfg(target_arch = "aarch64")]
    {
        if arm64_dynarec::dynarec_enter_fn().is_none() || dynarec_disabled() {
            return 0;
        }
        let eng = engine();
        if eng.nt_table.get_tagged(guest_va).is_some() {
            return 1;
        }
        let _guard = eng.compile_lock.lock().unwrap();
        if eng.nt_table.get_tagged(guest_va).is_some() {
            return 1;
        }
        let Ok(stub) = arm64_dynarec::emit_fast_win64_wrapper(host_fn, with_stack_args != 0) else {
            return 0;
        };
        let Ok(ptr) = eng.arena.emit_live_with_patch(&stub, |_, _| {}) else {
            return 0;
        };
        let func: SeNtFn64 = core::mem::transmute(ptr);
        eng.nt_table.insert_tagged(guest_va, func, 0);
        return 1;
    }
    #[cfg(not(target_arch = "aarch64"))]
    {
        let _ = (guest_va, host_fn, with_stack_args);
        0
    }
}

#[no_mangle]
pub extern "C" fn w64_jit_stats(compiled_out: *mut u64, cached_out: *mut u64) {
    let eng = engine();
    if !compiled_out.is_null() {
        unsafe {
            *compiled_out = eng.compiled_count.load(Ordering::Relaxed);
        }
    }
    if !cached_out.is_null() {
        unsafe {
            *cached_out = eng.cache_loaded_count.load(Ordering::Relaxed);
        }
    }
}
