-- Cornell Box / MIGA-80
-- Rotate the room about its centre, then translate along +Z.
function main(): void
  local room:u8 = mesh("cornell")
  local t:fix = 0.0
  color_response(RESPONSE_CORNELL)

  -- Static foreground in PF1. Each buffer is converted once.
  layer(PIXEL)
  cls(0)
  line(32,12,95,12,3)
  print("Cornell Box",106,9,15)
  line(160,12,223,12,6)
  print("Cornell University  /  SIGGRAPH 1984",56,228,14)
  print("Radiosity and diffuse reflection",64,237,12)
  print("C. Goral  K. Torrance  D. Greenberg  B. Battaile",
        32,246,11)

  layer(PLANAR)
  view3(212.0,0.5,8.0)
  pos3(0.0,0.0,3.45)
  music_play("SYS:mods/93_10_12_A_SYNTH_1.mod")
  while t < 20.0 do
    cls(0)
    rot3(-0.027+0.021*cos(t*0.62832),0.105*sin(t*0.62832),0.0)
    draw3(room,FLAT)
    flip3()
    t = time()
  end
  music_stop()
end
