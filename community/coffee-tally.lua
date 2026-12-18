-- name: Coffee Tally
-- by: pocket-pumpkin
-- about: Count your cups of coffee, with the last ones listed.
--|shape 10 18 32 18 30 40 27 43 15 43 12 40
--|tint shape 10 18 32 18 30 40 27 43 15 43 12 40
--|curve 32 22 45 25 30 34
--|curve 17 13 14 10 17 6
--|curve 25 13 22 10 25 6
app{
  title = "Coffee",
  state = { n = 0, log = {} },
  view = function(s)
    return {
      text("Cups of coffee"),
      big(s.n),
      row(button("+1", function(s) s.n = s.n + 1; table.insert(s.log, 1, "cup " .. s.n) end),
          button("Reset", function(s) s.n = 0; s.log = {} end)),
      line(),
      list(s.log),
    }
  end,
}
