//! Persistent ASLR-safe on-device relocatable JIT/Dynarec code cache (`<userdir>/jit_cache/`).
//!
//! Format (`v2` / `REC2`): append-only binary log
//! `<cache_dir>/kcd2jit-v2-<arch>-c<caps>-t<tso>-<pe_sha16>.bin`.
//! Each record stores unpatched relocatable machine code + Cranelift `(offset, helper_id)` table
//! + ARM64 Dynarec direct call/tail-jump `(offset|is_tail, target_va)` sites.
//! On warm reload (and for optional Self-Build AOT bundles), `load_bundles` packs ALL cached
//! functions VA-sorted 16-byte aligned into a single contiguous `RW` slab, patches Cranelift
//! helper relocs AND chains ~99% of all Dynarec direct CALL/JMP sites into single-instruction
//! hardware `BL`/`B` branches, and seals the slab `PROT_READ | PROT_EXEC` once (100% W^X safe).

use crate::arena::{CodeTable, WxArena, TAG_C_ABI, TAG_EH};
use crate::cpu::SeNtFn64;
#[cfg(target_arch = "aarch64")]
use crate::lower::patch_arm64_direct_branch;
use crate::lower::{arm_tso_mode, host_arm64_caps, patch_relocs, CompiledCode};
use crate::memory::HELPER_COUNT;
use std::collections::HashMap;
use std::fs::{self, File, OpenOptions};
use std::io::{BufWriter, Seek, SeekFrom, Write};
use std::os::unix::io::AsRawFd;
use std::path::{Path, PathBuf};
use std::sync::Mutex;

pub const CACHE_MAGIC: &[u8; 8] = b"KCD2JT01";
pub const CACHE_VERSION: u32 = 6;
pub const RECORD_MAGIC: u32 = 0x5245_4332; // "REC2"

pub const FLAG_EH: u32 = 4;
pub const FLAG_DYNAREC: u32 = 8;

#[cfg(target_os = "android")]
extern "C" {
    fn __android_log_write(
        prio: i32,
        tag: *const core::ffi::c_char,
        text: *const core::ffi::c_char,
    ) -> i32;
}

struct MmapReadOnly {
    ptr: *mut u8,
    len: usize,
}

impl MmapReadOnly {
    fn map_file(f: &File) -> Option<Self> {
        let len = f.metadata().ok()?.len() as usize;
        if len == 0 {
            return None;
        }
        let ptr = unsafe {
            libc::mmap(
                core::ptr::null_mut(),
                len,
                libc::PROT_READ,
                libc::MAP_PRIVATE,
                f.as_raw_fd(),
                0,
            )
        };
        if ptr == libc::MAP_FAILED {
            return None;
        }
        unsafe {
            libc::madvise(ptr, len, libc::MADV_SEQUENTIAL);
        }
        Some(Self {
            ptr: ptr as *mut u8,
            len,
        })
    }

    fn as_slice(&self) -> &[u8] {
        unsafe { core::slice::from_raw_parts(self.ptr, self.len) }
    }
}

impl Drop for MmapReadOnly {
    fn drop(&mut self) {
        if !self.ptr.is_null() && self.len > 0 {
            unsafe {
                libc::madvise(self.ptr as *mut _, self.len, libc::MADV_DONTNEED);
                libc::munmap(self.ptr as *mut _, self.len);
            }
        }
    }
}

pub fn write_header(w: &mut impl Write, pe_size: u64) -> std::io::Result<()> {
    let mut hdr = [0u8; 24];
    hdr[0..8].copy_from_slice(CACHE_MAGIC);
    hdr[8..12].copy_from_slice(&CACHE_VERSION.to_le_bytes());
    hdr[12..16].copy_from_slice(&(HELPER_COUNT as u32).to_le_bytes());
    hdr[16..24].copy_from_slice(&pe_size.to_le_bytes());
    w.write_all(&hdr)
}

pub fn write_record(
    w: &mut impl Write,
    va: u64,
    flags: u32,
    unpatched: &CompiledCode,
) -> std::io::Result<u64> {
    let cap = 28
        + unpatched.relocs.len() * 8
        + unpatched.direct_branches.len() * 12
        + unpatched.bytes.len();
    let mut buf = Vec::with_capacity(cap);
    buf.extend_from_slice(&RECORD_MAGIC.to_le_bytes());
    buf.extend_from_slice(&va.to_le_bytes());
    buf.extend_from_slice(&flags.to_le_bytes());
    buf.extend_from_slice(&(unpatched.bytes.len() as u32).to_le_bytes());
    buf.extend_from_slice(&(unpatched.relocs.len() as u32).to_le_bytes());
    buf.extend_from_slice(&(unpatched.direct_branches.len() as u32).to_le_bytes());
    for &(off, id) in &unpatched.relocs {
        buf.extend_from_slice(&off.to_le_bytes());
        buf.extend_from_slice(&id.to_le_bytes());
        buf.extend_from_slice(&0u16.to_le_bytes());
    }
    for &(off, target_va, is_tail) in &unpatched.direct_branches {
        let off_kind = (off & 0x7FFF_FFFF) | if is_tail { 0x8000_0000 } else { 0 };
        buf.extend_from_slice(&off_kind.to_le_bytes());
        buf.extend_from_slice(&target_va.to_le_bytes());
    }
    buf.extend_from_slice(&unpatched.bytes);
    w.write_all(&buf)?;
    Ok(buf.len() as u64)
}

/// Streaming writer for large ASLR-safe relocatable ARM64 AOT bundles.
pub struct AotBundleWriter {
    tmp_path: PathBuf,
    final_path: PathBuf,
    writer: BufWriter<File>,
    total_bytes: u64,
    record_count: usize,
}

impl AotBundleWriter {
    pub fn create(out_path: &Path, pe_size: u64) -> std::io::Result<Self> {
        if let Some(parent) = out_path.parent() {
            fs::create_dir_all(parent)?;
        }
        let tmp_path = out_path.with_extension("bin.tmp");
        let file = File::create(&tmp_path)?;
        let mut writer = BufWriter::with_capacity(4 * 1024 * 1024, file);
        write_header(&mut writer, pe_size)?;
        Ok(Self {
            tmp_path,
            final_path: out_path.to_path_buf(),
            writer,
            total_bytes: 24,
            record_count: 0,
        })
    }

    pub fn write_record(&mut self, va: u64, flags: u32, compiled: &CompiledCode) -> std::io::Result<()> {
        let n = write_record(&mut self.writer, va, flags, compiled)?;
        self.total_bytes += n;
        self.record_count += 1;
        Ok(())
    }

    pub fn finish(mut self) -> std::io::Result<(usize, u64)> {
        self.writer.flush()?;
        drop(self.writer);
        fs::rename(&self.tmp_path, &self.final_path)?;
        Ok((self.record_count, self.total_bytes))
    }
}

pub fn write_aot_bundle(
    out_path: &Path,
    pe_size: u64,
    records: &[(u64, u32, CompiledCode)],
) -> std::io::Result<u64> {
    let mut w = AotBundleWriter::create(out_path, pe_size)?;
    for (va, flags, compiled) in records {
        w.write_record(*va, *flags, compiled)?;
    }
    let (_, bytes) = w.finish()?;
    Ok(bytes)
}

#[allow(dead_code)]
struct ParsedRec {
    src_idx: usize,
    va: u64,
    flags: u32,
    relocs_off: usize,
    reloc_count: usize,
    branches_off: usize,
    branch_count: usize,
    code_off: usize,
    code_len: usize,
    slab_off: usize,
}

fn parse_bundle_records(raw: &[u8], pe_size: u64, src_idx: usize, out: &mut Vec<ParsedRec>) -> (bool, u64) {
    if raw.len() < 24
        || &raw[0..8] != CACHE_MAGIC
        || u32::from_le_bytes(raw[8..12].try_into().unwrap()) != CACHE_VERSION
        || u32::from_le_bytes(raw[12..16].try_into().unwrap()) != HELPER_COUNT as u32
        || u64::from_le_bytes(raw[16..24].try_into().unwrap()) != pe_size
    {
        return (false, 0);
    }
    let mut pos = 24usize;
    while pos + 28 <= raw.len() {
        let rmagic = u32::from_le_bytes(raw[pos..pos + 4].try_into().unwrap());
        if rmagic != RECORD_MAGIC {
            break;
        }
        let va = u64::from_le_bytes(raw[pos + 4..pos + 12].try_into().unwrap());
        let flags = u32::from_le_bytes(raw[pos + 12..pos + 16].try_into().unwrap());
        let code_len = u32::from_le_bytes(raw[pos + 16..pos + 20].try_into().unwrap()) as usize;
        let reloc_count = u32::from_le_bytes(raw[pos + 20..pos + 24].try_into().unwrap()) as usize;
        let branch_count = u32::from_le_bytes(raw[pos + 24..pos + 28].try_into().unwrap()) as usize;
        if code_len == 0 || code_len > 4 * 1024 * 1024 || reloc_count > 65536 || branch_count > 65536 {
            break;
        }
        let relocs_off = pos + 28;
        let branches_off = relocs_off + reloc_count * 8;
        let code_off = branches_off + branch_count * 12;
        let rec_end = code_off + code_len;
        if rec_end > raw.len() {
            break;
        }
        out.push(ParsedRec {
            src_idx,
            va,
            flags,
            relocs_off,
            reloc_count,
            branches_off,
            branch_count,
            code_off,
            code_len,
            slab_off: 0,
        });
        pos = rec_end;
    }
    (true, pos as u64)
}

/// Load one or more `KCD2JT01` v2 bundles into a single VA-sorted contiguous RX slab
/// with full Pass-2 direct ARM64 `BL`/`B` call chaining.
/// Returns `(loaded_count, direct_patched, direct_total)`.
pub fn load_bundles(
    sources: &[&[u8]],
    pe_size: u64,
    arena: &WxArena,
    nt_table: &CodeTable,
) -> (usize, usize, usize) {
    let mut recs: Vec<ParsedRec> = Vec::new();
    for (idx, raw) in sources.iter().enumerate() {
        let _ = parse_bundle_records(raw, pe_size, idx, &mut recs);
    }
    if recs.is_empty() {
        return (0, 0, 0);
    }

    // Sort by guest VA for I-cache/iTLB locality and ±128 MiB ARM64 BL/B range.
    recs.sort_by_key(|r| r.va);
    if recs.len() > 1 {
        let mut w = 0usize;
        for i in 0..recs.len() {
            if i + 1 < recs.len() && recs[i].va == recs[i + 1].va {
                continue;
            }
            if w != i {
                recs.swap(w, i);
            }
            w += 1;
        }
        recs.truncate(w);
    }
    let enter_fn_addr = crate::arm64_dynarec::dynarec_enter_fn().map(|f| f as usize);
    let mut total_slab_bytes = 0usize;
    for rec in &mut recs {
        let is_eh_dyn = (rec.flags & (FLAG_EH | FLAG_DYNAREC)) == (FLAG_EH | FLAG_DYNAREC);
        let hdr_len = if is_eh_dyn {
            crate::arm64_dynarec::EH_DYNAREC_HEADER_LEN
        } else {
            0
        };
        rec.slab_off = total_slab_bytes;
        total_slab_bytes += (hdr_len + rec.code_len + 15) & !15;
    }

    let mut loaded = 0usize;
    #[allow(unused_mut)]
    let mut direct_patched = 0usize;
    #[allow(unused_mut)]
    let mut direct_total = 0usize;

    if total_slab_bytes > 0 {
        if let Ok((slab_base, slab_len)) = arena.alloc_rw_batch(total_slab_bytes) {
            let mut dynarec_map: HashMap<u64, usize> = HashMap::with_capacity(recs.len());
            let mut relocs_tmp: Vec<(u32, u16)> = Vec::new();
            let mut ok_count = 0usize;

            // Pass 1: copy all functions 16-byte aligned into contiguous RW slab & populate CodeTable.
            let dynarec_ok = enter_fn_addr.is_some();
            for rec in &recs {
                let is_dynarec = (rec.flags & FLAG_DYNAREC) != 0;
                if is_dynarec && !dynarec_ok {
                    continue;
                }
                let has_eh = (rec.flags & FLAG_EH) != 0;
                let hdr_len = if is_dynarec && has_eh {
                    crate::arm64_dynarec::EH_DYNAREC_HEADER_LEN
                } else {
                    0
                };
                let raw = sources[rec.src_idx];
                let entry_ptr = unsafe { slab_base.add(rec.slab_off) };
                if hdr_len > 0 {
                    let hdr = crate::arm64_dynarec::emit_eh_dynarec_header(enter_fn_addr.unwrap());
                    let hdr_slice = unsafe { core::slice::from_raw_parts_mut(entry_ptr, hdr_len) };
                    hdr_slice.copy_from_slice(&hdr);
                }
                let dst_ptr = unsafe { entry_ptr.add(hdr_len) };
                let dst_slice = unsafe { core::slice::from_raw_parts_mut(dst_ptr, rec.code_len) };
                dst_slice.copy_from_slice(&raw[rec.code_off..rec.code_off + rec.code_len]);
                if rec.reloc_count > 0 {
                    relocs_tmp.clear();
                    for i in 0..rec.reloc_count {
                        let ro = rec.relocs_off + i * 8;
                        let off = u32::from_le_bytes(raw[ro..ro + 4].try_into().unwrap());
                        let id = u16::from_le_bytes(raw[ro + 4..ro + 6].try_into().unwrap());
                        relocs_tmp.push((off, id));
                    }
                    if patch_relocs(dst_slice, &relocs_tmp).is_err() {
                        continue;
                    }
                }
                let func: SeNtFn64 = unsafe { core::mem::transmute(entry_ptr as *const u8) };
                let tags = if has_eh {
                    TAG_EH
                } else if is_dynarec {
                    dynarec_map.insert(rec.va, entry_ptr as usize);
                    0
                } else {
                    TAG_C_ABI
                };
                nt_table.insert_tagged(rec.va, func, tags);
                ok_count += 1;
            }

            // Pass 2: direct PC-relative ARM64 `BL`/`B` call chaining across ALL Dynarec functions
            // (including calls FROM EH-wrapped Dynarec bodies TO non-EH Dynarec callees!).
            #[cfg(target_arch = "aarch64")]
            {
                for rec in &recs {
                    if (rec.flags & FLAG_DYNAREC) == 0 || rec.branch_count == 0 {
                        continue;
                    }
                    let hdr_len = if (rec.flags & FLAG_EH) != 0 {
                        crate::arm64_dynarec::EH_DYNAREC_HEADER_LEN
                    } else {
                        0
                    };
                    let raw = sources[rec.src_idx];
                    let dst_ptr = unsafe { slab_base.add(rec.slab_off + hdr_len) };
                    let dst_slice = unsafe { core::slice::from_raw_parts_mut(dst_ptr, rec.code_len) };
                    for i in 0..rec.branch_count {
                        let bo = rec.branches_off + i * 12;
                        let off_kind = u32::from_le_bytes(raw[bo..bo + 4].try_into().unwrap());
                        let target_va = u64::from_le_bytes(raw[bo + 4..bo + 12].try_into().unwrap());
                        let patch_off = (off_kind & 0x7FFF_FFFF) as usize;
                        let is_tail = (off_kind & 0x8000_0000) != 0;
                        direct_total += 1;
                        if let Some(&target_host) = dynarec_map.get(&target_va) {
                            let patch_host = (dst_ptr as usize) + patch_off;
                            if patch_arm64_direct_branch(
                                dst_slice,
                                patch_off,
                                patch_host,
                                target_host,
                                is_tail,
                            ) {
                                direct_patched += 1;
                            }
                        }
                    }
                }
            }

            if arena.seal_rx(slab_base, slab_len).is_ok() {
                loaded = ok_count;
            }
        }
    }
    (loaded, direct_patched, direct_total)
}

/// Find the highest-capability compatible bundled AOT file in `dir`:
/// `kcd2jit-v{CACHE_VERSION}-{arch}-aot-c{aot_caps}-t{tso}-{pe_sha16}.bin`
pub fn find_compatible_aot_bundle(
    dir: &Path,
    arch: &str,
    host_caps: u32,
    tso: u32,
    pe_sha16: &str,
) -> Option<PathBuf> {
    let prefix = format!("kcd2jit-v{CACHE_VERSION}-{arch}-aot-c");
    let suffix = format!("-t{tso}-{pe_sha16}.bin");
    let mut best: Option<(u32, PathBuf)> = None;
    if let Ok(entries) = fs::read_dir(dir) {
        for entry in entries.flatten() {
            let name = entry.file_name();
            let Some(s) = name.to_str() else { continue };
            if !s.starts_with(&prefix) || !s.ends_with(&suffix) {
                continue;
            }
            let mid = &s[prefix.len()..s.len() - suffix.len()];
            let Ok(aot_caps) = mid.parse::<u32>() else { continue };
            if (aot_caps & host_caps) == aot_caps {
                if best
                    .as_ref()
                    .map(|(c, _)| aot_caps.count_ones() >= c.count_ones())
                    .unwrap_or(true)
                {
                    best = Some((aot_caps, entry.path()));
                }
            }
        }
    }
    best.map(|(_, p)| p)
}

pub fn try_load_aot_for_image(
    cache_dir: &str,
    pe_sha16: &str,
    pe_size: u64,
    arena: &WxArena,
    nt_table: &CodeTable,
) -> usize {
    if cache_dir.is_empty() {
        return 0;
    }
    let dir = PathBuf::from(cache_dir);
    let arch = if cfg!(target_arch = "aarch64") {
        "aarch64"
    } else if cfg!(target_arch = "x86_64") {
        "x86_64"
    } else {
        "other"
    };
    let caps = host_arm64_caps();
    let tso = arm_tso_mode();
    if let Some(aot_path) = find_compatible_aot_bundle(&dir, arch, caps, tso, pe_sha16) {
        if let Ok(f) = File::open(&aot_path) {
            if let Some(mm) = MmapReadOnly::map_file(&f) {
                let (n, dp, dt) = load_bundles(&[mm.as_slice()], pe_size, arena, nt_table);
                if n > 0 {
                    let msg = format!(
                        "[jit] aot dll bundle path={} loaded={} direct_patched={}/{}",
                        aot_path.display(),
                        n,
                        dp,
                        dt
                    );
                    eprintln!("{msg}");
                    #[cfg(target_os = "android")]
                    unsafe {
                        let tag = b"KCD2JIT\0".as_ptr() as *const core::ffi::c_char;
                        if let Ok(cmsg) = std::ffi::CString::new(msg.as_str()) {
                            __android_log_write(4, tag, cmsg.as_ptr());
                        }
                    }
                }
                return n;
            }
        }
    }
    0
}

pub struct DiskCache {
    path: PathBuf,
    writer: Mutex<Option<File>>,
}

impl DiskCache {
    pub fn open_and_load(
        cache_dir: &str,
        pe_sha16: &str,
        pe_size: u64,
        arena: &WxArena,
        nt_table: &CodeTable,
    ) -> (Option<Self>, usize) {
        if cache_dir.is_empty() {
            return (None, 0);
        }
        let dir = PathBuf::from(cache_dir);
        if fs::create_dir_all(&dir).is_err() {
            return (None, 0);
        }
        let arch = if cfg!(target_arch = "aarch64") {
            "aarch64"
        } else if cfg!(target_arch = "x86_64") {
            "x86_64"
        } else {
            "other"
        };
        let caps = host_arm64_caps();
        let tso = arm_tso_mode();

        // Remove stale older-version cache files so upgrades never leave hundreds of MB behind.
        if let Ok(entries) = fs::read_dir(&dir) {
            let cur_prefix = format!("kcd2jit-v{CACHE_VERSION}-");
            for entry in entries.flatten() {
                let name = entry.file_name();
                if let Some(s) = name.to_str() {
                    if s.starts_with("kcd2jit-v") && s.ends_with(".bin") && !s.starts_with(&cur_prefix) {
                        let _ = fs::remove_file(entry.path());
                    }
                }
            }
        }

        let aot_mmap = find_compatible_aot_bundle(&dir, arch, caps, tso, pe_sha16)
            .and_then(|p| File::open(p).ok())
            .and_then(|f| MmapReadOnly::map_file(&f));

        let path = dir.join(format!(
            "kcd2jit-v{CACHE_VERSION}-{arch}-c{caps}-t{tso}-{pe_sha16}.bin"
        ));
        let mut header_ok = false;
        let mut valid_len = 0u64;
        let mut disk_mmap: Option<MmapReadOnly> = None;
        if let Ok(f) = File::open(&path) {
            if let Some(mm) = MmapReadOnly::map_file(&f) {
                let mut tmp = Vec::new();
                let (ok, vlen) = parse_bundle_records(mm.as_slice(), pe_size, 0, &mut tmp);
                header_ok = ok;
                valid_len = vlen;
                if ok {
                    disk_mmap = Some(mm);
                }
            }
        }

        let mut sources: Vec<&[u8]> = Vec::new();
        let aot_bytes = aot_mmap.as_ref().map(|m| m.as_slice().len()).unwrap_or(0);
        if let Some(ref am) = aot_mmap {
            sources.push(am.as_slice());
        }
        if let Some(ref dm) = disk_mmap {
            sources.push(dm.as_slice());
        }

        let (loaded, direct_patched, direct_total) = load_bundles(&sources, pe_size, arena, nt_table);
        drop(disk_mmap);
        drop(aot_mmap);

        let writer = if header_ok {
            let mut f = OpenOptions::new().read(true).write(true).open(&path).ok();
            if let Some(ref mut file) = f {
                let _ = file.set_len(valid_len);
                let _ = file.seek(SeekFrom::End(0));
            }
            f
        } else {
            let mut f = OpenOptions::new()
                .create(true)
                .truncate(true)
                .write(true)
                .open(&path)
                .ok();
            if let Some(ref mut file) = f {
                if write_header(file, pe_size).is_err() {
                    f = None;
                }
            }
            f
        };

        let msg = format!(
            "[jit] cache v{CACHE_VERSION} path={} aot_bytes={aot_bytes} loaded={loaded} disk_bytes={valid_len} direct_patched={direct_patched}/{direct_total}",
            path.display()
        );
        eprintln!("{msg}");
        #[cfg(target_os = "android")]
        unsafe {
            let tag = b"KCD2JIT\0".as_ptr() as *const core::ffi::c_char;
            if let Ok(cmsg) = std::ffi::CString::new(msg.as_str()) {
                __android_log_write(4, tag, cmsg.as_ptr());
            }
        }

        (
            Some(Self {
                path,
                writer: Mutex::new(writer),
            }),
            loaded,
        )
    }

    pub fn append(&self, va: u64, flags: u32, unpatched: &CompiledCode) {
        let Ok(mut guard) = self.writer.lock() else {
            return;
        };
        let Some(ref mut f) = *guard else {
            return;
        };
        if write_record(f, va, flags, unpatched).is_err() {
            *guard = None;
        }
    }

    pub fn path(&self) -> &PathBuf {
        &self.path
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::lower::CompiledCode;

    #[test]
    fn aot_bundle_caps_compat_and_lazy_overlay() {
        let dir = std::env::temp_dir().join(format!("kcd2_aot_test_{}", std::process::id()));
        let _ = fs::remove_dir_all(&dir);
        fs::create_dir_all(&dir).unwrap();

        let arch = if cfg!(target_arch = "aarch64") {
            "aarch64"
        } else if cfg!(target_arch = "x86_64") {
            "x86_64"
        } else {
            "other"
        };
        let tso = arm_tso_mode();
        let sha16 = "766387df4077a58c";
        let pe_size = 0x9bba000u64;
        let mk_dummy = || CompiledCode {
            bytes: vec![0xC3, 0x90, 0x90, 0x90],
            relocs: vec![],
            direct_branches: vec![],
        };

        let aot_c0 = dir.join(format!("kcd2jit-v{CACHE_VERSION}-{arch}-aot-c0-t{tso}-{sha16}.bin"));
        let written = write_aot_bundle(
            &aot_c0,
            pe_size,
            &[(0x14000_1000, 0, mk_dummy()), (0x14000_2000, FLAG_EH, mk_dummy())],
        )
        .unwrap();
        assert!(written > 24);

        let aot_c7 = dir.join(format!("kcd2jit-v{CACHE_VERSION}-{arch}-aot-c7-t{tso}-{sha16}.bin"));
        write_aot_bundle(&aot_c7, pe_size, &[(0x14000_3000, 0, mk_dummy())]).unwrap();
        assert_eq!(find_compatible_aot_bundle(&dir, arch, 0, tso, sha16), Some(aot_c0.clone()));
        assert_eq!(find_compatible_aot_bundle(&dir, arch, 7, tso, sha16), Some(aot_c7.clone()));
        let _ = fs::remove_file(&aot_c7);

        let arena = WxArena::new();
        let table = CodeTable::new();
        let (dc, loaded) = DiskCache::open_and_load(dir.to_str().unwrap(), sha16, pe_size, &arena, &table);
        assert!(dc.is_some());
        assert_eq!(loaded, 2);
        assert_eq!(table.get_tagged(0x14000_1000).map(|(_, t)| t), Some(TAG_C_ABI));
        assert_eq!(table.get_tagged(0x14000_2000).map(|(_, t)| t), Some(TAG_EH));
        let aot_len_before = fs::metadata(&aot_c0).unwrap().len();
        dc.as_ref().unwrap().append(0x14000_4000, 0, &mk_dummy());
        assert_eq!(fs::metadata(&aot_c0).unwrap().len(), aot_len_before);
        let _ = fs::remove_dir_all(&dir);
    }
}
