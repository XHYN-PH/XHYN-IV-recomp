/**
 * @file        kernel/crt/memory.cpp
 *
 * @brief       Native memory operation hooks -- replaces recompiled PPC
 *              implementations of memcpy, memmove, memset, etc.
 *
 * @copyright   Copyright (c) 2026 Tom Clay <tomc@tctechstuff.com>
 * @license     BSD 3-Clause License
 */
#include <atomic>
#include <cstdint>
#include <cstring>

#include <rex/hook.h>
#include <rex/logging.h>

namespace rex::kernel::crt {

// ---------------------------------------------------------------------------
// Standard memory operations
// ---------------------------------------------------------------------------

static void* native_memcpy(void* dst, const void* src, size_t n) {
  return std::memcpy(dst, src, n);
}

static void* native_memmove(void* dst, const void* src, size_t n) {
  return std::memmove(dst, src, n);
}

static void* native_memchr(const void* ptr, int val, size_t n) {
  return const_cast<void*>(std::memchr(ptr, val, n));
}

// ---------------------------------------------------------------------------
// Xbox/VMX-optimized variants (same semantics, native speed)
// ---------------------------------------------------------------------------

static void* native_XMemCpy(void* dst, const void* src, size_t n) {
  return std::memcpy(dst, src, n);
}

// ---------------------------------------------------------------------------
// Secure variants (return errno_t)
// ---------------------------------------------------------------------------

static int native_memcpy_s(void* dst, size_t dstsz, const void* src, size_t count) {
  if (!dst || !src || count > dstsz)
    return 22;  // EINVAL
  std::memcpy(dst, src, count);
  return 0;
}

static int native_memmove_s(void* dst, size_t dstsz, const void* src, size_t count) {
  if (!dst || !src || count > dstsz)
    return 22;  // EINVAL
  std::memmove(dst, src, count);
  return 0;
}

// ---------------------------------------------------------------------------
// Guarded memset family
// ---------------------------------------------------------------------------
// A guest pointer that is null, in an unmapped hole, or whose range wraps past
// 4 GiB used to reach std::memset unchecked and killed the whole process with
// SIGSEGV. The checks below are plain integer compares (no locks, no page
// queries), so they are cheap enough for a hot path. They do not detect pages
// that sit inside a heap but are not committed.
//
// When a bad call is rejected it is logged with the guest caller (lr), which
// identifies the recompiled function that passed the bad pointer.

static bool IsGuestFillRangeValid(uint32_t dst, uint32_t n) {
  if (n == 0) {
    return true;
  }
  if (dst < 0x10000) {
    return false;  // null page
  }
  const uint64_t end = static_cast<uint64_t>(dst) + n;
  if (end > 0x100000000ull) {
    return false;  // wraps past the 32-bit guest address space
  }
  // Holes with no heap behind them (see Memory::LookupHeap).
  const auto in_hole = [](uint64_t a) {
    return (a >= 0x7F000000ull && a < 0x80000000ull) || a >= 0xFFD00000ull;
  };
  return !in_hole(dst) && !in_hole(end - 1);
}

static void GuardedFill(PPCContext& ctx, uint8_t* base, const char* name) {
  const uint32_t dst = ctx.r3.u32;
  const int val = static_cast<int>(ctx.r4.u32 & 0xFF);
  const uint32_t n = ctx.r5.u32;

  if (!IsGuestFillRangeValid(dst, n)) {
    static std::atomic<uint32_t> reported{0};
    if (reported.fetch_add(1, std::memory_order_relaxed) < 32) {
      REXKRNL_ERROR("{}: rejected bad range dst={:08X} size={:#x} caller_lr={:08X}", name, dst, n,
                    static_cast<uint32_t>(ctx.lr));
    }
    ctx.r3.u64 = dst;
    return;
  }

  std::memset(base + dst, val, n);
  ctx.r3.u64 = dst;
}

}  // namespace rex::kernel::crt

REX_HOOK(rexcrt_memcpy, rex::kernel::crt::native_memcpy)
REX_HOOK(rexcrt_memmove, rex::kernel::crt::native_memmove)
REX_HOOK_RAW(rexcrt_memset) { rex::kernel::crt::GuardedFill(ctx, base, "memset"); }
REX_HOOK(rexcrt_memchr, rex::kernel::crt::native_memchr)
REX_HOOK(rexcrt_XMemCpy, rex::kernel::crt::native_XMemCpy)
REX_HOOK_RAW(rexcrt_XMemSet) { rex::kernel::crt::GuardedFill(ctx, base, "XMemSet"); }
REX_HOOK_RAW(rexcrt_XMemSet128) { rex::kernel::crt::GuardedFill(ctx, base, "XMemSet128"); }
REX_HOOK_RAW(rexcrt_memset_vmx) { rex::kernel::crt::GuardedFill(ctx, base, "memset_vmx"); }
REX_HOOK(rexcrt_memcpy_s, rex::kernel::crt::native_memcpy_s)
REX_HOOK(rexcrt_memmove_s, rex::kernel::crt::native_memmove_s)
