-- Cornell Box / MIGA-80
-- Rotate the room about its centre, then translate along +Z.
function main(): void
  local room:u8 = mesh("cornell")
  local desk:u8 = mesh("desk")
  local arm:u8 = mesh("link")
  local lamp:u8 = mesh("lamp")
  local pool:u8 = mesh("pool")
  local box:u8 = mesh("cube")
  local t:fix = 0.0
  local u:fix=0.0; local a:fix=0.0; local b:fix=0.0
  local x:fix=0.0; local y:fix=0.0; local r:fix=0.0
  local hx:fix=0.0; local hy:fix=0.0
  local cx:fix=0.0; local cy:fix=0.0
  local yaw:fix=0.0; local p:fix=0.0; local q:fix=0.0
  local sr:fix=0.0; local cr:fix=0.0; local aim:fix=0.0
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

  -- Change the palette on a black frame.
  layer(PIXEL)
  cls(0)
  layer(PLANAR)
  cls(0)
  flip()
  color_response(RESPONSE_STUDIO)
  layer(PIXEL)
  line(32,12,95,12,12)
  print("After Hours",106,9,15)
  line(160,12,223,12,7)
  print("One lamp, one cube",92,230,14)
  print("Flat shading  /  Moving light",70,241,13)

  layer(PLANAR)
  view3(180.0,0.5,16.0)
  while t < 40.0 do
    -- Two 2.25-unit links. Both angles are in camera space.
    u = (t-20.0)*0.62832
    a = 0.19+0.24*sin(u)
    b = -1.02+0.24*cos(u*2.0)
    x = -2.6-2.25*sin(a)
    y = -1.6+2.25*cos(a)
    hx = x-2.25*sin(b)
    hy = y+2.25*cos(b)
    -- The cube leans away, then rocks back under the lamp.
    r = 0.38*sin(u*2.0-0.8)
    yaw = 0.62+0.39*cos(u*1.5)
    cx = 1.12+0.39*sin(u-0.7)-r*0.55
    -- Raise the centre by the box extent along world Y.
    -- The lowest corner stays on the desk as it tips.
    sr = sin(r)
    cr = cos(r)
    p = sr*cos(yaw)+cr*sin(-0.25)*sin(yaw)
    q = sr*sin(yaw)-cr*sin(-0.25)*cos(yaw)
    if p < 0.0 then p = -p else end
    if q < 0.0 then q = -q else end
    cy = p+cr*cos(-0.25)+q-1.875

    cls(0)
    rot3(0.0,0.0,0.0)
    pos3(0.0,0.0,6.0)
    draw3(desk,FLAT)
    pos3(cx,0.0,6.0)
    draw3(pool,FLAT)
    pos3(-2.6,-1.6,6.0)
    rot3(0.0,0.0,a)
    draw3(arm,FLAT)
    pos3(x,y,6.0)
    rot3(0.0,0.0,b)
    draw3(arm,FLAT)
    pos3(hx,hy,6.0)
    -- Point the LED strip at the cube, with a small nod.
    -- Linearised about 45 degrees for this short arc.
    aim = 0.7854+0.22*(cx-hx-hy+cy)
    rot3(0.0,0.0,aim+0.12*cos(u*4.0))
    draw3(lamp,FLAT)

    -- Aim from the cube towards the head, biased forward.
    light3((hx-cx)*0.21,(hy-cy)*0.26,-0.35)
    pos3(cx,cy,6.0)
    rot3(-0.25,yaw,r)
    draw3(box,FLAT)
    flip3()
    t = time()
  end
  music_stop()
end
