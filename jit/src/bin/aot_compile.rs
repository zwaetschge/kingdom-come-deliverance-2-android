//! Clean-room parallel ARM64 AOT cross-compiler for Kingdom Come: Deliverance II (`WHGame.dll`).
//!
//! Maps the user's legally owned Win64 PE32+ `WHGame.dll` at its exact runtime base (`0x180000000`),
//! harvests all `.pdata` functions, compiles them in parallel across host CPU cores into an
//! ASLR-safe relocatable `aarch64-linux-android` code bundle
//! (`kcd2jit-v1-aarch64-aot-c<caps>-t<tso>-<sha16>.bin`) streamed directly to disk (< 2 GB RAM),
//! and pairs seamlessly with the embedded `kcd2jit-v1` Cranelift Lazy-JIT fallback.

use kcd2jit::arm64_dynarec;
use kcd2jit::cache::{AotBundleWriter, CACHE_VERSION, FLAG_DYNAREC, FLAG_EH};
use kcd2jit::decoder::{decode_function, MappedPe};
use kcd2jit::lower::{
    aarch64_android_isa_with_caps, compile_function_for_isa_with_tso, function_needs_arm_tso,
    CompiledCode,
};
use kcd2jit::sha256::sha256_hex_prefix;
use std::collections::{BTreeMap, BTreeSet};
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicUsize, Ordering};
use std::sync::Mutex;
use std::time::Instant;

const KCD2_DLL_BASE: u64 = 0x18000_0000;

fn rd16(b: &[u8], off: usize) -> u16 {
    u16::from_le_bytes(b[off..off + 2].try_into().unwrap())
}
fn rd32(b: &[u8], off: usize) -> u32 {
    u32::from_le_bytes(b[off..off + 4].try_into().unwrap())
}
fn rd64(b: &[u8], off: usize) -> u64 {
    u64::from_le_bytes(b[off..off + 8].try_into().unwrap())
}
fn wr32(b: &mut [u8], off: usize, v: u32) {
    b[off..off + 4].copy_from_slice(&v.to_le_bytes());
}
fn wr64(b: &mut [u8], off: usize, v: u64) {
    b[off..off + 8].copy_from_slice(&v.to_le_bytes());
}

fn find_file_case_insensitive(dir: &Path, name: &str) -> Option<PathBuf> {
    let exact = dir.join(name);
    if exact.is_file() {
        return Some(exact);
    }
    let want = name.to_ascii_lowercase();
    if let Ok(rd) = std::fs::read_dir(dir) {
        for ent in rd.flatten() {
            if let Some(s) = ent.file_name().to_str() {
                if s.to_ascii_lowercase() == want && ent.path().is_file() {
                    return Some(ent.path());
                }
            }
        }
    }
    None
}

/// Map a Win64 PE32+ image identically to `runtime/src/modules.c::map_module()` and compute
/// the exact `.text` SHA-256 prefix matching `w64_jit_init()`.
fn map_pe64(path: &Path, target_base: u64) -> Result<(Vec<u8>, String, u64), String> {
    let raw = std::fs::read(path)
        .map_err(|e| format!("failed to read {}: {e}", path.display()))?;
    if raw.len() < 0x100 || &raw[0..2] != b"MZ" {
        return Err(format!("{} is not a PE image", path.display()));
    }
    let pe_off = rd32(&raw, 0x3C) as usize;
    if pe_off + 24 > raw.len() || &raw[pe_off..pe_off + 4] != b"PE\0\0" {
        return Err(format!("{} has invalid PE header", path.display()));
    }
    let nsec = rd16(&raw, pe_off + 6) as usize;
    let opt_sz = rd16(&raw, pe_off + 20) as usize;
    let opt = pe_off + 24;
    if opt + opt_sz > raw.len() || rd16(&raw, opt) != 0x020B {
        return Err(format!("{} is not a PE32+ (x86-64) image", path.display()));
    }
    let entry_rva = rd32(&raw, opt + 16) as u64;
    let linked_base = rd64(&raw, opt + 24);
    let img_sz = rd32(&raw, opt + 56) as usize;
    let hdr_sz = rd32(&raw, opt + 60) as usize;

    let mut img = vec![0u8; img_sz];
    let hc = hdr_sz.min(raw.len()).min(img_sz);
    img[..hc].copy_from_slice(&raw[..hc]);

    let sec_off = opt + opt_sz;
    let mut hash_slice_range: Option<(usize, usize)> = None;
    for i in 0..nsec {
        let s = sec_off + i * 40;
        if s + 40 > raw.len() {
            break;
        }
        let vsz = rd32(&raw, s + 8) as usize;
        let va = rd32(&raw, s + 12) as usize;
        let rsz = rd32(&raw, s + 16) as usize;
        let roff = rd32(&raw, s + 20) as usize;
        let ch = rd32(&raw, s + 36);
        let n = if vsz == 0 || rsz < vsz { rsz } else { vsz }
            .min(raw.len().saturating_sub(roff))
            .min(img_sz.saturating_sub(va));
        if roff != 0 && n > 0 {
            img[va..va + n].copy_from_slice(&raw[roff..roff + n]);
        }
        if hash_slice_range.is_none() && (ch & 0x2000_0000) != 0 {
            let end = va.saturating_add(vsz).min(img_sz);
            if end > va {
                hash_slice_range = Some((va, end));
            }
        }
    }

    // Apply base relocations if target_base != linked_base.
    let delta = target_base.wrapping_sub(linked_base);
    if delta != 0 && opt + 112 + 5 * 8 + 8 <= opt + opt_sz {
        let rrva = rd32(&img, opt + 112 + 5 * 8) as usize;
        let rsz = rd32(&img, opt + 112 + 5 * 8 + 4) as usize;
        if rrva != 0 && rrva + rsz <= img.len() {
            let mut p = rrva;
            let end = rrva + rsz;
            while p + 8 <= end {
                let page = rd32(&img, p) as usize;
                let bsz = rd32(&img, p + 4) as usize;
                if bsz < 8 || p + bsz > end {
                    break;
                }
                let mut k = 8;
                while k + 2 <= bsz {
                    let e = rd16(&img, p + k);
                    let typ = e >> 12;
                    let a = page + (e & 0xFFF) as usize;
                    if typ == 10 && a + 8 <= img.len() {
                        let v = rd64(&img, a).wrapping_add(delta);
                        wr64(&mut img, a, v);
                    } else if typ == 3 && a + 4 <= img.len() {
                        let v = rd32(&img, a).wrapping_add(delta as u32);
                        wr32(&mut img, a, v);
                    }
                    k += 2;
                }
                p += bsz;
            }
            wr64(&mut img, opt + 24, target_base);
        }
    }

    // Transparent SteamStub 3.1 OEP detection (matches runtime/src/modules.c:125-145).
    let mut entry_va = if entry_rva != 0 { target_base + entry_rva } else { 0 };
    if entry_rva >= 0xF0 && (entry_rva as usize) < img.len() {
        let off0 = (entry_rva - 0xF0) as usize;
        let w0 = rd32(&img, off0);
        let mut key = w0 ^ 0xC0DE_C0DF;
        let mut hdr = [0u8; 0xF0];
        for off in (0..0xF0).step_by(4) {
            let c = rd32(&img, off0 + off);
            let d = c ^ key;
            hdr[off..off + 4].copy_from_slice(&d.to_le_bytes());
            key = c;
        }
        if rd32(&hdr, 0) == 0xC0DE_C0DF && rd32(&hdr, 4) == 0xC0DE_C0DF {
            let oep_rva = rd32(&hdr, 0x20) as u64;
            if oep_rva != 0 && (oep_rva as usize) < img.len() {
                entry_va = target_base + oep_rva;
            }
        }
    }

    let hash_slice = match hash_slice_range {
        Some((s, e)) => &img[s..e],
        None => &img[..],
    };
    let pe_sha16 = sha256_hex_prefix(hash_slice, 8);
    Ok((img, pe_sha16, entry_va))
}

fn main() {
    let args: Vec<String> = std::env::args().collect();
    if args.len() < 3 {
        eprintln!(
            "Usage: {} <KCD2_dir_or_WHGame.dll> <out_dir_or_--> [--jobs N] [--caps 0..7] [--tso 0..3] [--limit N] [--sweep] [--base 0x...]",
            args[0]
        );
        std::process::exit(2);
    }
    let input = PathBuf::from(&args[1]);
    let out_dir = PathBuf::from(&args[2]);

    let mut jobs = std::thread::available_parallelism()
        .map(|n| n.get())
        .unwrap_or(4);
    let mut caps: u32 = 0;
    let mut tso: u32 = 1;
    let mut limit: Option<usize> = None;
    let mut sweep_only = false;
    let mut base_override: Option<u64> = None;

    let mut i = 3;
    while i < args.len() {
        match args[i].as_str() {
            "--jobs" if i + 1 < args.len() => {
                jobs = args[i + 1].parse().unwrap_or(jobs).max(1);
                i += 2;
            }
            "--caps" if i + 1 < args.len() => {
                caps = args[i + 1].parse::<u32>().unwrap_or(0) & 7;
                i += 2;
            }
            "--tso" if i + 1 < args.len() => {
                tso = args[i + 1].parse::<u32>().unwrap_or(3).min(3);
                i += 2;
            }
            "--limit" if i + 1 < args.len() => {
                limit = args[i + 1].parse().ok();
                i += 2;
            }
            "--sweep" => {
                sweep_only = true;
                i += 1;
            }
            "--base" if i + 1 < args.len() => {
                let s = args[i + 1].trim_start_matches("0x").trim_start_matches("0X");
                base_override = u64::from_str_radix(s, 16).ok();
                i += 2;
            }
            other => {
                eprintln!("Unknown argument: {other}");
                std::process::exit(2);
            }
        }
    }

    let exe_path = if input.is_dir() {
        let sub = input.join("Bin").join("Win64MasterMasterSteamPGO");
        find_file_case_insensitive(&sub, "WHGame.dll")
            .or_else(|| find_file_case_insensitive(&input, "WHGame.dll"))
            .unwrap_or_else(|| {
                eprintln!("[kcd2-aot] ERROR: WHGame.dll not found in {}", input.display());
                std::process::exit(1);
            })
    } else if input.is_file() {
        input
    } else {
        eprintln!("[kcd2-aot] ERROR: path does not exist: {}", input.display());
        std::process::exit(1);
    };

    let target_base = base_override.unwrap_or_else(|| {
        let nm = exe_path.file_name().and_then(|s| s.to_str()).unwrap_or("").to_ascii_lowercase();
        if nm.ends_with(".exe") { 0x14000_0000 } else { KCD2_DLL_BASE }
    });

    let t0 = Instant::now();
    let (img, pe_sha16, entry_va) = map_pe64(&exe_path, target_base).unwrap_or_else(|e| {
        eprintln!("[kcd2-aot] ERROR: {e}");
        std::process::exit(1);
    });
    let pe_size = img.len() as u64;
    let pe = unsafe { MappedPe::from_memory(target_base, img.as_ptr(), img.len()) };

    let mut target_set: BTreeSet<u64> = BTreeSet::new();
    for &(lo, _) in &pe.pdata {
        if pe.contains_code(lo) {
            target_set.insert(lo);
        }
    }
    if entry_va != 0 && pe.contains_code(entry_va) {
        target_set.insert(entry_va);
    }
    let mut targets: Vec<u64> = target_set.into_iter().collect();
    if let Some(lim) = limit {
        targets.truncate(lim);
    }
    let total = targets.len();
    eprintln!(
        "[kcd2-aot] mapped {} base=0x{:x} size=0x{:x} code=0x{:x}..0x{:x} pdata={} eh={} sha16={} caps={} tso={} targets={} jobs={} sweep={}",
        exe_path.display(),
        pe.base,
        pe.size,
        pe.code_lo,
        pe.code_hi,
        pe.pdata.len(),
        pe.eh_funcs.len(),
        pe_sha16,
        caps,
        tso,
        total,
        jobs,
        sweep_only
    );

    let out_file = out_dir.join(format!(
        "kcd2jit-v{CACHE_VERSION}-aarch64-aot-c{caps}-t{tso}-{pe_sha16}.bin"
    ));
    let writer: Option<Mutex<AotBundleWriter>> = if sweep_only {
        None
    } else {
        Some(Mutex::new(AotBundleWriter::create(&out_file, pe_size).unwrap_or_else(|e| {
            eprintln!("[kcd2-aot] ERROR creating {}: {e}", out_file.display());
            std::process::exit(1);
        })))
    };

    let isa_arc = aarch64_android_isa_with_caps(caps);
    let isa = isa_arc.as_ref();
    let next_idx = AtomicUsize::new(0);
    let ok_count = AtomicUsize::new(0);
    let dyn_count = AtomicUsize::new(0);
    let skip_count = AtomicUsize::new(0);
    let err_hist: Mutex<BTreeMap<String, usize>> = Mutex::new(BTreeMap::new());

    std::thread::scope(|s| {
        for _ in 0..jobs {
            s.spawn(|| {
                let mut local: Vec<(u64, u32, CompiledCode)> = Vec::with_capacity(512);
                let mut local_errs: BTreeMap<String, usize> = BTreeMap::new();
                let flush_local = |local: &mut Vec<(u64, u32, CompiledCode)>| {
                    if local.is_empty() {
                        return;
                    }
                    if let Some(ref wm) = writer {
                        let mut w = wm.lock().unwrap();
                        for (va, flags, code) in local.drain(..) {
                            if let Err(e) = w.write_record(va, flags, &code) {
                                eprintln!("[kcd2-aot] ERROR writing record 0x{va:x}: {e}");
                                std::process::exit(1);
                            }
                        }
                    } else {
                        local.clear();
                    }
                };
                loop {
                    let start = next_idx.fetch_add(128, Ordering::Relaxed);
                    if start >= total {
                        break;
                    }
                    let end = (start + 128).min(total);
                    for &va in &targets[start..end] {
                        let decoded = match decode_function(&pe, va, 0) {
                            Ok(d) => d,
                            Err(e) => {
                                skip_count.fetch_add(1, Ordering::Relaxed);
                                *local_errs.entry(format!("decode: {e}")).or_insert(0) += 1;
                                continue;
                            }
                        };
                        let is_eh = pe.is_eh_entry(va);
                        let dynarec_res = if (caps & 1) != 0 {
                            let needs_tso = if tso == 0 {
                                false
                            } else if tso >= 3 {
                                true
                            } else {
                                function_needs_arm_tso(&decoded)
                            };
                            arm64_dynarec::try_compile_dynarec(Some(&pe), &decoded, needs_tso)
                                .ok()
                                .flatten()
                        } else {
                            None
                        };
                        let res = match dynarec_res {
                            Some(code) => Ok((code, FLAG_DYNAREC | if is_eh { FLAG_EH } else { 0 })),
                            None => compile_function_for_isa_with_tso(&decoded, 0, true, isa, tso)
                                .map(|code| (code, if is_eh { FLAG_EH } else { 0 })),
                        };
                        match res {
                            Ok((code, flags)) => {
                                if (flags & FLAG_DYNAREC) != 0 {
                                    dyn_count.fetch_add(1, Ordering::Relaxed);
                                }
                                if !sweep_only {
                                    local.push((va, flags, code));
                                }
                                let done = ok_count.fetch_add(1, Ordering::Relaxed) + 1;
                                if done % 25_000 == 0 {
                                    eprintln!(
                                        "[kcd2-aot] progress: {done}/{total} ({:.1}%) in {:.1}s",
                                        (done as f64) * 100.0 / (total as f64),
                                        t0.elapsed().as_secs_f64()
                                    );
                                }
                            }
                            Err(e) => {
                                skip_count.fetch_add(1, Ordering::Relaxed);
                                let key = e.split(" at 0x").next().unwrap_or(&e).to_string();
                                *local_errs.entry(key).or_insert(0) += 1;
                            }
                        }
                    }
                    if local.len() >= 512 {
                        flush_local(&mut local);
                    }
                }
                flush_local(&mut local);
                if !local_errs.is_empty() {
                    let mut g = err_hist.lock().unwrap();
                    for (k, v) in local_errs {
                        *g.entry(k).or_insert(0) += v;
                    }
                }
            });
        }
    });

    if let Some(wm) = writer {
        let (written_recs, bytes) = wm
            .into_inner()
            .unwrap()
            .finish()
            .unwrap_or_else(|e| {
                eprintln!("[kcd2-aot] ERROR finalizing {}: {e}", out_file.display());
                std::process::exit(1);
            });
        eprintln!(
            "[kcd2-aot] DONE: compiled={} skipped={} (Lazy-JIT fallback) size={:.2} MiB time={:.1}s -> {}",
            written_recs,
            skip_count.load(Ordering::Relaxed),
            (bytes as f64) / (1024.0 * 1024.0),
            t0.elapsed().as_secs_f64(),
            out_file.display()
        );
    } else {
        eprintln!(
            "[kcd2-aot] SWEEP DONE: compiled={} dynarec={} ({:.1}%) skipped={} total={} time={:.1}s fb=[{}]",
            ok_count.load(Ordering::Relaxed),
            dyn_count.load(Ordering::Relaxed),
            (dyn_count.load(Ordering::Relaxed) as f64) * 100.0 / (ok_count.load(Ordering::Relaxed).max(1) as f64),
            skip_count.load(Ordering::Relaxed),
            total,
            t0.elapsed().as_secs_f64(),
            arm64_dynarec::format_top_fallbacks()
        );
    }
    let errs = err_hist.into_inner().unwrap();
    if !errs.is_empty() {
        let mut sorted: Vec<(usize, String)> = errs.into_iter().map(|(k, v)| (v, k)).collect();
        sorted.sort_by(|a, b| b.0.cmp(&a.0));
        eprintln!("[kcd2-aot] Top compile/decode errors ({} distinct):", sorted.len());
        for (cnt, msg) in sorted.into_iter().take(40) {
            eprintln!("  {cnt:6}  {msg}");
        }
    }
}
