// SPDX-License-Identifier: BSD-3-Clause
// GCC alias declaration placement adapted from the pinned ReXGlue SDK
// sdk/resources/templates/codegen/pch_h.inja (Mass Effect NX 650e14ef...).
// ReXGlue copyright (c) 2026 Tom Clay <tomc@tctechstuff.com>.
// See https://github.com/nebadasSwifty/masseffect-nx/tree/650e14ef109fb0d39bd68ba8d7af61fe459265b8/sdk
// for the upstream license and notices.
//
// Forced include for synthetic generated test functions only.
// ppc_config.h guards DEFINE_REX_FUNC; the test template lacks the GCC
// branch already present in the normal game template. Preserve both
// the overridable weak name and strong original body. No PPC body edits.
#pragma once

#if defined(__SWITCH__) && defined(__GNUC__) && !defined(__clang__)
#ifndef DEFINE_REX_FUNC
#define DEFINE_REX_FUNC(name)                                       \
  extern "C" REX_FUNC(name)                                         \
      __attribute__((alias("__imp__" #name), weak, noinline));      \
  REX_EXTERN(__imp__##name)
#endif
#endif
