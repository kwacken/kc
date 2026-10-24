# blocks.awk - Separate blocks from the statements around them.
#
# Inserts a blank line, between two lines of code:
#   - after a closed block (}, };, }), } while (...);) before a statement;
#   - after a statement (ending in ;) before a block: if, for, while, do,
#     switch, a foreach macro or bench_time;
#   - after a statement or closed block before a full-line comment, which
#     introduces the code after it (but not one continuing a comment after
#     the statement).
# else, case labels, closing braces and preprocessor lines are left alone. In
# a macro body, the blank line is a lone backslash (aligned by backslash.awk).
#
# Run by make format after clang-format and contracts.awk.

function blank(l) {
  return l ~ /^[ \t]*\\?[ \t]*$/
}

function macro(l) {
  return l ~ /\\[ \t]*$/
}

# L without a trailing continuation backslash or line comment.
function bare(l,   s) {
  s = l
  sub(/[ \t]*\\[ \t]*$/, "", s)
  sub(/[ \t]*\/\/.*$/, "", s)
  return s
}

function comment(l) {
  return l ~ /^[ \t]*(\/\/|\/\*)/
}

# Code with a comment after it, which a comment line below may continue.
function trailing(l) {
  return !comment(l) && l ~ /\/\//
}

function closed(l,   s) {
  s = bare(l)
  return s ~ /^[ \t]*\}[ \t]*[;)]?[ \t]*;?[ \t]*$/ ||
         s ~ /^[ \t]*\}[ \t]*while[ \t]*\(.*\);[ \t]*$/
}

function ended(l) {
  return bare(l) ~ /;[ \t]*$/ && !comment(l)
}

function block(l) {
  return l ~ /^[ \t]*(if|for|while|do|switch)([ \t(]|$)/ ||
         l ~ /^[ \t]*[A-Za-z_0-9]*(foreach[A-Za-z_0-9]*|bench_time)\(/
}

# A statement may follow: not a close, else, label or directive.
function statement(l) {
  return !blank(l) && l !~ /^[ \t]*(\}|else|case[ \t]|default[ \t]*:|#)/
}

function gap() {
  print (macro(prev) ? "\\" : "")
}

NR > 1 {
  line = $0
  if (!blank(prev) && statement(line) &&
      (closed(prev) || (ended(prev) && block(line)) ||
       (ended(prev) && comment(line) && !trailing(prev)))) {
    gap()
  }
  print line
  prev = line
  next
}

{
  print
  prev = $0
}
