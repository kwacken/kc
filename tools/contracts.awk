# contracts.awk - Separate contract checks from the code around them.
#
# A run of contract statements (kc_requires..., kc_assigns, kc_ensures,
# kc_assertf, kc_assume), each possibly over several lines, gets a blank line
# between it and adjacent code, unless that code is an opening or closing
# brace, a comment, or already blank. In a macro body, the blank line is a
# lone backslash (aligned by backslash.awk).
#
# Run by make format after clang-format.

function contract(l) {
  return l ~ /^[ \t]*(kc_requires(_valid(_n)?)?|kc_assigns|kc_ensures|kc_assertf|kc_assume)\(/
}

function blank(l) {
  return l ~ /^[ \t]*\\?[ \t]*$/
}

function comment(l) {
  return l ~ /^[ \t]*(\/\/|\/\*)/
}

# A line ending a block's opening, or beginning its close.
function opens(l) {
  return l ~ /\{[ \t]*\\?[ \t]*$/
}

function closes(l) {
  return l ~ /^[ \t]*\}/
}

function macro(l) {
  return l ~ /\\[ \t]*$/
}

# Parentheses opened and not closed by L, ignoring strings and characters.
function depth(l,   s, n, o, c) {
  s = l
  gsub(/"([^"\\]|\\.)*"/, "", s)
  gsub(/'([^'\\]|\\.)*'/, "", s)
  o = gsub(/\(/, "", s)
  c = gsub(/\)/, "", s)
  return o - c
}

function emit(l) {
  print l
  last = l
}

# A blank line, continuing a macro if the line before it does.
function gap() {
  emit(macro(last) ? "\\" : "")
}

BEGIN {
  prev = "" # Kind of the previous statement: contract, code or other.
  open = 0  # Parentheses still open in the current contract.
  last = ""
}

{
  line = $0
  if (open > 0) {
    emit(line)
    open += depth(line)
    next
  }
  if (contract(line)) {
    if (prev == "code" && !blank(last) && !opens(last) && !comment(last)) {
      gap()
    }
    emit(line)
    open = depth(line)
    prev = "contract"
    next
  }
  if (prev == "contract" && !blank(line) && !closes(line)) {
    gap()
  }
  emit(line)
  if (blank(line) || opens(line) || closes(line) || comment(line) ||
      line ~ /^[ \t]*#/) {
    prev = "other"
  } else {
    prev = "code"
  }
}
