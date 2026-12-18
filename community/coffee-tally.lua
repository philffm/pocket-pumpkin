-- name: Coffee Tally
-- by: pocket-pumpkin
-- about: Count today's cups, with the last ones listed.
app{
  title = "Coffee",
  state = { n = 0, log = {} },
  view = function(s)
    return {
      text("Cups of coffee today"),
      big(s.n),
      row(button("+1", function(s) s.n = s.n + 1; table.insert(s.log, 1, "cup " .. s.n) end),
          button("Reset", function(s) s.n = 0; s.log = {} end)),
      line(),
      list(s.log),
    }
  end,
}
