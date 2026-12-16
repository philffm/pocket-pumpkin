-- emoji.lua: what to show for an emoji or symbol the Palm fonts do not have (Windows-1252 only has letters).
-- local emoji = require("emoji"); emoji(code point) -> text, "" (to leave it out) or nil (not an emoji: the caller shows "?")
local t = {}
local function set(s, codes) for c in codes:gmatch("%x+") do t[tonumber(c, 16)] = s end end
set(":)", "1F600 1F603 1F604 1F60A 1F642 263A 1F60C 1F643 1F607")
set(":D", "1F601 1F606 1F602 1F923 1F605 1F639")
set(";)", "1F609 1F61C 1F617")
set(":(", "1F641 1F61E 1F622 1F625 2639 1F614 1F61F 1F620 1F621")
set(":'(", "1F62D")
set("<3", "2764 1F496 1F495 1F497 1F499 1F49A 1F49B 1F49C 1F9E1 1F60D 1F970 1F618 1F48B 2763 1F90D 1F5A4 1F49E 1F493")
set(":O", "1F62E 1F632 1F631 1F92F")
set(":P", "1F61B 1F61D")
set("B)", "1F60E")
set("(hmm)", "1F914 1F928")
set("(ok)", "1F44C 1F197")
set("+1", "1F44D")
set("-1", "1F44E")
set("(clap)", "1F44F 1F64C")
set("(pray)", "1F64F")
set("(wave)", "1F44B")
set("(fire)", "1F525")
set("(party)", "1F389 1F38A 1F973")
set("(100)", "1F4AF")
set("*", "2B50 1F31F 2728 2605 2606 1F4AB")
set("(sun)", "2600 1F31E")
set("(rain)", "2614 1F327")
set("(cloud)", "2601 26C5")
set("(snow)", "2744 26C4")
set("(check)", "2705 2714 2713 2611")
set("(x)", "274C 2716 2717 274E")
set("!", "2757 2755 203C")
set("?", "2753 2754 2049")
set("(!)", "26A0")
set("->", "27A1 2192 2794 27A4 25B6 1F449")
set("<-", "2B05 2190 25C0 1F448")
set("(up)", "2B06 2191 1F446")
set("(down)", "2B07 2193 1F447")
set("(mail)", "2709 1F4E7 1F4E9")
set("(phone)", "260E 1F4DE 1F4F1")
set("(book)", "1F4D6 1F4DA 1F4D5")
set("(bike)", "1F6B2 1F6B4")
set("(train)", "1F686 1F687 1F688 1F689 1F68A 1F684 1F685")
set("(car)", "1F697 1F698 1F695")
set("(plane)", "2708 1F6EB 1F6EC")
set("(coffee)", "2615")
set("(beer)", "1F37A 1F37B")
set("(wine)", "1F377 1F942")
set("(pizza)", "1F355")
set("(cake)", "1F382 1F370")
set("(eyes)", "1F440")
set("(rocket)", "1F680")
set("(flag)", "1F3C1 1F6A9 1F3F3")
set("(earth)", "1F30D 1F30E 1F30F")
set("(heart-eyes)", "")
set("(idea)", "1F4A1")
set("(muscle)", "1F4AA")
set("(note)", "1F3B5 1F3B6 266A 266B")
set("(pin)", "1F4CD")
set("(home)", "1F3E0")
set("(time)", "23F0 231A 1F552")
set("(sleep)", "1F634 1F4A4")
set("(poop)", "1F4A9")
set("(dog)", "1F436 1F415")
set("(cat)", "1F431 1F408")
set("(plant)", "1F331 1F33F 1F333 1F332")
set("(gift)", "1F381")
set("(camera)", "1F4F7 1F4F8")
set("(lock)", "1F512 1F510")
set("(key)", "1F511")
set("", "FE0F FE0E 200D 20E3 200B 1F3FB 1F3FC 1F3FD 1F3FE 1F3FF")   -- variation selectors, joiners, skin tones
-- pictures for the Unicode plug-in's emoji page (tools/fonts/emoji_page.py): the characters U+E000.. in this order
local PIC = { [0]="1F642 1F600 263A 1F60A 1F607 1F60C", "1F603 1F604 1F601 1F606 1F602 1F923 1F605", "1F609 1F61C", "1F641 1F61E 1F622 1F625 1F62D 1F614 1F61F",
  "2764 1F496 1F495 1F497 1F499 1F49A 1F49B 1F49C 1F9E1 1F60D 1F970 1F618", "1F44D", "1F44E", "1F525", "2B50 1F31F 2728 2605", "2600 1F31E", "2705 2714 2713", "274C 2716 2717 274E", "2709 1F4E7 1F4E9" }
local pic = {}
for i = 0, #PIC do for c in PIC[i]:gmatch("%x+") do pic[tonumber(c, 16)] = 0xE000 + i end end
local function u8(v) return string.char(224 + math.floor(v / 4096), 128 + math.floor(v / 64) % 64, 128 + v % 64) end
return function(u, rich)   -- rich: the app can draw the pictures (UTF-8 with the Unicode plug-in)
  if rich and pic[u] then return u8(pic[u]) end
  local s = t[u]
  if s then return s end
  if u >= 0x1F1E6 and u <= 0x1F1FF then return string.char(65 + u - 0x1F1E6) end   -- flags: the two letters of the country
  if (u >= 0x1F000 and u <= 0x1FAFF) or (u >= 0x2600 and u <= 0x27BF) or (u >= 0x2B00 and u <= 0x2BFF) then return "" end   -- any other emoji: left out
  return nil
end
