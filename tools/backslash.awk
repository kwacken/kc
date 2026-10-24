################################################################################
#
# backslash.awk - Align the backslashes ending the lines of each macro.
#
# Within a macro, tabs are expanded and backslashes aligned one space after
# the longest line, up to column MAX; longer lines take a single space.
#
# Parameters:
#   - MAX :: Rightmost column of a backslash (default: 80)
#
################################################################################

BEGIN { if (!MAX) MAX = 80 }

function expand(s,    r, i, c) {
  r = ""
  for (i = 1; i <= length(s); i++) {
    c = substr(s, i, 1)
    if (c == "\t") {
      do r = r " "; while (length(r) % 8)
    } else {
      r = r c
    }
  }
  return r
}

# Print the buffered macro, with its backslashes in one column.
function flush(    i, col) {
  col = 0
  for (i = 1; i < n; i++) {
    if (length(lines[i]) + 2 > col) col = length(lines[i]) + 2
  }
  if (col > MAX) col = MAX
  for (i = 1; i < n; i++) {
    if (length(lines[i]) < col - 1) {
      printf "%-" (col - 1) "s\\\n", lines[i]
    } else {
      print lines[i] " \\"
    }
  }
  print lines[n]
  n = 0
}

/\\$/ || n {
  s = expand($0)
  sub(/[ ]*\\$/, "", s)
  lines[++n] = s
  if (!/\\$/) flush()
  next
}

{ print }

END { if (n) flush() }
