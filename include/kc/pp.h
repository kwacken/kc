#pragma once

////////////////////////////////////////////////////////////////////////////////
//
// pp.h - Preprocessor utilities.
//
////////////////////////////////////////////////////////////////////////////////

// Remove the parentheses around a parenthesized argument.
/////
// KC__UNPAREN (int a, b) i.e. int a, b
#define KC__UNPAREN(...) __VA_ARGS__

// Paste A and B after expanding them.
#define KC__CAT(A, B) KC__CAT_(A, B)
#define KC__CAT_(A, B) A ## B

// End a macro which defines functions, so that its use takes a semicolon like
// any other declaration.
#define KC__DECL_END static_assert(true)

// Expand M(D, X) for each argument X, for up to 256 arguments.
/////
// #define DECL(TYPE, NAME) TYPE NAME;
// KC__FOR_EACH(DECL, int, x, y) i.e. int x; int y;
#define KC__FOR_EACH(M, D, ...) \
  __VA_OPT__(KC__EXPAND(KC__FOR_EACH_(M, D, __VA_ARGS__)))

////////////////////////////////////////////////////////////////////////////////
// Private

// Each level rescans its argument four times, 4^4 = 256 rescans in total.
#define KC__EXPAND(...)  KC__EXPAND3(KC__EXPAND3(KC__EXPAND3(KC__EXPAND3(__VA_ARGS__))))
#define KC__EXPAND3(...) KC__EXPAND2(KC__EXPAND2(KC__EXPAND2(KC__EXPAND2(__VA_ARGS__))))
#define KC__EXPAND2(...) KC__EXPAND1(KC__EXPAND1(KC__EXPAND1(KC__EXPAND1(__VA_ARGS__))))
#define KC__EXPAND1(...) __VA_ARGS__

// The recursive call is deferred behind KC__PARENS, so each rescan expands
// one more step.
#define KC__PARENS ()
#define KC__FOR_EACH_(M, D, X, ...) \
  M(D, X) __VA_OPT__(KC__FOR_EACH_AGAIN KC__PARENS (M, D, __VA_ARGS__))
#define KC__FOR_EACH_AGAIN() KC__FOR_EACH_
